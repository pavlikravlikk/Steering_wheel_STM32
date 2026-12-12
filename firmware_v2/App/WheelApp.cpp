#include "WheelApp.hpp"

#include "Axis.hpp"
#include "BoardIo.hpp"
#include "ButtonAggregator.hpp"
#include "CdcUiBridge.hpp"
#include "CommandRouter.hpp"
#include "EffectsCalculator.hpp"
#include "FlashStorage.hpp"
#include "HidFfbBridge.hpp"
#include "NullInputSources.hpp"
#include "ODriveUartDriver.hpp"
#include "PedalProcessor.hpp"
#include "PidEffectPool.hpp"
#include "SafetyFsm.hpp"
#include "app_config.h"
#include "main.h"
#include "persisted_config.hpp"
#include "tusb.h"

#include <cstdint>

static_assert(FFB_TICK_HZ >= 100U && FFB_TICK_HZ <= 1000U,
              "FFB_TICK_HZ must be in [100, 1000]");
static_assert((1000U % FFB_TICK_HZ) == 0U,
              "FFB_TICK_HZ must divide 1000 cleanly");
static_assert((1000000U % FFB_TICK_HZ) == 0U,
              "FFB_TICK_HZ must divide TIM6 1MHz tick cleanly");
static_assert((FFB_TICK_HZ <= 250U) || (ODRIVE_UART_BAUD >= 460800U),
              "FFB_TICK_HZ > 250 requires ODRIVE_UART_BAUD >= 460800");

namespace {

ffb::PersistedConfig   g_config{};
ffb::FlashStorage      g_storage;
ffb::BoardIo           g_board_io;
ffb::NullAnalogSource  g_analog_source;
ffb::BoardButtonSource g_button_source;
ffb::Axis              g_axis;
ffb::PedalProcessor    g_pedals;
ffb::ButtonAggregator  g_buttons;
ffb::SafetyFsm         g_safety;
ffb::ODriveUartDriver  g_odrive;
ffb::MotorFeedback     g_motor_feedback{};
float                  g_last_torque_nm = 0.0f;
uint32_t               g_cal_start_ms   = 0U;
uint32_t               g_cal_idle_since_ms = 0U;
bool                   g_cal_active        = false;
bool                   g_cal_idle_seen     = false;
constexpr uint32_t     kCalSettleDelayMs   = 1000U;
constexpr uint32_t     kCalIdleGraceMs     = 500U;
constexpr uint32_t     kCalTimeoutMs       = 20000U;
uint8_t                g_telemetry_hz   = 0U;
ffb::CommandRouter     g_command_router{ffb::CommandContext{}};
ffb::CdcUiBridge       g_cdc_bridge;
ffb::PidEffectPool     g_effect_pool;
ffb::HidFfbBridge      g_hid_bridge;
ffb::EffectsCalculator g_effects_calc;
ffb::SystemState       g_last_safety_state = ffb::SystemState::Boot;
ffb::AccelEstimator    g_accel_est;

volatile bool     g_ffb_tick_due   = false;
volatile uint32_t g_ffb_tick_count = 0U;

uint32_t g_last_hid_ms = 0U;
uint32_t g_last_ui_ms  = 0U;

void applySafetyActions(const ffb::SafetyActions& actions, uint32_t now_ms) {
  if (actions.request_auto_zero) {
    g_axis.setZeroCurrent();
  }
  if (actions.request_clear_errors) {
    g_odrive.clearErrors();
  }
  if (actions.force_zero_torque) {
    g_effects_calc.resetSlewState(0.0f);
    g_effects_calc.resetSmoothState(0.0f);
    g_last_torque_nm = 0.0f;
    g_odrive.forceZeroTorque();
  }
  if (actions.request_state_change) {
    if (actions.target_axis_state == ffb::AxisState::EncoderOffsetCalibration) {
      g_cal_start_ms = now_ms;
    }
    g_odrive.requestState(actions.target_axis_state);
  }
}

void syncHidSafetyState() {
  const ffb::SystemState cur = g_safety.state();
  if (cur != g_last_safety_state) {
    g_last_safety_state = cur;
    g_hid_bridge.markStateDirty();
    if (cur != ffb::SystemState::ActiveFfb) {
      g_effects_calc.resetSlewState(0.0f);
      g_effects_calc.resetSmoothState(0.0f);
      g_last_torque_nm = 0.0f;
      g_accel_est.reset();
    }
  }
}

void handleButtonEvent(ffb::ButtonEvent ev) {
  if (ev == ffb::ButtonEvent::ShortPress) {
    if (g_safety.state() == ffb::SystemState::ActiveFfb) {
      g_safety.disarm();
    } else if (g_safety.state() == ffb::SystemState::ReadyIdle) {
      g_axis.setZeroCurrent();
      (void)g_safety.arm(g_axis.isZeroed());
    } else {
      g_axis.setZeroCurrent();
    }
  } else if (ev == ffb::ButtonEvent::LongPress) {
    if (g_safety.state() == ffb::SystemState::Fault) {
      g_safety.clearFault();
    } else {
      (void)g_safety.startCalibration();
    }
  }
}

void emitTelemetry(uint32_t now_ms) {
  ffb::TelemetryFrame frame{};
  frame.state      = g_safety.state();
  frame.deg        = g_axis.getAngleDeg();
  frame.vel_dps    = g_axis.getVelocityDps();
  frame.torque_nm  = g_last_torque_nm;
  frame.vbus_volts = g_motor_feedback.vbus_volts;
  for (uint8_t i = 0U; i < ffb::kPedalChannelCount; ++i) {
    frame.raw_pedals[i] = g_pedals.getRaw(i);
    frame.hid_pedals[i] = g_pedals.getHid(i);
  }
  frame.buttons = g_buttons.getMask();

  g_cdc_bridge.maybeEmitTelemetry(now_ms, g_telemetry_hz, frame);
}

} // namespace

