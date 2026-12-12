#include "ODriveAscii.hpp"

#include <cmath>
#include <cstring>

namespace ffb {
namespace {

bool isAsciiSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool isDigit(char c) {
  return c >= '0' && c <= '9';
}

const char* skipSpaces(const char* p) {
  while (p != nullptr && *p != '\0' && isAsciiSpace(*p)) {
    ++p;
  }
  return p;
}

bool appendStr(char* buf, std::size_t cap, std::size_t& pos, const char* str) {
  if (buf == nullptr || str == nullptr) {
    return false;
  }
  while (*str != '\0') {
    if (pos + 1U >= cap) {
      return false;
    }
    buf[pos++] = *str++;
  }
  buf[pos] = '\0';
  return true;
}

bool appendChar(char* buf, std::size_t cap, std::size_t& pos, char c) {
  if (buf == nullptr || pos + 1U >= cap) {
    return false;
  }
  buf[pos++] = c;
  buf[pos]   = '\0';
  return true;
}

float pow10Float(int32_t exp) {
  static constexpr float kPosPow10[] = {
      1e1f, 1e2f, 1e4f, 1e8f, 1e16f, 1e32f,
  };
  float   result = 1.0f;
  int32_t e      = (exp < 0) ? -exp : exp;
  for (uint8_t bit = 0U; bit < 6U && e > 0; ++bit) {
    if ((e & 1) != 0) {
      result *= kPosPow10[bit];
    }
    e >>= 1;
  }
  return result;
}

} // namespace

std::size_t ODriveAscii::formatUint32(char* buf, std::size_t cap, uint32_t value) {
  if (buf == nullptr || cap < 2U) {
    if (buf != nullptr && cap > 0U) {
      buf[0] = '\0';
    }
    return 0U;
  }

  char        rev[12];
  std::size_t rev_len = 0U;
  uint32_t    v       = value;
  do {
    rev[rev_len++] = static_cast<char>('0' + (v % 10U));
    v /= 10U;
  } while (v != 0U);

  if (rev_len + 1U > cap) {
    buf[0] = '\0';
    return 0U;
  }

  for (std::size_t i = 0U; i < rev_len; ++i) {
    buf[i] = rev[rev_len - 1U - i];
  }
  buf[rev_len] = '\0';
  return rev_len;
}

std::size_t ODriveAscii::formatInt32(char* buf, std::size_t cap, int32_t value) {
  if (buf == nullptr || cap < 2U) {
    if (buf != nullptr && cap > 0U) {
      buf[0] = '\0';
    }
    return 0U;
  }

  std::size_t pos = 0U;
  uint32_t    mag = 0U;
  if (value < 0) {
    if (!appendChar(buf, cap, pos, '-')) {
      buf[0] = '\0';
      return 0U;
    }
    mag = static_cast<uint32_t>(-(value + 1)) + 1U;
  } else {
    mag = static_cast<uint32_t>(value);
  }

  const std::size_t written = formatUint32(buf + pos, cap - pos, mag);
  if (written == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  return pos + written;
}

std::size_t ODriveAscii::formatHex32(char* buf, std::size_t cap, uint32_t value) {
  if (buf == nullptr || cap < 2U) {
    if (buf != nullptr && cap > 0U) {
      buf[0] = '\0';
    }
    return 0U;
  }

  static constexpr char kHex[] = "0123456789ABCDEF";
  char                  rev[8];
  std::size_t           rev_len = 0U;
  uint32_t              v       = value;
  do {
    rev[rev_len++] = kHex[v & 0x0FUL];
    v >>= 4U;
  } while (v != 0U);

  if (rev_len + 1U > cap) {
    buf[0] = '\0';
    return 0U;
  }

  for (std::size_t i = 0U; i < rev_len; ++i) {
    buf[i] = rev[rev_len - 1U - i];
  }
  buf[rev_len] = '\0';
  return rev_len;
}

std::size_t ODriveAscii::formatFloat(char* buf, std::size_t cap, float value,
                                     uint8_t decimals) {
  if (buf == nullptr || cap < 2U) {
    if (buf != nullptr && cap > 0U) {
      buf[0] = '\0';
    }
    return 0U;
  }

  if (decimals > 6U) {
    decimals = 6U;
  }

  if (!std::isfinite(value)) {
    value = 0.0f;
  }

  static constexpr uint32_t kScales[] = {
      1UL, 10UL, 100UL, 1000UL, 10000UL, 100000UL, 1000000UL,
  };
  const uint32_t scale = kScales[decimals];

  bool  neg   = (value < 0.0f);
  float abs_v = neg ? -value : value;

  float       int_part_f = 0.0f;
  const float frac_f     = std::modff(abs_v, &int_part_f);
  uint32_t    int_part   = (int_part_f >= 4294967040.0f)
                               ? 4294967040UL
                               : static_cast<uint32_t>(int_part_f);
  uint32_t    frac_part  = 0U;

  if (decimals > 0U) {
    frac_part = static_cast<uint32_t>(frac_f * static_cast<float>(scale) + 0.5f);
    if (frac_part >= scale) {
      frac_part -= scale;
      ++int_part;
    }
  } else {
    if (frac_f >= 0.5f) {
      ++int_part;
    }
  }

  if (int_part == 0U && frac_part == 0U) {
    neg = false;
  }

  std::size_t pos = 0U;
  if (neg) {
    if (!appendChar(buf, cap, pos, '-')) {
      buf[0] = '\0';
      return 0U;
    }
  }

  const std::size_t int_written = formatUint32(buf + pos, cap - pos, int_part);
  if (int_written == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += int_written;

  if (decimals > 0U) {
    if (!appendChar(buf, cap, pos, '.')) {
      buf[0] = '\0';
      return 0U;
    }
    if (pos + decimals >= cap) {
      buf[0] = '\0';
      return 0U;
    }
    uint32_t f = frac_part;
    for (uint8_t i = 0U; i < decimals; ++i) {
      buf[pos + decimals - 1U - i] = static_cast<char>('0' + (f % 10U));
      f /= 10U;
    }
    pos += decimals;
    buf[pos] = '\0';
  }

  return pos;
}

std::size_t ODriveAscii::formatTorque(char* buf, std::size_t cap, float torque_nm,
                                      uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "c ")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendChar(buf, cap, pos, ' ')) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t fl_w = formatFloat(buf + pos, cap - pos, torque_nm, 3U);
  if (fl_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += fl_w;
  if (!appendChar(buf, cap, pos, '\n')) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatFeedbackRequest(char* buf, std::size_t cap,
                                               uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "f ")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendChar(buf, cap, pos, '\n')) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatSetState(char* buf, std::size_t cap,
                                        AxisState state, uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "w axis")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendStr(buf, cap, pos, ".requested_state ")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t st_w =
      formatUint32(buf + pos, cap - pos, static_cast<uint32_t>(state));
  if (st_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += st_w;
  if (!appendChar(buf, cap, pos, '\n')) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatWatchdogFeed(char* buf, std::size_t cap,
                                            uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "u ")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendChar(buf, cap, pos, '\n')) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatReadVbus(char* buf, std::size_t cap) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "r vbus_voltage\n")) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatReadError(char* buf, std::size_t cap,
                                         uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "r axis")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendStr(buf, cap, pos, ".error\n")) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatReadEncoderReady(char* buf, std::size_t cap,
                                                uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "r axis")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendStr(buf, cap, pos, ".encoder.is_ready\n")) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatReadCurrentState(char* buf, std::size_t cap,
                                                uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "r axis")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendStr(buf, cap, pos, ".current_state\n")) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatClearErrors(char* buf, std::size_t cap) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "sc\n")) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

