#pragma once

#include <Arduino.h>

// --- Sense-only extras: IMU and microphone -----------------------------------
//
// This is the "Sense" board, which carries two chips the plain XIAO does not: an
// LSM6DS3TR-C 6-axis IMU and an MSM261D3526H1CPM PDM microphone. This firmware
// uses neither, and neither switches itself off.
//
// Each chip's supply comes straight off a GPIO pin — there is no load switch in
// between — so driving that pin LOW grounds the rail and the chip draws nothing.
// sense.cpp carries the evidence for that topology, the A/B procedure for
// measuring what it is worth, and the one schematic detail that could make the
// result come out backwards.
//
// Harmless on a plain XIAO: PIN_LSM6DS3TR_C_POWER and PIN_PDM_PWR are defined by
// all four nRF52840 variant headers, Sense and non-Sense alike, so the presence
// of the define says nothing about whether the chips are populated. Where they
// are not, P1.08 and P1.10 are simply unrouted and these calls drive two
// unconnected pins.

// Ground both supply rails. Call once, at the top of setup(): the rails float
// until this runs, and setup() is the earliest the sketch can act because
// initVariant() has already run by then. Deliberately not in the per-cycle
// sleep path — nothing here ever turns the chips back on, so once is enough.
//
// Built with -DSENSE_CHIPS_POWER_OFF=0 this is a no-op, which is the comparison
// case of the pull-up test documented in sense.cpp.
void senseChipsPowerOff();

// Print which of those two modes the running build is in. Separate from the
// call above because that one has to run long before the USB serial port is
// usable, and a saved boot log has to identify the measurement it belongs to.
void senseChipsReport();