extern "C" {

void App_Init(void) {
  g_board_io.init();

  if (!g_storage.load(g_config)) {
    g_config = ffb::makeDefaultConfig();
  } else {
    ffb::sanitizeConfig(g_config);
  }

  g_axis.configure(g_config, static_cast<float>(FFB_TICK_HZ));
  g_pedals.configure(g_config);
  g_safety.configure(g_config);

  g_buttons.clearSources();
  (void)g_buttons.addSource(&g_button_source);

  ffb::CommandContext ctx{};
  ctx.config         = &g_config;
  ctx.axis           = &g_axis;
  ctx.pedals         = &g_pedals;
  ctx.safety         = &g_safety;
  ctx.storage        = &g_storage;
  ctx.telemetry_hz   = &g_telemetry_hz;
  ctx.motor_feedback = &g_motor_feedback;
  ctx.sample_rate_hz = static_cast<float>(FFB_TICK_HZ);
  g_command_router.setContext(ctx);

  g_cdc_bridge.bind(&g_command_router);
  g_hid_bridge.bind(&g_safety, &g_effect_pool);
  (void)g_odrive.init(&huart1, g_config.uart_baudrate, g_config.comm_timeout_ms);

  g_board_io.usbResetPulse();
  tusb_init();

  const uint32_t now_ms = HAL_GetTick();
  g_last_hid_ms         = now_ms;
  g_last_ui_ms          = now_ms;
  g_effects_calc.resetSlewState(0.0f);
  g_effects_calc.resetSmoothState(0.0f);
  g_accel_est.reset();
  g_cal_active        = false;
  g_cal_idle_seen     = false;
  g_last_safety_state = g_safety.state();

  (void)HAL_TIM_Base_Start_IT(&htim6);
}

void App_OnFfbTick(void) {
  g_ffb_tick_due   = true;
  g_ffb_tick_count = g_ffb_tick_count + 1U;
}

void App_Loop(void) {
  tud_task();
  g_cdc_bridge.poll();

  const uint32_t now_ms = HAL_GetTick();

  /* Drain immediate disarm/fault transitions (e.g. USB suspend/unmount or sys.disarm!)
   * without waiting for the next TIM6 FFB tick. */
  if (g_last_safety_state == ffb::SystemState::ActiveFfb &&
      g_safety.state() != ffb::SystemState::ActiveFfb) {
    const ffb::SafetyActions urgent = g_safety.takePendingActions();
    applySafetyActions(urgent, now_ms);
    g_effects_calc.resetSlewState(0.0f);
    g_effects_calc.resetSmoothState(0.0f);
    g_last_torque_nm = 0.0f;
    g_odrive.setTorque(0.0f);
    g_odrive.stepTick(now_ms, g_safety.state());
  } else if (g_last_safety_state == ffb::SystemState::Fault &&
             g_safety.state() == ffb::SystemState::WaitOdrive) {
    const ffb::SafetyActions urgent = g_safety.takePendingActions();
    applySafetyActions(urgent, now_ms);
    g_odrive.stepTick(now_ms, g_safety.state());
    g_motor_feedback = g_odrive.getFeedback();
  }
  syncHidSafetyState();

  g_odrive.poll(now_ms);
  g_motor_feedback = g_odrive.getFeedback();

  if (g_ffb_tick_due) {
    g_ffb_tick_due = false;

    constexpr uint32_t kFfbTickMs = 1000U / FFB_TICK_HZ;
    constexpr float    kFfbTickHz = static_cast<float>(FFB_TICK_HZ);
    constexpr float    kFfbDtSec  = 1.0f / kFfbTickHz;

    g_effect_pool.tick(kFfbTickMs);

    g_axis.update(g_motor_feedback.pos_turns, g_motor_feedback.vel_turns_s);
    const float vel_dps = g_axis.getVelocityDps();
    const float accel_dps2 = g_accel_est.update(
        vel_dps, g_motor_feedback.feedback_seq, kFfbDtSec);

    bool cal_complete = false;
    bool cal_failed   = false;
    if (g_safety.state() == ffb::SystemState::Calibrate) {
      if (!g_cal_active) {
        g_cal_active    = true;
        g_cal_start_ms  = now_ms;
        g_cal_idle_seen = false;
      }
      const uint32_t cal_elapsed = static_cast<uint32_t>(now_ms - g_cal_start_ms);
      const bool     cal_settled = (cal_elapsed >= kCalSettleDelayMs);
      const bool     odrive_in_idle =
          g_motor_feedback.has_current_state &&
          (g_motor_feedback.current_state ==
           static_cast<uint8_t>(ffb::AxisState::Idle));

      if (cal_settled && odrive_in_idle && !g_motor_feedback.encoder_ready) {
        if (!g_cal_idle_seen) {
          g_cal_idle_seen     = true;
          g_cal_idle_since_ms = now_ms;
        }
      } else {
        g_cal_idle_seen = false;
      }

      const bool cal_aborted_to_idle =
          g_cal_idle_seen &&
          (static_cast<uint32_t>(now_ms - g_cal_idle_since_ms) >=
           kCalIdleGraceMs);
      const bool cal_timed_out =
          (cal_elapsed >= kCalTimeoutMs) &&
          !(odrive_in_idle && g_motor_feedback.encoder_ready);

      cal_complete =
          cal_settled && odrive_in_idle && g_motor_feedback.encoder_ready;
      cal_failed = cal_aborted_to_idle || cal_timed_out;
    } else {
      g_cal_active    = false;
      g_cal_idle_seen = false;
    }

    ffb::SafetyInputs in{};
    in.now_ms               = now_ms;
    in.usb_mounted          = g_hid_bridge.isMounted();
    in.usb_suspended        = g_hid_bridge.isSuspended();
    in.motor                = g_motor_feedback;
    in.calibration_complete = cal_complete;
    in.calibration_failed   = cal_failed;
    in.ext_estop_active     = g_board_io.isExternalEstopActive();

    const ffb::SafetyActions actions = g_safety.update(in);
    applySafetyActions(actions, now_ms);
    syncHidSafetyState();

    float motor_torque_nm = 0.0f;
    if (g_safety.state() == ffb::SystemState::ActiveFfb &&
        !actions.force_zero_torque) {
      ffb::MotionState motion{};
      motion.pos_norm     = g_axis.getNormalizedPos();
      motion.vel_dps      = vel_dps;
      motion.fast_vel_dps = g_axis.getFastVelocityDps();
      motion.accel_dps2   = accel_dps2;
      motion.has_fast_vel = true;

      const float softlock_nm = g_axis.computeSoftLockTorqueNm();
      const float target_logical_nm = g_effects_calc.calculateTotalTorqueNm(
          g_effect_pool, motion, softlock_nm, g_config, kFfbDtSec);
      const float slewed_logical_nm = g_effects_calc.applySlewRateLimit(
          target_logical_nm, kFfbDtSec, g_config.torque_slew_nm_s);
      const float safe_logical_nm = g_safety.filterTorque(slewed_logical_nm);

      g_last_torque_nm = safe_logical_nm;
      motor_torque_nm =
          g_safety.filterTorque(g_axis.mapTorqueToMotor(safe_logical_nm));
    } else {
      g_effects_calc.resetSlewState(0.0f);
      g_effects_calc.resetSmoothState(0.0f);
      g_last_torque_nm = 0.0f;
      motor_torque_nm  = 0.0f;
    }

    g_odrive.setTorque(motor_torque_nm);
    g_odrive.stepTick(now_ms, g_safety.state());
    g_motor_feedback = g_odrive.getFeedback();
  }

  if (static_cast<uint32_t>(now_ms - g_last_hid_ms) >= 1U) {
    g_last_hid_ms = now_ms;

    g_pedals.update(g_analog_source);
    (void)g_hid_bridge.sendInputReport(
        g_axis.getHidAngle(), g_pedals.getHid(ffb::kPedalThrottle),
        g_pedals.getHid(ffb::kPedalBrake), g_pedals.getHid(ffb::kPedalClutch),
        g_buttons.getMask());
  }

  if (static_cast<uint32_t>(now_ms - g_last_ui_ms) >= 20U) {
    g_last_ui_ms = now_ms;

    g_buttons.update();
    handleButtonEvent(g_board_io.pollButton(now_ms));
    g_board_io.updateLeds(g_safety.state(), now_ms);
    (void)g_board_io.kickWatchdogIfTickAdvanced(g_ffb_tick_count);
    emitTelemetry(now_ms);
  }
}

} // extern "C"
