# ARCHITECTURE.md — DIY FFB Wheel (OpenFFBoard-Lite: Bare-Metal C++17 + TinyUSB)

> **AGENT CONTRACT:** Single source of truth for firmware modularity, memory/pin budgets, extensibility (pedals/buttons), and the Configurator UI protocol. Follow module boundaries, CubeMX isolation, and milestone gates strictly.

---

## 1. Architectural Style & Stack

- **Target MCU:** `STM32F303VCT6` (`STM32F3DISCOVERY`, Cortex-M4F @ 72 MHz, 256 KB Flash, 40 KB SRAM + 8 KB CCM RAM, 512 B USB PMA).
- **Actuator:** `MKS ODrive Mini v1.0` (`axis0`, `LPD3806-600BM-G5-24C` 2400 CPR, 1:1 20T gears, 15 pole pairs hoverboard BLDC, 24V PSU + 2Ω 50W brake resistor) via `USART1` (`PA9`/`PA10`) ASCII protocol.
- **Execution Model:** **Bare-Metal Multi-Rate Superloop (NO RTOS)** — deterministic, zero heap (`-fno-exceptions -fno-rtti`, no `new`/`malloc`), static object composition in `WheelApp`.
- **USB Stack:** **TinyUSB** in bare-metal mode (`CFG_TUSB_MCU = OPT_MCU_STM32F3`, `CFG_TUSB_OS = OPT_OS_NONE`), configured as a **Composite Device**:
  1. **USB HID PID** (DirectInput FFB Steering Wheel: 16-bit steering + 3× 16-bit pedal axes + 32 buttons + HID PID OUT/Feature reports).
  2. **USB CDC ACM** (Virtual COM Port for the Configurator UI, live tuning, calibration, and real-time telemetry).
- **Configurator UI (`ui/`):** Web Serial (TypeScript/HTML) or Python PySide6 desktop app communicating over USB CDC using the OpenFFBoard-inspired `CommandRouter` protocol defined in Section 6.

---

## 2. Silicon Budgets & Pin Reservation Map (STM32F3DISCOVERY)

### 2.1 USB PMA Budget (`stm32_fsdev` = 512 Bytes MAX, Single-Buffered)

> **CRITICAL HARDWARE CONSTRAINT:** On STM32F303, USB and internal bxCAN share the same 512 B SRAM and CANNOT run simultaneously. Future link speedup uses higher `USART1` baud (`460800`/`921600`) or external SPI CAN (`MCP2515` on `SPI2`).

| PMA Block | Endpoint / Purpose | Size (Bytes) |
| :--- | :--- | :---: |
| BTABLE | Endpoint descriptor table (8 EPs × 8 B) | 64 |
| EP0 IN + OUT | Control transfers + HID PID Feature Reports | 128 |
| EP1 IN + OUT | HID PID (Wheel/Pedals/Buttons IN + FFB OUT, 64 B each) | 128 |
| EP2 IN | CDC ACM Notification (Interrupt) | 16 |
| EP3 IN + OUT | CDC ACM Data Bulk (UI Commands & Telemetry, 64 B each) | 128 |
| **TOTAL** | **Must remain <= 512 Bytes (single-buffered)** | **464 / 512** |

### 2.2 RAM & Flash Persistence Budget

- **RAM:** Total static `.data + .bss` target **< 12 KB** out of 40 KB main SRAM.
- **DMA RULE:** NEVER place `USART1` DMA buffers, `ADC1` DMA buffers, or TinyUSB buffers in `.ccmram` (`0x10000000` has NO DMA bus access on STM32F303).
- **Flash Config Storage:** Last 2 KB page of internal Flash (`0x0803F800`–`0x0803FFFF`, Page 127) stores `PersistedConfig` struct with `magic`, `version`, and `CRC32`.
  - **Wear & Stall Protection:** `FlashStorage::save()` skips erase/write if the new `PersistedConfig` bytes match existing Flash. Because STM32F303 single-bank Flash erase stalls CPU instruction fetch for ~20–40 ms, `sys.save!` is rejected with `[sys.save!|ERR_ARMED]` while in `ACTIVE_FFB` or `CALIBRATE`.

