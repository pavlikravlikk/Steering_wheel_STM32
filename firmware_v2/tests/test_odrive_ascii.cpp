#include "ODriveAscii.hpp"
#include "test_common.hpp"

#include <cmath>
#include <cstdint>

using namespace ffb;

static void testFormatters() {
  char buf[64];

  CHECK(ODriveAscii::formatTorque(buf, sizeof(buf), -0.45f) > 0U);
  CHECK_STR_EQ(buf, "c 0 -0.450\n");

  CHECK(ODriveAscii::formatTorque(buf, sizeof(buf), -0.0001f) > 0U);
  CHECK_STR_EQ(buf, "c 0 0.000\n");

  CHECK(ODriveAscii::formatTorque(buf, sizeof(buf), 0.9999f) > 0U);
  CHECK_STR_EQ(buf, "c 0 1.000\n");

  CHECK(ODriveAscii::formatTorque(buf, sizeof(buf), std::nanf("")) > 0U);
  CHECK_STR_EQ(buf, "c 0 0.000\n");

  CHECK(ODriveAscii::formatFeedbackRequest(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "f 0\n");

  CHECK(ODriveAscii::formatSetState(buf, sizeof(buf),
                                    AxisState::ClosedLoopControl) > 0U);
  CHECK_STR_EQ(buf, "w axis0.requested_state 8\n");

  CHECK(ODriveAscii::formatSetState(buf, sizeof(buf),
                                    AxisState::EncoderOffsetCalibration) > 0U);
  CHECK_STR_EQ(buf, "w axis0.requested_state 7\n");

  CHECK(ODriveAscii::formatReadVbus(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "r vbus_voltage\n");

  CHECK(ODriveAscii::formatReadError(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "r axis0.error\n");

  CHECK(ODriveAscii::formatWatchdogFeed(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "u 0\n");

  CHECK(ODriveAscii::formatReadEncoderReady(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "r axis0.encoder.is_ready\n");

  CHECK(ODriveAscii::formatReadCurrentState(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "r axis0.current_state\n");

  CHECK(ODriveAscii::formatClearErrors(buf, sizeof(buf)) > 0U);
  CHECK_STR_EQ(buf, "sc\n");

  CHECK(ODriveAscii::formatClearAxisError(buf, sizeof(buf), 0U) > 0U);
  CHECK_STR_EQ(buf, "w axis0.error 0\n");
  CHECK(ODriveAscii::formatClearAxisError(buf, sizeof(buf), 1U) > 0U);
  CHECK_STR_EQ(buf, "w axis0.motor.error 0\n");
  CHECK(ODriveAscii::formatClearAxisError(buf, sizeof(buf), 2U) > 0U);
  CHECK_STR_EQ(buf, "w axis0.encoder.error 0\n");
  CHECK(ODriveAscii::formatClearAxisError(buf, sizeof(buf), 3U) > 0U);
  CHECK_STR_EQ(buf, "w axis0.controller.error 0\n");
  CHECK(ODriveAscii::formatClearAxisError(buf, sizeof(buf), 4U) == 0U);
  CHECK(buf[0] == '\0');

  CHECK(ODriveAscii::formatHex32(buf, sizeof(buf), 0x1A0F) > 0U);
  CHECK_STR_EQ(buf, "1A0F");

  /* Small buffer safety */
  char tiny[4];
  CHECK(ODriveAscii::formatTorque(tiny, sizeof(tiny), 0.5f) == 0U);
  CHECK(tiny[0] == '\0');
}

static void testValidParsers() {
  float pos = 0.0f;
  float vel = 0.0f;

  CHECK(ODriveAscii::parseFeedbackLine("0.1254 -0.0421\n", pos, vel));
  CHECK_NEAR(pos, 0.1254f, 1e-4f);
  CHECK_NEAR(vel, -0.0421f, 1e-4f);

  CHECK(ODriveAscii::parseFeedbackLine("  -1.250   +3.500\r\n", pos, vel));
  CHECK_NEAR(pos, -1.250f, 1e-4f);
  CHECK_NEAR(vel, 3.500f, 1e-4f);

  CHECK(ODriveAscii::parseFeedbackLine("1.5e-2 -2.0E1", pos, vel));
  CHECK_NEAR(pos, 0.015f, 1e-5f);
  CHECK_NEAR(vel, -20.0f, 1e-4f);

  float vbus = 0.0f;
  CHECK(ODriveAscii::parseFloatLine("24.13\r\n", vbus));
  CHECK_NEAR(vbus, 24.13f, 1e-3f);

  uint32_t err = 99U;
  CHECK(ODriveAscii::parseUint32Line("0\n", err));
  CHECK(err == 0U);
  CHECK(ODriveAscii::parseUint32Line("  4294967295 \r\n", err));
  CHECK(err == 4294967295UL);

  CHECK(ODriveAscii::parseAxisErrorLine("0d\r\n", err));
  CHECK(err == 0U);
  CHECK(ODriveAscii::parseAxisErrorLine("256d\r\n", err));
  CHECK(err == 256U);
  CHECK(ODriveAscii::parseAxisErrorLine("1024", err));
  CHECK(err == 1024U);
  CHECK(!ODriveAscii::parseAxisErrorLine("256x", err));
  CHECK(!ODriveAscii::parseAxisErrorLine("256dd", err));
}

static void testMalformedAndTruncatedRejection() {
  float    pos = 0.0f;
  float    vel = 0.0f;
  float    f   = 0.0f;
  uint32_t u   = 0U;

  /* Null / empty / whitespace */
  CHECK(!ODriveAscii::parseFeedbackLine(nullptr, pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("   \r\n", pos, vel));

  /* Truncated single float or missing second float */
  CHECK(!ODriveAscii::parseFeedbackLine("0.125\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125   \n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125 -", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125 .", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125 1.0e", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125 1.0e-", pos, vel));

  /* Corrupted / garbage / extra tokens */
  CHECK(!ODriveAscii::parseFeedbackLine("0.125abc 0.5\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125 0.5xyz\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.125 0.5 0.9\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("nan 0.0\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("0.0 inf\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("1.0e50 0.0\n", pos, vel));
  CHECK(!ODriveAscii::parseFeedbackLine("1.2.3 0.0\n", pos, vel));

  /* Single float & uint32 rejection */
  CHECK(!ODriveAscii::parseFloatLine("12.34foo", f));
  CHECK(!ODriveAscii::parseFloatLine("..", f));
  CHECK(!ODriveAscii::parseUint32Line("-1", u));
  CHECK(!ODriveAscii::parseUint32Line("12.3", u));
  CHECK(!ODriveAscii::parseUint32Line("4294967296", u));
  CHECK(!ODriveAscii::parseUint32Line("123abc", u));
}

int main() {
  testFormatters();
  testValidParsers();
  testMalformedAndTruncatedRejection();
  std::printf("PASS: test_odrive_ascii\n");
  return 0;
}
