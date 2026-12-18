# Arrival Tracking — Free-Running Transmitters, Predicted Windows

**A transmitter never receives.** Each one free-runs on its own fixed
interval and speaks into it, with no idea whether anyone is listening.
Nothing is negotiated and nothing is assigned over the air: a
transmitter's radio is only ever strobed `STX`.

The receiver absorbs all of it. It timestamps every arrival, learns each
unit's true period and phase from that history, and opens a narrow
window where it predicts the next packet will land. One window per unit,
merged when two units happen to arrive close together.

This document does not specify the packet format.
[`hardware-architecture.md`](hardware-architecture.md) §20 lists what a
packet must carry.

## Model the Clock, Don't Discipline It

This is the whole mechanism, and it is what removes any need for a
reverse channel — for the receiver ever to tell a transmitter
anything.

Clock drift is not noise. It is a nearly-constant frequency offset that
moves slowly with temperature, and the receiver measures it for free:
the gap between two consecutive arrivals **is** that transmitter's true
period, expressed in receiver ticks. A unit nominally on 300 s that is
really running 300.0037 s announces that fact every cycle, and after a
few cycles the receiver knows it.

Once the receiver holds that period, the error it must guard against is
no longer the drift itself — it is only how much the drift *changed*
since the last packet:

``` text
term                                    magnitude   notes
-------------------------------------   ---------   ------------------------
rate change over one 300 s cycle          ~1-3 ms   temperature; see below
transmitter wake-path jitter            unmeasured  RTC tick is 30.5 µs; the
                                                      rest is firmware
arrival timestamp resolution              30.5 µs   if the RTC counter is read
                                                      directly -- but 976 µs
                                                      via micros()
packet airtime                            ~5.2 ms   25 bytes at 38.4 kbaud
```

Rate change is bounded by the crystal's parabolic coefficient, about
−0.035 ppm/°C² around a +25 °C turnover (`hardware-architecture.md`
§18). At −20 °C, far from turnover, the slope is steepest at roughly
3.15 ppm/°C — so a full 1 °C swing inside five minutes moves the unit by
~1 ms. Outdoor air rarely does that.

**The receiver's own drift cancels.** The model is expressed in receiver
ticks, so a receiver running 20 ppm fast simply measures every
transmitter as 20 ppm slow and still predicts correctly. Only the
receiver's rate *changes* leak into the residual, and it sits indoors at
a stable temperature.

> Timestamp arrivals from the RTC counter, not from `micros()`, which
> advances in 976 µs steps on this core and would put a millisecond of
> quantisation into every drift sample —
> [`lessons-learned/time-is-counted-in-ticks.md`](lessons-learned/time-is-counted-in-ticks.md).

## What the Receiver Spends

The RX window is the largest single item in the receiver's budget
(`hardware-architecture.md` §16.3). Armed time costs 16 mA, so at a
300 s cycle each millisecond of window is worth **0.053 µA**.

A window is `2 × guard + airtime`, and the guard is what the model
above buys down:

``` text
guard    window/unit   2 units   3 units   RX contribution (3 units)
------   -----------   -------   -------   -------------------------
  5 ms       15 ms       30 ms     46 ms            2.4 µA
 10 ms       25 ms       50 ms     76 ms            4.0 µA
 20 ms       45 ms       90 ms    136 ms            7.2 µA
 30 ms       65 ms      130 ms    196 ms           10.4 µA
```

The airtime is a version-1 outdoor packet: four preamble bytes, the
sync word sent twice (30/32-bit sync mode), the length byte, a 14-byte
payload and the CRC-16, as `firmware/shared/cc1101.cpp` configures them.

**Any of these rows takes the radio out of first place.** §16.3 sizes
the receiver with a 2 s placeholder window at ~107 µA, the largest
single item in its budget. A 10 ms guard over three units replaces that
with 4.0 µA and leaves the e-paper refresh (~80 µA) dominant by a factor
of twenty.

That the rows barely differ from each other is the point. What the guard
is worth is not the microamps between them; it is whether the receiver
stays in this table at all rather than falling back to acquisition,
which costs hours of runtime each time it happens. *Sizing the Window*,
below, is where that trade is made.

