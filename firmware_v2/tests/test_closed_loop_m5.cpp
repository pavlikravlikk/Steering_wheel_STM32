#include "Axis.hpp"
#include "CommandRouter.hpp"
#include "EffectsCalculator.hpp"
#include "PidEffectPool.hpp"
#include "SafetyFsm.hpp"
#include "test_common.hpp"

#include <cmath>

using namespace ffb;

namespace {

class MockStorage : public IStorage {
public:
  PersistedConfig stored     = makeDefaultConfig();
  int             save_calls = 0;

  bool load(PersistedConfig& out) override {
    out = stored;
    return true;
  }

  bool save(const PersistedConfig& cfg) override {
    stored = cfg;
    ++save_calls;
    return true;
  }
};

struct ClosedLoopHarness {
  PersistedConfig   cfg = makeDefaultConfig();
  Axis              axis;
  PedalProcessor    pedals;
  PidEffectPool     pool;
  EffectsCalculator calc;
  SafetyFsm         safety;
  AccelEstimator    accel_est;
  MotorFeedback     fb{};
  float             sample_rate_hz = 250.0f;
  float             last_logical_nm = 0.0f;
  float             last_motor_nm   = 0.0f;
  bool              usb_mounted     = true;
  bool              usb_suspended   = false;
  bool              ext_estop       = false;

  void init(float tick_hz = 250.0f) {
    sample_rate_hz = tick_hz;
    axis.configure(cfg, sample_rate_hz);
    pedals.configure(cfg);
    safety.configure(cfg);
    calc.resetSlewState(0.0f);
    calc.resetSmoothState(0.0f);
    accel_est.reset();

    fb.has_feedback   = true;
    fb.has_vbus       = true;
    fb.encoder_ready  = true;
    fb.vbus_volts     = 24.0f;
    fb.axis_error     = 0U;
    fb.pos_turns      = 0.0f;
    fb.vel_turns_s    = 0.0f;
    fb.last_rx_ms     = 100U;
    fb.feedback_rx_ms = 100U;
    fb.feedback_seq   = 1U;
  }

  SafetyActions step(uint32_t now_ms, float pos_turns, float vel_turns_s,
                     bool refresh_rx = true) {
    fb.pos_turns   = pos_turns;
    fb.vel_turns_s = vel_turns_s;
    if (refresh_rx) {
      fb.last_rx_ms     = now_ms;
      fb.feedback_rx_ms = now_ms;
      ++fb.feedback_seq;
    }

    const uint32_t dt_ms = static_cast<uint32_t>(1000.0f / sample_rate_hz);
    const float    dt_s  = 1.0f / sample_rate_hz;
    pool.tick(dt_ms);

    axis.update(fb.pos_turns, fb.vel_turns_s);
    const float vel_dps = axis.getVelocityDps();
    const float accel_dps2 =
        accel_est.update(vel_dps, fb.feedback_seq, dt_s);

    SafetyInputs in{};
    in.now_ms           = now_ms;
    in.usb_mounted      = usb_mounted;
    in.usb_suspended    = usb_suspended;
    in.motor            = fb;
    in.ext_estop_active = ext_estop;

    const SafetyActions actions = safety.update(in);
    if (actions.request_auto_zero) {
      axis.setZeroCurrent();
    }

    if (safety.state() == SystemState::ActiveFfb && !actions.force_zero_torque) {
      MotionState motion{};
      motion.pos_norm     = axis.getNormalizedPos();
      motion.vel_dps      = vel_dps;
      motion.fast_vel_dps = axis.getFastVelocityDps();
      motion.accel_dps2   = accel_dps2;
      motion.has_fast_vel = true;

      const float sl_nm      = axis.computeSoftLockTorqueNm();
      const float target_nm  = calc.calculateTotalTorqueNm(pool, motion, sl_nm, cfg, dt_s);
      const float slewed_nm  = calc.applySlewRateLimit(target_nm, dt_s, cfg.torque_slew_nm_s);
      const float safe_nm    = safety.filterTorque(slewed_nm);
      last_logical_nm        = safe_nm;
      last_motor_nm          = safety.filterTorque(axis.mapTorqueToMotor(safe_nm));
    } else {
      calc.resetSlewState(0.0f);
      calc.resetSmoothState(0.0f);
      accel_est.reset();
      last_logical_nm = 0.0f;
      last_motor_nm   = 0.0f;
    }
    return actions;
  }

