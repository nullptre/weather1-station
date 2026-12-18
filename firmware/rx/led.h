#ifndef LED_H
#define LED_H

// The XIAO's own RGB LED. The board links led.cpp behind this header; the host
// tests link a fake that records each call (_spec/hardware-architecture.md
// §21). No Arduino types here for that reason.

// Light each colour or turn it off.
void ledSet(bool red, bool green, bool blue);

#endif  // LED_H
