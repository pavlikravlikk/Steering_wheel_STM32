import React, {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useRef,
  useState,
} from 'react';
import type { NormalizedSerialPort } from '../../electron/serialMatcher';
import {
  computeDirtyKeys,
  formatParamCommand,
  isFlashSaveBlocked,
  makeDefaultParams,
  normalizeParamValue,
  ParamMap,
  parseLine,
  parseSysInfo,
  parseSysState,
} from '../protocol/parser';
import { DEFAULT_BAUD, PARAM_SCHEMA, SYSTEM_STATES, SystemStateName } from '../protocol/schema';
import { ElectronWebSerialClient, SerialConnectionStatus } from '../services/serialClient';
import { telemetryBus } from '../services/telemetryBus';

export type NavTab = 'dashboard' | 'steering' | 'effects' | 'pedals' | 'profiles' | 'console';

export interface ConsoleEntry {
  id: number;
  ts: string;
  dir: 'tx' | 'rx' | 'sys' | 'err' | 'tele';
  text: string;
}

export interface FirmwareInfo {
  fw: string;
  mcu: string;
  caps: string;
}

interface WheelContextValue {
  activeTab: NavTab;
  setActiveTab: (tab: NavTab) => void;
  connStatus: SerialConnectionStatus;
  connDetail: string;
  ports: NormalizedSerialPort[];
  selectedPortId: string; // 'auto' or portId
  setSelectedPortId: (portId: string) => void;
  autoReconnect: boolean;
  setAutoReconnect: (enabled: boolean) => void;
  teleHz: number;
  setTeleHz: (hz: number) => void;
  fwInfo: FirmwareInfo | null;
  fsmState: SystemStateName;
  vbusVolts: number | null;
  odriveErr: number;
  currentParams: ParamMap;
  flashParams: ParamMap;
  dirtyKeys: Set<string>;
  flashSaveBlocked: boolean;
  consoleEntries: ConsoleEntry[];
  hideTeleInConsole: boolean;
  setHideTeleInConsole: (hide: boolean) => void;
  clearConsole: () => void;
  refreshPorts: () => Promise<void>;
  connect: () => Promise<void>;
  disconnect: () => Promise<void>;
  sendRawCommand: (cmd: string) => Promise<void>;
  updateParam: (key: string, value: number, immediate?: boolean) => void;
  applyParamBatch: (params: Partial<ParamMap>, label?: string) => Promise<void>;
  arm: () => Promise<void>;
  disarm: () => Promise<void>;
  calibrate: () => Promise<void>;
  zeroCenter: () => Promise<void>;
  clearFaults: () => Promise<void>;
  saveToFlash: () => Promise<void>;
  loadFactoryDefaults: () => Promise<void>;
  calPedalMin: (channel: number) => Promise<void>;
  calPedalMax: (channel: number) => Promise<void>;
}

const WheelContext = createContext<WheelContextValue | null>(null);

const MAX_CONSOLE_ENTRIES = 500;

function formatClock(): string {
  const now = new Date();
  return now.toTimeString().slice(0, 8);
}

