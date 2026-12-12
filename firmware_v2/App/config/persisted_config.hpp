#ifndef PERSISTED_CONFIG_HPP
#define PERSISTED_CONFIG_HPP

#include "app_config.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace ffb {

inline constexpr uint32_t kConfigMagic       = 0x46464231UL; /* "FFB1" */
inline constexpr uint16_t kConfigVersion     = 4U;
inline constexpr uint8_t  kPedalChannelCount = 3U;
inline constexpr uint8_t  kPedalThrottle     = 0U;
inline constexpr uint8_t  kPedalBrake        = 1U;
inline constexpr uint8_t  kPedalClutch       = 2U;

struct PedalChannelConfig {
  uint8_t  enabled;
  uint8_t  invert;
  uint8_t  deadzone_low_pct;
  uint8_t  deadzone_high_pct;
  uint16_t raw_min;
  uint16_t raw_max;
  float    gamma;
};

struct PersistedConfig {
  /* Header */
  uint32_t magic;
  uint16_t version;
  uint16_t struct_size;

  /* Axis */
  uint16_t steering_range_deg;
  uint8_t  invert_steering;
  uint8_t  invert_ffb;
  float    softlock_stiffness;
  float    softlock_damping;
  float    vel_lpf_hz;

  /* FFB Gains (0..200 %) */
  uint16_t master_gain;
  uint16_t constant_gain;
  uint16_t spring_gain;
  uint16_t damper_gain;
  uint16_t friction_gain;
  uint16_t periodic_gain;
  uint16_t idle_spring;
  uint16_t base_damper;
  uint16_t base_friction;
  uint16_t ffb_smooth;
  float    max_torque_nm;

  /* Pedals (0=Throttle, 1=Brake, 2=Clutch) */
  PedalChannelConfig pedals[kPedalChannelCount];

  /* ODrive Link */
  uint32_t uart_baudrate;
  uint16_t comm_timeout_ms;
  uint16_t anti_osc;

  /* Safety & Slew Limiting */
  float max_safe_vel_dps;
  float torque_slew_nm_s;

  /* Integrity Trailer */
  uint32_t crc32;
};

static_assert(std::is_trivially_copyable<PersistedConfig>::value,
              "PersistedConfig must be trivially copyable for Flash storage");
static_assert(std::is_standard_layout<PersistedConfig>::value,
              "PersistedConfig must be standard layout");
static_assert(sizeof(PersistedConfig) <= FLASH_CONFIG_PAGE_SIZE,
              "PersistedConfig must fit inside a single Flash page");
static_assert((sizeof(PersistedConfig) % 4U) == 0U,
              "PersistedConfig size must be a 4-byte multiple");
static_assert(sizeof(PersistedConfig) == 104U,
              "PersistedConfig v4 size must be 104 bytes with zero implicit padding");

inline uint32_t computeCrc32(const uint8_t* data, std::size_t len) {
  if (data == nullptr) {
    return 0U;
  }
  uint32_t crc = 0xFFFFFFFFUL;
  for (std::size_t i = 0U; i < len; ++i) {
    crc ^= static_cast<uint32_t>(data[i]);
    for (uint8_t bit = 0U; bit < 8U; ++bit) {
      const uint32_t mask = (crc & 1UL) ? 0xEDB88320UL : 0UL;
      crc                 = (crc >> 1U) ^ mask;
    }
  }
  return ~crc;
}

inline uint32_t computeConfigCrc32(const PersistedConfig& cfg) {
  const auto* bytes = reinterpret_cast<const uint8_t*>(&cfg);
  return computeCrc32(bytes, offsetof(PersistedConfig, crc32));
}

namespace detail {

inline float clampFloat(float v, float lo, float hi, float fallback) {
  if (!std::isfinite(v)) {
    return fallback;
  }
  if (v < lo) {
    return lo;
  }
  if (v > hi) {
    return hi;
  }
  return v;
}

template <typename T>
inline T clampInt(T v, T lo, T hi) {
  if (v < lo) {
    return lo;
  }
  if (v > hi) {
    return hi;
  }
  return v;
}

} // namespace detail

