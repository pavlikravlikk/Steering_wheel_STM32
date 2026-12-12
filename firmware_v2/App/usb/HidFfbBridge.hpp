#ifndef HID_FFB_BRIDGE_HPP
#define HID_FFB_BRIDGE_HPP

#include "HidPidParser.hpp"
#include "PidEffectPool.hpp"
#include "SafetyFsm.hpp"

#include <cstdint>

namespace ffb {

class HidFfbBridge {
public:
  void bind(SafetyFsm* safety, PidEffectPool* pool);

  bool sendInputReport(int16_t steering, uint16_t throttle, uint16_t brake,
                       uint16_t clutch, uint32_t buttons);
  bool sendPidStateReportIfDirty();
  void markStateDirty();

  bool isMounted() const { return mounted_; }
  bool isSuspended() const { return suspended_; }

  void onMount();
  void onUmount();
  void onSuspend();
  void onResume();

  uint16_t onGetReport(uint8_t instance, uint8_t report_id,
                       uint8_t report_type, uint8_t* buffer, uint16_t reqlen);
  void     onSetReport(uint8_t instance, uint8_t report_id,
                       uint8_t report_type, const uint8_t* buffer,
                       uint16_t bufsize);

private:
  bool isSafetySwitchOk() const;
  bool isActuatorPowerOn() const;

  SafetyFsm*   safety_    = nullptr;
  HidPidParser parser_{};
  bool         mounted_   = false;
  bool         suspended_ = false;
};

} // namespace ffb

#endif /* HID_FFB_BRIDGE_HPP */
