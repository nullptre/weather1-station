# Scheduling Protocol — Joining, Slots and Time Sync

How a transmitter learns **when to speak**, and how it keeps speaking at
the right moment afterwards.

The receiver owns the schedule. A transmitter that has never been
configured says nothing useful until the receiver tells it its slot, its
interval, and where the cycle boundary is. This is a reverse channel —
receiver to transmitter — which the hardware already supports at no
cost: the CC1101 is a transceiver at both ends, and switching a GDO pin
between *packet sent* and *packet received* is one `IOCFG` register
write, not a wire (`transmitter-wiring.md`, `receiver-wiring.md`).

This document does not specify the packet format. `hardware-architecture.md`
§20 lists what a packet must carry.

## Why the Receiver Dictates the Schedule

The receiver serves every transmitter from **one** coalesced RX window,
and that window cannot be narrower than the spread of the slots inside
it (§18). Free-running transmitters would each need their own window, or
one window wide enough to contain three arbitrary phases. Neither is
affordable:

``` text
slot spread   guard   RX window   RX contribution   receiver runtime
-----------   -----   ---------   ---------------   ----------------
   2000 ms    100 ms    2200 ms        ~117 µA           ~1.5 yr
    100 ms     30 ms     160 ms          ~8 µA           ~3.1 yr
```

**The whole prize is in the second row.** The RX window is the largest
single item in the receiver's budget (§16.3), and packing the slots to
tens of milliseconds roughly doubles the receiver's battery life. A
schedule with second-scale spacing is worth almost nothing — it is
approximately what an unsynchronised system already costs.

**No spacing is frozen, and none should be.** The target is the shortest
the measurements allow, and the numbers above are there to show which
order of magnitude is worth arguing about — tens of milliseconds, not
seconds. What the value actually becomes is decided by the section
*Sizing the Window* below, on evidence rather than in advance.

## Where the Extra Cost Goes

Every choice in this protocol that could be paid by either device is
paid by the **receiver** — see `hardware-architecture.md` §16.6 for the
requirement and its justification. Concretely: the receiver does the
long listening, the receiver repeats itself, the receiver retries. A
transmitter is asked only for what nothing else can supply.

## The Join Sequence

``` text
RECEIVER                                    TRANSMITTER
                                            (no schedule: fresh boot,
                                             or config lost)
detects a transmitter is silent
  - N consecutive slots empty, or
  - own boot with no stored schedule
        |
        v
  ACQUISITION: continuous RX,               join request, repeated
  bounded, with backoff        <----------- every ~10 s with jitter
        |                                          |
        | recognises a join request                | brief RX window
        | (distinct packet type)                   | after each request
        v                                          v
  config packet, addressed to  -----------> adopts: cycle boundary,
  the requester's identity                  interval, slot offset,
        |                                   device ID
        | join is NOT complete yet                 |
        v                                          v
  hears the unit in its assigned <---------- normal transmission cycle
  slot -> join confirmed
```

Each step, and what it costs:

**1. Silence detection.** N consecutive empty slots for a known unit, or
the receiver's own boot with no usable stored schedule. On boot with a
stored schedule the receiver should try that schedule first — it is
free, and acquisition is not.

**2. Acquisition.** Continuous RX at 16 mA. This is expensive and its
cost is set by how long it runs:

``` text
5 min  continuous RX = 1.33 mAh =  7 h of the receiver's normal running
20 min continuous RX = 5.33 mAh = 28 h of the receiver's normal running
```

Against a 4.56 mAh/day normal drain, a single 20-minute acquisition
costs **more than a day of runtime**. Two rules follow, and both are
load-bearing:

-   **Bound it, and back off between attempts.** A transmitter that is
    genuinely dead retriggers this forever. At a 20-minute window once
    per hour the receiver averages 5.3 mA and the AA pack is flat in
    **20 days**. Backoff must escalate to something like once per 24 h
    and stay there.
-   **Make the window short by making the transmitter loud.** The
    receiver only has to listen long enough to catch one join request.
    At a 10 s request cadence that is ~15 s of listening, not 20
    minutes — **0.07 mAh instead of 5.33**. The long window is only
    required when the receiver must also learn which slots existing
    units already occupy, which takes one full transmission interval.

**3. Recognising the joiner.** A join request is a **distinct packet
type**, not merely a packet whose device ID is unrecognised. An
unrecognised ID is also what a corrupted packet and an unrelated 433 MHz
device look like, and acquisition is too expensive to enter on that
evidence.

**4. The transmitter's listening window.** After each join request the
transmitter opens a short RX window. Unconfigured, it can afford to be
generous — a request every 10 s with a 20 ms window, for half an hour,
costs 0.02 mAh, about 0.002 % of the pack.

**5. The config packet** carries the cycle boundary (the transmitter's
next transmit instant), the interval, the slot offset, and the device ID
if the receiver is assigning it. It is **addressed to the requester's
identity** — the factory `DEVICEID` serves, whatever is finally chosen
for device IDs (§20) — so that two units joining at once cannot both
take slot 0.

