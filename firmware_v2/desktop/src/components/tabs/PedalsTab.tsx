import React, { useEffect, useRef } from 'react';
import { Crosshair } from 'lucide-react';
import { PEDAL_CHANNELS } from '../../protocol/schema';
import { telemetryBus } from '../../services/telemetryBus';
import { useWheelStore } from '../../store/useWheelStore';
import { ParamSlider } from '../common/ParamSlider';
import { ParamToggle } from '../common/ParamToggle';

const PedalCurvePreview: React.FC<{ gamma: number; dzLo: number; dzHi: number; color: string }> = ({
  gamma,
  dzLo,
  dzHi,
  color,
}) => {
  const points: string[] = [];
  const w = 140;
  const h = 64;
  const lo = dzLo / 100;
  const hi = dzHi / 100;
  const span = Math.max(0.05, 1 - lo - hi);

  for (let i = 0; i <= 40; i++) {
    const xNorm = i / 40;
    let yNorm = 0;
    if (xNorm <= lo) {
      yNorm = 0;
    } else if (xNorm >= 1 - hi) {
      yNorm = 1;
    } else {
      const scaled = (xNorm - lo) / span;
      yNorm = Math.pow(Math.max(0, Math.min(1, scaled)), gamma);
    }
    const px = (xNorm * w).toFixed(1);
    const py = (h - yNorm * (h - 6) - 3).toFixed(1);
    points.push(`${px},${py}`);
  }

  return (
    <svg viewBox={`0 0 ${w} ${h}`} className="h-16 w-full rounded border border-border bg-[#090B0E]">
      <line x1="0" y1={h / 2} x2={w} y2={h / 2} stroke="#1B2230" strokeWidth="1" />
      <line x1={w / 2} y1="0" x2={w / 2} y2={h} stroke="#1B2230" strokeWidth="1" />
      <line x1="0" y1={h - 3} x2={w} y2="3" stroke="#1F2633" strokeDasharray="3 3" strokeWidth="1" />
      <polyline fill="none" stroke={color} strokeWidth="2" points={points.join(' ')} />
    </svg>
  );
};

export const PedalsTab: React.FC = () => {
  const { connStatus, currentParams, calPedalMin, calPedalMax } = useWheelStore();
  const isConnected = connStatus === 'connected';

  const barRefs = useRef<Array<HTMLDivElement | null>>([null, null, null]);
  const pctRefs = useRef<Array<HTMLSpanElement | null>>([null, null, null]);
  const rawRefs = useRef<Array<HTMLSpanElement | null>>([null, null, null]);

  useEffect(() => {
    let rafId = 0;
    const tick = () => {
      const frame = telemetryBus.latest;
      const hid = frame ? frame.hidPedals : [0, 0, 0];
      const raw = frame ? frame.rawPedals : [0, 0, 0];
      for (let i = 0; i < 3; i++) {
        const pct = Math.max(0, Math.min(100, (hid[i] / 65535) * 100));
        if (barRefs.current[i]) barRefs.current[i]!.style.width = `${pct.toFixed(1)}%`;
        if (pctRefs.current[i]) pctRefs.current[i]!.textContent = `${Math.round(pct)}%`;
        if (rawRefs.current[i]) rawRefs.current[i]!.textContent = String(raw[i]);
      }
      rafId = window.requestAnimationFrame(tick);
    };
    rafId = window.requestAnimationFrame(tick);
    return () => window.cancelAnimationFrame(rafId);
  }, []);

  return (
    <div className="grid grid-cols-1 gap-4 xl:grid-cols-3">
      {PEDAL_CHANNELS.map((ch, idx) => {
        const gamma = currentParams[`ped.${ch.id}.gamma`] ?? 1.0;
        const dzLo = currentParams[`ped.${ch.id}.dz_lo`] ?? 2;
        const dzHi = currentParams[`ped.${ch.id}.dz_hi`] ?? 2;

        return (
          <section
            key={ch.id}
            className="flex flex-col gap-3 rounded-xl border border-border bg-surface p-4"
          >
            <div className="flex items-center justify-between border-b border-border pb-2.5">
              <div className="flex items-center gap-2">
                <span
                  className="h-3 w-1.5 rounded-full"
                  style={{ backgroundColor: ch.color }}
                />
                <h2 className="text-xs font-bold tracking-wider text-slate-100 uppercase">
                  {ch.label} (CH{ch.id})
                </h2>
              </div>
              <div className="flex items-center gap-2 font-mono text-xs tabular-nums">
                <span className="text-slate-400">
                  raw{' '}
                  <span
                    ref={(el) => {
                      rawRefs.current[idx] = el;
                    }}
                    className="text-slate-200"
                  >
                    0
                  </span>
                </span>
                <span
                  ref={(el) => {
                    pctRefs.current[idx] = el;
                  }}
                  className="font-bold text-white"
                >
                  0%
                </span>
              </div>
            </div>

            {/* Live Horizontal Meter */}
            <div className="h-3 overflow-hidden rounded-full border border-border bg-bg p-0.5">
              <div
                ref={(el) => {
                  barRefs.current[idx] = el;
                }}
                style={{ width: '0%', backgroundColor: ch.color }}
                className="h-full rounded-full transition-[width] duration-75"
              />
            </div>

            {/* Snapshot Cal Buttons */}
            <div className="grid grid-cols-2 gap-2">
              <button
                type="button"
                disabled={!isConnected}
                onClick={() => void calPedalMin(ch.id)}
                className="flex items-center justify-center gap-1.5 rounded-md border border-border bg-surface-elevated px-2.5 py-1.5 text-xs font-semibold text-slate-200 transition hover:border-telemetry/50 hover:text-telemetry disabled:cursor-not-allowed disabled:opacity-40"
              >
                <Crosshair className="h-3.5 w-3.5" />
                <span>Set Min (cal_min!)</span>
              </button>
              <button
                type="button"
                disabled={!isConnected}
                onClick={() => void calPedalMax(ch.id)}
                className="flex items-center justify-center gap-1.5 rounded-md border border-border bg-surface-elevated px-2.5 py-1.5 text-xs font-semibold text-slate-200 transition hover:border-telemetry/50 hover:text-telemetry disabled:cursor-not-allowed disabled:opacity-40"
              >
                <Crosshair className="h-3.5 w-3.5" />
                <span>Set Max (cal_max!)</span>
              </button>
            </div>

            {/* Curve Preview */}
            <div>
              <div className="mb-1 flex items-center justify-between text-[10px] font-semibold tracking-wider text-slate-500 uppercase">
                <span>Response Transfer Curve</span>
                <span className="font-mono text-slate-300 tabular-nums">γ {gamma.toFixed(2)}</span>
              </div>
              <PedalCurvePreview gamma={gamma} dzLo={dzLo} dzHi={dzHi} color={ch.color} />
            </div>

            <div className="space-y-2">
              <ParamToggle paramKey={`ped.${ch.id}.en`} />
              <ParamToggle paramKey={`ped.${ch.id}.inv`} />
              <ParamSlider paramKey={`ped.${ch.id}.min`} accent="cyan" />
              <ParamSlider paramKey={`ped.${ch.id}.max`} accent="cyan" />
              <ParamSlider paramKey={`ped.${ch.id}.dz_lo`} accent="racing" />
              <ParamSlider paramKey={`ped.${ch.id}.dz_hi`} accent="racing" />
              <ParamSlider paramKey={`ped.${ch.id}.gamma`} accent="cyan" />
            </div>
          </section>
        );
      })}
    </div>
  );
};
