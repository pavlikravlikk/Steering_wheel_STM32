#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* MCU & OS */
#ifndef CFG_TUSB_MCU
  #define CFG_TUSB_MCU              OPT_MCU_STM32F3
#endif
#define CFG_TUSB_OS                 OPT_OS_NONE
#define CFG_TUSB_RHPORT0_MODE       (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

/* Main SRAM placement (NEVER .ccmram on STM32F303) */
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN          __attribute__((aligned(4)))

/* Device Configuration (Single-Buffered, PMA = 464 / 512 Bytes) */
#define CFG_TUD_ENABLED             1
#define CFG_TUD_ENDPOINT0_SIZE      64

/* Composite Classes: HID (PID) + CDC (UI CommandRouter & Telemetry) */
#define CFG_TUD_HID                 1
#define CFG_TUD_CDC                 1
#define CFG_TUD_MSC                 0
#define CFG_TUD_MIDI                0
#define CFG_TUD_VENDOR              0

/* Endpoint Buffer Sizes */
#define CFG_TUD_HID_EP_BUFSIZE      64
#define CFG_TUD_CDC_EP_BUFSIZE      64
#define CFG_TUD_CDC_RX_BUFSIZE      256
#define CFG_TUD_CDC_TX_BUFSIZE      256

#ifdef __cplusplus
}
#endif

#endif /* TUSB_CONFIG_H */
