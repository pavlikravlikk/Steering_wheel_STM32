import test from 'node:test';
import assert from 'node:assert/strict';

import {
  PARAM_SCHEMA,
  PRESETS,
  computeDirtyKeys,
  exportProfile,
  formatParamCommand,
  importProfile,
  isFlashSaveBlocked,
  isVbusNominal,
  makeDefaultParams,
  parseBracketedResponse,
  parseLine,
  parseSysInfo,
  parseSysState,
  parseTelemetry,
} from '../js/protocol.js';

test('parseTelemetry parses valid #T frame including negative values and hex buttons', () => {
  const frame = parseTelemetry('#T,4,-123.45,678.9,-0.452,24.1,100,2048,4095,1200,32768,65535,DEADBEEF');
  assert.ok(frame);
  assert.equal(frame.stateId, 4);
  assert.equal(frame.stateName, 'ACTIVE_FFB');
  assert.ok(Math.abs(frame.deg - (-123.45)) < 1e-5);
  assert.ok(Math.abs(frame.velDps - 678.9) < 1e-4);
  assert.ok(Math.abs(frame.torqueNm - (-0.452)) < 1e-5);
  assert.ok(Math.abs(frame.vbus - 24.1) < 1e-4);
  assert.deepEqual(frame.rawPedals, [100, 2048, 4095]);
  assert.deepEqual(frame.hidPedals, [1200, 32768, 65535]);
  assert.equal(frame.buttonsMask, 0xdeadbeef);
  assert.equal(frame.btnHex, 'DEADBEEF');
});

test('parseTelemetry rejects malformed or out-of-range frames', () => {
  assert.equal(parseTelemetry('#T,9,0,0,0,24.0,0,0,0,0,0,0,0'), null);
  assert.equal(parseTelemetry('#T,3,0,0,0,24.0,0,0,0'), null);
  assert.equal(parseTelemetry('#T,3,nan,0,0,24.0,0,0,0,0,0,0,0'), null);
  assert.equal(parseTelemetry('#T,3,0,0,0,24.0,0,0,0,0,0,0,ZZZZ'), null);
  assert.equal(parseTelemetry('[sys.info?|fw=0.1]'), null);
});

test('parseBracketedResponse handles dump entries, setters, queries, actions, and errors', () => {
  const dumpEntry = parseBracketedResponse('[axis.range|900]');
  assert.deepEqual(dumpEntry, {
    request: 'axis.range',
    payload: '900',
    kind: 'dump_entry',
    key: 'axis.range',
    valueStr: '900',
    isError: false,
  });

  const setter = parseBracketedResponse('[axis.max_nm=1.25|1.25]');
  assert.equal(setter.kind, 'set');
  assert.equal(setter.key, 'axis.max_nm');
  assert.equal(setter.valueStr, '1.25');
  assert.equal(setter.isError, false);

  const query = parseBracketedResponse('[sys.state?|ACTIVE_FFB,vbus=24.1,err=0]');
  assert.equal(query.kind, 'query');
  assert.equal(query.key, 'sys.state');

  const saveErr = parseBracketedResponse('[sys.save!|ERR_ARMED]');
  assert.equal(saveErr.kind, 'action');
  assert.equal(saveErr.key, 'sys.save');
  assert.equal(saveErr.isError, true);
});

test('parseLine dispatches telemetry, logs, responses, and unknown lines', () => {
  assert.equal(parseLine('#T,3,0.00,0.0,0.000,24.0,0,0,0,0,0,0,0\r\n').type, 'telemetry');
  assert.equal(parseLine('[sys.arm!|OK]').type, 'response');
  const log = parseLine('#L,ODrive ready');
  assert.equal(log.type, 'log');
  assert.equal(log.message, 'ODrive ready');
  assert.equal(parseLine('garbage').type, 'unknown');
});

test('parseSysInfo and parseSysState parse CommandRouter payloads', () => {
  assert.deepEqual(parseSysInfo('fw=0.1,mcu=F303,caps=ffb+cdc'), {
    fw: '0.1',
    mcu: 'F303',
    caps: 'ffb+cdc',
  });
  assert.deepEqual(parseSysState('ACTIVE_FFB,vbus=24.1,err=256'), {
    stateName: 'ACTIVE_FFB',
    vbus: 24.1,
    err: 256,
  });
  assert.equal(parseSysState('FAULT,vbus=nan,err=0'), null);
});

