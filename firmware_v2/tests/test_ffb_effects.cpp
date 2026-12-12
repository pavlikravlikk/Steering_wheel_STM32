#include "EffectsCalculator.hpp"
#include "PidEffectPool.hpp"
#include "test_common.hpp"

using namespace ffb;

static PersistedConfig makeUnityGainConfig() {
  PersistedConfig cfg = makeDefaultConfig();
  cfg.master_gain     = 100U;
  cfg.constant_gain   = 100U;
  cfg.spring_gain     = 100U;
  cfg.damper_gain     = 100U;
  cfg.friction_gain   = 100U;
  cfg.periodic_gain   = 100U;
  cfg.base_damper     = 25U;
  cfg.base_friction   = 0U;
  cfg.ffb_smooth      = 0U;
  cfg.anti_osc        = 0U;
  return cfg;
}

static void testEffectPoolLifecycle() {
  PidEffectPool pool;
  uint8_t       ids[PidEffectPool::kMaxEffects]{};

  for (uint8_t i = 0U; i < PidEffectPool::kMaxEffects; ++i) {
    ids[i] = pool.allocate(EffectType::Constant);
    CHECK(ids[i] == static_cast<uint8_t>(i + 1U));
  }
  CHECK(pool.allocatedCount() == PidEffectPool::kMaxEffects);
  /* 25th allocation fails */
  CHECK(pool.allocate(EffectType::Constant) == 0U);

  /* Free and reuse slot 5 */
  CHECK(pool.freeSlot(5U));
  CHECK(pool.allocatedCount() == PidEffectPool::kMaxEffects - 1U);
  CHECK(pool.allocate(EffectType::Sine) == 5U);

  /* Start delay, duration, and 2-loop playback */
  EffectSlot* s = pool.getSlot(5U);
  CHECK(s != nullptr);
  s->start_delay_ms = 20U;
  s->duration_ms    = 50U;
  CHECK(pool.start(5U, 2U));
  CHECK(pool.activeCount() == 1U);

  pool.tick(10U); /* still in start delay */
  CHECK(s->delay_elapsed_ms == 10U);
  CHECK(s->elapsed_ms == 0U);

  pool.tick(30U); /* finishes 10ms remaining delay + 20ms active */
  CHECK(s->delay_elapsed_ms == 20U);
  CHECK(s->elapsed_ms == 20U);

  pool.tick(35U); /* crosses 50ms -> decrements loop to 1, elapsed=5 */
  CHECK(s->state == EffectState::Playing);
  CHECK(s->loops_remaining == 1U);
  CHECK(s->elapsed_ms == 5U);

  pool.tick(45U); /* finishes 2nd loop -> stops to Allocated */
  CHECK(s->state == EffectState::Allocated);
  CHECK(pool.activeCount() == 0U);

  /* startSolo stops other playing effects */
  CHECK(pool.start(1U, 1U));
  CHECK(pool.start(2U, 1U));
  CHECK(pool.activeCount() == 2U);
  CHECK(pool.startSolo(3U, 1U));
  CHECK(pool.activeCount() == 1U);
  CHECK(pool.getSlot(3U)->state == EffectState::Playing);
}

