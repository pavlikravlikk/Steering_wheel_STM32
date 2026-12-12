import React from 'react';
import { HelpCircle } from 'lucide-react';
import { PARAM_SCHEMA } from '../../protocol/schema';
import { useWheelStore } from '../../store/useWheelStore';

interface ParamToggleProps {
  paramKey: string;
}

export const ParamToggle: React.FC<ParamToggleProps> = ({ paramKey }) => {
  const spec = PARAM_SCHEMA[paramKey];
  const { currentParams, dirtyKeys, updateParam } = useWheelStore();
  const checked = Boolean(currentParams[paramKey] ?? spec.default);
  const isDirty = dirtyKeys.has(paramKey);

  return (
    <div
      className={`flex items-center justify-between gap-3 rounded-lg border px-3.5 py-2.5 transition ${
        isDirty
          ? 'border-warn/45 bg-warn/[0.04]'
          : 'border-border/80 bg-bg/50 hover:border-slate-700'
      }`}
    >
      <div className="min-w-0">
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

      <button
        type="button"
        role="switch"
        aria-checked={checked}
        onClick={() => updateParam(paramKey, checked ? 0 : 1, true)}
        className={`flex items-center gap-2 rounded-full border px-2 py-1 transition ${
          checked
            ? 'border-racing/60 bg-racing/20 text-orange-200'
            : 'border-border bg-surface text-slate-400'
        }`}
      >
        <span
          className={`h-3.5 w-3.5 rounded-full transition ${
            checked ? 'bg-racing shadow-[0_0_8px_#FF5500]' : 'bg-slate-600'
          }`}
        />
        <span className="font-mono text-[11px] font-semibold">
          {checked ? 'ON (1)' : 'OFF (0)'}
        </span>
      </button>
    </div>
  );
};
