First bench run of the production receiver, 2026-12-14: `firmware/rx`
tracking the built outdoor transmitter under `firmware/tx` on predicted
windows. Evidence for the residuals *The First Tracker* logs
([`../arrival-tracking.md`](../arrival-tracking.md)).

Receiver on USB, CFG_DEBUG=1, cycle interval 30 s (a bench setting; 300 s
in service), guard 100 ms (103 ticks). Unit 0 (Outdoor 1) on its pack at
0 dBm, reading about -2 °C; where it stood and how far from the receiver
was not recorded. Unit 1 is not built yet, so each boot search ran its full
length and backed unit 1 off. The receiver's own reset button was pressed
after packet 680; the second boot is kept for its search.

Serial log, receiver:

```text
Reset reason: 0x00000004 (software request)
Boot telemetry: VDD 3325 mV, die 26.25 C, USB yes
NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
QSPI flash: JEDEC ID 0x856015, 2097152 bytes
QSPI flash: in deep power-down until the next boot
CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP
e-paper: BUSY after RST yes, after SWRESET yes, cleared yes
e-paper: BUSY D0, RST D1, CS D3, DC D5
e-paper: SSD1683 400x300 answered, asleep and parked; first refresh in 179 s
Receiver: cycle interval 30 s, guard 100 ms (103 ticks), panel refreshed every 180 s, watchdog 360 s; searching for every built unit now: 0 (Outdoor 1, 30 s) 1 (Outdoor 2, 31 s)

BSP Library : 1.1.1
Bootloader  : s140 7.3.0
Serial No   : 5A814F2377299731

unit 0 packet 620 at tick 23564: -2.01 C, 45.68 %RH, pack 4088 mV, RSSI -66 dBm, found by search
search ticks 804-32754 (31 s) for 0 1: found 0; unit 1 not found, next search in 3600 s at tick 3719154
unit 0 packet 621 at tick 54285: -2.01 C, 45.68 %RH, pack 4086 mV, RSSI -72 dBm, residual +1 ticks
unit 0 packet 622 at tick 85005: -2.03 C, 45.66 %RH, pack 4086 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 623 at tick 115726: -2.04 C, 45.65 %RH, pack 4080 mV, RSSI -65 dBm, residual +1 ticks
unit 0 packet 624 at tick 146446: -2.05 C, 45.63 %RH, pack 4084 mV, RSSI -65 dBm, residual +0 ticks
unit 0 packet 625 at tick 177166: -2.07 C, 45.67 %RH, pack 4086 mV, RSSI -59 dBm, residual +0 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1868 ms, panel asleep and parked
refresh at tick 185123: shown in 1881 ms; next listen at tick 207783, 22128 ms after the refresh started
unit 0: window ended empty, miss 1 in a row
unit 0 packet 627 at tick 238607: -2.09 C, 45.67 %RH, pack 4082 mV, RSSI -66 dBm, residual +1 ticks
unit 0 packet 628 at tick 269327: -2.11 C, 45.71 %RH, pack 4086 mV, RSSI -71 dBm, residual +0 ticks
unit 0 packet 629 at tick 300048: -2.15 C, 45.69 %RH, pack 4084 mV, RSSI -66 dBm, residual +1 ticks
unit 0 packet 630 at tick 330768: -2.12 C, 45.68 %RH, pack 4086 mV, RSSI -61 dBm, residual +0 ticks
unit 0 packet 631 at tick 361489: -2.15 C, 45.70 %RH, pack 4086 mV, RSSI -60 dBm, residual +1 ticks
e-paper: update took 1593 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 371370: shown in 1881 ms; next listen at tick 392106, 20250 ms after the refresh started
unit 0 packet 632 at tick 392209: -2.13 C, 45.70 %RH, pack 4084 mV, RSSI -63 dBm, residual +0 ticks
unit 0 packet 633 at tick 422929: -2.16 C, 45.70 %RH, pack 4082 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 634 at tick 453650: -2.16 C, 45.68 %RH, pack 4086 mV, RSSI -57 dBm, residual +1 ticks
unit 0 packet 635 at tick 484370: -2.18 C, 45.71 %RH, pack 4086 mV, RSSI -57 dBm, residual +0 ticks
unit 0 packet 636 at tick 515090: -2.19 C, 45.69 %RH, pack 4082 mV, RSSI -65 dBm, residual +0 ticks
unit 0 packet 637 at tick 545811: -2.21 C, 45.70 %RH, pack 4082 mV, RSSI -58 dBm, residual +1 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 557617: shown in 1881 ms; next listen at tick 576428, 18370 ms after the refresh started
unit 0 packet 638 at tick 576531: -2.19 C, 45.67 %RH, pack 4084 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 639 at tick 607252: -2.19 C, 45.69 %RH, pack 4088 mV, RSSI -59 dBm, residual +1 ticks
unit 0 packet 640 at tick 637972: -2.19 C, 45.64 %RH, pack 4080 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 641 at tick 668692: -2.18 C, 45.62 %RH, pack 4084 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 642 at tick 699413: -2.19 C, 45.62 %RH, pack 4086 mV, RSSI -59 dBm, residual +1 ticks
unit 0 packet 643 at tick 730133: -2.22 C, 45.61 %RH, pack 4086 mV, RSSI -58 dBm, residual +0 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 743864: shown in 1881 ms; next listen at tick 760750, 16490 ms after the refresh started
unit 0 packet 644 at tick 760854: -2.19 C, 45.60 %RH, pack 4088 mV, RSSI -58 dBm, residual +1 ticks
unit 0 packet 645 at tick 791574: -2.18 C, 45.60 %RH, pack 4086 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 646 at tick 822294: -2.19 C, 45.56 %RH, pack 4084 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 647 at tick 853015: -2.21 C, 45.56 %RH, pack 4088 mV, RSSI -58 dBm, residual +1 ticks
unit 0 packet 648 at tick 883735: -2.21 C, 45.57 %RH, pack 4082 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 649 at tick 914456: -2.21 C, 45.54 %RH, pack 4092 mV, RSSI -59 dBm, residual +1 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 930111: shown in 1881 ms; next listen at tick 945073, 14611 ms after the refresh started
unit 0 packet 650 at tick 945176: -2.19 C, 45.55 %RH, pack 4088 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 651 at tick 975896: -2.19 C, 45.52 %RH, pack 4086 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 652 at tick 1006617: -2.19 C, 45.51 %RH, pack 4084 mV, RSSI -59 dBm, residual +1 ticks
unit 0 packet 653 at tick 1037337: -2.19 C, 45.48 %RH, pack 4080 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 654 at tick 1068057: -2.18 C, 45.50 %RH, pack 4080 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 655 at tick 1098778: -2.21 C, 45.46 %RH, pack 4086 mV, RSSI -59 dBm, residual +1 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1868 ms, panel asleep and parked
refresh at tick 1116358: shown in 1882 ms; next listen at tick 1129395, 12731 ms after the refresh started
unit 0 packet 656 at tick 1129498: -2.21 C, 45.47 %RH, pack 4084 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 657 at tick 1160219: -2.19 C, 45.47 %RH, pack 4088 mV, RSSI -59 dBm, residual +1 ticks
unit 0 packet 658 at tick 1190939: -2.22 C, 45.43 %RH, pack 4084 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 659 at tick 1221659: -2.22 C, 45.45 %RH, pack 4086 mV, RSSI -59 dBm, residual +0 ticks
unit 0 packet 660 at tick 1252380: -2.22 C, 45.47 %RH, pack 4090 mV, RSSI -59 dBm, residual +1 ticks
unit 0 packet 661 at tick 1283100: -2.22 C, 45.45 %RH, pack 4088 mV, RSSI -59 dBm, residual +0 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1868 ms, panel asleep and parked
refresh at tick 1302606: shown in 1881 ms; next listen at tick 1313717, 10850 ms after the refresh started
unit 0 packet 662 at tick 1313821: -2.23 C, 45.43 %RH, pack 4088 mV, RSSI -59 dBm, residual +1 ticks
unit 0 packet 663 at tick 1344541: -2.23 C, 45.40 %RH, pack 4084 mV, RSSI -58 dBm, residual +0 ticks
unit 0 packet 664 at tick 1375261: -2.24 C, 45.39 %RH, pack 4088 mV, RSSI -62 dBm, residual +0 ticks
unit 0 packet 665 at tick 1405982: -2.21 C, 45.40 %RH, pack 4086 mV, RSSI -71 dBm, residual +1 ticks
unit 0 packet 666 at tick 1436702: -2.22 C, 45.37 %RH, pack 4086 mV, RSSI -64 dBm, residual +0 ticks
unit 0: window ended empty, miss 1 in a row
e-paper: update took 1593 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 1488853: shown in 1881 ms; next listen at tick 1497936, 8870 ms after the refresh started
unit 0 packet 668 at tick 1498143: -2.23 C, 45.39 %RH, pack 4082 mV, RSSI -77 dBm, residual +1 ticks
unit 0 packet 669 at tick 1528863: -2.24 C, 45.36 %RH, pack 4086 mV, RSSI -79 dBm, residual +0 ticks
unit 0 packet 670 at tick 1559584: -2.27 C, 45.39 %RH, pack 4088 mV, RSSI -64 dBm, residual +1 ticks
unit 0 packet 671 at tick 1590304: -2.27 C, 45.39 %RH, pack 4082 mV, RSSI -64 dBm, residual +0 ticks
unit 0 packet 672 at tick 1621024: -2.30 C, 45.42 %RH, pack 4082 mV, RSSI -64 dBm, residual +0 ticks
unit 0 packet 673 at tick 1651745: -2.30 C, 45.40 %RH, pack 4084 mV, RSSI -69 dBm, residual +1 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 1675100: shown in 1881 ms; next listen at tick 1682362, 7091 ms after the refresh started
unit 0 packet 674 at tick 1682465: -2.31 C, 45.40 %RH, pack 4084 mV, RSSI -61 dBm, residual +0 ticks
unit 0 packet 675 at tick 1713186: -2.32 C, 45.40 %RH, pack 4084 mV, RSSI -64 dBm, residual +1 ticks
unit 0 packet 676 at tick 1743906: -2.33 C, 45.43 %RH, pack 4086 mV, RSSI -63 dBm, residual +0 ticks
unit 0 packet 677 at tick 1774626: -2.35 C, 45.41 %RH, pack 4090 mV, RSSI -63 dBm, residual +0 ticks
unit 0 packet 678 at tick 1805347: -2.35 C, 45.41 %RH, pack 4092 mV, RSSI -64 dBm, residual +1 ticks
unit 0: window ended empty, miss 1 in a row
e-paper: update took 1594 ms
e-paper: refreshed in 1867 ms, panel asleep and parked
refresh at tick 1861347: shown in 1882 ms; next listen at tick 1866581, 5111 ms after the refresh started
unit 0 packet 680 at tick 1866788: -2.38 C, 45.44 %RH, pack 4080 mV, RSSI -59 dBm, residual +1 ticks
Disconnected (read failed: [Errno 6] Device not configured)
Reconnecting to /dev/cu.usbmodem2101 .   Connected!
Weather station receiver starting
Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)
Reset reason: 0x00000001 (reset pin)
Boot telemetry: VDD 3329 mV, die 26.00 C, USB yes
NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
QSPI flash: JEDEC ID 0x856015, 2097152 bytes
QSPI flash: in deep power-down until the next boot
CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP
e-paper: BUSY after RST yes, after SWRESET yes, cleared yes
e-paper: BUSY D0, RST D1, CS D3, DC D5
e-paper: SSD1683 400x300 answered, asleep and parked; first refresh in 178 s
Receiver: cycle interval 30 s, guard 100 ms (103 ticks), panel refreshed every 180 s, watchdog 360 s; searching for every built unit now: 0 (Outdoor 1, 30 s) 1 (Outdoor 2, 31 s)

BSP Library : 1.1.1
Bootloader  : s140 7.3.0
Serial No   : 5A814F2377299731

unit 0 packet 681 at tick 20925: -2.39 C, 45.41 %RH, pack 4084 mV, RSSI -63 dBm, found by search
search ticks 1055-33005 (31 s) for 0 1: found 0; unit 1 not found, next search in 3600 s at tick 3719405
unit 0 packet 682 at tick 51645: -2.39 C, 45.42 %RH, pack 4090 mV, RSSI -66 dBm, residual +0 ticks
unit 0 packet 683 at tick 82365: -2.39 C, 45.42 %RH, pack 4086 mV, RSSI -67 dBm, residual +0 ticks
unit 0 packet 684 at tick 113086: -2.42 C, 45.43 %RH, pack 4088 mV, RSSI -67 dBm, residual +1 ticks
unit 0 packet 685 at tick 143806: -2.40 C, 45.41 %RH, pack 4084 mV, RSSI -72 dBm, residual +0 ticks
unit 0 packet 686 at tick 174526: -2.42 C, 45.39 %RH, pack 4082 mV, RSSI -64 dBm, residual +0 ticks
e-paper: update took 1594 ms
e-paper: refreshed in 1868 ms, panel asleep and parked
refresh at tick 185374: shown in 1882 ms; next listen at tick 205143, 19305 ms after the refresh started
```

