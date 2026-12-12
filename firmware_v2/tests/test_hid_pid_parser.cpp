#include "HidPidParser.hpp"
#include "test_common.hpp"

#include <cstring>

using namespace ffb;

static void testCreateLoadAndPoolReports() {
  PidEffectPool pool;
  HidPidParser  parser;
  parser.bind(&pool);

  /* Feature GET 0x03: PID Pool Report */
  uint8_t buf[16]{};
  const uint16_t pool_len = parser.handleGetReport(
      kHidFeatPoolReport, HidReportType::Feature, buf, sizeof(buf), true, true);
  CHECK(pool_len == sizeof(HidPidPoolReport));

  HidPidPoolReport pool_rep{};
  std::memcpy(&pool_rep, buf, sizeof(pool_rep));
  CHECK(pool_rep.ram_pool_size == HidPidParser::kTotalRamPoolBytes);
  CHECK(pool_rep.simultaneous_effects_max == PidEffectPool::kMaxEffects);
  CHECK((pool_rep.flags & 0x01U) == 0x01U); /* device_managed_pool = 1 */

  /* Feature SET 0x01: Create New Effect (Constant = 1) */
  const uint8_t create_const[1] = {static_cast<uint8_t>(EffectType::Constant)};
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature,
                         create_const, sizeof(create_const));

  /* Feature GET 0x02: PID Block Load */
  const uint16_t load_len = parser.handleGetReport(
      kHidFeatBlockLoad, HidReportType::Feature, buf, sizeof(buf), true, true);
  CHECK(load_len == sizeof(HidPidBlockLoadReport));

  HidPidBlockLoadReport load_rep{};
  std::memcpy(&load_rep, buf, sizeof(load_rep));
  CHECK(load_rep.effect_block_index == 1U);
  CHECK(load_rep.load_status == kPidBlockLoadSuccess);
  CHECK(load_rep.ram_pool_available ==
        static_cast<uint16_t>((PidEffectPool::kMaxEffects - 1U) *
                              HidPidParser::kSlotRamBytes));

  /* Invalid effect type -> Block Load Error */
  const uint8_t create_bad[1] = {99U};
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature,
                         create_bad, sizeof(create_bad));
  (void)parser.handleGetReport(kHidFeatBlockLoad, HidReportType::Feature, buf,
                               sizeof(buf), true, true);
  std::memcpy(&load_rep, buf, sizeof(load_rep));
  CHECK(load_rep.effect_block_index == 0U);
  CHECK(load_rep.load_status == kPidBlockLoadError);

  /* Fill all remaining 23 slots, then 25th -> Block Load Full */
  for (uint8_t i = 1U; i < PidEffectPool::kMaxEffects; ++i) {
    parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature,
                           create_const, sizeof(create_const));
  }
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature,
                         create_const, sizeof(create_const));
  (void)parser.handleGetReport(kHidFeatBlockLoad, HidReportType::Feature, buf,
                               sizeof(buf), true, true);
  std::memcpy(&load_rep, buf, sizeof(load_rep));
  CHECK(load_rep.effect_block_index == 0U);
  CHECK(load_rep.load_status == kPidBlockLoadFull);
  CHECK(load_rep.ram_pool_available == 0U);
}

