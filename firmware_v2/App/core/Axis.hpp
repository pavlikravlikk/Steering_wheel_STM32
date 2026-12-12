#ifndef AXIS_HPP
#define AXIS_HPP

#include "BiquadFilter.hpp"
#include "persisted_config.hpp"

#include <cstdint>

namespace ffb {

class AccelEstimator {
public:
  void  reset();
  float update(float vel_dps, uint32_t feedback_seq, float tick_dt_s);
  float lastAccelDps2() const { return last_accel_dps2_; }

private:
  static constexpr float kMaxDtSec = 0.050f;

  float    prev_vel_dps_    = 0.0f;
  float    accum_dt_s_      = 0.0f;
  float    last_accel_dps2_ = 0.0f;
  uint32_t last_seq_        = 0U;
  bool     initialized_     = false;
};

class Axis {
public:
  void configure(const PersistedConfig& cfg, float sample_rate_hz);
  void update(float pos_turns, float vel_turns_s);

  void  setZeroCurrent();
  void  setZeroOffset(float turns);
  bool  isZeroed() const { return zeroed_; }
  float getZeroOffsetTurns() const { return zero_offset_turns_; }

  float   getAngleDeg() const { return pos_deg_; }
  float   getNormalizedPos() const;
  float   getVelocityDps() const { return vel_dps_filtered_; }
  float   getFastVelocityDps() const { return fast_vel_dps_; }
  float   getRawVelocityDps() const { return raw_vel_dps_; }
  int16_t getHidAngle() const;

  float computeSoftLockTorqueNm() const;
  float mapTorqueToMotor(float logical_torque_nm) const;

private:
  BiquadFilter vel_filter_;
  float        fast_vel_alpha_     = 1.0f;
  float        steering_range_deg_ = static_cast<float>(STEERING_RANGE_DEG_DEFAULT);
  float        softlock_stiffness_ = 0.05f;
  float        softlock_damping_   = 0.002f;
  bool         invert_             = false;

  float raw_pos_turns_     = 0.0f;
  float zero_offset_turns_ = 0.0f;
  bool  zeroed_            = false;

  float pos_deg_          = 0.0f;
  float raw_vel_dps_      = 0.0f;
  float vel_dps_filtered_ = 0.0f;
  float fast_vel_dps_     = 0.0f;
};

} // namespace ffb

#endif /* AXIS_HPP */