The panel, after the first refresh, showed every value it should.

----------------

- Every arrival in its own window landed at 0 or +1 tick, against a window
  of ±103. Each arrival re-anchors the prediction, so a residual is one
  interval's offset: over packets 620-680 the packets came 30 720.39 ticks
  apart (least squares), 12.6 ppm longer than nominal on the receiver's
  clock, 0.39 ticks per 30 s. At 300 s the same offset is 3.9 ticks.
- Packets 626, 667 and 679 were lost: their windows ended empty, and each
  next packet was heard in the widened window at +1. The cause was not
  investigated, by the user's choice.
- Both boot searches ran 31 950 ticks, unit 1's interval plus two guards,
  and set unit 1's next search 3600 s after they ended.
- Each refresh took 1 881-1 882 ms, 1 867-1 868 ms of it the panel's, and
  the next one started 184 321-184 322 ticks (180 s) after it ended. The
  next listen came 5.1-22.1 s after each start, 1.88 s sooner each time as
  the refreshes walked across the 30 s windows; none had yet had to wait
  for a window when the reset came.

----------------

arrivals in their own windows -- 62; residual 0: 37, +1: 25
transmitter interval -- 30 720.39 ticks (packets 620-680), 12.6 ppm long
lost -- 626, 667, 679 of 620-680; longest unbroken run 627-666, 40 packets
RSSI -- -57 to -79 dBm
boot search -- 31 950 ticks, both boots; unit 1 searched again 3600 s later
refresh -- 1 881-1 882 ms; 180 s from each end to the next start
