/**
 * Live telemetry visualizer:
 * - Smooth 2D/SVG steering wheel gauge (angle readout + soft-lock visual alert)
 * - Dual-channel HiDPI Canvas oscilloscope (Output Torque Nm + Angular Velocity deg/s)
 * - 3-channel pedal meters (Throttle, Brake, Clutch) + 32-button state grid
 */

export class TelemetryVisualizer {
  constructor(elements) {
    this.wheelRotor = elements.wheelRotor;
    this.wheelBadge = elements.wheelBadge;
    this.angleReadout = elements.angleReadout;
    this.velReadout = elements.velReadout;
    this.torqueReadout = elements.torqueReadout;
    this.softlockTag = elements.softlockTag;
    this.canvas = elements.scopeCanvas;
    this.ctx = this.canvas ? this.canvas.getContext('2d') : null;
    this.pedalRows = elements.pedalRows || [];
    this.buttonCells = elements.buttonCells || [];

    this.maxSamples = 240;
    this.samples = [];
    this.paused = false;

    this.steeringRangeDeg = 900;
    this.maxTorqueNm = 0.5;

    this.targetDeg = 0;
    this.renderedDeg = 0;
    this.latestFrame = null;
    this._rafId = null;

    this._startLoop();
  }

  setConfigLimits({ steeringRangeDeg, maxTorqueNm }) {
    if (Number.isFinite(steeringRangeDeg) && steeringRangeDeg > 0) {
      this.steeringRangeDeg = steeringRangeDeg;
    }
    if (Number.isFinite(maxTorqueNm) && maxTorqueNm >= 0) {
      this.maxTorqueNm = Math.max(0.2, maxTorqueNm);
    }
  }

  setPaused(paused) {
    this.paused = Boolean(paused);
  }

  clearScope() {
    this.samples.length = 0;
    this._drawScope();
  }

  reset() {
    this.targetDeg = 0;
    this.renderedDeg = 0;
    this.latestFrame = null;
    this.samples.length = 0;
    this._applyWheelTransform(0);
    if (this.angleReadout) this.angleReadout.textContent = '0.0°';
    if (this.velReadout) this.velReadout.textContent = '0.0 °/s';
    if (this.torqueReadout) this.torqueReadout.textContent = '0.000 Nm';
    if (this.softlockTag) this.softlockTag.hidden = true;
    this.updatePedals([0, 0, 0], [0, 0, 0]);
    this.updateButtons(0);
    this._drawScope();
  }

  pushFrame(frame) {
    this.latestFrame = frame;
    this.targetDeg = frame.deg;

    if (this.angleReadout) {
      this.angleReadout.textContent = `${frame.deg >= 0 ? '+' : ''}${frame.deg.toFixed(1)}°`;
    }
    if (this.velReadout) {
      this.velReadout.textContent = `${frame.velDps >= 0 ? '+' : ''}${frame.velDps.toFixed(1)} °/s`;
    }
    if (this.torqueReadout) {
      this.torqueReadout.textContent = `${frame.torqueNm >= 0 ? '+' : ''}${frame.torqueNm.toFixed(3)} Nm`;
    }
    if (this.softlockTag) {
      const halfRange = this.steeringRangeDeg * 0.5;
      this.softlockTag.hidden = Math.abs(frame.deg) < halfRange - 1.0;
    }

    if (!this.paused) {
      this.samples.push({
        torque: frame.torqueNm,
        vel: frame.velDps,
      });
      if (this.samples.length > this.maxSamples) {
        this.samples.shift();
      }
    }

    this.updatePedals(frame.rawPedals, frame.hidPedals);
    this.updateButtons(frame.buttonsMask);
  }

  updatePedals(rawPedals, hidPedals) {
    for (let i = 0; i < this.pedalRows.length; i++) {
      const row = this.pedalRows[i];
      if (!row) continue;
      const raw = rawPedals?.[i] ?? 0;
      const hid = hidPedals?.[i] ?? 0;
      const pct = Math.max(0, Math.min(100, (hid / 65535) * 100));
      if (row.fill) {
        row.fill.style.width = `${pct.toFixed(1)}%`;
      }
      if (row.pct) {
        row.pct.textContent = `${pct.toFixed(0)}%`;
      }
      if (row.raw) {
        row.raw.textContent = `raw ${raw}`;
      }
    }
  }

  updateButtons(mask) {
    const u32 = mask >>> 0;
    for (let i = 0; i < this.buttonCells.length; i++) {
      const cell = this.buttonCells[i];
      if (!cell) continue;
      const active = ((u32 >>> i) & 1) === 1;
      cell.classList.toggle('active', active);
    }
  }

