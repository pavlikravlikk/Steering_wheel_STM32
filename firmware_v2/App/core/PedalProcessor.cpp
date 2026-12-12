#include "PedalProcessor.hpp"

#include <cmath>

namespace ffb {

void PedalProcessor::configure(const PersistedConfig& cfg) {
  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    channels_[i] = cfg.pedals[i];
  }
}

void PedalProcessor::update(IAnalogSource& source) {
  uint16_t      raw[kPedalChannelCount]{};
  const uint8_t n = source.readRaw(raw, kPedalChannelCount);
  updateRaw(raw, n);
}

void PedalProcessor::updateRaw(const uint16_t* raw, uint8_t count) {
  for (uint8_t i = 0U; i < kPedalChannelCount; ++i) {
    raw_vals_[i] = (raw != nullptr && i < count) ? raw[i] : 0U;

    const PedalChannelConfig& c = channels_[i];
    if (c.enabled == 0U) {
      hid_vals_[i] = 0U;
      continue;
    }

    const float lo   = static_cast<float>(c.raw_min);
    const float hi   = static_cast<float>(c.raw_max);
    const float span = hi - lo;
    if (std::fabsf(span) < 1.0f) {
      hid_vals_[i] = 0U;
      continue;
    }

    float norm = (static_cast<float>(raw_vals_[i]) - lo) / span;
    if (norm < 0.0f) {
      norm = 0.0f;
    } else if (norm > 1.0f) {
      norm = 1.0f;
    }

    if (c.invert != 0U) {
      norm = 1.0f - norm;
    }

    const float dz_low  = static_cast<float>(c.deadzone_low_pct) * 0.01f;
    const float dz_high = static_cast<float>(c.deadzone_high_pct) * 0.01f;
    const float active_span = 1.0f - dz_low - dz_high;
    if (active_span <= 0.01f) {
      hid_vals_[i] = 0U;
      continue;
    }

    if (norm <= dz_low) {
      norm = 0.0f;
    } else if (norm >= (1.0f - dz_high)) {
      norm = 1.0f;
    } else {
      norm = (norm - dz_low) / active_span;
    }

    if (std::isfinite(c.gamma) && c.gamma > 0.0f && norm > 0.0f &&
        norm < 1.0f) {
      norm = std::powf(norm, c.gamma);
    }

    int32_t q = static_cast<int32_t>(norm * 65535.0f + 0.5f);
    if (q < 0) {
      q = 0;
    } else if (q > 65535) {
      q = 65535;
    }
    hid_vals_[i] = static_cast<uint16_t>(q);
  }
}

uint16_t PedalProcessor::getHid(uint8_t ch) const {
  if (ch >= kPedalChannelCount) {
    return 0U;
  }
  return hid_vals_[ch];
}

uint16_t PedalProcessor::getRaw(uint8_t ch) const {
  if (ch >= kPedalChannelCount) {
    return 0U;
  }
  return raw_vals_[ch];
}

bool PedalProcessor::snapshotCalMin(uint8_t ch, PersistedConfig& cfg) const {
  if (ch >= kPedalChannelCount) {
    return false;
  }
  cfg.pedals[ch].raw_min = raw_vals_[ch];
  return true;
}

bool PedalProcessor::snapshotCalMax(uint8_t ch, PersistedConfig& cfg) const {
  if (ch >= kPedalChannelCount) {
    return false;
  }
  cfg.pedals[ch].raw_max = raw_vals_[ch];
  return true;
}

} // namespace ffb
