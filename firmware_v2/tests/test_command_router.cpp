#include "CommandRouter.hpp"
#include "test_common.hpp"

#include <cstring>

using namespace ffb;

class MockStorage : public IStorage {
public:
  PersistedConfig stored = makeDefaultConfig();
  int             save_calls = 0;

  bool load(PersistedConfig& out) override {
    out = stored;
    return true;
  }

  bool save(const PersistedConfig& cfg) override {
    stored = cfg;
    ++save_calls;
    return true;
  }
};

struct DumpCapture {
  char        buf[2048]{};
  std::size_t len = 0U;
};

static void captureFn(const char* data, std::size_t len, void* ctx) {
  auto* cap = static_cast<DumpCapture*>(ctx);
  if (cap->len + len < sizeof(cap->buf)) {
    std::memcpy(cap->buf + cap->len, data, len);
    cap->len += len;
    cap->buf[cap->len] = '\0';
  }
}

static void testSystemAndTuningCommands() {
  PersistedConfig cfg = makeDefaultConfig();
  Axis            axis;
  PedalProcessor  pedals;
  SafetyFsm       safety;
  MockStorage     storage;
  uint8_t         tele_hz = 0U;
  MotorFeedback   fb{};
  fb.has_feedback  = true;
  fb.has_vbus      = true;
  fb.encoder_ready = true;
  fb.vbus_volts    = 24.1f;
  fb.axis_error   = 0U;
  fb.last_rx_ms   = 10U;

  axis.configure(cfg, 250.0f);
  pedals.configure(cfg);
  safety.configure(cfg);

  /* Advance SafetyFsm to ReadyIdle */
  SafetyInputs in{};
  in.now_ms      = 10U;
  in.usb_mounted = true;
  in.motor       = fb;
  (void)safety.update(in);
  (void)safety.update(in);
  CHECK(safety.state() == SystemState::ReadyIdle);

  CommandContext ctx{};
  ctx.config         = &cfg;
  ctx.axis           = &axis;
  ctx.pedals         = &pedals;
  ctx.safety         = &safety;
  ctx.storage        = &storage;
  ctx.telemetry_hz   = &tele_hz;
  ctx.motor_feedback = &fb;
  ctx.sample_rate_hz = 250.0f;

  CommandRouter router(ctx);
  char          resp[256];

  router.processLine("sys.info?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.info?|fw=0.1,mcu=F303,caps=ffb+cdc]\n");

  router.processLine("sys.state?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.state?|READY_IDLE,vbus=24.1,err=0]\n");

  /* Arm rejected if encoder not ready */
  fb.encoder_ready = false;
  in.motor         = fb;
  (void)safety.update(in);
  router.processLine("sys.arm!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.arm!|ERR]\n");
  CHECK(safety.state() == SystemState::ReadyIdle);

  fb.encoder_ready = true;
  in.motor         = fb;
  (void)safety.update(in);

  router.processLine("sys.arm!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.arm!|OK]\n");
  CHECK(safety.state() == SystemState::ActiveFfb);
  CHECK(axis.isZeroed());

  /* Flash save blocked while armed to prevent Flash erase stall */
  router.processLine("sys.save!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.save!|ERR_ARMED]\n");
  CHECK(storage.save_calls == 0);

  router.processLine("sys.disarm!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.disarm!|OK]\n");
  CHECK(safety.state() == SystemState::ReadyIdle);

  router.processLine("sys.tele=30\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.tele=30|OK]\n");
  CHECK(tele_hz == 30U);

  /* Axis tuning */
  router.processLine("axis.range=540\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.range=540|540]\n");
  CHECK(cfg.steering_range_deg == 540U);

  router.processLine("axis.max_nm=1.2\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.max_nm=1.2|1.20]\n");
  CHECK_NEAR(cfg.max_torque_nm, 1.2f, 1e-4f);
  CHECK_NEAR(safety.maxTorqueNm(), 1.2f, 1e-4f);

  router.processLine("axis.lpf=45\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.lpf=45|45.0]\n");

  router.processLine("axis.invert=1\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.invert=1|1]\n");
  router.processLine("axis.invert_ffb=1\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.invert_ffb=1|1]\n");
  CHECK(cfg.invert_ffb == 1U);
  router.processLine("axis.sl_stiff=0.08\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.sl_stiff=0.08|0.080]\n");
  router.processLine("axis.sl_damp=0.005\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.sl_damp=0.005|0.005]\n");
  router.processLine("axis.slew=25.0\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.slew=25.0|25.0]\n");
  router.processLine("axis.max_vel=1500\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.max_vel=1500|1500.0]\n");
  CHECK_NEAR(safety.maxSafeVelDps(), 1500.0f, 1e-3f);

  /* FX tuning */
  router.processLine("fx.gain=120\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.gain=120|120]\n");
  router.processLine("fx.constant=90\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.constant=90|90]\n");
  router.processLine("fx.spring=110\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.spring=110|110]\n");
  router.processLine("fx.damper=60\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.damper=60|60]\n");
  router.processLine("fx.friction=30\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.friction=30|30]\n");
  router.processLine("fx.periodic=85\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.periodic=85|85]\n");
  router.processLine("fx.idle_spring=20\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.idle_spring=20|20]\n");
  router.processLine("fx.base_damper=25\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.base_damper=25|25]\n");
  CHECK(cfg.base_damper == 25U);
  router.processLine("fx.base_friction=8\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.base_friction=8|8]\n");
  CHECK(cfg.base_friction == 8U);
  router.processLine("fx.base_friction?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.base_friction?|8]\n");
  router.processLine("fx.smooth=25\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.smooth=25|25]\n");
  CHECK(cfg.ffb_smooth == 25U);
  router.processLine("fx.smooth?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.smooth?|25]\n");
  router.processLine("fx.anti_osc=65\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.anti_osc=65|65]\n");
  CHECK(cfg.anti_osc == 65U);
  router.processLine("fx.anti_osc?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.anti_osc?|65]\n");

  /* Pedal tuning & snapshot calibration */
  const uint16_t raw_vals[3] = {210U, 3920U, 0U};
  pedals.updateRaw(raw_vals, 3U);

  router.processLine("ped.0.en=1\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.en=1|1]\n");
  router.processLine("ped.0.inv=1\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.inv=1|1]\n");
  router.processLine("ped.0.dz_lo=5\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.dz_lo=5|5]\n");
  router.processLine("ped.0.dz_hi=4\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.dz_hi=4|4]\n");
  router.processLine("ped.0.dz_low?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.dz_low?|5]\n");
  router.processLine("ped.0.dz_high?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.dz_high?|4]\n");

  router.processLine("ped.0.cal_min!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.0.cal_min!|210]\n");
  CHECK(cfg.pedals[0].raw_min == 210U);

  router.processLine("ped.1.cal_max!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.1.cal_max!|3920]\n");
  CHECK(cfg.pedals[1].raw_max == 3920U);

  router.processLine("ped.1.gamma=1.8\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.1.gamma=1.8|1.80]\n");
  CHECK_NEAR(cfg.pedals[1].gamma, 1.8f, 1e-4f);

  /* Save & Dump */
  router.processLine("sys.save!\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[sys.save!|OK]\n");
  CHECK(storage.save_calls == 1);
  CHECK(validateConfig(storage.stored));

  DumpCapture dump{};
  router.processLine("sys.dump?\n", captureFn, &dump);
  CHECK(std::strstr(dump.buf, "[axis.range|540]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[axis.invert_ffb|1]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[axis.slew|25.0]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[axis.max_vel|1500.0]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.gain|120]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.constant|90]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.idle_spring|20]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.base_damper|25]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.base_friction|8]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.smooth|25]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[fx.anti_osc|65]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[ped.0.dz_lo|5]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[ped.0.dz_hi|4]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[ped.1.gamma|1.80]\n") != nullptr);
  CHECK(std::strstr(dump.buf, "[sys.tele|30]\n") != nullptr);

  /* Error handling for invalid inputs */
  router.processLine("axis.max_nm=99.0\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.max_nm=99.0|ERR]\n");
  router.processLine("axis.invert_ffb=2\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[axis.invert_ffb=2|ERR]\n");
  router.processLine("fx.base_damper=101\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.base_damper=101|ERR]\n");
  router.processLine("fx.base_friction=51\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.base_friction=51|ERR]\n");
  router.processLine("fx.smooth=101\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.smooth=101|ERR]\n");
  router.processLine("fx.anti_osc=101\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[fx.anti_osc=101|ERR]\n");
  router.processLine("ped.9.min=100\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[ped.9.min=100|ERR]\n");
  router.processLine("unknown.cmd?\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[unknown.cmd?|ERR]\n");
  router.processLine("garbage\n", resp, sizeof(resp));
  CHECK_STR_EQ(resp, "[garbage|ERR]\n");
}

static void testTelemetryFormatting() {
  TelemetryFrame frame{};
  frame.state         = SystemState::ActiveFfb;
  frame.deg           = -12.34f;
  frame.vel_dps       = 45.6f;
  frame.torque_nm     = 0.450f;
  frame.vbus_volts    = 24.1f;
  frame.raw_pedals[0] = 100U;
  frame.raw_pedals[1] = 200U;
  frame.raw_pedals[2] = 300U;
  frame.hid_pedals[0] = 1000U;
  frame.hid_pedals[1] = 2000U;
  frame.hid_pedals[2] = 3000U;
  frame.buttons       = 0x1A2BUL;

  char buf[160];
  CHECK(CommandRouter::formatTelemetry(frame, buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf,
               "#T,4,-12.34,45.6,0.450,24.1,100,200,300,1000,2000,3000,1A2B\n");
}

int main() {
  testSystemAndTuningCommands();
  testTelemetryFormatting();
  std::printf("PASS: test_command_router\n");
  return 0;
}