  _applyWheelTransform(deg) {
    if (this.wheelRotor) {
      this.wheelRotor.style.transform = `rotate(${deg.toFixed(2)}deg)`;
    }
    if (this.wheelBadge) {
      this.wheelBadge.classList.toggle(
        'at-lock',
        Math.abs(deg) >= this.steeringRangeDeg * 0.5 - 1.0
      );
    }
  }

  _startLoop() {
    const tick = () => {
      const diff = this.targetDeg - this.renderedDeg;
      if (Math.abs(diff) > 0.05) {
        this.renderedDeg += diff * 0.45;
      } else {
        this.renderedDeg = this.targetDeg;
      }
      this._applyWheelTransform(this.renderedDeg);
      this._drawScope();
      this._rafId = requestAnimationFrame(tick);
    };
    this._rafId = requestAnimationFrame(tick);
  }

  destroy() {
    if (this._rafId !== null) {
      cancelAnimationFrame(this._rafId);
      this._rafId = null;
    }
  }

  _drawScope() {
    if (!this.canvas || !this.ctx) return;

    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const rect = this.canvas.getBoundingClientRect();
    const cssW = Math.max(200, Math.floor(rect.width));
    const cssH = Math.max(140, Math.floor(rect.height));

    if (this.canvas.width !== Math.floor(cssW * dpr) || this.canvas.height !== Math.floor(cssH * dpr)) {
      this.canvas.width = Math.floor(cssW * dpr);
      this.canvas.height = Math.floor(cssH * dpr);
    }

    const ctx = this.ctx;
    ctx.save();
    ctx.scale(dpr, dpr);

    // Background
    ctx.fillStyle = '#0c111b';
    ctx.fillRect(0, 0, cssW, cssH);

    // Grid
    ctx.strokeStyle = 'rgba(148, 163, 184, 0.12)';
    ctx.lineWidth = 1;
    for (let i = 1; i < 4; i++) {
      const y = (cssH * i) / 4;
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(cssW, y);
      ctx.stroke();
    }
    for (let i = 1; i < 6; i++) {
      const x = (cssW * i) / 6;
      ctx.beginPath();
      ctx.moveTo(x, 0);
      ctx.lineTo(x, cssH);
      ctx.stroke();
    }

    // Center zero axis
    const midY = cssH * 0.5;
    ctx.strokeStyle = 'rgba(148, 163, 184, 0.28)';
    ctx.beginPath();
    ctx.moveTo(0, midY);
    ctx.lineTo(cssW, midY);
    ctx.stroke();

    const torqueRange = Math.max(0.5, this.maxTorqueNm * 1.1);
    const velRange = 1800.0;

    // Torque limit dashed guides
    const limitOffset = (this.maxTorqueNm / torqueRange) * (cssH * 0.44);
    ctx.save();
    ctx.setLineDash([4, 4]);
    ctx.strokeStyle = 'rgba(249, 115, 22, 0.35)';
    ctx.beginPath();
    ctx.moveTo(0, midY - limitOffset);
    ctx.lineTo(cssW, midY - limitOffset);
    ctx.moveTo(0, midY + limitOffset);
    ctx.lineTo(cssW, midY + limitOffset);
    ctx.stroke();
    ctx.restore();

    const n = this.samples.length;
    if (n > 1) {
      const stepX = cssW / (this.maxSamples - 1);
      const startX = cssW - (n - 1) * stepX;

      // Velocity trace (cyan)
      ctx.strokeStyle = '#38bdf8';
      ctx.lineWidth = 1.6;
      ctx.beginPath();
      for (let i = 0; i < n; i++) {
        const x = startX + i * stepX;
        const norm = Math.max(-1, Math.min(1, this.samples[i].vel / velRange));
        const y = midY - norm * (cssH * 0.44);
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      }
      ctx.stroke();

      // Torque trace (amber-orange)
      ctx.strokeStyle = '#fb923c';
      ctx.lineWidth = 2.0;
      ctx.beginPath();
      for (let i = 0; i < n; i++) {
        const x = startX + i * stepX;
        const norm = Math.max(-1, Math.min(1, this.samples[i].torque / torqueRange));
        const y = midY - norm * (cssH * 0.44);
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      }
      ctx.stroke();
    }

    // Axis scale annotations
    ctx.fillStyle = '#94a3b8';
    ctx.font = '11px ui-monospace, SFMono-Regular, Menlo, monospace';
    ctx.fillText(`+${this.maxTorqueNm.toFixed(2)} Nm`, 8, 14);
    ctx.fillText(`-${this.maxTorqueNm.toFixed(2)} Nm`, 8, cssH - 6);
    ctx.textAlign = 'right';
    ctx.fillStyle = '#38bdf8';
    ctx.fillText('Vel ±1800 °/s', cssW - 8, 14);
    ctx.fillStyle = '#fb923c';
    ctx.fillText('Torque (Nm)', cssW - 8, cssH - 6);

    ctx.restore();
  }
}