### 2.3 Pinout & Future Expansion Reservation

Do NOT use Discovery on-board sensor pins (`PA5/6/7`, `PE3` SPI1 gyro; `PB6/7`, `PE2/4/5` I2C1 accel/mag).

| Subsystem | Pins | Peripheral | Status |
| :--- | :--- | :--- | :--- |
| ODrive Link | `PA9` (TX -> GPIO2), `PA10` (RX -> GPIO1) | `USART1` + `DMA1 Ch4/Ch5` | **Active now** |
| USB Composite | `PA11` (DM), `PA12` (DP + 20ms LOW reset pulse) | `USB FS` (TinyUSB) | **Active now** |
| On-board UI | `PA0` (B1 button), `PE8..PE15` (8 LEDs) | GPIO | **Active now** |
| **Future Pedals (Analog)** | `PC0` (Throttle), `PC1` (Brake), `PC2` (Clutch) | `ADC1_IN6/7/8` + `DMA1 Ch1` | **Reserved** |
| **Future Pedals (Load Cell)** | `PB10` (SCK), `PB11` (DOUT) or `I2C2` (`PF0/PF1`) | GPIO (HX711) / ADS1115 | **Reserved** |
| **Future Buttons / Shifters** | `PD0..PD7` (8 direct inputs, Pull-Up) | GPIO | **Reserved** |
| **Future External E-Stop (NC)** | `PD8` (Pull-Up, active-HIGH on open/wire-break) | GPIO Input | **Reserved (`ENABLE_EXT_ESTOP = 0` default until wired)** |
| **Future Wheel Button Plate** | `PB12` (Latch), `PB13` (SCK), `PB14` (MISO) | `SPI2` (74HC165 chain, up to 32 btns) | **Reserved** |

---

## 3. Directory Structure & Strict Layer Isolation

CubeMX isolation: `Core/Src/main.c` contains ONLY `App_Init()` and `App_Loop()` inside `/* USER CODE BEGIN */`. CubeMX `USB_DEVICE` middleware MUST be disabled (only USB clock 48 MHz + GPIO pins enabled).

