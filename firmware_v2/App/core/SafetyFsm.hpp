#ifndef SAFETY_FSM_HPP
#define SAFETY_FSM_HPP

#include "IMotorDriver.hpp"
#include "persisted_config.hpp"

#include <cstdint>

namespace ffb {

enum class SystemState : uint8_t {
  Boot       = 0U,
  WaitOdrive = 1U,
  Calibrate  = 2U,
  ReadyIdle  = 3U,
  ActiveFfb  = 4U,
  Fault      = 5U,
};

struct FaultFlags {
  static constexpr uint32_t None            = 0UL;
  static constexpr uint32_t UsbDisconnected = (1UL << 0U);
  static constexpr uint32_t UartTimeout     = (1UL << 1U);
  static constexpr uint32_t VbusOutOfRange  = (1UL << 2U);
  static constexpr uint32_t OdriveError     = (1UL << 3U);
  static constexpr uint32_t Overspeed       = (1UL << 4U);
  static constexpr uint32_t ExternalEstop   = (1UL << 5U);
};

struct SafetyInputs {
  uint32_t      now_ms               = 0U;
  bool          usb_mounted          = false;
  bool          usb_suspended        = false;
  MotorFeedback motor                = {};
  bool          calibration_complete = false;
  bool          calibration_failed   = false;
  bool          ext_estop_active     = false;
};

struct SafetyActions {
  bool      request_state_change = false;
  AxisState target_axis_state    = AxisState::Idle;
  bool      force_zero_torque    = false;
  bool      request_clear_errors = false;
  bool      request_auto_zero    = false;
};

class SafetyFsm {
public:
  void configure(const PersistedConfig& cfg);

  SafetyActions update(const SafetyInputs& in);
  SafetyActions takePendingActions();

  bool arm(bool axis_is_zeroed);
  void disarm();
  bool startCalibration();
  void clearFault();
  void onUsbSuspendOrUnmount();

  float filterTorque(float requested_nm) const;

  SystemState state() const { return state_; }
  uint32_t    faultFlags() const { return fault_flags_; }
  float       maxTorqueNm() const { return max_torque_nm_; }
  float       maxSafeVelDps() const { return max_safe_vel_dps_; }

  static const char* stateName(SystemState s);

private:
  void enterFault(uint32_t fault_bit);
  void queueState(AxisState target, bool zero_torque);

  SystemState state_              = SystemState::Boot;
  uint32_t    fault_flags_        = FaultFlags::None;
  float       max_torque_nm_      = MAX_TORQUE_NM_DEFAULT;
  float       max_safe_vel_dps_   = MAX_SAFE_VEL_DPS_DEFAULT;
  uint16_t    comm_timeout_ms_    = static_cast<uint16_t>(ODRIVE_COMM_TIMEOUT_MS);
  bool        last_usb_ok_        = false;
  bool        last_encoder_ready_ = false;

  SafetyActions pending_{};
};

} // namespace ffb

#endif /* SAFETY_FSM_HPP */