static void testRawOutReportsAndOffsets() {
  PidEffectPool pool;
  HidPidParser  parser;
  parser.bind(&pool);

  /* Allocate slot 1 (Constant), slot 2 (Condition/Spring), slot 3 (Periodic/Sine), slot 4 (Ramp) */
  const uint8_t t_const[1]  = {static_cast<uint8_t>(EffectType::Constant)};
  const uint8_t t_spring[1] = {static_cast<uint8_t>(EffectType::Spring)};
  const uint8_t t_sine[1]   = {static_cast<uint8_t>(EffectType::Sine)};
  const uint8_t t_ramp[1]   = {static_cast<uint8_t>(EffectType::Ramp)};
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature, t_const, 1U);
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature, t_spring, 1U);
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature, t_sine, 1U);
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature, t_ramp, 1U);

  /* Raw Interrupt OUT packet (report_id == 0 -> byte 0 is Report ID 0x01 Set Effect) */
  const uint8_t raw_set_effect[16] = {
      kHidOutSetEffect, /* wire report ID */
      1U,               /* effect_block_index */
      1U,               /* effect_type = Constant */
      0xE8U, 0x03U,     /* duration_ms = 1000 */
      0x00U, 0x00U,     /* trigger_repeat_interval_ms = 0 */
      0x04U, 0x00U,     /* sample_period_ms = 4 */
      200U,             /* gain = 200 */
      0xFFU,            /* trigger_button = none */
      0x03U,            /* axes_direction_enable = X + Dir */
      0x10U, 0x27U,     /* direction_x = 10000 */
      0x32U, 0x00U      /* start_delay_ms = 50 */
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_set_effect,
                         sizeof(raw_set_effect));

  const EffectSlot* s1 = pool.getSlot(1U);
  CHECK(s1 != nullptr);
  CHECK(s1->duration_ms == 1000U);
  CHECK(s1->gain == 200U);
  CHECK(s1->axes_direction_enable == 0x03U);
  CHECK(s1->direction_x == 10000U);
  CHECK(s1->start_delay_ms == 50U);

  /* Set Effect with DirEnable=1, X=0 and direction_x=27000 (270 deg / West) */
  const uint8_t raw_set_effect_dir[16] = {
      kHidOutSetEffect, 1U, 1U, 0xE8U, 0x03U, 0x00U, 0x00U, 0x04U, 0x00U,
      255U, 0xFFU, 0x02U, 0x78U, 0x69U, 0x00U, 0x00U /* 0x6978 = 27000 */
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_set_effect_dir,
                         sizeof(raw_set_effect_dir));
  CHECK(s1->axes_direction_enable == 0x02U);
  CHECK(s1->direction_x == 27000U);

  /* Raw Set Envelope (ID 0x02) */
  const uint8_t raw_env[10] = {
      kHidOutSetEnvelope,
      1U,           /* block 1 */
      0xE8U, 0x03U, /* attack_level = 1000 */
      0xD0U, 0x07U, /* fade_level = 2000 */
      0x64U, 0x00U, /* attack_time_ms = 100 */
      0xC8U, 0x00U  /* fade_time_ms = 200 */
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_env, sizeof(raw_env));
  CHECK(s1->envelope.has_envelope);
  CHECK(s1->envelope.attack_level == 1000U);
  CHECK(s1->envelope.fade_level == 2000U);
  CHECK(s1->envelope.attack_time_ms == 100U);
  CHECK(s1->envelope.fade_time_ms == 200U);

  /* Raw Set Constant Force (ID 0x05): magnitude = -5000 (0xEC78 LE) */
  const uint8_t raw_const[4] = {kHidOutSetConstant, 1U, 0x78U, 0xECU};
  parser.handleSetReport(0U, HidReportType::Output, raw_const, sizeof(raw_const));
  CHECK(s1->constant.magnitude == -5000);

  /* Raw Set Condition (ID 0x03) on slot 2, axis 0 (X) */
  const uint8_t raw_cond_x[15] = {
      kHidOutSetCondition,
      2U,           /* block 2 */
      0x00U,        /* param_block_offset = 0 (X) */
      0xF4U, 0x01U, /* cp_offset = +500 */
      0x40U, 0x1FU, /* pos_coeff = +8000 */
      0xC0U, 0xE0U, /* neg_coeff = -8000 */
      0x88U, 0x13U, /* pos_sat = 5000 */
      0x70U, 0x17U, /* neg_sat = 6000 */
      0x2CU, 0x01U  /* deadband = 300 */
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_cond_x, sizeof(raw_cond_x));
  const EffectSlot* s2 = pool.getSlot(2U);
  CHECK(s2->condition.cp_offset == 500);
  CHECK(s2->condition.pos_coeff == 8000);
  CHECK(s2->condition.neg_coeff == -8000);
  CHECK(s2->condition.pos_sat == 5000U);
  CHECK(s2->condition.neg_sat == 6000U);
  CHECK(s2->condition.deadband == 300U);

  /* Y-axis condition (param_block_offset = 1) must be ignored */
  const uint8_t raw_cond_y[15] = {
      kHidOutSetCondition, 2U, 0x01U, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_cond_y, sizeof(raw_cond_y));
  CHECK(s2->condition.pos_coeff == 8000);

  /* Raw Set Periodic (ID 0x04) on slot 3 */
  const uint8_t raw_per[10] = {
      kHidOutSetPeriodic,
      3U,           /* block 3 */
      0x88U, 0x13U, /* magnitude = 5000 */
      0x38U, 0xFFU, /* offset = -200 */
      0x28U, 0x23U, /* phase_cdeg = 9000 (90 deg) */
      0x7DU, 0x00U  /* period_ms = 125 */
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_per, sizeof(raw_per));
  const EffectSlot* s3 = pool.getSlot(3U);
  CHECK(s3->periodic.magnitude == 5000U);
  CHECK(s3->periodic.offset == -200);
  CHECK(s3->periodic.phase_cdeg == 9000U);
  CHECK(s3->periodic.period_ms == 125U);

  /* Raw Set Ramp (ID 0x06) on slot 4 */
  const uint8_t raw_ramp[6] = {
      kHidOutSetRamp,
      4U,
      0x30U, 0xF8U, /* start = -2000 */
      0xB8U, 0x0BU  /* end = +3000 */
  };
  parser.handleSetReport(0U, HidReportType::Output, raw_ramp, sizeof(raw_ramp));
  const EffectSlot* s4 = pool.getSlot(4U);
  CHECK(s4->ramp.start_magnitude == -2000);
  CHECK(s4->ramp.end_magnitude == 3000);
}

