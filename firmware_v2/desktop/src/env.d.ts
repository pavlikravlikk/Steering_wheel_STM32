/// <reference types="vite/client" />

import type { ElectronBridgeAPI } from '../electron/preload';

export interface WebSerialPortInfo {
  usbVendorId?: number;
  usbProductId?: number;
}

export interface WebSerialPort extends EventTarget {
  readonly readable: ReadableStream<Uint8Array> | null;
  readonly writable: WritableStream<Uint8Array> | null;
  open(options: { baudRate: number }): Promise<void>;
  close(): Promise<void>;
  getInfo(): WebSerialPortInfo;
}

export interface WebSerialFilter {
  usbVendorId?: number;
  usbProductId?: number;
}

export interface WebSerialNavigator {
  getPorts(): Promise<WebSerialPort[]>;
  requestPort(options?: { filters?: WebSerialFilter[] }): Promise<WebSerialPort>;
  addEventListener(type: 'connect' | 'disconnect', listener: (event: Event) => void): void;
  removeEventListener(type: 'connect' | 'disconnect', listener: (event: Event) => void): void;
}

declare global {
  interface Navigator {
    readonly serial?: WebSerialNavigator;
  }

  interface Window {
    electronAPI?: ElectronBridgeAPI;
  }
}

export {};
