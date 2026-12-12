import { PARAM_SCHEMA, SYSTEM_STATES, SystemStateName } from './schema';

export type ParamMap = Record<string, number>;

export interface TelemetryFrame {
  stateId: number;
  stateName: Exclude<SystemStateName, 'OFFLINE'>;
  deg: number;
  velDps: number;
  torqueNm: number;
  vbus: number;
  rawPedals: [number, number, number];
  hidPedals: [number, number, number];
  buttonsMask: number;
  btnHex: string;
}

export type BracketedKind = 'dump_entry' | 'set' | 'query' | 'action';

export interface BracketedResponse {
  request: string;
  payload: string;
  kind: BracketedKind;
  key: string;
  valueStr: string;
  isError: boolean;
}

export interface SysStateInfo {
  stateName: string;
  vbus: number;
  err: number;
}

export type ParsedLine =
  | { type: 'telemetry'; data: TelemetryFrame; raw: string }
  | { type: 'log'; message: string; raw: string }
  | { type: 'response'; data: BracketedResponse; raw: string }
  | { type: 'unknown'; raw: string };

export function makeDefaultParams(): ParamMap {
  const out: ParamMap = {};
  for (const [key, spec] of Object.entries(PARAM_SCHEMA)) {
    out[key] = spec.default;
  }
  return out;
}

export function isFlashSaveBlocked(stateName: string): boolean {
  return stateName === 'ACTIVE_FFB' || stateName === 'CALIBRATE';
}

export function isVbusNominal(vbus: number | null | undefined): boolean {
  return typeof vbus === 'number' && Number.isFinite(vbus) && vbus >= 18.0 && vbus <= 28.0;
}

export function normalizeParamValue(key: string, rawValue: unknown): number | null {
  const spec = PARAM_SCHEMA[key];
  if (!spec) {
    return null;
  }
  if (typeof rawValue === 'boolean') {
    if (spec.type === 'bool') {
      return rawValue ? 1 : 0;
    }
    return null;
  }
  if (rawValue === '' || rawValue === null || rawValue === undefined) {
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

export function formatParamValue(key: string, rawValue: unknown): string | null {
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

export function formatParamCommand(key: string, rawValue: unknown): string {
  const formatted = formatParamValue(key, rawValue);
  if (formatted === null) {
    throw new Error(`Invalid parameter or value: ${key}=${String(rawValue)}`);
  }
  return `${key}=${formatted}`;
}

export function valuesEqual(key: string, a: unknown, b: unknown): boolean {
  const na = normalizeParamValue(key, a);
  const nb = normalizeParamValue(key, b);
  if (na === null || nb === null) {
    return a === b;
  }
  const spec = PARAM_SCHEMA[key];
  if (spec && spec.type === 'float') {
    const tol = 0.5 * Math.pow(10, -(spec.decimals ?? 2));
    return Math.abs(na - nb) <= tol;
  }
  return na === nb;
}

export function computeDirtyKeys(
  currentParams: Partial<ParamMap> | null | undefined,
  savedParams: Partial<ParamMap> | null | undefined
): Set<string> {
  const dirty = new Set<string>();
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
export function parseTelemetry(line: string): TelemetryFrame | null {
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

  const rawPedals: number[] = [];
  const hidPedals: number[] = [];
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
    rawPedals: [rawPedals[0], rawPedals[1], rawPedals[2]],
    hidPedals: [hidPedals[0], hidPedals[1], hidPedals[2]],
    buttonsMask,
    btnHex: btnStr.toUpperCase(),
  };
}

/**
 * Parse `[<request>|<payload>]`
 */
export function parseBracketedResponse(line: string): BracketedResponse | null {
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

  let kind: BracketedKind = 'dump_entry';
  let key = request;
  const valueStr = payload;

  const eqIdx = request.indexOf('=');
  if (eqIdx > 0) {
    kind = 'set';
    key = request.slice(0, eqIdx);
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

export function parseSysInfo(payload: string): Record<string, string> | null {
  if (typeof payload !== 'string' || !payload) {
    return null;
  }
  const info: Record<string, string> = {};
  for (const part of payload.split(',')) {
    const idx = part.indexOf('=');
    if (idx > 0) {
      info[part.slice(0, idx).trim()] = part.slice(idx + 1).trim();
    }
  }
  return Object.keys(info).length > 0 ? info : null;
}

export function parseSysState(payload: string): SysStateInfo | null {
  if (typeof payload !== 'string' || !payload) {
    return null;
  }
  const parts = payload.split(',');
  if (parts.length < 3) {
    return null;
  }
  const stateName = parts[0].trim();
  let vbus: number | null = null;
  let err: number | null = null;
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

export function parseLine(rawLine: string): ParsedLine {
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
