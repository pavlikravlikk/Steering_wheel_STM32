export const STM32_VID = 0x1209;
export const STM32_PID = 0xffb0;
export const DEFAULT_BAUD = 115200;

export const SYSTEM_STATES = [
  'BOOT',
  'WAIT_ODRIVE',
  'CALIBRATE',
  'READY_IDLE',
  'ACTIVE_FFB',
  'FAULT',
] as const;

export type SystemStateName = (typeof SYSTEM_STATES)[number] | 'OFFLINE';

export const PEDAL_CHANNELS = [
  { id: 0, key: 'throttle', label: 'Throttle', color: '#10B981' },
  { id: 1, key: 'brake', label: 'Brake', color: '#EF4444' },
  { id: 2, key: 'clutch', label: 'Clutch', color: '#00D2FF' },
] as const;

export type ParamType = 'int' | 'float' | 'bool';
export type ParamSection = 'steering' | 'effects' | 'pedals';

export interface ParamSpec {
  type: ParamType;
  min: number;
  uiMin?: number;
  max: number;
  step: number;
  decimals?: number;
  default: number;
  unit: string;
  label: string;
  tooltip: string;
  section: ParamSection;
}

const BASE_SCHEMA: Record<string, ParamSpec> = {
  'axis.range': {
    type: 'int',
    min: 180,
    max: 1080,
    step: 10,
    default: 900,
    unit: '°',
    label: 'Steering Range',
    tooltip: 'Total lock-to-lock steering angle (180–1080°). Soft-Lock engages beyond ±(range / 2).',
    section: 'steering',
  },
  'axis.invert': {
    type: 'bool',
    min: 0,
    max: 1,
    step: 1,
    default: 0,
    unit: '',
    label: 'Invert Steering Axis',
    tooltip: 'Reverses both HID steering angle direction and motor torque direction (use if 1:1 gears flip sign).',
    section: 'steering',
  },
  'axis.invert_ffb': {
    type: 'bool',
    min: 0,
    max: 1,
    step: 1,
    default: 0,
    unit: '',
    label: 'Invert Game FFB Only',
    tooltip: 'Flips only directional HID FFB effects (Constant/Ramp/Periodic/Spring) while keeping steering X, Soft-Lock, Idle Spring, and Base Damper intact.',
    section: 'steering',
  },
  'axis.max_nm': {
    type: 'float',
    min: 0.0,
    uiMin: 0.2,
    max: 3.0,
    step: 0.05,
    decimals: 2,
    default: 0.5,
    unit: 'Nm',
    label: 'Max Torque Limit',
    tooltip: 'Hard safety torque clamp sent to ODrive (0.00–3.00 Nm). Keep at 0.50 Nm for initial sign verification; PSU safe ceiling is 3.00 Nm.',
    section: 'steering',
  },
  'axis.lpf': {
    type: 'float',
    min: 5.0,
    max: 120.0,
    step: 1.0,
    decimals: 1,
    default: 40.0,
    unit: 'Hz',
    label: 'Velocity Biquad LPF',
    tooltip: '2nd-order Butterworth LPF cutoff (5–120 Hz) on encoder velocity to suppress 20T spur gear chatter.',
    section: 'steering',
  },
  'axis.sl_stiff': {
    type: 'float',
    min: 0.0,
    max: 2.0,
    step: 0.005,
    decimals: 3,
    default: 0.05,
    unit: 'Nm/°',
    label: 'Soft-Lock Stiffness',
    tooltip: 'Restoring spring stiffness of the virtual endstop wall beyond ±(range / 2). Applied after master gain.',
    section: 'steering',
  },
  'axis.sl_damp': {
    type: 'float',
    min: 0.0,
    max: 0.2,
    step: 0.001,
    decimals: 3,
    default: 0.002,
    unit: 'Nm·s/°',
    label: 'Soft-Lock Damping',
    tooltip: 'Damping at the virtual endstop wall to prevent bounce when hitting full lock.',
    section: 'steering',
  },
  'axis.slew': {
    type: 'float',
    min: 0.0,
    max: 500.0,
    step: 5.0,
    decimals: 1,
    default: 0.0,
    unit: 'Nm/s',
    label: 'Torque Slew Rate',
    tooltip: 'Limits maximum torque ramp speed (0 = disabled, up to 500 Nm/s). Disarm/Fault bypasses slew and drops to 0 immediately.',
    section: 'steering',
  },
  'axis.max_vel': {
    type: 'float',
    min: 360.0,
    max: 3600.0,
    step: 60.0,
    decimals: 1,
    default: 1800.0,
    unit: '°/s',
    label: 'Runaway Max Velocity',
    tooltip: 'SafetyFsm overspeed trip threshold (360–3600 °/s). Immediately disarms into FAULT if exceeded in ACTIVE_FFB.',
    section: 'steering',
  },

  'fx.gain': {
    type: 'int',
    min: 0,
    max: 200,
    step: 1,
    default: 188,
    unit: '%',
    label: 'Master FFB Gain',
    tooltip: 'Overall multiplier applied to DirectInput HID FFB effects (0–200%). Does not attenuate Soft-Lock.',
    section: 'effects',
  },
  'fx.constant': {
    type: 'int',
    min: 0,
    max: 200,
    step: 1,
    default: 186,
    unit: '%',
    label: 'Constant & Ramp',
    tooltip: 'Gain for DirectInput Constant Force and Ramp effects — primary tire load and cornering weight.',
    section: 'effects',
  },
  'fx.periodic': {
    type: 'int',
    min: 0,
    max: 200,
    step: 1,
    default: 100,
    unit: '%',
    label: 'Periodic Effects',
    tooltip: 'Gain for Sine, Square, Triangle, and Sawtooth oscillations (kerbs, gravel, engine vibration).',
    section: 'effects',
  },
  'fx.spring': {
    type: 'int',
    min: 0,
    max: 200,
    step: 1,
    default: 182,
    unit: '%',
    label: 'Spring Effect',
    tooltip: 'Gain for game-commanded dynamic centering spring forces.',
    section: 'effects',
  },
  'fx.damper': {
    type: 'int',
    min: 0,
    max: 200,
    step: 1,
    default: 180,
    unit: '%',
    label: 'Damper & Inertia',
    tooltip: 'Gain for game-commanded velocity damping and rotational inertia (clamped separately from active forces).',
    section: 'effects',
  },
  'fx.friction': {
    type: 'int',
    min: 0,
    max: 200,
    step: 1,
    default: 100,
    unit: '%',
    label: 'Friction Effect',
    tooltip: 'Gain for game-commanded Coulomb friction with smooth ±8 °/s ramp near zero speed.',
    section: 'effects',
  },
  'fx.idle_spring': {
    type: 'int',
    min: 0,
    max: 100,
    step: 1,
    default: 0,
    unit: '%',
    label: 'Desktop Idle Spring',
    tooltip: 'Local centering spring active on desktop when no DirectInput FFB effects are playing (0–100%).',
    section: 'effects',
  },
  'fx.base_damper': {
    type: 'int',
    min: 0,
    max: 100,
    step: 1,
    default: 25,
    unit: '%',
    label: 'Always-On Base Damper',
    tooltip: 'Local STM32 viscous damper always active in ACTIVE_FFB using fast 80 Hz velocity channel (180 °/s reference).',
    section: 'effects',
  },
  'fx.base_friction': {
    type: 'int',
    min: 0,
    max: 50,
    step: 1,
    default: 0,
    unit: '%',
    label: 'Always-On Base Friction',
    tooltip: 'Local STM32 micro-friction always active in ACTIVE_FFB with smooth ±8 °/s ramp (0–50%) for mechanical weight.',
    section: 'effects',
  },
  'fx.smooth': {
    type: 'int',
    min: 0,
    max: 100,
    step: 1,
    default: 0,
    unit: '%',
    label: 'Game FFB Smoothing',
    tooltip: '1st-order LPF on game Constant & Ramp forces (0 = off, 1–100%) to tame spiky telemetry or coarse FFB.',
    section: 'effects',
  },
  'fx.anti_osc': {
    type: 'int',
    min: 0,
    max: 100,
    step: 1,
    default: 50,
    unit: '%',
    label: 'Anti-Oscillation Damper',
    tooltip: 'Progressive high-speed braking and pendulum reversal suppression on fast 80 Hz channel to eliminate hands-off oscillation.',
    section: 'effects',
  },
};

