#include "SafetyFsm.hpp"
#include "test_common.hpp"

#include <cmath>

using namespace ffb;

static SafetyInputs makeHealthyInputs(uint32_t now_ms) {
  SafetyInputs in{};
  in.now_ms              = now_ms;
  in.usb_mounted         = true;
  in.usb_suspended       = false;
  in.motor.has_feedback  = true;
  in.motor.has_vbus      = true;
  in.motor.encoder_ready = true;
  in.motor.vbus_volts    = 24.0f;
  in.motor.axis_error    = 0U;
  in.motor.last_rx_ms    = now_ms;
  return in;
}

static void testHappyPathAndTorqueClamp() {
  PersistedConfig cfg = makeDefaultConfig();
  cfg.max_torque_nm   = 1.2f;
  cfg.comm_timeout_ms = 50U;

  SafetyFsm fsm;
  fsm.configure(cfg);
  CHECK(fsm.state() == SystemState::Boot);
  CHECK_NEAR(fsm.filterTorque(1.0f), 0.0f, 1e-6f);

  /* Boot -> WaitOdrive forces Idle + zero torque */
  SafetyInputs in = makeHealthyInputs(100U);
  SafetyActions a = fsm.update(in);
  CHECK(fsm.state() == SystemState::WaitOdrive);
  CHECK(a.request_state_change && a.target_axis_state == AxisState::Idle);
  CHECK(a.force_zero_torque);

  /* WaitOdrive -> ReadyIdle once healthy feedback + vbus seen */
  in = makeHealthyInputs(104U);
  a  = fsm.update(in);
  CHECK(fsm.state() == SystemState::ReadyIdle);
  CHECK_NEAR(fsm.filterTorque(0.8f), 0.0f, 1e-6f);

  /* Cannot arm if USB is unmounted */
  in.usb_mounted = false;
  (void)fsm.update(in);
  CHECK(!fsm.arm(true));
  CHECK(fsm.state() == SystemState::ReadyIdle);

  /* Cannot arm if encoder is not ready */
  in.usb_mounted         = true;
  in.motor.encoder_ready = false;
  (void)fsm.update(in);
  CHECK(!fsm.arm(true));
  CHECK(fsm.state() == SystemState::ReadyIdle);

  /* Re-mount USB + encoder ready and arm unzeroed axis -> ActiveFfb + auto-zero request */
  in.motor.encoder_ready = true;
  (void)fsm.update(in);
  CHECK(fsm.arm(false));
  CHECK(fsm.state() == SystemState::ActiveFfb);
  a = fsm.update(in);
  CHECK(a.request_state_change &&
        a.target_axis_state == AxisState::ClosedLoopControl);
  CHECK(a.request_auto_zero);

  /* Torque clamp & NaN safety */
  CHECK_NEAR(fsm.filterTorque(0.75f), 0.75f, 1e-6f);
  CHECK_NEAR(fsm.filterTorque(2.5f), 1.2f, 1e-6f);
  CHECK_NEAR(fsm.filterTorque(-2.5f), -1.2f, 1e-6f);
  CHECK_NEAR(fsm.filterTorque(std::nanf("")), 0.0f, 1e-6f);

  /* Hard ceiling cannot be exceeded even if config is tampered */
  cfg.max_torque_nm = 10.0f;
  fsm.configure(cfg);
  CHECK_NEAR(fsm.filterTorque(10.0f), MAX_TORQUE_NM_HARD_CEILING, 1e-6f);

  /* Manual disarm */
  fsm.disarm();
  CHECK(fsm.state() == SystemState::ReadyIdle);
  CHECK_NEAR(fsm.filterTorque(1.0f), 0.0f, 1e-6f);
}

