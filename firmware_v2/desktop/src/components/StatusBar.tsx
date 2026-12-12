import React from 'react';
import {
  AlertTriangle,
  Crosshair,
  Power,
  RotateCcw,
  Save,
  ShieldAlert,
  ShieldCheck,
  Sliders,
  Zap,
} from 'lucide-react';
import { isVbusNominal } from '../protocol/parser';
import { decodeOdriveAxisError, SystemStateName } from '../protocol/schema';
import { useWheelStore } from '../store/useWheelStore';

function stateBadgeStyle(state: SystemStateName): string {
  switch (state) {
    case 'ACTIVE_FFB':
      return 'border-racing/60 bg-racing/20 text-orange-200 shadow-[0_0_12px_rgba(255,85,0,0.2)]';
    case 'READY_IDLE':
      return 'border-ok/50 bg-ok/15 text-emerald-300';
    case 'CALIBRATE':
      return 'border-telemetry/50 bg-telemetry/15 text-cyan-200';
    case 'FAULT':
      return 'border-fault/60 bg-fault/20 text-red-300';
    case 'WAIT_ODRIVE':
    case 'BOOT':
      return 'border-warn/50 bg-warn/15 text-amber-200';
    default:
      return 'border-border bg-surface-elevated text-slate-400';
  }
}

