#ifndef NULL_INPUT_SOURCES_HPP
#define NULL_INPUT_SOURCES_HPP

#include "IAnalogSource.hpp"
#include "IButtonSource.hpp"
#include "main.h"
#include "persisted_config.hpp"

#include <cstdint>

namespace ffb {

class NullAnalogSource final : public IAnalogSource {
public:
  uint8_t readRaw(uint16_t* out, uint8_t max_ch) override {
    const uint8_t count =
        (max_ch < kPedalChannelCount) ? max_ch : kPedalChannelCount;
    if (out == nullptr) {
      return 0U;
    }
    for (uint8_t i = 0U; i < count; ++i) {
      out[i] = 0U;
    }
    return count;
  }

  uint8_t channelCount() const override { return kPedalChannelCount; }
};

class BoardButtonSource final : public IButtonSource {
public:
  uint32_t readMask() override {
    return (HAL_GPIO_ReadPin(BTN_USER_GPIO_Port, BTN_USER_Pin) == GPIO_PIN_SET)
               ? 1UL
               : 0UL;
  }

  uint8_t buttonCount() const override { return 1U; }
};

} // namespace ffb

#endif /* NULL_INPUT_SOURCES_HPP */
