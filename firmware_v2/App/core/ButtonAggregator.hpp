#ifndef BUTTON_AGGREGATOR_HPP
#define BUTTON_AGGREGATOR_HPP

#include "IButtonSource.hpp"

#include <cstdint>

namespace ffb {

class ButtonAggregator {
public:
  static constexpr uint8_t kMaxSources = 4U;
  static constexpr uint8_t kMaxButtons = 32U;

  bool addSource(IButtonSource* source);
  void clearSources();
  void setDebounceTicks(uint8_t ticks);

  void     update();
  uint32_t getMask() const { return debounced_mask_; }
  uint32_t getRawMask() const { return raw_mask_; }
  uint8_t  totalButtons() const;

private:
  IButtonSource* sources_[kMaxSources]{};
  uint8_t        source_count_      = 0U;
  uint8_t        debounce_ticks_    = 3U;
  uint8_t        counters_[kMaxButtons]{};
  uint32_t       raw_mask_          = 0U;
  uint32_t       debounced_mask_    = 0U;
};

} // namespace ffb

#endif /* BUTTON_AGGREGATOR_HPP */
