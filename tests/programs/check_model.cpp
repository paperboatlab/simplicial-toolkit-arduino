// A program with a model behind its pins, shaped as Simplicial writes one: Simplicial's file stands for the pins' files
// and the values travel over the line. It reads a knob on A0, a button with a pull-up on D7, an encoder on D2 and D3
// and a distance sensor on D12 and D4, and writes a light on D9, a lamp on D8 and a servo on D10.
// Signals: what it read, and the µs the step took.
#include "probe.h"

const uint32_t PROGRAM = 0x4d4f444c;
const float DT = 0.02f;

// {how many it reads, the pins…, how many it writes, the pins…}: the values travel in this order
extern const uint8_t simplicial_pins[] = {5, A0, D7, D2, D3, D12, 3, D9, D8, D10};
float simplicial_values[8];

static float SIGNALS[6];
static Encoder encoder(D2, D3, 360);
static Distance distance(D12, D4);
static Servo servo(D10);

void step() {
  const uint32_t from = simplicial_board::micros();
  const float knob = analogIn(A0);
  const bool pressed = !digitalIn(D7);
  SIGNALS[0] = knob;
  SIGNALS[1] = pressed;
  SIGNALS[2] = encoder.angle();
  SIGNALS[3] = encoder.speed(DT);
  SIGNALS[4] = distance.metres();
  pwmOut(D9, knob);
  digitalOut(D8, pressed);
  servo.write(90.0f * knob);
  SIGNALS[5] = static_cast<float>(simplicial_board::micros() - from);
}

void setup() {
  inputPin(D7, true);
  pwmPin(D9);
  outputPin(D8);
  encoder.begin();
  distance.begin();
  servo.begin();
  computer.begin(PROGRAM, nullptr, 0, SIGNALS, 6);
  timer.every(DT);
}

void loop() {
  if (timer.due()) step();
}
