#include "CommandRouter.hpp"

#include "ODriveAscii.hpp"

#include <cstring>

namespace ffb {
namespace {

struct BufOutState {
  char*       buf = nullptr;
  std::size_t cap = 0U;
  std::size_t len = 0U;
};

void bufOutputFn(const char* data, std::size_t len, void* user_ctx) {
  auto* st = static_cast<BufOutState*>(user_ctx);
  if (st == nullptr || st->buf == nullptr || st->cap == 0U) {
    return;
  }
  const std::size_t avail = (st->cap > st->len + 1U) ? (st->cap - st->len - 1U) : 0U;
  const std::size_t copy_n = (len < avail) ? len : avail;
  if (copy_n > 0U) {
    std::memcpy(st->buf + st->len, data, copy_n);
    st->len += copy_n;
  }
  st->buf[st->len] = '\0';
}

bool appendText(char* buf, std::size_t cap, std::size_t& pos, const char* s) {
  if (buf == nullptr || s == nullptr) {
    return false;
  }
  while (*s != '\0') {
    if (pos + 1U >= cap) {
      return false;
    }
    buf[pos++] = *s++;
  }
  buf[pos] = '\0';
  return true;
}

bool appendCh(char* buf, std::size_t cap, std::size_t& pos, char c) {
  if (buf == nullptr || pos + 1U >= cap) {
    return false;
  }
  buf[pos++] = c;
  buf[pos]   = '\0';
  return true;
}

bool strEq(const char* a, const char* b) {
  return (a != nullptr && b != nullptr && std::strcmp(a, b) == 0);
}

bool trimToken(const char* src, char* dst, std::size_t dst_cap) {
  if (src == nullptr || dst == nullptr || dst_cap == 0U) {
    return false;
  }
  while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') {
    ++src;
  }
  std::size_t len = std::strlen(src);
  while (len > 0U && (src[len - 1U] == ' ' || src[len - 1U] == '\t' ||
                      src[len - 1U] == '\r' || src[len - 1U] == '\n')) {
    --len;
  }
  if (len == 0U || len >= dst_cap) {
    dst[0] = '\0';
    return false;
  }
  std::memcpy(dst, src, len);
  dst[len] = '\0';
  return true;
}

} // namespace

void CommandRouter::emitBracketed(const char* req, const char* payload,
                                  OutputFn out_fn, void* user_ctx) const {
  if (out_fn == nullptr || req == nullptr || payload == nullptr) {
    return;
  }
  char        line[160];
  std::size_t pos = 0U;
  if (!appendCh(line, sizeof(line), pos, '[') ||
      !appendText(line, sizeof(line), pos, req) ||
      !appendCh(line, sizeof(line), pos, '|') ||
      !appendText(line, sizeof(line), pos, payload) ||
      !appendText(line, sizeof(line), pos, "]\n")) {
    return;
  }
  out_fn(line, pos, user_ctx);
}

void CommandRouter::emitUint(const char* req, uint32_t val, OutputFn out_fn,
                             void* user_ctx) const {
  char num[16];
  if (ODriveAscii::formatUint32(num, sizeof(num), val) == 0U) {
    emitBracketed(req, "ERR", out_fn, user_ctx);
    return;
  }
  emitBracketed(req, num, out_fn, user_ctx);
}

void CommandRouter::emitFloat(const char* req, float val, uint8_t decimals,
                              OutputFn out_fn, void* user_ctx) const {
  char num[24];
  if (ODriveAscii::formatFloat(num, sizeof(num), val, decimals) == 0U) {
    emitBracketed(req, "ERR", out_fn, user_ctx);
    return;
  }
  emitBracketed(req, num, out_fn, user_ctx);
}

void CommandRouter::syncSubsystems() {
  if (ctx_.config == nullptr) {
    return;
  }
  sanitizeConfig(*ctx_.config);
  if (ctx_.axis != nullptr) {
    ctx_.axis->configure(*ctx_.config, ctx_.sample_rate_hz);
  }
  if (ctx_.pedals != nullptr) {
    ctx_.pedals->configure(*ctx_.config);
  }
  if (ctx_.safety != nullptr) {
    ctx_.safety->configure(*ctx_.config);
  }
}

