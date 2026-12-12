import React from 'react';
import { AlertTriangle, Compass, Shield, Sliders } from 'lucide-react';
import { ParamSlider } from '../common/ParamSlider';
import { ParamToggle } from '../common/ParamToggle';
import { useWheelStore } from '../../store/useWheelStore';

export const SteeringTab: React.FC = () => {
  const { currentParams } = useWheelStore();
  const maxNm = currentParams['axis.max_nm'] ?? 0.5;

  return (
    <div className="space-y-4">
      {maxNm > 1.5 && (
        <div className="flex items-center gap-3 rounded-xl border border-warn/50 bg-warn/10 px-4 py-3 text-xs text-amber-200">
          <AlertTriangle className="h-4 w-4 shrink-0 text-warn" />
          <span>
            High Torque Limit active (<strong>{maxNm.toFixed(2)} Nm</strong>). Ensure steering sign
            and Soft-Lock restoring direction are verified before sustained driving.
          </span>
        </div>
      )}

      <div className="grid grid-cols-1 gap-4 lg:grid-cols-2">
        {/* Geometry & Direction */}
        <section className="rounded-xl border border-border bg-surface p-4">
          <div className="mb-3 flex items-center gap-2 border-b border-border pb-2.5">
            <Compass className="h-4 w-4 text-telemetry" />
            <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
              Steering Geometry &amp; Polarity
            </h2>
          </div>
          <div className="space-y-2.5">
            <ParamSlider paramKey="axis.range" accent="cyan" />
            <ParamToggle paramKey="axis.invert" />
            <ParamToggle paramKey="axis.invert_ffb" />
          </div>
        </section>

        {/* Torque & Filtering */}
        <section className="rounded-xl border border-border bg-surface p-4">
          <div className="mb-3 flex items-center gap-2 border-b border-border pb-2.5">
            <Sliders className="h-4 w-4 text-racing" />
            <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
              Torque Clamping &amp; Velocity Filter
            </h2>
          </div>
          <div className="space-y-2.5">
            <ParamSlider paramKey="axis.max_nm" accent="racing" dangerThreshold={1.5} />
            <ParamSlider paramKey="axis.lpf" accent="cyan" />
            <ParamSlider paramKey="axis.slew" accent="racing" />
          </div>
        </section>

        {/* Soft-Lock Endstops */}
        <section className="rounded-xl border border-border bg-surface p-4">
          <div className="mb-3 flex items-center gap-2 border-b border-border pb-2.5">
            <Compass className="h-4 w-4 text-racing" />
            <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
              Soft-Lock Endstop Wall
            </h2>
          </div>
          <div className="space-y-2.5">
            <ParamSlider paramKey="axis.sl_stiff" accent="racing" />
            <ParamSlider paramKey="axis.sl_damp" accent="cyan" />
          </div>
        </section>

        {/* Runaway Protection */}
        <section className="rounded-xl border border-border bg-surface p-4">
          <div className="mb-3 flex items-center gap-2 border-b border-border pb-2.5">
            <Shield className="h-4 w-4 text-fault" />
            <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
              SafetyFsm Overspeed Guard
            </h2>
          </div>
          <div className="space-y-2.5">
            <ParamSlider paramKey="axis.max_vel" accent="cyan" />
            <div className="rounded-lg border border-border bg-bg/60 p-3 text-[11px] leading-relaxed text-slate-400">
              SafetyFsm automatically trips to <span className="font-mono text-fault">FAULT</span>{' '}
              if USB disconnects/suspends, ODrive UART is silent &gt; 50 ms, Vbus leaves 18–28 V,{' '}
              <span className="font-mono">axis0.error != 0</span>, or wheel speed exceeds{' '}
              <span className="font-mono text-slate-200">axis.max_vel</span>.
            </div>
          </div>
        </section>
      </div>
    </div>
  );
};
