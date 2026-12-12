import { DEFAULT_BAUD, STM32_PID, STM32_VID } from '../protocol/schema';
import type { WebSerialPort } from '../env';

export type SerialConnectionStatus = 'disconnected' | 'connecting' | 'connected' | 'reconnecting';

export interface SerialClientEvents {
  onLine: (line: string) => void;
  onStatus: (status: SerialConnectionStatus, detail?: string) => void;
  onError: (message: string) => void;
}

export class ElectronWebSerialClient {
  private port: WebSerialPort | null = null;
  private reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
  private writer: WritableStreamDefaultWriter<Uint8Array> | null = null;
  private encoder = new TextEncoder();
  private txChain: Promise<void> = Promise.resolve();
  private closing = false;
  private connected = false;
  private events: SerialClientEvents;

  constructor(events: SerialClientEvents) {
    this.events = events;
  }

  static isSupported(): boolean {
    return typeof navigator !== 'undefined' && Boolean(navigator.serial);
  }

  isConnected(): boolean {
    return this.connected;
  }

  /**
   * Triggers Electron's select-serial-port hook in 'scan' mode so main pushes the
   * latest OS port list to the renderer without opening a port or popup.
   */
  async scanPorts(): Promise<void> {
    if (!ElectronWebSerialClient.isSupported() || !navigator.serial) {
      return;
    }
    if (window.electronAPI) {
      await window.electronAPI.setSerialTarget('scan');
    }
    try {
      await navigator.serial.requestPort();
    } catch {
      // Expected AbortError when callback('') cancels selection after updating portList
    }
  }

  async connect(
    targetMode: 'auto' | 'manual' = 'auto',
    targetPortId?: string | null,
    baudRate: number = DEFAULT_BAUD
  ): Promise<string> {
    if (!ElectronWebSerialClient.isSupported() || !navigator.serial) {
      throw new Error('Web Serial API is unavailable in this runtime.');
    }

    if (this.connected || this.port) {
      await this.disconnect('Reconnecting');
    }

    this.events.onStatus('connecting');

    let selectedPort: WebSerialPort | null = null;

    if (targetMode === 'auto') {
      const granted = await navigator.serial.getPorts();
      selectedPort =
        granted.find((p) => {
          const info = p.getInfo ? p.getInfo() : {};
          return info.usbVendorId === STM32_VID && info.usbProductId === STM32_PID;
        }) ?? null;
    }

    if (!selectedPort) {
      if (window.electronAPI) {
        await window.electronAPI.setSerialTarget(targetMode, targetPortId ?? null);
      }
      selectedPort = await navigator.serial.requestPort({
        filters: targetMode === 'auto' ? [{ usbVendorId: STM32_VID, usbProductId: STM32_PID }] : undefined,
      });
    }

    await selectedPort.open({ baudRate });

    if (!selectedPort.readable || !selectedPort.writable) {
      await selectedPort.close().catch(() => {});
      throw new Error('Serial port opened without readable/writable streams.');
    }

    this.port = selectedPort;
    this.closing = false;
    this.writer = selectedPort.writable.getWriter();
    this.reader = selectedPort.readable.getReader();
    this.connected = true;

    const info = selectedPort.getInfo ? selectedPort.getInfo() : {};
    const portLabel =
      info.usbVendorId !== undefined
        ? `USB ${info.usbVendorId.toString(16).toUpperCase().padStart(4, '0')}:${(info.usbProductId ?? 0)
            .toString(16)
            .toUpperCase()
            .padStart(4, '0')}`
        : 'USB Serial';

    this.events.onStatus('connected', `${portLabel} @ ${baudRate}`);

    void this.readLoop();
    return portLabel;
  }

  private async readLoop(): Promise<void> {
    const decoder = new TextDecoder('utf-8');
    let lineBuffer = '';

    try {
      while (!this.closing && this.reader) {
        const { value, done } = await this.reader.read();
        if (done) {
          break;
        }
        if (value && value.byteLength > 0) {
          lineBuffer += decoder.decode(value, { stream: true });
          let nlIdx = lineBuffer.indexOf('\n');
          while (nlIdx >= 0) {
            const line = lineBuffer.slice(0, nlIdx).replace(/\r/g, '');
            lineBuffer = lineBuffer.slice(nlIdx + 1);
            if (line.length > 0) {
              this.events.onLine(line);
            }
            nlIdx = lineBuffer.indexOf('\n');
          }
          if (lineBuffer.length > 4096) {
            lineBuffer = '';
          }
        }
      }
    } catch (err) {
      if (!this.closing) {
        const msg = err instanceof Error ? err.message : 'Serial read failed';
        this.events.onError(msg);
      }
    } finally {
      if (!this.closing && this.connected) {
        await this.disconnect('Device disconnected');
      }
    }
  }

  async sendLine(line: string): Promise<void> {
    if (!this.connected || !this.writer) {
      throw new Error('Serial port is not connected');
    }
    const clean = String(line).replace(/[\r\n]+/g, '').trim();
    if (!clean) {
      return;
    }
    const bytes = this.encoder.encode(`${clean}\n`);
    this.txChain = this.txChain.then(async () => {
      if (!this.writer || this.closing) {
        return;
      }
      await this.writer.write(bytes);
    });
    await this.txChain;
  }

  async disconnect(reason = 'Disconnected', sendStopTelemetry = true): Promise<void> {
    if (this.closing) {
      return;
    }
    this.closing = true;
    const wasConnected = this.connected;

    if (sendStopTelemetry && wasConnected && this.writer) {
      try {
        await Promise.race([
          this.writer.write(this.encoder.encode('sys.tele=0\n')),
          new Promise<void>((resolve) => setTimeout(resolve, 120)),
        ]);
      } catch {
        // Port might already be unplugged
      }
    }

    if (this.reader) {
      try {
        await this.reader.cancel();
      } catch {
        // ignore
      }
      try {
        this.reader.releaseLock();
      } catch {
        // ignore
      }
      this.reader = null;
    }

    if (this.writer) {
      try {
        this.writer.releaseLock();
      } catch {
        // ignore
      }
      this.writer = null;
    }

    if (this.port) {
      try {
        await this.port.close();
      } catch {
        // ignore
      }
      this.port = null;
    }

    this.connected = false;
    this.closing = false;
    this.events.onStatus('disconnected', reason);
  }
}
