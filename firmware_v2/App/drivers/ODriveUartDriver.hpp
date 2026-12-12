#ifndef ODRIVE_UART_DRIVER_HPP
#define ODRIVE_UART_DRIVER_HPP

#include "IMotorDriver.hpp"
#include "SafetyFsm.hpp"
#include "main.h"

#include <cstddef>
#include <cstdint>

namespace ffb {

/**
 * @brief Non-blocking USART1 DMA driver for MKS ODrive Mini v1.0 ASCII protocol.
 *
 * Uses DMA1 Ch4 (TX Normal), DMA1 Ch5 (RX Circular), and USART1 IDLE IRQ.
 * All DMA buffers reside strictly in main SRAM (.bss), never in .ccmram.
 */
class ODriveUartDriver final : public IMotorDriver {
public:
  bool init(UART_HandleTypeDef* huart, uint32_t baudrate,
            uint16_t comm_timeout_ms);
  bool setBaudrate(uint32_t baudrate);
  void setCommTimeoutMs(uint16_t timeout_ms);

  void setTorque(float torque_nm) override;
  void requestState(AxisState state) override;
  void clearErrors() override;
  void poll(uint32_t now_ms) override;

  MotorFeedback getFeedback() const override;
  bool          isHealthy(uint32_t now_ms) const override;

  void forceZeroTorque();
  void stepTick(uint32_t now_ms, SystemState sys_state);

  /* O(1) ISR hooks invoked from HAL UART/DMA callbacks */
  void onRxEventFromIsr(uint16_t pos);
  void onTxCpltFromIsr();
  void onErrorFromIsr();
  bool matchesUart(const UART_HandleTypeDef* huart) const;

private:
  enum class ExpectedReply : uint8_t {
    None         = 0U,
    PosVel       = 1U,
    Vbus         = 2U,
    Error        = 3U,
    EncoderReady = 4U,
    CurrentState = 5U,
  };

  static constexpr std::size_t kTxDmaSize          = 128U;
  static constexpr std::size_t kRxDmaSize          = 128U;
  static constexpr std::size_t kRxLineSize         = 64U;
  static constexpr uint32_t    kReplyTimeoutMs     = 20U;
  static constexpr uint32_t    kTxTimeoutMs        = 20U;
  static constexpr uint32_t    kHealthPollPeriodMs = 80U;
  static constexpr uint32_t    kWatchdogFeedMs     = 40U;

  bool startRxDma();
  void recoverRxError();
  void drainRxBuffer(uint32_t now_ms);
  void handleRxLine(const char* line, uint32_t now_ms);

  UART_HandleTypeDef* huart_ = nullptr;

  /* Strictly in main SRAM (.bss) for DMA1 bus access */
  uint8_t tx_dma_buf_[kTxDmaSize]{};
  uint8_t rx_dma_buf_[kRxDmaSize]{};
  char    rx_line_buf_[kRxLineSize]{};

  std::size_t rx_line_len_      = 0U;
  bool        rx_line_overflow_ = false;
  uint16_t    rx_dma_tail_      = 0U;

  volatile uint16_t rx_dma_head_      = 0U;
  volatile bool     rx_event_pending_ = false;
  volatile bool     rx_error_pending_ = false;
  volatile bool     tx_busy_          = false;

  MotorFeedback feedback_{};
  uint16_t      comm_timeout_ms_ = static_cast<uint16_t>(ODRIVE_COMM_TIMEOUT_MS);

  float     torque_cmd_nm_          = 0.0f;
  bool      force_zero_pending_     = false;
  uint8_t   clear_errors_remaining_ = 0U;
  bool      state_change_pending_   = false;
  AxisState pending_axis_state_     = AxisState::Idle;

  ExpectedReply expected_reply_       = ExpectedReply::None;
  uint32_t      reply_sent_ms_        = 0U;
  uint32_t      tx_started_ms_        = 0U;
  uint32_t      last_health_poll_ms_  = 0U;
  uint32_t      last_watchdog_feed_ms_= 0U;
  uint8_t       health_slot_          = 0U;
};

} // namespace ffb

#endif /* ODRIVE_UART_DRIVER_HPP */
