#include "HidPidParser.hpp"

#include <cstring>

namespace ffb {
namespace {

bool isValidEffectTypeCode(uint8_t code) {
  return code >= static_cast<uint8_t>(EffectType::Constant) &&
         code <= static_cast<uint8_t>(EffectType::Friction);
}

} // namespace

void HidPidParser::bind(PidEffectPool* pool) {
  pool_                 = pool;
  last_block_load_      = HidPidBlockLoadReport{0U, kPidBlockLoadError,
                                                availableRamBytes()};
  last_state_effect_id_ = 0U;
  last_state_playing_   = false;
  state_dirty_          = false;
}

uint16_t HidPidParser::availableRamBytes() const {
  if (pool_ == nullptr) {
    return 0U;
  }
  const uint8_t used = pool_->allocatedCount();
  const uint8_t free_slots =
      (used < PidEffectPool::kMaxEffects)
          ? static_cast<uint8_t>(PidEffectPool::kMaxEffects - used)
          : 0U;
  return static_cast<uint16_t>(static_cast<uint16_t>(free_slots) *
                               kSlotRamBytes);
}

void HidPidParser::onHostDisconnected() {
  if (pool_ != nullptr) {
    pool_->stopAll();
  }
  last_state_playing_ = false;
  state_dirty_        = true;
}

void HidPidParser::handleSetReport(uint8_t report_id, HidReportType report_type,
                                   const uint8_t* buffer, uint16_t bufsize) {
  if (pool_ == nullptr || buffer == nullptr || bufsize == 0U) {
    return;
  }

  /* On Interrupt OUT (EP1 OUT), TinyUSB passes report_id == 0 with the
   * report ID in buffer[0]. Control SET_REPORT passes non-zero report_id
   * and already strips the leading report ID byte. */
  const uint8_t* payload = buffer;
  uint16_t       len     = bufsize;
  if (report_id == 0U) {
    report_id = buffer[0];
    payload   = buffer + 1U;
    len       = static_cast<uint16_t>(bufsize - 1U);
  }

  if (report_type == HidReportType::Feature) {
    if (report_id == kHidFeatCreateNewEffect) {
      handleCreateNewEffect(payload, len);
    }
    return;
  }

  if (report_type == HidReportType::Output) {
    handleOutputReport(report_id, payload, len);
  }
}

void HidPidParser::handleCreateNewEffect(const uint8_t* payload, uint16_t len) {
  if (len < sizeof(HidPidCreateNewEffectReport)) {
    last_block_load_.effect_block_index = 0U;
    last_block_load_.load_status        = kPidBlockLoadError;
    last_block_load_.ram_pool_available = availableRamBytes();
    return;
  }

  HidPidCreateNewEffectReport pkt{};
  std::memcpy(&pkt, payload, sizeof(pkt));

  if (!isValidEffectTypeCode(pkt.effect_type)) {
    last_block_load_.effect_block_index = 0U;
    last_block_load_.load_status        = kPidBlockLoadError;
    last_block_load_.ram_pool_available = availableRamBytes();
    return;
  }

  const uint8_t id = pool_->allocate(static_cast<EffectType>(pkt.effect_type));
  last_block_load_.effect_block_index = id;
  last_block_load_.load_status =
      (id != 0U) ? kPidBlockLoadSuccess : kPidBlockLoadFull;
  last_block_load_.ram_pool_available = availableRamBytes();
}

void HidPidParser::handleOutputReport(uint8_t report_id, const uint8_t* payload,
                                      uint16_t len) {
  switch (report_id) {
  case kHidOutSetEffect: {
    if (len < sizeof(HidPidSetEffectReport)) {
      return;
    }
    HidPidSetEffectReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    EffectSlot* slot = pool_->getSlot(pkt.effect_block_index);
    if (slot == nullptr) {
      return;
    }
    if (isValidEffectTypeCode(pkt.effect_type)) {
      slot->type = static_cast<EffectType>(pkt.effect_type);
    }
    slot->duration_ms           = pkt.duration_ms;
    slot->gain                  = pkt.gain;
    slot->axes_direction_enable = pkt.axes_direction_enable;
    slot->direction_x           = static_cast<uint16_t>(pkt.direction_x % 36000U);
    slot->start_delay_ms        = pkt.start_delay_ms;
    break;
  }

  case kHidOutSetEnvelope: {
    if (len < sizeof(HidPidSetEnvelopeReport)) {
      return;
    }
    HidPidSetEnvelopeReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    EffectSlot* slot = pool_->getSlot(pkt.effect_block_index);
    if (slot == nullptr) {
      return;
    }
    slot->envelope.attack_level   = pkt.attack_level;
    slot->envelope.fade_level     = pkt.fade_level;
    slot->envelope.attack_time_ms = pkt.attack_time_ms;
    slot->envelope.fade_time_ms   = pkt.fade_time_ms;
    slot->envelope.has_envelope =
        (pkt.attack_time_ms > 0U || pkt.fade_time_ms > 0U);
    break;
  }

  case kHidOutSetCondition: {
    if (len < sizeof(HidPidSetConditionReport)) {
      return;
    }
    HidPidSetConditionReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    /* Only apply X-axis condition (parameter block offset 0). */
    if ((pkt.param_block_offset & 0x0FU) != 0U) {
      return;
    }
    EffectSlot* slot = pool_->getSlot(pkt.effect_block_index);
    if (slot == nullptr) {
      return;
    }
    slot->condition.cp_offset = pkt.cp_offset;
    slot->condition.pos_coeff = pkt.pos_coeff;
    slot->condition.neg_coeff = pkt.neg_coeff;
    slot->condition.pos_sat   = pkt.pos_sat;
    slot->condition.neg_sat   = pkt.neg_sat;
    slot->condition.deadband  = pkt.deadband;
    break;
  }

  case kHidOutSetPeriodic: {
    if (len < sizeof(HidPidSetPeriodicReport)) {
      return;
    }
    HidPidSetPeriodicReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    EffectSlot* slot = pool_->getSlot(pkt.effect_block_index);
    if (slot == nullptr) {
      return;
    }
    slot->periodic.magnitude  = pkt.magnitude;
    slot->periodic.offset     = pkt.offset;
    slot->periodic.phase_cdeg = pkt.phase_cdeg;
    slot->periodic.period_ms  = (pkt.period_ms > 0U) ? pkt.period_ms : 1U;
    break;
  }

  case kHidOutSetConstant: {
    if (len < sizeof(HidPidSetConstantReport)) {
      return;
    }
    HidPidSetConstantReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    EffectSlot* slot = pool_->getSlot(pkt.effect_block_index);
    if (slot == nullptr) {
      return;
    }
    slot->constant.magnitude = pkt.magnitude;
    break;
  }

  case kHidOutSetRamp: {
    if (len < sizeof(HidPidSetRampReport)) {
      return;
    }
    HidPidSetRampReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    EffectSlot* slot = pool_->getSlot(pkt.effect_block_index);
    if (slot == nullptr) {
      return;
    }
    slot->ramp.start_magnitude = pkt.start_magnitude;
    slot->ramp.end_magnitude   = pkt.end_magnitude;
    break;
  }

  case kHidOutEffectOperation: {
    if (len < sizeof(HidPidEffectOperationReport)) {
      return;
    }
    HidPidEffectOperationReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    bool changed = false;
    if (pkt.operation == kPidOpStart) {
      changed = pool_->start(pkt.effect_block_index, pkt.loop_count);
      if (changed) {
        last_state_effect_id_ = pkt.effect_block_index;
        last_state_playing_   = true;
      }
    } else if (pkt.operation == kPidOpStartSolo) {
      changed = pool_->startSolo(pkt.effect_block_index, pkt.loop_count);
      if (changed) {
        last_state_effect_id_ = pkt.effect_block_index;
        last_state_playing_   = true;
      }
    } else if (pkt.operation == kPidOpStop) {
      changed = pool_->stop(pkt.effect_block_index);
      if (changed) {
        last_state_effect_id_ = pkt.effect_block_index;
        last_state_playing_   = false;
      }
    }
    if (changed) {
      state_dirty_ = true;
    }
    break;
  }

  case kHidOutBlockFree: {
    if (len < sizeof(HidPidBlockFreeReport)) {
      return;
    }
    HidPidBlockFreeReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    if (pool_->freeSlot(pkt.effect_block_index)) {
      if (last_state_effect_id_ == pkt.effect_block_index) {
        last_state_playing_ = false;
        state_dirty_        = true;
      }
    }
    break;
  }

  case kHidOutDeviceControl: {
    if (len < sizeof(HidPidDeviceControlReport)) {
      return;
    }
    HidPidDeviceControlReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    switch (pkt.control) {
    case kPidDcEnableActuators:
      pool_->setActuatorsEnabled(true);
      state_dirty_ = true;
      break;
    case kPidDcDisableActuators:
      pool_->setActuatorsEnabled(false);
      state_dirty_ = true;
      break;
    case kPidDcStopAllEffects:
      pool_->stopAll();
      last_state_playing_ = false;
      state_dirty_        = true;
      break;
    case kPidDcDeviceReset:
      pool_->stopAll();
      pool_->freeAll();
      pool_->setPaused(false);
      pool_->setActuatorsEnabled(true);
      pool_->setDeviceGain(255U);
      last_state_effect_id_ = 0U;
      last_state_playing_   = false;
      state_dirty_          = true;
      break;
    case kPidDcDevicePause:
      pool_->setPaused(true);
      state_dirty_ = true;
      break;
    case kPidDcDeviceContinue:
      pool_->setPaused(false);
      state_dirty_ = true;
      break;
    default:
      break;
    }
    break;
  }

  case kHidOutDeviceGain: {
    if (len < sizeof(HidPidDeviceGainReport)) {
      return;
    }
    HidPidDeviceGainReport pkt{};
    std::memcpy(&pkt, payload, sizeof(pkt));
    pool_->setDeviceGain(pkt.gain);
    break;
  }

  default:
    break;
  }
}

uint16_t HidPidParser::handleGetReport(uint8_t report_id,
                                       HidReportType report_type,
                                       uint8_t* buffer, uint16_t reqlen,
                                       bool safety_switch_ok,
                                       bool actuator_power) const {
  if (pool_ == nullptr || buffer == nullptr) {
    return 0U;
  }

  if (report_type == HidReportType::Feature) {
    if (report_id == kHidFeatBlockLoad) {
      if (reqlen < sizeof(HidPidBlockLoadReport)) {
        return 0U;
      }
      HidPidBlockLoadReport out = last_block_load_;
      out.ram_pool_available    = availableRamBytes();
      std::memcpy(buffer, &out, sizeof(out));
      return static_cast<uint16_t>(sizeof(out));
    }

    if (report_id == kHidFeatPoolReport) {
      if (reqlen < sizeof(HidPidPoolReport)) {
        return 0U;
      }
      HidPidPoolReport out{};
      out.ram_pool_size            = kTotalRamPoolBytes;
      out.simultaneous_effects_max = PidEffectPool::kMaxEffects;
      out.flags                    = 0x01U; /* bit0: device_managed_pool = 1 */
      std::memcpy(buffer, &out, sizeof(out));
      return static_cast<uint16_t>(sizeof(out));
    }
    return 0U;
  }

  if (report_type == HidReportType::Input &&
      report_id == kHidPidStateReportId) {
    if (reqlen < sizeof(HidPidStateReport)) {
      return 0U;
    }
    const HidPidStateReport st =
        buildStateReport(safety_switch_ok, actuator_power);
    std::memcpy(buffer, &st, sizeof(st));
    return static_cast<uint16_t>(sizeof(st));
  }

  return 0U;
}

HidPidStateReport HidPidParser::buildStateReport(bool safety_switch_ok,
                                                 bool actuator_power) const {
  HidPidStateReport st{};
  uint8_t           flags = 0U;
  if (pool_ != nullptr) {
    if (pool_->isPaused()) {
      flags |= 0x01U;
    }
    if (pool_->actuatorsEnabled()) {
      flags |= 0x02U;
    }
  }
  if (safety_switch_ok) {
    flags |= 0x04U;
  }
  if (actuator_power) {
    flags |= 0x10U;
  }
  st.status_flags = flags;

  /* Windows pid.dll (64-bit) subtracts 1 from EffectBlockIndex without
   * checking for 0, which underflows to 0xFFFFFFFF and crashes the host
   * process. Always report a valid 1-based block index (1..kMaxEffects)
   * paired with that slot's actual playing state. */
  uint8_t block = last_state_effect_id_;
  if (block == 0U || block > PidEffectPool::kMaxEffects) {
    block = 1U;
  }

  uint8_t playing = 0U;
  if (pool_ != nullptr) {
    const EffectSlot* slot = pool_->getSlot(block);
    if (slot != nullptr && slot->state == EffectState::Playing) {
      playing = 1U;
    }
  }
  st.effect_playing_block =
      static_cast<uint8_t>((playing & 0x01U) | ((block & 0x7FU) << 1U));
  return st;
}

} // namespace ffb