```text
├── Core/                            # CubeMX generated ONLY (clocks, USART1+DMA, TIM6, IWDG, GPIO, USB clock)
├── Drivers/                         # STM32F3 HAL / CMSIS (READ-ONLY)
├── Middlewares/tinyusb/             # TinyUSB (OPT_MCU_STM32F3, OPT_OS_NONE)
├── App/
│   ├── config/
│   │   ├── app_config.h             # Compile-time defaults (900°, 2400 CPR, MAX_TORQUE_NM=0.5f, baud=460800, 500 Hz)
│   │   ├── persisted_config.hpp     # Runtime-tunable POD struct (Axis, Effects, Pedals cal, Safety) + CRC32
│   │   └── tusb_config.h            # HID=1, CDC=1, OPT_OS_NONE, single-buffered 64B EPs
│   ├── interfaces/                  # Pure virtual hardware contracts (ZERO dynamic allocation)
│   │   ├── IMotorDriver.hpp         # setTorque(), requestState(), poll(), getFeedback(), isHealthy()
│   │   ├── IAnalogSource.hpp        # readRaw(uint16_t* out, uint8_t max_ch), channelCount()
│   │   ├── IButtonSource.hpp        # readMask(), buttonCount()
│   │   └── IStorage.hpp             # load(PersistedConfig&), save(const PersistedConfig&)
│   ├── core/                        # *** 100% PORTABLE C++17: ZERO HAL, ZERO TinyUSB headers! ***
│   │   ├── RingBuffer.hpp           # Lock-free SPSC RingBuffer<T, N> for ISR -> Main transfer
│   │   ├── BiquadFilter.hpp/cpp     # 2nd-order IIR LPF (velocity smoothing against 20T gear chatter)
│   │   ├── PidEffectPool.hpp/cpp    # HID PID effect slot store (24 slots) & DirectInput state machine
│   │   ├── EffectsCalculator.hpp/cpp# Pure FFB math: Constant, Spring, Damper, Friction, Periodic + per-effect gains
│   │   ├── Axis.hpp/cpp             # Turns->Deg->int16 HID, zero offset, inversion, Soft-Lock spring+damper wall
│   │   ├── PedalProcessor.hpp/cpp   # Raw->uint16 HID mapping: Min/Max cal, deadzones, invert, brake gamma curve
│   │   ├── ButtonAggregator.hpp/cpp # Combines up to 4 IButtonSource instances + software debounce -> uint32_t mask
│   │   ├── SafetyFsm.hpp/cpp        # States: BOOT, WAIT_ODRIVE, CALIBRATE, READY_IDLE, ACTIVE_FFB, FAULT
│   │   ├── ODriveAscii.hpp/cpp      # Zero-alloc formatter (`c 0`, `f 0`, `w ...`) & fast float parser (NO sscanf)
│   │   └── CommandRouter.hpp/cpp    # OpenFFBoard-style `cls.cmd=val` / `cls.cmd?` parser & `[cmd|val]` formatter
│   ├── drivers/                     # STM32 HAL implementations of `App/interfaces/`
│   │   ├── ODriveUartDriver.hpp/cpp # USART1 DMA TX/RX + IDLE IRQ (strictly main SRAM buffers)
│   │   ├── NullInputSources.hpp     # Default stub IAnalogSource (0ch) & BoardButtonSource (PA0) for initial bring-up
│   │   ├── Stm32AdcPedals.hpp/cpp   # [Phase M7] ADC1+DMA1_Ch1 implementation of IAnalogSource (PC0..PC2)
│   │   ├── GpioButtonSource.hpp/cpp # [Phase M7] PD0..PD7 implementation of IButtonSource
│   │   ├── ShiftRegButtons.hpp/cpp  # [Phase M7] SPI2 74HC165 implementation of IButtonSource
│   │   ├── FlashStorage.hpp/cpp     # STM32F3 Flash Page 127 read/erase/write implementation of IStorage
│   │   └── BoardIo.hpp/cpp          # PA12 USB re-enum pulse, PA0 button, PE8..PE15 LED patterns, IWDG
│   ├── usb/
│   │   ├── usb_descriptors.c        # Composite Device: HID PID (Steering + 3 Pedals + 32 Btns) + CDC ACM
│   │   ├── HidFfbBridge.hpp/cpp     # TinyUSB HID IN/OUT/Feature callbacks <-> PidEffectPool + Axis/Pedals/Buttons
│   │   └── CdcUiBridge.hpp/cpp      # TinyUSB CDC RX/TX <-> CommandRouter + 25–50 Hz live telemetry emitter
│   └── WheelApp.hpp/cpp             # Static composition root, `App_Init()`, `App_Loop()`, TIM6 tick flag
├── tests/                           # Native Linux GCC/Clang CMake unit tests for ALL of `App/core/`
└── ui/                              # Configurator Web Serial (TS) or Python PySide6 app talking to `CommandRouter`
```

> **HARD DEPENDENCY RULE:** `App/core/` and `App/interfaces/` MUST NEVER include `stm32f3xx_hal.h` or `tusb.h`. Every math, FFB, pedal calibration, safety, ASCII parser, and UI command handler change is unit-tested on the host (`ctest`) before flashing.

---

## 4. Bare-Metal Execution Model & Data Flow

No RTOS context switches. ISRs do minimal $O(1)$ work and push data into lock-free buffers or set volatile flags.

### 4.1 Timing Cadence

