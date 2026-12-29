// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// Stands in for the PID of simplicial_math.h (the written programs' own header), for measuring this example: the
// sums of Simplicial's sampled PID, in float.
#pragma once

struct Pid {
  float n, u_min, u_max;  // the derivative's filter; the limits
  float i, d, before;     // what it keeps between steps
  bool started;

  float step(float e, float kp, float ki, float kd, float dt) {
    if (started) {
      const float tf = n > 0.0f ? 1.0f / n : 0.0f;
      d = (tf * d + kd * (e - before)) / (tf + dt);
    }
    before = e;
    started = true;
    const float raw = kp * e + i + d;
    float u = raw;
    if (u_min < u_max) u = u > u_max ? u_max : u < u_min ? u_min : u;
    if (!((raw - u) * ki * e > 0.0f)) i += ki * e * dt;  // no winding up beyond the limits
    return u;
  }
};