void CommandRouter::emitDump(OutputFn out_fn, void* user_ctx) const {
  if (ctx_.config == nullptr) {
    emitBracketed("sys.dump?", "ERR", out_fn, user_ctx);
    return;
  }
  const PersistedConfig& c = *ctx_.config;
  emitUint("axis.range", c.steering_range_deg, out_fn, user_ctx);
  emitUint("axis.invert", c.invert_steering, out_fn, user_ctx);
  emitUint("axis.invert_ffb", c.invert_ffb, out_fn, user_ctx);
  emitFloat("axis.sl_stiff", c.softlock_stiffness, 3U, out_fn, user_ctx);
  emitFloat("axis.sl_damp", c.softlock_damping, 3U, out_fn, user_ctx);
  emitFloat("axis.lpf", c.vel_lpf_hz, 1U, out_fn, user_ctx);
  emitFloat("axis.max_nm", c.max_torque_nm, 2U, out_fn, user_ctx);
  emitFloat("axis.slew", c.torque_slew_nm_s, 1U, out_fn, user_ctx);
  emitFloat("axis.max_vel", c.max_safe_vel_dps, 1U, out_fn, user_ctx);

  emitUint("fx.gain", c.master_gain, out_fn, user_ctx);
  emitUint("fx.constant", c.constant_gain, out_fn, user_ctx);
  emitUint("fx.spring", c.spring_gain, out_fn, user_ctx);
  emitUint("fx.damper", c.damper_gain, out_fn, user_ctx);
  emitUint("fx.friction", c.friction_gain, out_fn, user_ctx);
  emitUint("fx.periodic", c.periodic_gain, out_fn, user_ctx);
  emitUint("fx.idle_spring", c.idle_spring, out_fn, user_ctx);
  emitUint("fx.base_damper", c.base_damper, out_fn, user_ctx);
  emitUint("fx.base_friction", c.base_friction, out_fn, user_ctx);
  emitUint("fx.smooth", c.ffb_smooth, out_fn, user_ctx);
  emitUint("fx.anti_osc", c.anti_osc, out_fn, user_ctx);

  for (uint8_t ch = 0U; ch < kPedalChannelCount; ++ch) {
    const PedalChannelConfig& p = c.pedals[ch];
    const char                d = static_cast<char>('0' + ch);
    char                      key[24];

    auto makeKey = [&](const char* suffix) {
      std::size_t pos = 0U;
      (void)appendText(key, sizeof(key), pos, "ped.");
      (void)appendCh(key, sizeof(key), pos, d);
      (void)appendCh(key, sizeof(key), pos, '.');
      (void)appendText(key, sizeof(key), pos, suffix);
    };

    makeKey("en");
    emitUint(key, p.enabled, out_fn, user_ctx);
    makeKey("inv");
    emitUint(key, p.invert, out_fn, user_ctx);
    makeKey("min");
    emitUint(key, p.raw_min, out_fn, user_ctx);
    makeKey("max");
    emitUint(key, p.raw_max, out_fn, user_ctx);
    makeKey("dz_lo");
    emitUint(key, p.deadzone_low_pct, out_fn, user_ctx);
    makeKey("dz_hi");
    emitUint(key, p.deadzone_high_pct, out_fn, user_ctx);
    makeKey("gamma");
    emitFloat(key, p.gamma, 2U, out_fn, user_ctx);
  }

  const uint8_t tele = (ctx_.telemetry_hz != nullptr) ? *ctx_.telemetry_hz : 0U;
  emitUint("sys.tele", tele, out_fn, user_ctx);
}

