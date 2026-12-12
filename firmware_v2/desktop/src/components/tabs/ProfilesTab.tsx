import React, { useRef, useState } from 'react';
import { Check, Download, RotateCcw, Upload } from 'lucide-react';
import { exportProfile, importProfile, PRESETS } from '../../protocol/presets';
import { useWheelStore } from '../../store/useWheelStore';

const ACCENT_BORDER: Record<'racing' | 'telemetry' | 'ok' | 'warn', string> = {
  racing: 'border-racing/40 hover:border-racing',
  telemetry: 'border-telemetry/40 hover:border-telemetry',
  ok: 'border-ok/40 hover:border-ok',
  warn: 'border-warn/40 hover:border-warn',
};

const ACCENT_BADGE: Record<'racing' | 'telemetry' | 'ok' | 'warn', string> = {
  racing: 'border-racing/40 bg-racing/15 text-orange-200',
  telemetry: 'border-telemetry/40 bg-telemetry/15 text-cyan-200',
  ok: 'border-ok/40 bg-ok/15 text-emerald-200',
  warn: 'border-warn/40 bg-warn/15 text-amber-200',
};

export const ProfilesTab: React.FC = () => {
  const { currentParams, connStatus, applyParamBatch, loadFactoryDefaults } = useWheelStore();
  const fileInputRef = useRef<HTMLInputElement | null>(null);
  const [statusMsg, setStatusMsg] = useState<{ kind: 'ok' | 'err'; text: string } | null>(null);
  const [appliedId, setAppliedId] = useState<string | null>(null);

  const handleApplyPreset = async (id: string) => {
    const preset = PRESETS.find((p) => p.id === id);
    if (!preset) return;
    await applyParamBatch(preset.params, preset.name);
    setAppliedId(id);
    setStatusMsg({
      kind: 'ok',
      text:
        connStatus === 'connected'
          ? `Applied "${preset.name}" to active RAM. Click "Save to Flash" in the top bar to persist.`
          : `Loaded "${preset.name}" into editor (offline). Connect wheel to push settings.`,
    });
  };

  const handleExport = () => {
    const json = exportProfile('STM32-FFB-Custom', currentParams);
    const blob = new Blob([json], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `ffb-wheel-profile-${new Date().toISOString().slice(0, 10)}.json`;
    a.click();
    URL.revokeObjectURL(url);
    setStatusMsg({ kind: 'ok', text: 'Profile exported as diy-ffb-wheel/v1 JSON.' });
  };

  const handleImportFile = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    e.target.value = '';
    if (!file) return;
    try {
      const text = await file.text();
      const imported = importProfile(text);
      await applyParamBatch(imported.params, imported.name);
      setAppliedId(null);
      setStatusMsg({
        kind: 'ok',
        text: `Imported "${imported.name}" (${Object.keys(imported.params).length} parameters).`,
      });
    } catch (err) {
      setStatusMsg({
        kind: 'err',
        text: err instanceof Error ? err.message : 'Failed to import JSON profile.',
      });
    }
  };

  const handleDefaults = async () => {
    await loadFactoryDefaults();
    setAppliedId('safe_test');
    setStatusMsg({
      kind: 'ok',
      text: 'Sent sys.defaults! to firmware RAM.',
    });
  };

  return (
    <div className="space-y-4">
      {/* Toolbar */}
      <div className="flex flex-wrap items-center justify-between gap-3 rounded-xl border border-border bg-surface p-4">
        <div>
          <h2 className="text-sm font-bold text-slate-100">Driving Profiles &amp; Presets</h2>
          <p className="text-xs text-slate-400">
            One-click motorsport presets or JSON profile backup (schema{' '}
            <span className="font-mono text-slate-300">diy-ffb-wheel/v1</span>).
          </p>
        </div>

        <div className="flex flex-wrap items-center gap-2">
          <button
            type="button"
            onClick={handleExport}
            className="flex items-center gap-1.5 rounded-lg border border-border bg-surface-elevated px-3 py-2 text-xs font-semibold text-slate-200 transition hover:border-telemetry/60 hover:text-telemetry"
          >
            <Download className="h-3.5 w-3.5" />
            <span>Export JSON</span>
          </button>

          <button
            type="button"
            onClick={() => fileInputRef.current?.click()}
            className="flex items-center gap-1.5 rounded-lg border border-border bg-surface-elevated px-3 py-2 text-xs font-semibold text-slate-200 transition hover:border-racing/60 hover:text-racing"
          >
            <Upload className="h-3.5 w-3.5" />
            <span>Import JSON</span>
          </button>
          <input
            ref={fileInputRef}
            type="file"
            accept=".json,application/json"
            onChange={(e) => void handleImportFile(e)}
            className="hidden"
          />

          <button
            type="button"
            disabled={connStatus !== 'connected'}
            onClick={() => void handleDefaults()}
            title="Send sys.defaults! to reset firmware RAM to factory defaults"
            className="flex items-center gap-1.5 rounded-lg border border-warn/40 bg-warn/10 px-3 py-2 text-xs font-semibold text-amber-200 transition hover:bg-warn/20 disabled:cursor-not-allowed disabled:opacity-40"
          >
            <RotateCcw className="h-3.5 w-3.5" />
            <span>Firmware Defaults</span>
          </button>
        </div>
      </div>

      {statusMsg && (
        <div
          className={`rounded-lg border px-4 py-2.5 text-xs ${
            statusMsg.kind === 'ok'
              ? 'border-ok/40 bg-ok/10 text-emerald-200'
              : 'border-fault/50 bg-fault/15 text-red-200'
          }`}
        >
          {statusMsg.text}
        </div>
      )}

      {/* Visual Preset Cards */}
      <div className="grid grid-cols-1 gap-4 md:grid-cols-2 xl:grid-cols-3">
        {PRESETS.map((preset) => {
          const isApplied = appliedId === preset.id;
          return (
            <div
              key={preset.id}
              className={`flex flex-col justify-between rounded-xl border bg-surface p-4 transition ${
                ACCENT_BORDER[preset.accent]
              }`}
            >
              <div>
                <div className="flex items-center justify-between gap-2">
                  <span
                    className={`rounded border px-2 py-0.5 font-mono text-[10px] font-bold tracking-wider ${
                      ACCENT_BADGE[preset.accent]
                    }`}
                  >
                    {preset.badge}
                  </span>
                  <span className="font-mono text-xs text-slate-400 tabular-nums">
                    {preset.params['axis.range']}° · {preset.params['axis.max_nm'].toFixed(2)} Nm
                  </span>
                </div>

                <h3 className="mt-3 text-base font-bold text-slate-100">{preset.name}</h3>
                <div className="text-xs font-medium text-slate-400">{preset.subtitle}</div>
                <p className="mt-2 text-xs leading-relaxed text-slate-400">{preset.description}</p>

                {/* Key telemetry parameter pills */}
                <div className="mt-3 grid grid-cols-3 gap-1.5 font-mono text-[10px] tabular-nums">
                  <div className="rounded border border-border bg-bg/70 px-2 py-1 text-slate-300">
                    Gain {preset.params['fx.gain']}%
                  </div>
                  <div className="rounded border border-border bg-bg/70 px-2 py-1 text-slate-300">
                    LPF {preset.params['axis.lpf']} Hz
                  </div>
                  <div className="rounded border border-border bg-bg/70 px-2 py-1 text-slate-300">
                    BaseDmp {preset.params['fx.base_damper']}%
                  </div>
                  <div className="rounded border border-border bg-bg/70 px-2 py-1 text-slate-300">
                    BaseFri {preset.params['fx.base_friction']}%
                  </div>
                  <div className="rounded border border-border bg-bg/70 px-2 py-1 text-slate-300">
                    Smooth {preset.params['fx.smooth']}%
                  </div>
                  <div className="rounded border border-border bg-bg/70 px-2 py-1 text-slate-300">
                    AntiOsc {preset.params['fx.anti_osc']}%
                  </div>
                </div>
              </div>

              <button
                type="button"
                onClick={() => void handleApplyPreset(preset.id)}
                className={`mt-4 flex w-full items-center justify-center gap-1.5 rounded-lg border px-3 py-2 text-xs font-bold transition ${
                  isApplied
                    ? 'border-ok/60 bg-ok/20 text-emerald-200'
                    : 'border-border bg-surface-elevated text-slate-100 hover:border-racing hover:bg-racing/20'
                }`}
              >
                {isApplied && <Check className="h-3.5 w-3.5" />}
                <span>{isApplied ? 'Applied' : 'Apply Preset'}</span>
              </button>
            </div>
          );
        })}
      </div>
    </div>
  );
};