| Loop / ISR | Rate / Priority | Action |
| :--- | :--- | :--- |
| **USB IRQ** | Priority 1 (Event) | Calls `tud_int_handler(0)` ONLY. |
| **USART1 IDLE + DMA IRQ** | Priority 2 (Event) | Marks RX line complete / TX idle in `ODriveUartDriver` (zero parsing in ISR). |
| **TIM6 FFB Tick IRQ** | Priority 3 (500 Hz / 2 ms @ 460800 default; legacy 250 Hz / 4 ms @ 115200) | Sets `g_ffb_tick_due = true` ONLY. |
| **App_Loop() — Immediate** | Continuous (`while(1)`) | 1. `tud_task()` (processes USB HID OUT/Feature + CDC bytes).<br>2. `odrive.poll()` (parses completed DMA RX lines into `MotorFeedback`). |
| **App_Loop() — FFB Step** | When `g_ffb_tick_due` (500 Hz) | 1. Update `Axis` with latest `pos_turns`, `vel` + `BiquadFilter`.<br>2. Compute `EffectsCalculator`, add `Axis::computeSoftLockTorqueNm()` AFTER `master_gain`/`dev_gain` (clamped only by `max_torque_nm`), and apply optional `torque_slew_nm_s` limiter.<br>3. Pass through `SafetyFsm::filterTorque()` (instant `0.0f` drop on disarm/fault, bypassing slew limiter) -> clamp to `MAX_TORQUE_NM`.<br>4. Trigger non-blocking DMA TX: in `ACTIVE_FFB` send `c 0 <nm>\nf 0\n` every 2 ms and every 80 ms (~12.5 Hz, every 40th tick) interleave `r vbus_voltage\n`, `r axis0.error\n`, and `r axis0.encoder.is_ready\n` via single in-flight expected-reply tracking so replies never collide; in `READY_IDLE`/`CALIBRATE` periodically send `u 0\n` every 40 ms to feed ODrive's watchdog without commanding torque. |
| **App_Loop() — HID IN** | Every 1 ms (1000 Hz) | Read `Axis` `int16` angle + `PedalProcessor` (3× `uint16`) + `ButtonAggregator` (`uint32` mask) -> send HID IN report if `tud_hid_ready()`. |
| **App_Loop() — UI & System** | Every 20 ms (50 Hz) | Process `CdcUiBridge` commands, emit live telemetry frame (if enabled), debounce `PA0`, update `PE8..PE15` LEDs, kick IWDG (only if FFB tick counter advanced). |

### 4.2 Data Flow Diagram

```text
[PC Game / DirectInput] ──(USB HID PID OUT/Feature)──► [HidFfbBridge] ──► [PidEffectPool]
                                                                                │
                                                                                ▼
[ODrive (UART DMA)] ◄──(c 0 <nm>)── [SafetyFsm] ◄── [Axis + SoftLock] ◄── [EffectsCalculator]
         │                                               ▲                      ▲
         └──(f 0: pos, vel)──► [BiquadFilter] ───────────┘                      │
                                     │                                          │
                                     ▼ (int16 steering)                         │
[IAnalogSource] ──► [PedalProcessor] ──► [HidFfbBridge] ──► [PC Game (HID IN 1 kHz)]
[IButtonSource] ──► [ButtonAggregator] ────────▲
                                               │
[Configurator UI] ◄══(USB CDC `[cls.cmd|val]` + Telemetry)══► [CommandRouter] ◄──► [PersistedConfig / Flash]
```

---

## 5. Persistent Configuration Schema (`PersistedConfig`)

All tunable parameters live in a single flat versioned struct shared between `App/core`, `CommandRouter`, and `FlashStorage`:

