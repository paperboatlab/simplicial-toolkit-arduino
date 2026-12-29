// PWM on every PWM pin, read back on the pin itself. Signals, for D3, D5, D6, D9, D10, D11:
// duty at 0.25, duty at 0.75, period in µs (18); then two words of bits, one per pin: low at 0 and at NaN,
// high at 1; then duty of 0.001 and 0.999 on D9.
#include "probe.h"

const uint32_t PROGRAM = 0x50574d31;
const float DT = 0.02f;
static float* const VALUES[] = {nullptr};
static float SIGNALS[24];

void setup() {
  timer.every(DT);
  const uint8_t pins[6] = {D3, D5, D6, D9, D10, D11};
  uint8_t low = 0, high = 0;
  for (uint8_t i = 0; i < 6; ++i) {
    const uint8_t pin = pins[i];
    pwmPin(pin);
    pwmOut(pin, 0.25f);
    _delay_ms(5);
    const probe::Measured a = probe::measure(pin, 100);
    pwmOut(pin, 0.75f);
    _delay_ms(5);
    const probe::Measured b = probe::measure(pin, 100);
    SIGNALS[3 * i] = a.duty;
    SIGNALS[3 * i + 1] = b.duty;
    SIGNALS[3 * i + 2] = a.period;
    pwmOut(pin, 0.0f);
    _delay_ms(5);
    bool was_high = false;
    for (uint16_t n = 0; n < 2000; ++n) was_high |= digitalIn(pin);
    pwmOut(pin, NAN);
    _delay_ms(5);
    for (uint16_t n = 0; n < 2000; ++n) was_high |= digitalIn(pin);
    if (!was_high) low |= static_cast<uint8_t>(1 << i);
    pwmOut(pin, 1.0f);
    _delay_ms(5);
    bool was_low = false;
    for (uint16_t n = 0; n < 2000; ++n) was_low |= !digitalIn(pin);
    if (!was_low) high |= static_cast<uint8_t>(1 << i);
    pwmOut(pin, 0.0f);
  }
  SIGNALS[18] = low;
  SIGNALS[19] = high;
  pwmOut(D9, 0.001f);
  _delay_ms(5);
  SIGNALS[20] = probe::measure(D9, 100).duty;
  pwmOut(D9, 0.999f);
  _delay_ms(5);
  SIGNALS[21] = probe::measure(D9, 100).duty;
  pwmOut(D9, 0.0f);
  computer.begin(PROGRAM, VALUES, 0, SIGNALS, 22);
}

void loop() {
  if (timer.due()) {
  }
}

ISR(PCINT0_vect) { probe::changed(); }
ISR(PCINT2_vect) { probe::changed(); }