inline void sanitizeConfig(PersistedConfig& cfg) {
  cfg.magic       = kConfigMagic;
  cfg.version     = kConfigVersion;
  cfg.struct_size = static_cast<uint16_t>(sizeof(PersistedConfig));

  cfg.steering_range_deg = detail::clampInt<uint16_t>(
      cfg.steering_range_deg, static_cast<uint16_t>(STEERING_RANGE_DEG_MIN),
      static_cast<uint16_t>(STEERING_RANGE_DEG_MAX));
  cfg.invert_steering = (cfg.invert_steering != 0U) ? 1U : 0U;
  cfg.invert_ffb      = (cfg.invert_ffb != 0U) ? 1U : 0U;

  cfg.softlock_stiffness =
      detail::clampFloat(cfg.softlock_stiffness, 0.0f, 2.0f, 0.05f);
  cfg.softlock_damping =
      detail::clampFloat(cfg.softlock_damping, 0.0f, 0.2f, 0.002f);
  cfg.vel_lpf_hz =
      detail::clampFloat(cfg.vel_lpf_hz, 5.0f, 120.0f, VEL_LPF_HZ_DEFAULT);

  cfg.master_gain   = detail::clampInt<uint16_t>(cfg.master_gain, 0U, 200U);
  cfg.constant_gain = detail::clampInt<uint16_t>(cfg.constant_gain, 0U, 200U);
  cfg.spring_gain   = detail::clampInt<uint16_t>(cfg.spring_gain, 0U, 200U);
  cfg.damper_gain   = detail::clampInt<uint16_t>(cfg.damper_gain, 0U, 200U);
  cfg.friction_gain = detail::clampInt<uint16_t>(cfg.friction_gain, 0U, 200U);
  cfg.periodic_gain = detail::clampInt<uint16_t>(cfg.periodic_gain, 0U, 200U);
  cfg.idle_spring   = detail::clampInt<uint16_t>(cfg.idle_spring, 0U, 100U);
  cfg.base_damper   = detail::clampInt<uint16_t>(cfg.base_damper, 0U, 100U);
  cfg.base_friction = detail::clampInt<uint16_t>(
      cfg.base_friction, 0U, static_cast<uint16_t>(BASE_FRICTION_MAX));
  cfg.ffb_smooth    = detail::clampInt<uint16_t>(cfg.ffb_smooth, 0U, 100U);

  cfg.max_torque_nm = detail::clampFloat(
      cfg.max_torque_nm, 0.0f, MAX_TORQUE_NM_HARD_CEILING, MAX_TORQUE_NM_DEFAULT);

  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    PedalChannelConfig& p = cfg.pedals[i];
    p.enabled             = (p.enabled != 0U) ? 1U : 0U;
    p.invert              = (p.invert != 0U) ? 1U : 0U;
    p.deadzone_low_pct    = detail::clampInt<uint8_t>(p.deadzone_low_pct, 0U, 45U);
    p.deadzone_high_pct   = detail::clampInt<uint8_t>(p.deadzone_high_pct, 0U, 45U);
    p.gamma               = detail::clampFloat(p.gamma, 0.25f, 4.0f, 1.0f);
  }

  if ((cfg.uart_baudrate != 115200UL && cfg.uart_baudrate != 460800UL &&
       cfg.uart_baudrate != 921600UL) ||
      (FFB_TICK_HZ > 250U && cfg.uart_baudrate < 460800UL)) {
    cfg.uart_baudrate = ODRIVE_UART_BAUD;
  }
  cfg.comm_timeout_ms = detail::clampInt<uint16_t>(cfg.comm_timeout_ms, 10U, 500U);
  cfg.anti_osc        = detail::clampInt<uint16_t>(cfg.anti_osc, 0U, 100U);

  cfg.max_safe_vel_dps = detail::clampFloat(
      cfg.max_safe_vel_dps, MAX_SAFE_VEL_DPS_MIN, MAX_SAFE_VEL_DPS_MAX,
      MAX_SAFE_VEL_DPS_DEFAULT);
  cfg.torque_slew_nm_s = detail::clampFloat(
      cfg.torque_slew_nm_s, 0.0f, TORQUE_SLEW_RATE_NM_PER_S_MAX,
      TORQUE_SLEW_RATE_NM_PER_S_DEFAULT);

  cfg.crc32 = computeConfigCrc32(cfg);
}

