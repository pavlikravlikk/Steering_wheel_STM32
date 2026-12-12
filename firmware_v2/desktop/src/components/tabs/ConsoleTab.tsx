import React, { useEffect, useRef, useState } from 'react';
import { Send, Terminal as TerminalIcon, Trash2 } from 'lucide-react';
import { useWheelStore } from '../../store/useWheelStore';

const QUICK_COMMANDS = [
  'sys.info?',
  'sys.state?',
  'sys.dump?',
  'axis.zero!',
  'sys.clear!',
];

export const ConsoleTab: React.FC = () => {
  const {
    connStatus,
    consoleEntries,
    hideTeleInConsole,
    setHideTeleInConsole,
    clearConsole,
    sendRawCommand,
  } = useWheelStore();

  const [input, setInput] = useState('');
  const [history, setHistory] = useState<string[]>([]);
  const [histIdx, setHistIdx] = useState<number>(-1);
  const logEndRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    logEndRef.current?.scrollIntoView({ behavior: 'auto' });
  }, [consoleEntries]);

  const submitCommand = async (e: React.FormEvent) => {
    e.preventDefault();
    const cmd = input.trim();
    if (!cmd) return;
    setInput('');
    setHistIdx(-1);
    setHistory((prev) => [cmd, ...prev.slice(0, 49)]);
    await sendRawCommand(cmd);
  };

  const handleKeyDown = (e: React.KeyboardEvent<HTMLInputElement>) => {
    if (e.key === 'ArrowUp') {
      e.preventDefault();
      if (history.length === 0) return;
      const nextIdx = Math.min(history.length - 1, histIdx + 1);
      setHistIdx(nextIdx);
      setInput(history[nextIdx]);
    } else if (e.key === 'ArrowDown') {
      e.preventDefault();
      if (histIdx <= 0) {
        setHistIdx(-1);
        setInput('');
      } else {
        const nextIdx = histIdx - 1;
        setHistIdx(nextIdx);
        setInput(history[nextIdx]);
      }
    }
  };

  const dirColor: Record<string, string> = {
    tx: 'text-telemetry',
    rx: 'text-emerald-300',
    sys: 'text-amber-300',
    err: 'text-red-400',
    tele: 'text-slate-500',
  };

  return (
    <div className="flex h-[calc(100vh-180px)] min-h-[420px] flex-col rounded-xl border border-border bg-surface p-4">
      <div className="mb-3 flex flex-wrap items-center justify-between gap-2 border-b border-border pb-3">
        <div className="flex items-center gap-2">
          <TerminalIcon className="h-4 w-4 text-telemetry" />
          <h2 className="text-xs font-bold tracking-wider text-slate-200 uppercase">
            CommandRouter Terminal [cmd|val]
          </h2>
        </div>

        <div className="flex flex-wrap items-center gap-3">
          <div className="hidden flex-wrap items-center gap-1.5 md:flex">
            {QUICK_COMMANDS.map((cmd) => (
              <button
                key={cmd}
                type="button"
                disabled={connStatus !== 'connected'}
                onClick={() => void sendRawCommand(cmd)}
                className="rounded border border-border bg-bg/70 px-2 py-0.5 font-mono text-[11px] text-slate-300 transition hover:border-telemetry/60 hover:text-telemetry disabled:opacity-40"
              >
                {cmd}
              </button>
            ))}
          </div>

          <label className="flex cursor-pointer items-center gap-1.5 rounded border border-border bg-bg/70 px-2.5 py-1 text-xs text-slate-300">
            <input
              type="checkbox"
              checked={hideTeleInConsole}
              onChange={(e) => setHideTeleInConsole(e.target.checked)}
              className="h-3.5 w-3.5 accent-racing"
            />
            <span>Filter #T,… telemetry</span>
          </label>

          <button
            type="button"
            onClick={clearConsole}
            className="flex items-center gap-1 rounded border border-border bg-surface-elevated px-2.5 py-1 text-xs text-slate-300 transition hover:border-slate-600 hover:text-white"
          >
            <Trash2 className="h-3.5 w-3.5" />
            <span>Clear</span>
          </button>
        </div>
      </div>

      {/* Log Stream */}
      <div className="flex-1 overflow-y-auto rounded-lg border border-border bg-[#07090C] p-3 font-mono text-xs leading-relaxed">
        {consoleEntries.length === 0 ? (
          <div className="text-slate-600">
            Waiting for CommandRouter traffic… Type e.g. sys.info? or sys.dump? below.
          </div>
        ) : (
          consoleEntries.map((entry) => (
            <div key={entry.id} className="flex gap-2 whitespace-pre-wrap break-all">
              <span className="shrink-0 text-slate-600 tabular-nums">{entry.ts}</span>
              <span className={`w-7 shrink-0 uppercase ${dirColor[entry.dir]}`}>{entry.dir}</span>
              <span className={dirColor[entry.dir]}>{entry.text}</span>
            </div>
          ))
        )}
        <div ref={logEndRef} />
      </div>

      {/* Input Bar */}
      <form onSubmit={(e) => void submitCommand(e)} className="mt-3 flex gap-2">
        <input
          type="text"
          value={input}
          onChange={(e) => setInput(e.target.value)}
          onKeyDown={handleKeyDown}
          placeholder="Enter CommandRouter command (e.g. sys.info?, axis.range=540, fx.base_damper=25)…"
          className="flex-1 rounded-lg border border-border bg-bg px-3 py-2 font-mono text-xs text-slate-100 placeholder-slate-600 outline-none focus:border-telemetry"
        />
        <button
          type="submit"
          disabled={connStatus !== 'connected'}
          className="flex items-center gap-1.5 rounded-lg border border-racing bg-racing/20 px-4 py-2 text-xs font-bold text-orange-200 transition hover:bg-racing/30 disabled:cursor-not-allowed disabled:opacity-40"
        >
          <Send className="h-3.5 w-3.5" />
          <span>Send</span>
        </button>
      </form>
    </div>
  );
};
