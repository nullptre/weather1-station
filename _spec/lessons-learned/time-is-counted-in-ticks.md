# Lessons Learned — Time on This Core Is Counted in Ticks

Recorded 2026-09-02, from reading the installed Arduino core against the
timing figures `firmware/experiments-tx` prints.

Evidence tiers are the ones defined in
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md).

FreeRTOS runs at `configTICK_RATE_HZ` **1024** [SRC:
`cores/nRF5/freertos/config/FreeRTOSConfig.h:55`], so one tick is
**976.5625 µs**. Every Arduino timing call on this core is derived from
that tick and from nothing else. Both of the consequences below are
invisible in a working program: the numbers look like microseconds and
the waits look like milliseconds.

## `micros()` has millisecond resolution

[SRC: `cores/nRF5/delay.h:60`]

``` c
return dwt_enabled() ? (DWT->CYCCNT / 64) : tick2us(xTaskGetTickCount());
```

Nothing in the core calls `dwt_enable()`, and this build defines neither
`ENABLE_SWO` nor `ENABLE_TRACE` — the only places `TRCENA` is otherwise
set [SRC: `nrfx/mdk/system_nrf52840.c:57,65`]. So the second branch is
the live one: `micros()` is the tick count scaled to microseconds, and it
advances in 976.5625 µs steps.

Every timing figure the firmware has ever printed is an exact multiple of
one tick, which is how the behaviour shows up in a log: [MSR]

| Printed | Ticks |
|---|---|
| 1953 / 1954 µs | 2 |
| 2929 / 2930 µs | 3 |
| 3906 / 3907 µs | 4 |
| 4883 µs | 5 |
| 9766 µs | 10 |

`air 3906 us` therefore means "4 ticks — about 3.9 ms, ±1 ms". As
approximations the numbers are sound: a 20-byte packet at 38.4 kBaud
should need 4.8 ms of air time and reads 4883 µs. But **nothing shorter
than a millisecond can be measured this way**, and a timeout below ~2 ms
does not mean what it says.

Enabling DWT would give true cycle resolution and is still the wrong tool
here. `CYCCNT` counts CPU clock cycles, so it stops while the CPU is
halted in WFE and cannot measure anything this firmware sleeps through,
and it needs the debug and trace block powered — which is not something a
board being measured in microamps should be carrying. [TBM]

## `delay(ms)` waits for less than you asked, three times over

[SRC: `cores/nRF5/delay.c:33-48`]

``` c
void delay( uint32_t ms ) {
  uint32_t ticks = ms2tick(ms);
#ifdef USE_TINYUSB
  uint32_t flush_tick = xTaskGetTickCount();
  TinyUSB_Device_FlushCDC();
  flush_tick = xTaskGetTickCount()-flush_tick;
  if (flush_tick >= ticks) return;
  ticks -= flush_tick;
#endif
  vTaskDelay(ticks);
}
```

1. **The conversion truncates.** `ms2tick` is `pdMS_TO_TICKS`, integer
   `ms * 1024 / 1000` [SRC: `freertos/Source/include/projdefs.h:41`], so
   `delay(10)` asks for 10 ticks — 9.766 ms, not 10 ms.
2. **The USB flush is deducted from the wait.** `USE_TINYUSB` is defined
   in this build, so `delay()` flushes the CDC first, times that, and
   subtracts it — returning *immediately* if flushing alone took as long
   as the delay. The same `delay()` call therefore lasts a different
   length of time depending on whether a serial monitor is attached,
   which is precisely the difference between a bench run and the battery
   run being measured.
3. **`vTaskDelay(n)` returns on the n-th tick boundary**, which may be
   anywhere up to one tick away. The *guaranteed* wait is n-1 ticks.

Compounded, `delay(10)` guarantees only about **8.8 ms**.

**The rule: never let a hardware timing requirement rest on `delay()`
alone.** Ask for a couple of milliseconds more than the datasheet
demands, and where the device allows it, make the operation check itself
instead — the SHT45 read in `firmware/tx/sht45.cpp` retries
until the sensor stops NACKing its address, which turns the wait into an
optimisation rather than a correctness requirement.

`delayMicroseconds()` shares none of this: it is
`nrfx_coredep_delay_us()`, a calibrated busy loop [SRC:
`cores/nRF5/delay.h:79`]. It is accurate, and it costs full CPU current
for its entire duration — right for the ~16 µs of bit-banging in
`flash.cpp`, wrong for anything measured in milliseconds.

## The tick count wraps every 48.5 days, and `millis()` jumps

`TickType_t` is 32 bits here [SRC:
`cores/nRF5/freertos/config/FreeRTOSConfig.h:60`,
`cores/nRF5/freertos/portable/CMSIS/nrf52/portmacro_cmsis.h:64`], so at
1024 ticks/s the count wraps every 2³² / 1024 s = **4,194,304 s ≈ 48.5
days** — some 75 times over a transmitter's decade of service.

The count itself wraps cleanly, modulo 2³². What the core derives from it
does not [SRC: `cores/nRF5/rtos.h:65-66`]:

``` c
#define tick2ms(tck)  ( ( ((uint64_t)(tck)) * 1000) / configTICK_RATE_HZ )
#define tick2us(tck)  ( ( ((uint64_t)(tck)) * 1000000) / configTICK_RATE_HZ )
```

-   **`millis()` never reaches 2³².** It tops out at 4,194,303,999 and
    drops to 0 when the ticks wrap, instead of wrapping at 2³² ms
    (49.7 days) as on other Arduino cores. `millis() - start` taken
    across that drop comes out **100,663,296 ms (~28 h) too large**.
-   **`micros()` is truncated to 32 bits**, so it wraps every 2³² µs
    (71.6 min) — cleanly, except at the tick wrap, where it jumps and
    `micros() - start` comes out ~1,879 s (~31 min) too large.

Either way, a timeout measured across the tick wrap fires at once. In a
driver's millisecond wait that costs one aborted operation per 48.5
days. In a schedule it costs the phase, so **a schedule counts in
ticks**: `vTaskDelayUntil()` compares tick counts and handles the wrap
itself [SRC: `cores/nRF5/freertos/Source/tasks.c:1233-1267`]. Given a
deadline that has already passed, it does not block — it returns at
once and still advances the anchor by the full increment, so an overrun
costs one late wake, never the phase. It returns nothing on this core's
FreeRTOS version, so code that needs to know it overran compares the
tick count with the deadline itself.

## What this does not affect

`millis()` is the same tick counter [SRC: `delay.c:29-31`], and the
tickless idle code corrects the tick from the RTC after a sleep, so
elapsed-time measurements across a sleep are real, the wrap above
aside. The 10 s sleep
measuring back as 10000 ms in the logs is a genuine result, not a
tautology.

## Related

- The sleep this tick drives, and why a blocking wait is the right way
  to reach it: [`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md)
  §2.
- The other class of trap where the code looks right and the number is
  wrong: [`cc1101-over-nrf52840-spi.md`](cc1101-over-nrf52840-spi.md).