std::size_t ODriveAscii::formatClearAxisError(char* buf, std::size_t cap,
                                              uint8_t step, uint8_t axis) {
  if (buf == nullptr || cap == 0U) {
    return 0U;
  }
  const char* suffix = nullptr;
  switch (step) {
  case 0U:
    suffix = ".error 0\n";
    break;
  case 1U:
    suffix = ".motor.error 0\n";
    break;
  case 2U:
    suffix = ".encoder.error 0\n";
    break;
  case 3U:
    suffix = ".controller.error 0\n";
    break;
  default:
    buf[0] = '\0';
    return 0U;
  }

  std::size_t pos = 0U;
  if (!appendStr(buf, cap, pos, "w axis")) {
    buf[0] = '\0';
    return 0U;
  }
  const std::size_t ax_w = formatUint32(buf + pos, cap - pos, axis);
  if (ax_w == 0U) {
    buf[0] = '\0';
    return 0U;
  }
  pos += ax_w;
  if (!appendStr(buf, cap, pos, suffix)) {
    buf[0] = '\0';
    return 0U;
  }
  return pos;
}

bool ODriveAscii::parseFloatToken(const char* str, const char** end_out,
                                  float& out) {
  if (str == nullptr) {
    return false;
  }

  const char* p = str;
  bool        neg = false;
  if (*p == '-') {
    neg = true;
    ++p;
  } else if (*p == '+') {
    ++p;
  }

  uint64_t mantissa    = 0ULL;
  uint8_t  sig_digits  = 0U;
  int32_t  frac_exp    = 0;
  int32_t  extra_exp   = 0;
  bool     has_digits  = false;
  bool     seen_dot    = false;

  while (*p != '\0') {
    if (isDigit(*p)) {
      has_digits = true;
      const uint64_t d = static_cast<uint64_t>(*p - '0');
      if (sig_digits < 18U) {
        if (mantissa != 0ULL || d != 0ULL) {
          mantissa = mantissa * 10ULL + d;
          ++sig_digits;
        }
        if (seen_dot) {
          --frac_exp;
        }
      } else {
        if (!seen_dot) {
          ++extra_exp;
        }
      }
      ++p;
    } else if (*p == '.' && !seen_dot) {
      seen_dot = true;
      ++p;
    } else {
      break;
    }
  }

  if (!has_digits) {
    return false;
  }

  int32_t exp_val = 0;
  if (*p == 'e' || *p == 'E') {
    const char* exp_p    = p + 1;
    bool        exp_neg  = false;
    if (*exp_p == '-') {
      exp_neg = true;
      ++exp_p;
    } else if (*exp_p == '+') {
      ++exp_p;
    }
    if (!isDigit(*exp_p)) {
      return false;
    }
    int32_t raw_exp = 0;
    while (isDigit(*exp_p)) {
      if (raw_exp < 10000) {
        raw_exp = raw_exp * 10 + static_cast<int32_t>(*exp_p - '0');
      }
      ++exp_p;
    }
    exp_val = exp_neg ? -raw_exp : raw_exp;
    p       = exp_p;
  }

  float result = 0.0f;
  if (mantissa != 0ULL) {
    const int32_t total_exp = exp_val + frac_exp + extra_exp;
    if (total_exp > 38) {
      return false;
    }
    if (total_exp < -45) {
      result = 0.0f;
    } else {
      result = static_cast<float>(mantissa);
      if (total_exp > 0) {
        result *= pow10Float(total_exp);
      } else if (total_exp < 0) {
        result /= pow10Float(total_exp);
      }
      if (!std::isfinite(result)) {
        return false;
      }
      if (neg) {
        result = -result;
      }
    }
  }

  out = result;
  if (end_out != nullptr) {
    *end_out = p;
  }
  return true;
}

