# Waveshare 4.2-inch e-Paper V2 — vendor SDK, vendored

Waveshare's own Arduino demo code for the panel this receiver carries, kept
here unmodified so a failure can be blamed on the hardware or the wiring
rather than on our transcription of the datasheet.

- Upstream: <https://github.com/waveshareteam/e-Paper>, `Arduino/epd4in2_V2/`
- Commit: `a794fbc39656b0f93938d1ffb3fdc77eaed9e9fc` (2026-08-19)
- Licence: MIT (driver, by Waveshare) and BSD-3-Clause (`font*.cpp`,
  `fonts.h`, by STMicroelectronics) — headers left in place in each file.

## The one local change

`epdif.h` — the four pin `#define`s. Upstream targets a Waveshare Arduino
demo shield (RST 8, DC 9, CS 10, BUSY 7); on the XIAO those numbers are the
CC1101's CSN and the SPI bus itself. They now name the receiver's actual pads
from [`_spec/receiver-wiring.md`](../../../../_spec/receiver-wiring.md):
RST `D1`, DC `D5`, CS `D3`, BUSY `D0`.

Nothing else is touched. In particular `Epd::ReadBusy()` still spins forever
with no timeout — that is upstream behaviour, and this build wants to observe
it rather than paper over it. `main.cpp` prints what it is about to do before
every call that can block, so the last line on the console names the stage
that hung.

## What was left behind

`epd4in2_V2.ino` (replaced by `../main.cpp`) and `imagedata.cpp` /
`imagedata.h` — 130 KB of demo artwork the hello-world image does not draw.