static void testConstantEnvelopeAndPeriodicMath() {
  PersistedConfig cfg = makeUnityGainConfig();
  cfg.max_torque_nm   = 1.0f;

  PidEffectPool     pool;
  EffectsCalculator calc;
  MotionState       motion{};

  /* Constant + Envelope */
  const uint8_t c_id = pool.allocate(EffectType::Constant);
  EffectSlot*   cs   = pool.getSlot(c_id);
  cs->constant.magnitude      = 10000;
  cs->duration_ms             = 100U;
  cs->envelope.has_envelope   = true;
  cs->envelope.attack_time_ms = 20U;
  cs->envelope.attack_level   = 0U;
  cs->envelope.fade_time_ms   = 20U;
  cs->envelope.fade_level     = 0U;
  CHECK(pool.start(c_id, 1U));

  pool.tick(10U); /* halfway through 20ms attack -> 0.5 Nm */
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), 0.5f, 1e-3f);
  pool.tick(40U); /* t=50ms plateau -> 1.0 Nm */
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), 1.0f, 1e-3f);
  pool.tick(40U); /* t=90ms halfway through fade -> 0.5 Nm */
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), 0.5f, 1e-3f);

  pool.stopAll();
  pool.freeAll();

  /* Sine wave (period=100ms, phase 0 at t=0 -> 0, t=25ms -> +1, t=75ms -> -1) */
  const uint8_t p_id = pool.allocate(EffectType::Sine);
  EffectSlot*   ps   = pool.getSlot(p_id);
  ps->periodic.magnitude = 5000U; /* 0.5 */
  ps->periodic.period_ms = 100U;
  CHECK(pool.start(p_id, 0U)); /* infinite loops */

  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-3f);
  pool.tick(25U);
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.5f, 1e-3f);
  pool.tick(50U);
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.5f, 1e-3f);
}

static void testConditionAndIdleSpring() {
  PersistedConfig cfg = makeUnityGainConfig();
  cfg.max_torque_nm   = 2.0f;
  cfg.idle_spring     = 50U; /* 50% idle centering */

  PidEffectPool     pool;
  EffectsCalculator calc;
  MotionState       motion{};

  /* No active effects -> idle spring pulls opposite to pos_norm */
  motion.pos_norm = 0.5f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.25f, 1e-4f);
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), -0.5f, 1e-4f);

  /* Spring with deadband and saturation */
  const uint8_t sp_id = pool.allocate(EffectType::Spring);
  EffectSlot*   sp    = pool.getSlot(sp_id);
  sp->condition.pos_coeff = 10000;
  sp->condition.neg_coeff = 10000;
  sp->condition.deadband  = 1000U; /* 0.1 */
  sp->condition.pos_sat   = 5000U; /* 0.5 */
  sp->condition.neg_sat   = 5000U;
  CHECK(pool.start(sp_id, 0U));

  motion.pos_norm = 0.05f; /* inside deadband -> 0 */
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-6f);

  motion.pos_norm = 0.4f; /* (0.4 - 0.1) = 0.3 -> -0.3 */
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.3f, 1e-4f);

  motion.pos_norm = -0.9f; /* saturated at +0.5 */
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.5f, 1e-4f);

  /* Damper opposes velocity */
  pool.stopAll();
  const uint8_t dp_id = pool.allocate(EffectType::Damper);
  EffectSlot*   dp    = pool.getSlot(dp_id);
  dp->condition.pos_coeff = 10000;
  dp->condition.neg_coeff = 10000;
  CHECK(pool.start(dp_id, 0U));

  motion.vel_dps = 360.0f; /* 360 / 720 = 0.5 -> -0.5 */
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.5f, 1e-4f);

  /* Master gain + actuators disabled */
  cfg.master_gain = 50U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.25f, 1e-4f);
  pool.setActuatorsEnabled(false);
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-6f);
}

