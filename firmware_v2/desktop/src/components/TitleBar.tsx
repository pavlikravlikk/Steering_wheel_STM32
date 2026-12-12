import React, { useEffect, useState } from 'react';
import {
  Cpu,
  Minus,
  Plug,
  RefreshCw,
  Square,
  Copy,
  Unplug,
  X,
} from 'lucide-react';
import { useWheelStore } from '../store/useWheelStore';

export const TitleBar: React.FC = () => {
  const {
    connStatus,
    connDetail,
    ports,
    selectedPortId,
    setSelectedPortId,
    autoReconnect,
    setAutoReconnect,
    fwInfo,
    refreshPorts,
    connect,
    disconnect,
  } = useWheelStore();

  const [maximized, setMaximized] = useState(false);

  useEffect(() => {
    const api = window.electronAPI;
    if (!api) return;
    void api.isWindowMaximized().then(setMaximized);
    return api.onWindowMaximized(setMaximized);
  }, []);

  const isConnected = connStatus === 'connected';
  const isConnecting = connStatus === 'connecting' || connStatus === 'reconnecting';

  const statusDotClass = isConnected
    ? 'bg-ok shadow-[0_0_8px_#10B981]'
    : isConnecting
      ? 'bg-warn animate-pulse shadow-[0_0_8px_#F59E0B]'
      : 'bg-slate-600';

  return (
    <header className="app-drag flex h-11 shrink-0 select-none items-center justify-between border-b border-border bg-[#07090C] px-3">
      {/* Left: Brand & Model + FW Info */}
      <div className="flex items-center gap-3">
        <div className="flex items-center gap-2">
          <div className="flex h-6 w-6 items-center justify-center rounded-md border border-racing/40 bg-racing/15">
            <span className="h-2.5 w-2.5 rounded-full bg-racing shadow-[0_0_8px_#FF5500]" />
          </div>
          <div className="flex items-baseline gap-2">
            <span className="text-xs font-bold tracking-wider text-slate-100 uppercase">
              STM32 FFB Steering Wheel
            </span>
            <span className="hidden text-[10px] font-medium tracking-widest text-slate-500 uppercase sm:inline">
              PIT STUDIO
            </span>
          </div>
        </div>

        <div className="flex items-center gap-1.5 rounded border border-border bg-surface px-2 py-0.5 text-[11px] font-mono text-slate-300">
          <Cpu className="h-3 w-3 text-telemetry" />
          {fwInfo ? (
            <span className="tabular-nums">
              FW v{fwInfo.fw} · {fwInfo.mcu} · {fwInfo.caps}
            </span>
          ) : (
            <span className="text-slate-500">FW — · F303</span>
          )}
        </div>
      </div>

      {/* Center/Right: USB Serial Port Controls + Window Controls */}
      <div className="app-no-drag flex items-center gap-2">
        <div className="flex items-center gap-1.5 rounded-md border border-border bg-surface px-2 py-1 text-xs">
          <span className={`h-2 w-2 rounded-full ${statusDotClass}`} />
          <span className="hidden max-w-[170px] truncate text-[11px] text-slate-300 lg:inline">
            {isConnected ? connDetail : isConnecting ? 'Auto-connecting...' : 'Offline'}
          </span>
        </div>

        <label className="hidden cursor-pointer items-center gap-1.5 rounded-md border border-border bg-surface px-2 py-1 text-[11px] text-slate-300 hover:border-slate-600 md:flex">
          <input
            type="checkbox"
            checked={autoReconnect}
            onChange={(e) => setAutoReconnect(e.target.checked)}
            className="h-3 w-3 accent-racing"
          />
          <span>Auto</span>
        </label>

        <div className="flex items-center gap-1 rounded-md border border-border bg-surface p-0.5">
          <select
            value={selectedPortId}
            onChange={(e) => setSelectedPortId(e.target.value)}
            disabled={isConnected}
            title="Select USB Serial Port"
            className="max-w-[190px] bg-transparent px-1.5 py-0.5 text-[11px] font-mono text-slate-200 outline-none disabled:opacity-50"
          >
            <option value="auto" className="bg-surface text-slate-100">
              Auto (1209:FFB0)
            </option>
            {ports.map((p) => (
              <option key={p.portId} value={p.portId} className="bg-surface text-slate-100">
                {p.label}
              </option>
            ))}
          </select>

          <button
            type="button"
            onClick={() => void refreshPorts()}
            disabled={isConnected}
            title="Rescan Serial Ports"
            className="rounded p-1 text-slate-400 transition hover:bg-surface-elevated hover:text-slate-100 disabled:opacity-40"
          >
            <RefreshCw className="h-3.5 w-3.5" />
          </button>
        </div>

        {isConnected ? (
          <button
            type="button"
            onClick={() => void disconnect()}
            className="flex items-center gap-1.5 rounded-md border border-fault/40 bg-fault/15 px-2.5 py-1 text-xs font-semibold text-red-300 transition hover:bg-fault/25"
          >
            <Unplug className="h-3.5 w-3.5" />
            <span>Disconnect</span>
          </button>
        ) : (
          <button
            type="button"
            onClick={() => void connect()}
            className="flex items-center gap-1.5 rounded-md border border-racing/50 bg-racing/20 px-2.5 py-1 text-xs font-semibold text-orange-200 transition hover:bg-racing/30"
          >
            <Plug className="h-3.5 w-3.5" />
            <span>Connect</span>
          </button>
        )}

        {/* Window controls (Electron frameless) */}
        <div className="ml-1 flex items-center border-l border-border pl-2">
          <button
            type="button"
            onClick={() => void window.electronAPI?.minimizeWindow()}
            title="Minimize"
            className="rounded p-1.5 text-slate-400 transition hover:bg-surface-elevated hover:text-slate-100"
          >
            <Minus className="h-3.5 w-3.5" />
          </button>
          <button
            type="button"
            onClick={() => void window.electronAPI?.toggleMaximizeWindow()}
            title={maximized ? 'Restore' : 'Maximize'}
            className="rounded p-1.5 text-slate-400 transition hover:bg-surface-elevated hover:text-slate-100"
          >
            {maximized ? <Copy className="h-3 w-3" /> : <Square className="h-3 w-3" />}
          </button>
          <button
            type="button"
            onClick={() => void window.electronAPI?.closeWindow()}
            title="Close"
            className="rounded p-1.5 text-slate-400 transition hover:bg-fault/80 hover:text-white"
          >
            <X className="h-3.5 w-3.5" />
          </button>
        </div>
      </div>
    </header>
  );
};
