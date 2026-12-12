#include "app_config.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(expr)                                                            \
  do                                                                           \
  {                                                                            \
    if (!(expr))                                                               \
    {                                                                          \
      std::fprintf(stderr, "FAIL: %s (%s:%d)\n", #expr, __FILE__, __LINE__);   \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

int main()
{
  CHECK(STEERING_RANGE_DEG_DEFAULT == 900U);
  CHECK(ENCODER_CPR == 2400U);
  CHECK(MOTOR_POLE_PAIRS == 15U);
  CHECK(MAX_TORQUE_NM_DEFAULT == 0.5f);
  CHECK(MAX_TORQUE_NM_DEFAULT <= MAX_TORQUE_NM_HARD_CEILING);
  CHECK(ODRIVE_UART_BAUD == 460800U);
  CHECK(FFB_TICK_HZ == 500U);
  CHECK(FLASH_CONFIG_PAGE_ADDR == 0x0803F800UL);
  CHECK(FLASH_CONFIG_PAGE_SIZE == 2048UL);

  std::printf("PASS: M0 host test harness & app_config smoke checks\n");
  return 0;
}