- **Axis & Safety Limits:** `steering_range_deg` (`180..1080`, default `900`), `invert_steering` (`0`/`1`), `invert_ffb` (`0`/`1`, inverts directional HID FFB effects only), `softlock_stiffness`, `softlock_damping`, `vel_lpf_hz` (default `40.0f` Hz to suppress 20T gear chatter), `max_safe_vel_dps` (default `1800.0f`, range `360..3600 °/s`, runaway/overspeed protection), `torque_slew_nm_s` (default `0.0f` = disabled, range `0..500 Nm/s`, optional torque slew-rate limiter).
- **FFB Gains (`0..200%`):** `master_gain` (default `188%`), `constant_gain` (default `186%`), `spring_gain` (default `182%`), `damper_gain` (default `180%`), `friction_gain` (default `100%`), `periodic_gain` (default `100%`), `idle_spring` (desktop centering), `base_damper` (`0..100%`, default `25%`, `180 °/s` ref on fast 80 Hz 1st-order velocity LPF, always-on local viscous damper in `ACTIVE_FFB`), `base_friction` (`0..50%`, default `0%`, always-on local micro-friction with `±8 °/s` ramp in `ACTIVE_FFB`), `ffb_smooth` (`0..100%`, default `0%`, optional 1st-order LPF on `Constant`/`Ramp` game effects), `anti_osc` (`0..100%`, default `50%`, progressive speed braking + pendulum reversal suppression on fast 80 Hz channel), `max_torque_nm` (default `0.5f`, hard ceiling `3.0f` for 24V/13.4A PSU safety). Active HID forces (`Constant`/`Ramp`/`Periodic`/`Spring`) and dissipative HID forces (`Damper`/`Friction`/`Inertia`) are clamped separately so high active gains never erase damping; `Friction` uses a smooth linear velocity ramp across `±8 °/s` (`FRICTION_VEL_RAMP_DPS`) to avoid 20T gear standstill chatter; `Soft-Lock` is applied after `master_gain` and clamped only by `max_torque_nm`.
- **Pedals (3 channels: `Throttle=0`, `Brake=1`, `Clutch=2`):** `enabled`, `raw_min`, `raw_max`, `deadzone_low_pct`, `deadzone_high_pct`, `invert`, `gamma` (`1.0f` linear; `>1.0f` progressive brake).
- **ODrive Link:** `uart_baudrate` (`460800` default @ `500 Hz`; supports `921600`, legacy `115200` @ `<= 250 Hz`), `comm_timeout_ms` (`50`).

---

## 6. OpenFFBoard-Inspired UI Command & Telemetry Protocol (USB CDC)

Every command is newline-terminated (`\n`). Every response uses strict bracket framing `[<request>|<payload>]\n` so the UI never collides with async telemetry (`#T,...\n`) or log lines (`#L,...\n`).

### 6.1 Command Reference

