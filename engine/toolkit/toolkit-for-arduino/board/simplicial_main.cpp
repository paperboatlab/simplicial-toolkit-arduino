// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// main() for a build without the Arduino app, which brings its own.
#ifndef ARDUINO
#include <avr/interrupt.h>

void setup();
void loop();

int main() {
  sei();
  setup();
  for (;;) loop();
}
#endif
