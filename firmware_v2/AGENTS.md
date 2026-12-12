# AGENTS.md — DIY FFB Steering Wheel (STM32F3 + ODrive + TinyUSB)

## 1. Source of Truth (Read First)

Before designing, modifying, or debugging any file, ALWAYS read:

1. `docs/HARDWARE_SPEC.md` — exact MCU, wiring, ODrive ASCII protocol, PSU & encoder limits.
2. `ARCHITECTURE.md` — bare-metal C++17 module boundaries, pin reservations, USB PMA/RAM budgets, `CommandRouter` UI protocol, and milestones `M0–M7`.

## 2. Target & Stack Summary

- **MCU:** `STM32F303VCT6` (`STM32F3DISCOVERY`, Cortex-M4F @ 72 MHz, 256 KB Flash, 40 KB SRAM + 8 KB CCM RAM, 512 B USB PMA).
- **Actuator:** `MKS ODrive Mini v1.0` (`axis0`) over `USART1` (`PA9`/`PA10`) ASCII protocol.
- **Runtime:** Bare-metal multi-rate superloop (NO RTOS) + **TinyUSB** (`CFG_TUSB_OS = OPT_OS_NONE`, Composite **HID PID + CDC ACM**).
- **Language:** C++17 (`-fno-exceptions -fno-rtti`) in `App/`, C11 in CubeMX/HAL/TinyUSB glue.

## 3. Build, Test & Verification Commands

*(Adjust paths if your CMake presets differ)*

- **Host unit tests (`App/core/`):**
  ```bash
  cmake -B build-host -S tests && cmake --build build-host && ctest --test-dir build-host --output-on-failure
  ```
- **ARM firmware build:**
  ```bash
  cmake --build build
  ```
- **Memory budget check (run after every firmware build):**
  ```bash
  arm-none-eabi-size build/*.elf
  ```
- **Mandatory Verification Rule:**
  - Whenever modifying anything in `App/core/` or `App/interfaces/`, run host `ctest` FIRST and ensure 100% pass before compiling for ARM.
  - After every firmware edit, compile with `-Wall -Wextra`, fix all warnings/errors, and verify `.data + .bss` in main SRAM stays `< 12 KB` (hard ceiling: `20 KB`).

## 4. Hard Engineering Boundaries (NEVER Violate)

1. **CubeMX Isolation:** NEVER put application logic in `Core/` or `Drivers/`. The ONLY allowed edits in `Core/Src/main.c` are calling `App_Init()` and `App_Loop()` inside `/* USER CODE BEGIN ... */` blocks. CubeMX `USB_DEVICE` middleware must stay disabled.
2. **Pure Core Portability:** Files in `App/core/` and `App/interfaces/` MUST NEVER `#include "stm32f3xx_hal.h"` or `"tusb.h"`. Keep them 100% host-compilable.
3. **Zero Heap / Zero Blocking:**
   - NEVER use `new`, `delete`, `malloc`, `free`, `std::vector`, `std::string`, or `sscanf` in firmware code. Use static allocation and fixed-size buffers only.
   - NEVER call `HAL_Delay()`, blocking `HAL_UART_Transmit()`, or `HAL_UART_Receive()` inside ISRs or the FFB loop.
4. **STM32F303 Silicon Limits:**
   - **NO DMA in CCM RAM:** NEVER place `USART1` DMA, `ADC1` DMA, or TinyUSB buffers in `.ccmram` (`0x10000000` has no DMA bus access).
   - **USB PMA <= 512 B:** Keep all USB endpoints single-buffered (`464 / 512 B` used). Do NOT add extra USB interfaces or endpoints.
   - **Pin Safety:** Never assign reserved on-board sensor pins (`PA5/6/7`, `PE3`, `PB6/7`, `PE2/4/5`). Respect future pin reservations (`PC0..PC2` pedals, `PD0..PD7` / `SPI2` buttons).
5. **Safety Non-Negotiables:**
   - Never bypass `MAX_TORQUE_NM` clamping (`0.5f` default until physical sign & Soft-Lock verification).
   - Never remove `SafetyFsm` disarm triggers (USB suspend/unmount, UART timeout `> 50 ms`, `vbus` outside `18–28V`, `axis0.error != 0`).
   - Kick IWDG ONLY when the FFB tick counter has advanced.

## 5. Extensibility & UI Protocol Rules

- **Zero-Touch HID:** `App/usb/usb_descriptors.c` declares 1 steering axis + 3 pedal axes + 32 buttons from Day 1. When adding pedals or buttons later, implement ONLY `IAnalogSource` or `IButtonSource` and wire them in `WheelApp` — do NOT touch USB HID descriptors, `HidFfbBridge`, or `EffectsCalculator`.
- **UI + Firmware Sync:** Section 6 of `ARCHITECTURE.md` is the strict contract between `App/core/CommandRouter` and `ui/`. Keep bracketed responses `[cmd|val]\n` and `#T,...\n` telemetry framing intact. Whenever you add a tunable field to `PersistedConfig`, update `CommandRouter`, `sys.dump?`, and the corresponding control in `ui/` in the same task.

## 6. Coding Style

- Use fixed-width integer types (`uint8_t`, `int16_t`, `uint32_t`).
- Always use single-precision `float` with `f` suffix (`0.5f`, `1.25f`) to utilize Cortex-M4F hardware FPU (avoid `double`).
- Keep ISRs $O(1)$: only set `volatile` flags or push to lock-free `RingBuffer<T, N>`.

## 7. Workflow & Milestone Gate

- **One Milestone at a Time:** Follow `ARCHITECTURE.md` Section 9 (`M0 -> M7`) strictly in order. Do NOT jump ahead to HID PID descriptors (`M4`) or UI (`M6`) before earlier milestones build and pass tests.
- **Plan First:** Before creating a new module or editing USB descriptors / Flash layout, present a short plan and wait for confirmation.
- **Atomic Changes:** Keep edits scoped to one module or milestone sub-task so diffs are easy to review and commit.