| Category | Command | Example Request | Example Response | Effect |
| :--- | :--- | :--- | :--- | :--- |
| **System** | `sys.info?` | `sys.info?` | `[sys.info?\|fw=0.1,mcu=F303,caps=ffb+cdc]` | UI capability & version discovery |
| **System** | `sys.state?` | `sys.state?` | `[sys.state?\|ACTIVE_FFB,vbus=24.1,err=0]` | Current FSM state, Vbus, ODrive error |
| **System** | `sys.arm!` / `sys.disarm!` | `sys.arm!` | `[sys.arm!\|OK]` | Arm (`CLOSED_LOOP`) / Disarm (`IDLE`) |
| **System** | `sys.cal!` | `sys.cal!` | `[sys.cal!\|STARTED]` | Run ODrive `ENCODER_OFFSET_CALIBRATION` |
| **System** | `sys.clear!` | `sys.clear!` | `[sys.clear!\|OK]` | Clear ODrive & Safety FSM faults |
| **System** | `sys.save!` / `sys.defaults!` | `sys.save!` | `[sys.save!\|OK]` or `[sys.save!\|ERR_ARMED]` | Save `PersistedConfig` to Flash Page 127 (blocked in `ACTIVE_FFB`/`CALIBRATE`) |
| **System** | `sys.dump?` | `sys.dump?` | Multi-line `[key\|val]` | Syncs all sliders in UI on connect |
| **System** | `sys.tele=<hz>` | `sys.tele=30` | `[sys.tele=30\|OK]` | Enables (`1..50` Hz) or disables (`0`) live telemetry |
| **Axis** | `axis.range=<deg>` | `axis.range=900` | `[axis.range=900\|900]` | Set lock-to-lock angle |
| **Axis** | `axis.zero!` | `axis.zero!` | `[axis.zero!\|OK]` | Set current encoder position as `0°` center |
| **Axis** | `axis.invert=<0\|1>` | `axis.invert=1` | `[axis.invert=1\|1]` | Flip steering & FFB sign |
| **Axis** | `axis.invert_ffb=<0\|1>` | `axis.invert_ffb=1` | `[axis.invert_ffb=1\|1]` | Flip directional HID FFB sign only (preserves X axis, Soft-Lock, Idle Spring, Base Damper) |
| **Axis** | `axis.max_nm=<f>` | `axis.max_nm=1.2` | `[axis.max_nm=1.2\|1.20]` | Clamp max torque (Nm) |
| **Axis** | `axis.lpf=<hz>` | `axis.lpf=45` | `[axis.lpf=45\|45.0]` | Velocity Biquad cutoff frequency |
| **Axis** | `axis.sl_stiff=<f>` | `axis.sl_stiff=0.05` | `[axis.sl_stiff=0.05\|0.050]` | Soft-Lock wall stiffness (`0..2.0 Nm/deg`) |
| **Axis** | `axis.sl_damp=<f>` | `axis.sl_damp=0.002` | `[axis.sl_damp=0.002\|0.002]` | Soft-Lock wall damping (`0..0.2`) |
| **Axis** | `axis.slew=<f>` | `axis.slew=25.0` | `[axis.slew=25.0\|25.0]` | Torque slew-rate limit (`0` = off, `0..500 Nm/s`) |
| **Axis** | `axis.max_vel=<f>` | `axis.max_vel=1800` | `[axis.max_vel=1800\|1800.0]` | Overspeed runaway threshold (`360..3600 °/s`) |
| **Effects** | `fx.gain=<0..200>` | `fx.gain=188` | `[fx.gain=188\|188]` | Master FFB gain (%) |
| **Effects** | `fx.constant=<0..200>` | `fx.constant=186` | `[fx.constant=186\|186]` | Constant & Ramp effect multiplier (%) |
| **Effects** | `fx.spring=<0..200>` | `fx.spring=182` | `[fx.spring=182\|182]` | Spring effect multiplier (%) |
| **Effects** | `fx.damper=<0..200>` | `fx.damper=180` | `[fx.damper=180\|180]` | Damper & Inertia effect multiplier (%) |
| **Effects** | `fx.friction=<0..200>` | `fx.friction=100` | `[fx.friction=100\|100]` | Friction effect multiplier (%) |
| **Effects** | `fx.periodic=<0..200>` | `fx.periodic=100` | `[fx.periodic=100\|100]` | Periodic (Sine/Square/Triangle/Saw) gain (%) |
| **Effects** | `fx.idle_spring=<0..100>` | `fx.idle_spring=20` | `[fx.idle_spring=20\|20]` | Desktop centering spring when no FFB active (%) |
| **Effects** | `fx.base_damper=<0..100>` | `fx.base_damper=25` | `[fx.base_damper=25\|25]` | Always-on local STM32 viscous damper in `ACTIVE_FFB` (%, `180 °/s` ref, fast 80 Hz LPF) |
| **Effects** | `fx.base_friction=<0..50>` | `fx.base_friction=0` | `[fx.base_friction=0\|0]` | Always-on local micro-friction in `ACTIVE_FFB` (%, `±8 °/s` ramp) |
| **Effects** | `fx.smooth=<0..100>` | `fx.smooth=15` | `[fx.smooth=15\|15]` | 1st-order LPF smoothing on game `Constant`/`Ramp` effects (`0` = off) |
| **Effects** | `fx.anti_osc=<0..100>` | `fx.anti_osc=50` | `[fx.anti_osc=50\|50]` | Progressive speed braking + pendulum reversal suppression on fast 80 Hz channel |
| **Pedals** | `ped.<ch>.en=<0\|1>` | `ped.0.en=1` | `[ped.0.en=1\|1]` | Enable/disable pedal channel (`0=Thr, 1=Brk, 2=Clu`) |
| **Pedals** | `ped.<ch>.inv=<0\|1>` | `ped.1.inv=1` | `[ped.1.inv=1\|1]` | Invert pedal axis |
| **Pedals** | `ped.<ch>.min=<raw>` | `ped.0.min=180` | `[ped.0.min=180\|180]` | Set pedal min calibration (`ch`: 0=Thr, 1=Brk, 2=Clu) |
| **Pedals** | `ped.<ch>.max=<raw>` | `ped.0.max=3890` | `[ped.0.max=3890\|3890]` | Set pedal max calibration |
| **Pedals** | `ped.<ch>.cal_min!` | `ped.1.cal_min!` | `[ped.1.cal_min!\|210]` | Snapshot current live raw ADC as Min |
| **Pedals** | `ped.<ch>.cal_max!` | `ped.1.cal_max!` | `[ped.1.cal_max!\|3920]` | Snapshot current live raw ADC as Max |
| **Pedals** | `ped.<ch>.dz_lo=<0..45>` | `ped.0.dz_lo=2` | `[ped.0.dz_lo=2\|2]` | Low deadzone % (`dz_low` accepted as alias) |
| **Pedals** | `ped.<ch>.dz_hi=<0..45>` | `ped.0.dz_hi=2` | `[ped.0.dz_hi=2\|2]` | High deadzone % (`dz_high` accepted as alias) |
| **Pedals** | `ped.<ch>.gamma=<f>` | `ped.1.gamma=1.8` | `[ped.1.gamma=1.8\|1.80]` | Set brake response curve |