inline PersistedConfig makeDefaultConfig() {
  PersistedConfig cfg{};

  cfg.magic              = kConfigMagic;
  cfg.version            = kConfigVersion;
  cfg.struct_size        = static_cast<uint16_t>(sizeof(PersistedConfig));
  cfg.steering_range_deg = static_cast<uint16_t>(STEERING_RANGE_DEG_DEFAULT);
  cfg.invert_steering    = 0U;
  cfg.invert_ffb         = 0U;
  cfg.softlock_stiffness = 0.05f;
  cfg.softlock_damping   = 0.002f;
  cfg.vel_lpf_hz         = VEL_LPF_HZ_DEFAULT;

  cfg.master_gain   = MASTER_GAIN_DEFAULT;
  cfg.constant_gain = CONSTANT_GAIN_DEFAULT;
  cfg.spring_gain   = SPRING_GAIN_DEFAULT;
  cfg.damper_gain   = DAMPER_GAIN_DEFAULT;
  cfg.friction_gain = FRICTION_GAIN_DEFAULT;
  cfg.periodic_gain = PERIODIC_GAIN_DEFAULT;
  cfg.idle_spring   = 0U;
  cfg.base_damper   = BASE_DAMPER_DEFAULT;
  cfg.base_friction = BASE_FRICTION_DEFAULT;
  cfg.ffb_smooth    = FFB_SMOOTH_DEFAULT;
  cfg.max_torque_nm = MAX_TORQUE_NM_DEFAULT;

  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    cfg.pedals[i].enabled           = 0U;
    cfg.pedals[i].invert            = 0U;
    cfg.pedals[i].deadzone_low_pct  = 2U;
    cfg.pedals[i].deadzone_high_pct = 2U;
    cfg.pedals[i].raw_min           = 0U;
    cfg.pedals[i].raw_max           = 4095U;
    cfg.pedals[i].gamma             = 1.0f;
  }

  cfg.uart_baudrate    = ODRIVE_UART_BAUD;
  cfg.comm_timeout_ms  = static_cast<uint16_t>(ODRIVE_COMM_TIMEOUT_MS);
  cfg.anti_osc         = ANTI_OSC_DEFAULT;
  cfg.max_safe_vel_dps = MAX_SAFE_VEL_DPS_DEFAULT;
  cfg.torque_slew_nm_s = TORQUE_SLEW_RATE_NM_PER_S_DEFAULT;

  sanitizeConfig(cfg);
  return cfg;
}

inline bool validateConfig(const PersistedConfig& cfg) {
  if (cfg.magic != kConfigMagic) {
    return false;
  }
  if (cfg.version != kConfigVersion) {
    return false;
  }
  if (cfg.struct_size != static_cast<uint16_t>(sizeof(PersistedConfig))) {
    return false;
  }
  if (cfg.crc32 != computeConfigCrc32(cfg)) {
    return false;
  }
  if (cfg.steering_range_deg < STEERING_RANGE_DEG_MIN ||
      cfg.steering_range_deg > STEERING_RANGE_DEG_MAX) {
    return false;
  }
  if (cfg.invert_steering > 1U || cfg.invert_ffb > 1U) {
    return false;
  }
  if (cfg.base_damper > 100U) {
    return false;
  }
  if (cfg.base_friction > BASE_FRICTION_MAX || cfg.ffb_smooth > 100U) {
    return false;
  }
  if (!std::isfinite(cfg.softlock_stiffness) || cfg.softlock_stiffness < 0.0f ||
      cfg.softlock_stiffness > 2.0f) {
    return false;
  }
  if (!std::isfinite(cfg.softlock_damping) || cfg.softlock_damping < 0.0f ||
      cfg.softlock_damping > 0.2f) {
    return false;
  }
  if (!std::isfinite(cfg.vel_lpf_hz) || cfg.vel_lpf_hz < 5.0f ||
      cfg.vel_lpf_hz > 120.0f) {
    return false;
  }
  if (!std::isfinite(cfg.max_torque_nm) || cfg.max_torque_nm < 0.0f ||
      cfg.max_torque_nm > MAX_TORQUE_NM_HARD_CEILING) {
    return false;
  }
  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    const PedalChannelConfig& p = cfg.pedals[i];
    if (p.deadzone_low_pct > 45U || p.deadzone_high_pct > 45U) {
      return false;
    }
    if (!std::isfinite(p.gamma) || p.gamma < 0.25f || p.gamma > 4.0f) {
      return false;
    }
  }
  if (cfg.uart_baudrate != 115200UL && cfg.uart_baudrate != 460800UL &&
      cfg.uart_baudrate != 921600UL) {
    return false;
  }
  if (cfg.comm_timeout_ms < 10U || cfg.comm_timeout_ms > 500U) {
    return false;
  }
  if (cfg.anti_osc > 100U) {
    return false;
  }
  if (!std::isfinite(cfg.max_safe_vel_dps) ||
      cfg.max_safe_vel_dps < MAX_SAFE_VEL_DPS_MIN ||
      cfg.max_safe_vel_dps > MAX_SAFE_VEL_DPS_MAX) {
    return false;
  }
  if (!std::isfinite(cfg.torque_slew_nm_s) || cfg.torque_slew_nm_s < 0.0f ||
      cfg.torque_slew_nm_s > TORQUE_SLEW_RATE_NM_PER_S_MAX) {
    return false;
  }
  return true;
}

} // namespace ffb

#endif /* PERSISTED_CONFIG_HPP */