## When to Merge Windows

Separate windows are not automatically cheaper than one window spanning
every arrival. A coalesced window pays its guard once but stays armed
through the dead air between units; separate windows pay the guard per
unit but nothing in between. The crossover is exact and easy to state:

> **Wake separately while one unit's window is narrower than the gap
> between arrivals. Merge when it is not.**

At 50 ms between arrivals that puts the crossover at a 22.4 ms guard —
`2 × 22.4 + 5.2 = 50`. Below it, separate windows win by more the more units
there are; above it, coalescing wins by the same margin. Both sides of
that line are one arithmetic comparison at run time, so the receiver
does not have to choose in advance: it computes the cheapest cover for
whatever set of arrival times it is currently predicting.

Waking twice instead of once costs almost nothing. CC1101 SLEEP→RX is
~240 µs, and a few milliseconds of MCU wake path at ~6 mA — a firmware
estimate, like the rest of §16.4's active column — puts an extra window
at under 0.1 µA per cycle, well over an order of magnitude below the
window it opens. The merge decision can therefore be made on window
widths alone, ignoring the per-wake overhead.

## Staggered Intervals Keep Units Apart

Free-running units can drift into each other, and with no reverse
channel **nothing can separate them**. Two transmitters that happen to
share a crystal frequency closely enough could overlap for weeks and one
of them would simply be lost.

Give each unit a **different nominal interval** — 300 s, 301 s, 302 s.
One second in 300 is 3333 ppm, which swamps any clock drift by two
orders of magnitude, so the units slide past each other at a fixed,
predictable rate no temperature can stall. Two units one second apart
cross once every ~25 h and cost at most a packet or two out of the 288
each unit sends per day.

This is why there is no slot table. Arrival times are not allocated;
they are whatever each unit's free-running clock produces, and packets
are identified by device ID rather than by which window they landed in
— so a collision cannot corrupt the wrong unit's model. The interval
comes from the same per-unit source as the device ID, so it costs no new
mechanism.

## Sizing the Window — Measured, Not Assumed

The guard is an **output of the running system, not a constant**. The
receiver already has a drift sample per unit per cycle — the difference
between the predicted instant and the actual one — and sizing the window
from those samples beats any figure chosen in advance: it converges on
the shortest safe value and adapts as cells age, as units are replaced,
and as the seasons move the crystals around.

The control law is asymmetric, because the two errors cost very
different amounts. Narrowing too far loses a unit and triggers a
re-acquisition worth hours of receiver runtime; leaving the window
slightly wide costs a fraction of a microamp. So **widen immediately,
narrow slowly** — open the guard the moment a packet lands near an edge
or goes missing, and contract only on sustained evidence, never below
the largest error recently observed.

**Wake-path jitter is the term that could break this**, and it is
unmeasured. If a transmitter's path from RTC interrupt to `STX` strobe
is not constant-time, its variability lands directly in the guard, and
no amount of modelling compensates for it. Characterise it before
tightening any window. It is the one term that would push the guard past
22 ms and make coalescing the better strategy again.

The transmitter keeps that path constant by construction. Its wake
deadlines are absolute — `D(0) + n × interval`, in RTC ticks — so the
work a cycle does cannot leak into the period. Within a cycle it
measures first, then sleeps until a **fixed offset after the deadline**,
and only then wakes the radio and strobes `STX`. A slow sensor read, a
retried I²C transfer or an attached USB host changes when the transmitter
finishes measuring, never when it transmits; what lies between the
deadline and the sync word is the radio's own wake, FIFO load and
~720 µs calibration, none of which depends on anything the cycle did.
The offset costs nothing, because the MCU sleeps through it, and it only
has to exceed the longest measurement path. The two alternatives each
lose something: transmitting the moment the reading is ready puts the
sensor's variable conversion time into every arrival, and transmitting
first and measuring afterwards makes every reading an interval old.
`hardware-architecture.md` §19 (*The Cycle in Firmware*) has the rest of
the cycle.

## Temperature Is a Free Predictor

The transmitters already send their own temperature every cycle, and the
crystal's coefficient is known. The receiver can therefore **predict**
each unit's rate change from the reading in the packet rather than only
discovering it afterwards by missing one.

