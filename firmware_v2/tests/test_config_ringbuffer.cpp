#include "RingBuffer.hpp"
#include "persisted_config.hpp"
#include "test_common.hpp"

#include <cstdint>
#include <cstring>

using namespace ffb;

static void testPersistedConfigCrcAndSanitize() {
  /* Standard IEEE 802.3 CRC32 test vector: "123456789" -> 0xCBF43926 */
  const uint8_t vec[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(computeCrc32(vec, sizeof(vec)) == 0xCBF43926UL);

  PersistedConfig cfg = makeDefaultConfig();
  CHECK(validateConfig(cfg));
  CHECK(cfg.version == 4U);
  CHECK(sizeof(PersistedConfig) == 104U);
  CHECK(cfg.steering_range_deg == 900U);
  CHECK(cfg.invert_ffb == 0U);
  CHECK(cfg.master_gain == MASTER_GAIN_DEFAULT);
  CHECK(cfg.master_gain == 188U);
  CHECK(cfg.constant_gain == 186U);
  CHECK(cfg.spring_gain == 182U);
  CHECK(cfg.damper_gain == 180U);
  CHECK(cfg.base_damper == BASE_DAMPER_DEFAULT);
  CHECK(cfg.base_damper == 25U);
  CHECK(cfg.base_friction == BASE_FRICTION_DEFAULT);
  CHECK(cfg.base_friction == 0U);
  CHECK(cfg.ffb_smooth == FFB_SMOOTH_DEFAULT);
  CHECK(cfg.ffb_smooth == 0U);
  CHECK(cfg.anti_osc == ANTI_OSC_DEFAULT);
  CHECK(cfg.anti_osc == 50U);
  CHECK_NEAR(cfg.max_torque_nm, 0.5f, 1e-6f);
  CHECK_NEAR(cfg.vel_lpf_hz, 40.0f, 1e-6f);
  CHECK(cfg.comm_timeout_ms == 50U);
  CHECK(cfg.uart_baudrate == ODRIVE_UART_BAUD);
  CHECK(cfg.uart_baudrate == 460800UL);
  CHECK_NEAR(cfg.max_safe_vel_dps, MAX_SAFE_VEL_DPS_DEFAULT, 1e-6f);
  CHECK_NEAR(cfg.torque_slew_nm_s, TORQUE_SLEW_RATE_NM_PER_S_DEFAULT, 1e-6f);

  /* Corrupt a single bit inside payload -> validation MUST fail */
  PersistedConfig corrupted = cfg;
  corrupted.steering_range_deg ^= 1U;
  CHECK(!validateConfig(corrupted));

  /* Corrupt magic or version -> validation MUST fail */
  PersistedConfig bad_magic = cfg;
  bad_magic.magic           = 0xDEADBEEFUL;
  bad_magic.crc32           = computeConfigCrc32(bad_magic);
  CHECK(!validateConfig(bad_magic));

  PersistedConfig bad_ver = cfg;
  bad_ver.version         = 3U;
  bad_ver.crc32           = computeConfigCrc32(bad_ver);
  CHECK(!validateConfig(bad_ver));

  /* Bypassing CRC with out-of-range torque -> validation MUST reject */
  PersistedConfig unsafe = cfg;
  unsafe.max_torque_nm   = 9.9f;
  unsafe.crc32           = computeConfigCrc32(unsafe);
  CHECK(!validateConfig(unsafe));

  /* Sanitize clamps NaN, excessive torque, and updates CRC32 */
  unsafe.steering_range_deg = 5000U;
  unsafe.invert_ffb         = 9U;
  unsafe.max_torque_nm      = 10.0f;
  unsafe.vel_lpf_hz         = std::nanf("");
  unsafe.master_gain        = 999U;
  unsafe.base_damper        = 250U;
  unsafe.base_friction      = 99U;
  unsafe.ffb_smooth         = 250U;
  unsafe.anti_osc           = 250U;
  unsafe.pedals[1].gamma    = 0.01f;
  unsafe.uart_baudrate      = 12345U;
  unsafe.max_safe_vel_dps   = 9999.0f;
  unsafe.torque_slew_nm_s   = std::nanf("");
  sanitizeConfig(unsafe);

  CHECK(validateConfig(unsafe));
  CHECK(unsafe.steering_range_deg == STEERING_RANGE_DEG_MAX);
  CHECK(unsafe.invert_ffb == 1U);
  CHECK_NEAR(unsafe.max_torque_nm, MAX_TORQUE_NM_HARD_CEILING, 1e-6f);
  CHECK_NEAR(unsafe.vel_lpf_hz, VEL_LPF_HZ_DEFAULT, 1e-6f);
  CHECK(unsafe.master_gain == 200U);
  CHECK(unsafe.base_damper == 100U);
  CHECK(unsafe.base_friction == BASE_FRICTION_MAX);
  CHECK(unsafe.ffb_smooth == 100U);
  CHECK(unsafe.anti_osc == 100U);
  CHECK_NEAR(unsafe.pedals[1].gamma, 0.25f, 1e-6f);
  CHECK(unsafe.uart_baudrate == ODRIVE_UART_BAUD);
  CHECK_NEAR(unsafe.max_safe_vel_dps, MAX_SAFE_VEL_DPS_MAX, 1e-6f);
  CHECK_NEAR(unsafe.torque_slew_nm_s, TORQUE_SLEW_RATE_NM_PER_S_DEFAULT, 1e-6f);

  PersistedConfig bad_vel = cfg;
  bad_vel.max_safe_vel_dps = 100.0f;
  bad_vel.crc32 = computeConfigCrc32(bad_vel);
  CHECK(!validateConfig(bad_vel));

  PersistedConfig bad_slew = cfg;
  bad_slew.torque_slew_nm_s = -1.0f;
  bad_slew.crc32 = computeConfigCrc32(bad_slew);
  CHECK(!validateConfig(bad_slew));

  PersistedConfig bad_baud = cfg;
  bad_baud.uart_baudrate   = 12345UL;
  bad_baud.crc32           = computeConfigCrc32(bad_baud);
  CHECK(!validateConfig(bad_baud));

  PersistedConfig bad_damper = cfg;
  bad_damper.base_damper     = 101U;
  bad_damper.crc32           = computeConfigCrc32(bad_damper);
  CHECK(!validateConfig(bad_damper));

  PersistedConfig bad_fric = cfg;
  bad_fric.base_friction   = 51U;
  bad_fric.crc32           = computeConfigCrc32(bad_fric);
  CHECK(!validateConfig(bad_fric));

  PersistedConfig bad_smooth = cfg;
  bad_smooth.ffb_smooth      = 101U;
  bad_smooth.crc32           = computeConfigCrc32(bad_smooth);
  CHECK(!validateConfig(bad_smooth));

  PersistedConfig bad_anti_osc = cfg;
  bad_anti_osc.anti_osc        = 101U;
  bad_anti_osc.crc32           = computeConfigCrc32(bad_anti_osc);
  CHECK(!validateConfig(bad_anti_osc));

  PersistedConfig bad_inv = cfg;
  bad_inv.invert_ffb      = 2U;
  bad_inv.crc32           = computeConfigCrc32(bad_inv);
  CHECK(!validateConfig(bad_inv));

  /* Legacy 115200 baudrate loads cleanly and upgrades to ODRIVE_UART_BAUD when FFB_TICK_HZ > 250 */
  PersistedConfig legacy_baud = cfg;
  legacy_baud.uart_baudrate   = 115200UL;
  legacy_baud.crc32           = computeConfigCrc32(legacy_baud);
  CHECK(validateConfig(legacy_baud));
  sanitizeConfig(legacy_baud);
  if (FFB_TICK_HZ > 250U) {
    CHECK(legacy_baud.uart_baudrate == ODRIVE_UART_BAUD);
    CHECK(legacy_baud.uart_baudrate == 460800UL);
  }
}

static void testRingBufferFifoAndWrapAround() {
  RingBuffer<uint32_t, 8U> rb;
  CHECK(rb.capacity() == 8U);
  CHECK(rb.empty());
  CHECK(!rb.full());
  CHECK(rb.size() == 0U);

  uint32_t out = 0U;
  CHECK(!rb.pop(out));
  CHECK(!rb.peek(out));

  /* Fill to capacity */
  for (uint32_t i = 0U; i < 8U; ++i) {
    CHECK(rb.push(100U + i));
  }
  CHECK(rb.full());
  CHECK(rb.size() == 8U);
  CHECK(!rb.push(999U));

  CHECK(rb.peek(out));
  CHECK(out == 100U);
  CHECK(rb.size() == 8U);

  /* Drain and verify order */
  for (uint32_t i = 0U; i < 8U; ++i) {
    CHECK(rb.pop(out));
    CHECK(out == 100U + i);
  }
  CHECK(rb.empty());

  /* Stress wrap-around over 100 cycles */
  for (uint32_t cycle = 0U; cycle < 100U; ++cycle) {
    for (uint32_t j = 0U; j < 5U; ++j) {
      CHECK(rb.push(cycle * 10U + j));
    }
    CHECK(rb.size() == 5U);
    for (uint32_t j = 0U; j < 5U; ++j) {
      CHECK(rb.pop(out));
      CHECK(out == cycle * 10U + j);
    }
    CHECK(rb.empty());
  }

  /* Clear resets size to 0 */
  CHECK(rb.push(42U));
  CHECK(rb.push(43U));
  rb.clear();
  CHECK(rb.empty());
  CHECK(rb.size() == 0U);
  CHECK(!rb.pop(out));
}

int main() {
  testPersistedConfigCrcAndSanitize();
  testRingBufferFifoAndWrapAround();
  std::printf("PASS: test_config_ringbuffer\n");
  return 0;
}
