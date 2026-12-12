import { describe, expect, it } from 'vitest';
import {
  ElectronSerialPortInfo,
  formatUsbIdHex,
  isStm32FfbPort,
  matchesUsbId,
  normalizePortList,
  selectSerialPortId,
  STM32_PID,
  STM32_VID,
} from '../../../electron/serialMatcher';

describe('serialMatcher', () => {
  it('matches VID/PID across numeric, hex, and decimal string representations', () => {
    expect(matchesUsbId(0x1209, STM32_VID)).toBe(true);
    expect(matchesUsbId('1209', STM32_VID)).toBe(true);
    expect(matchesUsbId('0x1209', STM32_VID)).toBe(true);
    expect(matchesUsbId('4617', STM32_VID)).toBe(true);

    expect(matchesUsbId(0xffb0, STM32_PID)).toBe(true);
    expect(matchesUsbId('ffb0', STM32_PID)).toBe(true);
    expect(matchesUsbId('FFB0', STM32_PID)).toBe(true);
    expect(matchesUsbId('0xFFB0', STM32_PID)).toBe(true);
    expect(matchesUsbId('65456', STM32_PID)).toBe(true);

    expect(matchesUsbId('0483', STM32_VID)).toBe(false);
    expect(matchesUsbId('', STM32_VID)).toBe(false);
    expect(matchesUsbId(undefined, STM32_VID)).toBe(false);
  });

  it('formats decimal and hex USB IDs cleanly', () => {
    expect(formatUsbIdHex('4617')).toBe('1209');
    expect(formatUsbIdHex('65456')).toBe('FFB0');
    expect(formatUsbIdHex('1209')).toBe('1209');
    expect(formatUsbIdHex('0xffb0')).toBe('FFB0');
    expect(formatUsbIdHex(undefined)).toBeNull();
  });

  it('identifies STM32 FFB Steering Wheel ports and sorts them first', () => {
    const ports: ElectronSerialPortInfo[] = [
      { portId: 'p1', portName: '/dev/ttyUSB0', displayName: 'CH340', vendorId: '1a86', productId: '7523' },
      { portId: 'p2', portName: '/dev/ttyACM0', displayName: 'STM32 CDC', vendorId: '4617', productId: '65456' },
      { portId: 'p3', portName: 'COM4', displayName: 'Arduino', vendorId: '2341', productId: '0043' },
    ];

    expect(isStm32FfbPort(ports[0])).toBe(false);
    expect(isStm32FfbPort(ports[1])).toBe(true);

    const normalized = normalizePortList(ports);
    expect(normalized).toHaveLength(3);
    expect(normalized[0].portId).toBe('p2');
    expect(normalized[0].isStm32).toBe(true);
    expect(normalized[0].vendorId).toBe('1209');
    expect(normalized[0].productId).toBe('FFB0');
  });

  it('selects port ID accurately in auto, scan, and manual modes', () => {
    const ports: ElectronSerialPortInfo[] = [
      { portId: 'other', portName: 'COM3', vendorId: '0483', productId: '374b' },
      { portId: 'wheel', portName: 'COM7', vendorId: '1209', productId: 'ffb0' },
    ];

    expect(selectSerialPortId(ports, 'auto')).toBe('wheel');
    expect(selectSerialPortId(ports, 'scan')).toBe('');
    expect(selectSerialPortId(ports, 'manual', 'other')).toBe('other');
    expect(selectSerialPortId(ports, 'manual', 'missing')).toBe('');
    expect(selectSerialPortId([ports[0]], 'auto')).toBe('');
  });
});