  void enterActive(uint32_t start_ms = 100U) {
    (void)step(start_ms, 0.0f, 0.0f);
    (void)step(start_ms + 4U, 0.0f, 0.0f);
    CHECK(safety.state() == SystemState::ReadyIdle);
    CHECK(safety.arm(axis.isZeroed()));
    (void)step(start_ms + 8U, 0.0f, 0.0f);
    CHECK(safety.state() == SystemState::ActiveFfb);
    CHECK(axis.isZeroed());
  }
};

} // namespace

static void testDefaultLimitsAndSigns() {
  ClosedLoopHarness h;
  h.init(250.0f);

  /* Initial safety ceiling must be 0.5f Nm */
  CHECK_NEAR(h.cfg.max_torque_nm, 0.5f, 1e-6f);
  CHECK_NEAR(h.safety.maxTorqueNm(), 0.5f, 1e-6f);
  CHECK(h.cfg.steering_range_deg == 900U);
  CHECK(h.cfg.comm_timeout_ms == 50U);
  CHECK(h.cfg.master_gain == 188U);
  CHECK(h.cfg.constant_gain == 186U);
  CHECK(h.cfg.spring_gain == 182U);
  CHECK(h.cfg.damper_gain == 180U);
  CHECK(h.cfg.base_damper == 25U);
  CHECK(h.cfg.base_friction == 0U);
  CHECK(h.cfg.ffb_smooth == 0U);
  CHECK(h.cfg.anti_osc == 50U);

  /* Switch to unity gains for isolated single-effect verification */
  h.cfg.master_gain   = 100U;
  h.cfg.constant_gain = 100U;
  h.cfg.spring_gain   = 100U;
  h.cfg.damper_gain   = 100U;
  h.cfg.anti_osc      = 0U;

  h.enterActive();

  /* Constant + Periodic + Spring + Damper + Friction (within +/-8 deg/s ramp) */
  const uint8_t c_id = h.pool.allocate(EffectType::Constant);
  h.pool.getSlot(c_id)->constant.magnitude = 10000;
  CHECK(h.pool.start(c_id, 0U));

  /* Master gain 50% -> +0.25 Nm */
  h.cfg.master_gain = 50U;
  (void)h.step(112U, 0.0f, 0.0f);
  CHECK_NEAR(h.last_logical_nm, 0.25f, 1e-4f);
  CHECK_NEAR(h.last_motor_nm, 0.25f, 1e-4f);

  /* Master gain 100% -> clamped to 0.5 Nm */
  h.cfg.master_gain = 100U;
  (void)h.step(116U, 0.0f, 0.0f);
  CHECK_NEAR(h.last_logical_nm, 0.5f, 1e-4f);

  /* Friction ramp near 0 deg/s (+/- 8 deg/s): 4 deg/s -> -0.5 * 0.5 = -0.25 Nm */
  h.pool.stopAll();
  h.pool.freeAll();
  h.cfg.base_damper   = 0U;
  h.cfg.base_friction = 0U;
  const uint8_t fr_id = h.pool.allocate(EffectType::Friction);
  h.pool.getSlot(fr_id)->condition.pos_coeff = 10000;
  h.pool.getSlot(fr_id)->condition.neg_coeff = 10000;
  CHECK(h.pool.start(fr_id, 0U));
  for (int i = 0; i < 40; ++i) {
    (void)h.step(static_cast<uint32_t>(120 + i * 4), 0.0f, 4.0f / 360.0f);
  }
  CHECK_NEAR(h.last_logical_nm, -0.25f, 0.01f);

  /* Soft-Lock beyond +450 deg (+465 deg): must push NEGATIVE even with master_gain=0 */
  h.pool.stopAll();
  h.pool.freeAll();
  h.cfg.master_gain = 0U;
  const float pos_465_turns = 465.0f / 360.0f;
  (void)h.step(300U, pos_465_turns, 0.0f);
  CHECK(h.axis.getHidAngle() == 32767);
  CHECK(h.last_logical_nm < -0.49f);
  CHECK_NEAR(h.last_logical_nm, -0.5f, 1e-4f);
  CHECK_NEAR(h.last_motor_nm, -0.5f, 1e-4f);

  /* With invert_steering=1: raw -465 deg => logical +465 deg => logical torque < 0,
   * physical motor torque > 0 (pushes physical motor back toward 0). */
  h.cfg.invert_steering = 1U;
  h.axis.configure(h.cfg, 250.0f);
  (void)h.step(304U, -pos_465_turns, 0.0f);
  CHECK_NEAR(h.axis.getAngleDeg(), 465.0f, 1e-2f);
  CHECK(h.axis.getHidAngle() == 32767);
  CHECK(h.last_logical_nm < -0.49f);
  CHECK(h.last_motor_nm > 0.49f);

  /* With invert_ffb=1 and invert_steering=0: X-axis stays normal, ConstantForce flips,
   * while Always-On Base Damper still opposes velocity. */
  h.cfg.invert_steering = 0U;
  h.cfg.invert_ffb      = 1U;
  h.cfg.master_gain     = 100U;
  h.cfg.base_damper     = 20U;
  h.axis.configure(h.cfg, 250.0f);
  const uint8_t c2 = h.pool.allocate(EffectType::Constant);
  h.pool.getSlot(c2)->constant.magnitude    = 5000; /* +0.25 Nm -> -0.25 Nm */
  h.pool.getSlot(c2)->axes_direction_enable = 0x02U;
  h.pool.getSlot(c2)->direction_x           = 9000U;
  CHECK(h.pool.start(c2, 0U));
  (void)h.step(308U, 0.0f, 0.0f);
  CHECK_NEAR(h.last_logical_nm, -0.25f, 1e-3f);
  CHECK_NEAR(h.last_motor_nm, -0.25f, 1e-3f);
}