That matters at the edges of the year: a guard trained on a mild
afternoon is too tight at dawn, and the purely reactive law above finds
that out by losing a packet. Feed-forward from a value the system
already transmits turns that miss into an anticipated widening. The
sensor is fitted, the coefficient is known, and no packet grows by a
byte.

Prediction carries more weight here than it would in a design with a
reverse channel, because it is the receiver's *only* tool: it cannot
correct a transmitter, only be in the right place when one speaks.

## Acquisition

Acquisition is what the receiver does when it has no usable model: first
boot, a unit that has been silent too long, or a transmitter that
rebooted and came back on a new phase. It is by far the most expensive
thing the receiver's radio ever does.

``` text
 5 min continuous RX = 1.33 mAh =  7 h of the receiver's normal running
20 min continuous RX = 5.33 mAh = 28 h of the receiver's normal running
```

Against a 4.56 mAh/day normal drain, a single 20-minute search costs
more than a day of runtime. Two rules follow, and both are load-bearing.

**Bound it, and back off between attempts.** A permanently dead unit
retriggers acquisition forever. At a 20-minute search once per hour the
receiver averages 5.3 mA and the AA pack is flat in **20 days**. So the
backoff escalates, and it ends at **every 6 h, by the user's choice of
2026-12-18**, so that a unit that comes back is found within 6 h rather
than within a day.

That costs something only while a unit stays silent. A search is the
5-minute row above, 1.33 mAh. Four a day add 5.3 mAh a day to the
4.56 mAh normal drain, about 2.2 times the normal rate: if the unit
stayed silent for good, the receiver's 1.5-year pack
(`hardware-architecture.md` §16.6) would last about 8 months. Once a day
would add 1.33 mAh, and the pack would last about 14 months. The silent
unit's column is boxed on the panel
([`receiver-display.md`](receiver-display.md), *Showing a Search*), so
in practice the cost lasts until someone notices.

**Wait out one full interval.** Every live unit speaks once within the
slowest unit's interval, whatever its phase, so listening that long —
301 s today, 302 s once the indoor unit exists, plus a guard — hears all
of them. That is the 5-minute row above: 1.33 mAh per search.

**A rebooted transmitter does not announce itself.** A burst of fast
packets after boot looks like a way to shorten the search, and is not
one. A burst packet proves the unit is alive but not when its steady
packets will land, so once the burst ends the receiver is back to
waiting out a full interval — unless the steady phase is made derivable
from the burst, which is new protocol at both ends. The two would rarely
meet anyway: a transmitter reboots because its cells were changed, and
its burst would be over long before the receiver stopped extrapolating
the old model (below); a receiver that reboots finds every transmitter
already on its steady interval. The most a burst could save is 1.33 mAh,
once per battery change.

**A model degrades gracefully, which is what keeps acquisition rare.** A
unit that goes quiet is not immediately unknown — the receiver can
extrapolate the model forward and widen in proportion to the gap:

``` text
silent for      dominant uncertainty              window needed
-------------   -------------------------------   -------------
1 cycle         per-cycle residual                    ~10 ms
12 cycles (1h)  rate-estimate error + weather       tens of ms
1 day           a day's temperature swing          a few seconds
no model        nothing to extrapolate from        a full interval
```

Even a day of absence is recovered with a window a hundred times cheaper
than a blind search. Full acquisition is only for a unit the receiver
has never heard, or one whose phase has genuinely moved.

**CC1101 Wake-on-Radio is worth evaluating here.** The chip can
duty-cycle its own receiver in hardware and raise GDO0 only on a valid
preamble, without waking the MCU at all (`hardware-architecture.md`
§18). With the tracking window down to single-digit microamps,
acquisition is what remains of the receiver's radio cost, and WOR
attacks exactly that.

## The First Tracker — Nominal Period, Fixed Guard

The first receiver firmware tracks with less than the sections above
describe, on purpose. It predicts each unit's next arrival from its
last one and the unit's **nominal** interval from the unit table
(`hardware-architecture.md` §19), and learns no period:

``` text
P = A + (k+1) × interval        window = P ± (k+1) × 100 ms
```

