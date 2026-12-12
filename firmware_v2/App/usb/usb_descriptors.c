/* M4 TinyUSB Composite Descriptors (Full HID PID DirectInput + CDC ACM)
 * PMA budget (STM32F303 stm32_fsdev, single-buffered):
 *   BTABLE (64) + EP0 (128) + EP1 HID IN/OUT (128) + EP2 CDC NOTIF (16) + EP3 CDC DATA (128)
 *   = 464 / 512 Bytes.
 */

#include "tusb.h"
#include <string.h>

#define USB_VID   0x1209U  /* pid.codes open-source VID */
#define USB_PID   0xFFB0U  /* Placeholder PID for DIY FFB Wheel */
#define USB_BCD   0x0200U

/* USB HID Usage Pages & PID Usages (USB HID PID 1.0 Specification) */
#define HID_USAGE_PAGE_ORDINAL_ID           0x0AU
#define HID_USAGE_PAGE_PID_ID               0x0FU

#define PID_USAGE_SET_EFFECT_REPORT         0x21U
#define PID_USAGE_EFFECT_BLOCK_INDEX        0x22U
#define PID_USAGE_PARAM_BLOCK_OFFSET        0x23U
#define PID_USAGE_EFFECT_TYPE               0x25U
#define PID_USAGE_ET_CONSTANT               0x26U
#define PID_USAGE_ET_RAMP                   0x27U
#define PID_USAGE_ET_SQUARE                 0x30U
#define PID_USAGE_ET_SINE                   0x31U
#define PID_USAGE_ET_TRIANGLE               0x32U
#define PID_USAGE_ET_SAWTOOTH_UP            0x33U
#define PID_USAGE_ET_SAWTOOTH_DOWN          0x34U
#define PID_USAGE_ET_SPRING                 0x40U
#define PID_USAGE_ET_DAMPER                 0x41U
#define PID_USAGE_ET_INERTIA                0x42U
#define PID_USAGE_ET_FRICTION               0x43U
#define PID_USAGE_DURATION                  0x50U
#define PID_USAGE_SAMPLE_PERIOD             0x51U
#define PID_USAGE_GAIN                      0x52U
#define PID_USAGE_TRIGGER_BUTTON            0x53U
#define PID_USAGE_TRIGGER_REPEAT_INTERVAL   0x54U
#define PID_USAGE_AXES_ENABLE               0x55U
#define PID_USAGE_DIRECTION_ENABLE          0x56U
#define PID_USAGE_DIRECTION                 0x57U
#define PID_USAGE_TYPE_SPECIFIC_BLOCK_OFF   0x58U
#define PID_USAGE_SET_ENVELOPE_REPORT       0x5AU
#define PID_USAGE_ATTACK_LEVEL              0x5BU
#define PID_USAGE_FADE_LEVEL                0x5CU
#define PID_USAGE_ATTACK_TIME               0x5DU
#define PID_USAGE_FADE_TIME                 0x5EU
#define PID_USAGE_SET_CONDITION_REPORT      0x5FU
#define PID_USAGE_CP_OFFSET                 0x60U
#define PID_USAGE_POS_COEFFICIENT           0x61U
#define PID_USAGE_NEG_COEFFICIENT           0x62U
#define PID_USAGE_POS_SATURATION            0x63U
#define PID_USAGE_NEG_SATURATION            0x64U
#define PID_USAGE_DEAD_BAND                 0x65U
#define PID_USAGE_SET_PERIODIC_REPORT       0x6EU
#define PID_USAGE_OFFSET                    0x6FU
#define PID_USAGE_MAGNITUDE                 0x70U
#define PID_USAGE_PHASE                     0x71U
#define PID_USAGE_PERIOD                    0x72U
#define PID_USAGE_SET_CONSTANT_REPORT       0x73U
#define PID_USAGE_SET_RAMP_REPORT           0x74U
#define PID_USAGE_RAMP_START                0x75U
#define PID_USAGE_RAMP_END                  0x76U
#define PID_USAGE_EFFECT_OPERATION_REPORT   0x77U
#define PID_USAGE_EFFECT_OPERATION          0x78U
#define PID_USAGE_OP_EFFECT_START           0x79U
#define PID_USAGE_OP_EFFECT_START_SOLO      0x7AU
#define PID_USAGE_OP_EFFECT_STOP            0x7BU
#define PID_USAGE_LOOP_COUNT                0x7CU
#define PID_USAGE_DEVICE_GAIN_REPORT        0x7DU
#define PID_USAGE_DEVICE_GAIN               0x7EU
#define PID_USAGE_PID_POOL_REPORT           0x7FU
#define PID_USAGE_RAM_POOL_SIZE             0x80U
#define PID_USAGE_SIMULTANEOUS_EFFECTS_MAX  0x83U
#define PID_USAGE_PID_BLOCK_LOAD_REPORT     0x89U
#define PID_USAGE_BLOCK_LOAD_STATUS         0x8BU
#define PID_USAGE_BLOCK_LOAD_SUCCESS        0x8CU
#define PID_USAGE_BLOCK_LOAD_FULL           0x8DU
#define PID_USAGE_BLOCK_LOAD_ERROR          0x8EU
#define PID_USAGE_PID_BLOCK_FREE_REPORT     0x90U
#define PID_USAGE_PID_STATE_REPORT          0x92U
#define PID_USAGE_EFFECT_PLAYING            0x94U
#define PID_USAGE_PID_DEVICE_CONTROL_REPORT 0x95U
#define PID_USAGE_PID_DEVICE_CONTROL        0x96U
#define PID_USAGE_DC_ENABLE_ACTUATORS       0x97U
#define PID_USAGE_DC_DISABLE_ACTUATORS      0x98U
#define PID_USAGE_DC_STOP_ALL_EFFECTS       0x99U
#define PID_USAGE_DC_DEVICE_RESET           0x9AU
#define PID_USAGE_DC_DEVICE_PAUSE           0x9BU
#define PID_USAGE_DC_DEVICE_CONTINUE        0x9CU
#define PID_USAGE_DEVICE_PAUSED             0x9FU
#define PID_USAGE_ACTUATORS_ENABLED         0xA0U
#define PID_USAGE_SAFETY_SWITCH             0xA4U
#define PID_USAGE_ACTUATOR_OVERRIDE_SWITCH  0xA5U
#define PID_USAGE_ACTUATOR_POWER            0xA6U
#define PID_USAGE_START_DELAY               0xA7U
#define PID_USAGE_DEVICE_MANAGED_POOL       0xA9U
#define PID_USAGE_SHARED_PARAM_BLOCKS       0xAAU
#define PID_USAGE_CREATE_NEW_EFFECT_REPORT  0xABU
#define PID_USAGE_RAM_POOL_AVAILABLE        0xACU

