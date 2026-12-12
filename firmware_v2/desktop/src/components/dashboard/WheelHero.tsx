import React, { useEffect, useRef } from 'react';
import { telemetryBus } from '../../services/telemetryBus';
import { useWheelStore } from '../../store/useWheelStore';

const ARC_RADIUS = 132;
const ARC_CIRC = 2 * Math.PI * ARC_RADIUS;
const HALF_ARC_MAX = ARC_CIRC * 0.36; // ±130 degrees visual span from top 12-o'clock

export const WheelHero: React.FC = () => {
  const { currentParams } = useWheelStore();
  const rangeDeg = currentParams['axis.range'] ?? 900;
  const maxNm = Math.max(0.1, currentParams['axis.max_nm'] ?? 0.5);

  const rotorRef = useRef<SVGGElement | null>(null);
  const posArcRef = useRef<SVGPathElement | null>(null);
  const negArcRef = useRef<SVGPathElement | null>(null);
  const angleTextRef = useRef<HTMLDivElement | null>(null);
  const velTextRef = useRef<HTMLDivElement | null>(null);
  const torqueTextRef = useRef<HTMLDivElement | null>(null);
  const torquePctRef = useRef<HTMLSpanElement | null>(null);
  const clipBadgeRef = useRef<HTMLSpanElement | null>(null);
  const softlockBadgeRef = useRef<HTMLSpanElement | null>(null);

  const rangeRef = useRef(rangeDeg);
  const maxNmRef = useRef(maxNm);

  useEffect(() => {
    rangeRef.current = rangeDeg;
    maxNmRef.current = maxNm;
  }, [rangeDeg, maxNm]);

  useEffect(() => {
    let rafId = 0;

    const tick = () => {
      const frame = telemetryBus.latest;
      const deg = frame ? frame.deg : 0;
      const vel = frame ? frame.velDps : 0;
      const torque = frame ? frame.torqueNm : 0;
      const limit = maxNmRef.current;
      const halfLock = rangeRef.current / 2;

      if (rotorRef.current) {
        rotorRef.current.style.transform = `rotate(${deg.toFixed(2)}deg)`;
      }

      const ratio = Math.min(1, Math.abs(torque) / limit);
      const isClipping = Math.abs(torque) >= limit * 0.95 && limit > 0;
      const strokeLen = ratio * HALF_ARC_MAX;

      if (posArcRef.current && negArcRef.current) {
        if (torque >= 0) {
          posArcRef.current.style.strokeDasharray = `${strokeLen.toFixed(1)} ${ARC_CIRC}`;
          posArcRef.current.style.stroke = isClipping ? '#EF4444' : '#FF5500';
          negArcRef.current.style.strokeDasharray = `0 ${ARC_CIRC}`;
        } else {
          negArcRef.current.style.strokeDasharray = `${strokeLen.toFixed(1)} ${ARC_CIRC}`;
          negArcRef.current.style.stroke = isClipping ? '#EF4444' : '#FF5500';
          posArcRef.current.style.strokeDasharray = `0 ${ARC_CIRC}`;
        }
      }

      if (angleTextRef.current) {
        angleTextRef.current.textContent = `${deg >= 0 ? '+' : ''}${deg.toFixed(1)}°`;
      }
      if (velTextRef.current) {
        velTextRef.current.textContent = `${vel >= 0 ? '+' : ''}${vel.toFixed(0)} °/s`;
      }
      if (torqueTextRef.current) {
        torqueTextRef.current.textContent = `${torque >= 0 ? '+' : ''}${torque.toFixed(3)} Nm`;
        torqueTextRef.current.className = `font-mono text-lg font-bold tabular-nums ${
          isClipping ? 'text-fault' : 'text-racing'
        }`;
      }
      if (torquePctRef.current) {
        torquePctRef.current.textContent = `${Math.round(ratio * 100)}%`;
      }
      if (clipBadgeRef.current) {
        clipBadgeRef.current.style.opacity = isClipping ? '1' : '0.22';
        clipBadgeRef.current.className = `rounded border px-2 py-0.5 font-mono text-[10px] font-bold tracking-wider transition ${
          isClipping
            ? 'border-fault bg-fault/25 text-red-200 shadow-[0_0_10px_rgba(239,68,68,0.4)]'
            : 'border-border bg-bg/50 text-slate-500'
        }`;
      }
      if (softlockBadgeRef.current) {
        const atSoftLock = Math.abs(deg) >= halfLock - 1.5;
        softlockBadgeRef.current.style.opacity = atSoftLock ? '1' : '0.28';
        softlockBadgeRef.current.className = `rounded border px-2 py-0.5 font-mono text-[10px] font-bold tracking-wider transition ${
          atSoftLock
            ? 'border-telemetry bg-telemetry/20 text-cyan-200 shadow-[0_0_10px_rgba(0,210,255,0.35)]'
            : 'border-border bg-bg/50 text-slate-500'
        }`;
      }

      rafId = window.requestAnimationFrame(tick);
    };

    rafId = window.requestAnimationFrame(tick);
    return () => window.cancelAnimationFrame(rafId);
  }, []);

  return (
    <div className="flex flex-col justify-between rounded-xl border border-border bg-surface p-4">
      <div className="flex items-center justify-between gap-2">
        <div>
          <h2 className="text-xs font-bold tracking-wider text-slate-300 uppercase">
            Steering &amp; Torque Vector
          </h2>
          <p className="text-[11px] text-slate-500">
            Lock-to-lock {rangeDeg}° (±{rangeDeg / 2}°) · Limit {maxNm.toFixed(2)} Nm
          </p>
        </div>
        <div className="flex items-center gap-1.5">
          <span
            ref={softlockBadgeRef}
            className="rounded border border-border bg-bg/50 px-2 py-0.5 font-mono text-[10px] font-bold tracking-wider text-slate-500"
          >
            SOFT-LOCK
          </span>
          <span
            ref={clipBadgeRef}
            className="rounded border border-border bg-bg/50 px-2 py-0.5 font-mono text-[10px] font-bold tracking-wider text-slate-500"
          >
            CLIPPING
          </span>
        </div>
      </div>

      {/* Hero SVG Wheel + Radial Torque Arc */}
      <div className="relative my-2 flex items-center justify-center">
        <svg viewBox="0 0 320 320" className="h-[270px] w-[270px] select-none">
          <defs>
            <linearGradient id="rimGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stopColor="#2E3748" />
              <stop offset="50%" stopColor="#1B222E" />
              <stop offset="100%" stopColor="#11161F" />
            </linearGradient>
            <linearGradient id="hubGrad" x1="0%" y1="0%" x2="0%" y2="100%">
              <stop offset="0%" stopColor="#1F2735" />
              <stop offset="100%" stopColor="#0D1117" />
            </linearGradient>
          </defs>

          {/* Outer degree tick ring */}
          <circle
            cx="160"
            cy="160"
            r="146"
            fill="none"
            stroke="#1F2633"
            strokeWidth="1.5"
            strokeDasharray="2 10"
          />

          {/* Torque Arc Track (±130° from top) */}
          <path
            d="M 59 245 A 132 132 0 1 1 261 245"
            fill="none"
            stroke="#161C26"
            strokeWidth="10"
            strokeLinecap="round"
          />

          {/* Positive (CW / Right) Torque Arc starting at top 12-o'clock */}
          <path
            ref={posArcRef}
            d="M 160 28 A 132 132 0 1 1 159.9 28"
            fill="none"
            stroke="#FF5500"
            strokeWidth="10"
            strokeLinecap="round"
            strokeDasharray={`0 ${ARC_CIRC}`}
          />

          {/* Negative (CCW / Left) Torque Arc starting at top 12-o'clock */}
          <path
            ref={negArcRef}
            d="M 160 28 A 132 132 0 1 0 160.1 28"
            fill="none"
            stroke="#FF5500"
            strokeWidth="10"
            strokeLinecap="round"
            strokeDasharray={`0 ${ARC_CIRC}`}
          />

          {/* Top center static marker */}
          <polygon points="160,10 155,20 165,20" fill="#00D2FF" />

          {/* Rotating GT / Formula Steering Wheel */}
          <g
            ref={rotorRef}
            style={{
              transformOrigin: '160px 160px',
              willChange: 'transform',
            }}
          >
            {/* Outer rim */}
            <circle
              cx="160"
              cy="160"
              r="102"
              fill="none"
              stroke="url(#rimGrad)"
              strokeWidth="22"
            />
            <circle
              cx="160"
              cy="160"
              r="112.5"
              fill="none"
              stroke="#2C3547"
              strokeWidth="1.5"
            />
            <circle
              cx="160"
              cy="160"
              r="91.5"
              fill="none"
              stroke="#0B0E14"
              strokeWidth="1.5"
            />

            {/* Racing Orange 12-o'clock stripe */}
            <path
              d="M 149 58.6 A 102 102 0 0 1 171 58.6"
              fill="none"
              stroke="#FF5500"
              strokeWidth="22"
            />

            {/* Left, Right, Bottom spokes */}
            <path
              d="M 68 148 L 128 148 L 136 172 L 70 176 Z"
              fill="#1A212D"
              stroke="#2B3548"
              strokeWidth="1.5"
            />
            <path
              d="M 252 148 L 192 148 L 184 172 L 250 176 Z"
              fill="#1A212D"
              stroke="#2B3548"
              strokeWidth="1.5"
            />
            <path
              d="M 142 188 L 178 188 L 172 254 L 148 254 Z"
              fill="#1A212D"
              stroke="#2B3548"
              strokeWidth="1.5"
            />

            {/* Thumb grip buttons on spokes */}
            <circle cx="96" cy="161" r="5" fill="#00D2FF" opacity="0.85" />
            <circle cx="224" cy="161" r="5" fill="#FF5500" opacity="0.85" />
            <circle cx="114" cy="161" r="4" fill="#3B4860" />
            <circle cx="206" cy="161" r="4" fill="#3B4860" />

            {/* Center hub */}
            <circle
              cx="160"
              cy="160"
              r="34"
              fill="url(#hubGrad)"
              stroke="#2E384B"
              strokeWidth="2.5"
            />
            <circle cx="160" cy="160" r="24" fill="none" stroke="#1F2633" strokeWidth="1" />
            {/* 6-bolt hub pattern */}
            {[0, 60, 120, 180, 240, 300].map((a) => {
              const rad = (a * Math.PI) / 180;
              return (
                <circle
                  key={a}
                  cx={160 + Math.cos(rad) * 18}
                  cy={160 + Math.sin(rad) * 18}
                  r="2.2"
                  fill="#64748B"
                />
              );
            })}
            <circle cx="160" cy="160" r="7" fill="#FF5500" />
          </g>
        </svg>
      </div>

      {/* Numeric Readouts */}
      <div className="grid grid-cols-3 gap-2.5">
        <div className="rounded-lg border border-border bg-bg/70 px-3 py-2">
          <div className="text-[10px] font-semibold tracking-wider text-slate-500 uppercase">
            Angle
          </div>
          <div
            ref={angleTextRef}
            className="font-mono text-lg font-bold text-telemetry tabular-nums"
          >
            +0.0°
          </div>
        </div>

        <div className="rounded-lg border border-border bg-bg/70 px-3 py-2">
          <div className="text-[10px] font-semibold tracking-wider text-slate-500 uppercase">
            Velocity
          </div>
          <div
            ref={velTextRef}
            className="font-mono text-lg font-bold text-slate-100 tabular-nums"
          >
            +0 °/s
          </div>
        </div>

        <div className="rounded-lg border border-border bg-bg/70 px-3 py-2">
          <div className="flex items-center justify-between text-[10px] font-semibold tracking-wider text-slate-500 uppercase">
            <span>Torque</span>
            <span ref={torquePctRef} className="font-mono text-slate-400 tabular-nums">
              0%
            </span>
          </div>
          <div
            ref={torqueTextRef}
            className="font-mono text-lg font-bold text-racing tabular-nums"
          >
            +0.000 Nm
          </div>
        </div>
      </div>
    </div>
  );
};
