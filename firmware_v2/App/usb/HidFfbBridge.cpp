#include "HidFfbBridge.hpp"

#include "tusb.h"

namespace ffb {
namespace {

HidFfbBridge* g_active_hid_bridge = nullptr;

HidReportType toPortableReportType(uint8_t tusb_type) {
  switch (tusb_type) {
  case HID_REPORT_TYPE_INPUT:
    return HidReportType::Input;
  case HID_REPORT_TYPE_OUTPUT:
    return HidReportType::Output;
  case HID_REPORT_TYPE_FEATURE:
    return HidReportType::Feature;
  default:
    return HidReportType::Invalid;
  }
}

} // namespace

void HidFfbBridge::bind(SafetyFsm* safety, PidEffectPool* pool) {
  safety_ = safety;
  parser_.bind(pool);
  g_active_hid_bridge = this;
}

bool HidFfbBridge::isSafetySwitchOk() const {
  return (safety_ != nullptr) && (safety_->state() != SystemState::Fault);
}

bool HidFfbBridge::isActuatorPowerOn() const {
  return (safety_ != nullptr) && (safety_->state() == SystemState::ActiveFfb);
}

bool HidFfbBridge::sendPidStateReportIfDirty() {
  if (!parser_.isStateDirty()) {
    return false;
  }
  if (!mounted_ || suspended_ || !tud_mounted() || !tud_hid_ready()) {
    return false;
  }

  const HidPidStateReport report =
      parser_.buildStateReport(isSafetySwitchOk(), isActuatorPowerOn());
  if (tud_hid_report(kHidPidStateReportId, &report,
                     static_cast<uint16_t>(sizeof(report)))) {
    parser_.clearStateDirty();
    return true;
  }
  return false;
}

void HidFfbBridge::markStateDirty() {
  parser_.markStateDirty();
}

bool HidFfbBridge::sendInputReport(int16_t steering, uint16_t throttle,
                                   uint16_t brake, uint16_t clutch,
                                   uint32_t buttons) {
  if (!mounted_ || suspended_ || !tud_mounted() || !tud_hid_ready()) {
    return false;
  }

  /* Prioritize pending PID State Report (ID 0x02) so state transitions
   * are never lost if EP1 IN was busy during tud_hid_set_report_cb(). */
  if (parser_.isStateDirty()) {
    return sendPidStateReportIfDirty();
  }

  HidWheelReport report{};
  report.steering = steering;
  report.throttle = throttle;
  report.brake    = brake;
  report.clutch   = clutch;
  report.buttons  = buttons;

  return tud_hid_report(kHidInputReportId, &report,
                        static_cast<uint16_t>(sizeof(report)));
}

void HidFfbBridge::onMount() {
  mounted_   = true;
  suspended_ = false;
  parser_.markStateDirty();
}

void HidFfbBridge::onUmount() {
  mounted_   = false;
  suspended_ = false;
  parser_.onHostDisconnected();
  if (safety_ != nullptr) {
    safety_->onUsbSuspendOrUnmount();
  }
}

void HidFfbBridge::onSuspend() {
  suspended_ = true;
  parser_.onHostDisconnected();
  if (safety_ != nullptr) {
    safety_->onUsbSuspendOrUnmount();
  }
}

void HidFfbBridge::onResume() {
  suspended_ = false;
  parser_.markStateDirty();
}

uint16_t HidFfbBridge::onGetReport(uint8_t instance, uint8_t report_id,
                                   uint8_t report_type, uint8_t* buffer,
                                   uint16_t reqlen) {
  (void)instance;
  return parser_.handleGetReport(report_id, toPortableReportType(report_type),
                                 buffer, reqlen, isSafetySwitchOk(),
                                 isActuatorPowerOn());
}

void HidFfbBridge::onSetReport(uint8_t instance, uint8_t report_id,
                               uint8_t report_type, const uint8_t* buffer,
                               uint16_t bufsize) {
  (void)instance;
  parser_.handleSetReport(report_id, toPortableReportType(report_type), buffer,
                          bufsize);
  (void)sendPidStateReportIfDirty();
}

} // namespace ffb

extern "C" {

void tud_mount_cb(void) {
  if (ffb::g_active_hid_bridge != nullptr) {
    ffb::g_active_hid_bridge->onMount();
  }
}

void tud_umount_cb(void) {
  if (ffb::g_active_hid_bridge != nullptr) {
    ffb::g_active_hid_bridge->onUmount();
  }
}

void tud_suspend_cb(bool remote_wakeup_en) {
  (void)remote_wakeup_en;
  if (ffb::g_active_hid_bridge != nullptr) {
    ffb::g_active_hid_bridge->onSuspend();
  }
}

void tud_resume_cb(void) {
  if (ffb::g_active_hid_bridge != nullptr) {
    ffb::g_active_hid_bridge->onResume();
  }
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t* buffer,
                               uint16_t reqlen) {
  if (ffb::g_active_hid_bridge == nullptr) {
    return 0U;
  }
  return ffb::g_active_hid_bridge->onGetReport(
      instance, report_id, static_cast<uint8_t>(report_type), buffer, reqlen);
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type,
                           const uint8_t* buffer, uint16_t bufsize) {
  if (ffb::g_active_hid_bridge != nullptr) {
    ffb::g_active_hid_bridge->onSetReport(
        instance, report_id, static_cast<uint8_t>(report_type), buffer,
        bufsize);
  }
}

} // extern "C"
