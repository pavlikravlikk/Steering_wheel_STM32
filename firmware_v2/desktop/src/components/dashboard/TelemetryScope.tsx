import React, { useEffect, useRef, useState } from 'react';
import { Pause, Play, Trash2 } from 'lucide-react';
import { telemetryBus } from '../../services/telemetryBus';
import { useWheelStore } from '../../store/useWheelStore';

export const TelemetryScope: React.FC = () => {
  const { currentParams } = useWheelStore();
  const maxNm = Math.max(0.5, currentParams['axis.max_nm'] ?? 0.5);

  const [windowSec, setWindowSec] = useState<number>(10);
  const [velScale, setVelScale] = useState<number>(1000);
  const [paused, setPaused] = useState<boolean>(false);

  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const windowSecRef = useRef(windowSec);
  const velScaleRef = useRef(velScale);
  const pausedRef = useRef(paused);
  const maxNmRef = useRef(maxNm);

  useEffect(() => {
    windowSecRef.current = windowSec;
  }, [windowSec]);

  useEffect(() => {
    velScaleRef.current = velScale;
  }, [velScale]);

  useEffect(() => {
    pausedRef.current = paused;
  }, [paused]);

  useEffect(() => {
    maxNmRef.current = maxNm;
  }, [maxNm]);

  useEffect(() => {
    let rafId = 0;

    const draw = () => {
      const canvas = canvasRef.current;
      if (canvas && !pausedRef.current) {
        const rect = canvas.getBoundingClientRect();
        const dpr = Math.min(window.devicePixelRatio || 1, 2);
        const targetW = Math.max(200, Math.round(rect.width * dpr));
        const targetH = Math.max(140, Math.round(rect.height * dpr));
        if (canvas.width !== targetW || canvas.height !== targetH) {
          canvas.width = targetW;
          canvas.height = targetH;
        }

        const ctx = canvas.getContext('2d');
        if (ctx) {
          ctx.save();
          ctx.scale(dpr, dpr);

          const w = rect.width;
          const h = rect.height;
          const midY = h / 2;
          const padY = 18;
          const halfSpan = Math.max(20, midY - padY);

          ctx.fillStyle = '#090B0E';
          ctx.fillRect(0, 0, w, h);

          // Horizontal grid lines
          ctx.strokeStyle = '#171D28';
          ctx.lineWidth = 1;
          for (const frac of [-1, -0.5, 0.5, 1]) {
            const y = midY - frac * halfSpan;
            ctx.beginPath();
            ctx.moveTo(0, y);
            ctx.lineTo(w, y);
            ctx.stroke();
          }

          // Vertical time divisions
          const cols = 5;
          for (let i = 1; i < cols; i++) {
            const x = (w * i) / cols;
            ctx.beginPath();
            ctx.moveTo(x, 0);
            ctx.lineTo(x, h);
            ctx.stroke();
          }

          // Zero centerline
          ctx.strokeStyle = '#2A3446';
          ctx.lineWidth = 1.2;
          ctx.beginPath();
          ctx.moveTo(0, midY);
          ctx.lineTo(w, midY);
          ctx.stroke();

          const samples = telemetryBus.samples;
          const winMs = windowSecRef.current * 1000;
          const now = telemetryBus.lastUpdatedAt > 0 ? telemetryBus.lastUpdatedAt : performance.now();
          const minT = now - winMs;

          const torqueLimit = Math.max(0.2, maxNmRef.current);
          const vScale = velScaleRef.current;

          if (samples.length >= 2) {
            // Velocity trace (cyan)
            ctx.strokeStyle = '#00D2FF';
            ctx.lineWidth = 1.6;
            ctx.beginPath();
            let started = false;
            for (let i = 0; i < samples.length; i++) {
              const s = samples[i];
              if (s.t < minT) continue;
              const x = ((s.t - minT) / winMs) * w;
              const y = midY - Math.max(-1, Math.min(1, s.velDps / vScale)) * halfSpan;
              if (!started) {
                ctx.moveTo(x, y);
                started = true;
              } else {
                ctx.lineTo(x, y);
              }
            }
            ctx.stroke();

            // Torque trace (racing orange)
            ctx.strokeStyle = '#FF5500';
            ctx.lineWidth = 2.1;
            ctx.beginPath();
            started = false;
            for (let i = 0; i < samples.length; i++) {
              const s = samples[i];
              if (s.t < minT) continue;
              const x = ((s.t - minT) / winMs) * w;
              const y = midY - Math.max(-1, Math.min(1, s.torqueNm / torqueLimit)) * halfSpan;
              if (!started) {
                ctx.moveTo(x, y);
                started = true;
              } else {
                ctx.lineTo(x, y);
              }
            }
            ctx.stroke();
          }

          // Axis scale annotations
          ctx.font = '10px ui-monospace, SFMono-Regular, Menlo, monospace';
          ctx.fillStyle = '#FF7A33';
          ctx.fillText(`+${torqueLimit.toFixed(2)} Nm`, 8, 13);
          ctx.fillText(`-${torqueLimit.toFixed(2)} Nm`, 8, h - 6);

          ctx.fillStyle = '#38BDF8';
          const vTop = `+${vScale} °/s`;
          const vBot = `-${vScale} °/s`;
          ctx.fillText(vTop, w - ctx.measureText(vTop).width - 8, 13);
          ctx.fillText(vBot, w - ctx.measureText(vBot).width - 8, h - 6);

          ctx.restore();
        }
      }

      rafId = window.requestAnimationFrame(draw);
    };

    rafId = window.requestAnimationFrame(draw);
    return () => window.cancelAnimationFrame(rafId);
  }, []);

  return (
    <div className="flex flex-col rounded-xl border border-border bg-surface p-4">
      <div className="mb-3 flex flex-wrap items-center justify-between gap-2">
        <div className="flex items-center gap-4">
          <div>
            <h2 className="text-xs font-bold tracking-wider text-slate-300 uppercase">
              Live Telemetry Oscilloscope
            </h2>
            <div className="mt-0.5 flex items-center gap-3 text-[11px]">
              <span className="flex items-center gap-1.5 text-slate-300">
                <span className="h-2 w-2 rounded-full bg-racing" />
                Torque (Nm)
              </span>
              <span className="flex items-center gap-1.5 text-slate-300">
                <span className="h-2 w-2 rounded-full bg-telemetry" />
                Velocity (°/s)
              </span>
            </div>
          </div>
        </div>

        <div className="flex flex-wrap items-center gap-2">
          <div className="flex items-center rounded-md border border-border bg-bg/70 p-0.5 text-[11px] font-mono">
            {[5, 10, 20].map((sec) => (
              <button
                key={sec}
                type="button"
                onClick={() => setWindowSec(sec)}
                className={`rounded px-2 py-0.5 transition ${
                  windowSec === sec
                    ? 'bg-surface-elevated font-semibold text-white'
                    : 'text-slate-400 hover:text-slate-200'
                }`}
              >
                {sec}s
              </button>
            ))}
          </div>

          <select
            value={velScale}
            onChange={(e) => setVelScale(Number(e.target.value))}
            title="Velocity Y-axis scale"
            className="rounded-md border border-border bg-bg/70 px-2 py-1 font-mono text-[11px] text-telemetry outline-none"
          >
            <option value={500} className="bg-surface">
              ±500 °/s
            </option>
            <option value={1000} className="bg-surface">
              ±1000 °/s
            </option>
            <option value={2000} className="bg-surface">
              ±2000 °/s
            </option>
          </select>

          <button
            type="button"
            onClick={() => setPaused((p) => !p)}
            className="flex items-center gap-1 rounded-md border border-border bg-surface-elevated px-2.5 py-1 text-[11px] font-medium text-slate-200 transition hover:border-slate-600"
          >
            {paused ? <Play className="h-3 w-3 text-ok" /> : <Pause className="h-3 w-3" />}
            <span>{paused ? 'Resume' : 'Pause'}</span>
          </button>

          <button
            type="button"
            onClick={() => telemetryBus.clearScope()}
            title="Clear Scope Buffer"
            className="flex items-center gap-1 rounded-md border border-border bg-surface-elevated px-2 py-1 text-[11px] text-slate-300 transition hover:border-slate-600 hover:text-white"
          >
            <Trash2 className="h-3 w-3" />
          </button>
        </div>
      </div>

      <div className="relative min-h-[250px] flex-1 overflow-hidden rounded-lg border border-border bg-bg">
        <canvas ref={canvasRef} className="block h-full w-full" />
      </div>
    </div>
  );
};
