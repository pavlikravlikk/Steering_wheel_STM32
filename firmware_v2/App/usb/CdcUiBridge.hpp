#ifndef CDC_UI_BRIDGE_HPP
#define CDC_UI_BRIDGE_HPP

#include "CommandRouter.hpp"
#include "RingBuffer.hpp"

#include <cstddef>
#include <cstdint>

namespace ffb {

class CdcUiBridge {
public:
  void bind(CommandRouter* router);
  void poll();
  void maybeEmitTelemetry(uint32_t now_ms, uint8_t telemetry_hz,
                          const TelemetryFrame& frame);

private:
  static void txCallback(const char* data, std::size_t len, void* user_ctx);

  void enqueueTx(const char* data, std::size_t len);
  void flushTx();

  static constexpr std::size_t kRxLineCap = 128U;
  static constexpr std::size_t kTxRingCap = 1024U;

  CommandRouter*           router_       = nullptr;
  RingBuffer<char, 1024U>  tx_ring_;
  char                     rx_line_[kRxLineCap]{};
  std::size_t              rx_len_       = 0U;
  bool                     rx_overflow_  = false;
  uint32_t                 last_tele_ms_ = 0U;
};

} // namespace ffb

#endif /* CDC_UI_BRIDGE_HPP */