### 6.2 Live Telemetry Frame (for UI Live Gauges & Graphs)

Emitted at `sys.tele` rate (e.g., `30 Hz`) as a single compact line:

```text
#T,<state_id>,<deg>,<vel_dps>,<torque_nm>,<vbus>,<raw_p0>,<raw_p1>,<raw_p2>,<hid_p0>,<hid_p1>,<hid_p2>,<btn_hex>\n
```

---

## 7. Extension Contract: Adding Pedals & Buttons Later (Zero-Touch Core)

The HID Report Descriptor ALREADY declares 3× 16-bit pedal axes (`X`=Steering, `Y`=Throttle, `Z`=Brake, `Rx`=Clutch) and 32 buttons from Day 1 (reporting `0` while unconnected).

To add real pedals or buttons in the future, the developer/agent MUST ONLY:

1. Implement `IAnalogSource` (e.g., `Stm32AdcPedals` on `PC0..PC2` with `ADC1+DMA1_Ch1`, or `Hx711BrakeSource`) or `IButtonSource` (e.g., `GpioButtonSource` on `PD0..PD7` or `ShiftRegButtons` on `SPI2`).
2. Swap the stub reference in `WheelApp` constructor (`NullAnalogSource` -> `Stm32AdcPedals`; register extra `IButtonSource` in `ButtonAggregator`).
3. **DO NOT** modify `HidFfbBridge`, `usb_descriptors.c`, `EffectsCalculator`, `ODriveUartDriver`, or `CommandRouter` — calibration commands (`ped.0.cal_min!`), Flash persistence, HID reporting, and UI pedal bars work automatically.

---

## 8. Safety Rules (`SafetyFsm`)

