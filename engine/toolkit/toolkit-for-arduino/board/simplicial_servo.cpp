// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// Hobby servos on Timer1's compare B: one pulse after the other, every 20 ms.
#include <avr/interrupt.h>
#include <util/atomic.h>

#include "simplicial.h"
#include "simplicial_board.h"

using namespace simplicial_board;

namespace {

const uint16_t FRAME = 40000;  // 20 ms in half microseconds; eight pulses of 2.4 ms fit in it

struct Pulse {
  volatile uint8_t* port;
  uint8_t mask;
  volatile uint16_t width;  // half microseconds, 0: no pulse yet
};
Pulse pulses[8];
uint8_t count;
uint8_t at;          // the pulse that is due next
uint16_t frame_from;

}  // namespace

Servo::Servo(uint8_t pin) : pin_(pin), index_(0xFF) {}

void Servo::begin() {
  if (count >= 8 || index_ != 0xFF) return;
  outputPin(pin_);
  index_ = count;
  pulses[count].port = pinRegister(pin_) + 2;
  pulses[count].mask = pinMask(pin_);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    ++count;
    if (!servo_timer) {
      servo_timer = true;
      TCCR1A = 0;  // pins 9 and 10 lose their PWM
      TIMSK1 = 0;
      startTimer1();
      frame_from = OCR1B = TCNT1 + 100;
      TIFR1 = _BV(OCF1B);
      if (!stopped) TIMSK1 |= _BV(OCIE1B);
    }
  }
}

void Servo::write(float deg) {
  if (index_ == 0xFF || deg != deg) return;  // not a number: stay where it is
  if (deg < 0.0f) deg = 0.0f;
  if (deg > 180.0f) deg = 180.0f;
  const uint16_t width = static_cast<uint16_t>(1088.0f + deg * (3712.0f / 180.0f) + 0.5f);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { pulses[index_].width = width; }
}

// Ends the pulse before and starts the next one; after the last, waits for the next frame. Each compare is set
// from the one before, not from the counter, so that the interrupt's own delay is in both ends of a pulse.
ISR(TIMER1_COMPB_vect) {
  const uint16_t due = OCR1B;
  if (at > 0) *pulses[at - 1].port &= static_cast<uint8_t>(~pulses[at - 1].mask);
  while (at < count && pulses[at].width == 0) ++at;
  if (at < count) {
    OCR1B = due + pulses[at].width;
    *pulses[at].port |= pulses[at].mask;
    ++at;
  } else {
    at = 0;
    frame_from += FRAME;
    OCR1B = frame_from;
  }
}