static void testOperationControlAndStateReport() {
  PidEffectPool pool;
  HidPidParser  parser;
  parser.bind(&pool);

  /* Immediately after bind (no effects yet), EffectBlockIndex must be >= 1
   * (Windows 64-bit pid.dll crashes on EffectBlockIndex == 0). */
  HidPidStateReport st_init = parser.buildStateReport(true, false);
  CHECK((st_init.effect_playing_block & 0x01U) == 0U);
  CHECK((st_init.effect_playing_block >> 1U) == 1U);

  const uint8_t t_const[1] = {static_cast<uint8_t>(EffectType::Constant)};
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature, t_const, 1U);
  parser.handleSetReport(kHidFeatCreateNewEffect, HidReportType::Feature, t_const, 1U);

  /* Start slot 1 (via Control SET_REPORT where report_id is already stripped) */
  const uint8_t op_start[3] = {1U, kPidOpStart, 0xFFU};
  parser.handleSetReport(kHidOutEffectOperation, HidReportType::Output,
                         op_start, sizeof(op_start));
  CHECK(parser.isStateDirty());
  CHECK(pool.getSlot(1U)->state == EffectState::Playing);

  HidPidStateReport st = parser.buildStateReport(true, true);
  CHECK((st.status_flags & 0x01U) == 0U);      /* not paused */
  CHECK((st.status_flags & 0x02U) == 0x02U);   /* actuators enabled */
  CHECK((st.status_flags & 0x04U) == 0x04U);   /* safety switch ok */
  CHECK((st.status_flags & 0x10U) == 0x10U);   /* actuator power */
  CHECK((st.effect_playing_block & 0x01U) == 1U);
  CHECK((st.effect_playing_block >> 1U) == 1U);
  parser.clearStateDirty();

  /* Device Control: Pause (5) + Disable Actuators (2) */
  const uint8_t dc_pause[2]   = {kHidOutDeviceControl, kPidDcDevicePause};
  const uint8_t dc_disable[2] = {kHidOutDeviceControl, kPidDcDisableActuators};
  parser.handleSetReport(0U, HidReportType::Output, dc_pause, sizeof(dc_pause));
  parser.handleSetReport(0U, HidReportType::Output, dc_disable, sizeof(dc_disable));
  CHECK(parser.isStateDirty());
  st = parser.buildStateReport(false, false);
  CHECK((st.status_flags & 0x01U) == 0x01U); /* paused */
  CHECK((st.status_flags & 0x02U) == 0x00U); /* actuators disabled */

  /* Device Gain (0x0D) */
  const uint8_t gain_pkt[2] = {kHidOutDeviceGain, 128U};
  parser.handleSetReport(0U, HidReportType::Output, gain_pkt, sizeof(gain_pkt));
  CHECK(pool.deviceGain() == 128U);

  /* Block Free (0x0B) */
  const uint8_t free_pkt[2] = {kHidOutBlockFree, 1U};
  parser.handleSetReport(0U, HidReportType::Output, free_pkt, sizeof(free_pkt));
  CHECK(pool.getSlot(1U) == nullptr);
  CHECK(pool.allocatedCount() == 1U);

  /* Device Reset (4) clears pool & restores defaults, and still emits valid block >= 1 */
  const uint8_t dc_reset[2] = {kHidOutDeviceControl, kPidDcDeviceReset};
  parser.handleSetReport(0U, HidReportType::Output, dc_reset, sizeof(dc_reset));
  CHECK(pool.allocatedCount() == 0U);
  CHECK(!pool.isPaused());
  CHECK(pool.actuatorsEnabled());
  CHECK(pool.deviceGain() == 255U);
  st = parser.buildStateReport(true, false);
  CHECK((st.effect_playing_block & 0x01U) == 0U);
  CHECK((st.effect_playing_block >> 1U) == 1U);

  /* Host disconnect also keeps block >= 1 and playing == 0 */
  parser.onHostDisconnected();
  st = parser.buildStateReport(true, false);
  CHECK((st.effect_playing_block & 0x01U) == 0U);
  CHECK((st.effect_playing_block >> 1U) == 1U);
}

int main() {
  testCreateLoadAndPoolReports();
  testRawOutReportsAndOffsets();
  testOperationControlAndStateReport();
  std::printf("PASS: test_hid_pid_parser\n");
  return 0;
}