static void testFrictionRampSoftLockAndSlew() {
  PersistedConfig cfg = makeUnityGainConfig();
  cfg.max_torque_nm   = 1.5f;
  cfg.base_damper     = 0U;
  cfg.base_friction   = 0U;

  PidEffectPool     pool;
  EffectsCalculator calc;
  MotionState       motion{};

  /* Friction smooth linear ramp across +/- FRICTION_VEL_RAMP_DPS (8 deg/s) */
  const uint8_t fr_id = pool.allocate(EffectType::Friction);
  EffectSlot*   fr    = pool.getSlot(fr_id);
  fr->condition.pos_coeff = 10000;
  fr->condition.neg_coeff = 10000;
  CHECK(pool.start(fr_id, 0U));

  motion.vel_dps = 0.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-6f);
  motion.vel_dps = 4.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.5f, 1e-4f);
  motion.vel_dps = -4.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.5f, 1e-4f);
  motion.vel_dps = 8.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -1.0f, 1e-4f);
  motion.vel_dps = 100.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -1.0f, 1e-4f);

  /* Soft-Lock applied AFTER master_gain (clamped only by max_torque_nm) */
  cfg.master_gain = 0U;
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), 0.0f, 1e-6f);
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, -1.2f, cfg), -1.2f, 1e-4f);
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, -3.5f, cfg), -1.5f, 1e-4f);

  pool.setActuatorsEnabled(false);
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 1.1f, cfg), 1.1f, 1e-4f);

  /* Optional slew-rate limiter */
  CHECK_NEAR(calc.applySlewRateLimit(1.0f, 0.004f, 0.0f), 1.0f, 1e-6f); /* disabled */
  calc.resetSlewState(0.0f);
  /* 25 Nm/s * 0.004s = 0.1 Nm per step */
  CHECK_NEAR(calc.applySlewRateLimit(0.5f, 0.004f, 25.0f), 0.1f, 1e-5f);
  CHECK_NEAR(calc.applySlewRateLimit(0.5f, 0.004f, 25.0f), 0.2f, 1e-5f);
  CHECK_NEAR(calc.applySlewRateLimit(-0.5f, 0.004f, 25.0f), 0.1f, 1e-5f);
  CHECK_NEAR(calc.applySlewRateLimit(std::nanf(""), 0.004f, 25.0f), 0.0f, 1e-6f);
}

