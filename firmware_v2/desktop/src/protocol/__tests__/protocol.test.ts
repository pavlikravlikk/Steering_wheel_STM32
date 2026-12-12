import { describe, expect, it } from 'vitest';
import {
  computeDirtyKeys,
  formatParamCommand,
  isFlashSaveBlocked,
  isVbusNominal,
  makeDefaultParams,
  normalizeParamValue,
  parseBracketedResponse,
  parseLine,
  parseSysInfo,
  parseSysState,
  parseTelemetry,
  valuesEqual,
} from '../parser';
import { exportProfile, importProfile, PRESET_MAP, PRESETS } from '../presets';
import { decodeOdriveAxisError, PARAM_KEYS, PARAM_SCHEMA } from '../schema';

describe('protocol schema & defaults', () => {
  it('contains all 41 CommandRouter / PersistedConfig v4 parameters', () => {
    expect(PARAM_KEYS).toHaveLength(41);
    const defaults = makeDefaultParams();
    expect(Object.keys(defaults)).toHaveLength(41);

    expect(defaults['axis.range']).toBe(900);
    expect(defaults['axis.invert']).toBe(0);
    expect(defaults['axis.invert_ffb']).toBe(0);
    expect(defaults['axis.max_nm']).toBe(0.5);
    expect(defaults['axis.lpf']).toBe(40.0);
    expect(defaults['axis.sl_stiff']).toBe(0.05);
    expect(defaults['axis.sl_damp']).toBe(0.002);
    expect(defaults['axis.slew']).toBe(0.0);
    expect(defaults['axis.max_vel']).toBe(1800.0);

    expect(defaults['fx.gain']).toBe(188);
    expect(defaults['fx.constant']).toBe(186);
    expect(defaults['fx.spring']).toBe(182);
    expect(defaults['fx.damper']).toBe(180);
    expect(defaults['fx.friction']).toBe(100);
    expect(defaults['fx.periodic']).toBe(100);
    expect(defaults['fx.idle_spring']).toBe(0);
    expect(defaults['fx.base_damper']).toBe(25);
    expect(defaults['fx.base_friction']).toBe(0);
    expect(defaults['fx.smooth']).toBe(0);
    expect(defaults['fx.anti_osc']).toBe(50);

    for (const ch of [0, 1, 2]) {
      expect(defaults[`ped.${ch}.en`]).toBe(0);
      expect(defaults[`ped.${ch}.inv`]).toBe(0);
      expect(defaults[`ped.${ch}.min`]).toBe(0);
      expect(defaults[`ped.${ch}.max`]).toBe(4095);
      expect(defaults[`ped.${ch}.dz_lo`]).toBe(2);
      expect(defaults[`ped.${ch}.dz_hi`]).toBe(2);
      expect(defaults[`ped.${ch}.gamma`]).toBe(1.0);
    }
  });
});

describe('parseTelemetry', () => {
  it('parses valid #T frame including negative values and hex buttons', () => {
    const frame = parseTelemetry(
      '#T,4,-123.45,678.9,-0.452,24.1,100,2048,4095,1200,32768,65535,DEADBEEF'
    );
    expect(frame).not.toBeNull();
    expect(frame?.stateId).toBe(4);
    expect(frame?.stateName).toBe('ACTIVE_FFB');
    expect(frame?.deg).toBeCloseTo(-123.45, 5);
    expect(frame?.velDps).toBeCloseTo(678.9, 4);
    expect(frame?.torqueNm).toBeCloseTo(-0.452, 5);
    expect(frame?.vbus).toBeCloseTo(24.1, 4);
    expect(frame?.rawPedals).toEqual([100, 2048, 4095]);
    expect(frame?.hidPedals).toEqual([1200, 32768, 65535]);
    expect(frame?.buttonsMask).toBe(0xdeadbeef);
    expect(frame?.btnHex).toBe('DEADBEEF');
  });

  it('rejects malformed or out-of-range frames', () => {
    expect(parseTelemetry('#T,9,0,0,0,24.0,0,0,0,0,0,0,0')).toBeNull();
    expect(parseTelemetry('#T,-1,0,0,0,24.0,0,0,0,0,0,0,0')).toBeNull();
    expect(parseTelemetry('#T,3,0,0,0,24.0,0,0,0')).toBeNull();
    expect(parseTelemetry('#T,3,nan,0,0,24.0,0,0,0,0,0,0,0')).toBeNull();
    expect(parseTelemetry('#T,3,0,0,0,24.0,-1,0,0,0,0,0,0')).toBeNull();
    expect(parseTelemetry('#T,3,0,0,0,24.0,0,0,0,0,0,0,ZZZZ')).toBeNull();
    expect(parseTelemetry('[sys.info?|fw=0.1]')).toBeNull();
  });
});