where A is the last arrival and k the packets missed since. What a
nominal period leaves uncorrected is one interval's worth of the two
crystals' offset, about 27 ms at worst per 300 s
(`hardware-architecture.md` §18). A fixed 100 ms guard covers that, and
keeps covering it after k misses, because the window grows as
(k+1) × 100 ms while the error grows as (k+1) × 27 ms.

**The period is not learned yet because a wrong estimate narrows a
window wrongly**, and a window wrongly narrow is the one error that
costs an acquisition (*Sizing the Window*). The nominal period is never
more than 27 ms per interval out, and that is known in advance. The
price is radio time: §18 puts a 100 ms guard at ~33 µA across three
units, against 4.0 µA at 10 ms.

**The arrival is the sync word's tick**, the RTC tick at which GDO0
rises, so nothing the receiver does after a packet — reading it out,
measuring the noise floor, logging — moves the model.

**Each residual is logged**: the arrival minus its prediction, in ticks.
That is the measurement *Sizing the Window* asks for before anything is
tightened, and the evidence for learning the period and adapting the
guard later. On the bench they sit at 0 or +1 tick
(`lessons-learned/rx-firmware-1214-bench.md`). GDO0 is still polled through every listen, at full CPU
current. Nothing is kept across a reboot, so every boot starts with one
search for every built unit (*Acquisition*).

The user chose predicted windows for the first receiver, correctness
ahead of power, on 2026-12-14.

### When a Listen Ends

A listen ends at its end, or when every unit it waits for has been
heard — never at a packet that fails the CRC, fails to decode, names a
unit not built, or comes from a unit it is not waiting for. The radio
returns at the first sync word of any packet, so without this rule a
stray early in a window would close it before the packet it was opened
for; the receiver re-arms instead, until the same end.

**Overlapping listens merge** into one, from the earlier start to the
later end, waiting for every unit of both. Two units on staggered
intervals cross every ~25 h (*Staggered Intervals*), so two windows on
top of each other are a case every receiver meets, not an edge.

**Packets are credited by unit ID**, whichever listen they land in, as
*Staggered Intervals* requires: unit 0's packet in unit 1's window
re-anchors unit 0 and leaves unit 1's window open.

**The log follows the listen.** Nothing is printed while a listen is
open, for the reason `hardware-architecture.md` §19 (*The Cycle in
Firmware*) gives for the transmitter's log: an attached serial monitor
must not move what the radio does.

### Missing, Searching, Backing Off

**Three misses in a row start a search** of one interval plus two
guards, which hears the unit whatever its phase (*Acquisition*). Until
then each miss only widens the next window, so a crossing or one lost
packet never costs a search, while a transmitter that rebooted onto a
new phase is searched after three empty windows and back within about
four intervals.

**A failed search backs off 1 h, then 4 h, then every 6 h**, each wait
counted from the end of the search that failed. That is the escalation
*Acquisition* requires, ending at four a day.

**A unit heard in any listen is tracked again**, its backoff cleared, so
a lost unit that lands in another unit's window or search is picked up
without waiting out its backoff.

**A falling sequence number is logged as a reboot**, with the reset
reason the packet carries (`hardware-architecture.md` §20). Tracking
needs nothing from it — the first arrival after a reboot restores it
either way — but the reason says whether the trip outside is for the
cells or the firmware.

## What Each End Stores

| | Survives reboot | Notes |
|---|---|---|
| Transmitter — device ID, interval | yes | it never learns them over the air, so they come from the image: the unit index compiled in, against the unit table (§20) |
| Transmitter — anything about the receiver | n/a | it knows nothing about the receiver and needs to know nothing |
| Receiver — per-unit period, phase, guard | yes, in flash | a valid model skips acquisition entirely |

A transmitter has no state to lose. That is the simplification: its
whole cycle is *wake on RTC → power the sensor rail → read → build
packet → transmit → sleep*, with no branch anywhere that depends on
something the receiver said.

## What This Design Gives Up

Three things, and they are real:

-   **No over-the-air configuration, ever.** Device IDs and intervals
    cannot be assigned or changed by the receiver, so identity is
    compiled in (§20), and changing a unit is a flashing job rather than
    a message.
