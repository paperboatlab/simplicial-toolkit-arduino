// An uploaded program: the light blinks, with nobody listening. Signals: seconds since it started.
#include "simplicial.h"

const uint32_t PROGRAM = 0x424c4e4b;
const float DT = 0.05f;
static float* const VALUES[] = {nullptr};
static float SIGNALS[1];

void setup() {
  outputPin(D13);
  computer.begin(PROGRAM, VALUES, 0, SIGNALS, 1, ALONE);
  timer.every(DT);
}

void loop() {
  if (timer.due()) {
    const float t = timer.seconds();
    SIGNALS[0] = t;
    digitalOut(D13, fmodf(t, 1.0f) < 0.5f);
  }
}
