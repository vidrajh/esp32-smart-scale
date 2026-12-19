#pragma once

#include <math.h>
#include <stdint.h>

// All weights are in grams. The caller supplies averaged readings and a
// monotonic millisecond clock, so the same logic runs on the board and host.
class WeightDetector {
 public:
  WeightDetector(float threshold, float band, uint32_t windowMs)
      : threshold_(threshold), band_(band), windowMs_(windowMs) {}

  void reset() {
    baseline_ = 0;
    state_ = Idle;
  }

  float baseline() const { return baseline_; }

  // True requests a fresh, longer average for confirmation.
  bool observe(float reading, uint32_t now) {
    if (!isfinite(reading) || fabsf(reading - baseline_) < threshold_) {
      state_ = Idle;
      return false;
    }
    if (state_ == Idle || fabsf(reading - candidate_) > band_) {
      candidate_ = reading;
      state_ = Checking;
      return false;
    }
    if (state_ == Checking) {
      since_ = now;
      state_ = Timing;
    }
    if (now - since_ < windowMs_) return false;
    state_ = Confirming;
    return true;
  }

  // The load may have moved during the final average. A rejected change
  // must leave the baseline intact for the next measurement.
  bool confirm(float weight, float& delta) {
    if (state_ != Confirming) return false;
    state_ = Idle;
    if (!isfinite(weight) || fabsf(weight - candidate_) > band_ ||
        fabsf(weight - baseline_) < threshold_) return false;
    delta = weight - baseline_;
    baseline_ = weight;
    return true;
  }

 private:
  enum State { Idle, Checking, Timing, Confirming };
  const float threshold_;
  const float band_;
  const uint32_t windowMs_;
  State state_ = Idle;
  float baseline_ = 0;
  float candidate_ = 0;
  uint32_t since_ = 0;
};