for (const ch of PEDAL_CHANNELS) {
  BASE_SCHEMA[`ped.${ch.id}.en`] = {
    type: 'bool',
    min: 0,
    max: 1,
    step: 1,
    default: 0,
    unit: '',
    label: `${ch.label} Enable`,
    tooltip: `Enable ${ch.label} analog channel processing and HID reporting.`,
    section: 'pedals',
  };
  BASE_SCHEMA[`ped.${ch.id}.inv`] = {
    type: 'bool',
    min: 0,
    max: 1,
    step: 1,
    default: 0,
    unit: '',
    label: `${ch.label} Invert`,
    tooltip: `Invert ${ch.label} signal mapping (for normally-closed or reversed Hall/potentiometer wiring).`,
    section: 'pedals',
  };
  BASE_SCHEMA[`ped.${ch.id}.min`] = {
    type: 'int',
    min: 0,
    max: 65535,
    step: 1,
    default: 0,
    unit: 'raw',
    label: `${ch.label} Raw Min`,
    tooltip: 'Raw ADC reading representing 0% pedal travel. Click Set Min while pedal is released.',
    section: 'pedals',
  };
  BASE_SCHEMA[`ped.${ch.id}.max`] = {
    type: 'int',
    min: 0,
    max: 65535,
    step: 1,
    default: 4095,
    unit: 'raw',
    label: `${ch.label} Raw Max`,
    tooltip: 'Raw ADC reading representing 100% pedal travel. Click Set Max while pedal is fully pressed.',
    section: 'pedals',
  };
  BASE_SCHEMA[`ped.${ch.id}.dz_lo`] = {
    type: 'int',
    min: 0,
    max: 45,
    step: 1,
    default: 2,
    unit: '%',
    label: `${ch.label} Low Deadzone`,
    tooltip: 'Percentage of lower travel clamped to 0% to ignore resting foot weight or ADC noise.',
    section: 'pedals',
  };
  BASE_SCHEMA[`ped.${ch.id}.dz_hi`] = {
    type: 'int',
    min: 0,
    max: 45,
    step: 1,
    default: 2,
    unit: '%',
    label: `${ch.label} High Deadzone`,
    tooltip: 'Percentage of upper travel clamped to 100% to guarantee full throttle/brake reach.',
    section: 'pedals',
  };
  BASE_SCHEMA[`ped.${ch.id}.gamma`] = {
    type: 'float',
    min: 0.25,
    max: 4.0,
    step: 0.05,
    decimals: 2,
    default: 1.0,
    unit: '',
    label: `${ch.label} Gamma`,
    tooltip: 'Non-linear response curve exponent (1.00 = linear, >1.00 = finer modulation at start, <1.00 = aggressive early bite).',
    section: 'pedals',
  };
}

