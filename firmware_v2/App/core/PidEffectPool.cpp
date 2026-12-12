#include "PidEffectPool.hpp"

namespace ffb {

uint8_t PidEffectPool::allocate(EffectType type) {
  if (type == EffectType::None) {
    return 0U;
  }
  for (uint8_t i = 0U; i < kMaxEffects; ++i) {
    if (slots_[i].state == EffectState::Free) {
      slots_[i]       = EffectSlot{};
      slots_[i].state = EffectState::Allocated;
      slots_[i].type  = type;
      return static_cast<uint8_t>(i + 1U);
    }
  }
  return 0U;
}

bool PidEffectPool::freeSlot(uint8_t id) {
  if (id == 0U || id > kMaxEffects) {
    return false;
  }
  slots_[id - 1U] = EffectSlot{};
  return true;
}

void PidEffectPool::freeAll() {
  for (uint8_t i = 0U; i < kMaxEffects; ++i) {
    slots_[i] = EffectSlot{};
  }
}

EffectSlot* PidEffectPool::getSlot(uint8_t id) {
  if (id == 0U || id > kMaxEffects) {
    return nullptr;
  }
  EffectSlot& s = slots_[id - 1U];
  return (s.state == EffectState::Free) ? nullptr : &s;
}

const EffectSlot* PidEffectPool::getSlot(uint8_t id) const {
  if (id == 0U || id > kMaxEffects) {
    return nullptr;
  }
  const EffectSlot& s = slots_[id - 1U];
  return (s.state == EffectState::Free) ? nullptr : &s;
}

bool PidEffectPool::start(uint8_t id, uint8_t loops) {
  EffectSlot* s = getSlot(id);
  if (s == nullptr) {
    return false;
  }
  s->state            = EffectState::Playing;
  s->elapsed_ms       = 0U;
  s->delay_elapsed_ms = 0U;
  s->loops_remaining  = (loops == 0U) ? kInfiniteLoops : loops;
  return true;
}

bool PidEffectPool::startSolo(uint8_t id, uint8_t loops) {
  if (getSlot(id) == nullptr) {
    return false;
  }
  stopAll();
  return start(id, loops);
}

bool PidEffectPool::stop(uint8_t id) {
  EffectSlot* s = getSlot(id);
  if (s == nullptr) {
    return false;
  }
  s->state            = EffectState::Allocated;
  s->elapsed_ms       = 0U;
  s->delay_elapsed_ms = 0U;
  return true;
}

void PidEffectPool::stopAll() {
  for (uint8_t i = 0U; i < kMaxEffects; ++i) {
    if (slots_[i].state == EffectState::Playing) {
      slots_[i].state            = EffectState::Allocated;
      slots_[i].elapsed_ms       = 0U;
      slots_[i].delay_elapsed_ms = 0U;
    }
  }
}

void PidEffectPool::tick(uint32_t dt_ms) {
  if (paused_ || dt_ms == 0U) {
    return;
  }

  for (uint8_t i = 0U; i < kMaxEffects; ++i) {
    EffectSlot& s = slots_[i];
    if (s.state != EffectState::Playing) {
      continue;
    }

    uint32_t active_dt = dt_ms;
    if (s.delay_elapsed_ms < s.start_delay_ms) {
      const uint32_t rem_delay =
          static_cast<uint32_t>(s.start_delay_ms) - s.delay_elapsed_ms;
      if (dt_ms <= rem_delay) {
        s.delay_elapsed_ms += dt_ms;
        continue;
      }
      s.delay_elapsed_ms = s.start_delay_ms;
      active_dt          = dt_ms - rem_delay;
    }

    s.elapsed_ms += active_dt;

    if (s.duration_ms == 0U) {
      s.state            = EffectState::Allocated;
      s.elapsed_ms       = 0U;
      s.delay_elapsed_ms = 0U;
      continue;
    }

    if (s.duration_ms != kInfiniteDuration) {
      const uint32_t dur = static_cast<uint32_t>(s.duration_ms);
      while (s.elapsed_ms >= dur) {
        if (s.loops_remaining == kInfiniteLoops) {
          s.elapsed_ms %= dur;
          break;
        }
        if (s.loops_remaining > 1U) {
          --s.loops_remaining;
          s.elapsed_ms -= dur;
        } else {
          s.loops_remaining  = 0U;
          s.elapsed_ms       = 0U;
          s.delay_elapsed_ms = 0U;
          s.state            = EffectState::Allocated;
          break;
        }
      }
    }
  }
}

uint8_t PidEffectPool::activeCount() const {
  uint8_t count = 0U;
  for (uint8_t i = 0U; i < kMaxEffects; ++i) {
    if (slots_[i].state == EffectState::Playing) {
      ++count;
    }
  }
  return count;
}

uint8_t PidEffectPool::allocatedCount() const {
  uint8_t count = 0U;
  for (uint8_t i = 0U; i < kMaxEffects; ++i) {
    if (slots_[i].state != EffectState::Free) {
      ++count;
    }
  }
  return count;
}

} // namespace ffb
