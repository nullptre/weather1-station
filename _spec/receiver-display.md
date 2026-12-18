# What the Receiver Shows

The e-paper panel is the receiver's whole interface. It has no buttons
and no external status LED (`hardware-architecture.md` §12, §13), so
whatever the receiver knows that a person should see is on the panel,
apart from a search as it runs, which the XIAO's red LED shows
(*Showing a Search*). What it shows is the user's choice of 2026-12-14,
2026-12-16 and 2026-12-18; this document is the reasoning behind it.
The requirements are the `rx-display` capability in OpenSpec.

The panel has three parts over a background pattern: one large reading,
a diagnostics table, and a line of link counters.

## The Large Reading — the Coldest Transmitter

**The large reading shows one transmitter's temperature and humidity:
the candidate reading the lowest temperature.** The errors
an outdoor placement adds run warm — a unit in sun, or near a wall that
stored the day's heat, reads high — so of two units the colder is the
better estimate of the air.

**The humidity comes from the same unit.** Relative humidity depends on
the temperature it is measured at, and a warmed sensor reads the same
air at a lower %RH. Pairing the colder unit's temperature with the
other's humidity would show two values from two different air samples,
the humidity from exactly the unit the rule set aside.

**Only units heard within the last two of their intervals are
candidates.** Otherwise a dead unit's last cold reading would win
forever, and a unit that stopped at dawn would still be shown at noon.
Two intervals let one lost packet pass without changing the choice.

**Both values must be present**, since the reading shows a pair: a
packet that left out the SHT45's values (`hardware-architecture.md` §20)
makes its unit no candidate. A tie goes to the lower unit ID, and the
choice is made again at every refresh. With no candidate the reading
shows `--.-` and `--`, never an old value, which in the large font would
read as current.

**No hysteresis yet.** Two units within a tenth of a degree can trade
places from one refresh to the next, and the large reading then
alternates between them, the table's marker moving with it. Every
refresh still shows a true reading, but it may read as flicker. It is to
be watched once both outdoor units run, and a margin added only if it
shows.

## Resolution

**Temperature to 0.1 °C.** The SHT45's typical accuracy is ±0.1 °C
(Sensirion, *Datasheet SHT4x*, V7.3, Table 2), so a tenth is the finest
step the sensor stands behind.

**Humidity as a whole percent.** The SHT45's typical humidity accuracy
is ±1.0 %RH (the same datasheet, Table 1), so a tenth of a percent would
show a digit the sensor cannot vouch for. Whole percent also keeps the
humidity narrow, which leaves the table room beside it.

**Humidity is clamped to 0–100 %RH for display.** The packet carries it
unclamped so that calibration sees the near-saturation readings
(`hardware-architecture.md` §20); the panel clamps afterwards, as the
datasheet advises for anyone not using the values outside the physical
range. Both values round half away from zero.

**Every temperature carries its sign, by the user's choice of
2026-12-16:** `+` above zero and `−` below, in the large reading and the
table alike. A value that rounds to zero shows `0.0` with no sign, since
it is neither above nor below freezing. The table follows the same
rule, so the shown unit's column reads exactly as the large reading
does.

**The large reading's minus is the minus sign, U+2212, not the
hyphen.** With every value signed, `+` and `−` take turns in one place.
DejaVu's hyphen is half the plus's width and sits 5 rows below its bar,
so it would look like a different weight.

## How Large the Reading Is

**The temperature is twice the humidity's size, by the user's choice of
2026-12-16**, replacing the one row of equal digits chosen on
2026-12-14. The temperature's digits are 80 × 102 px, DejaVu Sans Mono
at em 134; the humidity's stay 40 × 51 px at em 67.

**At that size the temperature takes the panel's width.** `-45.0` is
342 of the 378 px between the margins. The humidity goes under it, at
the left margin, and the table beside the humidity.

**The humidity's `%` is half its digits' height, top-aligned**, so the
width it gives up goes to the digits. It is not text-sized: on
`experiments-rx`, 11 px units beside 30 px digits read as a footnote.

**The temperature's `°C` is a quarter of its digits' height**, the
user's choice from rendered previews, made knowing that lesson. At half
height, as the `%` is, `-45.0°C` would need 422 px, and its `C` would
fall wholly off the panel. The alternatives were `°` alone, inside the
margin, and digits at 1.76× (em 118) with `°C` at half height. The
chosen `°C` is the humidity's unit font, em 34, and ends at x = 395:
inside the right margin's 11 px, but on the panel.

## The Diagnostics Table

In the text font: one column per built transmitter, headed by its unit
ID, then one for the receiver, and one row each labelled `V`, `dBm`,
`pkt`, `age` and `°C`. The units sit in the labels, which keeps the
columns narrow.

