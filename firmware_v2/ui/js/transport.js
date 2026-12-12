import { DEFAULT_BAUD, STM32_PID, STM32_VID } from './protocol.js';

/**
 * Base SerialTransport event emitter contract shared by WebSocketTransport and WebSerialTransport.
 */
export class SerialTransport extends EventTarget {
  constructor(kind) {
    super();
    this.kind = kind;
    this.connected = false;
  }

  emitEvent(type, detail) {
    this.dispatchEvent(new CustomEvent(type, { detail }));
  }

  async listPorts() {
    return [];
  }

  async connect(_port = 'auto', _baud = DEFAULT_BAUD) {
    throw new Error('Not implemented');
  }

  async disconnect() {
    throw new Error('Not implemented');
  }

  async sendLine(_line) {
    throw new Error('Not implemented');
  }
}

export function resolveDefaultWsUrl() {
  if (typeof window !== 'undefined' && window.location && window.location.protocol.startsWith('http')) {
    const wsProto = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    return `${wsProto}//${window.location.host}/ws`;
  }
  return 'ws://127.0.0.1:8765/ws';
}

/**
 * Universal WebSocket transport talking to ui/server.py.
 * Works in Firefox, Zen Browser, Safari, Chrome, Edge, etc.
 */
export class WebSocketTransport extends SerialTransport {
  constructor(wsUrl = resolveDefaultWsUrl()) {
    super('websocket');
    this.wsUrl = wsUrl;
    this.ws = null;
    this.port = null;
    this._connectPromise = null;
  }

  async _ensureSocket() {
    if (this.ws && this.ws.readyState === WebSocket.OPEN) {
      return this.ws;
    }
    if (this._connectPromise) {
      return this._connectPromise;
    }

    this._connectPromise = new Promise((resolve, reject) => {
      let settled = false;
      const ws = new WebSocket(this.wsUrl);
      this.ws = ws;

      const timer = setTimeout(() => {
        if (!settled) {
          settled = true;
          try {
            ws.close();
          } catch (_) {
            // ignore
          }
          reject(new Error(`WebSocket bridge unreachable at ${this.wsUrl}`));
        }
      }, 2500);

      ws.addEventListener('open', () => {
        clearTimeout(timer);
        if (!settled) {
          settled = true;
          resolve(ws);
        }
      });

      ws.addEventListener('error', () => {
        clearTimeout(timer);
        if (!settled) {
          settled = true;
          reject(new Error(`Cannot connect to Python bridge (${this.wsUrl}). Run: python3 ui/server.py`));
        }
      });

      ws.addEventListener('message', (event) => {
        this._handleWsMessage(event.data);
      });

      ws.addEventListener('close', () => {
        clearTimeout(timer);
        const wasConnected = this.connected;
        this.connected = false;
        this.ws = null;
        this._connectPromise = null;
        if (wasConnected) {
          this.emitEvent('status', {
            connected: false,
            port: null,
            reconnecting: false,
            reason: 'WebSocket bridge closed',
          });
        }
      });
    });

    try {
      return await this._connectPromise;
    } finally {
      this._connectPromise = null;
    }
  }

  _handleWsMessage(raw) {
    let msg;
    try {
      msg = JSON.parse(raw);
    } catch (_) {
      return;
    }
    if (!msg || typeof msg !== 'object') {
      return;
    }
    if (msg.type === 'rx' && typeof msg.line === 'string') {
      this.emitEvent('line', msg.line);
    } else if (msg.type === 'ports') {
      this.emitEvent('ports', {
        ports: Array.isArray(msg.ports) ? msg.ports : [],
        autoPort: msg.auto_port || null,
      });
    } else if (msg.type === 'status') {
      this.connected = Boolean(msg.connected);
      this.port = msg.port || null;
      this.emitEvent('status', {
        connected: this.connected,
        port: this.port,
        baud: msg.baud || DEFAULT_BAUD,
        reconnecting: Boolean(msg.reconnecting),
        reason: msg.reason || '',
      });
    } else if (msg.type === 'error') {
      this.emitEvent('error', msg.message || 'Bridge error');
    }
  }

