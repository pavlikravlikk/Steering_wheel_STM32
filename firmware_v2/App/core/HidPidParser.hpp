#ifndef HID_PID_PARSER_HPP
#define HID_PID_PARSER_HPP

#include "PidEffectPool.hpp"

#include <cstddef>
#include <cstdint>

namespace ffb {

/* IN Report IDs (Device -> Host) */
inline constexpr uint8_t kHidInputReportId    = 0x01U;
inline constexpr uint8_t kHidPidStateReportId = 0x02U;

/* OUT Report IDs (Host -> Device) */
inline constexpr uint8_t kHidOutSetEffect       = 0x01U;
inline constexpr uint8_t kHidOutSetEnvelope     = 0x02U;
inline constexpr uint8_t kHidOutSetCondition    = 0x03U;
inline constexpr uint8_t kHidOutSetPeriodic     = 0x04U;
inline constexpr uint8_t kHidOutSetConstant     = 0x05U;
inline constexpr uint8_t kHidOutSetRamp         = 0x06U;
inline constexpr uint8_t kHidOutEffectOperation = 0x0AU;
inline constexpr uint8_t kHidOutBlockFree       = 0x0BU;
inline constexpr uint8_t kHidOutDeviceControl   = 0x0CU;
inline constexpr uint8_t kHidOutDeviceGain      = 0x0DU;

/* Feature Report IDs (Host <-> Device via EP0) */
inline constexpr uint8_t kHidFeatCreateNewEffect = 0x01U;
inline constexpr uint8_t kHidFeatBlockLoad       = 0x02U;
inline constexpr uint8_t kHidFeatPoolReport      = 0x03U;

/* PID Effect Operation codes */
inline constexpr uint8_t kPidOpStart     = 1U;
inline constexpr uint8_t kPidOpStartSolo = 2U;
inline constexpr uint8_t kPidOpStop      = 3U;

/* PID Device Control codes */
inline constexpr uint8_t kPidDcEnableActuators  = 1U;
inline constexpr uint8_t kPidDcDisableActuators = 2U;
inline constexpr uint8_t kPidDcStopAllEffects   = 3U;
inline constexpr uint8_t kPidDcDeviceReset      = 4U;
inline constexpr uint8_t kPidDcDevicePause      = 5U;
inline constexpr uint8_t kPidDcDeviceContinue   = 6U;

/* PID Block Load Status codes */
inline constexpr uint8_t kPidBlockLoadSuccess = 1U;
inline constexpr uint8_t kPidBlockLoadFull    = 2U;
inline constexpr uint8_t kPidBlockLoadError   = 3U;

/* Portable report type matching USB HID spec / TinyUSB hid_report_type_t */
enum class HidReportType : uint8_t {
  Invalid = 0U,
  Input   = 1U,
  Output  = 2U,
  Feature = 3U,
};

/* ---------------- Packed HID Report Structures (NO Report ID prefix) ---------------- */

struct __attribute__((packed)) HidWheelReport {
  int16_t  steering;
  uint16_t throttle;
  uint16_t brake;
  uint16_t clutch;
  uint32_t buttons;
};
static_assert(sizeof(HidWheelReport) == 12U, "HidWheelReport must be 12 bytes");
static_assert(offsetof(HidWheelReport, steering) == 0U, "");
static_assert(offsetof(HidWheelReport, throttle) == 2U, "");
static_assert(offsetof(HidWheelReport, brake) == 4U, "");
static_assert(offsetof(HidWheelReport, clutch) == 6U, "");
static_assert(offsetof(HidWheelReport, buttons) == 8U, "");

struct __attribute__((packed)) HidPidStateReport {
  uint8_t status_flags;         /* b0:Paused b1:ActEn b2:Safety b3:Override b4:Power */
  uint8_t effect_playing_block; /* b0:Playing b1..7:EffectBlockIndex (1..24) */
};
static_assert(sizeof(HidPidStateReport) == 2U, "HidPidStateReport must be 2 bytes");
static_assert(offsetof(HidPidStateReport, status_flags) == 0U, "");
static_assert(offsetof(HidPidStateReport, effect_playing_block) == 1U, "");

struct __attribute__((packed)) HidPidSetEffectReport {
  uint8_t  effect_block_index;
  uint8_t  effect_type;
  uint16_t duration_ms;
  uint16_t trigger_repeat_interval_ms;
  uint16_t sample_period_ms;
  uint8_t  gain;
  uint8_t  trigger_button;
  uint8_t  axes_direction_enable; /* b0:X b1:DirEnable b2..7:pad */
  uint16_t direction_x;           /* 0..35999 (0.01 deg) */
  uint16_t start_delay_ms;
};
static_assert(sizeof(HidPidSetEffectReport) == 15U, "HidPidSetEffectReport must be 15 bytes");
static_assert(offsetof(HidPidSetEffectReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidSetEffectReport, effect_type) == 1U, "");
static_assert(offsetof(HidPidSetEffectReport, duration_ms) == 2U, "");
static_assert(offsetof(HidPidSetEffectReport, trigger_repeat_interval_ms) == 4U, "");
static_assert(offsetof(HidPidSetEffectReport, sample_period_ms) == 6U, "");
static_assert(offsetof(HidPidSetEffectReport, gain) == 8U, "");
static_assert(offsetof(HidPidSetEffectReport, trigger_button) == 9U, "");
static_assert(offsetof(HidPidSetEffectReport, axes_direction_enable) == 10U, "");
static_assert(offsetof(HidPidSetEffectReport, direction_x) == 11U, "");
static_assert(offsetof(HidPidSetEffectReport, start_delay_ms) == 13U, "");

struct __attribute__((packed)) HidPidSetEnvelopeReport {
  uint8_t  effect_block_index;
  uint16_t attack_level;
  uint16_t fade_level;
  uint16_t attack_time_ms;
  uint16_t fade_time_ms;
};
static_assert(sizeof(HidPidSetEnvelopeReport) == 9U, "HidPidSetEnvelopeReport must be 9 bytes");
static_assert(offsetof(HidPidSetEnvelopeReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidSetEnvelopeReport, attack_level) == 1U, "");
static_assert(offsetof(HidPidSetEnvelopeReport, fade_level) == 3U, "");
static_assert(offsetof(HidPidSetEnvelopeReport, attack_time_ms) == 5U, "");
static_assert(offsetof(HidPidSetEnvelopeReport, fade_time_ms) == 7U, "");

struct __attribute__((packed)) HidPidSetConditionReport {
  uint8_t  effect_block_index;
  uint8_t  param_block_offset; /* b0..3:axis(0=X) b4..7:type-specific */
  int16_t  cp_offset;
  int16_t  pos_coeff;
  int16_t  neg_coeff;
  uint16_t pos_sat;
  uint16_t neg_sat;
  uint16_t deadband;
};
static_assert(sizeof(HidPidSetConditionReport) == 14U, "HidPidSetConditionReport must be 14 bytes");
static_assert(offsetof(HidPidSetConditionReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidSetConditionReport, param_block_offset) == 1U, "");
static_assert(offsetof(HidPidSetConditionReport, cp_offset) == 2U, "");
static_assert(offsetof(HidPidSetConditionReport, pos_coeff) == 4U, "");
static_assert(offsetof(HidPidSetConditionReport, neg_coeff) == 6U, "");
static_assert(offsetof(HidPidSetConditionReport, pos_sat) == 8U, "");
static_assert(offsetof(HidPidSetConditionReport, neg_sat) == 10U, "");
static_assert(offsetof(HidPidSetConditionReport, deadband) == 12U, "");

struct __attribute__((packed)) HidPidSetPeriodicReport {
  uint8_t  effect_block_index;
  uint16_t magnitude;
  int16_t  offset;
  uint16_t phase_cdeg;
  uint16_t period_ms;
};
static_assert(sizeof(HidPidSetPeriodicReport) == 9U, "HidPidSetPeriodicReport must be 9 bytes");
static_assert(offsetof(HidPidSetPeriodicReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidSetPeriodicReport, magnitude) == 1U, "");
static_assert(offsetof(HidPidSetPeriodicReport, offset) == 3U, "");
static_assert(offsetof(HidPidSetPeriodicReport, phase_cdeg) == 5U, "");
static_assert(offsetof(HidPidSetPeriodicReport, period_ms) == 7U, "");

struct __attribute__((packed)) HidPidSetConstantReport {
  uint8_t effect_block_index;
  int16_t magnitude;
};
static_assert(sizeof(HidPidSetConstantReport) == 3U, "HidPidSetConstantReport must be 3 bytes");
static_assert(offsetof(HidPidSetConstantReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidSetConstantReport, magnitude) == 1U, "");

struct __attribute__((packed)) HidPidSetRampReport {
  uint8_t effect_block_index;
  int16_t start_magnitude;
  int16_t end_magnitude;
};
static_assert(sizeof(HidPidSetRampReport) == 5U, "HidPidSetRampReport must be 5 bytes");
static_assert(offsetof(HidPidSetRampReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidSetRampReport, start_magnitude) == 1U, "");
static_assert(offsetof(HidPidSetRampReport, end_magnitude) == 3U, "");

struct __attribute__((packed)) HidPidEffectOperationReport {
  uint8_t effect_block_index;
  uint8_t operation;
  uint8_t loop_count;
};
static_assert(sizeof(HidPidEffectOperationReport) == 3U, "HidPidEffectOperationReport must be 3 bytes");
static_assert(offsetof(HidPidEffectOperationReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidEffectOperationReport, operation) == 1U, "");
static_assert(offsetof(HidPidEffectOperationReport, loop_count) == 2U, "");

struct __attribute__((packed)) HidPidBlockFreeReport {
  uint8_t effect_block_index;
};
static_assert(sizeof(HidPidBlockFreeReport) == 1U, "HidPidBlockFreeReport must be 1 byte");

struct __attribute__((packed)) HidPidDeviceControlReport {
  uint8_t control;
};
static_assert(sizeof(HidPidDeviceControlReport) == 1U, "HidPidDeviceControlReport must be 1 byte");

struct __attribute__((packed)) HidPidDeviceGainReport {
  uint8_t gain;
};
static_assert(sizeof(HidPidDeviceGainReport) == 1U, "HidPidDeviceGainReport must be 1 byte");

struct __attribute__((packed)) HidPidCreateNewEffectReport {
  uint8_t effect_type;
};
static_assert(sizeof(HidPidCreateNewEffectReport) == 1U, "HidPidCreateNewEffectReport must be 1 byte");

struct __attribute__((packed)) HidPidBlockLoadReport {
  uint8_t  effect_block_index;
  uint8_t  load_status;
  uint16_t ram_pool_available;
};
static_assert(sizeof(HidPidBlockLoadReport) == 4U, "HidPidBlockLoadReport must be 4 bytes");
static_assert(offsetof(HidPidBlockLoadReport, effect_block_index) == 0U, "");
static_assert(offsetof(HidPidBlockLoadReport, load_status) == 1U, "");
static_assert(offsetof(HidPidBlockLoadReport, ram_pool_available) == 2U, "");

struct __attribute__((packed)) HidPidPoolReport {
  uint16_t ram_pool_size;
  uint8_t  simultaneous_effects_max;
  uint8_t  flags; /* b0:DeviceManagedPool b1:SharedParamBlocks */
};
static_assert(sizeof(HidPidPoolReport) == 4U, "HidPidPoolReport must be 4 bytes");
static_assert(offsetof(HidPidPoolReport, ram_pool_size) == 0U, "");
static_assert(offsetof(HidPidPoolReport, simultaneous_effects_max) == 2U, "");
static_assert(offsetof(HidPidPoolReport, flags) == 3U, "");

class HidPidParser {
public:
  static constexpr uint16_t kSlotRamBytes =
      static_cast<uint16_t>(sizeof(EffectSlot));
  static constexpr uint16_t kTotalRamPoolBytes =
      static_cast<uint16_t>(PidEffectPool::kMaxEffects * sizeof(EffectSlot));

