#ifndef PEDAL_PROCESSOR_HPP
#define PEDAL_PROCESSOR_HPP

#include "IAnalogSource.hpp"
#include "persisted_config.hpp"

#include <cstdint>

namespace ffb {

class PedalProcessor {
public:
  void configure(const PersistedConfig& cfg);
  void update(IAnalogSource& source);
  void updateRaw(const uint16_t* raw, uint8_t count);

  uint16_t getHid(uint8_t ch) const;
  uint16_t getRaw(uint8_t ch) const;

  bool snapshotCalMin(uint8_t ch, PersistedConfig& cfg) const;
  bool snapshotCalMax(uint8_t ch, PersistedConfig& cfg) const;

private:
  PedalChannelConfig channels_[kPedalChannelCount]{};
  uint16_t           raw_vals_[kPedalChannelCount]{};
  uint16_t           hid_vals_[kPedalChannelCount]{};
};

} // namespace ffb

#endif /* PEDAL_PROCESSOR_HPP */