**6. Join is not complete until the unit is heard in its slot.** If the
config packet is lost, the receiver would otherwise believe the unit
configured while the unit is still requesting, and neither side would
recover until the next silence trigger. The receiver stays in
acquisition until it hears the unit transmit where it was told to.

## Staying in Sync — Once Is Not Enough

**A single sync at boot cannot hold a slot of tens of milliseconds.**
The two clocks drift apart continuously, and §18's own figures say how
fast:

``` text
relative drift        per 300 s cycle   eats a 25 ms slot   eats a 50 ms slot
-------------------   ---------------   -----------------   -----------------
40 ppm  (typical)          12 ms          2.1 cycles          4.2 cycles
                                          (~10 min)           (~21 min)
91 ppm  (cold unit)        27 ms          0.9 cycles          1.8 cycles
                                          (~5 min)            (~9 min)
```

A cold outdoor transmitter walks out of a 50 ms slot in about **nine
minutes**. Widening the slots to absorb a day of drift is not an option
— 7.9 s of drift accumulates over 24 h, which would mean second-scale
spacing and the ~117 µA window this protocol exists to avoid.

So the reverse channel must **recur**, not fire once. The cheapest form
is an immediate acknowledgement:

**The receiver replies to each packet it receives, in the same window it
was already awake for**, carrying the transmitter's measured timing
error. The transmitter opens a ~10 ms RX window straight after its own
transmission and applies the correction.

``` text
transmitter   CC1101 RX  16 mA x 10 ms per cycle    0.53 µA
              MCU awake   6 mA x 10 ms per cycle    0.20 µA
                                                   --------
                                                    0.73 µA  +12 % of 6.2 µA

receiver      CC1101 TX  34 mA x 4 ms x 3 units     1.36 µA  +0.7 % of 191 µA
              (already awake — no MCU cost)
```

**The 12 % costs the transmitter nothing real.** §16.4 puts a
transmitter's life at the cells' shelf life — roughly a decade — not at
the circuit's drain, and 24.9 years of arithmetic becoming 23.6 does not
change that. The larger share, as required, lands on the receiver.

The MCU term can be reduced by sleeping on GDO0 rather than spinning
through the window, which is worth doing but is not what makes the
number affordable.

That one window does three jobs at once, which is why it is worth its
12 %:

-   **Drift correction**, pinning the error to one cycle's worth
    (12–27 ms) instead of letting it accumulate.
-   **"You were heard."** Without it a transmitter cannot tell a working
    link from shouting into a dead receiver.
-   **A route to an already-configured unit.** Without it the receiver
    can only ever instruct units that are joining — so it could not
    re-pack slots, change the interval, or recover units that have
    drifted into each other.

If slot spacing has to go below the ~15 ms needed for a reply to fit
between slots, the alternative is a **single broadcast correction
packet** after the last slot closes, carrying a correction for every
unit. Each transmitter then sleeps from its own slot until the broadcast
and wakes for the same 10 ms, so the cost is unchanged. The per-slot
reply is preferred for being simpler: one wake, no second instant to
agree on.

## Sizing the Window — Measured, Not Assumed

The guard interval and the slot spacing are **outputs of the running
system, not constants**. The receiver already timestamps every arrival,
and the difference between the expected instant and the actual one is a
drift sample for that unit. Sizing the window from those samples beats
any figure chosen in advance: it converges on the shortest safe value,
and it adapts as cells age, as units are replaced, and as the seasons
move the crystals around.

The control law is asymmetric, because the two errors cost very
different amounts. Narrowing too far loses a unit and triggers an
acquisition worth a day of receiver runtime; leaving the window slightly
wide costs a few microamps. So **widen immediately, narrow slowly** —
open the guard the moment a packet lands near an edge or goes missing,
and contract only on sustained evidence, never below the largest error
recently observed.

### What actually sets the floor

Four terms, in the order they bind:

``` text
term                                       magnitude    notes
----------------------------------------   ----------   ----------------------
residual drift since the last correction    12-27 ms    dominant; §18's figures
reply turnaround, if replies sit between     ~12 ms     absent in the broadcast
  slots                                                   variant
packet airtime                                ~4 ms     20 bytes at 38.4 kbaud
transmitter wake-path jitter                unmeasured  RTC tick is 30.5 µs; the
                                                          rest is firmware
```

**Residual drift dominates, and it is the term the design can attack.**
Correcting a transmitter's *phase* each cycle still leaves it free to
accumulate a full cycle's worth of error before the next correction —
27 ms for a cold unit — so phase correction alone puts the floor at
roughly 30 ms however good the measurements are. Sending the measured
error back so the transmitter can correct its **tick rate** rather than
just its position collapses that residual toward the measurement noise,
and single-digit-millisecond slots stop being limited by drift at all.
This is the difference between "shortest we can schedule" and "shortest
possible", and it costs nothing but firmware.

