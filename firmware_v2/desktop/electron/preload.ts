import { contextBridge, ipcRenderer } from 'electron';
import type { NormalizedSerialPort, SerialSelectionMode } from './serialMatcher';

export interface SerialPortDeltaEvent {
  portId: string;
  portName: string;
  isStm32: boolean;
}

const electronAPI = {
  platform: process.platform,
  minimizeWindow: (): Promise<void> => ipcRenderer.invoke('window:minimize'),
  toggleMaximizeWindow: (): Promise<boolean> => ipcRenderer.invoke('window:maximize-toggle'),
  closeWindow: (): Promise<void> => ipcRenderer.invoke('window:close'),
  isWindowMaximized: (): Promise<boolean> => ipcRenderer.invoke('window:is-maximized'),

  setSerialTarget: (mode: SerialSelectionMode, portId?: string | null): Promise<void> =>
    ipcRenderer.invoke('serial:set-target', { mode, portId: portId ?? null }),
  getKnownPorts: (): Promise<NormalizedSerialPort[]> => ipcRenderer.invoke('serial:get-known-ports'),

  onPortsUpdated: (cb: (ports: NormalizedSerialPort[]) => void): (() => void) => {
    const listener = (_event: Electron.IpcRendererEvent, ports: NormalizedSerialPort[]) => cb(ports);
    ipcRenderer.on('serial:ports-updated', listener);
    return () => ipcRenderer.removeListener('serial:ports-updated', listener);
  },

  onPortAdded: (cb: (port: SerialPortDeltaEvent) => void): (() => void) => {
    const listener = (_event: Electron.IpcRendererEvent, port: SerialPortDeltaEvent) => cb(port);
    ipcRenderer.on('serial:port-added', listener);
    return () => ipcRenderer.removeListener('serial:port-added', listener);
  },

  onPortRemoved: (cb: (port: SerialPortDeltaEvent) => void): (() => void) => {
    const listener = (_event: Electron.IpcRendererEvent, port: SerialPortDeltaEvent) => cb(port);
    ipcRenderer.on('serial:port-removed', listener);
    return () => ipcRenderer.removeListener('serial:port-removed', listener);
  },

  onPrepareQuit: (cb: () => void): (() => void) => {
    const listener = () => cb();
    ipcRenderer.on('app:prepare-quit', listener);
    return () => ipcRenderer.removeListener('app:prepare-quit', listener);
  },

  notifyQuitReady: (): void => {
    ipcRenderer.send('app:quit-ready');
  },

  onWindowMaximized: (cb: (maximized: boolean) => void): (() => void) => {
    const listener = (_event: Electron.IpcRendererEvent, maximized: boolean) => cb(maximized);
    ipcRenderer.on('window:maximized-changed', listener);
    return () => ipcRenderer.removeListener('window:maximized-changed', listener);
  },
};

contextBridge.exposeInMainWorld('electronAPI', electronAPI);

export type ElectronBridgeAPI = typeof electronAPI;
