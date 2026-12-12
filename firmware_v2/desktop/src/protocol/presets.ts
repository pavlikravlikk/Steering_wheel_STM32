import { normalizeParamValue, ParamMap } from './parser';
import { PARAM_SCHEMA } from './schema';

export interface WheelPreset {
  id: string;
  name: string;
  subtitle: string;
  description: string;
  badge: string;
  accent: 'racing' | 'telemetry' | 'ok' | 'warn';
  params: ParamMap;
}

export const PRESETS: ReadonlyArray<WheelPreset> = [
  {
    id: 'gt3',
    name: 'GT3 / Endurance',
    subtitle: '540° · Balanced Road Feel',
    description:
      'Crisp mid-corner weight with subtle 15% game FFB smoothing, 25% base damper, and controlled kerb detail.',
    badge: 'CIRCUIT',
    accent: 'racing',
    params: {
      'axis.range': 540,
      'axis.max_nm': 2.2,
      'axis.lpf': 45.0,
      'axis.sl_stiff': 0.08,
      'axis.sl_damp': 0.004,
      'axis.slew': 120.0,
      'axis.max_vel': 1800.0,
      'fx.gain': 100,
      'fx.constant': 100,
      'fx.periodic': 95,
      'fx.spring': 90,
      'fx.damper': 45,
      'fx.friction': 20,
      'fx.idle_spring': 0,
      'fx.base_damper': 25,
      'fx.base_friction': 5,
      'fx.smooth': 15,
      'fx.anti_osc': 50,
    },
  },
  {
    id: 'drift',
    name: 'Drift 900°',
    subtitle: '900° · Fast Self-Steer',
    description:
      'Low damping and zero smoothing for rapid counter-steering snap and high overspeed ceiling (2700 °/s).',
    badge: 'DRIFT',
    accent: 'telemetry',
    params: {
      'axis.range': 900,
      'axis.max_nm': 2.0,
      'axis.lpf': 55.0,
      'axis.sl_stiff': 0.06,
      'axis.sl_damp': 0.002,
      'axis.slew': 0.0,
      'axis.max_vel': 2700.0,
      'fx.gain': 105,
      'fx.constant': 100,
      'fx.periodic': 80,
      'fx.spring': 100,
      'fx.damper': 15,
      'fx.friction': 5,
      'fx.idle_spring': 0,
      'fx.base_damper': 15,
      'fx.base_friction': 3,
      'fx.smooth': 0,
      'fx.anti_osc': 35,
    },
  },
  {
    id: 'formula',
    name: 'Formula 360°',
    subtitle: '360° · High Downforce Direct',
    description:
      'Tight 360° open-wheel lock, higher torque limit (2.6 Nm), sharp 60 Hz velocity LPF, and firm soft-lock stops.',
    badge: 'OPEN WHEEL',
    accent: 'racing',
    params: {
      'axis.range': 360,
      'axis.max_nm': 2.6,
      'axis.lpf': 60.0,
      'axis.sl_stiff': 0.12,
      'axis.sl_damp': 0.006,
      'axis.slew': 220.0,
      'axis.max_vel': 1800.0,
      'fx.gain': 105,
      'fx.constant': 110,
      'fx.periodic': 90,
      'fx.spring': 85,
      'fx.damper': 50,
      'fx.friction': 20,
      'fx.idle_spring': 0,
      'fx.base_damper': 30,
      'fx.base_friction': 8,
      'fx.smooth': 5,
      'fx.anti_osc': 60,
    },
  },
  {
    id: 'rally',
    name: 'Rally 540°',
    subtitle: '540° · Loose Surface & Impacts',
    description:
      'Boosted periodic surface textures (120%), 35 Hz gear-chatter filter, and extra anti-oscillation stability.',
    badge: 'GRAVEL',
    accent: 'warn',
    params: {
      'axis.range': 540,
      'axis.max_nm': 2.4,
      'axis.lpf': 35.0,
      'axis.sl_stiff': 0.07,
      'axis.sl_damp': 0.003,
      'axis.slew': 180.0,
      'axis.max_vel': 2400.0,
      'fx.gain': 100,
      'fx.constant': 100,
      'fx.periodic': 120,
      'fx.spring': 100,
      'fx.damper': 55,
      'fx.friction': 25,
      'fx.idle_spring': 0,
      'fx.base_damper': 30,
      'fx.base_friction': 6,
      'fx.smooth': 10,
      'fx.anti_osc': 55,
    },
  },
  {
    id: 'safe_test',
    name: 'Safe Test',
    subtitle: '900° · 0.50 Nm Firmware Baseline',
    description:
      'Matches PersistedConfig factory defaults: 0.50 Nm hard clamp for safe bring-up, sign checks, and initial testing.',
    badge: 'SAFE 0.5 Nm',
    accent: 'ok',
    params: {
      'axis.range': 900,
      'axis.invert': 0,
      'axis.invert_ffb': 0,
      'axis.max_nm': 0.5,
      'axis.lpf': 40.0,
      'axis.sl_stiff': 0.05,
      'axis.sl_damp': 0.002,
      'axis.slew': 0.0,
      'axis.max_vel': 1800.0,
      'fx.gain': 188,
      'fx.constant': 186,
      'fx.periodic': 100,
      'fx.spring': 182,
      'fx.damper': 180,
      'fx.friction': 100,
      'fx.idle_spring': 0,
      'fx.base_damper': 25,
      'fx.base_friction': 0,
      'fx.smooth': 0,
      'fx.anti_osc': 50,
    },
  },
];

export const PRESET_MAP: Readonly<Record<string, WheelPreset>> = Object.fromEntries(
  PRESETS.map((preset) => [preset.id, preset])
);

export function exportProfile(name: string, params: Partial<ParamMap>): string {
  const clean: ParamMap = {};
  for (const key of Object.keys(PARAM_SCHEMA)) {
    if (params && params[key] !== undefined) {
      const normalized = normalizeParamValue(key, params[key]);
      if (normalized !== null) {
        clean[key] = normalized;
      }
    }
  }
  return JSON.stringify(
    {
      schema: 'diy-ffb-wheel/v1',
      name: String(name || 'Custom Profile'),
      exportedAt: new Date().toISOString(),
      params: clean,
    },
    null,
    2
  );
}

export interface ImportedProfile {
  name: string;
  params: ParamMap;
}

export function importProfile(jsonText: string): ImportedProfile {
  let parsed: unknown;
  try {
    parsed = JSON.parse(jsonText);
  } catch (err) {
    const msg = err instanceof Error ? err.message : String(err);
    throw new Error(`Invalid JSON profile: ${msg}`);
  }

  if (
    !parsed ||
    typeof parsed !== 'object' ||
    !('params' in parsed) ||
    !parsed.params ||
    typeof parsed.params !== 'object'
  ) {
    throw new Error('Profile JSON must contain a "params" object');
  }

  const record = parsed as { name?: unknown; params: Record<string, unknown> };
  const validated: ParamMap = {};

  for (const [key, rawVal] of Object.entries(record.params)) {
    if (!PARAM_SCHEMA[key]) {
      continue;
    }
    const norm = normalizeParamValue(key, rawVal);
    if (norm === null) {
      throw new Error(`Invalid value for ${key}: ${String(rawVal)}`);
    }
    validated[key] = norm;
  }

  if (Object.keys(validated).length === 0) {
    throw new Error('Profile contains no recognized parameters');
  }

  return {
    name:
      typeof record.name === 'string' && record.name.trim()
        ? record.name.trim()
        : 'Imported Profile',
    params: validated,
  };
}
