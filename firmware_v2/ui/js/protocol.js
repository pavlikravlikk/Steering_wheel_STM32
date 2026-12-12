/**
 * Pure protocol parser, parameter schema, dirty-state helpers, and JSON presets
 * strictly matched to App/core/CommandRouter.cpp and App/config/persisted_config.hpp.
 * Zero DOM dependencies (runs in both browser ES modules and Node.js unit tests).
 */

export const STM32_VID = 0x1209;
export const STM32_PID = 0xffb0;
export const DEFAULT_BAUD = 115200;

export const SYSTEM_STATES = Object.freeze([
  'BOOT',
  'WAIT_ODRIVE',
  'CALIBRATE',
  'READY_IDLE',
  'ACTIVE_FFB',
  'FAULT',
]);

export const PEDAL_CHANNELS = Object.freeze([
  { id: 0, key: 'throttle', label: 'Throttle' },
  { id: 1, key: 'brake', label: 'Brake' },
  { id: 2, key: 'clutch', label: 'Clutch' },
]);

const BASE_SCHEMA = {
  'axis.range': { type: 'int', min: 180, max: 1080, step: 10, default: 900, unit: '°' },
  'axis.invert': { type: 'bool', min: 0, max: 1, step: 1, default: 0, unit: '' },
  'axis.invert_ffb': { type: 'bool', min: 0, max: 1, step: 1, default: 0, unit: '' },
  'axis.max_nm': { type: 'float', min: 0.0, uiMin: 0.2, max: 3.0, step: 0.05, decimals: 2, default: 0.5, unit: 'Nm' },
  'axis.lpf': { type: 'float', min: 5.0, max: 120.0, step: 1.0, decimals: 1, default: 40.0, unit: 'Hz' },
  'axis.sl_stiff': { type: 'float', min: 0.0, max: 2.0, step: 0.005, decimals: 3, default: 0.05, unit: 'Nm/°' },
  'axis.sl_damp': { type: 'float', min: 0.0, max: 0.2, step: 0.001, decimals: 3, default: 0.002, unit: 'Nm·s/°' },
  'axis.slew': { type: 'float', min: 0.0, max: 500.0, step: 5.0, decimals: 1, default: 0.0, unit: 'Nm/s' },
  'axis.max_vel': { type: 'float', min: 360.0, max: 3600.0, step: 60.0, decimals: 1, default: 1800.0, unit: '°/s' },

  'fx.gain': { type: 'int', min: 0, max: 200, step: 1, default: 188, unit: '%' },
  'fx.constant': { type: 'int', min: 0, max: 200, step: 1, default: 186, unit: '%' },
  'fx.periodic': { type: 'int', min: 0, max: 200, step: 1, default: 100, unit: '%' },
  'fx.spring': { type: 'int', min: 0, max: 200, step: 1, default: 182, unit: '%' },
  'fx.damper': { type: 'int', min: 0, max: 200, step: 1, default: 180, unit: '%' },
  'fx.friction': { type: 'int', min: 0, max: 200, step: 1, default: 100, unit: '%' },
  'fx.idle_spring': { type: 'int', min: 0, max: 100, step: 1, default: 0, unit: '%' },
  'fx.base_damper': { type: 'int', min: 0, max: 100, step: 1, default: 25, unit: '%' },
  'fx.base_friction': { type: 'int', min: 0, max: 50, step: 1, default: 0, unit: '%' },
  'fx.smooth': { type: 'int', min: 0, max: 100, step: 1, default: 0, unit: '%' },
  'fx.anti_osc': { type: 'int', min: 0, max: 100, step: 1, default: 50, unit: '%' },
};

for (const ch of [0, 1, 2]) {
  BASE_SCHEMA[`ped.${ch}.en`] = { type: 'bool', min: 0, max: 1, step: 1, default: 0, unit: '' };
  BASE_SCHEMA[`ped.${ch}.inv`] = { type: 'bool', min: 0, max: 1, step: 1, default: 0, unit: '' };
  BASE_SCHEMA[`ped.${ch}.min`] = { type: 'int', min: 0, max: 65535, step: 1, default: 0, unit: 'raw' };
  BASE_SCHEMA[`ped.${ch}.max`] = { type: 'int', min: 0, max: 65535, step: 1, default: 4095, unit: 'raw' };
  BASE_SCHEMA[`ped.${ch}.dz_lo`] = { type: 'int', min: 0, max: 45, step: 1, default: 2, unit: '%' };
  BASE_SCHEMA[`ped.${ch}.dz_hi`] = { type: 'int', min: 0, max: 45, step: 1, default: 2, unit: '%' };
  BASE_SCHEMA[`ped.${ch}.gamma`] = { type: 'float', min: 0.25, max: 4.0, step: 0.05, decimals: 2, default: 1.0, unit: '' };
}

