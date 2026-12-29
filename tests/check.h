// The tests' checks: a failure is printed and counted, the test goes on.
#pragma once
#include <cmath>
#include <cstdio>

inline int failures = 0;

#define CHECK(x)                                                        \
  do {                                                                  \
    if (!(x)) std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), ++failures; \
  } while (false)

#define CHECK_NEAR(a, b, tolerance)                                                                        \
  do {                                                                                                     \
    const double a_ = static_cast<double>(a), b_ = static_cast<double>(b);                                 \
    if (!(std::fabs(a_ - b_) <= static_cast<double>(tolerance)))                                           \
      std::printf("%s:%d: %s = %.9g, not %.9g within %g\n", __FILE__, __LINE__, #a, a_, b_,               \
                  static_cast<double>(tolerance)),                                                         \
          ++failures;                                                                                      \
  } while (false)
