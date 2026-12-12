#ifndef EFFECTS_CALCULATOR_HPP
#define EFFECTS_CALCULATOR_HPP

#include "PidEffectPool.hpp"
#include "persisted_config.hpp"

namespace ffb {

struct MotionState {
  float pos_norm     = 0.0f; /* -1.0 .. +1.0 */
  float vel_dps      = 0.0f;
  float fast_vel_dps = 0.0f;
  float accel_dps2   = 0.0f;
  bool  has_fast_vel = false;
};

class EffectsCalculator {
public:
  float calculateNormalizedForce(const PidEffectPool& pool,
                                 const MotionState&   motion,
                                 const PersistedConfig& cfg) const;
  float calculateNormalizedForce(const PidEffectPool& pool,
                                 const MotionState&   motion,
                                 const PersistedConfig& cfg, float dt_s);

  float calculateTorqueNm(const PidEffectPool& pool,
                          const MotionState&   motion,
                          const PersistedConfig& cfg) const;
  float calculateTorqueNm(const PidEffectPool& pool,
                          const MotionState&   motion,
                          const PersistedConfig& cfg, float dt_s);

  float calculateBaseDamperTorqueNm(const MotionState&     motion,
                                    const PersistedConfig& cfg) const;
  float calculateBaseFrictionTorqueNm(const MotionState&     motion,
                                      const PersistedConfig& cfg) const;

  float combineWithSoftLock(float ffb_torque_nm, float softlock_torque_nm,
                            const PersistedConfig& cfg) const;

  float calculateTotalTorqueNm(const PidEffectPool& pool,
                               const MotionState&   motion,
                               float                softlock_torque_nm,
                               const PersistedConfig& cfg) const;
  float calculateTotalTorqueNm(const PidEffectPool& pool,
                               const MotionState&   motion,
                               float                softlock_torque_nm,
                               const PersistedConfig& cfg, float dt_s);

  float applySlewRateLimit(float target_torque_nm, float dt_s,
                           float max_slew_nm_s);

  void  resetSlewState(float torque_nm = 0.0f);
  void  resetSmoothState(float value = 0.0f);
  float lastTorqueNm() const { return last_torque_nm_; }
  float antiOscLevel() const { return osc_level_; }

private:
  void evaluateNormalizedChannels(const PidEffectPool&   pool,
                                  const MotionState&     motion,
                                  const PersistedConfig& cfg, float dt_s,
                                  float& active_norm_out,
                                  float& diss_norm_out);
  float updateAntiOscTorqueNm(const MotionState&     motion,
                              const PersistedConfig& cfg, float dt_s);

  float   last_torque_nm_    = 0.0f;
  float   smooth_const_ramp_ = 0.0f;
  int8_t  osc_last_dir_      = 0;
  uint8_t osc_reversals_     = 0U;
  float   osc_since_rev_s_   = 0.0f;
  float   osc_level_         = 0.0f;
};

} // namespace ffb

#endif /* EFFECTS_CALCULATOR_HPP */
