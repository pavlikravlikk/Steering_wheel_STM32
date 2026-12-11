# hall_led: 3 Hall sensors -> 3 LEDs (pedal experiment)

A standalone bench experiment, **not part of the wheel firmware**. Three SS49E linear Hall
sensors are read by the ADC; each one drives the brightness of its own LED with PWM.
It is a starting point for the pedals. Bare registers (CMSIS only): no HAL, no CubeMX.

Board: **STM32F3Discovery** (STM32F303VC). Flashing it **replaces the wheel firmware**:
disconnect the ODrive / 24 V first, and reflash the wheel afterwards
(`docs/HARDWARE_BRINGUP.md`).

## Wiring

| Wire | STM32 pin | What |
| :--- | :--- | :--- |
| GND | `GND` | common ground |
| 3V | `3V` | sensor supply. **Not 5 V**: the output could then exceed 3 V on the ADC pin |
| S1 | **PA3** (ADC1_IN4) | sensor 1 OUT |
| S2 | **PA2** (ADC1_IN3) | sensor 2 OUT |
| S3 | **PC1** (ADC1_IN7) | sensor 3 OUT |
| L1 | **PD12** (TIM4_CH1) | LED 1 (follows sensor 1) |
| L2 | **PD13** (TIM4_CH2) | LED 2 |
| L3 | **PD14** (TIM4_CH3) | LED 3 |

- SS49E pins, branded face towards you, legs down: left = VCC, middle = GND, right = OUT.
  0.1–0.22 µF between VCC and GND next to each sensor.
- Each LED: pin -> **own** 150–220 Ω resistor -> anode (long leg); cathode -> GND.
  (500 Ω is too much for a blue LED on a 3 V pin.)
- These pins do not collide with the wheel firmware (PA1, PA9/PA10, PA11/PA12, PB6/PB7,
  PC6/PC7, PD0/PD1). PB6/PB7 stay reserved for the MCP23017 (buttons and paddles).

## Build, flash, watch

Needs `arm-none-eabi-gcc` and `openocd`; uses the CMSIS headers from
`../../steeringwheel_firmware/Drivers`. Cable: ST-LINK (CN1).

```bash
cd experiments/hall_led
make          # build hall_led.elf
make flash    # program the board
make watch    # live values in a loop (Ctrl+C to stop), same as ./live.sh
```

`make watch` prints, per sensor, the current voltage, its zero and the LED duty (0..1000):
```
S1: 1572 mV (zero 1570) duty    0 | S2: ...
```

## How it works

- At power-up / RESET each sensor's resting voltage is stored as **its own zero**
  (sensors differ: we saw 1570 vs 1770 mV). **Keep magnets away during start-up.**
- LED turns on at zero + 30 mV and is full at zero + 700 mV (`DEADBAND`, `SPAN` in
  `main.c`). The duty is squared so the brightness looks even to the eye.
- Only a voltage **rise** counts. If a sensor or its magnet is flipped, the voltage falls
  and the LED stays dark: turn the magnet/sensor around.
- ADC reference is assumed to be 3000 mV (`VDDA_MV`); measure the `3V` pin if values look off.
- Clock: internal 8 MHz HSI, PWM 1 kHz, 16 samples averaged per reading.

## Open

- The travel differs a lot between sensors (magnet pole, gap, alignment). Possible next
  steps: count deviation in both directions, per-sensor learned maximum.
- Not yet integrated into the wheel firmware (HID axes).