The wake-path jitter term is unmeasured and could easily exceed the
others if the transmitter's path from RTC interrupt to `STX` strobe is
not constant-time. It should be characterised before any window is
tightened, because no amount of drift work compensates for a variable
wake path.

### Temperature is a free predictor

The transmitters already send their own temperature every cycle, and
§18 gives the crystal's parabolic coefficient — about
−0.035 ppm/°C² around a +25 °C turnover, which is what makes a −20 °C
unit run ~71 ppm slow. The receiver can therefore **predict** each
unit's drift from the temperature in the packet instead of only reacting
to it after the fact.

That matters at the edges of the year: a window trained on a mild
afternoon is too tight at dawn, and the purely reactive law above finds
that out by missing a packet. Feed-forward from a reading the system
already transmits turns that miss into an anticipated widening. The
sensor is fitted, the coefficient is known, and no packet grows by a
byte.

## What Each End Stores

| | Survives reboot | Notes |
|---|---|---|
| Transmitter — device ID, slot offset, interval | yes, in flash | avoids re-joining for a value that has not changed |
| Transmitter — **cycle phase** | **no** | a free-running clock restarts at an arbitrary phase, so a rebooted transmitter must re-join even though it remembers everything else |
| Receiver — the whole schedule and its unit table | yes, in flash | boot with a valid table skips acquisition entirely |

Phase being unpersistable is what makes a transmitter reboot a join
event rather than a resume.

## Failure Modes That Must Be Handled

-   **Acquisition storm.** A permanently dead unit retriggers
    acquisition indefinitely. Backoff is mandatory; without it a single
    flat transmitter takes the receiver's pack down in weeks.
-   **Simultaneous joins.** Two units powered up together request in
    lockstep, collide, and hear the same reply. Jitter on the request
    cadence, and addressing the config packet to a specific identity,
    are both required.
-   **Rebooted receiver, configured transmitters.** The units are
    speaking on their old schedule and are not listening for a new one.
    The receiver must **adopt what it hears** rather than reassign from
    a counter — otherwise it hands slot 0 to a unit that believes it is
    on slot 50, and pairs of units silently overlap. This is why the
    acquisition window must run for at least one full interval when the
    receiver has no stored table.
-   **Lost config packet.** Handled by rule 6 above: the receiver does
    not consider a unit joined until it hears it in its slot.
-   **A transmitter drifting out of its slot faster than expected.** The
    receiver sees the packet land near the window edge and can widen the
    guard temporarily rather than declare silence.

## Open Items

-   **Device ID assignment is not decided.** This protocol can assign
    IDs over the air, which would remove the strap pad and the
    compiled-in table §20 weighs, but nothing here depends on that
    choice — the config packet needs *an* identity to address, and the
    factory `DEVICEID` serves whether or not it is also the on-air ID.
-   **Slot spacing and guard interval are deliberately not frozen.** They
    are to be derived by the receiver from observed drift plus margin,
    per *Sizing the Window*, and taken as short as the evidence allows.
    Only the order of magnitude is settled: tens of milliseconds.
-   **Phase correction or frequency correction.** Phase alone leaves a
    ~30 ms floor under the slot spacing; disciplining the transmitter's
    tick rate removes it. The second is strictly better and strictly
    more firmware.
-   **Transmitter wake-path jitter is unmeasured**, and it caps how tight
    any window can usefully go. Characterise it before tightening.
-   **Whether the receiver predicts drift from the transmitted
    temperature**, or only reacts to observed arrivals.
-   **Backoff schedule is not specified**, only that one is required and
    roughly where it must end up.
-   **Silence detection threshold (N).** Larger N delays recovery,
    smaller N invites acquisition storms on ordinary RF flakiness.
-   **Duty cycle.** Join requests every 10 s are ~0.04 % duty at 4 ms
    airtime, and the per-cycle reply makes the receiver a transmitting
    device too. The 433 MHz duty-cycle rules are unchecked for every
    device in the system (§20).
-   **Carrier sense before a join request** would avoid stepping on a
    scheduled slot. The transmitters have no GDO2 fitted, but CS is
    readable over SPI from `PKTSTATUS`/`RSSI` while the MCU is awake,
    which it is during a join.

## Where the Reasoning Lives

| Question | Section |
|---|---|
| Why the RX window dominates the receiver's budget | `hardware-architecture.md` §16.3, §18 |
| Drift figures and where they come from | `hardware-architecture.md` §18 |
| Why the transmitter is shelf-life-limited, not drain-limited | `hardware-architecture.md` §16.4 |
| Why extra cost is placed on the receiver | `hardware-architecture.md` §16.6 |
| What a packet must carry | `hardware-architecture.md` §20 |
| Which pad carries GDO0 on each device | `transmitter-wiring.md`, `receiver-wiring.md` |