**The table is vertical, by the user's choice of 2026-12-16.** A row per
unit was 36 columns, 324 px. The humidity takes 144 px at the left
margin, and with the boxes kept 10 px apart 216 px remain beside it: 24
columns, which a column per unit fills at 6 characters each.

**It holds the units built today.** A column for the Indoor unit would
make the table 31 columns, 279 px, and run it into the humidity. The
user chose that a third built transmitter fails the receiver's build,
so the change that builds Indoor re-plans the layout knowing what it
needs.

**A transmitter's column** gives its last packet's pack voltage, RSSI
and packet number, the time since it was heard, and its own
temperature. The column of the unit shown large is marked by a `<`
before its ID, so the large reading always says whose it is; `<TX0`
fits the ID's field, so a marked table is as wide as an unmarked one. A
value the unit did not send shows `--`, and a unit not heard since boot
shows `--` throughout.

-   The pack voltage is the cells' state, which nothing else reports.
-   The RSSI is the link's margin, and the packet number shows losses as
    gaps and a reboot as a drop.
-   **The age says how long the unit has been silent**, and keeps
    growing. Whether the receiver still tracks the unit is the box
    (*Showing a Search*).
-   The unit's own temperature puts both units side by side, which is
    how one reading warm shows itself.

**The receiver's column** follows in the same rows, its `°C` blank:

-   **Its V is the regulated 3.3 V rail, not its pack.** The receiver
    cannot measure its pack: it has no divider, and the rail stays flat
    until the pack is nearly gone (`hardware-architecture.md` §12). The
    rail is what it can measure, and the user chose to show it under the
    same label as the transmitters' pack voltage.
-   **The noise floor stands as its signal**, in the `dBm` row: the
    channel with nobody transmitting, which tells a weak transmitter
    from a noisy channel.
-   Its uptime, in the `pkt` row, which keeps counting across the
    48.5-day tick wrap (`lessons-learned/time-is-counted-in-ticks.md`).
-   **USB or BAT**, in the `age` row, because on USB the rail is not the
    pack's and the receiver's power behaviour is not representative.

**The last line counts, since boot**, packets accepted, predicted
windows that ended without their unit's packet, and packets that failed
the CRC: the link's reliability, which the sequence number in every
packet exists to measure (§20).

**The table and the counters sit at the bottom, packed against the right
margin, by the user's choice of 2026-12-14** over keeping the labels at
the left margin. The counters are the last line, their ink as far above
the bottom edge as the side margins are wide, and the table sits
directly above them, its header level with the humidity's top. The
space under the humidity is left for data a later change adds, in a box
of its own: about 150 × 60 px with 10 px clear of every box.

**The columns are sized to the values the hardware produces, not to
their C types**, each 6 characters with one space before it, which
holds the widest such value:

-   The pack voltage stays under about 7.2 V: a 1:2 divider into the
    SAADC's 3.6 V full scale (`transmitter-wiring.md`).
-   The RSSI is −138 to −11 dBm, the span of the CC1101's register.
-   The temperature is −45.0 to +130.0 °C, the span of the SHT45's
    conversion.
-   The values that grow with time are capped. The packet number holds
    6 digits: the transmitter counts from 0 at every boot, so that is
    347 days at the bench's 30 s and 9.5 years at 300 s. The uptime
    reads `5h07m`, then `12d05h`, then whole days, since `100d00h`
    would not fit and past 100 days the hours tell nobody anything. The
    age holds up to `999 d`.
-   Past a cap, a value takes the space before it, and anything wider
    shifts the rest of its line. No other line moves.

**The counters are unpadded and right-aligned.** A label moves only
when a count to its right gains a digit, which happens a handful of
times in the receiver's life.

## Showing a Search

**A transmitter the receiver is not tracking has its column boxed**, in
the opposite polarity to the table around it. Not tracking means a
search for the unit is running or due, or the unit is waiting out its
backoff: the state in which a unit can be transmitting again and still
not be shown until its next search
([`arrival-tracking.md`](arrival-tracking.md), *Missing, Searching,
Backing Off*). A whole column reads from across the room, as the
alternating background does. The user chose it on 2026-12-18 from
rendered previews over three alternatives: a `?` before the ID, the ID
alone in a box, and `search` in place of the `°C` value.

**The box is as of the refresh.** It can be a refresh period late, and a
running search never appears on the panel, because no refresh starts
inside one (*When the Panel Refreshes*).

**The red LED shows a search as it runs**: lit for 50 ms every 2 s,
counted from the listen's start, and off when the listen ends. It is the
XIAO's own LED, so it helps where the board can be seen: on the bench,
and at every boot, whose search runs a full interval. It is driven from
the radio's wait for a sync word. A receive call ends with the radio
asleep, so a search cut into 2 s calls would leave gaps in which the
packet it exists for is lost.