export const StatusBar: React.FC = () => {
  const {
    connStatus,
    fsmState,
    vbusVolts,
    odriveErr,
    teleHz,
    setTeleHz,
    dirtyKeys,
    flashSaveBlocked,
    arm,
    disarm,
    calibrate,
    zeroCenter,
    clearFaults,
    saveToFlash,
  } = useWheelStore();

  const isConnected = connStatus === 'connected';
  const isArmed = fsmState === 'ACTIVE_FFB';
  const isCalibrating = fsmState === 'CALIBRATE';
  const vbusOk = vbusVolts !== null && isVbusNominal(vbusVolts);
  const decodedErrors = decodeOdriveAxisError(odriveErr);
  const dirtyCount = dirtyKeys.size;

  const canSave = isConnected && !flashSaveBlocked;

  return (
    <div className="flex flex-wrap items-center justify-between gap-2 border-b border-border bg-surface px-4 py-2.5">
      {/* Left: Telemetry Status Indicators */}
      <div className="flex flex-wrap items-center gap-2.5">
        {/* SafetyFsm Pill */}
        <div
          className={`flex items-center gap-2 rounded-md border px-2.5 py-1 text-xs font-bold tracking-wide ${stateBadgeStyle(
            fsmState
          )}`}
        >
          {isArmed ? (
            <Zap className="h-3.5 w-3.5 text-racing" />
          ) : fsmState === 'FAULT' ? (
            <ShieldAlert className="h-3.5 w-3.5 text-fault" />
          ) : (
            <ShieldCheck className="h-3.5 w-3.5" />
          )}
          <span className="font-mono">{fsmState}</span>
        </div>

        {/* Vbus Voltage */}
        <div
          className={`flex items-center gap-1.5 rounded-md border px-2.5 py-1 text-xs ${
            vbusVolts === null
              ? 'border-border bg-bg/60 text-slate-400'
              : vbusOk
                ? 'border-ok/35 bg-ok/10 text-emerald-300'
                : 'border-fault/50 bg-fault/15 text-red-300'
          }`}
          title="ODrive DC Bus Voltage (Nominal 18.0–28.0 V)"
        >
          <span className="text-[10px] font-semibold tracking-wider text-slate-400 uppercase">
            Vbus
          </span>
          <span className="font-mono font-bold tabular-nums">
            {vbusVolts !== null ? `${vbusVolts.toFixed(1)} V` : '--.- V'}
          </span>
        </div>

        {/* ODrive Error */}
        <div
          className={`flex items-center gap-1.5 rounded-md border px-2.5 py-1 text-xs ${
            odriveErr === 0
              ? 'border-border bg-bg/60 text-slate-300'
              : 'border-fault/60 bg-fault/15 text-red-300'
          }`}
          title={
            decodedErrors.length > 0
              ? `ODrive axis0.error flags: ${decodedErrors.join(', ')}`
              : 'ODrive axis0.error = 0 (No Faults)'
          }
        >
          {odriveErr !== 0 && <AlertTriangle className="h-3.5 w-3.5 text-fault" />}
          <span className="text-[10px] font-semibold tracking-wider text-slate-400 uppercase">
            ODrive Err
          </span>
          <span className="font-mono font-bold tabular-nums">
            {odriveErr === 0
              ? '0'
              : `${odriveErr} (0x${odriveErr.toString(16).toUpperCase()})`}
          </span>
        </div>

        {/* Telemetry Rate */}
        <div className="flex items-center gap-1.5 rounded-md border border-border bg-bg/60 px-2 py-1 text-xs">
          <span className="text-[10px] font-semibold tracking-wider text-slate-400 uppercase">
            Tele
          </span>
          <select
            value={teleHz}
            onChange={(e) => setTeleHz(Number(e.target.value))}
            disabled={!isConnected}
            className="bg-transparent font-mono text-xs font-semibold text-telemetry outline-none disabled:opacity-50"
          >
            <option value={50} className="bg-surface text-slate-100">
              50 Hz
            </option>
            <option value={30} className="bg-surface text-slate-100">
              30 Hz
            </option>
            <option value={10} className="bg-surface text-slate-100">
              10 Hz
            </option>
            <option value={0} className="bg-surface text-slate-100">
              Off
            </option>
          </select>
        </div>
      </div>

      {/* Right: Action & Safety Controls */}
      <div className="flex flex-wrap items-center gap-2">
        <button
          type="button"
          onClick={() => void calibrate()}
          disabled={!isConnected || isArmed || isCalibrating}
          title="Run ODrive encoder offset calibration (sys.cal!)"
          className="flex items-center gap-1.5 rounded-md border border-border bg-surface-elevated px-2.5 py-1.5 text-xs font-medium text-slate-200 transition hover:border-telemetry/50 hover:text-telemetry disabled:cursor-not-allowed disabled:opacity-40"
        >
          <Sliders className="h-3.5 w-3.5" />
          <span>Calibrate</span>
        </button>

        <button
          type="button"
          onClick={() => void zeroCenter()}
          disabled={!isConnected}
          title="Set current physical angle as 0° steering center (axis.zero!)"
          className="flex items-center gap-1.5 rounded-md border border-border bg-surface-elevated px-2.5 py-1.5 text-xs font-medium text-slate-200 transition hover:border-telemetry/50 hover:text-telemetry disabled:cursor-not-allowed disabled:opacity-40"
        >
          <Crosshair className="h-3.5 w-3.5" />
          <span>Zero Center</span>
        </button>

        {isArmed ? (
          <button
            type="button"
            onClick={() => void disarm()}
            disabled={!isConnected}
            title="Immediately drop torque to 0 Nm and set ODrive IDLE (sys.disarm!)"
            className="flex items-center gap-1.5 rounded-md border border-fault bg-fault px-4 py-1.5 text-xs font-bold tracking-wide text-white shadow-[0_0_16px_rgba(239,68,68,0.35)] transition hover:bg-red-500 disabled:opacity-40"
          >
            <Power className="h-3.5 w-3.5" />
            <span>DISARM</span>
          </button>
        ) : (
          <button
            type="button"
            onClick={() => void arm()}
            disabled={!isConnected || fsmState === 'CALIBRATE' || fsmState === 'FAULT'}
            title="Enable Closed-Loop Torque FFB (sys.arm!)"
            className="flex items-center gap-1.5 rounded-md border border-racing bg-racing px-4 py-1.5 text-xs font-bold tracking-wide text-white shadow-[0_0_16px_rgba(255,85,0,0.35)] transition hover:bg-orange-500 disabled:cursor-not-allowed disabled:opacity-40"
          >
            <Zap className="h-3.5 w-3.5" />
            <span>ARM FFB</span>
          </button>
        )}

        <button
          type="button"
          onClick={() => void clearFaults()}
          disabled={!isConnected}
          title="Clear ODrive and SafetyFsm faults (sys.clear!)"
          className="flex items-center gap-1.5 rounded-md border border-border bg-surface-elevated px-2.5 py-1.5 text-xs font-medium text-slate-200 transition hover:border-warn/60 hover:text-amber-300 disabled:cursor-not-allowed disabled:opacity-40"
        >
          <RotateCcw className="h-3.5 w-3.5" />
          <span>Clear Faults</span>
        </button>

        <button
          type="button"
          onClick={() => void saveToFlash()}
          disabled={!canSave}
          title={
            flashSaveBlocked
              ? 'Save blocked while ACTIVE_FFB or CALIBRATE is active (STM32 single-bank Flash stall guard)'
              : 'Save PersistedConfig to STM32 Flash Page 127 (sys.save!)'
          }
          className={`flex items-center gap-1.5 rounded-md border px-3 py-1.5 text-xs font-semibold transition disabled:cursor-not-allowed disabled:opacity-40 ${
            dirtyCount > 0 && canSave
              ? 'border-warn/70 bg-warn/20 text-amber-200 shadow-[0_0_12px_rgba(245,158,11,0.25)] hover:bg-warn/30'
              : 'border-ok/40 bg-ok/10 text-emerald-300 hover:bg-ok/20'
          }`}
        >
          <Save className="h-3.5 w-3.5" />
          <span>Save to Flash</span>
          {dirtyCount > 0 && (
            <span className="rounded-full bg-warn px-1.5 py-0.2 font-mono text-[10px] font-bold text-black tabular-nums">
              {dirtyCount}
            </span>
          )}
        </button>
      </div>
    </div>
  );
};
