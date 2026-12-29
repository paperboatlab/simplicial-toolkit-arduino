// How much the line carries: NSIGNALS signals every step of DT_MS milliseconds. Signal i is step number + i.
#include "probe.h"

#ifndef NSIGNALS
#define NSIGNALS 28
#endif
#ifndef DT_MS
#define DT_MS 1
#endif

const uint32_t PROGRAM = 0x4c494e45;
const float DT = DT_MS / 1000.0f;
static float* const VALUES[] = {nullptr};
static float SIGNALS[NSIGNALS];

void setup() {
  computer.begin(PROGRAM, VALUES, 0, SIGNALS, NSIGNALS);
  timer.every(DT);
}

void loop() {
  static float count;
  if (timer.due()) {
    for (uint8_t i = 0; i < NSIGNALS; ++i) SIGNALS[i] = count + i;
    count += 1.0f;
  }
}
