#include "ButtonAggregator.hpp"
#include "PedalProcessor.hpp"
#include "test_common.hpp"

using namespace ffb;

class MockAnalogSource : public IAnalogSource {
public:
  uint16_t values[3]{};
  uint8_t  ch_count = 3U;

  uint8_t readRaw(uint16_t* out, uint8_t max_ch) override {
    const uint8_t n = (ch_count < max_ch) ? ch_count : max_ch;
    for (uint8_t i = 0U; i < n; ++i) {
      out[i] = values[i];
    }
    return n;
  }

  uint8_t channelCount() const override { return ch_count; }
};

class MockButtonSource : public IButtonSource {
public:
  uint32_t mask  = 0U;
  uint8_t  count = 0U;

  MockButtonSource(uint8_t c, uint32_t m) : mask(m), count(c) {}
  uint32_t readMask() override { return mask; }
  uint8_t  buttonCount() const override { return count; }
};

static void testPedalCalibrationAndGamma() {
  PersistedConfig cfg = makeDefaultConfig();

  /* Channel 0: Throttle linear (0% deadzone, 1000..3000) */
  cfg.pedals[0].enabled           = 1U;
  cfg.pedals[0].raw_min           = 1000U;
  cfg.pedals[0].raw_max           = 3000U;
  cfg.pedals[0].deadzone_low_pct  = 0U;
  cfg.pedals[0].deadzone_high_pct = 0U;
  cfg.pedals[0].gamma             = 1.0f;

  /* Channel 1: Brake with gamma=2.0, deadzone 10% low / 10% high */
  cfg.pedals[1].enabled           = 1U;
  cfg.pedals[1].raw_min           = 0U;
  cfg.pedals[1].raw_max           = 1000U;
  cfg.pedals[1].deadzone_low_pct  = 10U;
  cfg.pedals[1].deadzone_high_pct = 10U;
  cfg.pedals[1].gamma             = 2.0f;

  /* Channel 2: Disabled */
  cfg.pedals[2].enabled = 0U;

  PedalProcessor   proc;
  MockAnalogSource src;
  proc.configure(cfg);

  /* Below raw_min -> 0, midpoint -> ~32768, inside low deadzone -> 0, disabled -> 0 */
  src.values[0] = 500U;
  src.values[1] = 100U; /* exactly 10% low deadzone */
  src.values[2] = 4095U;
  proc.update(src);
  CHECK(proc.getHid(0) == 0U);
  CHECK(proc.getHid(1) == 0U);
  CHECK(proc.getHid(2) == 0U);

  /* Midpoints: ch0 2000 -> 0.5 -> ~32768; ch1 500 -> (0.5-0.1)/0.8 = 0.5 -> 0.5^2 = 0.25 -> ~16384 */
  src.values[0] = 2000U;
  src.values[1] = 500U;
  proc.update(src);
  CHECK(proc.getHid(0) >= 32767U && proc.getHid(0) <= 32768U);
  CHECK(proc.getHid(1) >= 16383U && proc.getHid(1) <= 16385U);

  /* High deadzone & saturation */
  src.values[0] = 3500U;
  src.values[1] = 900U; /* 10% high deadzone */
  proc.update(src);
  CHECK(proc.getHid(0) == 65535U);
  CHECK(proc.getHid(1) == 65535U);

  /* Reversed calibration (raw_min > raw_max) + invert */
  cfg.pedals[0].raw_min = 3000U;
  cfg.pedals[0].raw_max = 1000U;
  cfg.pedals[0].invert  = 0U;
  proc.configure(cfg);
  src.values[0] = 3000U;
  proc.update(src);
  CHECK(proc.getHid(0) == 0U);
  src.values[0] = 1000U;
  proc.update(src);
  CHECK(proc.getHid(0) == 65535U);

  /* Snapshot cal_min / cal_max */
  src.values[0] = 1234U;
  proc.update(src);
  CHECK(proc.snapshotCalMin(0, cfg));
  CHECK(cfg.pedals[0].raw_min == 1234U);
  src.values[0] = 3876U;
  proc.update(src);
  CHECK(proc.snapshotCalMax(0, cfg));
  CHECK(cfg.pedals[0].raw_max == 3876U);
}

static void testButtonAggregatorPackingAndDebounce() {
  MockButtonSource s1(1U, 0x01U);  /* PA0 -> bit 0 */
  MockButtonSource s2(8U, 0xAAU);  /* PD0..7 -> bits 1..8 */
  MockButtonSource s3(16U, 0x8001U); /* SPI2 -> bits 9..24 */

  ButtonAggregator agg;
  CHECK(agg.addSource(&s1));
  CHECK(agg.addSource(&s2));
  CHECK(agg.addSource(&s3));
  CHECK(agg.totalButtons() == 25U);
  agg.setDebounceTicks(3U);

  /* 1st and 2nd ticks should NOT accept new state yet */
  agg.update();
  CHECK(agg.getMask() == 0U);
  agg.update();
  CHECK(agg.getMask() == 0U);

  /* 3rd consecutive tick latches bits: bit0 (1) | (0xAA << 1) | (0x8001 << 9) */
  agg.update();
  const uint32_t expected = 0x01UL | (0xAAUL << 1U) | (0x8001UL << 9U);
  CHECK(agg.getMask() == expected);

  /* Single-tick glitch on s1 must be ignored */
  s1.mask = 0U;
  agg.update();
  CHECK(agg.getMask() == expected);
  s1.mask = 1U;
  agg.update();
  CHECK(agg.getMask() == expected);
}

int main() {
  testPedalCalibrationAndGamma();
  testButtonAggregatorPackingAndDebounce();
  std::printf("PASS: test_pedals_buttons\n");
  return 0;
}