export const PARAM_SCHEMA = Object.freeze(BASE_SCHEMA);

export function makeDefaultParams() {
  const out = {};
  for (const [key, spec] of Object.entries(PARAM_SCHEMA)) {
    out[key] = spec.default;
  }
  return out;
}

export function isFlashSaveBlocked(stateName) {
  return stateName === 'ACTIVE_FFB' || stateName === 'CALIBRATE';
}

export function isVbusNominal(vbus) {
  return Number.isFinite(vbus) && vbus >= 18.0 && vbus <= 28.0;
}

export function normalizeParamValue(key, rawValue) {
  const spec = PARAM_SCHEMA[key];
  if (!spec) {
    return null;
  }
  const num = Number(rawValue);
  if (!Number.isFinite(num)) {
    return null;
  }
  if (spec.type === 'bool') {
    return num >= 0.5 ? 1 : 0;
  }
  const clamped = Math.min(spec.max, Math.max(spec.min, num));
  if (spec.type === 'int') {
    return Math.round(clamped);
  }
  const factor = Math.pow(10, spec.decimals ?? 2);
  return Math.round(clamped * factor) / factor;
}

export function formatParamValue(key, rawValue) {
  const spec = PARAM_SCHEMA[key];
  if (!spec) {
    return null;
  }
  const val = normalizeParamValue(key, rawValue);
  if (val === null) {
    return null;
  }
  if (spec.type === 'bool' || spec.type === 'int') {
    return String(val);
  }
  return val.toFixed(spec.decimals ?? 2);
}

export function formatParamCommand(key, rawValue) {
  const formatted = formatParamValue(key, rawValue);
  if (formatted === null) {
    throw new Error(`Invalid parameter or value: ${key}=${rawValue}`);
  }
  return `${key}=${formatted}`;
}

export function valuesEqual(key, a, b) {
  const na = normalizeParamValue(key, a);
  const nb = normalizeParamValue(key, b);
  if (na === null || nb === null) {
    return a === b;
  }
  const spec = PARAM_SCHEMA[key];
  if (spec.type === 'float') {
    const tol = 0.5 * Math.pow(10, -(spec.decimals ?? 2));
    return Math.abs(na - nb) <= tol;
  }
  return na === nb;
}

export function computeDirtyKeys(currentParams, savedParams) {
  const dirty = new Set();
  for (const key of Object.keys(PARAM_SCHEMA)) {
    const cur = currentParams?.[key];
    const sav = savedParams?.[key];
    if (cur === undefined || sav === undefined) {
      continue;
    }
    if (!valuesEqual(key, cur, sav)) {
      dirty.add(key);
    }
  }
  return dirty;
}

/**
 * Parse `#T,<state_id>,<deg>,<vel_dps>,<torque_nm>,<vbus>,<raw_p0>,<raw_p1>,<raw_p2>,<hid_p0>,<hid_p1>,<hid_p2>,<btn_hex>`
 */
export function parseTelemetry(line) {
  if (typeof line !== 'string') {
    return null;
  }
  const trimmed = line.trim();
  if (!trimmed.startsWith('#T,')) {
    return null;
  }
  const parts = trimmed.split(',');
  if (parts.length !== 13) {
    return null;
  }

  const stateId = Number.parseInt(parts[1], 10);
  const deg = Number.parseFloat(parts[2]);
  const velDps = Number.parseFloat(parts[3]);
  const torqueNm = Number.parseFloat(parts[4]);
  const vbus = Number.parseFloat(parts[5]);

  if (
    !Number.isInteger(stateId) ||
    stateId < 0 ||
    stateId >= SYSTEM_STATES.length ||
    !Number.isFinite(deg) ||
    !Number.isFinite(velDps) ||
    !Number.isFinite(torqueNm) ||
    !Number.isFinite(vbus)
  ) {
    return null;
  }

  const rawPedals = [];
  const hidPedals = [];
  for (let i = 0; i < 3; i++) {
    const r = Number.parseInt(parts[6 + i], 10);
    const h = Number.parseInt(parts[9 + i], 10);
    if (!Number.isInteger(r) || r < 0 || !Number.isInteger(h) || h < 0) {
      return null;
    }
    rawPedals.push(r);
    hidPedals.push(h);
  }

  const btnStr = parts[12];
  if (!/^[0-9a-fA-F]{1,8}$/.test(btnStr)) {
    return null;
  }
  const buttonsMask = Number.parseInt(btnStr, 16) >>> 0;

  return {
    stateId,
    stateName: SYSTEM_STATES[stateId],
    deg,
    velDps,
    torqueNm,
    vbus,
    rawPedals,
    hidPedals,
    buttonsMask,
    btnHex: btnStr.toUpperCase(),
  };
}

