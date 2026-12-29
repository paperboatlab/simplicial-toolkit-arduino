// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// Digital pins, analog inputs and PWM.
#include <util/atomic.h>

#include "simplicial.h"
#include "simplicial_board.h"

using namespace simplicial_board;

namespace {
uint8_t outputs[3];  // the output bits of ports B, C and D: what a stop clears
}  // namespace

namespace simplicial_board {

void outputsOff() {
  TCCR0A &= 0x0F, TCCR1A &= 0x0F, TCCR2A &= 0x0F;  // no PWM
  PORTB &= static_cast<uint8_t>(~outputs[0]);
  PORTC &= static_cast<uint8_t>(~outputs[1]);
  PORTD &= static_cast<uint8_t>(~outputs[2]);
  TIMSK1 &= static_cast<uint8_t>(~_BV(OCIE1B));  // no servo pulses
}

}  // namespace simplicial_board

void inputPin(uint8_t pin, bool pullup) {
  volatile uint8_t* const reg = pinRegister(pin);
  const uint8_t mask = pinMask(pin);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    reg[1] &= static_cast<uint8_t>(~mask);
    if (pullup)
      reg[2] |= mask;
    else
      reg[2] &= static_cast<uint8_t>(~mask);
  }
}

void outputPin(uint8_t pin) {
  volatile uint8_t* const reg = pinRegister(pin);
  const uint8_t mask = pinMask(pin);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    reg[2] &= static_cast<uint8_t>(~mask);
    reg[1] |= mask;
    outputs[pinPort(pin)] |= mask;
  }
}

bool digitalIn(uint8_t pin) { return (*pinRegister(pin) & pinMask(pin)) != 0; }

void digitalOut(uint8_t pin, bool on) {
  volatile uint8_t* const reg = pinRegister(pin);
  const uint8_t mask = pinMask(pin);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if (on && !stopped)
      reg[2] |= mask;
    else
      reg[2] &= static_cast<uint8_t>(~mask);
  }
}

float analogIn(uint8_t pin) {
  ADMUX = static_cast<uint8_t>(_BV(REFS0) | (pinBit(pin) & 7));  // against the board's 5 V
  ADCSRA = _BV(ADEN) | _BV(ADSC) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
  while (ADCSRA & _BV(ADSC)) {
  }
  return static_cast<float>(ADC) / 1023.0f;
}

void pwmPin(uint8_t pin) {
  outputPin(pin);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    // the whole mode and clock, whatever was set before (the Arduino app's core sets its own)
    if (pin == 5 || pin == 6) {
      TCCR0A = static_cast<uint8_t>((TCCR0A & 0xF0) | _BV(WGM01) | _BV(WGM00));
      TCCR0B = _BV(CS01) | _BV(CS00);
    } else if (pin == 3 || pin == 11) {
      TCCR2A = static_cast<uint8_t>((TCCR2A & 0xF0) | _BV(WGM21) | _BV(WGM20));
      TCCR2B = _BV(CS22);
    }
  }
  if (pin == 9 || pin == 10) startTimer1();
}

void pwmOut(uint8_t pin, float duty) {
  volatile uint8_t* control;
  uint8_t connect;
  const bool wide = pin == 9 || pin == 10;
  switch (pin) {
    case 3: control = &TCCR2A, connect = _BV(COM2B1); break;
    case 5: control = &TCCR0A, connect = _BV(COM0B1); break;
    case 6: control = &TCCR0A, connect = _BV(COM0A1); break;
    case 9: control = &TCCR1A, connect = _BV(COM1A1); break;
    case 10: control = &TCCR1A, connect = _BV(COM1B1); break;
    case 11: control = &TCCR2A, connect = _BV(COM2A1); break;
    default: return;
  }
  if (wide && servo_timer) return;
  // of every `steps` timer counts the pin is high for `count`, which the compare register holds less one.
  // Not a number is off; nothing and everything are a plain low and high, without a spike.
  const uint16_t steps = wide ? 2000 : 256;
  uint16_t count = 0;
  if (duty >= 1.0f)
    count = steps;
  else if (duty > 0.0f)
    count = static_cast<uint16_t>(duty * static_cast<float>(steps) + 0.5f);
  if (count == 0 || count >= steps) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { *control &= static_cast<uint8_t>(~connect); }
    digitalOut(pin, count != 0);
    return;
  }
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if (stopped) return;
    --count;
    switch (pin) {
      case 3: OCR2B = static_cast<uint8_t>(count); break;
      case 5: OCR0B = static_cast<uint8_t>(count); break;
      case 6: OCR0A = static_cast<uint8_t>(count); break;
      case 9: OCR1A = count; break;
      case 10: OCR1B = count; break;
      default: OCR2A = static_cast<uint8_t>(count); break;
    }
    *control |= connect;
  }
}
