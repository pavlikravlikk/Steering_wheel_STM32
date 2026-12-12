#ifndef ODRIVE_ASCII_HPP
#define ODRIVE_ASCII_HPP

#include "IMotorDriver.hpp"

#include <cstddef>
#include <cstdint>

namespace ffb {

class ODriveAscii {
public:
  static constexpr uint8_t kClearAxisErrorSteps = 4U;

  /* Primitive formatters (return chars written excluding NUL, 0 on insufficient cap) */
  static std::size_t formatFloat(char* buf, std::size_t cap, float value,
                                 uint8_t decimals);
  static std::size_t formatUint32(char* buf, std::size_t cap, uint32_t value);
  static std::size_t formatInt32(char* buf, std::size_t cap, int32_t value);
  static std::size_t formatHex32(char* buf, std::size_t cap, uint32_t value);

  /* ODrive ASCII command formatters */
  static std::size_t formatTorque(char* buf, std::size_t cap, float torque_nm,
                                  uint8_t axis = 0U);
  static std::size_t formatFeedbackRequest(char* buf, std::size_t cap,
                                           uint8_t axis = 0U);
  static std::size_t formatSetState(char* buf, std::size_t cap, AxisState state,
                                    uint8_t axis = 0U);
  static std::size_t formatWatchdogFeed(char* buf, std::size_t cap,
                                        uint8_t axis = 0U);
  static std::size_t formatReadVbus(char* buf, std::size_t cap);
  static std::size_t formatReadError(char* buf, std::size_t cap,
                                     uint8_t axis = 0U);
  static std::size_t formatReadEncoderReady(char* buf, std::size_t cap,
                                            uint8_t axis = 0U);
  static std::size_t formatReadCurrentState(char* buf, std::size_t cap,
                                            uint8_t axis = 0U);
  static std::size_t formatClearErrors(char* buf, std::size_t cap);
  static std::size_t formatClearAxisError(char* buf, std::size_t cap,
                                          uint8_t step, uint8_t axis = 0U);

  /* Strict zero-alloc parsers (NO sscanf, NO strtof) */
  static bool parseFloatToken(const char* str, const char** end_out, float& out);
  static bool parseFloatLine(const char* line, float& out);
  static bool parseUint32Line(const char* line, uint32_t& out);
  static bool parseAxisErrorLine(const char* line, uint32_t& out);
  static bool parseFeedbackLine(const char* line, float& pos_turns,
                                float& vel_turns_s);
};

} // namespace ffb

#endif /* ODRIVE_ASCII_HPP */