  async _sendJson(obj) {
    const ws = await this._ensureSocket();
    ws.send(JSON.stringify(obj));
  }

  async listPorts() {
    await this._sendJson({ type: 'list_ports' });
  }

  async connect(port = 'auto', baud = DEFAULT_BAUD) {
    await this._sendJson({ type: 'connect', port: port || 'auto', baud });
  }

  async disconnect() {
    if (this.ws && this.ws.readyState === WebSocket.OPEN) {
      await this._sendJson({ type: 'disconnect' });
    }
    this.connected = false;
  }

  async sendLine(line) {
    if (!this.ws || this.ws.readyState !== WebSocket.OPEN) {
      throw new Error('WebSocket bridge is not connected');
    }
    const clean = String(line).replace(/[\r\n]+/g, '');
    if (!clean) {
      return;
    }
    this.ws.send(JSON.stringify({ type: 'tx', line: clean }));
  }

  closeBridgeSocket() {
    if (this.ws) {
      try {
        this.ws.close();
      } catch (_) {
        // ignore
      }
      this.ws = null;
    }
  }
}

/**
 * Direct Web Serial transport for Chromium browsers without Python bridge.
 */
export class WebSerialTransport extends SerialTransport {
  constructor() {
    super('webserial');
    this.port = null;
    this.reader = null;
    this.writer = null;
    this._readableDone = null;
    this._writableDone = null;
    this._closing = false;
    this._txChain = Promise.resolve();
  }

  static isSupported() {
    return typeof navigator !== 'undefined' && 'serial' in navigator;
  }

  async listPorts() {
    if (!WebSerialTransport.isSupported()) {
      return [];
    }
    const granted = await navigator.serial.getPorts();
    const mapped = granted.map((p, idx) => {
      const info = p.getInfo ? p.getInfo() : {};
      const isStm32 = info.usbVendorId === STM32_VID && info.usbProductId === STM32_PID;
      return {
        device: `webserial:${idx}`,
        description: isStm32 ? 'DIY FFB Wheel (Web Serial)' : `Serial Device #${idx + 1}`,
        vid: info.usbVendorId ?? null,
        pid: info.usbProductId ?? null,
        is_stm32: isStm32,
        handle: p,
      };
    });
    this.emitEvent('ports', {
      ports: mapped,
      autoPort: mapped.find((p) => p.is_stm32)?.device || null,
    });
    return mapped;
  }

  async connect(_port = 'auto', baud = DEFAULT_BAUD) {
    if (!WebSerialTransport.isSupported()) {
      throw new Error('Web Serial API is not supported in this browser. Use WebSocket Bridge (ui/server.py).');
    }
    if (this.connected) {
      await this.disconnect();
    }

    const selectedPort = await navigator.serial.requestPort({
      filters: [{ usbVendorId: STM32_VID, usbProductId: STM32_PID }],
    });

    await selectedPort.open({ baudRate: Number(baud) || DEFAULT_BAUD });
    this.port = selectedPort;
    this._closing = false;

    const textEncoder = new TextEncoderStream();
    this._writableDone = textEncoder.readable.pipeTo(selectedPort.writable);
    this.writer = textEncoder.writable.getWriter();

    const textDecoder = new TextDecoderStream();
    this._readableDone = selectedPort.readable.pipeTo(textDecoder.writable);
    this.reader = textDecoder.readable.getReader();

    this.connected = true;
    const info = selectedPort.getInfo ? selectedPort.getInfo() : {};
    const label = info.usbVendorId
      ? `USB ${info.usbVendorId.toString(16).padStart(4, '0')}:${(info.usbProductId || 0).toString(16).padStart(4, '0')}`
      : 'Web Serial';

    this.emitEvent('status', {
      connected: true,
      port: label,
      baud: Number(baud) || DEFAULT_BAUD,
      reconnecting: false,
      reason: 'Connected via Web Serial',
    });

    this._readLoop().catch((err) => {
      if (!this._closing) {
        this.emitEvent('error', err.message || 'Web Serial read error');
      }
    });
  }

