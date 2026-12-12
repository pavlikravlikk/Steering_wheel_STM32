#include "ButtonAggregator.hpp"

namespace ffb {

bool ButtonAggregator::addSource(IButtonSource* source) {
  if (source == nullptr || source_count_ >= kMaxSources) {
    return false;
  }
  sources_[source_count_++] = source;
  return true;
}

void ButtonAggregator::clearSources() {
  for (uint8_t i = 0U; i < kMaxSources; ++i) {
    sources_[i] = nullptr;
  }
  source_count_   = 0U;
  raw_mask_       = 0U;
  debounced_mask_ = 0U;
  for (uint8_t b = 0U; b < kMaxButtons; ++b) {
    counters_[b] = 0U;
  }
}

void ButtonAggregator::setDebounceTicks(uint8_t ticks) {
  debounce_ticks_ = (ticks == 0U) ? 1U : ticks;
}

uint8_t ButtonAggregator::totalButtons() const {
  uint16_t total = 0U;
  for (uint8_t i = 0U; i < source_count_; ++i) {
    if (sources_[i] != nullptr) {
      total += sources_[i]->buttonCount();
    }
  }
  return (total > kMaxButtons) ? kMaxButtons : static_cast<uint8_t>(total);
}

void ButtonAggregator::update() {
  uint32_t combined = 0U;
  uint8_t  offset   = 0U;

  for (uint8_t i = 0U; i < source_count_ && offset < kMaxButtons; ++i) {
    IButtonSource* src = sources_[i];
    if (src == nullptr) {
      continue;
    }
    const uint8_t avail = static_cast<uint8_t>(kMaxButtons - offset);
    uint8_t       count = src->buttonCount();
    if (count > avail) {
      count = avail;
    }
    if (count == 0U) {
      continue;
    }
    const uint32_t src_mask = src->readMask();
    const uint32_t valid_bits =
        (count >= 32U) ? 0xFFFFFFFFUL : ((1UL << count) - 1UL);
    combined |= (src_mask & valid_bits) << offset;
    offset = static_cast<uint8_t>(offset + count);
  }

  raw_mask_ = combined;

  if (debounce_ticks_ <= 1U) {
    debounced_mask_ = raw_mask_;
    for (uint8_t b = 0U; b < kMaxButtons; ++b) {
      counters_[b] = 0U;
    }
    return;
  }

  for (uint8_t b = 0U; b < kMaxButtons; ++b) {
    const uint32_t bit = 1UL << b;
    const bool     raw_on = (raw_mask_ & bit) != 0U;
    const bool     deb_on = (debounced_mask_ & bit) != 0U;

    if (raw_on == deb_on) {
      counters_[b] = 0U;
    } else {
      counters_[b]++;
      if (counters_[b] >= debounce_ticks_) {
        counters_[b] = 0U;
        if (raw_on) {
          debounced_mask_ |= bit;
        } else {
          debounced_mask_ &= ~bit;
        }
      }
    }
  }
}

} // namespace ffb
