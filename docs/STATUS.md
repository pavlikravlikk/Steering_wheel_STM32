# Status

## Current state (2026-11-18)

Numbers below are the values of the profile on this date; the profile (`config/hardware_profile.toml`) is always the truth.
Older, dated notes: `docs/archive/STATUS_HISTORY.md`.

### Works on the real hardware
- **HID gamepad:** X (steering) from the ODrive position over USART1, 900 deg lock-to-lock, `wheel.invert = true`, 2398.7 counts per turn (cpr 2400, gear pair 20:20 = 1:1). Played in a game on the Windows laptop (2026-11-16, BeamNG).
- **HID PID:** Linux (`hid-pidff`) accepts the descriptor (853 bytes), `evtest` lists the FF effects, `fftest` uploads effects.
- **FFB:** arm (B1 tap, tap, hold 3 s), spring pulls the housing to the centre, game forces felt in BeamNG; watchdog works in IDLE; pulling PA9/PA10 ends in IDLE + FAULT; B1 disarms.
- **Verification:** 176 C tests, 101 Python tests, 20 mutation tests (counts of 2026-11-19; `make status` refreshes the generated block), `bash tools/check_all.sh` (6 firmware configurations).

### Current feel and limits (profile, owner decisions step by step)
| value | now | note |
|---|---|---|
| `ffb.max_amps` | 5.0 A (about 2.5 Nm) | code ceiling `FFB_HARD_CAP_AMPS` is 6 A (raised 1 -> 3 -> 6 on 2026-11-18); steps were 0.3, 0.5, 0.8, 1.0, 3.0, 6.0, then back to 4.0 after the supply rose 24 -> 28 V (regeneration) against the 6 A wall; needs `odrive.current_lim` 6 A. **Wheel must stay dismounted at this value** |
| `ffb.host_gain` | 1.0 (off) | game force x gain, then clamped; 5.0 until 2026-11-18, removed after the wheel swung between the end stops |
| `ffb.spring_only_without_host` / `stop_start_deg` / `stop_full_deg` / `stop_amps` | true / 360 / 540 / 5 A | while the GAME plays effects our centring spring is OFF (a standing car does not pull the wheel to the centre; the game's self-aligning force does it with the speed) and a soft stop builds up from 1 turn to 1.5 turns instead. Without a game the spring below works |
| `ffb.spring_amps_90` ... `spring_amps_540` | 0.6, 1.2, 1.8, 2.4, 3.4, 5.0 A (used when no game plays) | the centring force is a CURVE (A at 90, 180, 270, 360, 450, 540 deg from the centre, linear between, held beyond): stiff in the middle and still rising up to 1.5 turns. `spring_kp_amps_per_turn` (3.0) is used only if all six are 0 |
| `ffb.damper_amps_per_turn_s` / `friction_amps` | 0.3 / 0.04 A | more damping and a little friction against the hunting of the wheel on a straight road (gravel and viscous effects, which add damping, were fine) |
| `ffb.slew_amps_per_s` | 80 | the current changes by at most 0.4 A per cycle (100 at first, 40 for a while: impacts were too soft) |
| `ffb.constant_max_amps` | 2.0 A | the STRENGTH OF AN IMPACT: the game's constant force / ramp (crash, skid, self-aligning) alone is limited to this (it was all of max_amps = 5 A, which threw the wheel almost two turns). Gravel and the spring/wall are not limited by it |
| `ffb.constant_texture_hz` / `_gain` / `_deadband_amps` / `_max_amps` | 20 Hz / 3 / 0.08 A / 1.0 A | gravel that the game carries as a fast wobble of the constant force: the part above 20 Hz (second-order high-pass) is boosted x3 and limited to 1 A; the mid band 4-15 Hz (the restless corrections) stays mostly removed |
| `ffb.constant_deadband_amps` | 0.4 A | the game's small restless constant-force corrections below this are ignored (jerking on a straight road), above it the rest is rescaled |
| `ffb.constant_filter_hz` | 4 | low-pass on the game's constant force / ramp only (the game changes it in steps; each step was a jerk). Gravel and the conditions are not filtered |
| `ffb.vel_filter_hz` | 12 | low-pass on the wheel speed used by damper / friction / wall damping (less jerk from the noisy speed) |
| `ffb.invert_game_direction` | true | MIRRORS the direction of the game's constant force / ramp / periodic effects (not spring/damper/friction/inertia). Set because the wheel wove on a straight road and pushed the wrong way; open until confirmed with a game: turn right at speed and let go, the wheel must come back to the centre |
| `ffb.gain_periodic` / `gain_constant` / `gain_condition` | 8 / 1.2 / 1 | gain per kind of GAME effect: texture (gravel, rumble) x5, constant force and impacts x2, spring/damper/friction of the game x1 (closed loop, keep low); `host_gain` 1.0 stays as an overall multiplier |
| `ffb.periodic_max_amps` | 2.2 A | the texture part alone is limited to this, so a strong rumble cannot drown the main force |
| `ffb.endstop_width_deg` / `endstop_amps` | 60 deg / 1 A | only an EXTRA wall beyond the end of the range (the spring curve already reaches 5 A at 540 deg) |
| `ffb.regen_power_limit_w` | 20 W | braking power limit: the current that OPPOSES the wheel's motion is limited so that kt x A x 2 pi x speed stays below this (a held wall keeps full force, a fast hit is cushioned); keeps the supply from rising |
| `ffb.vbus_derate_start_v` / `_end_v` | 25.0 V / 26.5 V | regeneration guard: the force fades out linearly as the supply rises, instead of the VBUS_RANGE fault at 28 V (flag `vbus_derating` in the status report) |
| `odrive.vel_limit` / `vel_gain` | 4 turns/s / 0.8 (0.25 up to 1 A, 0.4 at 3 A) | `vel_limit * vel_gain >= max_amps * torque_constant` is enforced by `gen_config.py` |
| `ffb.overspeed_turns_s` | 5 | firmware backup of the ODrive overspeed error (a game crash tripped it at 2.4 turns/s with the old limit 2) |

### Not done / open
- **Before the steering wheel is mounted (F8):** mechanical rotation stop, hardware e-stop on the 24 V side, DC fuse, heat sink on the brake resistor, go back from the B1-only arm gesture to B1 + both paddles. Not tested on hardware: OVERSPEED fault.
- **FFB:** direction of game constant forces: `ffb.invert_game_direction` is now true (owner report, not yet confirmed in a game to fix it). Gains per effect type exist (`gain_periodic/constant/condition`, `constant_*` for impacts and the texture carried by the constant force). The ODrive calibration is repeated at every 24 V power-up: by hand in odrivetool, 6 A with `current_lim` 7 A (5 A / 6 A of 2026-11-17 failed twice on 2026-11-18; the 6 A / 7 A calibration passed again on 2026-11-19 and the precheck passed). `tools/session_start.py` is written and tested with a fake ODrive; its calibration branch has not been run on the real one. The profile is never `--save`d.
- **HID:** pedals (Y/Z are 0), MCP23017 button board not connected, button mapping, I2C bus recovery, persistent settings not wired in.
- **Repository:** branch `wip-local` is in sync with `origin/wip-local` (checked 2026-11-19).

## Generated status
<!-- BEGIN GENERATED: tools/project_status.py -->
_Generated by `make status`; do not edit by hand._

### Profile entries still TBD (3)

| entry | value | how to measure |
|---|---|---|
| `mcp23017.active_low` | `True` | Buttons switch the input to GND with internal pull-ups. Documentation only (the firmware assumes active-low). |
| `mcp23017.address_7bit` | `32` | A0..A2 tied to GND -> 0x20. Check with the wiring. |
| `pins.i2c` | `PB6 = I2C1_SCL, PB7 = I2C1_SDA (MCP23017)` | Check wiring. |

### Bring-up steps and what blocks them

| step | blocked by (TBD) | hardware needed |
|---|---|---|
| H0 host checks (tools/check_all.sh) | - | - |
| H1 HID path, simulation build | - | STM32F3Discovery on USB USER |
| H2 ODrive doctor (read-only dump) | - | ODrive on 24 V + USB |
| H3 UART wiring + position stream | - | UART wires |
| H4 encoder counts per turn (gears off) | - | - |
| H5 gear ratio / cpr (gears meshed) | - | gear pair meshed |
| H6 gentle ODrive profile (odrive_setup.py) | - | - |
| H7 motor + encoder offset calibration | - | gear pair meshed |
| H8 steering direction / lock-to-lock | - | - |
| H9 MCP23017 buttons | `mcp23017.address_7bit`, `pins.i2c` | MCP23017 board |
| F1+ force feedback bring-up (docs/FFB_SAFETY.md) | - | hardware e-stop, wheel dismounted for F1 |

### `TODO(TBD)` markers in code (8)

- `steeringwheel_firmware/Core/Src/settings_flash_stm32.c:11` * (TODO(TBD) when enabling).
- `steeringwheel_firmware/Core/Inc/wheel_config.h:56` * Used by the ENCODER and ODRIVE sources. TODO(TBD): confirm 540. */
- `steeringwheel_firmware/Core/Inc/wheel_config.h:141` * TODO(TBD): measure (tools/measure_counts.py). Fallback 1.0 = direct drive. */
- `steeringwheel_firmware/Core/Inc/wheel_config.h:153` /* TODO(TBD): 1 = swap the steering direction of the ODrive source. */
- `steeringwheel_firmware/Core/Inc/ffb/ffb_config.h:49` * while IDLE (docs/HARDWARE_BRINGUP.md step F3). TODO(TBD): decide on bench. */
- `steeringwheel_firmware/Core/Inc/ffb/ffb_config.h:66` /* 1 = flip the sign of game forces (HID PID). TODO(TBD): set with fftest. */
- `tools/gen_config.py:715` every power-up (TODO(TBD): confirm on the bench).
- `tools/odrive_enums.py:13` hint and confirm with odrivetool's dump_errors(odrv0) (TODO(TBD)).

### Tests

- host C tests: **PASS** - 176 tests, 0 failed (0 failed checks)
- host Python tests: **PASS** - Ran 101 tests in 1.155s, OK

### Last commits

```
de1b575 ffb: gravel carried by the constant force comes back - texture path above 20 Hz (2nd-order high-pass, gain 3, cap 1 A); the slow part (impacts, the push of the car) and the mid band (the corrections that jerked) unchanged
af4a344 ffb: dead band for the game's constant force (constant_deadband_amps 0.4), constant_filter_hz 6 -> 4 - restless small corrections of the game jerked the wheel on a straight road
7ae495d ffb: ffb.constant_max_amps 2.0 A - the strength of an impact (the game's constant force / ramp alone is limited), instead of the whole 5 A that threw the wheel almost two turns
d632783 ffb: low-pass on the game's constant force / ramp (constant_filter_hz 6), gain_constant 1.2 - the wheel was jerked, not pushed, when turning
1fbe234 ffb: no centring at a standstill while the game plays (ffb.spring_only_without_host, soft stop 360-540 deg instead), lighter 0-1 turn (damper 0.3, friction 0.04), stronger gravel (8 / 2.2 A), smoother (speed filter 12 Hz)
f77ade7 ffb: back to a standard 5 A set-up - lighter centre (spring 0.6 1.2 1.8 2.4 3.4 5.0 A), damper 0.5, friction 0.05, slew 80, gain_constant 1.5
d859ac7 ffb: ffb.invert_game_direction (true) - mirrors the direction of constant/ramp/periodic game effects, never the conditions
d12ca1f ffb: much smoother - low-pass on the wheel speed for damper/friction (vel_filter_hz 15), slew 100 -> 40 A/s, softer centre of the spring curve (0.8 1.5 2.3 3.1 4.0 5.0 A)
5ab447c ffb: more damping against the hunting on a straight road (damper 1.0 -> 1.6, friction 0.03 -> 0.12 A); texture and constant gains back to 5 / 2 / cap 1.5 A
166639c ffb: calmer game effects (gain_periodic 5 -> 2, periodic_max_amps 1.5 -> 0.6 A, gain_constant 2 -> 1.5) after the wheel jerked on a straight road
6d58f8f ffb: centring force from a curve (spring_amps_90..540: 1.0 1.8 2.5 3.2 4.0 5.0 A), damper 1.0, end-stop wall only an extra (1 A)
d31ac10 ffb: regeneration power limiter (ffb.regen_power_limit_w 20 W), max_amps 4 -> 5 A and end-stop 5 A
```
<!-- END GENERATED: tools/project_status.py -->
