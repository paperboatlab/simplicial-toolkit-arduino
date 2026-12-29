// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// A quadrature encoder on the two external interrupts: A on D2 or D3.
#include <avr/interrupt.h>
#include <util/atomic.h>

#include "simplicial.h"
#include "simplicial_board.h"

using namespace simplicial_board;

namespace {
Encoder* on[2];
}

Encoder::Encoder(uint8_t a, uint8_t b, uint16_t pulses_per_turn)
    : a_(a), b_(b), a_mask_(0), b_mask_(0), b_in_(nullptr),
      per_count_(3.14159265358979f / static_cast<float>(pulses_per_turn)),  // two counts a pulse
      count_(0), last_(0) {}

void Encoder::begin() {
  if (a_ != 2 && a_ != 3) return;
  inputPin(a_, true);
  inputPin(b_, true);
  a_mask_ = pinMask(a_);
  b_mask_ = pinMask(b_);
  b_in_ = pinRegister(b_);
  const uint8_t n = static_cast<uint8_t>(a_ - 2);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    on[n] = this;
    EICRA = static_cast<uint8_t>((EICRA & ~(3 << (2 * n))) | (1 << (2 * n)));  // both edges
    EIFR = static_cast<uint8_t>(1 << n);
    EIMSK |= static_cast<uint8_t>(1 << n);
  }
}

// A leading B counts up. Inlined into each interrupt: a call there would make it save twice the registers.
__attribute__((always_inline)) inline void Encoder::edge() {
  const bool a = PIND & a_mask_, b = *b_in_ & b_mask_;
  if (a != b)
    ++count_;
  else
    --count_;
}

float Encoder::angle() const {
  int32_t count;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { count = count_; }
  return static_cast<float>(count) * per_count_;
}

float Encoder::speed(float dt) {
  int32_t count;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { count = count_; }
  const int32_t moved = count - last_;
  last_ = count;
  return static_cast<float>(moved) * per_count_ / dt;
}

ISR(INT0_vect) { on[0]->edge(); }
ISR(INT1_vect) { on[1]->edge(); }
