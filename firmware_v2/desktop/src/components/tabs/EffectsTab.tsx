import React from 'react';
import { Activity, Waves } from 'lucide-react';
import { ParamSlider } from '../common/ParamSlider';

export const EffectsTab: React.FC = () => {
  return (
    <div className="grid grid-cols-1 gap-4 lg:grid-cols-2">
      {/* DirectInput HID FFB Gains */}
      <section className="rounded-xl border border-border bg-surface p-4">
        <div className="mb-3 flex items-center justify-between border-b border-border pb-2.5">
          <div className="flex items-center gap-2">
            <Activity className="h-4 w-4 text-racing" />
            <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
              DirectInput HID Effect Gains
            </h2>
          </div>
          <span className="font-mono text-[10px] text-slate-500">0–200%</span>
        </div>

        <div className="space-y-2.5">
          <ParamSlider paramKey="fx.gain" accent="racing" />
          <ParamSlider paramKey="fx.constant" accent="racing" />
          <ParamSlider paramKey="fx.periodic" accent="racing" />
          <ParamSlider paramKey="fx.spring" accent="cyan" />
          <ParamSlider paramKey="fx.damper" accent="cyan" />
          <ParamSlider paramKey="fx.friction" accent="cyan" />
        </div>
      </section>

      {/* Local STM32 Conditioning */}
      <section className="rounded-xl border border-border bg-surface p-4">
        <div className="mb-3 flex items-center justify-between border-b border-border pb-2.5">
          <div className="flex items-center gap-2">
            <Waves className="h-4 w-4 text-telemetry" />
            <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
              Local STM32 Conditioning &amp; Filters
            </h2>
          </div>
          <span className="font-mono text-[10px] text-slate-500">ALWAYS-ON DSP</span>
        </div>

        <div className="space-y-2.5">
          <ParamSlider paramKey="fx.base_damper" accent="cyan" />
          <ParamSlider paramKey="fx.base_friction" accent="cyan" />
          <ParamSlider paramKey="fx.anti_osc" accent="cyan" />
          <ParamSlider paramKey="fx.smooth" accent="racing" />
          <ParamSlider paramKey="fx.idle_spring" accent="racing" />

          <div className="rounded-lg border border-border bg-bg/60 p-3 text-[11px] leading-relaxed text-slate-400">
            Active game forces and dissipative forces are clamped independently inside{' '}
            <span className="font-mono text-slate-200">EffectsCalculator</span> so high constant
            gains never erase damping or anti-oscillation stability.
          </div>
        </div>
      </section>
    </div>
  );
};
