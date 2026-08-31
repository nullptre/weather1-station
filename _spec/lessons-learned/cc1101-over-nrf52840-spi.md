# Lessons Learned — Driving the CC1101 From the nRF52840

Recorded 2026-08-31, from reading the installed Arduino core and the
CC1101 datasheet while adding the radio to
`firmware/experiments/src/cc1101.cpp`.

Evidence tiers are the ones defined in
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md).

Three of the five items below fail *silently*: the firmware runs, prints
plausible output, and either leaks current or never configures the radio
at all.

## 1. `SPI.end()` is mandatory — `endTransaction()` does not replace it

The board's default `SPI` object is **SPIM3**: [SRC:
`libraries/SPI/SPI.cpp:272`]

``` c
#define _SPI_DEV    NRF_SPIM3 // 32 Mhz
SPIClass SPI(_SPI_DEV, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_MOSI);
```

SPIM3 is subject to **nRF52840 anomaly 195 — it keeps drawing current
after being disabled.** The workaround is an undocumented register poke,
and the installed core does implement it — but only inside
`nrfx_spim_uninit()`: [SRC: `nrfx/drivers/src/nrfx_spim.c:455`]

``` c
#ifdef USE_WORKAROUND_FOR_ANOMALY_195
    if (p_spim == NRF_SPIM3) { *(volatile uint32_t *)0x4002F004 = 1; }
#endif
```

That path is reached by `SPI.end()` and by nothing else.
`SPI.endTransaction()` calls `nrf_spim_disable()` and stops there [SRC:
`SPI.cpp:143`], which is exactly the state the anomaly describes. So the
idiomatic Arduino pairing — `beginTransaction` / `endTransaction`, bus
left initialised — is the wrong shape for a battery device on this chip.

**The rule: bring the bus up per use and tear it down with `SPI.end()`
before sleeping.** This is the same trap as QSPI anomaly 122 one
peripheral over (§3b of the power-budget file), and it has the same
signature: a peripheral that is "off" and still costs hundreds of
microamps.

`nrfx_spim_uninit()` also returns MISO to input-with-buffer-disconnected
[SRC: `nrfx_spim.c:449`], so that pin needs no parking of its own. SCK and
MOSI keep their last level as driven outputs, which is defined and
therefore fine, but the firmware parks them low anyway so the idle state
does not depend on the last byte clocked out.

## 2. SPIM cannot transmit from flash, and the Arduino wrapper hides it

SPIM is an EasyDMA peripheral, and **EasyDMA can only address RAM**. A
`static const` table — the natural way to write a 47-register radio
configuration — lives in flash, and nrfx rejects it: [SRC:
`nrfx_spim.c:550`]

``` c
if ((p_xfer_desc->p_tx_buffer != NULL && !nrfx_is_in_ram(p_xfer_desc->p_tx_buffer)) || ...)
    err_code = NRFX_ERROR_INVALID_ADDR;
```

`SPIClass::transfer()` **discards that return value** [SRC:
`SPI.cpp:222`]. Nothing goes out on the wire, nothing reports a failure,
and a radio configured this way silently keeps its reset defaults — which
for the CC1101 means IOCFG0 outputs a clock signal and the carrier is at
800 MHz.

Two ways out, both used in `cc1101.cpp`:

- **Single-byte writes.** `SPI.transfer(uint8_t)` copies its argument to
  the stack first, so it is immune. 47 registers cost ~200 µs, once at
  boot.
- **Copy to a stack buffer** when a burst is genuinely worth it — as the
  TX FIFO write does, since its payload is built in RAM anyway.

Use `transfer(tx, nullptr, len)` for that burst, not `transfer(buf, len)`:
the two-argument overload reads back into the same buffer it sent from
[SRC: `SPI.cpp:230`], destroying the payload.

## 3. The CC1101's PATABLE does not survive SLEEP

Only **`PATABLE[0]` is retained** through the SLEEP state; indices 1–7 are
lost and must be rewritten after every wake-up. [DS: CC1101 datasheet
§10.6]

This costs nothing today because `FREND0.PA_POWER = 0` selects index 0 and
nothing else — the transmitter sends at one fixed power. It becomes a real
bug the moment anyone adds PA ramping, OOK/ASK modulation (which needs two
entries), or per-packet power control, because the symptom is a
transmission at the wrong power rather than an error.

## 4. Status registers share addresses with the command strobes

Addresses `0x30`–`0x3D` are both the strobe commands and the status
registers. **The burst bit is what tells them apart**, so a status
register must be read with the header `addr | 0xC0`. [DS: §10.4]

Reading `PARTNUM` with the usual single-read header `addr | 0x80` does not
return a wrong value — it **executes `SRES` and resets the chip.**

Status registers also change asynchronously to the SPI clock, so a read
can catch one mid-update and return a value that was never valid. TI's
answer is to read until two consecutive reads agree; `MARCSTATE`,
`RSSI` and `TXBYTES` all need it.

## 5. The SO-low handshake cannot detect a missing module

Every CC1101 access starts by pulling CSN low and waiting for SO (= MISO)
to fall, which is the chip reporting its crystal oscillator stable —
~150–240 µs out of SLEEP. [DS: §10.1]

That handshake looks like a presence check and is not one. The core
configures MISO with an **internal pull-down** [SRC:
`cores/nRF5/nordic/nrfx_config.h:10`, `NRFX_SPIM_MISO_PULL_CFG 1`], so an
unwired bus reads LOW immediately and the wait succeeds against nothing.

**Read `VERSION` (`0x31`) instead**: genuine parts answer `0x14`, clones
`0x04` or `0x17`; `0x00` and `0xFF` mean no chip. Better still, read the
whole configuration back after writing it — that is the only check that
proves the link works in *both* directions, and it is what catches item 2
above.

## What this costs to get wrong

| Mistake | Symptom |
|---|---:|
| `endTransaction()` instead of `SPI.end()` | SPIM3 leaks, idle budget blown [TBM] |
| Config burst-written from a `const` table | radio keeps reset defaults, no error |
| Radio left in IDLE instead of `SPWD` | ~1.7 mA, ~340× the idle budget [DS] |
| CC1101 in SLEEP | ~0.2 µA [DS] |

The first two produce firmware that looks like it is working.

## Related

- Peripheral-level power traps of the same shape, and the measured
  numbers: [`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md) §3.
- What the module the chip is soldered to may add:
  [`breakout-boards-are-not-their-chips.md`](breakout-boards-are-not-their-chips.md).
  The CC1101 breakouts in this project have not been checked for a power
  LED, which would be ~5000× the chip's sleep current. [TBM]
- Pin assignment and the wiring these lessons assume:
  [`../transmitter-wiring.md`](../transmitter-wiring.md).