  void bind(PidEffectPool* pool);

  void handleSetReport(uint8_t report_id, HidReportType report_type,
                       const uint8_t* buffer, uint16_t bufsize);

  uint16_t handleGetReport(uint8_t report_id, HidReportType report_type,
                           uint8_t* buffer, uint16_t reqlen,
                           bool safety_switch_ok, bool actuator_power) const;

  HidPidStateReport buildStateReport(bool safety_switch_ok,
                                     bool actuator_power) const;

  bool isStateDirty() const { return state_dirty_; }
  void clearStateDirty() { state_dirty_ = false; }
  void markStateDirty() { state_dirty_ = true; }

  void onHostDisconnected();

private:
  void handleCreateNewEffect(const uint8_t* payload, uint16_t len);
  void handleOutputReport(uint8_t report_id, const uint8_t* payload,
                          uint16_t len);
  uint16_t availableRamBytes() const;

  PidEffectPool*        pool_                 = nullptr;
  HidPidBlockLoadReport last_block_load_{0U, kPidBlockLoadError,
                                         kTotalRamPoolBytes};
  uint8_t               last_state_effect_id_ = 0U;
  bool                  last_state_playing_   = false;
  bool                  state_dirty_          = false;
};

} // namespace ffb

#endif /* HID_PID_PARSER_HPP */
