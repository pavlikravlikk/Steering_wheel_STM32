#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mechanical & Encoder Defaults (docs/HARDWARE_SPEC.md) */
#define STEERING_RANGE_DEG_DEFAULT  900U
#define STEERING_RANGE_DEG_MIN      180U
#define STEERING_RANGE_DEG_MAX      1080U
#define ENCODER_CPR                 2400U
#define MOTOR_POLE_PAIRS            15U

/* Safety & Torque Limits */
#define MAX_TORQUE_NM_DEFAULT           0.5f
#define MAX_TORQUE_NM_HARD_CEILING      3.0f
#define MAX_SAFE_VEL_DPS_DEFAULT        1800.0f
#define MAX_SAFE_VEL_DPS_MIN            360.0f
#define MAX_SAFE_VEL_DPS_MAX            3600.0f
#define VBUS_MIN_VOLTS                  18.0f
#define VBUS_MAX_VOLTS                  28.0f
#define ODRIVE_COMM_TIMEOUT_MS          50U
#define ENABLE_EXT_ESTOP                0U

/* FFB Filtering & Conditioning */
#define MASTER_GAIN_DEFAULT             188U
#define CONSTANT_GAIN_DEFAULT           186U
#define SPRING_GAIN_DEFAULT             182U
#define DAMPER_GAIN_DEFAULT             180U
#define FRICTION_GAIN_DEFAULT           100U
#define PERIODIC_GAIN_DEFAULT           100U
#define FRICTION_VEL_RAMP_DPS           8.0f
#define BASE_DAMPER_DEFAULT             25U
#define BASE_DAMPER_VEL_REF_DPS         180.0f
#define BASE_FRICTION_DEFAULT           0U
#define BASE_FRICTION_MAX               50U
#define FFB_SMOOTH_DEFAULT              0U
#define ANTI_OSC_DEFAULT                50U
#define FAST_VEL_LPF_HZ                 80.0f
#define TORQUE_SLEW_RATE_NM_PER_S_DEFAULT 0.0f
#define TORQUE_SLEW_RATE_NM_PER_S_MAX   500.0f

/* ODrive UART Link & FFB Control Rate */
#ifndef ODRIVE_UART_BAUD
#define ODRIVE_UART_BAUD            460800U
#endif
#ifndef FFB_TICK_HZ
#define FFB_TICK_HZ                 500U
#endif

/* Velocity Filter Default */
#define VEL_LPF_HZ_DEFAULT          40.0f

/* Flash Config Storage (STM32F303VCT6 Page 127: 0x0803F800 - 0x0803FFFF) */
#define FLASH_CONFIG_PAGE_ADDR      0x0803F800UL
#define FLASH_CONFIG_PAGE_SIZE      2048UL

#ifdef __cplusplus
}
#endif

#endif /* APP_CONFIG_H */
