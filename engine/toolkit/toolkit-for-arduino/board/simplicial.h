// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// The board's library for an Arduino Uno R3 (ATmega328P, 16 MHz): what a written program calls.
// Valid C++11, so that the Arduino app builds a kept sketch too. It needs no Arduino core and lives beside one.
//
// Values run from 0 to 1 at an analog pin and a PWM pin. Pins are D2 to D13 and A0 to A5: the numbers and names
// printed on the board, with D before a number.
//
// Timers: Timer1 keeps the time (one tick every millisecond) and drives PWM on D9 and D10 at 1 kHz. A Servo
// takes Timer1 for its pulses, so D9 and D10 then give no PWM. Timer0 drives PWM on D5 and D6, Timer2 on D3 and D11.
#pragma once
#include <math.h>
#include <stdint.h>

// In the Arduino app the board's library is installed from the ZIP beside a kept sketch (tools/library.sh writes both).
#ifdef ARDUINO
#include "simplicial_arduino.h"
#endif

#ifndef ARDUINO
const uint8_t A0 = 14, A1 = 15, A2 = 16, A3 = 17, A4 = 18, A5 = 19;
#endif
// The Arduino app's core for the Uno has A0 to A5 and no names with D, so these are here for a kept sketch too.
const uint8_t D2 = 2, D3 = 3, D4 = 4, D5 = 5, D6 = 6, D7 = 7, D8 = 8, D9 = 9, D10 = 10, D11 = 11, D12 = 12, D13 = 13;

// ---- time -------------------------------------------------------------------------------------------------------

const bool STOP_WHEN_LATE = true;

struct Timer {
  // A step every dt seconds: a whole number of milliseconds, 1 to 60000. A step that is still running when the
  // next one is due is late: counted, or with STOP_WHEN_LATE every output goes off at once.
  void every(float dt, bool stop_when_late = false);
  // True when a step is due. Call it again and again from loop(): it also serves the line to the computer, and
  // its next call after a step marks that step's end.
  bool due();
  // pure: a program that takes the time and doesn't use it, as most do, then has no call and no division for it
  __attribute__((pure)) float seconds() const;  // of the step that is due: its number times dt, the first at 0
  uint16_t late() const;                        // how many steps were late
};
extern Timer timer;

// Every output off, and the steps stop, until the board restarts.
void stopAll();

// ---- the computer -----------------------------------------------------------------------------------------------

const bool ALONE = true;

struct Computer {
  // program: which program this is. values: what the computer may change while it runs. signals: what it draws,
  // read after each step. Without ALONE the steps wait for the computer, and every output goes off when it isn't
  // heard for half a second; with ALONE (Upload, a kept sketch) the program runs by itself.
  void begin(uint32_t program, float* const* values, uint8_t value_count, const float* signals, uint8_t signal_count,
             bool alone = false);
};
extern Computer computer;

// ---- pins -------------------------------------------------------------------------------------------------------

void inputPin(uint8_t pin, bool pullup);
void outputPin(uint8_t pin);  // a digital output, low until written
void pwmPin(uint8_t pin);     // D3, D5, D6, D9, D10 or D11

float analogIn(uint8_t pin);  // A0 to A5: 0 at 0 V, 1 at 5 V; takes 0.15 ms
#define SIMPLICIAL_ANALOG_IN_US 150  // said for Simplicial, which waits as long when a model is behind the pins
bool digitalIn(uint8_t pin);  // true when the pin is high
void digitalOut(uint8_t pin, bool on);
void pwmOut(uint8_t pin, float duty);  // 0 is off, 1 is full

// A quadrature encoder. A must be D2 or D3 (they interrupt), B any other. Counts both edges of A.
class Encoder {
 public:
  Encoder(uint8_t a, uint8_t b, uint16_t pulses_per_turn);
  void begin();
  float angle() const;      // rad, from where it started
  float speed(float dt);    // rad/s since the call before; call it once a step
  void edge();              // by the interrupt
 private:
  uint8_t a_, b_, a_mask_, b_mask_;
  volatile uint8_t* b_in_;
  float per_count_;
  volatile int32_t count_;
  int32_t last_;
};

// A hobby servo on any pin from D2 to D13, or A0 to A5. Up to 8.
class Servo {
 public:
  explicit Servo(uint8_t pin);
  void begin();
  void write(float deg);  // 0 to 180 degrees: pulses of 0.544 to 2.4 ms every 20 ms; none before the first write
 private:
  uint8_t pin_, index_;
};

// An HC-SR04. It asks for a new echo at most every 60 ms and never waits for it.
class Distance {
 public:
  Distance(uint8_t trigger, uint8_t echo);
  void begin();
  float metres();  // the last echo; 0 before the first one
  static void changed(uint8_t port);  // by the pin change interrupts
 private:
  void edge();
  uint8_t trigger_, echo_;
  bool high_;
  uint32_t asked_ms_, rose_us_;
  volatile uint32_t echo_us_;
  Distance* next_;
  static Distance* first_;
};
