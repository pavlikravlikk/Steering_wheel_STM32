#ifndef I_ANALOG_SOURCE_HPP
#define I_ANALOG_SOURCE_HPP

#include <cstdint>

namespace ffb {

class IAnalogSource {
public:
  virtual ~IAnalogSource() = default;

  virtual uint8_t readRaw(uint16_t* out, uint8_t max_ch) = 0;
  virtual uint8_t channelCount() const                   = 0;
};

} // namespace ffb

#endif /* I_ANALOG_SOURCE_HPP */
