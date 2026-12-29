// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// HC-SR04 sensors: a 10 µs trigger, and the echo's length taken by the pin change interrupts.
#include <avr/interrupt.h>
#include <util/atomic.h>
#include <util/delay.h>

#include "simplicial.h"
#include "simplicial_board.h"

using namespace simplicial_board;

Distance* Distance::first_;

Distance::Distance(uint8_t trigger, uint8_t echo)
    : trigger_(trigger), echo_(echo), high_(false), asked_ms_(0), rose_us_(0), echo_us_(0), next_(nullptr) {}

void Distance::begin() {
  outputPin(trigger_);
  inputPin(echo_, false);
  asked_ms_ = millis() - 60;
  const uint8_t port = pinPort(echo_), mask = pinMask(echo_);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    next_ = first_;
    first_ = this;
    if (port == 0)
      PCMSK0 |= mask;
    else if (port == 1)
      PCMSK1 |= mask;
    else
      PCMSK2 |= mask;
    PCICR |= static_cast<uint8_t>(1 << port);
  }
}

float Distance::metres() {
  const uint32_t now = millis();
  if (now - asked_ms_ >= 60) {
    asked_ms_ = now;
    digitalOut(trigger_, true);
    _delay_us(10);
    digitalOut(trigger_, false);
  }
  uint32_t us;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { us = echo_us_; }
  return static_cast<float>(us) * 0.0001715f;  // 343 m/s, there and back
}

void Distance::edge() {
  const bool high = digitalIn(echo_);
  if (high == high_) return;  // another pin of the port changed
  high_ = high;
  if (high)
    rose_us_ = micros();
  else
    echo_us_ = micros() - rose_us_;
}

void Distance::changed(uint8_t port) {
  for (Distance* d = first_; d; d = d->next_)
    if (pinPort(d->echo_) == port) d->edge();
}

ISR(PCINT0_vect) { Distance::changed(0); }
ISR(PCINT1_vect) { Distance::changed(1); }
ISR(PCINT2_vect) { Distance::changed(2); }
