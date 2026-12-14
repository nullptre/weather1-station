# Lessons Learned — Index

Current knowledge, not an archive: everything here is written in the
present tense, kept true, and pruned when it stops applying. Evidence
tiers ([DS], [SRC], [COM], [MSR], [TBM]) are defined once, in
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md).

| File | What it saves you from |
|---|---|
| [`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md) | The idle-current budget itself: what the regulator, the MCU, the QSPI flash and the radio each cost, which peripherals keep drawing current after being "disabled", and what the board can and cannot measure about its own power. |
| [`power-entry-into-the-xiao.md`](power-entry-into-the-xiao.md) | Feeding the XIAO at 3V3 rather than BAT, and the measured 4.55 µA that route gives. |
| [`breakout-boards-are-not-their-chips.md`](breakout-boards-are-not-their-chips.md) | A sensor datasheet describes the die, not the LDO and power LED around it — the SHT45 module draws ~190 µA against a 0.4 µW chip figure. |
| [`cc1101-over-nrf52840-spi.md`](cc1101-over-nrf52840-spi.md) | The radio and the SPI peripheral under it: `SPI.end()` vs. anomaly 195, EasyDMA's refusal to transmit from flash, and three CC1101 traps that fail silently. |
| [`time-is-counted-in-ticks.md`](time-is-counted-in-ticks.md) | `micros()` steps in 976 µs on this core, and `delay(10)` guarantees 8.8 ms — so no datasheet wait may rest on it, and no printed µs figure means what it says. The tick count also wraps every 48.5 days, where `millis()` jumps instead of wrapping — so a schedule counts in ticks. |
| [`e-paper-panel-bring-up.md`](e-paper-panel-bring-up.md) | The panel needs 100 ms after reset and silently accepts writes before then, which is what made every refresh time out — plus why an SSD1683 update stays one activation, and the five rounds lost to debugging our own probe's artifacts. |

## Measurement Logs

Raw serial output and meter readings, kept as the evidence the files
above cite. Conditions at the top, numbers at the bottom.

| File | What was on the bench |
|---|---|
| [`rx-e-paper-and-cc1101-experiments.md`](rx-e-paper-and-cc1101-experiments.md) | Assembled receiver — CC1101 and e-paper both wired, panel on the permanent rail. 4.38 µA idle, and the reason there is no load switch. |
| [`cc1101-0901-experimetns.md`](cc1101-0901-experimetns.md) | Transmitter with the radio only. 4.3 µA idle. |
| [`sht45-0902-experimetns.md`](sht45-0902-experimetns.md) | Transmitter with the SHT45 on the permanent rail. 182 µA idle — the module's LDO and always-on LED, and the reason that rail is switched. |
| [`tx-firmware-1213-bench.md`](tx-firmware-1213-bench.md) | Built outdoor transmitter on its TPS63900 and pack, running the production firmware. 5.1 µA idle at the pack, its first cycle logs, and the watchdog firing from sleep and running on through an upload. |
| [`experiments-rx-link-1213-bench.md`](experiments-rx-link-1213-bench.md) | The receiver experiment decoding that transmitter 1 m away: every packet heard once locked on, RSSI around -21 dBm, no CRC failures, and packets 0 and 1 lost to a transmitter reset. |
| [`rx-firmware-1214-bench.md`](rx-firmware-1214-bench.md) | The production receiver tracking that transmitter on 100 ms windows: residuals of 0 or +1 tick, its interval 12.6 ppm long, and three lost packets, each recovered in the next, widened window. |
