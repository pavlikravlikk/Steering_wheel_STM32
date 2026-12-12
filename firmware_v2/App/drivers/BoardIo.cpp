#include "BoardIo.hpp"

#include "app_config.h"
#include "main.h"

namespace ffb {

void BoardIo::init() {
#if ENABLE_EXT_ESTOP
  __HAL_RCC_GPIOD_CLK_ENABLE();
  GPIO_InitTypeDef gpio = {};
  gpio.Pin              = GPIO_PIN_8;
  gpio.Mode             = GPIO_MODE_INPUT;
  gpio.Pull             = GPIO_PULLUP;
  gpio.Speed            = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &gpio);
#endif

  HAL_GPIO_WritePin(LED_GPIO_Port, LED_ALL_Pins, GPIO_PIN_RESET);
  (void)HAL_IWDG_Refresh(&hiwdg);
}

void BoardIo::usbResetPulse() {
  GPIO_InitTypeDef gpio = {};

  /* Drive PA12 (USB_DP) LOW for 20 ms to force host re-enumeration */
  gpio.Pin   = GPIO_PIN_12;
  gpio.Mode  = GPIO_MODE_OUTPUT_PP;
  gpio.Pull  = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &gpio);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_RESET);

  HAL_Delay(20U);
  (void)HAL_IWDG_Refresh(&hiwdg);

  /* Restore PA12 to AF14 USB_DP */
  gpio.Pin       = GPIO_PIN_12;
  gpio.Mode      = GPIO_MODE_AF_PP;
  gpio.Pull      = GPIO_NOPULL;
  gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
  gpio.Alternate = GPIO_AF14_USB;
  HAL_GPIO_Init(GPIOA, &gpio);
}

bool BoardIo::readUserButtonRaw() const {
  return HAL_GPIO_ReadPin(BTN_USER_GPIO_Port, BTN_USER_Pin) == GPIO_PIN_SET;
}

ButtonEvent BoardIo::pollButton(uint32_t now_ms) {
  const bool raw = readUserButtonRaw();

  if (raw == stable_pressed_) {
    debounce_cnt_ = 0U;
  } else {
    ++debounce_cnt_;
    if (debounce_cnt_ >= kDebounceSamples) {
      debounce_cnt_   = 0U;
      stable_pressed_ = raw;
      if (stable_pressed_) {
        press_start_ms_ = now_ms;
        long_fired_     = false;
      } else if (!long_fired_) {
        return ButtonEvent::ShortPress;
      }
    }
  }

  if (stable_pressed_ && !long_fired_) {
    if (static_cast<uint32_t>(now_ms - press_start_ms_) >= kLongPressMs) {
      long_fired_ = true;
      return ButtonEvent::LongPress;
    }
  }

  return ButtonEvent::None;
}

bool BoardIo::isExternalEstopActive() const {
#if ENABLE_EXT_ESTOP
  return HAL_GPIO_ReadPin(GPIOD, GPIO_PIN_8) == GPIO_PIN_SET;
#else
  return false;
#endif
}

void BoardIo::writeLedMask(uint8_t mask) {
  LED_GPIO_Port->BSRR =
      (static_cast<uint32_t>(mask) << 8U) |
      (static_cast<uint32_t>(static_cast<uint8_t>(~mask)) << 24U);
}

void BoardIo::updateLeds(SystemState state, uint32_t now_ms) {
  uint8_t mask = 0U;

  switch (state) {
  case SystemState::Boot:
    mask = 0xFFU;
    break;

  case SystemState::WaitOdrive:
    mask = static_cast<uint8_t>(1U << ((now_ms / 150U) & 7U));
    break;

  case SystemState::Calibrate:
    mask = (((now_ms / 200U) & 1U) != 0U) ? 0x55U : 0xAAU;
    break;

  case SystemState::ReadyIdle:
    mask = (((now_ms / 500U) & 1U) != 0U) ? 0x88U : 0x00U;
    break;

  case SystemState::ActiveFfb:
    mask = 0x99U;
    break;

  case SystemState::Fault:
    mask = (((now_ms / 60U) & 1U) != 0U) ? 0xFFU : 0x00U;
    break;
  }

  writeLedMask(mask);
}

bool BoardIo::kickWatchdogIfTickAdvanced(uint32_t current_ffb_tick) {
  if (current_ffb_tick == last_wdt_tick_) {
    return false;
  }
  last_wdt_tick_ = current_ffb_tick;
  (void)HAL_IWDG_Refresh(&hiwdg);
  return true;
}

} // namespace ffb
