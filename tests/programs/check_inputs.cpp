// The input blocks on a bare board, driving its own pins. Signals:
//  0 pull-up on D7, nothing wired      1 D8 driven low, read       2 D8 driven high, read
//  3 analog A1 driven low                 4 analog A1 driven high      5 D13 read back high, low (bits)
//  6 encoder angle after 360 quadrature periods forward (rad: 2π)      7 after 90 back (1.5π)
//  8 its speed over the 90 back, given as 0.1 s (-5π)                  9 cycles of one encoder edge
// 10..13 echo pulse made (µs) for 100, 1000, 10000, 30000            14..17 the distance read (m)
#include "probe.h"

const uint32_t PROGRAM = 0x494e5031;
const float DT = 0.02f;
static float* const VALUES[] = {nullptr};
static float SIGNALS[18];

static Encoder encoder(D2, D3, 360);
static Distance distance(D12, D4);

// whole quadrature periods on D2 (A) and D3 (B) by software, an edge every 20 µs: A leads B when forward
static void turn(uint16_t periods, bool forward) {
  const uint8_t a = _BV(2), b = _BV(3), lead = forward ? a : b, follow = forward ? b : a;
  for (uint16_t i = 0; i < periods; ++i) {
    PORTD |= lead;
    _delay_us(20);
    PORTD |= follow;
    _delay_us(20);
    PORTD &= static_cast<uint8_t>(~lead);
    _delay_us(20);
    PORTD &= static_cast<uint8_t>(~follow);
    _delay_us(20);
  }
}

void setup() {
  timer.every(DT);
  inputPin(D7, true);
  _delay_ms(1);
  SIGNALS[0] = digitalIn(D7);
  outputPin(D8);
  digitalOut(D8, false);
  _delay_us(10);
  SIGNALS[1] = digitalIn(D8);
  digitalOut(D8, true);
  _delay_us(10);
  SIGNALS[2] = digitalIn(D8);
  digitalOut(D8, false);

  outputPin(A1);
  digitalOut(A1, false);
  _delay_ms(1);
  SIGNALS[3] = analogIn(A1);
  digitalOut(A1, true);
  _delay_ms(1);
  SIGNALS[4] = analogIn(A1);
  digitalOut(A1, false);

  outputPin(D13);
  digitalOut(D13, true);
  _delay_us(10);
  uint8_t read = digitalIn(D13) ? 1 : 0;
  digitalOut(D13, false);
  _delay_us(10);
  if (!digitalIn(D13)) read |= 2;
  SIGNALS[5] = read;

  encoder.begin();
  PORTD &= static_cast<uint8_t>(~(_BV(2) | _BV(3)));
  DDRD |= _BV(2) | _BV(3);  // the program drives the encoder's pins itself
  _delay_ms(1);
  const float start = encoder.angle();  // taking the pins over moved it
  turn(360, true);
  SIGNALS[6] = encoder.angle() - start;
  encoder.speed(1.0f);
  turn(90, false);
  SIGNALS[7] = encoder.angle() - start;
  SIGNALS[8] = encoder.speed(0.1f);
  // the cost of an edge: the same turns with and without the interrupt, timed
  uint32_t from = simplicial_board::micros();
  turn(1000, true);
  const uint32_t with = simplicial_board::micros() - from;
  EIMSK = 0;
  from = simplicial_board::micros();
  turn(1000, true);
  const uint32_t without = simplicial_board::micros() - from;
  SIGNALS[9] = static_cast<float>(with - without) * 16.0f / 2000.0f;  // two edges of A a period

  distance.begin();
  PORTB &= static_cast<uint8_t>(~_BV(4));  // D12 is the trigger
  DDRD |= _BV(4);                          // the program makes the echo on D4
  const uint16_t lengths[4] = {100, 1000, 10000, 30000};
  for (uint8_t i = 0; i < 4; ++i) {
    _delay_ms(70);
    distance.metres();
    from = simplicial_board::micros();
    PORTD |= _BV(4);
    for (uint16_t n = lengths[i] / 10; n; --n) _delay_us(10);
    PORTD &= static_cast<uint8_t>(~_BV(4));
    SIGNALS[10 + i] = static_cast<float>(simplicial_board::micros() - from);
    _delay_us(100);
    SIGNALS[14 + i] = distance.metres();
  }
  computer.begin(PROGRAM, VALUES, 0, SIGNALS, 18);
}

void loop() {
  if (timer.due()) {
  }
}
