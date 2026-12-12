export const STM32_VID = 0x1209;
export const STM32_PID = 0xffb0;

export type SerialSelectionMode = 'auto' | 'scan' | 'manual';

export interface ElectronSerialPortInfo {
  portId: string;
  portName: string;
  displayName?: string;
  vendorId?: string | number;
  productId?: string | number;
  serialNumber?: string;
  usbDriverName?: string;
}

export interface NormalizedSerialPort {
  portId: string;
  portName: string;
  displayName: string;
  vendorId: string | null;
  productId: string | null;
  serialNumber: string | null;
  isStm32: boolean;
  label: string;
}

/**
 * Matches Electron's SerialPort vendorId/productId strings or numbers against an expected 16-bit ID.
 * Chromium/Electron may emit either decimal ("4617", "65456") or hexadecimal ("1209", "ffb0", "0x1209").
 */
export function matchesUsbId(raw: string | number | undefined | null, expected: number): boolean {
  if (raw === undefined || raw === null) {
    return false;
  }
  if (typeof raw === 'number') {
    return Number.isInteger(raw) && raw === expected;
  }
  const trimmed = String(raw).trim();
  if (!trimmed) {
    return false;
  }

  if (/^0x[0-9a-f]+$/i.test(trimmed)) {
    return Number.parseInt(trimmed.slice(2), 16) === expected;
  }

  const hexMatches = /^[0-9a-f]+$/i.test(trimmed) && Number.parseInt(trimmed, 16) === expected;
  const decMatches = /^[0-9]+$/.test(trimmed) && Number.parseInt(trimmed, 10) === expected;

  return hexMatches || decMatches;
}

export function formatUsbIdHex(raw: string | number | undefined | null): string | null {
  if (raw === undefined || raw === null) {
    return null;
  }
  if (typeof raw === 'number') {
    return Number.isInteger(raw) && raw >= 0 ? raw.toString(16).toUpperCase().padStart(4, '0') : null;
  }
  const trimmed = String(raw).trim();
  if (!trimmed) {
    return null;
  }
  if (/^0x[0-9a-f]+$/i.test(trimmed)) {
    return Number.parseInt(trimmed.slice(2), 16).toString(16).toUpperCase().padStart(4, '0');
  }
  if (/^[0-9]+$/.test(trimmed)) {
    const dec = Number.parseInt(trimmed, 10);
    if (dec <= 0xffff && trimmed.length !== 4) {
      return dec.toString(16).toUpperCase().padStart(4, '0');
    }
    if (trimmed === String(STM32_VID) || trimmed === String(STM32_PID)) {
      return dec.toString(16).toUpperCase().padStart(4, '0');
    }
  }
  if (/^[0-9a-f]{1,4}$/i.test(trimmed)) {
    return Number.parseInt(trimmed, 16).toString(16).toUpperCase().padStart(4, '0');
  }
  return trimmed.toUpperCase();
}

export function isStm32FfbPort(port: ElectronSerialPortInfo): boolean {
  return matchesUsbId(port.vendorId, STM32_VID) && matchesUsbId(port.productId, STM32_PID);
}

export function normalizePortList(ports: readonly ElectronSerialPortInfo[]): NormalizedSerialPort[] {
  const deduped = new Map<string, NormalizedSerialPort>();

  for (const port of ports) {
    if (!port || !port.portId) {
      continue;
    }
    const isStm32 = isStm32FfbPort(port);
    const display = (port.displayName || '').trim();
    const portName = (port.portName || port.portId).trim();
    const vidHex = formatUsbIdHex(port.vendorId);
    const pidHex = formatUsbIdHex(port.productId);
    const baseName = display && display !== portName ? `${portName} · ${display}` : portName;
    const label = isStm32
      ? `${portName} · STM32 FFB Wheel`
      : vidHex && pidHex
        ? `${baseName} (${vidHex}:${pidHex})`
        : baseName;

    deduped.set(port.portId, {
      portId: port.portId,
      portName,
      displayName: display || portName,
      vendorId: vidHex,
      productId: pidHex,
      serialNumber: port.serialNumber ? String(port.serialNumber) : null,
      isStm32,
      label,
    });
  }

  return Array.from(deduped.values()).sort((a, b) => {
    if (a.isStm32 !== b.isStm32) {
      return a.isStm32 ? -1 : 1;
    }
    return a.portName.localeCompare(b.portName);
  });
}

export function selectSerialPortId(
  ports: readonly ElectronSerialPortInfo[],
  mode: SerialSelectionMode,
  requestedPortId?: string | null
): string {
  if (mode === 'scan') {
    return '';
  }
  if (mode === 'manual' && requestedPortId) {
    const manualMatch = ports.find((p) => p.portId === requestedPortId);
    return manualMatch ? manualMatch.portId : '';
  }
  const stm32Match = ports.find((p) => isStm32FfbPort(p));
  return stm32Match ? stm32Match.portId : '';
}
