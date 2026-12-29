// The example's flow, timed: the same program, but what it sends is its step's time in µs and the RAM the stack
// never reached, in bytes.
#include "probe.h"

#define setup sketch_setup
#define loop sketch_loop
#include "../../examples/motor-speed/motor-speed.ino"
#undef setup
#undef loop

extern uint8_t __heap_start;
const uint8_t PAINT = 0xC5;

void setup() {
  for (volatile uint8_t* p = &__heap_start; p < reinterpret_cast<uint8_t*>(SP) - 16; ++p) *p = PAINT;
  sketch_setup();
}

void loop() {
  if (timer.due()) {
    const uint32_t from = simplicial_board::micros();
    step(timer.seconds());
    const uint32_t to = simplicial_board::micros();
    SIGNALS[0] = static_cast<float>(to - from);
    uint16_t free = 0;
    for (const uint8_t* p = &__heap_start; *p == PAINT; ++p) ++free;
    SIGNALS[1] = free;
  }
}
