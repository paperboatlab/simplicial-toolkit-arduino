// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// What the library's own files share. A written program doesn't include this.
#pragma once
#include <avr/io.h>
#include <stdint.h>

namespace simplicial_board {

extern volatile uint8_t stopped;  // why everything is off (simplicial_protocol.h), 0 while it runs
extern bool servo_timer;          // Timer1 counts freely for a Servo, so D9 and D10 give no PWM

void outputsOff();   // the pins' side: PWM, the ports and the servos' pulses, with interrupts off
void startTimer1();  // the millisecond tick, as servo_timer says
uint32_t millis();
uint32_t micros();

// Pins 0 to 7 are port D, 8 to 13 port B, A0 to A5 (14 to 19) port C. DDRx and PORTx follow PINx.
inline volatile uint8_t* pinRegister(uint8_t pin) { return pin < 8 ? &PIND : pin < 14 ? &PINB : &PINC; }
inline uint8_t pinBit(uint8_t pin) { return static_cast<uint8_t>(pin < 8 ? pin : pin < 14 ? pin - 8 : pin - 14); }
inline uint8_t pinMask(uint8_t pin) { return static_cast<uint8_t>(1 << pinBit(pin)); }
inline uint8_t pinPort(uint8_t pin) { return pin < 8 ? 2 : pin < 14 ? 0 : 1; }  // 0 for port B, 1 for C, 2 for D

}  // namespace simplicial_board
