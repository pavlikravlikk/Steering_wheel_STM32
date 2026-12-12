#include "Axis.hpp"

#include <cmath>

namespace ffb {

void AccelEstimator::reset() {
  prev_vel_dps_    = 0.0f;
  accum_dt_s_      = 0.0f;
  last_accel_dps2_ = 0.0f;
  last_seq_        = 0U;
  initialized_     = false;
}

float AccelEstimator::update(float vel_dps, uint32_t feedback_seq,
                             float tick_dt_s) {
  if (!std::isfinite(vel_dps) || !std::isfinite(tick_dt_s) ||
      tick_dt_s <= 0.0f) {
    return last_accel_dps2_;
  }

  accum_dt_s_ += tick_dt_s;
  if (accum_dt_s_ > kMaxDtSec) {
    accum_dt_s_ = kMaxDtSec;
  }

  if (!initialized_) {
    prev_vel_dps_    = vel_dps;
    last_seq_        = feedback_seq;
    accum_dt_s_      = 0.0f;
    last_accel_dps2_ = 0.0f;
    initialized_     = true;
    return 0.0f;
  }

  if (feedback_seq != last_seq_) {
    const float dt =
        (accum_dt_s_ > tick_dt_s * 0.5f) ? accum_dt_s_ : tick_dt_s;
    last_accel_dps2_ = (vel_dps - prev_vel_dps_) / dt;
    prev_vel_dps_    = vel_dps;
    last_seq_        = feedback_seq;
    accum_dt_s_      = 0.0f;
  }

  return last_accel_dps2_;
}

void Axis::configure(const PersistedConfig& cfg, float sample_rate_hz) {
  const float range = static_cast<float>(cfg.steering_range_deg);
  steering_range_deg_ = (range >= static_cast<float>(STEERING_RANGE_DEG_MIN) &&
                         range <= static_cast<float>(STEERING_RANGE_DEG_MAX))
                            ? range
                            : static_cast<float>(STEERING_RANGE_DEG_DEFAULT);
  invert_             = (cfg.invert_steering != 0U);
  softlock_stiffness_ =
      std::isfinite(cfg.softlock_stiffness) && cfg.softlock_stiffness >= 0.0f
          ? cfg.softlock_stiffness
          : 0.0f;
  softlock_damping_ =
      std::isfinite(cfg.softlock_damping) && cfg.softlock_damping >= 0.0f
          ? cfg.softlock_damping
          : 0.0f;

  vel_filter_.configureLowPass(cfg.vel_lpf_hz, sample_rate_hz);
  vel_filter_.reset(vel_dps_filtered_);

  if (std::isfinite(sample_rate_hz) && sample_rate_hz > 0.0f) {
    static constexpr float kTwoPi = 6.28318530718f;
    float a = 1.0f - std::expf(-kTwoPi * FAST_VEL_LPF_HZ / sample_rate_hz);
    if (a < 0.0f) {
      a = 0.0f;
    } else if (a > 1.0f) {
      a = 1.0f;
    }
    fast_vel_alpha_ = a;
  } else {
    fast_vel_alpha_ = 1.0f;
  }
  if (!std::isfinite(fast_vel_dps_)) {
    fast_vel_dps_ = 0.0f;
  }
}

void Axis::update(float pos_turns, float vel_turns_s) {
  if (!std::isfinite(pos_turns) || !std::isfinite(vel_turns_s)) {
    return;
  }

  raw_pos_turns_ = pos_turns;

  float logical_turns     = pos_turns - zero_offset_turns_;
  float logical_vel_turns = vel_turns_s;
  if (invert_) {
    logical_turns     = -logical_turns;
    logical_vel_turns = -logical_vel_turns;
  }

  pos_deg_          = logical_turns * 360.0f;
  raw_vel_dps_      = logical_vel_turns * 360.0f;
  vel_dps_filtered_ = vel_filter_.isConfigured()
                          ? vel_filter_.process(raw_vel_dps_)
                          : raw_vel_dps_;
  fast_vel_dps_ += fast_vel_alpha_ * (raw_vel_dps_ - fast_vel_dps_);
}

void Axis::setZeroCurrent() {
  setZeroOffset(raw_pos_turns_);
}

void Axis::setZeroOffset(float turns) {
  if (!std::isfinite(turns)) {
    return;
  }
  zero_offset_turns_ = turns;
  zeroed_            = true;
  pos_deg_ = (invert_ ? -(raw_pos_turns_ - zero_offset_turns_)
                      : (raw_pos_turns_ - zero_offset_turns_)) *
             360.0f;
}

float Axis::getNormalizedPos() const {
  const float half = 0.5f * steering_range_deg_;
  if (half <= 0.0f) {
    return 0.0f;
  }
  float norm = pos_deg_ / half;
  if (norm > 1.0f) {
    norm = 1.0f;
  } else if (norm < -1.0f) {
    norm = -1.0f;
  }
  return norm;
}

int16_t Axis::getHidAngle() const {
  const float scaled = getNormalizedPos() * 32767.0f;
  const float rounded =
      (scaled >= 0.0f) ? (scaled + 0.5f) : (scaled - 0.5f);
  int32_t val = static_cast<int32_t>(rounded);
  if (val > 32767) {
    val = 32767;
  } else if (val < -32767) {
    val = -32767;
  }
  return static_cast<int16_t>(val);
}

float Axis::computeSoftLockTorqueNm() const {
  const float half = 0.5f * steering_range_deg_;
  if (pos_deg_ > half) {
    const float pen = pos_deg_ - half;
    const float t =
        -softlock_stiffness_ * pen - softlock_damping_ * vel_dps_filtered_;
    return (t < 0.0f) ? t : 0.0f;
  }
  if (pos_deg_ < -half) {
    const float pen = pos_deg_ + half;
    const float t =
        -softlock_stiffness_ * pen - softlock_damping_ * vel_dps_filtered_;
    return (t > 0.0f) ? t : 0.0f;
  }
  return 0.0f;
}

float Axis::mapTorqueToMotor(float logical_torque_nm) const {
  if (!std::isfinite(logical_torque_nm)) {
    return 0.0f;
  }
  return invert_ ? -logical_torque_nm : logical_torque_nm;
}

} // namespace ffb