#define PID_MAX_EFFECTS                     24U

enum
{
  ITF_NUM_HID = 0,
  ITF_NUM_CDC,
  ITF_NUM_CDC_DATA,
  ITF_NUM_TOTAL
};

#define EPNUM_HID_OUT     0x01U
#define EPNUM_HID_IN      0x81U
#define EPNUM_CDC_NOTIF   0x82U
#define EPNUM_CDC_OUT     0x03U
#define EPNUM_CDC_IN      0x83U

static const tusb_desc_device_t desc_device =
{
  .bLength            = sizeof(tusb_desc_device_t),
  .bDescriptorType    = TUSB_DESC_DEVICE,
  .bcdUSB             = USB_BCD,
  .bDeviceClass       = TUSB_CLASS_MISC,
  .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
  .bDeviceProtocol    = MISC_PROTOCOL_IAD,
  .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor           = USB_VID,
  .idProduct          = USB_PID,
  .bcdDevice          = 0x0010U,
  .iManufacturer      = 0x01U,
  .iProduct           = 0x02U,
  .iSerialNumber      = 0x03U,
  .bNumConfigurations = 0x01U
};

const uint8_t *tud_descriptor_device_cb(void)
{
  return (const uint8_t *)&desc_device;
}

/* Full USB HID PID Report Descriptor (Windows DirectInput + Linux hid-pidff)
 * Stored in Flash (const); zero RAM / zero extra PMA.
 * All report layouts match packed structs in App/core/HidPidParser.hpp.
 */
