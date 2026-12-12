#ifndef I_MOTOR_DRIVER_HPP
#define I_MOTOR_DRIVER_HPP

#include <cstdint>

namespace ffb {

enum class AxisState : uint8_t {
  Idle                     = 1U,
  EncoderOffsetCalibration = 7U,
  ClosedLoopControl        = 8U,
};

struct MotorFeedback {
  float    pos_turns         = 0.0f;
  float    vel_turns_s       = 0.0f;
  float    vbus_volts        = 0.0f;
  uint32_t axis_error        = 0U;
  uint32_t last_rx_ms        = 0U;
  uint32_t feedback_rx_ms    = 0U;
  uint32_t feedback_seq      = 0U;
  uint8_t  current_state     = 0U;
  bool     has_feedback      = false;
  bool     has_vbus          = false;
  bool     encoder_ready     = false;
  bool     has_current_state = false;
};

class IMotorDriver {
public:
  virtual ~IMotorDriver() = default;

  virtual void setTorque(float torque_nm)     = 0;
  virtual void requestState(AxisState state)  = 0;
  virtual void clearErrors()                  = 0;
  virtual void poll(uint32_t now_ms)          = 0;

  virtual MotorFeedback getFeedback() const          = 0;
  virtual bool          isHealthy(uint32_t now_ms) const = 0;
};

} // namespace ffb

#endif /* I_MOTOR_DRIVER_HPP */