static void testGearChatterDampingAndScalingRates() {
  const float rates[] = {250.0f, 500.0f, 1000.0f};
  for (float hz : rates) {
    ClosedLoopHarness h;
    h.cfg.master_gain   = 100U;
    h.cfg.damper_gain   = 100U;
    h.cfg.base_damper   = 0U;
    h.cfg.base_friction = 0U;
    h.cfg.anti_osc      = 0U;
    h.init(hz);
    h.enterActive();

    const uint8_t d_id = h.pool.allocate(EffectType::Damper);
    h.pool.getSlot(d_id)->condition.pos_coeff = 10000;
    h.pool.getSlot(d_id)->condition.neg_coeff = 10000;
    CHECK(h.pool.start(d_id, 0U));

    /* Inject +/- 100 deg/s Nyquist gear chatter */
    float max_torque = 0.0f;
    const uint32_t dt_ms = static_cast<uint32_t>(1000.0f / hz);
    for (int i = 0; i < 120; ++i) {
      const float chatter_vel_turns = ((i % 2 == 0) ? 100.0f : -100.0f) / 360.0f;
      (void)h.step(200U + static_cast<uint32_t>(i) * dt_ms, 0.0f, chatter_vel_turns);
      if (i > 40) {
        const float mag = std::fabsf(h.last_motor_nm);
        if (mag > max_torque) {
          max_torque = mag;
        }
      }
    }
    CHECK(max_torque < 0.01f);
  }
}