void CommandRouter::handleSystem(const char* req, const char* cmd, bool is_query,
                                 bool is_action, bool has_val,
                                 const char* val_str, OutputFn out_fn,
                                 void* user_ctx) {
  if (strEq(cmd, "info") && is_query) {
    emitBracketed(req, "fw=0.1,mcu=F303,caps=ffb+cdc", out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "state") && is_query) {
    const char* st_name =
        (ctx_.safety != nullptr) ? SafetyFsm::stateName(ctx_.safety->state())
                                 : "UNKNOWN";
    const float vbus =
        (ctx_.motor_feedback != nullptr) ? ctx_.motor_feedback->vbus_volts : 0.0f;
    const uint32_t err =
        (ctx_.motor_feedback != nullptr) ? ctx_.motor_feedback->axis_error : 0U;

    char        payload[96];
    std::size_t pos = 0U;
    char        vbuf[16];
    char        ebuf[16];
    (void)ODriveAscii::formatFloat(vbuf, sizeof(vbuf), vbus, 1U);
    (void)ODriveAscii::formatUint32(ebuf, sizeof(ebuf), err);
    if (appendText(payload, sizeof(payload), pos, st_name) &&
        appendText(payload, sizeof(payload), pos, ",vbus=") &&
        appendText(payload, sizeof(payload), pos, vbuf) &&
        appendText(payload, sizeof(payload), pos, ",err=") &&
        appendText(payload, sizeof(payload), pos, ebuf)) {
      emitBracketed(req, payload, out_fn, user_ctx);
    } else {
      emitBracketed(req, "ERR", out_fn, user_ctx);
    }
    return;
  }

  if (strEq(cmd, "arm") && is_action) {
    if (ctx_.safety == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    const bool zeroed = (ctx_.axis != nullptr) ? ctx_.axis->isZeroed() : false;
    if (ctx_.safety->arm(zeroed)) {
      if (ctx_.axis != nullptr && !zeroed) {
        ctx_.axis->setZeroCurrent();
      }
      emitBracketed(req, "OK", out_fn, user_ctx);
    } else {
      emitBracketed(req, "ERR", out_fn, user_ctx);
    }
    return;
  }

  if (strEq(cmd, "disarm") && is_action) {
    if (ctx_.safety == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    ctx_.safety->disarm();
    emitBracketed(req, "OK", out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "cal") && is_action) {
    if (ctx_.safety != nullptr && ctx_.safety->startCalibration()) {
      emitBracketed(req, "STARTED", out_fn, user_ctx);
    } else {
      emitBracketed(req, "ERR", out_fn, user_ctx);
    }
    return;
  }

  if (strEq(cmd, "clear") && is_action) {
    if (ctx_.safety == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    ctx_.safety->clearFault();
    emitBracketed(req, "OK", out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "save") && is_action) {
    if (ctx_.safety != nullptr &&
        (ctx_.safety->state() == SystemState::ActiveFfb ||
         ctx_.safety->state() == SystemState::Calibrate)) {
      emitBracketed(req, "ERR_ARMED", out_fn, user_ctx);
      return;
    }
    if (ctx_.config == nullptr || ctx_.storage == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    sanitizeConfig(*ctx_.config);
    emitBracketed(req, ctx_.storage->save(*ctx_.config) ? "OK" : "ERR", out_fn,
                  user_ctx);
    return;
  }

  if (strEq(cmd, "defaults") && is_action) {
    if (ctx_.config == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    *ctx_.config = makeDefaultConfig();
    syncSubsystems();
    emitBracketed(req, "OK", out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "dump") && is_query) {
    emitDump(out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "tele")) {
    if (ctx_.telemetry_hz == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    if (is_query) {
      emitUint(req, *ctx_.telemetry_hz, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t hz = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, hz) || hz > 50U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      *ctx_.telemetry_hz = static_cast<uint8_t>(hz);
      emitBracketed(req, "OK", out_fn, user_ctx);
      return;
    }
  }

  emitBracketed(req, "ERR", out_fn, user_ctx);
}

void CommandRouter::handleAxis(const char* req, const char* cmd, bool is_query,
                               bool is_action, bool has_val,
                               const char* val_str, OutputFn out_fn,
                               void* user_ctx) {
  if (strEq(cmd, "zero") && is_action) {
    if (ctx_.axis == nullptr) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    ctx_.axis->setZeroCurrent();
    emitBracketed(req, "OK", out_fn, user_ctx);
    return;
  }

  if (ctx_.config == nullptr) {
    emitBracketed(req, "ERR", out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "range")) {
    if (is_query) {
      emitUint(req, ctx_.config->steering_range_deg, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t deg = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, deg) ||
          deg < STEERING_RANGE_DEG_MIN || deg > STEERING_RANGE_DEG_MAX) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->steering_range_deg = static_cast<uint16_t>(deg);
      syncSubsystems();
      emitUint(req, ctx_.config->steering_range_deg, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "invert")) {
    if (is_query) {
      emitUint(req, ctx_.config->invert_steering, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t inv = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, inv) || inv > 1U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->invert_steering = static_cast<uint8_t>(inv);
      syncSubsystems();
      emitUint(req, ctx_.config->invert_steering, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "invert_ffb")) {
    if (is_query) {
      emitUint(req, ctx_.config->invert_ffb, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t inv = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, inv) || inv > 1U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->invert_ffb = static_cast<uint8_t>(inv);
      syncSubsystems();
      emitUint(req, ctx_.config->invert_ffb, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "max_nm")) {
    if (is_query) {
      emitFloat(req, ctx_.config->max_torque_nm, 2U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float nm = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, nm) || nm < 0.0f ||
          nm > MAX_TORQUE_NM_HARD_CEILING) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->max_torque_nm = nm;
      syncSubsystems();
      emitFloat(req, ctx_.config->max_torque_nm, 2U, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "lpf")) {
    if (is_query) {
      emitFloat(req, ctx_.config->vel_lpf_hz, 1U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float hz = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, hz) || hz < 5.0f ||
          hz > 120.0f) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->vel_lpf_hz = hz;
      syncSubsystems();
      emitFloat(req, ctx_.config->vel_lpf_hz, 1U, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "sl_stiff")) {
    if (is_query) {
      emitFloat(req, ctx_.config->softlock_stiffness, 3U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float v = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, v) || v < 0.0f || v > 2.0f) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->softlock_stiffness = v;
      syncSubsystems();
      emitFloat(req, ctx_.config->softlock_stiffness, 3U, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "sl_damp")) {
    if (is_query) {
      emitFloat(req, ctx_.config->softlock_damping, 3U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float v = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, v) || v < 0.0f || v > 0.2f) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->softlock_damping = v;
      syncSubsystems();
      emitFloat(req, ctx_.config->softlock_damping, 3U, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "slew")) {
    if (is_query) {
      emitFloat(req, ctx_.config->torque_slew_nm_s, 1U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float v = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, v) || v < 0.0f ||
          v > TORQUE_SLEW_RATE_NM_PER_S_MAX) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->torque_slew_nm_s = v;
      syncSubsystems();
      emitFloat(req, ctx_.config->torque_slew_nm_s, 1U, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "max_vel")) {
    if (is_query) {
      emitFloat(req, ctx_.config->max_safe_vel_dps, 1U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float v = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, v) ||
          v < MAX_SAFE_VEL_DPS_MIN || v > MAX_SAFE_VEL_DPS_MAX) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      ctx_.config->max_safe_vel_dps = v;
      syncSubsystems();
      emitFloat(req, ctx_.config->max_safe_vel_dps, 1U, out_fn, user_ctx);
      return;
    }
  }

  emitBracketed(req, "ERR", out_fn, user_ctx);
}

void CommandRouter::handleEffects(const char* req, const char* cmd, bool is_query,
                                  bool is_action, bool has_val,
                                  const char* val_str, OutputFn out_fn,
                                  void* user_ctx) {
  (void)is_action;
  if (ctx_.config == nullptr) {
    emitBracketed(req, "ERR", out_fn, user_ctx);
    return;
  }

  uint16_t* field   = nullptr;
  uint16_t  max_val = 200U;

  if (strEq(cmd, "gain")) {
    field = &ctx_.config->master_gain;
  } else if (strEq(cmd, "constant")) {
    field = &ctx_.config->constant_gain;
  } else if (strEq(cmd, "spring")) {
    field = &ctx_.config->spring_gain;
  } else if (strEq(cmd, "damper")) {
    field = &ctx_.config->damper_gain;
  } else if (strEq(cmd, "friction")) {
    field = &ctx_.config->friction_gain;
  } else if (strEq(cmd, "periodic")) {
    field = &ctx_.config->periodic_gain;
  } else if (strEq(cmd, "idle_spring")) {
    field   = &ctx_.config->idle_spring;
    max_val = 100U;
  } else if (strEq(cmd, "base_damper")) {
    field   = &ctx_.config->base_damper;
    max_val = 100U;
  } else if (strEq(cmd, "base_friction")) {
    field   = &ctx_.config->base_friction;
    max_val = static_cast<uint16_t>(BASE_FRICTION_MAX);
  } else if (strEq(cmd, "smooth")) {
    field   = &ctx_.config->ffb_smooth;
    max_val = 100U;
  } else if (strEq(cmd, "anti_osc")) {
    field   = &ctx_.config->anti_osc;
    max_val = 100U;
  }

  if (field != nullptr) {
    if (is_query) {
      emitUint(req, *field, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > max_val) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      *field = static_cast<uint16_t>(v);
      syncSubsystems();
      emitUint(req, *field, out_fn, user_ctx);
      return;
    }
  }

  emitBracketed(req, "ERR", out_fn, user_ctx);
}

void CommandRouter::handlePedals(const char* req, const char* sub, bool is_query,
                                 bool is_action, bool has_val,
                                 const char* val_str, OutputFn out_fn,
                                 void* user_ctx) {
  if (ctx_.config == nullptr || sub == nullptr || sub[0] < '0' ||
      sub[0] >= static_cast<char>('0' + kPedalChannelCount) || sub[1] != '.') {
    emitBracketed(req, "ERR", out_fn, user_ctx);
    return;
  }

  const uint8_t       ch  = static_cast<uint8_t>(sub[0] - '0');
  const char*         cmd = sub + 2;
  PedalChannelConfig& p   = ctx_.config->pedals[ch];

  if (strEq(cmd, "cal_min") && is_action) {
    if (ctx_.pedals == nullptr || !ctx_.pedals->snapshotCalMin(ch, *ctx_.config)) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    syncSubsystems();
    emitUint(req, p.raw_min, out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "cal_max") && is_action) {
    if (ctx_.pedals == nullptr || !ctx_.pedals->snapshotCalMax(ch, *ctx_.config)) {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
    syncSubsystems();
    emitUint(req, p.raw_max, out_fn, user_ctx);
    return;
  }

  if (strEq(cmd, "min")) {
    if (is_query) {
      emitUint(req, p.raw_min, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > 65535U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.raw_min = static_cast<uint16_t>(v);
      syncSubsystems();
      emitUint(req, p.raw_min, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "max")) {
    if (is_query) {
      emitUint(req, p.raw_max, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > 65535U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.raw_max = static_cast<uint16_t>(v);
      syncSubsystems();
      emitUint(req, p.raw_max, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "gamma")) {
    if (is_query) {
      emitFloat(req, p.gamma, 2U, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      float g = 0.0f;
      if (!ODriveAscii::parseFloatLine(val_str, g) || g < 0.25f || g > 4.0f) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.gamma = g;
      syncSubsystems();
      emitFloat(req, p.gamma, 2U, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "en")) {
    if (is_query) {
      emitUint(req, p.enabled, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > 1U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.enabled = static_cast<uint8_t>(v);
      syncSubsystems();
      emitUint(req, p.enabled, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "inv")) {
    if (is_query) {
      emitUint(req, p.invert, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > 1U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.invert = static_cast<uint8_t>(v);
      syncSubsystems();
      emitUint(req, p.invert, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "dz_lo") || strEq(cmd, "dz_low")) {
    if (is_query) {
      emitUint(req, p.deadzone_low_pct, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > 45U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.deadzone_low_pct = static_cast<uint8_t>(v);
      syncSubsystems();
      emitUint(req, p.deadzone_low_pct, out_fn, user_ctx);
      return;
    }
  }

  if (strEq(cmd, "dz_hi") || strEq(cmd, "dz_high")) {
    if (is_query) {
      emitUint(req, p.deadzone_high_pct, out_fn, user_ctx);
      return;
    }
    if (has_val) {
      uint32_t v = 0U;
      if (!ODriveAscii::parseUint32Line(val_str, v) || v > 45U) {
        emitBracketed(req, "ERR", out_fn, user_ctx);
        return;
      }
      p.deadzone_high_pct = static_cast<uint8_t>(v);
      syncSubsystems();
      emitUint(req, p.deadzone_high_pct, out_fn, user_ctx);
      return;
    }
  }

  emitBracketed(req, "ERR", out_fn, user_ctx);
}

void CommandRouter::processLine(const char* line, OutputFn out_fn,
                                void* user_ctx) {
  char req[96];
  if (!trimToken(line, req, sizeof(req))) {
    return;
  }

  char        work[96];
  std::memcpy(work, req, std::strlen(req) + 1U);

  char* eq       = std::strchr(work, '=');
  bool  has_val  = false;
  char* val_str  = nullptr;
  bool  is_query = false;
  bool  is_action = false;

  if (eq != nullptr) {
    *eq     = '\0';
    has_val = true;
    val_str = eq + 1;
  } else {
    const std::size_t klen = std::strlen(work);
    if (klen > 1U && work[klen - 1U] == '?') {
      is_query        = true;
      work[klen - 1U] = '\0';
    } else if (klen > 1U && work[klen - 1U] == '!') {
      is_action       = true;
      work[klen - 1U] = '\0';
    } else {
      emitBracketed(req, "ERR", out_fn, user_ctx);
      return;
    }
  }

  char* dot = std::strchr(work, '.');
  if (dot == nullptr || dot == work || dot[1] == '\0') {
    emitBracketed(req, "ERR", out_fn, user_ctx);
    return;
  }
  *dot       = '\0';
  char* cls  = work;
  char* rest = dot + 1;

  if (strEq(cls, "sys")) {
    handleSystem(req, rest, is_query, is_action, has_val, val_str, out_fn,
                 user_ctx);
  } else if (strEq(cls, "axis")) {
    handleAxis(req, rest, is_query, is_action, has_val, val_str, out_fn,
               user_ctx);
  } else if (strEq(cls, "fx")) {
    handleEffects(req, rest, is_query, is_action, has_val, val_str, out_fn,
                  user_ctx);
  } else if (strEq(cls, "ped")) {
    handlePedals(req, rest, is_query, is_action, has_val, val_str, out_fn,
                 user_ctx);
  } else {
    emitBracketed(req, "ERR", out_fn, user_ctx);
  }
}

std::size_t CommandRouter::processLine(const char* line, char* resp_buf,
                                       std::size_t resp_cap) {
  if (resp_buf == nullptr || resp_cap == 0U) {
    return 0U;
  }
  resp_buf[0] = '\0';
  BufOutState st{resp_buf, resp_cap, 0U};
  processLine(line, bufOutputFn, &st);
  return st.len;
}

std::size_t CommandRouter::formatTelemetry(const TelemetryFrame& frame,
                                           char* buf, std::size_t cap) {
  if (buf == nullptr || cap < 4U) {
    if (buf != nullptr && cap > 0U) {
      buf[0] = '\0';
    }
    return 0U;
  }

  std::size_t pos = 0U;
  auto pushStr    = [&](const char* s) { return appendText(buf, cap, pos, s); };
  auto pushCh     = [&](char c) { return appendCh(buf, cap, pos, c); };
  auto pushUint   = [&](uint32_t v) {
    char tmp[16];
    return ODriveAscii::formatUint32(tmp, sizeof(tmp), v) > 0U && pushStr(tmp);
  };
  auto pushFloat = [&](float v, uint8_t dec) {
    char tmp[24];
    return ODriveAscii::formatFloat(tmp, sizeof(tmp), v, dec) > 0U && pushStr(tmp);
  };
  auto pushHex = [&](uint32_t v) {
    char tmp[16];
    return ODriveAscii::formatHex32(tmp, sizeof(tmp), v) > 0U && pushStr(tmp);
  };

  if (!pushStr("#T,") || !pushUint(static_cast<uint32_t>(frame.state)) ||
      !pushCh(',') || !pushFloat(frame.deg, 2U) || !pushCh(',') ||
      !pushFloat(frame.vel_dps, 1U) || !pushCh(',') ||
      !pushFloat(frame.torque_nm, 3U) || !pushCh(',') ||
      !pushFloat(frame.vbus_volts, 1U)) {
    buf[0] = '\0';
    return 0U;
  }

  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    if (!pushCh(',') || !pushUint(frame.raw_pedals[i])) {
      buf[0] = '\0';
      return 0U;
    }
  }
  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    if (!pushCh(',') || !pushUint(frame.hid_pedals[i])) {
      buf[0] = '\0';
      return 0U;
    }
  }

  if (!pushCh(',') || !pushHex(frame.buttons) || !pushCh('\n')) {
    buf[0] = '\0';
    return 0U;
  }

  return pos;
}

} // namespace ffb
