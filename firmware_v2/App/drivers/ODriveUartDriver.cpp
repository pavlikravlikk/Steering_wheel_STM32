#include "ODriveUartDriver.hpp"

#include "ODriveAscii.hpp"
#include "app_config.h"

#include <cmath>

namespace ffb {
namespace {

ODriveUartDriver* g_active_driver = nullptr;

uint16_t clampCommTimeout(uint16_t timeout_ms) {
  if (timeout_ms < 10U || timeout_ms > 500U) {
    return static_cast<uint16_t>(ODRIVE_COMM_TIMEOUT_MS);
  }
  return timeout_ms;
}

bool isSupportedBaudrate(uint32_t baudrate) {
  return baudrate == 115200UL || baudrate == 460800UL || baudrate == 921600UL;
}

} // namespace

bool ODriveUartDriver::init(UART_HandleTypeDef* huart, uint32_t baudrate,
                            uint16_t comm_timeout_ms) {
  if (huart == nullptr) {
    return false;
  }

  huart_           = huart;
  g_active_driver  = this;
  comm_timeout_ms_ = clampCommTimeout(comm_timeout_ms);

  feedback_              = MotorFeedback{};
  rx_line_len_           = 0U;
  rx_line_overflow_      = false;
  rx_dma_tail_           = 0U;
  rx_dma_head_           = 0U;
  rx_event_pending_      = false;
  rx_error_pending_      = false;
  tx_busy_               = false;
  torque_cmd_nm_          = 0.0f;
  force_zero_pending_     = false;
  clear_errors_remaining_ = 0U;
  state_change_pending_   = false;
  pending_axis_state_    = AxisState::Idle;
  expected_reply_        = ExpectedReply::None;
  reply_sent_ms_         = 0U;
  tx_started_ms_         = 0U;
  last_health_poll_ms_   = 0U;
  last_watchdog_feed_ms_ = 0U;
  health_slot_           = 0U;

  const uint32_t target_baud =
      isSupportedBaudrate(baudrate) ? baudrate : ODRIVE_UART_BAUD;
  if (huart_->Init.BaudRate != target_baud) {
    return setBaudrate(target_baud);
  }

  return startRxDma();
}

bool ODriveUartDriver::setBaudrate(uint32_t baudrate) {
  if (huart_ == nullptr || !isSupportedBaudrate(baudrate)) {
    return false;
  }

  (void)HAL_UART_Abort(huart_);

  tx_busy_          = false;
  rx_event_pending_ = false;
  rx_error_pending_ = false;
  rx_dma_head_      = 0U;
  rx_dma_tail_      = 0U;
  rx_line_len_      = 0U;
  rx_line_overflow_ = false;
  expected_reply_   = ExpectedReply::None;

  huart_->Init.BaudRate = baudrate;
  if (HAL_UART_Init(huart_) != HAL_OK) {
    return false;
  }

  return startRxDma();
}

void ODriveUartDriver::setCommTimeoutMs(uint16_t timeout_ms) {
  comm_timeout_ms_ = clampCommTimeout(timeout_ms);
}

bool ODriveUartDriver::startRxDma() {
  if (huart_ == nullptr) {
    return false;
  }

  __HAL_UART_CLEAR_FLAG(huart_, UART_CLEAR_OREF | UART_CLEAR_FEF |
                                    UART_CLEAR_NEF | UART_CLEAR_PEF |
                                    UART_CLEAR_IDLEF);
  return HAL_UARTEx_ReceiveToIdle_DMA(huart_, rx_dma_buf_, kRxDmaSize) == HAL_OK;
}

void ODriveUartDriver::recoverRxError() {
  if (huart_ == nullptr) {
    return;
  }

  rx_error_pending_ = false;
  (void)HAL_UART_AbortReceive(huart_);
  rx_dma_head_      = 0U;
  rx_dma_tail_      = 0U;
  rx_line_len_      = 0U;
  rx_line_overflow_ = false;
  expected_reply_   = ExpectedReply::None;
  (void)startRxDma();
}

void ODriveUartDriver::setTorque(float torque_nm) {
  if (!std::isfinite(torque_nm)) {
    torque_cmd_nm_ = 0.0f;
    return;
  }

  if (torque_nm > MAX_TORQUE_NM_HARD_CEILING) {
    torque_cmd_nm_ = MAX_TORQUE_NM_HARD_CEILING;
  } else if (torque_nm < -MAX_TORQUE_NM_HARD_CEILING) {
    torque_cmd_nm_ = -MAX_TORQUE_NM_HARD_CEILING;
  } else {
    torque_cmd_nm_ = torque_nm;
  }
}

void ODriveUartDriver::forceZeroTorque() {
  torque_cmd_nm_      = 0.0f;
  force_zero_pending_ = true;
}

void ODriveUartDriver::requestState(AxisState state) {
  pending_axis_state_   = state;
  state_change_pending_ = true;
  if (state == AxisState::EncoderOffsetCalibration) {
    /* Prevent stale encoder_ready=1 or current_state=Idle from terminating calibration prematurely */
    feedback_.encoder_ready     = false;
    feedback_.has_current_state = false;
    feedback_.current_state     = 0U;
  }
}

void ODriveUartDriver::clearErrors() {
  clear_errors_remaining_     = ODriveAscii::kClearAxisErrorSteps;
  feedback_.axis_error        = 0U;
  feedback_.has_feedback      = false;
  feedback_.has_vbus          = false;
  feedback_.has_current_state = false;
  feedback_.current_state     = 0U;
  expected_reply_             = ExpectedReply::None;
  rx_line_len_                = 0U;
  rx_line_overflow_           = false;
}

void ODriveUartDriver::poll(uint32_t now_ms) {
  if (huart_ == nullptr) {
    return;
  }

  if (rx_error_pending_) {
    recoverRxError();
  }

  drainRxBuffer(now_ms);

  if (expected_reply_ != ExpectedReply::None &&
      static_cast<uint32_t>(now_ms - reply_sent_ms_) >= kReplyTimeoutMs) {
    /* Discard incomplete line so next query starts aligned; do NOT touch last_rx_ms */
    expected_reply_   = ExpectedReply::None;
    rx_line_len_      = 0U;
    rx_line_overflow_ = false;
  }

  if (tx_busy_ &&
      static_cast<uint32_t>(now_ms - tx_started_ms_) >= kTxTimeoutMs) {
    (void)HAL_UART_AbortTransmit(huart_);
    tx_busy_ = false;
  }
}

void ODriveUartDriver::drainRxBuffer(uint32_t now_ms) {
  uint16_t head = rx_dma_head_;
  if (huart_->hdmarx != nullptr) {
    const uint32_t rem = __HAL_DMA_GET_COUNTER(huart_->hdmarx);
    if (rem <= kRxDmaSize) {
      head = static_cast<uint16_t>((kRxDmaSize - rem) % kRxDmaSize);
    }
  }
  rx_event_pending_ = false;

  while (rx_dma_tail_ != head) {
    const char ch = static_cast<char>(rx_dma_buf_[rx_dma_tail_]);
    rx_dma_tail_  = static_cast<uint16_t>((rx_dma_tail_ + 1U) % kRxDmaSize);

    if (ch == '\r') {
      continue;
    }

    if (ch == '\n') {
      if (!rx_line_overflow_ && rx_line_len_ > 0U) {
        rx_line_buf_[rx_line_len_] = '\0';
        handleRxLine(rx_line_buf_, now_ms);
      }
      rx_line_len_      = 0U;
      rx_line_overflow_ = false;
      continue;
    }

    if (rx_line_len_ + 1U < kRxLineSize) {
      rx_line_buf_[rx_line_len_++] = ch;
    } else {
      rx_line_overflow_ = true;
    }
  }
}

void ODriveUartDriver::handleRxLine(const char* line, uint32_t now_ms) {
  const ExpectedReply pending = expected_reply_;
  expected_reply_             = ExpectedReply::None;

  switch (pending) {
  case ExpectedReply::PosVel: {
    float pos = 0.0f;
    float vel = 0.0f;
    if (ODriveAscii::parseFeedbackLine(line, pos, vel)) {
      feedback_.pos_turns      = pos;
      feedback_.vel_turns_s    = vel;
      feedback_.has_feedback   = true;
      feedback_.last_rx_ms     = now_ms;
      feedback_.feedback_rx_ms = now_ms;
      ++feedback_.feedback_seq;
    }
    break;
  }

  case ExpectedReply::Vbus: {
    float vbus = 0.0f;
    if (ODriveAscii::parseFloatLine(line, vbus)) {
      feedback_.vbus_volts = vbus;
      feedback_.has_vbus   = true;
      feedback_.last_rx_ms = now_ms;
    }
    break;
  }

  case ExpectedReply::Error: {
    uint32_t err = 0U;
    if (ODriveAscii::parseAxisErrorLine(line, err)) {
      feedback_.axis_error = err;
      feedback_.last_rx_ms = now_ms;
    }
    break;
  }

  case ExpectedReply::EncoderReady: {
    uint32_t ready = 0U;
    if (ODriveAscii::parseUint32Line(line, ready)) {
      feedback_.encoder_ready = (ready != 0U);
      feedback_.last_rx_ms    = now_ms;
    }
    break;
  }

  case ExpectedReply::CurrentState: {
    uint32_t st = 0U;
    if (ODriveAscii::parseUint32Line(line, st) && st <= 255U) {
      feedback_.current_state     = static_cast<uint8_t>(st);
      feedback_.has_current_state = true;
      feedback_.last_rx_ms        = now_ms;
    }
    break;
  }

  case ExpectedReply::None:
    break;
  }
}

void ODriveUartDriver::stepTick(uint32_t now_ms, SystemState sys_state) {
  if (huart_ == nullptr || tx_busy_) {
    return;
  }

  std::size_t tx_len = 0U;
  auto        append = [&](std::size_t written) -> bool {
    if (written == 0U) {
      return false;
    }
    tx_len += written;
    return true;
  };
  auto dst = [&]() -> char* {
    return reinterpret_cast<char*>(tx_dma_buf_ + tx_len);
  };
  auto cap = [&]() -> std::size_t { return kTxDmaSize - tx_len; };

  /* 1. Queued no-reply control commands (at most one per tick, never bundled with queries) */
  bool sent_clear      = false;
  bool sent_force_zero = false;
  bool sent_state      = false;

  if (clear_errors_remaining_ > 0U) {
    const uint8_t step = static_cast<uint8_t>(ODriveAscii::kClearAxisErrorSteps -
                                              clear_errors_remaining_);
    sent_clear = append(ODriveAscii::formatClearAxisError(dst(), cap(), step, 0U));
  } else if (force_zero_pending_) {
    sent_force_zero = append(ODriveAscii::formatTorque(dst(), cap(), 0.0f, 0U));
  } else if (state_change_pending_) {
    sent_state =
        append(ODriveAscii::formatSetState(dst(), cap(), pending_axis_state_, 0U));
  }
  const bool sent_control = sent_clear || sent_force_zero || sent_state;

  /* 2. Per-state periodic no-reply command:
   *    - ActiveFfb sends `c 0 <nm>\n` (may be followed by a single query).
   *    - ReadyIdle/Calibrate send `u 0\n` on its own tick, never bundled with a query. */
  bool sent_wdt_feed = false;
  if (!sent_control) {
    if (sys_state == SystemState::ActiveFfb) {
      (void)append(ODriveAscii::formatTorque(dst(), cap(), torque_cmd_nm_, 0U));
    } else if (sys_state == SystemState::ReadyIdle ||
               sys_state == SystemState::Calibrate) {
      if (static_cast<uint32_t>(now_ms - last_watchdog_feed_ms_) >=
          kWatchdogFeedMs) {
        sent_wdt_feed = append(ODriveAscii::formatWatchdogFeed(dst(), cap(), 0U));
      }
    }
  }

  /* 3. Single in-flight reply-producing query (skipped when control or u 0 was sent) */
  ExpectedReply next_expected  = ExpectedReply::None;
  bool          sent_health    = false;
  uint8_t       next_slot      = health_slot_;

  if (!sent_control && !sent_wdt_feed && expected_reply_ == ExpectedReply::None) {
    if (sys_state == SystemState::WaitOdrive) {
      if (!feedback_.has_feedback) {
        next_expected = ExpectedReply::PosVel;
      } else if (!feedback_.has_vbus) {
        next_expected = ExpectedReply::Vbus;
      }
    }

    if (next_expected == ExpectedReply::None) {
      if (static_cast<uint32_t>(now_ms - last_health_poll_ms_) >=
          kHealthPollPeriodMs) {
        sent_health = true;
        if (sys_state == SystemState::Calibrate) {
          const uint8_t slot = static_cast<uint8_t>(health_slot_ % 4U);
          next_slot          = static_cast<uint8_t>((slot + 1U) % 4U);
          switch (slot) {
          case 0U:
            next_expected = ExpectedReply::Vbus;
            break;
          case 1U:
            next_expected = ExpectedReply::CurrentState;
            break;
          case 2U:
            next_expected = ExpectedReply::Error;
            break;
          default:
            next_expected = ExpectedReply::EncoderReady;
            break;
          }
        } else {
          const uint8_t slot = static_cast<uint8_t>(health_slot_ % 3U);
          next_slot          = static_cast<uint8_t>((slot + 1U) % 3U);
          switch (slot) {
          case 0U:
            next_expected = ExpectedReply::Vbus;
            break;
          case 1U:
            next_expected = ExpectedReply::Error;
            break;
          default:
            next_expected = ExpectedReply::EncoderReady;
            break;
          }
        }
      } else {
        next_expected = ExpectedReply::PosVel;
      }
    }

    bool query_ok = false;
    switch (next_expected) {
    case ExpectedReply::PosVel:
      query_ok = append(ODriveAscii::formatFeedbackRequest(dst(), cap(), 0U));
      break;
    case ExpectedReply::Vbus:
      query_ok = append(ODriveAscii::formatReadVbus(dst(), cap()));
      break;
    case ExpectedReply::Error:
      query_ok = append(ODriveAscii::formatReadError(dst(), cap(), 0U));
      break;
    case ExpectedReply::EncoderReady:
      query_ok = append(ODriveAscii::formatReadEncoderReady(dst(), cap(), 0U));
      break;
    case ExpectedReply::CurrentState:
      query_ok = append(ODriveAscii::formatReadCurrentState(dst(), cap(), 0U));
      break;
    case ExpectedReply::None:
      break;
    }
    if (!query_ok) {
      next_expected = ExpectedReply::None;
      sent_health   = false;
    }
  }

  if (tx_len == 0U) {
    return;
  }

  tx_busy_       = true;
  tx_started_ms_ = now_ms;
  if (next_expected != ExpectedReply::None) {
    expected_reply_ = next_expected;
    reply_sent_ms_  = now_ms;
  }

  if (HAL_UART_Transmit_DMA(huart_, tx_dma_buf_, static_cast<uint16_t>(tx_len)) ==
      HAL_OK) {
    if (sent_clear && clear_errors_remaining_ > 0U) {
      --clear_errors_remaining_;
    }
    if (sent_force_zero) {
      force_zero_pending_ = false;
    }
    if (sent_state) {
      state_change_pending_ = false;
    }
    if (sent_wdt_feed) {
      last_watchdog_feed_ms_ = now_ms;
    }
    if (sent_health) {
      last_health_poll_ms_ = now_ms;
      health_slot_         = next_slot;
    }
  } else {
    tx_busy_ = false;
    if (next_expected != ExpectedReply::None) {
      expected_reply_ = ExpectedReply::None;
    }
  }
}

MotorFeedback ODriveUartDriver::getFeedback() const {
  return feedback_;
}

bool ODriveUartDriver::isHealthy(uint32_t now_ms) const {
  if (!feedback_.has_feedback || !feedback_.has_vbus) {
    return false;
  }
  const int32_t  signed_age = static_cast<int32_t>(now_ms - feedback_.last_rx_ms);
  const uint32_t age_ms     = (signed_age >= 0) ? static_cast<uint32_t>(signed_age) : 0U;
  if (age_ms > static_cast<uint32_t>(comm_timeout_ms_)) {
    return false;
  }
  if (feedback_.axis_error != 0U) {
    return false;
  }
  if (!std::isfinite(feedback_.vbus_volts) ||
      feedback_.vbus_volts < VBUS_MIN_VOLTS ||
      feedback_.vbus_volts > VBUS_MAX_VOLTS) {
    return false;
  }
  return true;
}

void ODriveUartDriver::onRxEventFromIsr(uint16_t pos) {
  rx_dma_head_      = (pos >= kRxDmaSize) ? 0U : pos;
  rx_event_pending_ = true;
}

void ODriveUartDriver::onTxCpltFromIsr() {
  tx_busy_ = false;
}

void ODriveUartDriver::onErrorFromIsr() {
  rx_error_pending_ = true;
  tx_busy_          = false;
}

bool ODriveUartDriver::matchesUart(const UART_HandleTypeDef* huart) const {
  return huart != nullptr && huart == huart_;
}

} // namespace ffb

extern "C" {

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef* huart, uint16_t Size) {
  if (ffb::g_active_driver != nullptr &&
      ffb::g_active_driver->matchesUart(huart)) {
    ffb::g_active_driver->onRxEventFromIsr(Size);
  }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef* huart) {
  if (ffb::g_active_driver != nullptr &&
      ffb::g_active_driver->matchesUart(huart)) {
    ffb::g_active_driver->onTxCpltFromIsr();
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef* huart) {
  if (ffb::g_active_driver != nullptr &&
      ffb::g_active_driver->matchesUart(huart)) {
    ffb::g_active_driver->onErrorFromIsr();
  }
}

} // extern "C"
