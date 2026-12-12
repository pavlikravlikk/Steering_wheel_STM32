import React, { useEffect, useRef } from 'react';
import { PEDAL_CHANNELS } from '../../protocol/schema';
import { telemetryBus } from '../../services/telemetryBus';

export const InputsPanel: React.FC = () => {
  const barRefs = useRef<Array<HTMLDivElement | null>>([null, null, null]);
  const pctRefs = useRef<Array<HTMLDivElement | null>>([null, null, null]);
  const rawRefs = useRef<Array<HTMLSpanElement | null>>([null, null, null]);
  const btnRefs = useRef<Array<HTMLDivElement | null>>([]);
  const btnHexRef = useRef<HTMLSpanElement | null>(null);

  useEffect(() => {
    let rafId = 0;

    const tick = () => {
      const frame = telemetryBus.latest;
      const hid = frame ? frame.hidPedals : [0, 0, 0];
      const raw = frame ? frame.rawPedals : [0, 0, 0];
      const mask = frame ? frame.buttonsMask : 0;
      const hex = frame ? frame.btnHex.padStart(8, '0') : '00000000';

      for (let i = 0; i < 3; i++) {
        const pct = Math.max(0, Math.min(100, (hid[i] / 65535) * 100));
        const barEl = barRefs.current[i];
        const pctEl = pctRefs.current[i];
        const rawEl = rawRefs.current[i];
        if (barEl) {
          barEl.style.height = `${pct.toFixed(1)}%`;
        }
        if (pctEl) {
          pctEl.textContent = `${Math.round(pct)}%`;
        }
        if (rawEl) {
          rawEl.textContent = String(raw[i]);
        }
      }

      for (let b = 0; b < 32; b++) {
        const cell = btnRefs.current[b];
        if (!cell) continue;
        const pressed = ((mask >>> b) & 1) === 1;
        cell.dataset.active = pressed ? '1' : '0';
      }

      if (btnHexRef.current) {
        btnHexRef.current.textContent = `0x${hex}`;
      }

      rafId = window.requestAnimationFrame(tick);
    };

    rafId = window.requestAnimationFrame(tick);
    return () => window.cancelAnimationFrame(rafId);
  }, []);

  const barGradients = [
    'from-emerald-600 to-emerald-400',
    'from-red-600 to-rose-400',
    'from-cyan-600 to-sky-400',
  ];

  return (
    <div className="grid grid-cols-1 gap-4 lg:grid-cols-12">
      {/* 3 Vertical Gradient Pedal Bars */}
      <div className="rounded-xl border border-border bg-surface p-4 lg:col-span-5">
        <div className="mb-3 flex items-center justify-between">
          <h2 className="text-xs font-bold tracking-wider text-slate-300 uppercase">
            Pedal Channels (16-Bit HID)
          </h2>
          <span className="font-mono text-[10px] text-slate-500">PC0 · PC1 · PC2</span>
        </div>

        <div className="grid grid-cols-3 gap-4">
          {PEDAL_CHANNELS.map((ch, idx) => (
            <div
              key={ch.id}
              className="flex flex-col items-center rounded-lg border border-border bg-bg/70 p-3"
            >
              <div
                ref={(el) => {
                  pctRefs.current[idx] = el;
                }}
                className="mb-2 font-mono text-sm font-bold text-slate-100 tabular-nums"
              >
                0%
              </div>

              <div className="relative flex h-32 w-8 items-end overflow-hidden rounded-md border border-border bg-[#0B0E14] p-0.5">
                <div
                  ref={(el) => {
                    barRefs.current[idx] = el;
                  }}
                  style={{ height: '0%' }}
                  className={`w-full rounded-sm bg-gradient-to-t ${barGradients[idx]} transition-[height] duration-75`}
                />
              </div>

              <div className="mt-2 text-xs font-semibold text-slate-300">{ch.label}</div>
              <div className="mt-0.5 font-mono text-[10px] text-slate-500 tabular-nums">
                raw{' '}
                <span
                  ref={(el) => {
                    rawRefs.current[idx] = el;
                  }}
                >
                  0
                </span>
              </div>
            </div>
          ))}
        </div>
      </div>

      {/* 32-Button Matrix */}
      <div className="rounded-xl border border-border bg-surface p-4 lg:col-span-7">
        <div className="mb-3 flex items-center justify-between">
          <h2 className="text-xs font-bold tracking-wider text-slate-300 uppercase">
            HID Button Matrix (32 Inputs)
          </h2>
          <span
            ref={btnHexRef}
            className="rounded border border-border bg-bg px-2 py-0.5 font-mono text-xs font-semibold text-telemetry tabular-nums"
          >
            0x00000000
          </span>
        </div>

        <div className="grid grid-cols-8 gap-1.5 sm:grid-cols-8">
          {Array.from({ length: 32 }, (_, idx) => (
            <div
              key={idx}
              ref={(el) => {
                btnRefs.current[idx] = el;
              }}
              data-active="0"
              className="flex h-9 items-center justify-center rounded-md border border-border bg-bg/70 font-mono text-xs font-semibold text-slate-500 tabular-nums transition data-[active=1]:border-racing data-[active=1]:bg-racing/25 data-[active=1]:text-white data-[active=1]:shadow-[0_0_10px_rgba(255,85,0,0.35)]"
            >
              {idx + 1}
            </div>
          ))}
        </div>
      </div>
    </div>
  );
};