static void testSafetyTripsBypassSlewAndCommandGuard() {
  /* 1. Slew-rate limiter active in ActiveFfb, bypassed instantly on USB suspend */
  {
    ClosedLoopHarness h;
    h.cfg.master_gain      = 100U;
    h.cfg.constant_gain    = 100U;
    h.cfg.torque_slew_nm_s = 25.0f; /* 0.1 Nm per 4ms tick */
    h.init(250.0f);
    h.enterActive();

    const uint8_t c_id = h.pool.allocate(EffectType::Constant);
    h.pool.getSlot(c_id)->constant.magnitude = 10000;
    CHECK(h.pool.start(c_id, 0U));

    (void)h.step(112U, 0.0f, 0.0f);
    CHECK_NEAR(h.last_motor_nm, 0.1f, 1e-4f);
    (void)h.step(116U, 0.0f, 0.0f);
    CHECK_NEAR(h.last_motor_nm, 0.2f, 1e-4f);

    /* USB suspend callback -> immediate Fault + 0.0f Nm bypassing slew limiter */
    h.usb_suspended = true;
    h.safety.onUsbSuspendOrUnmount();
    CHECK(h.safety.state() == SystemState::Fault);
    const SafetyActions a = h.step(120U, 0.0f, 0.0f);
    CHECK(a.force_zero_torque);
    CHECK_NEAR(h.last_motor_nm, 0.0f, 1e-6f);
    CHECK_NEAR(h.calc.lastTorqueNm(), 0.0f, 1e-6f);
  }

  /* 2. UART timeout across uint32_t 32-bit wraparound (> 50 ms) */
  {
    ClosedLoopHarness h;
    h.init(250.0f);
    h.enterActive(0xFFFFFFE0U);

    const uint8_t c_id = h.pool.allocate(EffectType::Constant);
    h.pool.getSlot(c_id)->constant.magnitude = 10000;
    CHECK(h.pool.start(c_id, 0U));

    /* Last RX at 0xFFFFFFF0U, check at 0x00000010U (32 ms elapsed -> still healthy) */
    (void)h.step(0xFFFFFFF0U, 0.0f, 0.0f, true);
    CHECK(h.safety.state() == SystemState::ActiveFfb);
    (void)h.step(0x00000010U, 0.0f, 0.0f, false);
    CHECK(h.safety.state() == SystemState::ActiveFfb);
    CHECK_NEAR(h.last_motor_nm, 0.5f, 1e-4f);

    /* At 0x00000024U -> 52 ms elapsed -> FAULT + 0.0f Nm */
    const SafetyActions a = h.step(0x00000024U, 0.0f, 0.0f, false);
    CHECK(h.safety.state() == SystemState::Fault);
    CHECK((h.safety.faultFlags() & FaultFlags::UartTimeout) != 0U);
    CHECK(a.force_zero_torque);
    CHECK_NEAR(h.last_motor_nm, 0.0f, 1e-6f);
  }

  /* 3. Vbus out of 18..28V, axis0.error != 0, Runaway overspeed, sys.save! guard */
  {
    ClosedLoopHarness h;
    h.init(250.0f);
    h.enterActive();

    MockStorage storage;
    uint8_t     tele_hz = 0U;
    CommandContext ctx{};
    ctx.config         = &h.cfg;
    ctx.axis           = &h.axis;
    ctx.pedals         = &h.pedals;
    ctx.safety         = &h.safety;
    ctx.storage        = &storage;
    ctx.telemetry_hz   = &tele_hz;
    ctx.motor_feedback = &h.fb;
    ctx.sample_rate_hz = 250.0f;
    CommandRouter router(ctx);

    char resp[128];
    router.processLine("sys.save!\n", resp, sizeof(resp));
    CHECK_STR_EQ(resp, "[sys.save!|ERR_ARMED]\n");
    CHECK(storage.save_calls == 0);

    /* Runaway overspeed > 1800 deg/s */
    (void)h.step(120U, 0.0f, 1850.0f / 360.0f);
    CHECK(h.safety.state() == SystemState::Fault);
    CHECK((h.safety.faultFlags() & FaultFlags::Overspeed) != 0U);
    CHECK_NEAR(h.last_motor_nm, 0.0f, 1e-6f);

    /* Clear fault, re-enter ActiveFfb, test Vbus > 28V */
    h.safety.clearFault();
    (void)h.step(124U, 0.0f, 0.0f);
    (void)h.step(128U, 0.0f, 0.0f);
    CHECK(h.safety.state() == SystemState::ReadyIdle);
    CHECK(h.safety.arm(true));
    (void)h.step(132U, 0.0f, 0.0f);
    CHECK(h.safety.state() == SystemState::ActiveFfb);

    h.fb.vbus_volts = 28.5f;
    (void)h.step(136U, 0.0f, 0.0f);
    CHECK(h.safety.state() == SystemState::Fault);
    CHECK((h.safety.faultFlags() & FaultFlags::VbusOutOfRange) != 0U);
    CHECK_NEAR(h.last_motor_nm, 0.0f, 1e-6f);

    /* Clear fault, test axis_error != 0 */
    h.fb.vbus_volts = 24.0f;
    h.safety.clearFault();
    (void)h.step(140U, 0.0f, 0.0f);
    (void)h.step(144U, 0.0f, 0.0f);
    CHECK(h.safety.arm(true));
    (void)h.step(148U, 0.0f, 0.0f);
    h.fb.axis_error = 1U;
    (void)h.step(152U, 0.0f, 0.0f);
    CHECK(h.safety.state() == SystemState::Fault);
    CHECK((h.safety.faultFlags() & FaultFlags::OdriveError) != 0U);
    CHECK_NEAR(h.last_motor_nm, 0.0f, 1e-6f);
  }

  /* 4. Calibration abort / timeout recovery */
  {
    ClosedLoopHarness h;
    h.init(250.0f);
    (void)h.step(100U, 0.0f, 0.0f);
    (void)h.step(104U, 0.0f, 0.0f);
    CHECK(h.safety.state() == SystemState::ReadyIdle);
    CHECK(h.safety.startCalibration());
    CHECK(h.safety.state() == SystemState::Calibrate);

    SafetyInputs fail_in        = {};
    fail_in.now_ms              = 1500U;
    fail_in.usb_mounted         = true;
    fail_in.motor               = h.fb;
    fail_in.motor.last_rx_ms    = 1500U;
    fail_in.motor.encoder_ready = false;
    fail_in.calibration_failed  = true;
    const SafetyActions a       = h.safety.update(fail_in);
    CHECK(h.safety.state() == SystemState::Fault);
    CHECK((h.safety.faultFlags() & FaultFlags::OdriveError) != 0U);
    CHECK(a.force_zero_torque && a.target_axis_state == AxisState::Idle);

    h.safety.clearFault();
    CHECK(h.safety.state() == SystemState::WaitOdrive);
    (void)h.step(1504U, 0.0f, 0.0f);
    CHECK(h.safety.state() == SystemState::ReadyIdle);
  }
}

