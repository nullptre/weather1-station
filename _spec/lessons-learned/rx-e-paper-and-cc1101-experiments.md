Tesing on firmware/experiments-rx/src/main.cpp (version at this commit)

- USB disconnected
- Vin= 3.3V (debug mode => LEDs enabled)
- NO rail switch on e-paper VIN
- cc1101 and e-paper wired to the controller


Idle state of every part: MCU in System ON sleep, flash in deep
power-down, CC1101 in SPWD, e-paper controller in deep sleep.

active -- 1.0mA - 1.4mA
idle -- 4.38uA
screen refresh -- 6.59mA - 7.36mA

Both ways of parking the panel's lines between refreshes read the same
4.38uA, to the last digit the meter gives:

    CS, DC and RST all driven low
    CS parked high (deselected), DC and RST low   <- current

Deselecting the panel is what the permanent rail requires: it stays
powered while the radio drives the shared bus, so it has to be able to
ignore that traffic. The second reading is what confirms this costs
nothing.

Idle is below the 4.55 uA the bare XIAO draws on its own
([`power-entry-into-the-xiao.md`](power-entry-into-the-xiao.md)), so
neither module adds anything this setup can resolve. It is why the
e-paper rail carries no load switch
([`../hardware-architecture.md`](../hardware-architecture.md) §11) — see
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md)
§7 for what it means and what replaced it.