bool ODriveAscii::parseFloatLine(const char* line, float& out) {
  if (line == nullptr) {
    return false;
  }
  const char* p = skipSpaces(line);
  if (*p == '\0') {
    return false;
  }
  const char* end_ptr = nullptr;
  float       val     = 0.0f;
  if (!parseFloatToken(p, &end_ptr, val)) {
    return false;
  }
  const char* tail = skipSpaces(end_ptr);
  if (*tail != '\0') {
    return false;
  }
  out = val;
  return true;
}

bool ODriveAscii::parseUint32Line(const char* line, uint32_t& out) {
  if (line == nullptr) {
    return false;
  }
  const char* p = skipSpaces(line);
  if (*p == '+') {
    ++p;
  }
  if (!isDigit(*p)) {
    return false;
  }

  uint64_t acc = 0ULL;
  while (isDigit(*p)) {
    acc = acc * 10ULL + static_cast<uint64_t>(*p - '0');
    if (acc > 0xFFFFFFFFULL) {
      return false;
    }
    ++p;
  }

  const char* tail = skipSpaces(p);
  if (*tail != '\0') {
    return false;
  }

  out = static_cast<uint32_t>(acc);
  return true;
}

bool ODriveAscii::parseAxisErrorLine(const char* line, uint32_t& out) {
  if (line == nullptr) {
    return false;
  }
  const char* p = skipSpaces(line);
  if (*p == '+') {
    ++p;
  }
  if (!isDigit(*p)) {
    return false;
  }

  uint64_t acc = 0ULL;
  while (isDigit(*p)) {
    acc = acc * 10ULL + static_cast<uint64_t>(*p - '0');
    if (acc > 0xFFFFFFFFULL) {
      return false;
    }
    ++p;
  }

  /* MKS ODrive v0.5.1 firmware formats axis0.error with a trailing 'd' (e.g. "0d", "256d"). */
  if (*p == 'd') {
    ++p;
  }

  const char* tail = skipSpaces(p);
  if (*tail != '\0') {
    return false;
  }

  out = static_cast<uint32_t>(acc);
  return true;
}

bool ODriveAscii::parseFeedbackLine(const char* line, float& pos_turns,
                                    float& vel_turns_s) {
  if (line == nullptr) {
    return false;
  }
  const char* p = skipSpaces(line);
  if (*p == '\0') {
    return false;
  }

  const char* end1 = nullptr;
  float       pos  = 0.0f;
  if (!parseFloatToken(p, &end1, pos)) {
    return false;
  }

  if (!isAsciiSpace(*end1)) {
    return false;
  }

  const char* p2 = skipSpaces(end1);
  if (*p2 == '\0') {
    return false;
  }

  const char* end2 = nullptr;
  float       vel  = 0.0f;
  if (!parseFloatToken(p2, &end2, vel)) {
    return false;
  }

  const char* tail = skipSpaces(end2);
  if (*tail != '\0') {
    return false;
  }

  pos_turns   = pos;
  vel_turns_s = vel;
  return true;
}

} // namespace ffb
