#include "CdcUiBridge.hpp"

#include "tusb.h"

namespace ffb {

void CdcUiBridge::bind(CommandRouter* router) {
  router_ = router;
}

void CdcUiBridge::txCallback(const char* data, std::size_t len,
                             void* user_ctx) {
  auto* self = static_cast<CdcUiBridge*>(user_ctx);
  if (self != nullptr) {
    self->enqueueTx(data, len);
  }
}

void CdcUiBridge::enqueueTx(const char* data, std::size_t len) {
  if (data == nullptr || len == 0U) {
    return;
  }
  for (std::size_t i = 0U; i < len; ++i) {
    if (!tx_ring_.push(data[i])) {
      break;
    }
  }
  flushTx();
}

void CdcUiBridge::flushTx() {
  if (!tud_mounted() || tx_ring_.empty()) {
    return;
  }

  uint32_t avail = tud_cdc_write_available();
  if (avail == 0U) {
    return;
  }

  bool wrote = false;
  while (avail > 0U && !tx_ring_.empty()) {
    char        chunk[64];
    std::size_t count = 0U;
    const std::size_t limit =
        (avail < sizeof(chunk)) ? static_cast<std::size_t>(avail) : sizeof(chunk);
    while (count < limit && tx_ring_.pop(chunk[count])) {
      ++count;
    }
    if (count == 0U) {
      break;
    }
    const uint32_t written =
        tud_cdc_write(chunk, static_cast<uint32_t>(count));
    if (written > 0U) {
      wrote = true;
    }
    if (written < static_cast<uint32_t>(count)) {
      break;
    }
    avail = tud_cdc_write_available();
  }

  if (wrote) {
    (void)tud_cdc_write_flush();
  }
}

void CdcUiBridge::poll() {
  while (tud_cdc_available() > 0U) {
    uint8_t        chunk[64];
    const uint32_t count = tud_cdc_read(chunk, sizeof(chunk));
    if (count == 0U) {
      break;
    }

    for (uint32_t i = 0U; i < count; ++i) {
      const char c = static_cast<char>(chunk[i]);
      if (c == '\r') {
        continue;
      }
      if (c == '\n') {
        if (!rx_overflow_ && rx_len_ > 0U && router_ != nullptr) {
          rx_line_[rx_len_] = '\0';
          router_->processLine(rx_line_, &CdcUiBridge::txCallback, this);
        }
        rx_len_      = 0U;
        rx_overflow_ = false;
        continue;
      }
      if (!rx_overflow_) {
        if (rx_len_ + 1U < kRxLineCap) {
          rx_line_[rx_len_++] = c;
        } else {
          rx_overflow_ = true;
        }
      }
    }
  }

  flushTx();
}

void CdcUiBridge::maybeEmitTelemetry(uint32_t now_ms, uint8_t telemetry_hz,
                                     const TelemetryFrame& frame) {
  if (telemetry_hz == 0U || !tud_mounted() || !tud_cdc_connected()) {
    return;
  }

  const uint8_t  hz        = (telemetry_hz > 50U) ? 50U : telemetry_hz;
  const uint32_t period_ms = 1000U / static_cast<uint32_t>(hz);
  if (static_cast<uint32_t>(now_ms - last_tele_ms_) < period_ms) {
    return;
  }

  char              buf[128];
  const std::size_t len =
      CommandRouter::formatTelemetry(frame, buf, sizeof(buf));
  if (len == 0U) {
    return;
  }

  const std::size_t free_space = kTxRingCap - tx_ring_.size();
  if (free_space < len) {
    return;
  }

  last_tele_ms_ = now_ms;
  enqueueTx(buf, len);
}

} // namespace ffb
