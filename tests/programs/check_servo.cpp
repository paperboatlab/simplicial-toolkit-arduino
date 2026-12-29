// Servos on D6 and D9, and what Timer1 then can't do. Signals:
// 0..2 pulse width in µs on D9 at 0, 90, 180 degrees; 3 their period in µs; 4 width on D6 at 90 (with D9
// pulsing too); 5 D10 high at any time after pwmOut(D10, 0.5) (0: PWM is off there); 6 duty of pwmOut(D5, 0.5).
#include "probe.h"

const uint32_t PROGRAM = 0x53525631;
const float DT = 0.02f;
static float* const VALUES[] = {nullptr};
static float SIGNALS[7];

static Servo nine(D9), six(D6);

void setup() {
  timer.every(DT);
  pwmPin(D10);  // before the servos: they take its timer away again
  pwmOut(D10, 0.5f);
  nine.begin();
  six.begin();
  const float degrees[3] = {0.0f, 90.0f, 180.0f};
  for (uint8_t i = 0; i < 3; ++i) {
    nine.write(degrees[i]);
    _delay_ms(50);
    const probe::Measured m = probe::measure(D9, 200);
    SIGNALS[i] = m.width;
    SIGNALS[3] = m.period;
  }
  six.write(90.0f);
  _delay_ms(50);
  SIGNALS[4] = probe::measure(D6, 200).width;
  pwmPin(D10);
  pwmOut(D10, 0.5f);
  bool high = false;
  for (uint32_t n = 0; n < 20000; ++n) high |= digitalIn(D10);
  SIGNALS[5] = high;
  pwmPin(D5);
  pwmOut(D5, 0.5f);
  _delay_ms(5);
  SIGNALS[6] = probe::measure(D5, 100).duty;
  computer.begin(PROGRAM, VALUES, 0, SIGNALS, 7);
}

void loop() {
  if (timer.due()) {
  }
}

ISR(PCINT0_vect) { probe::changed(); }
ISR(PCINT2_vect) { probe::changed(); }
