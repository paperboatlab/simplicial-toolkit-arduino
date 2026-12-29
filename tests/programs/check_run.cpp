// A run: a step every DT that can be made to take long, the light on while it steps, and, after a stop, the pins as
// the stop left them, kept in RAM and reported after the next restart. Values: 0 extra µs in each step (late); below 0, the program stops itself.
// Signals: 0 seconds, 1 step's time in µs (mean of the line: the last), 2 late steps, 3..5 the pins of ports B, C, D
// after the last stop, 6 why it was.
#include "probe.h"

const uint32_t PROGRAM = 0x52554e31;
#ifndef DT_MS
#define DT_MS 2
#endif
const float DT = DT_MS / 1000.0f;
#ifndef STOP_LATE
#define STOP_LATE false
#endif

static float extra;
static float* const VALUES[] = {&extra};
static float SIGNALS[7];

struct Kept {
  uint16_t mark;
  uint8_t b, c, d, why;
};
static Kept kept __attribute__((section(".noinit")));

void step(float t) {
  const uint32_t from = simplicial_board::micros();
  digitalOut(D13, true);
  pwmOut(D3, 0.5f);
  pwmOut(D5, 0.5f);
  pwmOut(D6, 0.5f);
  pwmOut(D9, 0.5f);
  pwmOut(D10, 0.5f);
  pwmOut(D11, 0.5f);
  digitalOut(D8, true);
  if (extra < 0) stopAll();
  for (uint32_t left = extra > 0 ? static_cast<uint32_t>(extra) / 10 : 0; left; --left) _delay_us(10);
  SIGNALS[0] = t;
  SIGNALS[1] = static_cast<float>(simplicial_board::micros() - from);
  SIGNALS[2] = timer.late();
}

void setup() {
  if (kept.mark == 0x5afe) SIGNALS[3] = kept.b, SIGNALS[4] = kept.c, SIGNALS[5] = kept.d, SIGNALS[6] = kept.why;
  kept.mark = 0;
  outputPin(D13);
  outputPin(D8);
  const uint8_t pins[6] = {D3, D5, D6, D9, D10, D11};
  for (uint8_t pin : pins) pwmPin(pin);
  computer.begin(PROGRAM, VALUES, 1, SIGNALS, 7);
  timer.every(DT, STOP_LATE);
}

void loop() {
  if (timer.due()) step(timer.seconds());
  if (simplicial_board::stopped && kept.mark != 0x5afe) {
    _delay_ms(20);  // any pulse or PWM would show by now
    uint8_t b = 0, c = 0, d = 0;
    for (uint16_t i = 0; i < 2000; ++i) b |= PINB, c |= PINC, d |= PIND;  // high at any moment counts
    kept = {0x5afe, b, c, d, simplicial_board::stopped};
  }
}
