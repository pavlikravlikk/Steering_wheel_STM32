# Hardware & System Architecture Specification — DIY FFB Steering Wheel

## 1. System Overview
This project is firmware for a Direct Drive Force Feedback (FFB) sim-racing steering wheel.
- **Host PC Interface:** USB Full-Speed HID PID (Physical Interface Device / DirectInput FFB) via STM32F3DISCOVERY User USB port.
- **Control Architecture:** Master-Slave. STM32F303VCT6 acts as the USB HID PID controller and FFB math engine; MKS ODrive Mini v1.0 acts as the low-level FOC (Field-Oriented Control) torque actuator and encoder reader.
- **Communication Link:** UART ASCII Protocol between STM32 USART1 and ODrive GPIO1/GPIO2.

---

## 2. Bill of Materials & Exact Component Specifications

### 2.1 Main Microcontroller: STM32F3DISCOVERY
- **MCU:** STM32F303VCT6 (ARM Cortex-M4 with FPU, 72 MHz, 256 KB Flash, 48 KB RAM: 40 KB SRAM + 8 KB CCM).
- **USB Ports:**
  - `USB ST-LINK` (Mini-USB): Flashing & SWD debugging only.
  - `USB USER` (Micro-USB): Connected to `PA11` (USB_DM) and `PA12` (USB_DP). **Used for USB HID PID steering wheel device.**
- **On-board I/O useful for firmware:**
  - User Button `B1` (`PA0`, active HIGH): Use for software wheel centering / calibration trigger / E-Stop toggle.
  - 8 User LEDs (`PE8`–`PE15`): Use for system state indication (Idle, Calibrating, Active FFB, Fault/E-Stop, UART Error).

### 2.2 Motor Controller: MKS ODrive Mini v1.0 (XDrive Mini)
- **Architecture:** Single-axis ODrive v3.6 hardware clone (STM32F405 + DRV8301 gate driver).
- **Firmware:** Legacy ODrive v3.6 firmware (typically v0.5.1). **WARNING:** Never attempt to run standard `odrivetool dfu` upgrades; board uses custom pin mappings.
- **Axis Index:** `axis0` (single physical axis).
- **Control Mode for FFB:** `CONTROL_MODE_TORQUE_CONTROL` (mode 1), `INPUT_MODE_PASSTHROUGH` (mode 1).
- **UART Interface:** `GPIO1` (ODrive TX) and `GPIO2` (ODrive RX), 3.3V logic, ASCII protocol.

