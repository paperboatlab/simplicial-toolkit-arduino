// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// Motor speed, written by hand as Simplicial writes the example's flow for the real pins: a knob on A0 sets the speed, a
// PID drives the motor through D9, and an encoder on D2 and D3 (408 pulses a turn) measures it.
#include "simplicial.h"
#include "pid.h"

const uint32_t PROGRAM = 0x3b9d52c7;
const float DT = 0.01f;  // one step every 10 ms

// values the computer can change while it runs
static float gain_k = 16.0f, pid_kp = 0.03f, pid_ki = 0.5f, pid_kd = 0.0f;
static float* const VALUES[] = {&gain_k, &pid_kp, &pid_ki, &pid_kd};
static float SIGNALS[2];  // the speed asked for, and the speed

static Encoder encoder(D2, D3, 408);
static Pid pid = {100.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, false};

void step(float) {
  const float encoder_speed = encoder.speed(DT);
  const float knob = analogIn(A0);
  const float gain = gain_k * knob;
  const float sum = gain - encoder_speed;
  const float u = pid.step(sum, pid_kp, pid_ki, pid_kd, DT);
  pwmOut(D9, u);
  SIGNALS[0] = gain;
  SIGNALS[1] = encoder_speed;
}

void setup() {
  encoder.begin();
  pwmPin(D9);
  computer.begin(PROGRAM, VALUES, 4, SIGNALS, 2);
  timer.every(DT);
}

void loop() {
  if (timer.due()) step(timer.seconds());
}
