#include "features/weight_detector.h"
#include <cassert>
#include <cstdio>

static WeightDetector scale() { return WeightDetector(20, 6, 800); }

static void settle(WeightDetector& d, float grams, uint32_t t) {
  assert(!d.observe(grams, t));
  assert(!d.observe(grams, t + 100));
  assert(!d.observe(grams, t + 899));
  assert(d.observe(grams, t + 900));
}

int main() {
  float delta = 0;
  auto d = scale();
  settle(d, 350, 0);
  assert(d.confirm(350, delta) && delta == 350);
  settle(d, 275, 2000);
  assert(d.confirm(275, delta) && delta == -75);
  assert(!d.confirm(275, delta));  // Only one event per change.

  // A loaded container is tared while another change is pending.
  assert(!d.observe(400, 3000));
  assert(!d.observe(400, 3100));
  d.reset();
  assert(d.baseline() == 0);
  assert(!d.observe(0, 4000));
  assert(!d.observe(0, 5000));
  assert(!d.observe(0, 6000));
  settle(d, 20, 7000);
  assert(d.confirm(20, delta) && delta == 20);

  // A bump followed by a near-return must not drift the baseline.
  assert(!d.observe(150, 8000));
  assert(!d.observe(150, 8100));
  assert(!d.observe(21, 9000));
  assert(!d.observe(21, 10000));
  assert(!d.observe(21, 11000));
  assert(d.baseline() == 20);

  // Movement outside the band restarts the full window. Exactly 6 g is in band.
  assert(!d.observe(80, 12000));
  assert(!d.observe(80, 12100));
  assert(!d.observe(87, 12900));
  assert(!d.observe(93, 13000));
  assert(!d.observe(87, 13799));
  assert(d.observe(87, 13800));
  assert(!d.confirm(94, delta));  // Moved during the long average.
  assert(d.baseline() == 20);

  settle(d, 40, 14000);
  assert(!d.confirm(39.9f, delta));  // Final change below threshold.
  assert(d.baseline() == 20);
  settle(d, 0, UINT32_MAX - 500);  // millis() wraps during stability timing.
  assert(d.confirm(0, delta) && delta == -20);

  std::puts("Weight detector tests passed");
}
