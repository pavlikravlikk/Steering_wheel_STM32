import type { TelemetryFrame } from '../protocol/parser';

export interface ScopeSample {
  t: number;
  deg: number;
  velDps: number;
  torqueNm: number;
}

const MAX_SAMPLES = 1500; // ~30s at 50 Hz

class TelemetryBus {
  latest: TelemetryFrame | null = null;
  lastUpdatedAt = 0;
  samples: ScopeSample[] = [];

  push(frame: TelemetryFrame): void {
    const now = performance.now();
    this.latest = frame;
    this.lastUpdatedAt = now;
    this.samples.push({
      t: now,
      deg: frame.deg,
      velDps: frame.velDps,
      torqueNm: frame.torqueNm,
    });
    if (this.samples.length > MAX_SAMPLES) {
      this.samples.splice(0, this.samples.length - MAX_SAMPLES);
    }
  }

  clearScope(): void {
    this.samples = [];
  }

  reset(): void {
    this.latest = null;
    this.lastUpdatedAt = 0;
    this.samples = [];
  }
}

export const telemetryBus = new TelemetryBus();