static void testStabilizationPatchClosedLoop() {
  /* 1. Isolated base_damper=25% (180 deg/s) + base_friction=5% (+/-8 deg/s) at 500 Hz */
  {
    ClosedLoopHarness h;
    h.cfg.max_torque_nm = 2.0f;
    h.cfg.base_damper   = 25U;
    h.cfg.base_friction = 5U;
    h.cfg.anti_osc      = 0U;
    h.init(500.0f);
    h.enterActive();

    /* Settle at 90 deg/s (0.25 turns/s):
     * base_damper   = -(90/180) * 0.25 * 2.0 = -0.25 Nm
     * base_friction = -1.0 * 0.05 * 2.0      = -0.10 Nm
     * Total = -0.35 Nm */
    for (int i = 0; i < 40; ++i) {
      (void)h.step(120U + static_cast<uint32_t>(i * 2), 0.0f, 90.0f / 360.0f);
    }
    CHECK_NEAR(h.last_logical_nm, -0.35f, 1e-2f);
  }

  /* 2. fx.smooth + 4 ms health-poll dt keeping Inertia accel_dps2 spike-free */
  {
    ClosedLoopHarness h;
    h.cfg.max_torque_nm = 1.0f;
    h.cfg.master_gain   = 100U;
    h.cfg.constant_gain = 100U;
    h.cfg.damper_gain   = 100U;
    h.cfg.base_damper   = 0U;
    h.cfg.base_friction = 0U;
    h.cfg.ffb_smooth    = 50U; /* tau = 7.5 ms */
    h.cfg.anti_osc      = 0U;
    h.init(500.0f);
    h.enterActive();

    const uint8_t c_id = h.pool.allocate(EffectType::Constant);
    h.pool.getSlot(c_id)->constant.magnitude = 10000;
    CHECK(h.pool.start(c_id, 0U));

    (void)h.step(110U, 0.0f, 0.0f);
    const float t1 = h.last_logical_nm;
    (void)h.step(112U, 0.0f, 0.0f);
    const float t2 = h.last_logical_nm;
    CHECK(t1 > 0.1f && t1 < 0.4f);
    CHECK(t2 > t1 && t2 < 0.7f);

    /* Switch to Inertia effect and verify 4 ms health-poll skip does not create 2x torque spike */
    h.pool.stopAll();
    h.pool.freeAll();
    h.cfg.ffb_smooth    = 0U;
    h.cfg.vel_lpf_hz    = 120.0f;
    h.axis.configure(h.cfg, 500.0f);
    const uint8_t in_id = h.pool.allocate(EffectType::Inertia);
    h.pool.getSlot(in_id)->condition.pos_coeff = 10000;
    h.pool.getSlot(in_id)->condition.neg_coeff = 10000;
    CHECK(h.pool.start(in_id, 0U));

    /* Constant ramp of +2 deg/s per 2 ms = 1000 deg/s^2 */
    float torque_normal = 0.0f;
    for (int i = 1; i <= 30; ++i) {
      const float vel_dps = static_cast<float>(i) * 2.0f;
      (void)h.step(200U + static_cast<uint32_t>(i * 2), 0.0f, vel_dps / 360.0f, true);
      torque_normal = h.last_logical_nm;
    }
    /* Tick 31: health-poll skips f 0 (refresh_rx=false, old feedback held) */
    (void)h.step(262U, 0.0f, 60.0f / 360.0f, false);
    /* Tick 32: new f 0 arrives after 4 ms with +4 deg/s total delta; must not 2x spike */
    (void)h.step(264U, 0.0f, 64.0f / 360.0f, true);
    const float torque_after_4ms = h.last_logical_nm;
    CHECK(torque_after_4ms < -0.15f);
    CHECK(torque_after_4ms >= torque_normal - 0.02f);
    /* Subsequent normal 2 ms ticks settle cleanly back to steady-state inertia torque */
    for (int i = 33; i <= 42; ++i) {
      const float vel_dps = static_cast<float>(i) * 2.0f;
      (void)h.step(200U + static_cast<uint32_t>(i * 2), 0.0f, vel_dps / 360.0f, true);
    }
    CHECK_NEAR(h.last_logical_nm, torque_normal, 0.01f);
  }
}