describe('parseBracketedResponse & parseLine', () => {
  it('handles dump entries, setters, queries, actions, and errors', () => {
    expect(parseBracketedResponse('[axis.range|900]')).toEqual({
      request: 'axis.range',
      payload: '900',
      kind: 'dump_entry',
      key: 'axis.range',
      valueStr: '900',
      isError: false,
    });

    const setter = parseBracketedResponse('[axis.max_nm=1.25|1.25]');
    expect(setter?.kind).toBe('set');
    expect(setter?.key).toBe('axis.max_nm');
    expect(setter?.valueStr).toBe('1.25');
    expect(setter?.isError).toBe(false);

    const query = parseBracketedResponse('[sys.state?|ACTIVE_FFB,vbus=24.1,err=0]');
    expect(query?.kind).toBe('query');
    expect(query?.key).toBe('sys.state');

    const saveErr = parseBracketedResponse('[sys.save!|ERR_ARMED]');
    expect(saveErr?.kind).toBe('action');
    expect(saveErr?.key).toBe('sys.save');
    expect(saveErr?.isError).toBe(true);

    const pedCal = parseBracketedResponse('[ped.1.cal_min!|210]');
    expect(pedCal?.kind).toBe('action');
    expect(pedCal?.key).toBe('ped.1.cal_min');
    expect(pedCal?.valueStr).toBe('210');
  });

  it('dispatches telemetry, logs, responses, and unknown lines', () => {
    expect(parseLine('#T,3,0.00,0.0,0.000,24.0,0,0,0,0,0,0,0\r\n').type).toBe('telemetry');
    expect(parseLine('[sys.arm!|OK]').type).toBe('response');
    const log = parseLine('#L,ODrive ready');
    expect(log).toEqual({ type: 'log', message: 'ODrive ready', raw: '#L,ODrive ready' });
    expect(parseLine('garbage').type).toBe('unknown');
  });

  it('parses sys.info? and sys.state? payloads', () => {
    expect(parseSysInfo('fw=0.1,mcu=F303,caps=ffb+cdc')).toEqual({
      fw: '0.1',
      mcu: 'F303',
      caps: 'ffb+cdc',
    });
    expect(parseSysState('ACTIVE_FFB,vbus=24.1,err=256')).toEqual({
      stateName: 'ACTIVE_FFB',
      vbus: 24.1,
      err: 256,
    });
    expect(parseSysState('FAULT,vbus=nan,err=0')).toBeNull();
  });
});

describe('command formatting & normalization', () => {
  it('clamps and formats all parameter types accurately', () => {
    expect(formatParamCommand('axis.range', 900)).toBe('axis.range=900');
    expect(formatParamCommand('axis.range', 2000)).toBe('axis.range=1080');
    expect(formatParamCommand('axis.range', 50)).toBe('axis.range=180');
    expect(formatParamCommand('axis.max_nm', 1.256)).toBe('axis.max_nm=1.26');
    expect(formatParamCommand('axis.max_nm', 9.9)).toBe('axis.max_nm=3.00');
    expect(formatParamCommand('axis.sl_stiff', 0.05)).toBe('axis.sl_stiff=0.050');
    expect(formatParamCommand('axis.sl_damp', 0.002)).toBe('axis.sl_damp=0.002');
    expect(formatParamCommand('axis.slew', 25.0)).toBe('axis.slew=25.0');
    expect(formatParamCommand('axis.max_vel', 5000)).toBe('axis.max_vel=3600.0');
    expect(formatParamCommand('axis.invert', true)).toBe('axis.invert=1');
    expect(formatParamCommand('axis.invert_ffb', 1)).toBe('axis.invert_ffb=1');

    expect(formatParamCommand('fx.base_damper', 25)).toBe('fx.base_damper=25');
    expect(formatParamCommand('fx.base_damper', 150)).toBe('fx.base_damper=100');
    expect(formatParamCommand('fx.base_friction', 5)).toBe('fx.base_friction=5');
    expect(formatParamCommand('fx.base_friction', 80)).toBe('fx.base_friction=50');
    expect(formatParamCommand('fx.smooth', 0)).toBe('fx.smooth=0');
    expect(formatParamCommand('fx.smooth', 150)).toBe('fx.smooth=100');
    expect(formatParamCommand('fx.anti_osc', 50)).toBe('fx.anti_osc=50');
    expect(formatParamCommand('fx.anti_osc', 150)).toBe('fx.anti_osc=100');

    expect(formatParamCommand('ped.0.dz_lo', 80)).toBe('ped.0.dz_lo=45');
    expect(formatParamCommand('ped.1.gamma', 1.8)).toBe('ped.1.gamma=1.80');
    expect(formatParamCommand('ped.2.min', 70000)).toBe('ped.2.min=65535');

    expect(normalizeParamValue('axis.max_nm', '')).toBeNull();
    expect(normalizeParamValue('axis.max_nm', Number.NaN)).toBeNull();
    expect(() => formatParamCommand('unknown.key', 1)).toThrow();
  });

  it('tracks unsaved Flash differences accurately', () => {
    const saved = makeDefaultParams();
    const current = makeDefaultParams();
    expect(computeDirtyKeys(current, saved).size).toBe(0);

    current['axis.max_nm'] = 1.5;
    current['axis.invert_ffb'] = 1;
    current['fx.damper'] = 60;
    current['fx.base_damper'] = 35;
    current['fx.base_friction'] = 8;
    current['fx.smooth'] = 20;
    current['fx.anti_osc'] = 75;
    current['ped.1.gamma'] = 1.8;

    expect([...computeDirtyKeys(current, saved)].sort()).toEqual([
      'axis.invert_ffb',
      'axis.max_nm',
      'fx.anti_osc',
      'fx.base_damper',
      'fx.base_friction',
      'fx.damper',
      'fx.smooth',
      'ped.1.gamma',
    ]);
    expect(valuesEqual('axis.max_nm', 1.25, 1.252)).toBe(true);
  });
});