static void testDirectionProjectionBaseDamperAndInvertFfb() {
  PersistedConfig cfg = makeUnityGainConfig();
  cfg.max_torque_nm   = 1.0f;
  cfg.base_damper     = 0U;
  cfg.base_friction   = 0U;

  PidEffectPool     pool;
  EffectsCalculator calc;
  MotionState       motion{};

  /* 1. Constant direction_x projection (DirEnable=1 vs DirEnable=0) */
  const uint8_t c_id = pool.allocate(EffectType::Constant);
  EffectSlot*   cs   = pool.getSlot(c_id);
  cs->constant.magnitude = 10000;
  CHECK(pool.start(c_id, 0U));

  /* DirEnable=1, X=0 (as sent by Linux hid-pidff) + 90 deg (0x4000) -> +1.0 */
  cs->axes_direction_enable = 0x02U;
  cs->direction_x           = 9000U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 1.0f, 1e-4f);

  /* DirEnable=1 + 270 deg (0xC000) -> -1.0 */
  cs->direction_x = 27000U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -1.0f, 1e-4f);

  /* DirEnable=1 + 0 deg / 180 deg -> 0.0 */
  cs->direction_x = 0U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-4f);
  cs->direction_x = 18000U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-4f);

  /* DirEnable=1 + 45 deg -> +sin(45 deg) = +0.7071 */
  cs->direction_x = 4500U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.70710678f, 1e-3f);

  /* DirEnable=0, X=1 (Cartesian 1-axis) -> +1.0 regardless of direction_x */
  cs->axes_direction_enable = 0x01U;
  cs->direction_x           = 27000U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 1.0f, 1e-4f);

  /* DirEnable=0, X=0 -> 0.0 */
  cs->axes_direction_enable = 0x00U;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-6f);

  /* 2. Ramp direction_x projection */
  pool.freeAll();
  const uint8_t r_id = pool.allocate(EffectType::Ramp);
  EffectSlot*   rs   = pool.getSlot(r_id);
  rs->duration_ms           = 100U;
  rs->ramp.start_magnitude  = 2000;
  rs->ramp.end_magnitude    = 8000;
  rs->axes_direction_enable = 0x02U;
  rs->direction_x           = 27000U; /* -1.0 */
  CHECK(pool.start(r_id, 1U));
  pool.tick(50U); /* midpoint = 0.5 -> -0.5 */
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.5f, 1e-3f);

  /* 3. Periodic direction_x projection */
  pool.freeAll();
  const uint8_t p_id = pool.allocate(EffectType::Sine);
  EffectSlot*   ps   = pool.getSlot(p_id);
  ps->periodic.magnitude    = 5000U;
  ps->periodic.offset       = 1000; /* +0.1 */
  ps->periodic.period_ms    = 100U;
  ps->axes_direction_enable = 0x02U;
  ps->direction_x           = 27000U; /* -1.0 */
  CHECK(pool.start(p_id, 0U));
  pool.tick(25U); /* sin = +1 -> 0.1 + 0.5 = 0.6 -> *-1.0 = -0.6 */
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.6f, 1e-3f);

  /* 4. Always-On Base Damper (180 deg/s ref) with empty pool, idle_spring, and master_gain=0 */
  pool.freeAll();
  cfg.base_damper   = 20U; /* 20% */
  cfg.base_friction = 0U;
  cfg.idle_spring   = 50U; /* 50% */
  cfg.master_gain   = 100U;
  cfg.max_torque_nm = 2.0f;
  motion.pos_norm   = 0.0f;
  motion.vel_dps    = 90.0f; /* 90/180 = 0.5 -> -0.5 * 0.2 * 2.0 = -0.2 Nm */
  CHECK_NEAR(calc.calculateBaseDamperTorqueNm(motion, cfg), -0.2f, 1e-4f);
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg), -0.2f, 1e-4f);

  motion.vel_dps = 180.0f; /* 180/180 = 1.0 -> -1.0 * 0.2 * 2.0 = -0.4 Nm */
  CHECK_NEAR(calc.calculateBaseDamperTorqueNm(motion, cfg), -0.4f, 1e-4f);

  /* High-speed linear scaling (680 deg/s at 25% & 2.5 Nm -> -(680/180)*0.25*2.5 = -2.361 Nm) */
  cfg.base_damper   = 25U;
  cfg.max_torque_nm = 2.5f;
  motion.vel_dps    = 680.0f;
  CHECK_NEAR(calc.calculateBaseDamperTorqueNm(motion, cfg),
             -(680.0f / 180.0f) * 0.25f * 2.5f, 1e-3f);
  /* Very high speed clamps cleanly at -max_torque_nm */
  motion.vel_dps = 1200.0f;
  CHECK_NEAR(calc.calculateBaseDamperTorqueNm(motion, cfg), -2.5f, 1e-4f);

  /* Restore 20%, 2.0 Nm, 90 deg/s for idle_spring + base_damper combined */
  cfg.base_damper   = 20U;
  cfg.max_torque_nm = 2.0f;
  motion.vel_dps    = 90.0f;
  motion.pos_norm   = 0.5f; /* idle = -0.25 * 2.0 = -0.5 Nm, total = -0.7 Nm */
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg), -0.7f, 1e-4f);

  /* Base damper remains active even when master_gain=0 or actuators disabled */
  cfg.master_gain = 0U;
  pool.setActuatorsEnabled(false);
  motion.pos_norm = 0.0f;
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg), -0.2f, 1e-4f);

  /* 5. axis.invert_ffb: flips Constant/Ramp/Periodic only; leaves Condition,
   * idle_spring, base_damper, base_friction, and Soft-Lock unchanged */
  pool.setActuatorsEnabled(true);
  cfg.master_gain = 100U;
  cfg.invert_ffb  = 1U;
  cfg.base_damper = 20U;
  cfg.idle_spring = 50U;
  motion.pos_norm = 0.5f;
  motion.vel_dps  = 90.0f;
  /* Empty pool -> idle_spring (-0.5 Nm) + base_damper (-0.2 Nm) = -0.7 Nm (NOT inverted) */
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg), -0.7f, 1e-4f);

  /* Constant +5000 (90 deg) with invert_ffb=1 -> -0.5 * 2.0 = -1.0 Nm,
   * plus base_damper (-0.2 Nm) = -1.2 Nm */
  const uint8_t c2 = pool.allocate(EffectType::Constant);
  EffectSlot*   cs2 = pool.getSlot(c2);
  cs2->constant.magnitude    = 5000;
  cs2->axes_direction_enable = 0x03U;
  cs2->direction_x           = 9000U;
  CHECK(pool.start(c2, 0U));
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), -1.0f, 1e-4f);
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, -0.3f, cfg), -1.5f, 1e-4f);

  /* Condition (Spring) is NOT inverted by invert_ffb=1 */
  pool.freeAll();
  const uint8_t sp_id = pool.allocate(EffectType::Spring);
  EffectSlot*   sp    = pool.getSlot(sp_id);
  sp->condition.pos_coeff = 10000;
  sp->condition.neg_coeff = 10000;
  CHECK(pool.start(sp_id, 0U));
  motion.vel_dps = 0.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), -0.5f, 1e-4f);
}