static void testDelayedSpringPendulumSuppression() {
  /* Simulate rigid wheel inertia J = 0.04 kg*m^2, max_torque_nm = 3.0 Nm,
   * real default FFB multipliers (188/186/182/180, base_damper=25, base_friction=0),
   * 500 Hz tick, 24 ms (12 ticks) delayed game ConstantForce centering spring
   * (100% at 60 deg), released from +45 deg over 2.5 s (1250 ticks). */
  auto runSim = [](uint16_t anti_osc_pct, float& final_deg_out,
                   float& final_vel_out, float& max_abs_last_half_out) {
    ClosedLoopHarness h;
    h.cfg.max_torque_nm = 3.0f;
    h.cfg.anti_osc      = anti_osc_pct;
    h.init(500.0f);
    h.enterActive(100U);

    const uint8_t c_id = h.pool.allocate(EffectType::Constant);
    EffectSlot*   cs   = h.pool.getSlot(c_id);
    cs->constant.magnitude    = 0;
    cs->axes_direction_enable = 0x01U;
    CHECK(h.pool.start(c_id, 0U));

    static constexpr float   kWheelInertia = 0.04f; /* kg*m^2 */
    static constexpr float   kRadToDeg     = 57.2957795f;
    static constexpr float   kDt           = 0.002f;
    static constexpr int     kDelayTicks   = 12; /* 24 ms round-trip game lag */
    int16_t                  delay_ring[kDelayTicks]{};
    int                      ring_idx = 0;

    float angle_deg = 45.0f;
    float vel_dps   = 0.0f;
    for (int i = 0; i < kDelayTicks; ++i) {
      delay_ring[i] = -7500; /* -45/60 * 10000 */
    }

    max_abs_last_half_out = 0.0f;
    for (int tick = 0; tick < 1250; ++tick) {
      /* Queue delayed game ConstantForce from current angle */
      float norm_spring = -angle_deg / 60.0f;
      if (norm_spring > 1.0f) {
        norm_spring = 1.0f;
      } else if (norm_spring < -1.0f) {
        norm_spring = -1.0f;
      }
      cs->constant.magnitude = delay_ring[ring_idx];
      delay_ring[ring_idx]   = static_cast<int16_t>(norm_spring * 10000.0f);
      ring_idx               = (ring_idx + 1) % kDelayTicks;

      const uint32_t now_ms = 120U + static_cast<uint32_t>(tick * 2);
      (void)h.step(now_ms, angle_deg / 360.0f, vel_dps / 360.0f, true);

      const float alpha_rad_s2 = h.last_motor_nm / kWheelInertia;
      vel_dps += (alpha_rad_s2 * kRadToDeg) * kDt;
      angle_deg += vel_dps * kDt;

      if (tick >= 625) {
        const float a = std::fabsf(angle_deg);
        if (a > max_abs_last_half_out) {
          max_abs_last_half_out = a;
        }
      }
    }
    final_deg_out = angle_deg;
    final_vel_out = vel_dps;
  };

  float final_deg_on = 0.0f, final_vel_on = 0.0f, tail_max_on = 0.0f;
  runSim(50U, final_deg_on, final_vel_on, tail_max_on);
  CHECK(std::fabsf(final_deg_on) < 5.0f);
  CHECK(std::fabsf(final_vel_on) < 25.0f);

  float final_deg_off = 0.0f, final_vel_off = 0.0f, tail_max_off = 0.0f;
  runSim(0U, final_deg_off, final_vel_off, tail_max_off);
  CHECK(tail_max_on < tail_max_off * 0.5f);
}

int main() {
  testDefaultLimitsAndSigns();
  testGearChatterDampingAndScalingRates();
  testSafetyTripsBypassSlewAndCommandGuard();
  testStabilizationPatchClosedLoop();
  testDelayedSpringPendulumSuppression();
  std::printf("PASS: test_closed_loop_m5\n");
  return 0;
}
