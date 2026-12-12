#ifndef COMMAND_ROUTER_HPP
#define COMMAND_ROUTER_HPP

#include "Axis.hpp"
#include "IStorage.hpp"
#include "PedalProcessor.hpp"
#include "SafetyFsm.hpp"
#include "persisted_config.hpp"

#include <cstddef>
#include <cstdint>

namespace ffb {

struct CommandContext {
  PersistedConfig*     config         = nullptr;
  Axis*                axis           = nullptr;
  PedalProcessor*      pedals         = nullptr;
  SafetyFsm*           safety         = nullptr;
  IStorage*            storage        = nullptr;
  uint8_t*             telemetry_hz   = nullptr;
  const MotorFeedback* motor_feedback = nullptr;
  float                sample_rate_hz = static_cast<float>(FFB_TICK_HZ);
};

struct TelemetryFrame {
  SystemState state      = SystemState::Boot;
  float       deg        = 0.0f;
  float       vel_dps    = 0.0f;
  float       torque_nm  = 0.0f;
  float       vbus_volts = 0.0f;
  uint16_t    raw_pedals[kPedalChannelCount]{};
  uint16_t    hid_pedals[kPedalChannelCount]{};
  uint32_t    buttons    = 0U;
};

class CommandRouter {
public:
  using OutputFn = void (*)(const char* data, std::size_t len, void* user_ctx);

  explicit CommandRouter(CommandContext ctx) : ctx_(ctx) {}

  void setContext(CommandContext ctx) { ctx_ = ctx; }

  void processLine(const char* line, OutputFn out_fn, void* user_ctx);
  std::size_t processLine(const char* line, char* resp_buf,
                          std::size_t resp_cap);

  static std::size_t formatTelemetry(const TelemetryFrame& frame, char* buf,
                                     std::size_t cap);

private:
  void emitBracketed(const char* req, const char* payload, OutputFn out_fn,
                     void* user_ctx) const;
  void emitUint(const char* req, uint32_t val, OutputFn out_fn,
                void* user_ctx) const;
  void emitFloat(const char* req, float val, uint8_t decimals, OutputFn out_fn,
                 void* user_ctx) const;

  void handleSystem(const char* req, const char* cmd, bool is_query,
                    bool is_action, bool has_val, const char* val_str,
                    OutputFn out_fn, void* user_ctx);
  void handleAxis(const char* req, const char* cmd, bool is_query,
                  bool is_action, bool has_val, const char* val_str,
                  OutputFn out_fn, void* user_ctx);
  void handleEffects(const char* req, const char* cmd, bool is_query,
                     bool is_action, bool has_val, const char* val_str,
                     OutputFn out_fn, void* user_ctx);
  void handlePedals(const char* req, const char* sub, bool is_query,
                    bool is_action, bool has_val, const char* val_str,
                    OutputFn out_fn, void* user_ctx);

  void emitDump(OutputFn out_fn, void* user_ctx) const;
  void syncSubsystems();

  CommandContext ctx_;
};

} // namespace ffb

#endif /* COMMAND_ROUTER_HPP */