  async _readLoop() {
    let buffer = '';
    try {
      while (!this._closing && this.reader) {
        const { value, done } = await this.reader.read();
        if (done) {
          break;
        }
        if (value) {
          buffer += value;
          let nlIdx;
          while ((nlIdx = buffer.indexOf('\n')) >= 0) {
            const line = buffer.slice(0, nlIdx).replace(/\r/g, '');
            buffer = buffer.slice(nlIdx + 1);
            if (line) {
              this.emitEvent('line', line);
            }
          }
          if (buffer.length > 4096) {
            buffer = '';
          }
        }
      }
    } finally {
      if (!this._closing && this.connected) {
        await this.disconnect('Serial device disconnected');
      }
    }
  }

  async sendLine(line) {
    if (!this.connected || !this.writer) {
      throw new Error('Web Serial is not connected');
    }
    const clean = String(line).replace(/[\r\n]+/g, '');
    if (!clean) {
      return;
    }
    const payload = `${clean}\n`;
    this._txChain = this._txChain.then(() => this.writer.write(payload));
    await this._txChain;
  }

  async disconnect(reason = 'Disconnected') {
    if (this._closing) {
      return;
    }
    this._closing = true;
    try {
      if (this.writer && this.connected) {
        await this.writer.write('sys.tele=0\n');
      }
    } catch (_) {
      // ignore write failures during teardown
    }

    try {
      if (this.reader) {
        await this.reader.cancel();
      }
    } catch (_) {
      // ignore
    }
    try {
      if (this._readableDone) {
        await this._readableDone.catch(() => {});
      }
    } catch (_) {
      // ignore
    }
    try {
      if (this.writer) {
        await this.writer.close();
      }
    } catch (_) {
      // ignore
    }
    try {
      if (this._writableDone) {
        await this._writableDone.catch(() => {});
      }
    } catch (_) {
      // ignore
    }
    try {
      if (this.port) {
        await this.port.close();
      }
    } catch (_) {
      // ignore
    }

    this.reader = null;
    this.writer = null;
    this._readableDone = null;
    this._writableDone = null;
    this.port = null;
    this.connected = false;

    this.emitEvent('status', {
      connected: false,
      port: null,
      reconnecting: false,
      reason,
    });
  }
}

export async function probeWebSocketBridge(wsUrl = resolveDefaultWsUrl(), timeoutMs = 600) {
  return new Promise((resolve) => {
    let settled = false;
    let ws;
    try {
      ws = new WebSocket(wsUrl);
    } catch (_) {
      resolve(false);
      return;
    }
    const timer = setTimeout(() => {
      if (!settled) {
        settled = true;
        try {
          ws.close();
        } catch (_) {
          // ignore
        }
        resolve(false);
      }
    }, timeoutMs);

    ws.addEventListener('open', () => {
      clearTimeout(timer);
      if (!settled) {
        settled = true;
        try {
          ws.close();
        } catch (_) {
          // ignore
        }
        resolve(true);
      }
    });

    ws.addEventListener('error', () => {
      clearTimeout(timer);
      if (!settled) {
        settled = true;
        resolve(false);
      }
    });
  });
}

export async function detectRecommendedTransport() {
  if (typeof window !== 'undefined' && window.location && window.location.protocol.startsWith('http')) {
    const bridgeUp = await probeWebSocketBridge(resolveDefaultWsUrl(), 700);
    if (bridgeUp) {
      return 'websocket';
    }
  }
  if (WebSerialTransport.isSupported()) {
    return 'webserial';
  }
  return 'websocket';
}
