#ifndef PID_EFFECT_POOL_HPP
#define PID_EFFECT_POOL_HPP

#include <cstdint>

namespace ffb {

enum class EffectType : uint8_t {
  None         = 0U,
  Constant     = 1U,
  Ramp         = 2U,
  Square       = 3U,
  Sine         = 4U,
  Triangle     = 5U,
  SawtoothUp   = 6U,
  SawtoothDown = 7U,
  Spring       = 8U,
  Damper       = 9U,
  Inertia      = 10U,
  Friction     = 11U,
};

enum class EffectState : uint8_t {
  Free      = 0U,
  Allocated = 1U,
  Playing   = 2U,
};

struct EnvelopeParams {
  uint16_t attack_level   = 0U;
  uint16_t fade_level     = 0U;
  uint16_t attack_time_ms = 0U;
  uint16_t fade_time_ms   = 0U;
  bool     has_envelope   = false;
};

struct ConstantParams {
  int16_t magnitude = 0; /* -10000..+10000 */
};

struct RampParams {
  int16_t start_magnitude = 0; /* -10000..+10000 */
  int16_t end_magnitude   = 0; /* -10000..+10000 */
};

struct PeriodicParams {
  uint16_t magnitude  = 0U;   /* 0..10000 */
  int16_t  offset     = 0;    /* -10000..+10000 */
  uint16_t phase_cdeg = 0U;   /* 0..35999 (0.01 deg) */
  uint16_t period_ms  = 100U; /* >= 1 ms */
};

struct ConditionParams {
  int16_t  cp_offset = 0;      /* -10000..+10000 */
  int16_t  pos_coeff = 0;      /* -10000..+10000 */
  int16_t  neg_coeff = 0;      /* -10000..+10000 */
  uint16_t pos_sat   = 10000U; /* 0..10000 */
  uint16_t neg_sat   = 10000U; /* 0..10000 */
  uint16_t deadband  = 0U;     /* 0..10000 */
};

struct EffectSlot {
  EffectState state                 = EffectState::Free;
  EffectType  type                  = EffectType::None;
  uint8_t     gain                  = 255U;
  uint8_t     axes_direction_enable = 0x01U; /* b0:X b1:DirEnable */
  uint16_t    direction_x           = 9000U; /* 0..35999 (0.01 deg, 9000=+X) */
  uint16_t    duration_ms           = 0xFFFFU;
  uint16_t    start_delay_ms        = 0U;
  uint32_t    elapsed_ms            = 0U;
  uint32_t    delay_elapsed_ms      = 0U;
  uint8_t     loops_remaining       = 1U;

  EnvelopeParams  envelope{};
  ConstantParams  constant{};
  RampParams      ramp{};
  PeriodicParams  periodic{};
  ConditionParams condition{};
};

class PidEffectPool {
public:
  static constexpr uint8_t  kMaxEffects       = 24U;
  static constexpr uint16_t kInfiniteDuration = 0xFFFFU;
  static constexpr uint8_t  kInfiniteLoops    = 0xFFU;

  uint8_t allocate(EffectType type);
  bool    freeSlot(uint8_t id);
  void    freeAll();

  EffectSlot*       getSlot(uint8_t id);
  const EffectSlot* getSlot(uint8_t id) const;

  bool start(uint8_t id, uint8_t loops = 1U);
  bool startSolo(uint8_t id, uint8_t loops = 1U);
  bool stop(uint8_t id);
  void stopAll();

  void    setActuatorsEnabled(bool enabled) { actuators_enabled_ = enabled; }
  bool    actuatorsEnabled() const { return actuators_enabled_; }
  void    setDeviceGain(uint8_t gain) { device_gain_ = gain; }
  uint8_t deviceGain() const { return device_gain_; }
  void    setPaused(bool paused) { paused_ = paused; }
  bool    isPaused() const { return paused_; }

  void    tick(uint32_t dt_ms);
  uint8_t activeCount() const;
  uint8_t allocatedCount() const;

private:
  EffectSlot slots_[kMaxEffects]{};
  uint8_t    device_gain_       = 255U;
  bool       actuators_enabled_ = true;
  bool       paused_            = false;
};

} // namespace ffb

#endif /* PID_EFFECT_POOL_HPP */