export const PARAM_SCHEMA: Readonly<Record<string, ParamSpec>> = BASE_SCHEMA;
export const PARAM_KEYS = Object.keys(PARAM_SCHEMA) as ReadonlyArray<string>;

const ODRIVE_AXIS_ERROR_FLAGS: ReadonlyArray<[number, string]> = [
  [0x0001, 'INVALID_STATE'],
  [0x0002, 'DC_BUS_UNDER_VOLTAGE'],
  [0x0004, 'DC_BUS_OVER_VOLTAGE'],
  [0x0008, 'CURRENT_MEASUREMENT_TIMEOUT'],
  [0x0010, 'BRAKE_RESISTOR_DISARMED'],
  [0x0020, 'MOTOR_DISARMED'],
  [0x0040, 'MOTOR_FAILED'],
  [0x0080, 'SENSORLESS_ESTIMATOR_FAILED'],
  [0x0100, 'ENCODER_FAILED'],
  [0x0200, 'CONTROLLER_FAILED'],
  [0x0400, 'POS_CTRL_DURING_SENSORLESS'],
  [0x0800, 'WATCHDOG_TIMER_EXPIRED'],
  [0x1000, 'MIN_ENDSTOP_PRESSED'],
  [0x2000, 'MAX_ENDSTOP_PRESSED'],
  [0x4000, 'ESTOP_REQUESTED'],
  [0x20000, 'HOMING_WITHOUT_ENDSTOP'],
  [0x40000, 'OVER_TEMP'],
];

export function decodeOdriveAxisError(errCode: number): string[] {
  if (!Number.isFinite(errCode) || errCode <= 0) {
    return [];
  }
  const flags: string[] = [];
  const code = errCode >>> 0;
  for (const [bit, label] of ODRIVE_AXIS_ERROR_FLAGS) {
    if ((code & bit) !== 0) {
      flags.push(label);
    }
  }
  if (flags.length === 0) {
    flags.push(`UNKNOWN_0x${code.toString(16).toUpperCase()}`);
  }
  return flags;
}
