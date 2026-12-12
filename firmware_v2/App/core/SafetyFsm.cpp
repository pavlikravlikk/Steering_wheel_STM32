#include "SafetyFsm.hpp"

#include <cmath>

namespace ffb {

void SafetyFsm::configure(const PersistedConfig& cfg) {
  float limit = cfg.max_torque_nm;
  if (!std::isfinite(limit) || limit < 0.0f) {
    limit = 0.0f;
  } else if (limit > MAX_TORQUE_NM_HARD_CEILING) {
    limit = MAX_TORQUE_NM_HARD_CEILING;
  }
  max_torque_nm_ = limit;

  comm_timeout_ms_ = (cfg.comm_timeout_ms >= 10U && cfg.comm_timeout_ms <= 500U)
                         ? cfg.comm_timeout_ms
                         : static_cast<uint16_t>(ODRIVE_COMM_TIMEOUT_MS);

  float vel_limit = cfg.max_safe_vel_dps;
  if (!std::isfinite(vel_limit)) {
    vel_limit = MAX_SAFE_VEL_DPS_DEFAULT;
  } else if (vel_limit < MAX_SAFE_VEL_DPS_MIN) {
    vel_limit = MAX_SAFE_VEL_DPS_MIN;
  } else if (vel_limit > MAX_SAFE_VEL_DPS_MAX) {
    vel_limit = MAX_SAFE_VEL_DPS_MAX;
  }
  max_safe_vel_dps_ = vel_limit;
}

void SafetyFsm::queueState(AxisState target, bool zero_torque) {
  pending_.request_state_change = true;
  pending_.target_axis_state    = target;
  if (zero_torque) {
    pending_.force_zero_torque = true;
  }
}

void SafetyFsm::enterFault(uint32_t fault_bit) {
  fault_flags_ |= fault_bit;
  state_        = SystemState::Fault;
  queueState(AxisState::Idle, true);
  pending_.request_auto_zero = false;
}

SafetyActions SafetyFsm::takePendingActions() {
  SafetyActions out = pending_;
  pending_          = SafetyActions{};
  return out;
}

SafetyActions SafetyFsm::update(const SafetyInputs& in) {
  SafetyActions actions = takePendingActions();
  last_usb_ok_          = in.usb_mounted && !in.usb_suspended;
  last_encoder_ready_   = in.motor.encoder_ready;

  const int32_t  signed_age = static_cast<int32_t>(in.now_ms - in.motor.last_rx_ms);
  const uint32_t rx_age_ms  = (signed_age >= 0) ? static_cast<uint32_t>(signed_age) : 0U;
  const bool uart_timed_out =
      in.motor.has_feedback && (rx_age_ms > static_cast<uint32_t>(comm_timeout_ms_));
  const bool vbus_bad =
      in.motor.has_vbus &&
      (!std::isfinite(in.motor.vbus_volts) ||
       in.motor.vbus_volts < VBUS_MIN_VOLTS ||
       in.motor.vbus_volts > VBUS_MAX_VOLTS);
  const bool odrive_err = (in.motor.axis_error != 0U);
  const bool estop_open = in.ext_estop_active;

  switch (state_) {
  case SystemState::Boot:
    state_                       = SystemState::WaitOdrive;
    actions.request_state_change = true;
    actions.target_axis_state    = AxisState::Idle;
    actions.force_zero_torque    = true;
    break;

  case SystemState::WaitOdrive:
    if (estop_open) {
      fault_flags_ |= FaultFlags::ExternalEstop;
    }
    if (vbus_bad) {
      fault_flags_ |= FaultFlags::VbusOutOfRange;
    }
    if (odrive_err) {
      fault_flags_ |= FaultFlags::OdriveError;
    }
    if (uart_timed_out) {
      fault_flags_ |= FaultFlags::UartTimeout;
    }
    if (fault_flags_ != FaultFlags::None) {
      state_                       = SystemState::Fault;
      actions.request_state_change = true;
      actions.target_axis_state    = AxisState::Idle;
      actions.force_zero_torque    = true;
    } else if (in.motor.has_feedback && in.motor.has_vbus) {
      state_ = SystemState::ReadyIdle;
    }
    break;

  case SystemState::Calibrate:
    if (estop_open) {
      fault_flags_ |= FaultFlags::ExternalEstop;
    }
    if (!in.motor.has_feedback || uart_timed_out) {
      fault_flags_ |= FaultFlags::UartTimeout;
    }
    if (vbus_bad) {
      fault_flags_ |= FaultFlags::VbusOutOfRange;
    }
    if (odrive_err || in.calibration_failed) {
      fault_flags_ |= FaultFlags::OdriveError;
    }
    if (fault_flags_ != FaultFlags::None) {
      state_                       = SystemState::Fault;
      actions.request_state_change = true;
      actions.target_axis_state    = AxisState::Idle;
      actions.force_zero_torque    = true;
    } else if (in.calibration_complete) {
      state_                       = SystemState::ReadyIdle;
      actions.request_state_change = true;
      actions.target_axis_state    = AxisState::Idle;
      actions.force_zero_torque    = true;
    }
    break;

  case SystemState::ReadyIdle:
    if (estop_open) {
      fault_flags_ |= FaultFlags::ExternalEstop;
    }
    if (!in.motor.has_feedback || uart_timed_out) {
      fault_flags_ |= FaultFlags::UartTimeout;
    }
    if (vbus_bad) {
      fault_flags_ |= FaultFlags::VbusOutOfRange;
    }
    if (odrive_err) {
      fault_flags_ |= FaultFlags::OdriveError;
    }
    if (fault_flags_ != FaultFlags::None) {
      state_                       = SystemState::Fault;
      actions.request_state_change = true;
      actions.target_axis_state    = AxisState::Idle;
      actions.force_zero_torque    = true;
    }
    break;

  case SystemState::ActiveFfb: {
    const float vel_dps_abs = std::fabsf(in.motor.vel_turns_s) * 360.0f;
    const bool  overspeed =
        !std::isfinite(in.motor.vel_turns_s) || (vel_dps_abs > max_safe_vel_dps_);

    if (estop_open) {
      fault_flags_ |= FaultFlags::ExternalEstop;
    }
    if (!last_usb_ok_) {
      fault_flags_ |= FaultFlags::UsbDisconnected;
    }
    if (!in.motor.has_feedback || uart_timed_out) {
      fault_flags_ |= FaultFlags::UartTimeout;
    }
    if (vbus_bad) {
      fault_flags_ |= FaultFlags::VbusOutOfRange;
    }
    if (odrive_err) {
      fault_flags_ |= FaultFlags::OdriveError;
    }
    if (overspeed) {
      fault_flags_ |= FaultFlags::Overspeed;
    }
    if (fault_flags_ != FaultFlags::None) {
      state_                       = SystemState::Fault;
      actions.request_state_change = true;
      actions.target_axis_state    = AxisState::Idle;
      actions.force_zero_torque    = true;
      actions.request_auto_zero    = false;
    }
    break;
  }

  case SystemState::Fault:
    actions.force_zero_torque = true;
    break;
  }

  return actions;
}

bool SafetyFsm::arm(bool axis_is_zeroed) {
  if (state_ != SystemState::ReadyIdle || !last_usb_ok_ ||
      !last_encoder_ready_ || fault_flags_ != FaultFlags::None) {
    return false;
  }
  state_ = SystemState::ActiveFfb;
  queueState(AxisState::ClosedLoopControl, false);
  if (!axis_is_zeroed) {
    pending_.request_auto_zero = true;
  }
  return true;
}

void SafetyFsm::disarm() {
  if (state_ == SystemState::ActiveFfb || state_ == SystemState::Calibrate) {
    state_ = SystemState::ReadyIdle;
    queueState(AxisState::Idle, true);
    pending_.request_auto_zero = false;
  }
}

bool SafetyFsm::startCalibration() {
  if ((state_ != SystemState::ReadyIdle && state_ != SystemState::WaitOdrive) ||
      fault_flags_ != FaultFlags::None) {
    return false;
  }
  state_ = SystemState::Calibrate;
  queueState(AxisState::EncoderOffsetCalibration, true);
  return true;
}

void SafetyFsm::clearFault() {
  fault_flags_ = FaultFlags::None;
  if (state_ == SystemState::Fault) {
    state_                         = SystemState::WaitOdrive;
    pending_.request_clear_errors  = true;
    queueState(AxisState::Idle, true);
  }
}

void SafetyFsm::onUsbSuspendOrUnmount() {
  last_usb_ok_ = false;
  if (state_ == SystemState::ActiveFfb) {
    enterFault(FaultFlags::UsbDisconnected);
  }
}

float SafetyFsm::filterTorque(float requested_nm) const {
  if (state_ != SystemState::ActiveFfb) {
    return 0.0f;
  }
  if (!std::isfinite(requested_nm)) {
    return 0.0f;
  }
  float cap = max_torque_nm_;
  if (!std::isfinite(cap) || cap < 0.0f) {
    cap = 0.0f;
  } else if (cap > MAX_TORQUE_NM_HARD_CEILING) {
    cap = MAX_TORQUE_NM_HARD_CEILING;
  }

  if (requested_nm > cap) {
    return cap;
  }
  if (requested_nm < -cap) {
    return -cap;
  }
  return requested_nm;
}

const char* SafetyFsm::stateName(SystemState s) {
  switch (s) {
  case SystemState::Boot:
    return "BOOT";
  case SystemState::WaitOdrive:
    return "WAIT_ODRIVE";
  case SystemState::Calibrate:
    return "CALIBRATE";
  case SystemState::ReadyIdle:
    return "READY_IDLE";
  case SystemState::ActiveFfb:
    return "ACTIVE_FFB";
  case SystemState::Fault:
    return "FAULT";
  default:
    return "UNKNOWN";
  }
}

} // namespace ffb
