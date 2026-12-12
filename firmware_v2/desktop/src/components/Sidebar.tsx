import React from 'react';
import {
  Activity,
  Compass,
  Footprints,
  Gauge,
  Layers,
  Terminal,
} from 'lucide-react';
import { NavTab, useWheelStore } from '../store/useWheelStore';

interface NavItem {
  id: NavTab;
  label: string;
  icon: React.ComponentType<{ className?: string }>;
  prefix?: string;
}

const NAV_ITEMS: NavItem[] = [
  { id: 'dashboard', label: 'Dashboard', icon: Gauge },
  { id: 'steering', label: 'Steering & Safety', icon: Compass, prefix: 'axis.' },
  { id: 'effects', label: 'FFB Effects', icon: Activity, prefix: 'fx.' },
  { id: 'pedals', label: 'Pedals', icon: Footprints, prefix: 'ped.' },
  { id: 'profiles', label: 'Profiles', icon: Layers },
  { id: 'console', label: 'Console', icon: Terminal },
];

export const Sidebar: React.FC = () => {
  const { activeTab, setActiveTab, dirtyKeys } = useWheelStore();

  const hasDirtyForPrefix = (prefix?: string): boolean => {
    if (!prefix) return false;
    for (const k of dirtyKeys) {
      if (k.startsWith(prefix)) return true;
    }
    return false;
  };

  return (
    <aside className="flex w-[76px] shrink-0 flex-col items-center justify-between border-r border-border bg-[#0B0E13] py-3 lg:w-[196px] lg:items-stretch lg:px-2.5">
      <nav className="flex flex-col gap-1.5">
        {NAV_ITEMS.map((item) => {
          const Icon = item.icon;
          const active = activeTab === item.id;
          const dirty = hasDirtyForPrefix(item.prefix);
          return (
            <button
              key={item.id}
              type="button"
              onClick={() => setActiveTab(item.id)}
              title={item.label}
              className={`group relative flex items-center justify-center gap-3 rounded-lg border px-2.5 py-2.5 text-left transition lg:justify-start ${
                active
                  ? 'border-racing/50 bg-racing/15 text-white shadow-[inset_2px_0_0_0_#FF5500]'
                  : 'border-transparent text-slate-400 hover:border-border hover:bg-surface hover:text-slate-100'
              }`}
            >
              <Icon
                className={`h-5 w-5 shrink-0 transition ${
                  active ? 'text-racing' : 'text-slate-400 group-hover:text-slate-200'
                }`}
              />
              <span className="hidden truncate text-[13px] font-medium lg:inline">
                {item.label}
              </span>
              {dirty && (
                <span
                  title="Unsaved changes in this section"
                  className="absolute right-2 top-2 h-2 w-2 rounded-full bg-warn shadow-[0_0_6px_#F59E0B] lg:static lg:ml-auto"
                />
              )}
            </button>
          );
        })}
      </nav>

      <div className="hidden rounded-lg border border-border bg-surface/60 p-2.5 text-[11px] text-slate-400 lg:block">
        <div className="font-semibold text-slate-300">Protocol Sync</div>
        <div className="mt-0.5 font-mono text-[10px] text-slate-500">
          USB CDC · 115200 baud
        </div>
        <div className="mt-0.5 font-mono text-[10px] text-slate-500">
          VID 0x1209 · PID 0xFFB0
        </div>
      </div>
    </aside>
  );
};