1. **Boot Safe:** Always start in `BOOT` -> `WAIT_ODRIVE` with `c 0 0.0\n` and `AXIS_STATE_IDLE` (`1`).
2. **Explicit Arming:** Transition to `ACTIVE_FFB` (`CLOSED_LOOP_CONTROL = 8`) ONLY via short-press `PA0` or UI `sys.arm!` when `axis0.encoder.is_ready == 1` (automatically sets `zero_offset_turns` if not yet zeroed).
3. **Instant Disarm Triggers -> `FAULT`:**
   - USB Suspend or Unmount (`tud_suspend_cb` / `tud_umount_cb`).
   - ODrive UART silent `> 50 ms`.
   - `vbus_voltage` outside `18.0V..28.0V` (protects Mean Well RSP-320-24).
   - `axis0.error != 0`.
   - Runaway / Overspeed: `|vel_dps| > max_safe_vel_dps` (default `1800 °/s`) in `ACTIVE_FFB`.
   - External NC E-Stop open (`PD8` HIGH, active when `ENABLE_EXT_ESTOP == 1`).
4. **Watchdogs:** Both STM32 IWDG (`~250 ms`, kicked only when FFB tick advances) AND ODrive hardware watchdog (`0.15 s`) must be enabled. Send `u 0\n` periodically during `READY_IDLE` and `CALIBRATE` so ODrive's watchdog stays fed without commanding torque.
5. **Initial Torque Cap:** Ship with `MAX_TORQUE_NM = 0.5f` until direction sign and Soft-Lock restoring direction are physically verified.

---

## 9. Staged Implementation Milestones (For Antigravity CLI)

Work strictly **ONE** milestone per cycle. Every milestone touching `App/core/` MUST pass native host `ctest` before ARM compilation.

- **M0 — Build Skeleton & Host Test Harness:** CubeMX bare-metal project (no RTOS, no ST USB middleware) + TinyUSB (`OPT_OS_NONE`) compiles cleanly (`-Wall -Wextra`, `< 12 KB` RAM). Native `tests/` CMake target compiles and runs.
- **M1 — Pure Core + Host Unit Tests (`App/core/`):** Implement `RingBuffer`, `ODriveAscii`, `BiquadFilter`, `Axis`, `PedalProcessor`, `ButtonAggregator`, `SafetyFsm`, `PidEffectPool`, `EffectsCalculator`, `CommandRouter`. Full host unit test coverage.
- **M2 — USB Composite (CDC CommandRouter + Stub HID Joystick):** Implement `PA12` reset pulse, `usb_descriptors.c` (verifying PMA `<= 512 B`), `CdcUiBridge`, `FlashStorage`. Verify `sys.info?`, `sys.dump?`, `sys.save!`, and live `#T,...` stream in terminal.
- **M3 — ODrive UART DMA Driver (`ODriveUartDriver`):** Implement `USART1` DMA TX/RX + IDLE IRQ in main SRAM with request-response FIFO arbitration (`f 0`, `r vbus_voltage`, `r axis0.error`, `r axis0.encoder.is_ready`) and periodic `u 0\n` watchdog feed in `READY_IDLE`/`CALIBRATE`. Verify live angle/velocity/Vbus in `#T,...` telemetry and `FAULT` disarm on cable disconnect.
- **M4 — Full HID PID DirectInput Descriptors:** Implement `HidFfbBridge` (Create New Effect, Block Load, Pool Report, OUT effect handlers). Verify clean registration in Windows DirectInput / FFB Inspector.
- **M5 — Closed-Loop FFB & Safety Audit:** Connect full loop at `MAX_TORQUE_NM = 0.5f` on `115200` baud. Verify sign matching, Soft-Lock push-back direction, USB unplug disarm, overspeed protection, and `BiquadFilter` gear-chatter damping; once baseline passes, upgrade to `460800` baud / `500 Hz` FFB tick (validated).
- **M6 — Configurator UI (`ui/`):** Build Web Serial (or PySide6) UI against Section 6 protocol: Wheel angle gauge, live torque graph, FFB gain sliders, Axis range/LPF controls, Arm/Disarm/Calibrate/Zero/Save buttons, and Pedal calibration bars.
- **M7 — Hardware Expansion (Pedals & Buttons):** Implement `Stm32AdcPedals` (`PC0..PC2`) and `GpioButtonSource` / `ShiftRegButtons` per Section 7 and wire them into `WheelApp`.