test('formatParamCommand clamps and formats all parameter types accurately', () => {
  assert.equal(formatParamCommand('axis.range', 900), 'axis.range=900');
  assert.equal(formatParamCommand('axis.range', 2000), 'axis.range=1080');
  assert.equal(formatParamCommand('axis.max_nm', 1.256), 'axis.max_nm=1.26');
  assert.equal(formatParamCommand('axis.sl_stiff', 0.05), 'axis.sl_stiff=0.050');
  assert.equal(formatParamCommand('axis.sl_damp', 0.002), 'axis.sl_damp=0.002');
  assert.equal(formatParamCommand('axis.invert', true), 'axis.invert=1');
  assert.equal(formatParamCommand('axis.invert_ffb', 1), 'axis.invert_ffb=1');
  assert.equal(formatParamCommand('fx.base_damper', 25), 'fx.base_damper=25');
  assert.equal(formatParamCommand('fx.base_damper', 150), 'fx.base_damper=100');
  assert.equal(formatParamCommand('fx.base_friction', 5), 'fx.base_friction=5');
  assert.equal(formatParamCommand('fx.base_friction', 80), 'fx.base_friction=50');
  assert.equal(formatParamCommand('fx.smooth', 0), 'fx.smooth=0');
  assert.equal(formatParamCommand('fx.smooth', 150), 'fx.smooth=100');
  assert.equal(formatParamCommand('fx.anti_osc', 50), 'fx.anti_osc=50');
  assert.equal(formatParamCommand('fx.anti_osc', 150), 'fx.anti_osc=100');
  assert.equal(formatParamCommand('ped.1.gamma', 1.8), 'ped.1.gamma=1.80');
  assert.throws(() => formatParamCommand('unknown.key', 1));
});

test('computeDirtyKeys tracks unsaved Flash differences accurately', () => {
  const saved = makeDefaultParams();
  const current = makeDefaultParams();
  assert.equal(saved['fx.gain'], 188);
  assert.equal(saved['fx.constant'], 186);
  assert.equal(saved['fx.spring'], 182);
  assert.equal(saved['fx.damper'], 180);
  assert.equal(saved['fx.base_damper'], 25);
  assert.equal(saved['fx.base_friction'], 0);
  assert.equal(saved['fx.smooth'], 0);
  assert.equal(saved['fx.anti_osc'], 50);
  assert.equal(computeDirtyKeys(current, saved).size, 0);

  current['axis.max_nm'] = 1.5;
  current['axis.invert_ffb'] = 1;
  current['fx.damper'] = 60;
  current['fx.base_damper'] = 35;
  current['fx.base_friction'] = 8;
  current['fx.smooth'] = 20;
  current['fx.anti_osc'] = 75;
  current['ped.1.gamma'] = 1.8;
  const dirty = computeDirtyKeys(current, saved);
  assert.deepEqual(
    [...dirty].sort(),
    ['axis.invert_ffb', 'axis.max_nm', 'fx.anti_osc', 'fx.base_damper', 'fx.base_friction', 'fx.damper', 'fx.smooth', 'ped.1.gamma']
  );
});

test('safety helpers check Flash save lock and Vbus limits', () => {
  assert.equal(isFlashSaveBlocked('ACTIVE_FFB'), true);
  assert.equal(isFlashSaveBlocked('CALIBRATE'), true);
  assert.equal(isFlashSaveBlocked('READY_IDLE'), false);
  assert.equal(isFlashSaveBlocked('FAULT'), false);

  assert.equal(isVbusNominal(24.0), true);
  assert.equal(isVbusNominal(17.9), false);
  assert.equal(isVbusNominal(28.1), false);
});

test('JSON profile export/import round-trips and ignores unknown keys safely', () => {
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
  assert.equal(imported.name, 'GT3 Custom');
  assert.equal(imported.params['axis.range'], 540);
  assert.equal(imported.params['axis.invert_ffb'], 1);
  assert.equal(imported.params['axis.max_nm'], 2.1);
  assert.equal(imported.params['fx.base_damper'], 35);
  assert.equal(imported.params['fx.base_friction'], 8);
  assert.equal(imported.params['fx.smooth'], 20);
  assert.equal(imported.params['fx.anti_osc'], 70);
  assert.equal(imported.params['ped.1.gamma'], 1.75);
  assert.equal(Object.keys(imported.params).length, Object.keys(PARAM_SCHEMA).length);

  assert.ok(PRESETS.gt3.params['axis.range'] === 540);
  assert.ok(PRESETS.gt3.params['fx.base_damper'] === 25);
  assert.ok(PRESETS.gt3.params['fx.base_friction'] === 5);
  assert.ok(PRESETS.gt3.params['fx.smooth'] === 15);
  assert.ok(PRESETS.gt3.params['fx.anti_osc'] === 50);
  assert.ok(PRESETS.safe_test.params['fx.gain'] === 188);
  assert.ok(PRESETS.safe_test.params['fx.anti_osc'] === 50);
  assert.throws(() => importProfile('not-json'));
  assert.throws(() => importProfile('{"name":"empty","params":{"foo":1}}'));
});