describe('safety helpers & error decoding', () => {
  it('checks Flash save lock and Vbus nominal window', () => {
    expect(isFlashSaveBlocked('ACTIVE_FFB')).toBe(true);
    expect(isFlashSaveBlocked('CALIBRATE')).toBe(true);
    expect(isFlashSaveBlocked('READY_IDLE')).toBe(false);
    expect(isFlashSaveBlocked('FAULT')).toBe(false);

    expect(isVbusNominal(24.0)).toBe(true);
    expect(isVbusNominal(18.0)).toBe(true);
    expect(isVbusNominal(28.0)).toBe(true);
    expect(isVbusNominal(17.9)).toBe(false);
    expect(isVbusNominal(28.1)).toBe(false);
  });

  it('decodes legacy ODrive axis0.error flags', () => {
    expect(decodeOdriveAxisError(0)).toEqual([]);
    expect(decodeOdriveAxisError(256)).toEqual(['ENCODER_FAILED']);
    expect(decodeOdriveAxisError(0x0840)).toEqual(['MOTOR_FAILED', 'WATCHDOG_TIMER_EXPIRED']);
  });
});

describe('presets & JSON export/import', () => {
  it('includes GT3, Drift, Formula, Rally, and Safe Test with valid schema values', () => {
    expect(PRESETS.map((p) => p.id)).toEqual(['gt3', 'drift', 'formula', 'rally', 'safe_test']);
    for (const preset of PRESETS) {
      for (const [k, v] of Object.entries(preset.params)) {
        expect(PARAM_SCHEMA[k]).toBeDefined();
        expect(normalizeParamValue(k, v)).not.toBeNull();
      }
    }
    expect(PRESET_MAP.formula.params['axis.range']).toBe(360);
    expect(PRESET_MAP.safe_test.params['axis.max_nm']).toBe(0.5);
  });

  it('round-trips JSON profiles and rejects invalid inputs', () => {
    const params = makeDefaultParams();
    params['axis.range'] = 540;
    params['axis.invert_ffb'] = 1;
    params['axis.max_nm'] = 2.1;
    params['fx.base_damper'] = 35;
    params['fx.base_friction'] = 8;
    params['fx.smooth'] = 20;
    params['fx.anti_osc'] = 70;
    params['ped.1.gamma'] = 1.75;

    const exported = exportProfile('GT3 Custom', params);
    const imported = importProfile(exported);
    expect(imported.name).toBe('GT3 Custom');
    expect(imported.params['axis.range']).toBe(540);
    expect(imported.params['axis.invert_ffb']).toBe(1);
    expect(imported.params['axis.max_nm']).toBe(2.1);
    expect(imported.params['fx.base_damper']).toBe(35);
    expect(imported.params['fx.base_friction']).toBe(8);
    expect(imported.params['fx.smooth']).toBe(20);
    expect(imported.params['fx.anti_osc']).toBe(70);
    expect(imported.params['ped.1.gamma']).toBe(1.75);
    expect(Object.keys(imported.params)).toHaveLength(Object.keys(PARAM_SCHEMA).length);

    expect(() => importProfile('not-json')).toThrow();
    expect(() => importProfile('{"name":"empty","params":{"foo":1}}')).toThrow();
    expect(() => importProfile('{"name":"bad","params":{"axis.range":"abc"}}')).toThrow();
  });
});