static const uint8_t desc_hid_report[] =
{
  HID_USAGE_PAGE ( HID_USAGE_PAGE_DESKTOP     ),
  HID_USAGE      ( HID_USAGE_DESKTOP_JOYSTICK ),
  HID_COLLECTION ( HID_COLLECTION_APPLICATION ),

    /* ================= IN Report 0x01: Wheel State (12 B) ================= */
    HID_REPORT_ID( 0x01U )
    /* Steering axis X: int16 (-32767..32767) */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_DESKTOP      ),
    HID_USAGE        ( HID_USAGE_DESKTOP_X         ),
    HID_LOGICAL_MIN_N( 0x8001U, 2                  ),
    HID_LOGICAL_MAX_N( 32767U, 2                   ),
    HID_PHYSICAL_MIN_N( 0x8001U, 2                 ),
    HID_PHYSICAL_MAX_N( 32767U, 2                  ),
    HID_REPORT_SIZE  ( 16                          ),
    HID_REPORT_COUNT ( 1                           ),
    HID_INPUT        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

    /* Pedals Y (Throttle), Z (Brake), Rx (Clutch): 3x uint16 (0..65535) */
    HID_USAGE        ( HID_USAGE_DESKTOP_Y         ),
    HID_USAGE        ( HID_USAGE_DESKTOP_Z         ),
    HID_USAGE        ( HID_USAGE_DESKTOP_RX        ),
    HID_LOGICAL_MIN  ( 0                           ),
    HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3             ),
    HID_PHYSICAL_MIN ( 0                           ),
    HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3            ),
    HID_REPORT_SIZE  ( 16                          ),
    HID_REPORT_COUNT ( 3                           ),
    HID_INPUT        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

    /* 32 Buttons: 32 x 1-bit */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_BUTTON       ),
    HID_USAGE_MIN    ( 1                           ),
    HID_USAGE_MAX    ( 32                          ),
    HID_LOGICAL_MIN  ( 0                           ),
    HID_LOGICAL_MAX  ( 1                           ),
    HID_PHYSICAL_MIN ( 0                           ),
    HID_PHYSICAL_MAX ( 1                           ),
    HID_REPORT_SIZE  ( 1                           ),
    HID_REPORT_COUNT ( 32                          ),
    HID_INPUT        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

    /* ================= IN Report 0x02: PID State Report (2 B) ============= */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_PID_STATE_REPORT  ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x02U )
      HID_USAGE      ( PID_USAGE_DEVICE_PAUSED     ),
      HID_USAGE      ( PID_USAGE_ACTUATORS_ENABLED ),
      HID_USAGE      ( PID_USAGE_SAFETY_SWITCH     ),
      HID_USAGE      ( PID_USAGE_ACTUATOR_OVERRIDE_SWITCH ),
      HID_USAGE      ( PID_USAGE_ACTUATOR_POWER    ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX( 1                           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX( 1                          ),
      HID_REPORT_SIZE( 1                           ),
      HID_REPORT_COUNT( 5                          ),
      HID_INPUT      ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      /* 3-bit padding to byte boundary */
      HID_REPORT_SIZE( 3                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_INPUT      ( HID_CONSTANT | HID_VARIABLE | HID_ABSOLUTE ),

      /* Byte 1: bit0 = Effect Playing, bits1..7 = Effect Block Index (1..24) */
      HID_USAGE      ( PID_USAGE_EFFECT_PLAYING    ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX( 1                           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX( 1                          ),
      HID_REPORT_SIZE( 1                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_INPUT      ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 7                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_INPUT      ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x01: Set Effect Report (15 B) ========== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_SET_EFFECT_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x01U )
      /* Byte 0: Effect Block Index (1..24) */
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Byte 1: Effect Type (1..11 matching ffb::EffectType) */
      HID_USAGE      ( PID_USAGE_EFFECT_TYPE       ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE    ( PID_USAGE_ET_CONSTANT       ), /* 1 */
        HID_USAGE    ( PID_USAGE_ET_RAMP           ), /* 2 */
        HID_USAGE    ( PID_USAGE_ET_SQUARE         ), /* 3 */
        HID_USAGE    ( PID_USAGE_ET_SINE           ), /* 4 */
        HID_USAGE    ( PID_USAGE_ET_TRIANGLE       ), /* 5 */
        HID_USAGE    ( PID_USAGE_ET_SAWTOOTH_UP    ), /* 6 */
        HID_USAGE    ( PID_USAGE_ET_SAWTOOTH_DOWN  ), /* 7 */
        HID_USAGE    ( PID_USAGE_ET_SPRING         ), /* 8 */
        HID_USAGE    ( PID_USAGE_ET_DAMPER         ), /* 9 */
        HID_USAGE    ( PID_USAGE_ET_INERTIA        ), /* 10 */
        HID_USAGE    ( PID_USAGE_ET_FRICTION       ), /* 11 */
        HID_LOGICAL_MIN( 1                         ),
        HID_LOGICAL_MAX( 11                        ),
        HID_PHYSICAL_MIN( 1                        ),
        HID_PHYSICAL_MAX( 11                       ),
        HID_REPORT_SIZE( 8                         ),
        HID_REPORT_COUNT( 1                        ),
        HID_OUTPUT   ( HID_DATA | HID_ARRAY | HID_ABSOLUTE ),
      HID_COLLECTION_END,

      /* Bytes 2..7: Duration, Trigger Repeat Interval, Sample Period (ms) */
      HID_USAGE      ( PID_USAGE_DURATION          ),
      HID_USAGE      ( PID_USAGE_TRIGGER_REPEAT_INTERVAL ),
      HID_USAGE      ( PID_USAGE_SAMPLE_PERIOD     ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3          ),
      HID_UNIT_N     ( 0x1001U, 2                  ), /* SI Seconds */
      HID_UNIT_EXPONENT( 0x0DU                     ), /* 10^-3 = ms */
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 3                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      HID_UNIT       ( 0                           ),
      HID_UNIT_EXPONENT( 0                         ),

      /* Byte 8: Gain (0..255 -> 0..10000) */
      HID_USAGE      ( PID_USAGE_GAIN              ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 255U, 2                   ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Byte 9: Trigger Button (0..32) */
      HID_USAGE      ( PID_USAGE_TRIGGER_BUTTON    ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( 32                          ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( 32                         ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Byte 10: bit0 = X Axis Enable, bit1 = Direction Enable, bits2..7 = pad */
      HID_USAGE      ( PID_USAGE_AXES_ENABLE       ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE_PAGE( HID_USAGE_PAGE_DESKTOP     ),
        HID_USAGE    ( HID_USAGE_DESKTOP_X         ),
        HID_LOGICAL_MIN( 0                         ),
        HID_LOGICAL_MAX( 1                         ),
        HID_PHYSICAL_MIN( 0                        ),
        HID_PHYSICAL_MAX( 1                        ),
        HID_REPORT_SIZE( 1                         ),
        HID_REPORT_COUNT( 1                        ),
        HID_OUTPUT   ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      HID_COLLECTION_END,

      HID_USAGE_PAGE ( HID_USAGE_PAGE_PID_ID       ),
      HID_USAGE      ( PID_USAGE_DIRECTION_ENABLE  ),
      HID_REPORT_SIZE( 1                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_REPORT_SIZE( 6                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_CONSTANT | HID_VARIABLE | HID_ABSOLUTE ),

      /* Bytes 11..12: Direction X (0..35999 cdeg) */
      HID_USAGE      ( PID_USAGE_DIRECTION         ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE_PAGE( HID_USAGE_PAGE_ORDINAL_ID  ),
        HID_USAGE    ( 1                           ), /* Instance 1 (X) */
        HID_UNIT     ( 0x14U                       ), /* Degrees */
        HID_UNIT_EXPONENT( 0x0EU                   ), /* 10^-2 = 0.01 deg */
        HID_LOGICAL_MIN( 0                         ),
        HID_LOGICAL_MAX_N( 35999UL, 3              ),
        HID_PHYSICAL_MIN( 0                        ),
        HID_PHYSICAL_MAX_N( 35999UL, 3             ),
        HID_REPORT_SIZE( 16                        ),
        HID_REPORT_COUNT( 1                        ),
        HID_OUTPUT   ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
        HID_UNIT     ( 0                           ),
        HID_UNIT_EXPONENT( 0                       ),
      HID_COLLECTION_END,

      /* Bytes 13..14: Start Delay (ms) */
      HID_USAGE_PAGE ( HID_USAGE_PAGE_PID_ID       ),
      HID_USAGE      ( PID_USAGE_START_DELAY       ),
      HID_UNIT_N     ( 0x1001U, 2                  ),
      HID_UNIT_EXPONENT( 0x0DU                     ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3          ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      HID_UNIT       ( 0                           ),
      HID_UNIT_EXPONENT( 0                         ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x02: Set Envelope Report (9 B) ========= */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_SET_ENVELOPE_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x02U )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_ATTACK_LEVEL      ),
      HID_USAGE      ( PID_USAGE_FADE_LEVEL        ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 2                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_ATTACK_TIME       ),
      HID_USAGE      ( PID_USAGE_FADE_TIME         ),
      HID_UNIT_N     ( 0x1001U, 2                  ),
      HID_UNIT_EXPONENT( 0x0DU                     ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3          ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 2                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      HID_UNIT       ( 0                           ),
      HID_UNIT_EXPONENT( 0                         ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x03: Set Condition Report (14 B) ======= */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_SET_CONDITION_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x03U )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Byte 1: bits0..3 Parameter Block Offset (0..1), bits4..7 Type Specific */
      HID_USAGE      ( PID_USAGE_PARAM_BLOCK_OFFSET ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX( 1                           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX( 1                          ),
      HID_REPORT_SIZE( 4                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_TYPE_SPECIFIC_BLOCK_OFF ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE_PAGE( HID_USAGE_PAGE_ORDINAL_ID  ),
        HID_USAGE    ( 1                           ),
        HID_USAGE    ( 2                           ),
        HID_LOGICAL_MIN( 0                         ),
        HID_LOGICAL_MAX( 3                         ),
        HID_PHYSICAL_MIN( 0                        ),
        HID_PHYSICAL_MAX( 3                        ),
        HID_REPORT_SIZE( 2                         ),
        HID_REPORT_COUNT( 2                        ),
        HID_OUTPUT   ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      HID_COLLECTION_END,

      /* Bytes 2..7: CP Offset, Pos Coeff, Neg Coeff (-10000..10000) */
      HID_USAGE_PAGE ( HID_USAGE_PAGE_PID_ID       ),
      HID_USAGE      ( PID_USAGE_CP_OFFSET         ),
      HID_USAGE      ( PID_USAGE_POS_COEFFICIENT   ),
      HID_USAGE      ( PID_USAGE_NEG_COEFFICIENT   ),
      HID_LOGICAL_MIN_N( 0xD8F0U, 2                ), /* -10000 */
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN_N( 0xD8F0U, 2               ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 3                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Bytes 8..13: Pos Sat, Neg Sat, Dead Band (0..10000) */
      HID_USAGE      ( PID_USAGE_POS_SATURATION    ),
      HID_USAGE      ( PID_USAGE_NEG_SATURATION    ),
      HID_USAGE      ( PID_USAGE_DEAD_BAND         ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 3                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x04: Set Periodic Report (9 B) ========= */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_SET_PERIODIC_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x04U )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Bytes 1..2: Magnitude (0..10000) */
      HID_USAGE      ( PID_USAGE_MAGNITUDE         ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Bytes 3..4: Offset (-10000..10000) */
      HID_USAGE      ( PID_USAGE_OFFSET            ),
      HID_LOGICAL_MIN_N( 0xD8F0U, 2                ),
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN_N( 0xD8F0U, 2               ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Bytes 5..6: Phase (0..35999 cdeg) */
      HID_USAGE      ( PID_USAGE_PHASE             ),
      HID_UNIT       ( 0x14U                       ),
      HID_UNIT_EXPONENT( 0x0EU                     ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 35999UL, 3                ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 35999UL, 3               ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      /* Bytes 7..8: Period (ms) */
      HID_USAGE      ( PID_USAGE_PERIOD            ),
      HID_UNIT_N     ( 0x1001U, 2                  ),
      HID_UNIT_EXPONENT( 0x0DU                     ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3          ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
      HID_UNIT       ( 0                           ),
      HID_UNIT_EXPONENT( 0                         ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x05: Set Constant Force (3 B) ========== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_SET_CONSTANT_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x05U )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_MAGNITUDE         ),
      HID_LOGICAL_MIN_N( 0xD8F0U, 2                ), /* -10000 */
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN_N( 0xD8F0U, 2               ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x06: Set Ramp Force (5 B) ============== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_SET_RAMP_REPORT   ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x06U )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_RAMP_START        ),
      HID_USAGE      ( PID_USAGE_RAMP_END          ),
      HID_LOGICAL_MIN_N( 0xD8F0U, 2                ), /* -10000 */
      HID_LOGICAL_MAX_N( 10000U, 2                 ),
      HID_PHYSICAL_MIN_N( 0xD8F0U, 2               ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 2                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x0A: Effect Operation (3 B) ============ */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_EFFECT_OPERATION_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x0AU )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_EFFECT_OPERATION  ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE    ( PID_USAGE_OP_EFFECT_START   ), /* 1 */
        HID_USAGE    ( PID_USAGE_OP_EFFECT_START_SOLO ), /* 2 */
        HID_USAGE    ( PID_USAGE_OP_EFFECT_STOP    ), /* 3 */
        HID_LOGICAL_MIN( 1                         ),
        HID_LOGICAL_MAX( 3                         ),
        HID_PHYSICAL_MIN( 1                        ),
        HID_PHYSICAL_MAX( 3                        ),
        HID_REPORT_SIZE( 8                         ),
        HID_REPORT_COUNT( 1                        ),
        HID_OUTPUT   ( HID_DATA | HID_ARRAY | HID_ABSOLUTE ),
      HID_COLLECTION_END,

      HID_USAGE      ( PID_USAGE_LOOP_COUNT        ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 255U, 2                   ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 255U, 2                  ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x0B: PID Block Free (1 B) ============== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_PID_BLOCK_FREE_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x0BU )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 1                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 1                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= OUT Report 0x0C: PID Device Control (1 B) ========== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_PID_DEVICE_CONTROL_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x0CU )
      HID_USAGE      ( PID_USAGE_PID_DEVICE_CONTROL ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE    ( PID_USAGE_DC_ENABLE_ACTUATORS  ), /* 1 */
        HID_USAGE    ( PID_USAGE_DC_DISABLE_ACTUATORS ), /* 2 */
        HID_USAGE    ( PID_USAGE_DC_STOP_ALL_EFFECTS  ), /* 3 */
        HID_USAGE    ( PID_USAGE_DC_DEVICE_RESET      ), /* 4 */
        HID_USAGE    ( PID_USAGE_DC_DEVICE_PAUSE      ), /* 5 */
        HID_USAGE    ( PID_USAGE_DC_DEVICE_CONTINUE   ), /* 6 */
        HID_LOGICAL_MIN( 1                         ),
        HID_LOGICAL_MAX( 6                         ),
        HID_PHYSICAL_MIN( 1                        ),
        HID_PHYSICAL_MAX( 6                        ),
        HID_REPORT_SIZE( 8                         ),
        HID_REPORT_COUNT( 1                        ),
        HID_OUTPUT   ( HID_DATA | HID_ARRAY | HID_ABSOLUTE ),
      HID_COLLECTION_END,
    HID_COLLECTION_END,

    /* ================= OUT Report 0x0D: Device Gain (1 B) ================= */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_DEVICE_GAIN_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x0DU )
      HID_USAGE      ( PID_USAGE_DEVICE_GAIN       ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 255U, 2                   ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 10000U, 2                ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_OUTPUT     ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= Feature 0x01 (SET): Create New Effect (1 B) ======== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_CREATE_NEW_EFFECT_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x01U )
      HID_USAGE      ( PID_USAGE_EFFECT_TYPE       ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE    ( PID_USAGE_ET_CONSTANT       ), /* 1 */
        HID_USAGE    ( PID_USAGE_ET_RAMP           ), /* 2 */
        HID_USAGE    ( PID_USAGE_ET_SQUARE         ), /* 3 */
        HID_USAGE    ( PID_USAGE_ET_SINE           ), /* 4 */
        HID_USAGE    ( PID_USAGE_ET_TRIANGLE       ), /* 5 */
        HID_USAGE    ( PID_USAGE_ET_SAWTOOTH_UP    ), /* 6 */
        HID_USAGE    ( PID_USAGE_ET_SAWTOOTH_DOWN  ), /* 7 */
        HID_USAGE    ( PID_USAGE_ET_SPRING         ), /* 8 */
        HID_USAGE    ( PID_USAGE_ET_DAMPER         ), /* 9 */
        HID_USAGE    ( PID_USAGE_ET_INERTIA        ), /* 10 */
        HID_USAGE    ( PID_USAGE_ET_FRICTION       ), /* 11 */
        HID_LOGICAL_MIN( 1                         ),
        HID_LOGICAL_MAX( 11                        ),
        HID_PHYSICAL_MIN( 1                        ),
        HID_PHYSICAL_MAX( 11                       ),
        HID_REPORT_SIZE( 8                         ),
        HID_REPORT_COUNT( 1                        ),
        HID_FEATURE  ( HID_DATA | HID_ARRAY | HID_ABSOLUTE ),
      HID_COLLECTION_END,
    HID_COLLECTION_END,

    /* ================= Feature 0x02 (GET): PID Block Load (4 B) =========== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_PID_BLOCK_LOAD_REPORT ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x02U )
      HID_USAGE      ( PID_USAGE_EFFECT_BLOCK_INDEX ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX( PID_MAX_EFFECTS             ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX( PID_MAX_EFFECTS            ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_FEATURE    ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_BLOCK_LOAD_STATUS ),
      HID_COLLECTION ( HID_COLLECTION_LOGICAL      ),
        HID_USAGE    ( PID_USAGE_BLOCK_LOAD_SUCCESS ), /* 1 */
        HID_USAGE    ( PID_USAGE_BLOCK_LOAD_FULL   ),  /* 2 */
        HID_USAGE    ( PID_USAGE_BLOCK_LOAD_ERROR  ),  /* 3 */
        HID_LOGICAL_MIN( 1                         ),
        HID_LOGICAL_MAX( 3                         ),
        HID_PHYSICAL_MIN( 1                        ),
        HID_PHYSICAL_MAX( 3                        ),
        HID_REPORT_SIZE( 8                         ),
        HID_REPORT_COUNT( 1                        ),
        HID_FEATURE  ( HID_DATA | HID_ARRAY | HID_ABSOLUTE ),
      HID_COLLECTION_END,

      HID_USAGE      ( PID_USAGE_RAM_POOL_AVAILABLE ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3          ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_FEATURE    ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

    /* ================= Feature 0x03 (GET): PID Pool Report (4 B) ========== */
    HID_USAGE_PAGE   ( HID_USAGE_PAGE_PID_ID       ),
    HID_USAGE        ( PID_USAGE_PID_POOL_REPORT   ),
    HID_COLLECTION   ( HID_COLLECTION_LOGICAL      ),
      HID_REPORT_ID( 0x03U )
      HID_USAGE      ( PID_USAGE_RAM_POOL_SIZE     ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 0x0000FFFFUL, 3           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 0x0000FFFFUL, 3          ),
      HID_REPORT_SIZE( 16                          ),
      HID_REPORT_COUNT( 1                          ),
      HID_FEATURE    ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_SIMULTANEOUS_EFFECTS_MAX ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX_N( 255U, 2                   ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX_N( 255U, 2                  ),
      HID_REPORT_SIZE( 8                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_FEATURE    ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_USAGE      ( PID_USAGE_DEVICE_MANAGED_POOL ),
      HID_USAGE      ( PID_USAGE_SHARED_PARAM_BLOCKS ),
      HID_LOGICAL_MIN( 0                           ),
      HID_LOGICAL_MAX( 1                           ),
      HID_PHYSICAL_MIN( 0                          ),
      HID_PHYSICAL_MAX( 1                          ),
      HID_REPORT_SIZE( 1                           ),
      HID_REPORT_COUNT( 2                          ),
      HID_FEATURE    ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),

      HID_REPORT_SIZE( 6                           ),
      HID_REPORT_COUNT( 1                          ),
      HID_FEATURE    ( HID_CONSTANT | HID_VARIABLE | HID_ABSOLUTE ),
    HID_COLLECTION_END,

  HID_COLLECTION_END
};

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance)
{
  (void)instance;
  return desc_hid_report;
}

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN + TUD_CDC_DESC_LEN)

static const uint8_t desc_configuration[] =
{
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

  /* Interface 0: HID PID IN/OUT (1 ms polling, 64 B single-buffered EPs) */
  TUD_HID_INOUT_DESCRIPTOR(ITF_NUM_HID, 4, HID_ITF_PROTOCOL_NONE,
                           sizeof(desc_hid_report), EPNUM_HID_OUT, EPNUM_HID_IN,
                           CFG_TUD_HID_EP_BUFSIZE, 1),

  /* Interface 1-2: CDC ACM (UI CommandRouter & Telemetry) */
  TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 5, EPNUM_CDC_NOTIF, 16,
                     EPNUM_CDC_OUT, EPNUM_CDC_IN, CFG_TUD_CDC_EP_BUFSIZE),
};

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
  (void)index;
  return desc_configuration;
}

static const char *const string_desc_arr[] =
{
  (const char[]){ 0x09, 0x04 }, /* 0: English (0x0409) */
  "DIY FFB",                    /* 1: Manufacturer */
  "STM32 FFB Steering Wheel",   /* 2: Product */
  "000001",                     /* 3: Serial */
  "FFB HID PID Interface",      /* 4: HID Interface */
  "FFB CDC Configurator",       /* 5: CDC Interface */
};

static uint16_t desc_str_buf[32];

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
  (void)langid;
  size_t chr_count = 0U;

  if (index == 0U)
  {
    memcpy(&desc_str_buf[1], string_desc_arr[0], 2U);
    chr_count = 1U;
  }
  else
  {
    if (index >= (sizeof(string_desc_arr) / sizeof(string_desc_arr[0])))
    {
      return NULL;
    }

    const char *str = string_desc_arr[index];
    chr_count = strlen(str);
    if (chr_count > 31U)
    {
      chr_count = 31U;
    }

    for (size_t i = 0U; i < chr_count; ++i)
    {
      desc_str_buf[1U + i] = (uint16_t)str[i];
    }
  }

  desc_str_buf[0] = (uint16_t)((TUSB_DESC_STRING << 8U) | (2U * chr_count + 2U));
  return desc_str_buf;
}