-   **No "you were heard".** A transmitter cannot distinguish a working
    link from a dead receiver, a broken antenna, or a mistuned channel.
    In service this matters less than it sounds: the receiver is the
    device with the display, and it already knows which unit is missing.
    On the bench it costs the convenience of confirming a link from the
    transmitter's own serial log.
-   **No recovery path to a live unit.** If two units do collide
    persistently, or a unit's interval turns out to be wrong, nothing
    can be corrected remotely. Staggered intervals make the first case
    self-clearing; the second is a reflash.

Against that, a whole negotiation never has to be written at either end:
join requests, config packets, addressed replies, acquisition entered on
a packet type, two units requesting in lockstep, `IOCFG0` reconfigured
between sending and listening, and a receive path on a device that has
nothing to hear. The transmitter's ~0.73 µA saving is incidental —
§16.4 puts its life at the cells' shelf life rather than at the
circuit's drain, so those microamps buy no service interval at all.
**The firmware that never gets written is the prize.**

One consequence worth naming: the receiver has no transmit path at all,
so §20's unchecked 433 MHz duty-cycle question applies to the three
transmitters and to nothing else.

## Failure Modes That Must Be Handled

-   **Acquisition storm.** A permanently dead unit retriggers
    acquisition indefinitely. Backoff is mandatory; without it a single
    flat transmitter takes the receiver's pack down in weeks.
-   **Persistent collision.** Two units arriving together stay together
    unless their nominal intervals differ. Staggering the intervals is
    what makes a collision a crossing rather than a state.
-   **Transmitter reboot.** A free-running clock restarts at an
    arbitrary phase, so the receiver's prediction is void and the unit
    must be re-found by a full-interval search. Its period has not
    changed — same crystal, same nominal interval — so the first arrival
    restores tracking.
-   **Receiver reboot.** Elapsed time is not recoverable across a power
    cycle, so a stored phase is stale even though the stored *period* is
    still good. The receiver re-acquires; knowing each unit's period
    already narrows the search on the second and third units once the
    first is found.
-   **Silence that is not silence.** A unit heard weakly or
    intermittently should widen the guard, not be declared missing.
    Declaring too early buys an acquisition worth hours of runtime.

## Open Items

-   **The guard is deliberately not frozen.** It is derived by the
    receiver from observed residuals plus margin, per *Sizing the
    Window*, and taken as short as the evidence allows. Only the order
    of magnitude is settled: single-digit to low-tens of milliseconds.
    The first tracker holds it at 100 ms until its residual log says
    how far it can come down (*The First Tracker*).
-   **Transmitter wake-path jitter is unmeasured.** The firmware makes
    it small by construction (*Sizing the Window*); how small, and so
    how tight any window can usefully go, still needs a measurement
    before tightening.
-   **Whether the receiver feeds drift forward from the transmitted
    temperature**, or only reacts to observed arrivals.
-   **Wake-on-Radio for acquisition**, which is now where the receiver's
    remaining radio cost lives.
-   **Duty cycle.** The transmitters are ~0.0017 % duty at 5.2 ms per
    300 s, but the 433 MHz rules are still unchecked (§20).

## Where the Reasoning Lives

| Question | Section |
|---|---|
| How the first receiver tracks, ends a listen, and backs off | *The First Tracker*, above |
| What the receiver's panel shows, and when it refreshes | `receiver-display.md` |
| What the RX window costs, and what else is in the budget | `hardware-architecture.md` §16.3 |
| Whether to open one window per unit or merge them | `hardware-architecture.md` §18 |
| Drift figures and where they come from | `hardware-architecture.md` §18 |
| Why the transmitter is shelf-life-limited, not drain-limited | `hardware-architecture.md` §16.4 |
| Why extra cost is placed on the receiver | `hardware-architecture.md` §16.6 |
| What a packet must carry | `hardware-architecture.md` §20 |
| Why arrival timestamps must not come from `micros()` | `lessons-learned/time-is-counted-in-ticks.md` |
| Which pad carries GDO0 on each device | `transmitter-wiring.md`, `receiver-wiring.md` |