static void testBaseFrictionFastVelAndSmooth() {
  /* 1. Always-on base_friction with +/- 8 deg/s ramp, independent of pool/invert_ffb */
  PersistedConfig cfg = makeUnityGainConfig();
  cfg.max_torque_nm   = 2.0f;
  cfg.base_damper     = 0U;
  cfg.base_friction   = 10U; /* 10% -> +/-0.2 Nm saturation */

  PidEffectPool     pool;
  EffectsCalculator calc;
  MotionState       motion{};

  motion.vel_dps = 0.0f;
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), 0.0f, 1e-6f);
  motion.vel_dps = 4.0f;
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), -0.1f, 1e-4f);
  motion.vel_dps = -4.0f;
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), 0.1f, 1e-4f);
  motion.vel_dps = 8.0f;
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), -0.2f, 1e-4f);
  motion.vel_dps = 100.0f;
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), -0.2f, 1e-4f);
  motion.vel_dps = -100.0f;
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), 0.2f, 1e-4f);

  /* Active even when pool empty, master_gain=0, actuators disabled, invert_ffb=1 */
  cfg.master_gain = 0U;
  cfg.invert_ffb  = 1U;
  pool.setActuatorsEnabled(false);
  motion.vel_dps = 8.0f;
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg), -0.2f, 1e-4f);

  /* 2. fast_vel_dps isolation: local damper/friction use fast_vel_dps when has_fast_vel=true,
   * while HID Damper/Friction use vel_dps */
  pool.setActuatorsEnabled(true);
  cfg.master_gain   = 100U;
  cfg.invert_ffb    = 0U;
  cfg.base_damper   = 20U;
  cfg.base_friction = 10U;
  const uint8_t d_id = pool.allocate(EffectType::Damper);
  pool.getSlot(d_id)->condition.pos_coeff = 10000;
  pool.getSlot(d_id)->condition.neg_coeff = 10000;
  CHECK(pool.start(d_id, 0U));

  motion.vel_dps      = 0.0f;
  motion.fast_vel_dps = 180.0f;
  motion.has_fast_vel = true;
  /* HID Damper sees vel_dps=0 -> 0 Nm; base_damper (-0.4 Nm) + base_friction (-0.2 Nm) = -0.6 Nm */
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg), 0.0f, 1e-6f);
  CHECK_NEAR(calc.calculateBaseDamperTorqueNm(motion, cfg), -0.4f, 1e-4f);
  CHECK_NEAR(calc.calculateBaseFrictionTorqueNm(motion, cfg), -0.2f, 1e-4f);
  CHECK_NEAR(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg), -0.6f, 1e-4f);

  /* 3. fx.smooth (1st-order LPF on Constant/Ramp only) */
  pool.freeAll();
  cfg.base_damper   = 0U;
  cfg.base_friction = 0U;
  cfg.max_torque_nm = 1.0f;
  motion            = MotionState{};

  const uint8_t c_id = pool.allocate(EffectType::Constant);
  pool.getSlot(c_id)->constant.magnitude = 10000;
  CHECK(pool.start(c_id, 0U));

  /* ffb_smooth = 0 -> instant step to 1.0 Nm */
  cfg.ffb_smooth = 0U;
  calc.resetSmoothState(0.0f);
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg, 0.002f), 1.0f, 1e-4f);

  /* ffb_smooth = 50 (tau = 7.5 ms) at dt_s = 0.002 s -> alpha = 1 - exp(-0.002 / 0.0075) */
  cfg.ffb_smooth = 50U;
  calc.resetSmoothState(0.0f);
  const float expected_alpha = 1.0f - std::expf(-0.002f / 0.0075f);
  const float s1             = calc.calculateTorqueNm(pool, motion, cfg, 0.002f);
  CHECK_NEAR(s1, expected_alpha, 1e-4f);
  const float s2 = calc.calculateTorqueNm(pool, motion, cfg, 0.002f);
  CHECK(s2 > s1 && s2 < 1.0f);

  /* Ramp is also smoothed */
  pool.freeAll();
  calc.resetSmoothState(0.0f);
  const uint8_t r_id = pool.allocate(EffectType::Ramp);
  EffectSlot*   rs   = pool.getSlot(r_id);
  rs->duration_ms          = 100U;
  rs->ramp.start_magnitude = 10000;
  rs->ramp.end_magnitude   = 10000;
  CHECK(pool.start(r_id, 0U));
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg, 0.002f), expected_alpha,
             1e-4f);

  /* Periodic (Sine) and Condition (Spring) are NOT smoothed by fx.smooth */
  pool.freeAll();
  calc.resetSmoothState(0.0f);
  const uint8_t p_id = pool.allocate(EffectType::Sine);
  pool.getSlot(p_id)->periodic.magnitude = 5000U;
  pool.getSlot(p_id)->periodic.period_ms = 100U;
  CHECK(pool.start(p_id, 0U));
  pool.tick(25U); /* sin = +1 -> +0.5 Nm immediately */
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg, 0.002f), 0.5f, 1e-3f);

  /* Empty pool resets smooth state */
  pool.freeAll();
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg, 0.002f), 0.0f, 1e-6f);
  const uint8_t c2_id = pool.allocate(EffectType::Constant);
  pool.getSlot(c2_id)->constant.magnitude = 10000;
  CHECK(pool.start(c2_id, 0U));
  CHECK_NEAR(calc.calculateTorqueNm(pool, motion, cfg, 0.002f), expected_alpha,
             1e-4f);
}

