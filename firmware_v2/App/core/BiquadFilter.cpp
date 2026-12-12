#include "BiquadFilter.hpp"

#include <cmath>

namespace ffb {

void BiquadFilter::configureLowPass(float cutoff_hz, float sample_rate_hz,
                                    float q) {
  if (!std::isfinite(cutoff_hz) || !std::isfinite(sample_rate_hz) ||
      !std::isfinite(q) || sample_rate_hz <= 0.0f || q <= 0.0f) {
    b0_         = 1.0f;
    b1_         = 0.0f;
    b2_         = 0.0f;
    a1_         = 0.0f;
    a2_         = 0.0f;
    z1_         = 0.0f;
    z2_         = 0.0f;
    configured_ = false;
    return;
  }

  const float max_cutoff = 0.45f * sample_rate_hz;
  float       fc         = cutoff_hz;
  if (fc < 0.1f) {
    fc = 0.1f;
  } else if (fc > max_cutoff) {
    fc = max_cutoff;
  }

  static constexpr float kTwoPi = 6.28318530718f;
  const float            omega  = kTwoPi * fc / sample_rate_hz;
  const float            sn     = std::sinf(omega);
  const float            cs     = std::cosf(omega);
  const float            alpha  = sn / (2.0f * q);

  const float raw_b0 = (1.0f - cs) * 0.5f;
  const float raw_b1 = 1.0f - cs;
  const float raw_b2 = raw_b0;
  const float raw_a0 = 1.0f + alpha;
  const float raw_a1 = -2.0f * cs;
  const float raw_a2 = 1.0f - alpha;

  const float inv_a0 = 1.0f / raw_a0;
  b0_                = raw_b0 * inv_a0;
  b1_                = raw_b1 * inv_a0;
  b2_                = raw_b2 * inv_a0;
  a1_                = raw_a1 * inv_a0;
  a2_                = raw_a2 * inv_a0;
  configured_        = true;
}

float BiquadFilter::process(float input) {
  if (!std::isfinite(input)) {
    return 0.0f;
  }
  if (!configured_) {
    return input;
  }

  const float y = b0_ * input + z1_;
  z1_           = b1_ * input - a1_ * y + z2_;
  z2_           = b2_ * input - a2_ * y;
  return y;
}

void BiquadFilter::reset(float initial_value) {
  if (!std::isfinite(initial_value) || !configured_) {
    z1_ = 0.0f;
    z2_ = 0.0f;
    return;
  }
  z2_ = (b2_ - a2_) * initial_value;
  z1_ = (b1_ - a1_) * initial_value + z2_;
}

} // namespace ffb