## When the Panel Refreshes

**Once per refresh period, 300 s whatever the cycle interval.** The
period is the user's choice of 2026-12-14. In service, at 300 s, that is
one refresh per reading; on the bench, at 30 s, the panel refreshes at
the service rate. The first refresh falls one period after boot, which
in service is after the boot search, and each later one a period after
the last ended.

**The receiver sets the period; the panel driver checks only the 180 s
minimum** (`hardware-architecture.md` §11). With one constant setting
the cadence, the driver never declines a refresh the receiver scheduled.
A driver interval of its own, longer than the period, would decline
every other refresh and halve the cadence, with only "NOT shown" in the
log. `experiments-rx`, which has no schedule of its own, refreshes as
often as the minimum allows.

**No refresh is skipped for an unchanged scene.** The scene changes
every time, through the ages and the uptime, so §11's suppression of
identical scenes never applies while they are shown. The same rule
makes §11's 24 h requirement hold by construction: the panel refreshes
once per period even when nothing has been heard all day.

**A refresh starts only with 5 s clear before the next listen, and never
inside a search.** A refresh holds the SPI bus the radio shares for
about 1.9 s — 1 867 ms on the bench
(`lessons-learned/experiments-rx-link-1213-bench.md`) — and up to its
20 s timeout on a failing panel, and the radio cannot listen meanwhile.
A refresh that falls due too close to a listen waits for it to end, and
a search runs to its end first. A 5 s gap always comes, because windows
are under a second each, so even at the bench's 30 s most of every
interval is free. A window that a timed-out refresh swallows counts as
a miss ([`arrival-tracking.md`](arrival-tracking.md), *Missing,
Searching, Backing Off*).

**This sizes the watchdog.** The receiver feeds it on every wake and
after every listen, so the longest it goes unfed is the longest single
thing it does: a sleep, which never outlasts about one refresh period
because a refresh is always due within one; a full search, one interval
plus two guards; or a refresh run to its timeout. Each fits inside two
refresh periods, so the watchdog times out after two. Why it runs
through sleep is in `hardware-architecture.md` §19, *The Cycle in
Firmware*.

## The Background Alternates

**Each refresh the panel takes shows the opposite polarity to the one
before**: black on white, then white on black, margins included. The
reason is the user's, of 2026-12-14. The receiver has no external
status LED (`hardware-architecture.md` §12, §13), and its numbers move
slowly, so a stalled screen still reads as plausible. A background that keeps
turning over shows refreshes from across the room; the table's ages
show them only up close.

**Only a refresh the panel took flips it.** One that was declined or
failed does not, so two refreshes in a row never look alike. The first
after boot is black on white.

**It costs nothing.** The full-update waveform drives every pixel to its
target either way (`firmware/shared/epaper.h`).

## The Background Pattern

**A pattern drawn fresh at every refresh makes each refresh look
unique**, the user's reason of 2026-12-14. It adds to what the
alternating background already shows: a stalled screen stands out from
across the room. The pattern is a Truchet tiling in 1 px lines, and its
cell size, joining shape and grid offset are drawn at random each
refresh.

**Any random shape joins up.** A Truchet cell joins its edge midpoints
in two pairs, each around one corner. A shape that starts and ends at
the two midpoints around its corner and stays inside that corner's
quarter of the cell meets its neighbours' lines at the same pixels, and
kept clear of the cell's centre it never touches the other pair's
shape. The cell size is even, so that the midpoint is a whole pixel.

**One shape per refresh**, chosen by the user from rendered previews
over a mix of shapes within one refresh. The texture stays consistent
across the panel, and the variety moves to the next refresh. The shape
is a jagged line, a superellipse quarter or a Bezier curve. A rippled
arc was dropped: at these cell sizes its 3 px ripple turned into
stairs.

**Text sits on blank boxes, 4 px past it, without frames**, which the
user preferred to framed boxes. A reading's box starts at its first
character, so its field's blank cells show the pattern. The boxes
separate the reading from the table, so no rule is drawn between them.

## Where the Reasoning Lives

| Question | Section |
|---|---|
| Why the panel sleeps after every refresh, and the 180 s and 24 h rules | `hardware-architecture.md` §11 |
| Why there are no buttons and no status LED | `hardware-architecture.md` §12, §13 |
| Why humidity travels unclamped, and what the sequence number is for | `hardware-architecture.md` §20 |
| How the receiver follows each unit, and when it listens | `arrival-tracking.md`, *The First Tracker* |
| How long a refresh holds the bus | `lessons-learned/experiments-rx-link-1213-bench.md` |
| Why the uptime is counted in ticks | `lessons-learned/time-is-counted-in-ticks.md` |