static void testDisarmTriggersResetTorque() {
  PersistedConfig cfg = makeDefaultConfig();
  cfg.comm_timeout_ms = 50U;

  auto enterActive = [&](SafetyFsm& fsm) {
    fsm.configure(cfg);
    (void)fsm.update(makeHealthyInputs(100U));
    (void)fsm.update(makeHealthyInputs(104U));
    CHECK(fsm.arm(true));
    (void)fsm.update(makeHealthyInputs(108U));
    CHECK(fsm.state() == SystemState::ActiveFfb);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.4f, 1e-6f);
  };

  /* 1. UART timeout (> 50 ms) */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    SafetyInputs in  = makeHealthyInputs(108U);
    in.now_ms        = 159U; /* 51 ms elapsed */
    SafetyActions a  = fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::UartTimeout) != 0U);
    CHECK(a.force_zero_torque && a.target_axis_state == AxisState::Idle);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);
  }

  /* 2. USB suspend callback */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    fsm.onUsbSuspendOrUnmount();
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::UsbDisconnected) != 0U);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);
    SafetyActions a = fsm.takePendingActions();
    CHECK(a.force_zero_torque && a.target_axis_state == AxisState::Idle);
  }

  /* 3. USB unmount via inputs */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    SafetyInputs in = makeHealthyInputs(112U);
    in.usb_mounted  = false;
    SafetyActions a = fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::UsbDisconnected) != 0U);
    CHECK(a.force_zero_torque);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);
  }

  /* 4. Vbus under-voltage (< 18V) & over-voltage (> 28V) */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    SafetyInputs in     = makeHealthyInputs(112U);
    in.motor.vbus_volts = 17.5f;
    (void)fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::VbusOutOfRange) != 0U);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);

    fsm.clearFault();
    CHECK(fsm.state() == SystemState::WaitOdrive);
    SafetyActions cl = fsm.takePendingActions();
    CHECK(cl.request_clear_errors);

    (void)fsm.update(makeHealthyInputs(120U));
    CHECK(fsm.state() == SystemState::ReadyIdle);
    CHECK(fsm.arm(true));

    in                  = makeHealthyInputs(124U);
    in.motor.vbus_volts = 28.5f;
    (void)fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::VbusOutOfRange) != 0U);
  }

  /* 5. ODrive axis error != 0 */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    SafetyInputs in     = makeHealthyInputs(112U);
    in.motor.axis_error = 0x40U;
    (void)fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::OdriveError) != 0U);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);
  }

  /* 6. Runaway / Overspeed (+ and - above max_safe_vel_dps) */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    SafetyInputs in       = makeHealthyInputs(112U);
    in.motor.vel_turns_s  = 1850.0f / 360.0f;
    SafetyActions a       = fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::Overspeed) != 0U);
    CHECK(a.force_zero_torque && a.target_axis_state == AxisState::Idle);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);

    fsm.clearFault();
    enterActive(fsm);
    in                    = makeHealthyInputs(120U);
    in.motor.vel_turns_s  = -1850.0f / 360.0f;
    a                     = fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::Overspeed) != 0U);
    CHECK(a.force_zero_torque && a.target_axis_state == AxisState::Idle);
  }

  /* 7. External NC E-Stop open */
  {
    SafetyFsm fsm;
    enterActive(fsm);
    SafetyInputs in    = makeHealthyInputs(112U);
    in.ext_estop_active = true;
    SafetyActions a    = fsm.update(in);
    CHECK(fsm.state() == SystemState::Fault);
    CHECK((fsm.faultFlags() & FaultFlags::ExternalEstop) != 0U);
    CHECK(a.force_zero_torque && a.target_axis_state == AxisState::Idle);
    CHECK_NEAR(fsm.filterTorque(0.4f), 0.0f, 1e-6f);
  }
}

static void testCalibrationFlow() {
  SafetyFsm fsm;
  fsm.configure(makeDefaultConfig());
  (void)fsm.update(makeHealthyInputs(10U));
  (void)fsm.update(makeHealthyInputs(14U));
  CHECK(fsm.state() == SystemState::ReadyIdle);

  CHECK(fsm.startCalibration());
  CHECK(fsm.state() == SystemState::Calibrate);
  SafetyActions a = fsm.update(makeHealthyInputs(18U));
  CHECK(a.request_state_change &&
        a.target_axis_state == AxisState::EncoderOffsetCalibration);

  SafetyInputs done     = makeHealthyInputs(2000U);
  done.calibration_complete = true;
  a                     = fsm.update(done);
  CHECK(fsm.state() == SystemState::ReadyIdle);
  CHECK(a.request_state_change && a.target_axis_state == AxisState::Idle);

  /* Calibration failure (abort-to-idle or timeout) -> Fault -> clearFault -> ReadyIdle */
  CHECK(fsm.startCalibration());
  CHECK(fsm.state() == SystemState::Calibrate);
  a = fsm.update(makeHealthyInputs(2004U));
  CHECK(a.request_state_change &&
        a.target_axis_state == AxisState::EncoderOffsetCalibration);

  SafetyInputs failed      = makeHealthyInputs(3200U);
  failed.motor.encoder_ready = false;
  failed.calibration_failed  = true;
  a                          = fsm.update(failed);
  CHECK(fsm.state() == SystemState::Fault);
  CHECK((fsm.faultFlags() & FaultFlags::OdriveError) != 0U);
  CHECK(a.request_state_change && a.target_axis_state == AxisState::Idle);
  CHECK(a.force_zero_torque);

  fsm.clearFault();
  CHECK(fsm.state() == SystemState::WaitOdrive);
  (void)fsm.update(makeHealthyInputs(3204U));
  CHECK(fsm.state() == SystemState::ReadyIdle);
}

int main() {
  testHappyPathAndTorqueClamp();
  testDisarmTriggersResetTorque();
  testCalibrationFlow();
  std::printf("PASS: test_safety_fsm\n");
  return 0;
}