### 2.3 Motor: Hoverboard BLDC Hub Motor (`HZ54V1607180094`)
- **Type:** 3-phase Brushless DC (BLDC) outrunner hub motor (standard 6.5" hoverboard class, ~36V nominal, 250–350W).
- **Pole Pairs:** `15` (`motor.config.pole_pairs = 15`).
- **Connection:** 3 phase wires (U, V, W) directly to ODrive motor terminals. Hall sensors are NOT used.

### 2.4 Rotary Encoder: `LPD3806-600BM-G5-24C`
- **Type:** Optical incremental quadrature encoder (AB two-phase, **NO Z-index channel**).
- **Resolution:** `600 PPR` (Pulses Per Revolution) -> **`2400 CPR`** (Counts Per Revolution in 4x quadrature mode).
- **Electrical:** Supply 5–24V DC, **NPN Open-Collector output**, max response frequency 20 kHz, max speed 5000 RPM.
- **Connection:** Connected directly to ODrive encoder port (4 wires: VCC, GND, A, B; Z not connected). **STM32 does NOT read the encoder directly**; STM32 reads position and velocity from ODrive over UART.
- **Mechanical Coupling:** Coupled to the motor shaft via two identical **20-tooth spur gears (1:1 ratio)**.
  - 1 motor revolution = 1 encoder revolution = 2400 CPR (`1.0` turn in ODrive units).
  - Note: Gear meshing inverts physical rotation direction between motor and encoder (handled by ODrive calibration; final steering axis sign can be inverted in STM32 config).

### 2.5 Power Supply & Braking
- **PSU:** Mean Well `RSP-320-24` (24V DC, 13.4A max, 321.6W, Active PFC).
  - Overload protection: 105–135% (Hiccup mode).
  - Over-Voltage Protection (OVP): 27.6–32.4V (latches OFF until AC power cycle).
- **Brake Resistor:** `50W 2.0 Ω` wirewound resistor connected to ODrive AUX/BRAKE terminals.
  - **CRITICAL:** Must be enabled in ODrive config (`brake_resistance = 2.0`) to absorb regenerative energy and prevent PSU OVP shutdown.
  - Bus current limit on ODrive must respect PSU limits (e.g., `dc_max_positive_current <= 12.0 A`).

---

## 3. Exact Wiring & Pinout

| STM32F3DISCOVERY Pin | Function | Connected To | Notes |
| :--- | :--- | :--- | :--- |
| `PA9` | `USART1_TX` | ODrive `GPIO2` (UART RX) | 3.3V logic, ASCII protocol |
| `PA10` | `USART1_RX` | ODrive `GPIO1` (UART TX) | 3.3V logic, ASCII protocol |
| `GND` | Ground | ODrive `GND` | Common logic reference |
| `PA11` / `PA12` | `USB_DM` / `USB_DP` | PC via `USB USER` (Micro-USB) | USB Full-Speed HID PID |
| `PA0` | `GPIO_Input` (B1) | On-board Blue Button | Center wheel / Start-Stop |
| `PE8`..`PE15` | `GPIO_Output` | On-board LEDs | Status & Fault indicators |
| `PD8` | `GPIO_Input` (Pull-Up) | External NC E-Stop (Optional) | Reserved (`ENABLE_EXT_ESTOP = 0` by default until wired) |

**ODrive Connections:**
- Power Input: Mean Well `RSP-320-24` (24V DC).
- Brake Terminals: `50W 2Ω` resistor.
- Motor Phase Terminals: 3 phase wires from `HZ54V1607180094`.
- Encoder Header: 4 wires (VCC, GND, A, B) from `LPD3806-600BM-G5-24C` (no Z).

---

## 4. ODrive UART ASCII Protocol Reference (for STM32 Driver)

All commands are newline-terminated (`\n`). Default baud rate: `460800` (legacy fallback: `115200` at `<= 250 Hz`). Note: on legacy MKS ODrive Mini v1.0 (`v0.5.1`), `odrv0.save_configuration()` may require an explicit `odrv0.reboot()` for a new `uart_baudrate` to take effect.

- **Request Position & Velocity Feedback:**
  - TX: `f 0\n`
  - RX: `<pos_turns> <vel_turns_per_sec>\n` (two floats separated by space, e.g., `0.1254 -0.0421\n`)
- **Command Torque (sets torque and feeds ODrive watchdog):**
  - TX: `c 0 <torque_nm>\n` (e.g., `c 0 -0.450\n`)
- **Feed ODrive Watchdog (without commanding torque):**
  - TX: `u 0\n` (used periodically in `READY_IDLE` and `CALIBRATE` states)
- **Set Axis State:**
  - TX: `w axis0.requested_state <state_id>\n`
    - `1` = `AXIS_STATE_IDLE` (motor free/disabled — use for E-Stop & safe boot)
    - `7` = `AXIS_STATE_ENCODER_OFFSET_CALIBRATION` (required after power-up since no Z-index)
    - `8` = `AXIS_STATE_CLOSED_LOOP_CONTROL` (active torque control)
- **Read Bus Voltage (health check):**
  - TX: `r vbus_voltage\n` -> RX: `<float>\n` (expected ~`24.0`)
- **Read Encoder Readiness:**
  - TX: `r axis0.encoder.is_ready\n` -> RX: `0\n` or `1\n` (must be `1` before entering `CLOSED_LOOP_CONTROL`)
- **Read Errors / Clear Errors:**
  - TX: `r axis0.error\n` (note: legacy MKS ODrive v0.5.1 replies with a trailing `'d'`, e.g., `0d\r\n` or `256d\r\n`)
  - TX: `sc\n` (newer ODrive) or `w axis0.error 0\n`, `w axis0.motor.error 0\n`, `w axis0.encoder.error 0\n`, `w axis0.controller.error 0\n` (required on legacy MKS ODrive v0.5.1 firmware, where `sc\n` is a no-op)

---

## 5. Firmware Architecture Constraints & Design Rules for Agent

### 5.1 Directory Isolation (CubeMX Safe)
- Do NOT put application logic inside `Core/Src/main.c` beyond calling `App_Init()` and `App_Loop()` inside `/* USER CODE BEGIN */` blocks.
- Place all custom C++17 firmware modules inside `App/` following the canonical layout in `ARCHITECTURE.md` Section 3 (`App/config/`, `App/interfaces/`, `App/core/`, `App/drivers/`, `App/usb/`, `App/WheelApp.*`).

### 5.2 Real-Time & UART Timing Rules
- **NEVER use blocking `HAL_UART_Transmit` / `HAL_UART_Receive` inside an interrupt (ISR).**
- **Realistic UART Control Loop Rate:** Default is **`460800` baud with a `500 Hz` (`2 ms`)** FFB control tick (`c 0` + `f 0` or interleaved health-poll ASCII round-trip takes ~0.9–1.4 ms, leaving 0.6–1.1 ms margin without RX/TX collisions; legacy `115200` baud uses `250 Hz` / `4 ms`).
- **USB HID Polling Rate:** 1000 Hz (1 ms interval) for HID IN/OUT endpoints; use latest cached encoder position from ODrive.

### 5.3 Mandatory Safety Requirements
1. **Safe Startup:** On STM32 boot, immediately send `c 0 0.0\n` and `w axis0.requested_state 1\n` (IDLE). Never enter `CLOSED_LOOP_CONTROL` automatically without explicit state transition and `axis0.encoder.is_ready == 1`.
2. **Soft Torque Clamp:** Clamp output torque strictly in `App/config/app_config.h` (start testing with `MAX_TORQUE_NM_DEFAULT = 0.5f` before increasing).
3. **USB Suspend / Disconnect:** If USB disconnects or suspends, immediately send `c 0 0.0\n` and transition ODrive to `IDLE`.
4. **UART Comm Loss:** If no valid `f 0` response is received within `50 ms`, enter `FAULT` state, blink fault LED, and stop sending non-zero torque.
5. **ODrive Watchdog:** Rely on ODrive's hardware watchdog (`enable_watchdog = True`, timeout ~`0.1s`–`0.2s`) so if STM32 hangs, ODrive automatically disarms the motor; feed it via `u 0\n` during `READY_IDLE` and `CALIBRATE`.
6. **Software Zeroing:** Because the encoder has no Z-index, store `zero_offset_turns` in RAM; pressing Blue Button `B1` (`PA0`) sets current ODrive `pos_turns` as the 0° steering center.
7. **Soft-Lock Endstops:** Implement a smooth spring + damper wall beyond `±(STEERING_RANGE_DEG / 2)` (e.g., ±450° = ±1.25 turns) to prevent twisting cables or over-rotating.
8. **Runaway / Overspeed & E-Stop:** Enter `FAULT` immediately if `|vel_dps| > max_safe_vel_dps` during active FFB or if external NC E-Stop (`PD8`, when `ENABLE_EXT_ESTOP == 1`) opens.
9. **Flash Erase Guard:** Forbid Flash erase/write (`sys.save!`) while `ACTIVE_FFB` or `CALIBRATE` is active to prevent single-bank Flash stalls from interrupting FFB/USB/UART.