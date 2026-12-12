#include "Axis.hpp"
#include "BiquadFilter.hpp"
#include "test_common.hpp"

#include <cmath>

using namespace ffb;

static void testBiquadFilter() {
  BiquadFilter lpf;
  lpf.configureLowPass(40.0f, 250.0f);
  CHECK(lpf.isConfigured());

  /* Steady-state reset maintains unity DC gain */
  lpf.reset(100.0f);
  for (int i = 0; i < 20; ++i) {
    CHECK_NEAR(lpf.process(100.0f), 100.0f, 1e-3f);
  }

  /* High-frequency oscillation near Nyquist (125 Hz) is strongly attenuated */
  lpf.reset(0.0f);
  float max_abs = 0.0f;
  for (int i = 0; i < 100; ++i) {
    const float sample = (i % 2 == 0) ? 100.0f : -100.0f;
    const float y      = lpf.process(sample);
    if (i > 40) {
      const float ay = std::fabsf(y);
      if (ay > max_abs) {
        max_abs = ay;
      }
    }
  }
  CHECK(max_abs < 5.0f);

  /* NaN safety */
  CHECK_NEAR(lpf.process(std::nanf("")), 0.0f, 1e-6f);
}

static void testAxisZeroInvertAndSoftLock() {
  PersistedConfig cfg = makeDefaultConfig();
  cfg.steering_range_deg = 900U; /* +/- 450 deg */
  cfg.softlock_stiffness = 0.05f;
  cfg.softlock_damping   = 0.002f;

  Axis axis;
  axis.configure(cfg, 250.0f);
  CHECK(!axis.isZeroed());

  /* Set zero at 1.5 turns */
  axis.update(1.5f, 0.0f);
  axis.setZeroCurrent();
  CHECK(axis.isZeroed());
  CHECK_NEAR(axis.getAngleDeg(), 0.0f, 1e-4f);
  CHECK(axis.getHidAngle() == 0);
  CHECK_NEAR(axis.computeSoftLockTorqueNm(), 0.0f, 1e-6f);

  /* +450 deg = +1.25 turns relative to zero => +32767 HID, still zero softlock */
  axis.update(2.75f, 0.0f);
  CHECK_NEAR(axis.getAngleDeg(), 450.0f, 1e-3f);
  CHECK_NEAR(axis.getNormalizedPos(), 1.0f, 1e-5f);
  CHECK(axis.getHidAngle() == 32767);
  CHECK_NEAR(axis.computeSoftLockTorqueNm(), 0.0f, 1e-6f);

  /* Beyond +450 deg (+460 deg) moving outward => negative restoring torque */
  axis.update(1.5f + (460.0f / 360.0f), 100.0f / 360.0f);
  const float t_pos_wall = axis.computeSoftLockTorqueNm();
  CHECK(t_pos_wall < -0.49f);

  /* Moving rapidly back toward center inside wall cannot flip sign outward */
  axis.update(1.5f + (451.0f / 360.0f), -200.0f);
  CHECK(axis.computeSoftLockTorqueNm() <= 0.0f);

  /* Beyond -450 deg (-470 deg) => positive restoring torque */
  axis.update(1.5f - (470.0f / 360.0f), 0.0f);
  CHECK_NEAR(axis.getAngleDeg(), -470.0f, 1e-2f);
  CHECK(axis.getHidAngle() == -32767);
  const float t_neg_wall = axis.computeSoftLockTorqueNm();
  CHECK(t_neg_wall > 0.9f);

  /* Inversion flips angle and motor torque sign */
  cfg.invert_steering = 1U;
  axis.configure(cfg, 250.0f);
  axis.update(2.5f, 0.0f); /* +1.0 turn raw -> -360 deg inverted */
  CHECK_NEAR(axis.getAngleDeg(), -360.0f, 1e-3f);
  CHECK_NEAR(axis.mapTorqueToMotor(0.4f), -0.4f, 1e-6f);
}

static void testFastVelocityLpfAndAccelEstimator() {
  PersistedConfig cfg = makeDefaultConfig();
  cfg.vel_lpf_hz      = 40.0f;

  Axis axis;
  axis.configure(cfg, 500.0f);

  /* Step input from 0 -> 180 deg/s (0.5 turns/s) at 500 Hz:
   * 80 Hz 1st-order LPF alpha = 1 - exp(-2*pi*80/500) ~ 0.634 -> >60% on 1st sample,
   * significantly faster than 40 Hz 2nd-order BiquadFilter. */
  axis.update(0.0f, 0.5f);
  const float fast_step1   = axis.getFastVelocityDps();
  const float biquad_step1 = axis.getVelocityDps();
  CHECK(fast_step1 > 108.0f && fast_step1 < 120.0f);
  CHECK(fast_step1 > biquad_step1 * 2.0f);

  /* Steady-state DC gain == 1.0 */
  for (int i = 0; i < 40; ++i) {
    axis.update(0.0f, 0.5f);
  }
  CHECK_NEAR(axis.getFastVelocityDps(), 180.0f, 1e-2f);

  /* Nyquist chatter (+/-100 deg/s at 500 Hz -> 250 Hz) is attenuated */
  Axis chatter_axis;
  chatter_axis.configure(cfg, 500.0f);
  float max_abs = 0.0f;
  for (int i = 0; i < 60; ++i) {
    const float vel_turns = ((i % 2 == 0) ? 100.0f : -100.0f) / 360.0f;
    chatter_axis.update(0.0f, vel_turns);
    if (i > 20) {
      const float ay = std::fabsf(chatter_axis.getFastVelocityDps());
      if (ay > max_abs) {
        max_abs = ay;
      }
    }
  }
  CHECK(max_abs < 50.0f);

  /* NaN input safely ignored, invert_steering respected */
  const float before_nan = axis.getFastVelocityDps();
  axis.update(0.0f, std::nanf(""));
  CHECK_NEAR(axis.getFastVelocityDps(), before_nan, 1e-6f);

  cfg.invert_steering = 1U;
  axis.configure(cfg, 500.0f);
  for (int i = 0; i < 40; ++i) {
    axis.update(0.0f, 0.5f);
  }
  CHECK_NEAR(axis.getFastVelocityDps(), -180.0f, 1e-2f);

  /* AccelEstimator: 1000 deg/s^2 across normal 2 ms ticks and 4 ms health-poll skip */
  AccelEstimator est;
  const float    dt = 0.002f;
  CHECK_NEAR(est.update(0.0f, 1U, dt), 0.0f, 1e-6f);
  CHECK_NEAR(est.update(2.0f, 2U, dt), 1000.0f, 1e-3f);
  /* Health poll skips f 0 on tick 3 (seq stays 2): holds previous accel, accumulates dt */
  CHECK_NEAR(est.update(2.0f, 2U, dt), 1000.0f, 1e-3f);
  /* Next f 0 arrives after 4 ms with +4.0 deg/s delta -> still 1000 deg/s^2 (no 2x spike) */
  CHECK_NEAR(est.update(6.0f, 3U, dt), 1000.0f, 1e-3f);
  est.reset();
  CHECK_NEAR(est.update(10.0f, 4U, dt), 0.0f, 1e-6f);
}

int main() {
  testBiquadFilter();
  testAxisZeroInvertAndSoftLock();
  testFastVelocityLpfAndAccelEstimator();
  std::printf("PASS: test_biquad_axis\n");
  return 0;
}
