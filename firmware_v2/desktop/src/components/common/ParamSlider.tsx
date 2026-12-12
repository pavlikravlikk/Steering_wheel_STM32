import React, { useEffect, useState } from 'react';
import { HelpCircle } from 'lucide-react';
import { PARAM_SCHEMA } from '../../protocol/schema';
import { useWheelStore } from '../../store/useWheelStore';

interface ParamSliderProps {
  paramKey: string;
  accent?: 'racing' | 'cyan';
  dangerThreshold?: number;
}

export const ParamSlider: React.FC<ParamSliderProps> = ({
  paramKey,
  accent = 'racing',
  dangerThreshold,
}) => {
  const spec = PARAM_SCHEMA[paramKey];
  const { currentParams, dirtyKeys, updateParam } = useWheelStore();
  const value = currentParams[paramKey] ?? spec.default;
  const isDirty = dirtyKeys.has(paramKey);

  const decimals = spec.type === 'float' ? (spec.decimals ?? 2) : 0;
  const [draft, setDraft] = useState<string>(() =>
    spec.type === 'float' ? value.toFixed(decimals) : String(value)
  );

  useEffect(() => {
    setDraft(spec.type === 'float' ? value.toFixed(decimals) : String(value));
  }, [value, spec.type, decimals]);

  const sliderMin = spec.uiMin ?? spec.min;
  const clampedForPct = Math.min(spec.max, Math.max(sliderMin, value));
  const pct =
    spec.max > sliderMin ? ((clampedForPct - sliderMin) / (spec.max - sliderMin)) * 100 : 0;

  const activeColor =
    dangerThreshold !== undefined && value >= dangerThreshold
      ? '#EF4444'
      : accent === 'cyan'
        ? '#00D2FF'
        : '#FF5500';

  const commitDraft = () => {
    const parsed = Number.parseFloat(draft);
    if (!Number.isFinite(parsed)) {
      setDraft(spec.type === 'float' ? value.toFixed(decimals) : String(value));
      return;
    }
    updateParam(paramKey, parsed, true);
  };

  return (
    <div
      className={`rounded-lg border px-3.5 py-2.5 transition ${
        isDirty
          ? 'border-warn/45 bg-warn/[0.04]'
          : 'border-border/80 bg-bg/50 hover:border-slate-700'
      }`}
    >
      <div className="flex items-start justify-between gap-3">
        <div className="min-w-0 flex-1">
          <div className="flex items-center gap-1.5">
            {isDirty && (
              <span
                title="Unsaved change (differs from Flash)"
                className="h-2 w-2 shrink-0 rounded-full bg-warn shadow-[0_0_6px_#F59E0B]"
              />
            )}
            <span className="text-xs font-semibold text-slate-100">{spec.label}</span>
            <span className="font-mono text-[10px] text-slate-500">{paramKey}</span>
            <span className="group relative inline-flex cursor-help items-center text-slate-500 hover:text-telemetry">
              <HelpCircle className="h-3.5 w-3.5" />
              <span className="pointer-events-none absolute bottom-full left-0 z-30 mb-1.5 hidden w-64 rounded-md border border-border bg-[#0B0F15] p-2 text-[11px] leading-relaxed font-normal text-slate-200 shadow-xl group-hover:block">
                {spec.tooltip}
              </span>
            </span>
          </div>
        </div>

        <div className="flex items-center gap-1.5">
          <input
            type="number"
            min={spec.min}
            max={spec.max}
            step={spec.step}
            value={draft}
            onChange={(e) => setDraft(e.target.value)}
            onBlur={commitDraft}
            onKeyDown={(e) => {
              if (e.key === 'Enter') {
                commitDraft();
                (e.target as HTMLInputElement).blur();
              }
            }}
            className="w-20 rounded border border-border bg-surface px-2 py-0.5 text-right font-mono text-xs font-semibold text-slate-100 tabular-nums outline-none focus:border-telemetry"
          />
          {spec.unit && (
            <span className="w-10 font-mono text-[11px] text-slate-400">{spec.unit}</span>
          )}
        </div>
      </div>

      <div className="mt-2.5 flex items-center gap-3">
        <span className="w-10 font-mono text-[10px] text-slate-500 tabular-nums">
          {sliderMin}
        </span>
        <input
          type="range"
          min={sliderMin}
          max={spec.max}
          step={spec.step}
          value={Math.min(spec.max, Math.max(sliderMin, value))}
          onChange={(e) => updateParam(paramKey, Number.parseFloat(e.target.value), false)}
          onMouseUp={(e) =>
            updateParam(paramKey, Number.parseFloat((e.target as HTMLInputElement).value), true)
          }
          onTouchEnd={(e) =>
            updateParam(paramKey, Number.parseFloat((e.target as HTMLInputElement).value), true)
          }
          style={{
            background: `linear-gradient(90deg, ${activeColor} ${pct}%, #1F2633 ${pct}%)`,
          }}
          className={`motorsport-slider flex-1 ${accent === 'cyan' ? 'slider-cyan' : ''}`}
        />
        <span className="w-10 text-right font-mono text-[10px] text-slate-500 tabular-nums">
          {spec.max}
        </span>
      </div>
    </div>
  );
};