export const WheelProvider: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const [activeTab, setActiveTab] = useState<NavTab>('dashboard');
  const [connStatus, setConnStatus] = useState<SerialConnectionStatus>('disconnected');
  const [connDetail, setConnDetail] = useState<string>('Disconnected');
  const [ports, setPorts] = useState<NormalizedSerialPort[]>([]);
  const [selectedPortId, setSelectedPortId] = useState<string>('auto');
  const [autoReconnect, setAutoReconnect] = useState<boolean>(true);
  const [teleHz, setTeleHzState] = useState<number>(50);

  const [fwInfo, setFwInfo] = useState<FirmwareInfo | null>(null);
  const [fsmState, setFsmState] = useState<SystemStateName>('OFFLINE');
  const [vbusVolts, setVbusVolts] = useState<number | null>(null);
  const [odriveErr, setOdriveErr] = useState<number>(0);

  const [currentParams, setCurrentParams] = useState<ParamMap>(() => makeDefaultParams());
  const [flashParams, setFlashParams] = useState<ParamMap>(() => makeDefaultParams());
  const [consoleEntries, setConsoleEntries] = useState<ConsoleEntry[]>([]);
  const [hideTeleInConsole, setHideTeleInConsole] = useState<boolean>(true);

  const clientRef = useRef<ElectronWebSerialClient | null>(null);
  const manualDisconnectRef = useRef<boolean>(false);
  const autoReconnectRef = useRef<boolean>(true);
  const selectedPortRef = useRef<string>('auto');
  const teleHzRef = useRef<number>(50);
  const currentParamsRef = useRef<ParamMap>(currentParams);
  const debounceTimersRef = useRef<Map<string, number>>(new Map());
  const statePollTimerRef = useRef<number | null>(null);
  const reconnectTimerRef = useRef<number | null>(null);
  const logSeqRef = useRef<number>(1);
  const dumpSyncActiveRef = useRef<boolean>(false);
  const lastUiTeleSyncRef = useRef<number>(0);
  const fsmStateRef = useRef<SystemStateName>('OFFLINE');
  const hideTeleRef = useRef<boolean>(hideTeleInConsole);

  useEffect(() => {
    hideTeleRef.current = hideTeleInConsole;
  }, [hideTeleInConsole]);

  useEffect(() => {
    autoReconnectRef.current = autoReconnect;
  }, [autoReconnect]);

  useEffect(() => {
    selectedPortRef.current = selectedPortId;
  }, [selectedPortId]);

  useEffect(() => {
    teleHzRef.current = teleHz;
  }, [teleHz]);

  useEffect(() => {
    currentParamsRef.current = currentParams;
  }, [currentParams]);

  useEffect(() => {
    fsmStateRef.current = fsmState;
  }, [fsmState]);

  const appendLog = useCallback((dir: ConsoleEntry['dir'], text: string) => {
    const entry: ConsoleEntry = {
      id: logSeqRef.current++,
      ts: formatClock(),
      dir,
      text,
    };
    setConsoleEntries((prev) => {
      const next = [...prev, entry];
      if (next.length > MAX_CONSOLE_ENTRIES) {
        return next.slice(next.length - MAX_CONSOLE_ENTRIES);
      }
      return next;
    });
  }, []);

  const stopStatePoll = useCallback(() => {
    if (statePollTimerRef.current !== null) {
      window.clearInterval(statePollTimerRef.current);
      statePollTimerRef.current = null;
    }
  }, []);

  const stopReconnectTimer = useCallback(() => {
    if (reconnectTimerRef.current !== null) {
      window.clearTimeout(reconnectTimerRef.current);
      reconnectTimerRef.current = null;
    }
  }, []);

  const sendLineInternal = useCallback(
    async (line: string, quiet = false) => {
      const client = clientRef.current;
      if (!client || !client.isConnected()) {
        throw new Error('Device not connected');
      }
      if (!quiet) {
        appendLog('tx', line);
      }
      await client.sendLine(line);
    },
    [appendLog]
  );

  const runInitialSync = useCallback(async () => {
    try {
      dumpSyncActiveRef.current = true;
      await sendLineInternal('sys.info?', false);
      await sendLineInternal('sys.state?', true);
      await sendLineInternal('sys.dump?', false);
      await sendLineInternal(`sys.tele=${teleHzRef.current}`, false);
    } catch (err) {
      appendLog('err', err instanceof Error ? err.message : 'Initial sync failed');
    }
  }, [appendLog, sendLineInternal]);

  const startStatePoll = useCallback(() => {
    stopStatePoll();
    statePollTimerRef.current = window.setInterval(() => {
      if (clientRef.current?.isConnected()) {
        void sendLineInternal('sys.state?', true).catch(() => {});
      }
    }, 1000);
  }, [sendLineInternal, stopStatePoll]);

  const handleRxLine = useCallback(
    (rawLine: string) => {
      const parsed = parseLine(rawLine);

      if (parsed.type === 'telemetry') {
        telemetryBus.push(parsed.data);
        const now = performance.now();
        if (now - lastUiTeleSyncRef.current >= 120) {
          lastUiTeleSyncRef.current = now;
          if (fsmStateRef.current !== parsed.data.stateName) {
            setFsmState(parsed.data.stateName);
          }
          setVbusVolts(parsed.data.vbus);
        }
        if (!hideTeleRef.current) {
          appendLog('tele', rawLine);
        }
        return;
      }

      if (parsed.type === 'log') {
        appendLog('rx', `#L, ${parsed.message}`);
        return;
      }

      if (parsed.type === 'unknown') {
        appendLog('rx', rawLine);
        return;
      }

      const resp = parsed.data;
      if (resp.key !== 'sys.state') {
        appendLog(resp.isError ? 'err' : 'rx', rawLine);
      }

      if (resp.key === 'sys.info' && !resp.isError) {
        const info = parseSysInfo(resp.payload);
        if (info) {
          setFwInfo({
            fw: info.fw || '0.1',
            mcu: info.mcu || 'F303',
            caps: info.caps || 'ffb+cdc',
          });
        }
        return;
      }

      if (resp.key === 'sys.state' && !resp.isError) {
        const st = parseSysState(resp.payload);
        if (st) {
          if (SYSTEM_STATES.includes(st.stateName as Exclude<SystemStateName, 'OFFLINE'>)) {
            setFsmState(st.stateName as SystemStateName);
          }
          setVbusVolts(st.vbus);
          setOdriveErr(st.err);
        }
        return;
      }

      if (resp.key === 'sys.save' && !resp.isError) {
        setFlashParams({ ...currentParamsRef.current });
        appendLog('sys', 'Configuration saved to STM32 Flash Page 127.');
        return;
      }

      if (resp.key === 'sys.defaults' && !resp.isError) {
        appendLog('sys', 'Factory defaults loaded into RAM. Syncing parameters...');
        dumpSyncActiveRef.current = false;
        void sendLineInternal('sys.dump?', true).catch(() => {});
        return;
      }

      const calMatch = /^ped\.([0-2])\.(cal_min|cal_max)$/.exec(resp.key);
      if (calMatch && !resp.isError) {
        const ch = calMatch[1];
        const targetKey = calMatch[2] === 'cal_min' ? `ped.${ch}.min` : `ped.${ch}.max`;
        const norm = normalizeParamValue(targetKey, resp.valueStr);
        if (norm !== null) {
          setCurrentParams((prev) => ({ ...prev, [targetKey]: norm }));
        }
        return;
      }

      if (resp.key === 'sys.tele' && !resp.isError) {
        if (resp.kind === 'dump_entry') {
          dumpSyncActiveRef.current = false;
        }
        return;
      }

      if (PARAM_SCHEMA[resp.key] && !resp.isError) {
        const norm = normalizeParamValue(resp.key, resp.valueStr);
        if (norm !== null) {
          setCurrentParams((prev) => ({ ...prev, [resp.key]: norm }));
          if (resp.kind === 'dump_entry' && dumpSyncActiveRef.current) {
            setFlashParams((prev) => ({ ...prev, [resp.key]: norm }));
          }
        }
      }
    },
    [appendLog, sendLineInternal]
  );

  const attemptConnect = useCallback(
    async (silent = false) => {
      const client = clientRef.current;
      if (!client || client.isConnected()) {
        return;
      }
      manualDisconnectRef.current = false;
      const target = selectedPortRef.current;
      const mode: 'auto' | 'manual' = target === 'auto' ? 'auto' : 'manual';
      try {
        await client.connect(mode, mode === 'manual' ? target : null, DEFAULT_BAUD);
      } catch (err) {
        if (!silent) {
          const msg = err instanceof Error ? err.message : String(err);
          appendLog('err', msg);
        }
        setConnStatus('disconnected');
        setConnDetail('Not connected');
      }
    },
    [appendLog]
  );

  const scheduleAutoReconnect = useCallback(() => {
    stopReconnectTimer();
    if (!autoReconnectRef.current || manualDisconnectRef.current) {
      return;
    }
    setConnStatus('reconnecting');
    setConnDetail('Waiting for STM32 USB...');
    reconnectTimerRef.current = window.setTimeout(() => {
      if (!clientRef.current?.isConnected() && autoReconnectRef.current && !manualDisconnectRef.current) {
        void attemptConnect(true);
      }
    }, 900);
  }, [attemptConnect, stopReconnectTimer]);

  // Initialize Serial Client & IPC listeners
  useEffect(() => {
    const client = new ElectronWebSerialClient({
      onLine: (line) => handleRxLine(line),
      onError: (msg) => appendLog('err', msg),
      onStatus: (status, detail) => {
        setConnStatus(status);
        if (detail) {
          setConnDetail(detail);
        }
        if (status === 'connected') {
          stopReconnectTimer();
          appendLog('sys', `Connected (${detail || 'USB Serial'})`);
          void runInitialSync();
          startStatePoll();
        } else if (status === 'disconnected') {
          stopStatePoll();
          setFsmState('OFFLINE');
          setVbusVolts(null);
          setOdriveErr(0);
          setFwInfo(null);
          telemetryBus.reset();
          if (detail && detail !== 'Reconnecting') {
            appendLog('sys', detail);
          }
          if (!manualDisconnectRef.current && autoReconnectRef.current && detail !== 'Reconnecting') {
            scheduleAutoReconnect();
          }
        }
      },
    });
    clientRef.current = client;

    const cleanups: Array<() => void> = [];

    if (window.electronAPI) {
      void window.electronAPI.getKnownPorts().then((list) => setPorts(list));
      cleanups.push(window.electronAPI.onPortsUpdated((list) => setPorts(list)));
      cleanups.push(
        window.electronAPI.onPortAdded((ev) => {
          if (ev.isStm32 && !client.isConnected() && autoReconnectRef.current && !manualDisconnectRef.current) {
            appendLog('sys', `USB device detected (${ev.portName}) — connecting...`);
            void attemptConnect(true);
          }
        })
      );
      cleanups.push(
        window.electronAPI.onPortRemoved((ev) => {
          if (ev.isStm32) {
            appendLog('sys', `USB device removed (${ev.portName})`);
          }
        })
      );
      cleanups.push(
        window.electronAPI.onPrepareQuit(() => {
          manualDisconnectRef.current = true;
          stopStatePoll();
          stopReconnectTimer();
          void client.disconnect('Application closing', true).finally(() => {
            window.electronAPI?.notifyQuitReady();
          });
        })
      );
    }

    const onNavConnect = () => {
      if (!client.isConnected() && autoReconnectRef.current && !manualDisconnectRef.current) {
        void attemptConnect(true);
      }
    };
    if (navigator.serial) {
      navigator.serial.addEventListener('connect', onNavConnect);
      cleanups.push(() => navigator.serial?.removeEventListener('connect', onNavConnect));
    }

    // Initial silent scan + auto-connect attempt at startup
    const startupTimer = window.setTimeout(async () => {
      await client.scanPorts();
      await attemptConnect(true);
    }, 250);

    return () => {
      window.clearTimeout(startupTimer);
      stopStatePoll();
      stopReconnectTimer();
      for (const fn of cleanups) {
        fn();
      }
      void client.disconnect('Unmount', false);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  const refreshPorts = useCallback(async () => {
    if (!clientRef.current) return;
    await clientRef.current.scanPorts();
    if (window.electronAPI) {
      const updated = await window.electronAPI.getKnownPorts();
      setPorts(updated);
    }
  }, []);

  const connect = useCallback(async () => {
    await attemptConnect(false);
  }, [attemptConnect]);

  const disconnect = useCallback(async () => {
    manualDisconnectRef.current = true;
    stopReconnectTimer();
    stopStatePoll();
    if (clientRef.current) {
      await clientRef.current.disconnect('Disconnected by user', true);
    }
  }, [stopReconnectTimer, stopStatePoll]);

  const setTeleHz = useCallback(
    (hz: number) => {
      const clamped = Math.max(0, Math.min(50, Math.round(hz)));
      setTeleHzState(clamped);
      teleHzRef.current = clamped;
      if (clientRef.current?.isConnected()) {
        void sendLineInternal(`sys.tele=${clamped}`, false).catch((err) => {
          appendLog('err', err instanceof Error ? err.message : String(err));
        });
      }
    },
    [appendLog, sendLineInternal]
  );

  const sendRawCommand = useCallback(
    async (cmd: string) => {
      const clean = cmd.trim();
      if (!clean) return;
      try {
        await sendLineInternal(clean, false);
      } catch (err) {
        appendLog('err', err instanceof Error ? err.message : String(err));
      }
    },
    [appendLog, sendLineInternal]
  );

  const updateParam = useCallback(
    (key: string, value: number, immediate = false) => {
      const norm = normalizeParamValue(key, value);
      if (norm === null) return;

      setCurrentParams((prev) => ({ ...prev, [key]: norm }));

      const existing = debounceTimersRef.current.get(key);
      if (existing !== undefined) {
        window.clearTimeout(existing);
        debounceTimersRef.current.delete(key);
      }

      const dispatch = () => {
        if (!clientRef.current?.isConnected()) {
          return;
        }
        try {
          const cmd = formatParamCommand(key, norm);
          void sendLineInternal(cmd, false).catch((err) => {
            appendLog('err', err instanceof Error ? err.message : String(err));
          });
        } catch (err) {
          appendLog('err', err instanceof Error ? err.message : String(err));
        }
      };

      if (immediate) {
        dispatch();
      } else {
        const timerId = window.setTimeout(() => {
          debounceTimersRef.current.delete(key);
          dispatch();
        }, 65);
        debounceTimersRef.current.set(key, timerId);
      }
    },
    [appendLog, sendLineInternal]
  );

  const applyParamBatch = useCallback(
    async (params: Partial<ParamMap>, label?: string) => {
      const updates: Array<[string, number]> = [];
      for (const [key, rawVal] of Object.entries(params)) {
        if (!PARAM_SCHEMA[key] || rawVal === undefined) continue;
        const norm = normalizeParamValue(key, rawVal);
        if (norm !== null) {
          updates.push([key, norm]);
        }
      }
      if (updates.length === 0) return;

      setCurrentParams((prev) => {
        const next = { ...prev };
        for (const [k, v] of updates) {
          next[k] = v;
        }
        return next;
      });

      if (label) {
        appendLog('sys', `Applying profile: ${label} (${updates.length} parameters)`);
      }

      if (!clientRef.current?.isConnected()) {
        return;
      }

      for (const [k, v] of updates) {
        try {
          await sendLineInternal(formatParamCommand(k, v), false);
        } catch (err) {
          appendLog('err', err instanceof Error ? err.message : String(err));
          break;
        }
      }
    },
    [appendLog, sendLineInternal]
  );

  const arm = useCallback(() => sendRawCommand('sys.arm!'), [sendRawCommand]);
  const disarm = useCallback(() => sendRawCommand('sys.disarm!'), [sendRawCommand]);
  const calibrate = useCallback(() => sendRawCommand('sys.cal!'), [sendRawCommand]);
  const zeroCenter = useCallback(() => sendRawCommand('axis.zero!'), [sendRawCommand]);
  const clearFaults = useCallback(() => sendRawCommand('sys.clear!'), [sendRawCommand]);
  const saveToFlash = useCallback(() => sendRawCommand('sys.save!'), [sendRawCommand]);
  const loadFactoryDefaults = useCallback(() => sendRawCommand('sys.defaults!'), [sendRawCommand]);
  const calPedalMin = useCallback((ch: number) => sendRawCommand(`ped.${ch}.cal_min!`), [sendRawCommand]);
  const calPedalMax = useCallback((ch: number) => sendRawCommand(`ped.${ch}.cal_max!`), [sendRawCommand]);
  const clearConsole = useCallback(() => setConsoleEntries([]), []);

  const dirtyKeys = useMemo(
    () => computeDirtyKeys(currentParams, flashParams),
    [currentParams, flashParams]
  );

  const flashSaveBlocked = isFlashSaveBlocked(fsmState);

  const value: WheelContextValue = {
    activeTab,
    setActiveTab,
    connStatus,
    connDetail,
    ports,
    selectedPortId,
    setSelectedPortId,
    autoReconnect,
    setAutoReconnect,
    teleHz,
    setTeleHz,
    fwInfo,
    fsmState,
    vbusVolts,
    odriveErr,
    currentParams,
    flashParams,
    dirtyKeys,
    flashSaveBlocked,
    consoleEntries,
    hideTeleInConsole,
    setHideTeleInConsole,
    clearConsole,
    refreshPorts,
    connect,
    disconnect,
    sendRawCommand,
    updateParam,
    applyParamBatch,
    arm,
    disarm,
    calibrate,
    zeroCenter,
    clearFaults,
    saveToFlash,
    loadFactoryDefaults,
    calPedalMin,
    calPedalMax,
  };

  return <WheelContext.Provider value={value}>{children}</WheelContext.Provider>;
};

export function useWheelStore(): WheelContextValue {
  const ctx = useContext(WheelContext);
  if (!ctx) {
    throw new Error('useWheelStore must be used inside WheelProvider');
  }
  return ctx;
}
