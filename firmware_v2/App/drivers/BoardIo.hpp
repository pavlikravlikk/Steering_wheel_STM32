#ifndef BOARD_IO_HPP
#define BOARD_IO_HPP

#include "SafetyFsm.hpp"

#include <cstdint>

namespace ffb {

enum class ButtonEvent : uint8_t {
  None       = 0U,
  ShortPress = 1U,
  LongPress  = 2U,
};

class BoardIo {
public:
  void init();
  void usbResetPulse();

  bool        readUserButtonRaw() const;
  ButtonEvent pollButton(uint32_t now_ms);
  bool        isExternalEstopActive() const;

  void updateLeds(SystemState state, uint32_t now_ms);
  bool kickWatchdogIfTickAdvanced(uint32_t current_ffb_tick);

private:
  void writeLedMask(uint8_t mask);

  static constexpr uint8_t  kDebounceSamples = 3U;
  static constexpr uint32_t kLongPressMs     = 2000U;

  uint32_t last_wdt_tick_  = 0U;
  uint32_t press_start_ms_ = 0U;
  uint8_t  debounce_cnt_   = 0U;
  bool     stable_pressed_ = false;
  bool     long_fired_     = false;
};

} // namespace ffb

#endif /* BOARD_IO_HPP */
