// For the test programs: results measured once in setup(), sent as signals by every step; and pulses measured
// on a pin by its own pin-change interrupt, which fires on a bare board for a pin the chip drives itself.
#pragma once
#include <avr/interrupt.h>
#include <util/atomic.h>
#include <util/delay.h>

#include "simplicial.h"
#include "../../library/simplicial_board.h"  // the library's own, for what the tests time

namespace probe {

struct Pulses {
  volatile uint8_t* reg;
  uint8_t mask;
  volatile uint32_t first, last, rise, high;
  volatile uint16_t periods;
  volatile bool seen, level;
};
static Pulses pulses;

static inline void changed() {
  const uint32_t now = simplicial_board::micros();
  pulses.level = *pulses.reg & pulses.mask;
  if (pulses.level) {
    if (!pulses.seen)
      pulses.first = now, pulses.seen = true;
    else
      pulses.last = now, ++pulses.periods;
    pulses.rise = now;
  } else if (pulses.seen) {
    pulses.high += now - pulses.rise;
  }
}

// Watches `pin` for `ms` milliseconds. duty: its share of high time over whole periods; period in microseconds;
// width: the mean high time. All 0 when it didn't move.
struct Measured {
  float duty, period, width;
};
static inline Measured measure(uint8_t pin, uint16_t ms) {
  const uint8_t port = simplicial_board::pinPort(pin), mask = simplicial_board::pinMask(pin);
  volatile uint8_t* const select = port == 0 ? &PCMSK0 : port == 1 ? &PCMSK1 : &PCMSK2;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    pulses = {simplicial_board::pinRegister(pin), mask, 0, 0, 0, 0, 0, false, false};
    *select = mask;
    PCIFR = 7;
    PCICR = static_cast<uint8_t>(1 << port);
  }
  const uint32_t from = simplicial_board::millis();
  while (simplicial_board::millis() - from < ms) {
  }
  PCICR = 0;
  *select = 0;
  if (pulses.periods == 0) return {0, 0, 0};
  // when the last change seen was a fall, one high time more was counted than there are whole periods
  uint32_t high = pulses.high;
  if (!pulses.level) high -= pulses.high / (pulses.periods + 1);
  const float span = static_cast<float>(pulses.last - pulses.first);
  return {static_cast<float>(high) / span, span / pulses.periods, static_cast<float>(high) / pulses.periods};
}

}  // namespace probe