/**
 * Parse `[<request>|<payload>]`
 */
export function parseBracketedResponse(line) {
  if (typeof line !== 'string') {
    return null;
  }
  const trimmed = line.trim();
  if (!trimmed.startsWith('[') || !trimmed.endsWith(']')) {
    return null;
  }
  const inner = trimmed.slice(1, -1);
  const sepIdx = inner.indexOf('|');
  if (sepIdx <= 0) {
    return null;
  }

  const request = inner.slice(0, sepIdx);
  const payload = inner.slice(sepIdx + 1);
  const isError = payload === 'ERR' || payload.startsWith('ERR_');

  let kind = 'dump_entry';
  let key = request;
  let valueStr = payload;

  const eqIdx = request.indexOf('=');
  if (eqIdx > 0) {
    kind = 'set';
    key = request.slice(0, eqIdx);
    valueStr = payload;
  } else if (request.endsWith('?')) {
    kind = 'query';
    key = request.slice(0, -1);
  } else if (request.endsWith('!')) {
    kind = 'action';
    key = request.slice(0, -1);
  }

  return {
    request,
    payload,
    kind,
    key,
    valueStr,
    isError,
  };
}

export function parseSysInfo(payload) {
  if (typeof payload !== 'string' || !payload) {
    return null;
  }
  const info = {};
  for (const part of payload.split(',')) {
    const idx = part.indexOf('=');
    if (idx > 0) {
      info[part.slice(0, idx).trim()] = part.slice(idx + 1).trim();
    }
  }
  return Object.keys(info).length > 0 ? info : null;
}

export function parseSysState(payload) {
  if (typeof payload !== 'string' || !payload) {
    return null;
  }
  const parts = payload.split(',');
  if (parts.length < 3) {
    return null;
  }
  const stateName = parts[0].trim();
  let vbus = null;
  let err = null;
  for (const part of parts.slice(1)) {
    const idx = part.indexOf('=');
    if (idx <= 0) {
      continue;
    }
    const k = part.slice(0, idx).trim();
    const v = part.slice(idx + 1).trim();
    if (k === 'vbus') {
      const parsed = Number.parseFloat(v);
      if (Number.isFinite(parsed)) {
        vbus = parsed;
      }
    } else if (k === 'err') {
      const parsed = Number.parseInt(v, 10);
      if (Number.isInteger(parsed) && parsed >= 0) {
        err = parsed;
      }
    }
  }
  if (!stateName || vbus === null || err === null) {
    return null;
  }
  return { stateName, vbus, err };
}

export function parseLine(rawLine) {
  if (typeof rawLine !== 'string') {
    return { type: 'unknown', raw: '' };
  }
  const line = rawLine.replace(/[\r\n]+$/g, '');
  if (line.startsWith('#T,')) {
    const telemetry = parseTelemetry(line);
    if (telemetry) {
      return { type: 'telemetry', data: telemetry, raw: line };
    }
  }
  if (line.startsWith('#L,')) {
    return { type: 'log', message: line.slice(3), raw: line };
  }
  if (line.startsWith('[')) {
    const response = parseBracketedResponse(line);
    if (response) {
      return { type: 'response', data: response, raw: line };
    }
  }
  return { type: 'unknown', raw: line };
}

export const PRESETS = Object.freeze({
  safe_test: {
    name: 'Safe Test (0.5 Nm)',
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
  gt3: {
    name: 'GT3 / Endurance (540°)',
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
  drift: {
    name: 'Drift (900°, Fast Return)',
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
  rally: {
    name: 'Rally / Gravel (540°)',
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
});

export function exportProfile(name, params) {
  const clean = {};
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

export function importProfile(jsonText) {
  let parsed;
  try {
    parsed = JSON.parse(jsonText);
  } catch (err) {
    throw new Error(`Invalid JSON profile: ${err.message}`);
  }
  if (!parsed || typeof parsed !== 'object' || !parsed.params || typeof parsed.params !== 'object') {
    throw new Error('Profile JSON must contain a "params" object');
  }
  const validated = {};
  for (const [key, rawVal] of Object.entries(parsed.params)) {
    if (!PARAM_SCHEMA[key]) {
      continue;
    }
    const norm = normalizeParamValue(key, rawVal);
    if (norm === null) {
      throw new Error(`Invalid value for ${key}: ${rawVal}`);
    }
    validated[key] = norm;
  }
  if (Object.keys(validated).length === 0) {
    throw new Error('Profile contains no recognized parameters');
  }
  return {
    name: typeof parsed.name === 'string' && parsed.name.trim() ? parsed.name.trim() : 'Imported Profile',
    params: validated,
  };
}
