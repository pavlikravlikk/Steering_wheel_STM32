#ifndef I_BUTTON_SOURCE_HPP
#define I_BUTTON_SOURCE_HPP

#include <cstdint>

namespace ffb {

class IButtonSource {
public:
  virtual ~IButtonSource() = default;

  virtual uint32_t readMask()          = 0;
  virtual uint8_t  buttonCount() const = 0;
};

} // namespace ffb

#endif /* I_BUTTON_SOURCE_HPP */
