#include "EffectsCalculator.hpp"

#include <cmath>

namespace ffb {
namespace {

float clampUnit(float v) {
  if (!std::isfinite(v)) {
    return 0.0f;
  }
  if (v < -1.0f) {
    return -1.0f;
  }
  if (v > 1.0f) {
    return 1.0f;
  }
  return v;
}

float clampRange(float v, float lo, float hi) {
  if (!std::isfinite(v)) {
    return 0.0f;
  }
  if (v < lo) {
    return lo;
  }
  if (v > hi) {
    return hi;
  }
  return v;
}

float clampMaxTorqueNm(float max_torque_nm) {
  if (!std::isfinite(max_torque_nm) || max_torque_nm < 0.0f) {
    return 0.0f;
  }
  if (max_torque_nm > MAX_TORQUE_NM_HARD_CEILING) {
    return MAX_TORQUE_NM_HARD_CEILING;
  }
  return max_torque_nm;
}

float computeEnvelopeScale(const EffectSlot& slot) {
  if (!slot.envelope.has_envelope) {
    return 1.0f;
  }

  const uint32_t t = slot.elapsed_ms;
  if (slot.envelope.attack_time_ms > 0U && t < slot.envelope.attack_time_ms) {
    const float start_lvl =
        static_cast<float>(slot.envelope.attack_level) / 10000.0f;
    const float frac =
        static_cast<float>(t) / static_cast<float>(slot.envelope.attack_time_ms);
    return clampRange(start_lvl + (1.0f - start_lvl) * frac, 0.0f, 1.0f);
  }

  if (slot.duration_ms != PidEffectPool::kInfiniteDuration &&
      slot.envelope.fade_time_ms > 0U &&
      slot.duration_ms > slot.envelope.fade_time_ms) {
    const uint32_t fade_start =
        static_cast<uint32_t>(slot.duration_ms - slot.envelope.fade_time_ms);
    if (t > fade_start) {
      const float end_lvl =
          static_cast<float>(slot.envelope.fade_level) / 10000.0f;
      const float frac = static_cast<float>(t - fade_start) /
                         static_cast<float>(slot.envelope.fade_time_ms);
      return clampRange(1.0f + (end_lvl - 1.0f) * frac, 0.0f, 1.0f);
    }
  }

  return 1.0f;
}

float evaluatePeriodicWave(EffectType type, float phase) {
  static constexpr float kTwoPi = 6.28318530718f;
  switch (type) {
  case EffectType::Sine:
    return std::sinf(kTwoPi * phase);
  case EffectType::Square:
    return (phase < 0.5f) ? 1.0f : -1.0f;
  case EffectType::Triangle:
    if (phase < 0.25f) {
      return 4.0f * phase;
    }
    if (phase < 0.75f) {
      return 2.0f - 4.0f * phase;
    }
    return 4.0f * phase - 4.0f;
  case EffectType::SawtoothUp:
    return 2.0f * phase - 1.0f;
  case EffectType::SawtoothDown:
    return 1.0f - 2.0f * phase;
  default:
    return 0.0f;
  }
}

float evaluateCondition(const ConditionParams& c, float metric) {
  const float cp   = static_cast<float>(c.cp_offset) / 10000.0f;
  const float db   = static_cast<float>(c.deadband) / 10000.0f;
  const float diff = metric - cp;

  if (diff > db) {
    const float coeff = static_cast<float>(c.pos_coeff) / 10000.0f;
    const float sat   = static_cast<float>(c.pos_sat) / 10000.0f;
    return clampRange(-coeff * (diff - db), -sat, sat);
  }
  if (diff < -db) {
    const float coeff = static_cast<float>(c.neg_coeff) / 10000.0f;
    const float sat   = static_cast<float>(c.neg_sat) / 10000.0f;
    return clampRange(-coeff * (diff + db), -sat, sat);
  }
  return 0.0f;
}

float computeDirectionProjectionX(const EffectSlot& slot) {
  static constexpr float kTwoPi = 6.28318530718f;
  const bool             dir_en = (slot.axes_direction_enable & 0x02U) != 0U;
  if (dir_en) {
    const uint16_t angle_cdeg = static_cast<uint16_t>(slot.direction_x % 36000U);
    const float    angle_rad =
        (static_cast<float>(angle_cdeg) / 36000.0f) * kTwoPi;
    return std::sinf(angle_rad);
  }
  const bool x_en = (slot.axes_direction_enable & 0x01U) != 0U;
  return x_en ? 1.0f : 0.0f;
}

float typeGainMultiplier(EffectType type, const PersistedConfig& cfg) {
  switch (type) {
  case EffectType::Constant:
  case EffectType::Ramp:
    return static_cast<float>(cfg.constant_gain) * 0.01f;
  case EffectType::Square:
  case EffectType::Sine:
  case EffectType::Triangle:
  case EffectType::SawtoothUp:
  case EffectType::SawtoothDown:
    return static_cast<float>(cfg.periodic_gain) * 0.01f;
  case EffectType::Spring:
    return static_cast<float>(cfg.spring_gain) * 0.01f;
  case EffectType::Damper:
  case EffectType::Inertia:
    return static_cast<float>(cfg.damper_gain) * 0.01f;
  case EffectType::Friction:
    return static_cast<float>(cfg.friction_gain) * 0.01f;
  default:
    return 0.0f;
  }
}

float selectLocalVelDps(const MotionState& motion) {
  const float raw = motion.has_fast_vel ? motion.fast_vel_dps : motion.vel_dps;
  return std::isfinite(raw) ? raw : 0.0f;
}

float computeIdleSpringForce(const MotionState& motion,
                             const PersistedConfig& cfg, float master_gain,
                             float dev_gain) {
  const float idle = static_cast<float>(cfg.idle_spring) * 0.01f;
  if (idle <= 0.0f) {
    return 0.0f;
  }
  const float spring_g = static_cast<float>(cfg.spring_gain) * 0.01f;
  return clampUnit(-motion.pos_norm * idle * spring_g * master_gain * dev_gain);
}

void evaluatePoolForces(const PidEffectPool& pool, const MotionState& motion,
                        const PersistedConfig& cfg,
                        float& active_const_ramp_sum, float& active_other_sum,
                        float& dissipative_sum) {
  const float ffb_sign  = (cfg.invert_ffb != 0U) ? -1.0f : 1.0f;
  active_const_ramp_sum = 0.0f;
  active_other_sum      = 0.0f;
  dissipative_sum       = 0.0f;

  for (uint8_t id = 1U; id <= PidEffectPool::kMaxEffects; ++id) {
    const EffectSlot* slot = pool.getSlot(id);
    if (slot == nullptr || slot->state != EffectState::Playing) {
      continue;
    }
    if (slot->delay_elapsed_ms < slot->start_delay_ms) {
      continue;
    }

    const float env       = computeEnvelopeScale(*slot);
    const float slot_gain = static_cast<float>(slot->gain) / 255.0f;
    const float dir_x     = computeDirectionProjectionX(*slot);
    float       base      = 0.0f;

    switch (slot->type) {
    case EffectType::Constant:
      base = (static_cast<float>(slot->constant.magnitude) / 10000.0f) * env *
             dir_x * ffb_sign;
      break;

    case EffectType::Ramp: {
      const float s = static_cast<float>(slot->ramp.start_magnitude) / 10000.0f;
      const float e = static_cast<float>(slot->ramp.end_magnitude) / 10000.0f;
      float       t = 1.0f;
      if (slot->duration_ms != PidEffectPool::kInfiniteDuration &&
          slot->duration_ms > 0U) {
        t = clampRange(static_cast<float>(slot->elapsed_ms) /
                           static_cast<float>(slot->duration_ms),
                       0.0f, 1.0f);
      }
      base = (s + (e - s) * t) * env * dir_x * ffb_sign;
      break;
    }

    case EffectType::Square:
    case EffectType::Sine:
    case EffectType::Triangle:
    case EffectType::SawtoothUp:
    case EffectType::SawtoothDown: {
      const float period = (slot->periodic.period_ms > 0U)
                               ? static_cast<float>(slot->periodic.period_ms)
                               : 100.0f;
      const float phase_raw =
          static_cast<float>(slot->elapsed_ms) / period +
          static_cast<float>(slot->periodic.phase_cdeg) / 36000.0f;
      float phase = std::fmodf(phase_raw, 1.0f);
      if (phase < 0.0f) {
        phase += 1.0f;
      }
      const float amp =
          (static_cast<float>(slot->periodic.magnitude) / 10000.0f) * env;
      const float off = static_cast<float>(slot->periodic.offset) / 10000.0f;
      base = clampUnit(off + amp * evaluatePeriodicWave(slot->type, phase)) *
             dir_x * ffb_sign;
      break;
    }

    case EffectType::Spring:
      base = evaluateCondition(slot->condition, clampUnit(motion.pos_norm));
      break;

    case EffectType::Damper:
      base = evaluateCondition(
          slot->condition, clampRange(motion.vel_dps / 720.0f, -2.0f, 2.0f));
      break;

    case EffectType::Inertia:
      base = evaluateCondition(
          slot->condition,
          clampRange(motion.accel_dps2 / 3600.0f, -2.0f, 2.0f));
      break;

    case EffectType::Friction:
      base = evaluateCondition(
          slot->condition,
          clampRange(motion.vel_dps / FRICTION_VEL_RAMP_DPS, -1.0f, 1.0f));
      break;

    default:
      base = 0.0f;
      break;
    }

    const float weighted =
        base * slot_gain * typeGainMultiplier(slot->type, cfg);
    if (slot->type == EffectType::Constant || slot->type == EffectType::Ramp) {
      active_const_ramp_sum += weighted;
    } else if (slot->type == EffectType::Damper ||
               slot->type == EffectType::Friction ||
               slot->type == EffectType::Inertia) {
      dissipative_sum += weighted;
    } else {
      active_other_sum += weighted;
    }
  }
}

} // namespace

float EffectsCalculator::calculateNormalizedForce(
    const PidEffectPool& pool, const MotionState& motion,
    const PersistedConfig& cfg) const {
  if (!pool.actuatorsEnabled() || pool.isPaused()) {
    return 0.0f;
  }

  const float dev_gain    = static_cast<float>(pool.deviceGain()) / 255.0f;
  const float master_gain = static_cast<float>(cfg.master_gain) * 0.01f;

  if (pool.activeCount() == 0U) {
    return computeIdleSpringForce(motion, cfg, master_gain, dev_gain);
  }

  float active_const_ramp_sum = 0.0f;
  float active_other_sum      = 0.0f;
  float dissipative_sum       = 0.0f;
  evaluatePoolForces(pool, motion, cfg, active_const_ramp_sum, active_other_sum,
                     dissipative_sum);

  const float active_norm =
      clampUnit((active_const_ramp_sum + active_other_sum) * master_gain * dev_gain);
  const float diss_norm = clampUnit(dissipative_sum * master_gain * dev_gain);
  return clampUnit(active_norm + diss_norm);
}

void EffectsCalculator::evaluateNormalizedChannels(
    const PidEffectPool& pool, const MotionState& motion,
    const PersistedConfig& cfg, float dt_s, float& active_norm_out,
    float& diss_norm_out) {
  active_norm_out = 0.0f;
  diss_norm_out   = 0.0f;

  if (!pool.actuatorsEnabled() || pool.isPaused()) {
    smooth_const_ramp_ = 0.0f;
    return;
  }

  const float dev_gain    = static_cast<float>(pool.deviceGain()) / 255.0f;
  const float master_gain = static_cast<float>(cfg.master_gain) * 0.01f;

  if (pool.activeCount() == 0U) {
    smooth_const_ramp_ = 0.0f;
    active_norm_out    = computeIdleSpringForce(motion, cfg, master_gain, dev_gain);
    return;
  }

  float active_const_ramp_sum = 0.0f;
  float active_other_sum      = 0.0f;
  float dissipative_sum       = 0.0f;
  evaluatePoolForces(pool, motion, cfg, active_const_ramp_sum, active_other_sum,
                     dissipative_sum);

  float smoothed_const_ramp = active_const_ramp_sum;
  if (cfg.ffb_smooth > 0U && std::isfinite(dt_s) && dt_s > 0.0f) {
    static constexpr float kSmoothMaxTauSec = 0.015f;
    const float tau_s =
        clampRange(static_cast<float>(cfg.ffb_smooth) * 0.01f, 0.0f, 1.0f) *
        kSmoothMaxTauSec;
    const float alpha = 1.0f - std::expf(-dt_s / tau_s);
    smooth_const_ramp_ += alpha * (active_const_ramp_sum - smooth_const_ramp_);
    smoothed_const_ramp = smooth_const_ramp_;
  } else {
    smooth_const_ramp_ = active_const_ramp_sum;
  }

  active_norm_out =
      clampUnit((smoothed_const_ramp + active_other_sum) * master_gain * dev_gain);
  diss_norm_out = clampUnit(dissipative_sum * master_gain * dev_gain);
}

float EffectsCalculator::calculateNormalizedForce(const PidEffectPool& pool,
                                                  const MotionState&   motion,
                                                  const PersistedConfig& cfg,
                                                  float dt_s) {
  float active_norm = 0.0f;
  float diss_norm   = 0.0f;
  evaluateNormalizedChannels(pool, motion, cfg, dt_s, active_norm, diss_norm);
  return clampUnit(active_norm + diss_norm);
}

float EffectsCalculator::updateAntiOscTorqueNm(const MotionState&     motion,
                                               const PersistedConfig& cfg,
                                               float                  dt_s) {
  static constexpr float kOscVelThreshDps     = 15.0f;
  static constexpr float kOscWindowSec        = 0.85f;
  static constexpr float kOscMinHalfPeriodSec = 0.04f;
  static constexpr float kOscDecayHoldSec     = 0.35f;
  static constexpr float kOscAttackTauSec     = 0.045f;
  static constexpr float kOscReleaseTauSec    = 0.30f;
  static constexpr float kOscQuadRefDps       = 220.0f;
  static constexpr float kOscQuadCoeff        = 0.55f;
  static constexpr float kOscViscRefDps       = 100.0f;
  static constexpr float kOscViscCoeff        = 1.35f;

  const float gain =
      clampRange(static_cast<float>(cfg.anti_osc) * 0.01f, 0.0f, 1.0f);
  const float vel = selectLocalVelDps(motion);

  if (gain <= 0.0f) {
    osc_last_dir_    = 0;
    osc_reversals_   = 0U;
    osc_since_rev_s_ = 0.0f;
    osc_level_       = 0.0f;
    return 0.0f;
  }

  if (std::isfinite(dt_s) && dt_s > 0.0f) {
    osc_since_rev_s_ = std::fminf(osc_since_rev_s_ + dt_s, 10.0f);

    int8_t cur_dir = 0;
    if (vel > kOscVelThreshDps) {
      cur_dir = 1;
    } else if (vel < -kOscVelThreshDps) {
      cur_dir = -1;
    }

    if (cur_dir != 0) {
      if (osc_last_dir_ != 0 && cur_dir != osc_last_dir_) {
        if (osc_since_rev_s_ >= kOscMinHalfPeriodSec &&
            osc_since_rev_s_ <= kOscWindowSec) {
          if (osc_reversals_ < 10U) {
            ++osc_reversals_;
          }
        } else if (osc_since_rev_s_ > kOscWindowSec) {
          osc_reversals_ = 1U;
        }
        osc_since_rev_s_ = 0.0f;
        osc_last_dir_    = cur_dir;
      } else if (osc_last_dir_ == 0) {
        osc_last_dir_    = cur_dir;
        osc_since_rev_s_ = 0.0f;
      }
    }

    if (osc_since_rev_s_ > kOscWindowSec) {
      osc_reversals_ = 0U;
      osc_last_dir_  = cur_dir;
    }

    if (osc_reversals_ >= 2U && osc_since_rev_s_ <= kOscDecayHoldSec) {
      const float target = (osc_reversals_ >= 3U) ? 1.0f : 0.65f;
      const float a      = 1.0f - std::expf(-dt_s / kOscAttackTauSec);
      osc_level_ += a * (target - osc_level_);
    } else {
      const float a = 1.0f - std::expf(-dt_s / kOscReleaseTauSec);
      osc_level_ += a * (0.0f - osc_level_);
      if (osc_level_ < 1e-4f) {
        osc_level_ = 0.0f;
      }
    }
  }

  const float v_abs      = std::fabsf(vel);
  const float v_sign     = (vel >= 0.0f) ? 1.0f : -1.0f;
  const float q          = v_abs / kOscQuadRefDps;
  const float quad_norm  = -v_sign * clampRange(q * q * kOscQuadCoeff * gain, 0.0f, 1.0f);
  const float visc_norm  = clampUnit(-(vel / kOscViscRefDps) * kOscViscCoeff * gain * osc_level_);
  const float total_norm = clampUnit(quad_norm + visc_norm);

  return total_norm * clampMaxTorqueNm(cfg.max_torque_nm);
}

float EffectsCalculator::calculateTorqueNm(const PidEffectPool& pool,
                                           const MotionState&   motion,
                                           const PersistedConfig& cfg) const {
  const float cap = clampMaxTorqueNm(cfg.max_torque_nm);
  return calculateNormalizedForce(pool, motion, cfg) * cap;
}

float EffectsCalculator::calculateTorqueNm(const PidEffectPool& pool,
                                           const MotionState&   motion,
                                           const PersistedConfig& cfg,
                                           float dt_s) {
  const float cap = clampMaxTorqueNm(cfg.max_torque_nm);
  return calculateNormalizedForce(pool, motion, cfg, dt_s) * cap;
}

float EffectsCalculator::calculateBaseDamperTorqueNm(
    const MotionState& motion, const PersistedConfig& cfg) const {
  const float vel = selectLocalVelDps(motion);
  const float gain =
      clampRange(static_cast<float>(cfg.base_damper) * 0.01f, 0.0f, 1.0f);
  if (gain <= 0.0f) {
    return 0.0f;
  }
  const float norm = clampUnit(-(vel / BASE_DAMPER_VEL_REF_DPS) * gain);
  return norm * clampMaxTorqueNm(cfg.max_torque_nm);
}

float EffectsCalculator::calculateBaseFrictionTorqueNm(
    const MotionState& motion, const PersistedConfig& cfg) const {
  const float vel  = selectLocalVelDps(motion);
  const float gain = clampRange(static_cast<float>(cfg.base_friction) * 0.01f,
                                0.0f, static_cast<float>(BASE_FRICTION_MAX) * 0.01f);
  if (gain <= 0.0f) {
    return 0.0f;
  }
  const float vel_ramp = clampRange(vel / FRICTION_VEL_RAMP_DPS, -1.0f, 1.0f);
  const float norm     = clampUnit(-vel_ramp * gain);
  return norm * clampMaxTorqueNm(cfg.max_torque_nm);
}

float EffectsCalculator::combineWithSoftLock(float ffb_torque_nm,
                                             float softlock_torque_nm,
                                             const PersistedConfig& cfg) const {
  const float ffb = std::isfinite(ffb_torque_nm) ? ffb_torque_nm : 0.0f;
  const float sl  = std::isfinite(softlock_torque_nm) ? softlock_torque_nm : 0.0f;
  const float cap = clampMaxTorqueNm(cfg.max_torque_nm);
  return clampRange(ffb + sl, -cap, cap);
}

float EffectsCalculator::calculateTotalTorqueNm(
    const PidEffectPool& pool, const MotionState& motion,
    float softlock_torque_nm, const PersistedConfig& cfg) const {
  const float ffb_nm           = calculateTorqueNm(pool, motion, cfg);
  const float base_damper_nm   = calculateBaseDamperTorqueNm(motion, cfg);
  const float base_friction_nm = calculateBaseFrictionTorqueNm(motion, cfg);
  return combineWithSoftLock(ffb_nm + base_damper_nm + base_friction_nm,
                             softlock_torque_nm, cfg);
}

float EffectsCalculator::calculateTotalTorqueNm(
    const PidEffectPool& pool, const MotionState& motion,
    float softlock_torque_nm, const PersistedConfig& cfg, float dt_s) {
  const float anti_osc_nm = updateAntiOscTorqueNm(motion, cfg, dt_s);

  float active_norm = 0.0f;
  float diss_norm   = 0.0f;
  evaluateNormalizedChannels(pool, motion, cfg, dt_s, active_norm, diss_norm);

  const float cap    = clampMaxTorqueNm(cfg.max_torque_nm);
  const float ffb_nm = clampUnit(active_norm + diss_norm) * cap;
  const float base_damper_nm   = calculateBaseDamperTorqueNm(motion, cfg);
  const float base_friction_nm = calculateBaseFrictionTorqueNm(motion, cfg);
  return combineWithSoftLock(
      ffb_nm + base_damper_nm + base_friction_nm + anti_osc_nm,
      softlock_torque_nm, cfg);
}

float EffectsCalculator::applySlewRateLimit(float target_torque_nm, float dt_s,
                                            float max_slew_nm_s) {
  if (!std::isfinite(target_torque_nm)) {
    last_torque_nm_ = 0.0f;
    return 0.0f;
  }
  if (!std::isfinite(dt_s) || dt_s <= 0.0f ||
      !std::isfinite(max_slew_nm_s) || max_slew_nm_s <= 0.0f) {
    last_torque_nm_ = target_torque_nm;
    return target_torque_nm;
  }

  const float max_step = max_slew_nm_s * dt_s;
  const float delta    = clampRange(target_torque_nm - last_torque_nm_,
                                    -max_step, max_step);
  last_torque_nm_ += delta;
  return last_torque_nm_;
}

void EffectsCalculator::resetSlewState(float torque_nm) {
  last_torque_nm_ = std::isfinite(torque_nm) ? torque_nm : 0.0f;
}

void EffectsCalculator::resetSmoothState(float value) {
  smooth_const_ramp_ = std::isfinite(value) ? value : 0.0f;
  osc_last_dir_      = 0;
  osc_reversals_     = 0U;
  osc_since_rev_s_   = 0.0f;
  osc_level_         = 0.0f;
}

} // namespace ffb
