// What comes from outside, for the emulator: every step of 10 ms it sends the encoder's angle and speed, the
// distance, pin 7 (pulled up) and A0 and A5.
#include "simplicial.h"

const uint32_t PROGRAM = 0x4f555431;
const float DT = 0.01f;
static float* const VALUES[] = {nullptr};
static float SIGNALS[6];

static Encoder encoder(2, 3, 360);
static Distance distance(12, 4);

void setup() {
  encoder.begin();
  distance.begin();
  inputPin(7, true);
  computer.begin(PROGRAM, VALUES, 0, SIGNALS, 6);
  timer.every(DT);
}

void loop() {
  if (timer.due()) {
    SIGNALS[0] = encoder.angle();
    SIGNALS[1] = encoder.speed(DT);
    SIGNALS[2] = distance.metres();
    SIGNALS[3] = digitalIn(7);
    SIGNALS[4] = analogIn(A0);
    SIGNALS[5] = analogIn(A5);
  }
}