static void testDissipativeSeparationAndAntiOscillation() {
  /* 1. Dissipative separation: high Constant gain clipping must NOT erase HID Damper */
  PersistedConfig cfg = makeDefaultConfig();
  cfg.max_torque_nm   = 3.0f;
  cfg.base_damper     = 0U;
  cfg.base_friction   = 0U;
  cfg.anti_osc        = 0U;

  PidEffectPool     pool;
  EffectsCalculator calc;
  MotionState       motion{};

  const uint8_t c_id = pool.allocate(EffectType::Constant);
  pool.getSlot(c_id)->constant.magnitude = 10000;
  CHECK(pool.start(c_id, 0U));

  const uint8_t d_id = pool.allocate(EffectType::Damper);
  pool.getSlot(d_id)->condition.pos_coeff = 10000;
  pool.getSlot(d_id)->condition.neg_coeff = 10000;
  CHECK(pool.start(d_id, 0U));

  /* At vel = 0: Constant (+1.0 * 1.86 * 1.88 -> clipped to +1.0) */
  motion.vel_dps = 0.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 1.0f, 1e-4f);

  /* At vel = 360 deg/s: Damper (-0.5 * 1.80 * 1.88 -> clipped to -1.0) subtracts from
   * clipped active +1.0 -> net force 0.0 instead of +1.0! */
  motion.vel_dps = 360.0f;
  CHECK_NEAR(calc.calculateNormalizedForce(pool, motion, cfg), 0.0f, 1e-4f);

  /* 2. Anti-oscillation: zero holding force loss at vel = 0 */
  pool.freeAll();
  cfg.anti_osc = 50U;
  const uint8_t c2_id = pool.allocate(EffectType::Constant);
  pool.getSlot(c2_id)->constant.magnitude = 2500; /* 0.25 * 1.86 * 1.88 = 0.8742 */
  CHECK(pool.start(c2_id, 0U));
  motion              = MotionState{};
  motion.has_fast_vel = true;
  calc.resetSmoothState(0.0f);
  const float hold_torque = calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, 0.002f);
  CHECK_NEAR(hold_torque, 0.25f * 1.86f * 1.88f * 3.0f, 1e-3f);
  CHECK_NEAR(calc.antiOscLevel(), 0.0f, 1e-6f);

  /* 3. Progressive quadratic braking: gentle at 60 deg/s, strong at 360 deg/s */
  pool.freeAll();
  calc.resetSmoothState(0.0f);
  motion.vel_dps      = 60.0f;
  motion.fast_vel_dps = 60.0f;
  motion.has_fast_vel = true;
  const float low_vel_t = std::fabsf(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, 0.002f));
  CHECK(low_vel_t < 0.03f * cfg.max_torque_nm);

  calc.resetSmoothState(0.0f);
  motion.vel_dps      = 360.0f;
  motion.fast_vel_dps = 360.0f;
  const float high_vel_t = std::fabsf(calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, 0.002f));
  CHECK(high_vel_t > 0.45f * cfg.max_torque_nm);

  /* 4. Pendulum reversal detector: single reversal stays 0, 3 rapid reversals ramp > 0.5,
   * then steady zero decays back near 0; resetSmoothState clears immediately. */
  calc.resetSmoothState(0.0f);
  const float dt = 0.002f;
  /* +120 deg/s for 150 ms -> 0 reversals */
  motion.fast_vel_dps = 120.0f;
  for (int i = 0; i < 75; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  CHECK_NEAR(calc.antiOscLevel(), 0.0f, 1e-6f);

  /* Single reversal (-120 deg/s for 150 ms) -> still osc_reversals == 1 -> level == 0 */
  motion.fast_vel_dps = -120.0f;
  for (int i = 0; i < 75; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  CHECK_NEAR(calc.antiOscLevel(), 0.0f, 1e-6f);

  /* Two more rapid reversals (+120 deg/s, then -120 deg/s) -> osc_level > 0.5 */
  motion.fast_vel_dps = 120.0f;
  for (int i = 0; i < 75; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  motion.fast_vel_dps = -120.0f;
  for (int i = 0; i < 75; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  CHECK(calc.antiOscLevel() > 0.5f);

  /* Pure damping guarantee: even while antiOscLevel() > 0.5f, active FFB holding
   * torque at vel = 0 remains 100.0% unattenuated! */
  const uint8_t c3_id = pool.allocate(EffectType::Constant);
  pool.getSlot(c3_id)->constant.magnitude = 2500;
  CHECK(pool.start(c3_id, 0U));
  motion.vel_dps      = 0.0f;
  motion.fast_vel_dps = 0.0f;
  const float hold_during_osc = calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  CHECK_NEAR(hold_during_osc, 0.25f * 1.86f * 1.88f * 3.0f, 1e-3f);
  pool.freeAll();

  /* Hold steady at 0 deg/s for 1.5 s -> decays back near 0 */
  motion.fast_vel_dps = 0.0f;
  for (int i = 0; i < 750; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  CHECK(calc.antiOscLevel() < 0.05f);

  /* Immediate reset on resetSmoothState */
  motion.fast_vel_dps = 120.0f;
  for (int i = 0; i < 50; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  motion.fast_vel_dps = -120.0f;
  for (int i = 0; i < 50; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  motion.fast_vel_dps = 120.0f;
  for (int i = 0; i < 50; ++i) {
    (void)calc.calculateTotalTorqueNm(pool, motion, 0.0f, cfg, dt);
  }
  CHECK(calc.antiOscLevel() > 0.3f);
  calc.resetSmoothState(0.0f);
  CHECK_NEAR(calc.antiOscLevel(), 0.0f, 1e-6f);
}

int main() {
  testEffectPoolLifecycle();
  testConstantEnvelopeAndPeriodicMath();
  testConditionAndIdleSpring();
  testFrictionRampSoftLockAndSlew();
  testDirectionProjectionBaseDamperAndInvertFfb();
  testBaseFrictionFastVelAndSmooth();
  testDissipativeSeparationAndAntiOscillation();
  std::printf("PASS: test_ffb_effects\n");
  return 0;
}
