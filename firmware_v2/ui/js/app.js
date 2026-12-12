import {
  DEFAULT_BAUD,
  PARAM_SCHEMA,
  PEDAL_CHANNELS,
  PRESETS,
  computeDirtyKeys,
  exportProfile,
  formatParamCommand,
  importProfile,
  isFlashSaveBlocked,
  isVbusNominal,
  makeDefaultParams,
  normalizeParamValue,
  parseLine,
  parseSysInfo,
  parseSysState,
} from './protocol.js';
import {
  WebSerialTransport,
  WebSocketTransport,
  detectRecommendedTransport,
} from './transport.js';
import { TelemetryVisualizer } from './telemetry_view.js';

const AXIS_CONTROLS = [
  { key: 'axis.range', label: 'Steering Range', hint: 'Lock-to-lock angle (180–1080°)' },
  { key: 'axis.max_nm', label: 'Max Torque Limit', hint: 'Safety torque clamp (0.2–3.0 Nm)' },
  { key: 'axis.lpf', label: 'Velocity LPF Cutoff', hint: 'Biquad LPF against 20T gear chatter' },
  { key: 'axis.sl_stiff', label: 'Soft-Lock Stiffness', hint: 'Endstop wall spring (0–2.0 Nm/°)' },
  { key: 'axis.sl_damp', label: 'Soft-Lock Damping', hint: 'Endstop wall damper (0–0.2)' },
  { key: 'axis.slew', label: 'Torque Slew Rate', hint: 'Optional ramp limiter (0 = off, 0–500 Nm/s)' },
  { key: 'axis.max_vel', label: 'Runaway Max Velocity', hint: 'Overspeed fault threshold (360–3600 °/s)' },
  { key: 'axis.invert', label: 'Invert Steering Axis', hint: 'Flip steering angle and FFB torque sign' },
  { key: 'axis.invert_ffb', label: 'Invert Game FFB Only', hint: 'Flip directional HID FFB sign without flipping X axis or Soft-Lock' },
];

const EFFECTS_CONTROLS = [
  { key: 'fx.gain', label: 'Master FFB Gain', hint: 'Overall DirectInput force multiplier' },
  { key: 'fx.constant', label: 'Constant & Ramp', hint: 'Direct steering forces & cornering load' },
  { key: 'fx.periodic', label: 'Periodic Effects', hint: 'Sine, Square, Triangle, Sawtooth (kerbs)' },
  { key: 'fx.spring', label: 'Spring Effect', hint: 'Dynamic centering spring' },
  { key: 'fx.damper', label: 'Damper & Inertia', hint: 'Velocity damping & rotational inertia' },
  { key: 'fx.friction', label: 'Friction Effect', hint: 'Coulomb friction with smooth ±8 °/s ramp' },
  { key: 'fx.idle_spring', label: 'Desktop Idle Spring', hint: 'Centering force when no FFB effect plays' },
  { key: 'fx.base_damper', label: 'Always-On Base Damper', hint: 'Local STM32 viscous damper on fast 80 Hz channel (0–100%, 180 °/s ref)' },
  { key: 'fx.base_friction', label: 'Always-On Base Friction', hint: 'Local micro-friction in ACTIVE_FFB with ±8 °/s ramp (0–50%)' },
  { key: 'fx.smooth', label: 'Game FFB Smoothing', hint: '1st-order LPF on Constant/Ramp game forces (0 = off, 0–100%)' },
  { key: 'fx.anti_osc', label: 'Anti-Oscillation Damper', hint: 'Progressive speed braking + pendulum reversal suppression on fast 80 Hz channel (0–100%)' },
];

class ConfiguratorApp {
  constructor() {
    this.transport = null;
    this.transportKind = 'websocket';
    this.connected = false;
    this.fsmState = 'OFFLINE';
    this.vbusVolts = null;
    this.odriveErr = 0;

    this.currentParams = makeDefaultParams();
    this.flashParams = makeDefaultParams();
    this.syncingDump = false;
    this.pendingSaveSnapshot = null;

    this._debounceTimers = new Map();
    this._statePollTimer = null;
    this._controlRefs = new Map();

    this._cacheDom();
    this._buildTelemetryDom();
    this._buildParamControls();
    this._buildPedalControls();
    this._populatePresets();
    this._bindEvents();

    this.visualizer = new TelemetryVisualizer({
      wheelRotor: this.dom.wheelRotor,
      wheelBadge: this.dom.wheelBadge,
      angleReadout: this.dom.angleReadout,
      velReadout: this.dom.velReadout,
      torqueReadout: this.dom.torqueReadout,
      softlockTag: this.dom.softlockTag,
      scopeCanvas: this.dom.scopeCanvas,
      pedalRows: this.pedalMeterRefs,
      buttonCells: this.buttonCellRefs,
    });

    this._initTransport();
  }

  _cacheDom() {
    const id = (s) => document.getElementById(s);
    this.dom = {
      connDot: id('conn-dot'),
      fwInfoBadge: id('fw-info-badge'),
      transportSelect: id('transport-select'),
      portPickerWrap: id('port-picker-wrap'),
      portSelect: id('port-select'),
      btnRefreshPorts: id('btn-refresh-ports'),
      btnConnect: id('btn-connect'),
      bridgeHint: id('bridge-hint'),

      fsmStatePill: id('fsm-state-pill'),
      vbusReadout: id('vbus-readout'),
      errReadout: id('err-readout'),
      teleHzSelect: id('tele-hz-select'),

      btnCal: id('btn-cal'),
      btnZero: id('btn-zero'),
      btnArm: id('btn-arm'),
      btnDisarm: id('btn-disarm'),
      btnClear: id('btn-clear'),
      btnSave: id('btn-save'),
      dirtyCount: id('dirty-count'),
      btnDefaults: id('btn-defaults'),

      presetSelect: id('preset-select'),
      btnExportJson: id('btn-export-json'),
      btnImportJson: id('btn-import-json'),
      importFileInput: id('import-file-input'),

      wheelRotor: id('wheel-rotor'),
      wheelBadge: id('wheel-badge'),
      angleReadout: id('angle-readout'),
      velReadout: id('vel-readout'),
      torqueReadout: id('torque-readout'),
      softlockTag: id('softlock-tag'),
      scopeCanvas: id('scope-canvas'),
      btnScopePause: id('btn-scope-pause'),
      btnScopeClear: id('btn-scope-clear'),

      pedalMeters: id('pedal-meters'),
      buttonGrid: id('button-grid'),
      btnHexReadout: id('btn-hex-readout'),

      axisParamList: id('axis-param-list'),
      effectsParamList: id('effects-param-list'),
      pedalsConfigGrid: id('pedals-config-grid'),

      consoleHideTele: id('console-hide-tele'),
      btnConsoleClear: id('btn-console-clear'),
      consoleLog: id('console-log'),
      consoleForm: id('console-form'),
      consoleCmdInput: id('console-cmd-input'),
    };
  }

  _buildTelemetryDom() {
    this.pedalMeterRefs = [];
    this.dom.pedalMeters.innerHTML = '';
    for (const ch of PEDAL_CHANNELS) {
      const row = document.createElement('div');
      row.className = 'pedal-meter-row';
      row.innerHTML = `
        <span>${ch.label}</span>
        <div class="meter-bar"><div class="meter-fill ch-${ch.id}"></div></div>
        <span class="mono" style="text-align:right">0%</span>
        <span class="mono muted" style="text-align:right">raw 0</span>
      `;
      this.dom.pedalMeters.appendChild(row);
      this.pedalMeterRefs.push({
        fill: row.querySelector('.meter-fill'),
        pct: row.children[2],
        raw: row.children[3],
      });
    }

    this.buttonCellRefs = [];
    this.dom.buttonGrid.innerHTML = '';
    for (let i = 0; i < 32; i++) {
      const cell = document.createElement('div');
      cell.className = 'btn-cell mono';
      cell.textContent = String(i + 1);
      this.dom.buttonGrid.appendChild(cell);
      this.buttonCellRefs.push(cell);
    }
  }

  _buildParamControls() {
    this._renderParamGroup(this.dom.axisParamList, AXIS_CONTROLS);
    this._renderParamGroup(this.dom.effectsParamList, EFFECTS_CONTROLS);
  }

  _renderParamGroup(container, items) {
    container.innerHTML = '';
    for (const item of items) {
      const spec = PARAM_SCHEMA[item.key];
      const row = document.createElement('div');
      row.className = 'param-row';
      row.dataset.key = item.key;

      const labelWrap = document.createElement('div');
      labelWrap.className = 'param-label-wrap';
      labelWrap.innerHTML = `
        <div class="param-title"><span class="dirty-dot" title="Unsaved in Flash"></span>${item.label}</div>
        <div class="param-hint">${item.hint}</div>
      `;
      row.appendChild(labelWrap);

      if (spec.type === 'bool') {
        const wrap = document.createElement('div');
        wrap.className = 'toggle-wrap';
        const chk = document.createElement('input');
        chk.type = 'checkbox';
        chk.checked = Boolean(this.currentParams[item.key]);
        const stateText = document.createElement('span');
        stateText.className = 'mono muted';
        stateText.textContent = chk.checked ? 'Enabled (1)' : 'Disabled (0)';

        chk.addEventListener('change', () => {
          const val = chk.checked ? 1 : 0;
          stateText.textContent = val ? 'Enabled (1)' : 'Disabled (0)';
          this._onUserParamChange(item.key, val, true);
        });

        wrap.append(chk, stateText);
        row.appendChild(wrap);
        this._controlRefs.set(item.key, { row, checkbox: chk, stateText });
      } else {
        const slider = document.createElement('input');
        slider.type = 'range';
        slider.className = 'param-slider';
        slider.min = String(spec.uiMin ?? spec.min);
        slider.max = String(spec.max);
        slider.step = String(spec.step);
        slider.value = String(this.currentParams[item.key]);

        const num = document.createElement('input');
        num.type = 'number';
        num.className = 'param-num mono';
        num.min = String(spec.min);
        num.max = String(spec.max);
        num.step = String(spec.step);
        num.value = String(this.currentParams[item.key]);

        const unit = document.createElement('span');
        unit.className = 'param-unit mono';
        unit.textContent = spec.unit || '';

        slider.addEventListener('input', () => {
          const val = Number.parseFloat(slider.value);
          num.value = spec.type === 'float' ? val.toFixed(spec.decimals ?? 2) : String(val);
          this._onUserParamChange(item.key, val, false);
        });

        slider.addEventListener('change', () => {
          const val = Number.parseFloat(slider.value);
          this._onUserParamChange(item.key, val, true);
        });

        num.addEventListener('change', () => {
          const norm = normalizeParamValue(item.key, num.value);
          if (norm === null) {
            num.value = String(this.currentParams[item.key]);
            return;
          }
          slider.value = String(Math.max(Number(slider.min), norm));
          num.value = spec.type === 'float' ? norm.toFixed(spec.decimals ?? 2) : String(norm);
          this._onUserParamChange(item.key, norm, true);
        });

        row.append(slider, num, unit);
        this._controlRefs.set(item.key, { row, slider, num });
      }

      container.appendChild(row);
    }
  }

  _buildPedalControls() {
    this.dom.pedalsConfigGrid.innerHTML = '';
    for (const ch of PEDAL_CHANNELS) {
      const card = document.createElement('div');
      card.className = 'pedal-card';

      const head = document.createElement('div');
      head.className = 'pedal-card-head';
      head.innerHTML = `<h3>${ch.label} (ch ${ch.id})</h3>`;

      const enLabel = document.createElement('label');
      enLabel.className = 'checkbox-inline';
      const enChk = document.createElement('input');
      enChk.type = 'checkbox';
      enLabel.append(enChk, document.createTextNode('Enabled'));
      enChk.addEventListener('change', () => {
        this._onUserParamChange(`ped.${ch.id}.en`, enChk.checked ? 1 : 0, true);
      });
      head.appendChild(enLabel);
      card.appendChild(head);

      const invField = document.createElement('div');
      invField.className = 'pedal-field';
      invField.innerHTML = `<label>Invert Axis</label><div></div><span class="mono muted">0|1</span>`;
      const invChk = document.createElement('input');
      invChk.type = 'checkbox';
      invChk.addEventListener('change', () => {
        this._onUserParamChange(`ped.${ch.id}.inv`, invChk.checked ? 1 : 0, true);
      });
      invField.children[1].appendChild(invChk);
      card.appendChild(invField);

      this._controlRefs.set(`ped.${ch.id}.en`, { row: enLabel, checkbox: enChk });
      this._controlRefs.set(`ped.${ch.id}.inv`, { row: invField, checkbox: invChk });

      const pedalSpecs = [
        { suffix: 'min', label: 'Raw Min', step: 1 },
        { suffix: 'max', label: 'Raw Max', step: 1 },
        { suffix: 'dz_lo', label: 'Deadzone Low (%)', step: 1 },
        { suffix: 'dz_hi', label: 'Deadzone High (%)', step: 1 },
        { suffix: 'gamma', label: 'Gamma Curve', step: 0.05 },
      ];

      for (const item of pedalSpecs) {
        const key = `ped.${ch.id}.${item.suffix}`;
        const spec = PARAM_SCHEMA[key];
        const field = document.createElement('div');
        field.className = 'pedal-field';

        const lbl = document.createElement('label');
        lbl.textContent = item.label;

        const slider = document.createElement('input');
        slider.type = 'range';
        slider.className = 'param-slider';
        slider.min = String(spec.min);
        slider.max = String(spec.max);
        slider.step = String(item.step);
        slider.value = String(this.currentParams[key]);

        const num = document.createElement('input');
        num.type = 'number';
        num.className = 'param-num mono';
        num.min = String(spec.min);
        num.max = String(spec.max);
        num.step = String(item.step);
        num.value = String(this.currentParams[key]);

        slider.addEventListener('input', () => {
          const val = Number.parseFloat(slider.value);
          num.value = spec.type === 'float' ? val.toFixed(spec.decimals ?? 2) : String(val);
          this._onUserParamChange(key, val, false);
        });
        slider.addEventListener('change', () => {
          this._onUserParamChange(key, Number.parseFloat(slider.value), true);
        });
        num.addEventListener('change', () => {
          const norm = normalizeParamValue(key, num.value);
          if (norm === null) {
            num.value = String(this.currentParams[key]);
            return;
          }
          slider.value = String(norm);
          num.value = spec.type === 'float' ? norm.toFixed(spec.decimals ?? 2) : String(norm);
          this._onUserParamChange(key, norm, true);
        });

        field.append(lbl, slider, num);
        card.appendChild(field);
        this._controlRefs.set(key, { row: field, slider, num });
      }

      const calRow = document.createElement('div');
      calRow.className = 'pedal-cal-row';
      const btnMin = document.createElement('button');
      btnMin.className = 'btn btn-xs btn-secondary';
      btnMin.textContent = 'Snapshot Min (cal_min!)';
      btnMin.addEventListener('click', () => this.sendCommand(`ped.${ch.id}.cal_min!`));

      const btnMax = document.createElement('button');
      btnMax.className = 'btn btn-xs btn-secondary';
      btnMax.textContent = 'Snapshot Max (cal_max!)';
      btnMax.addEventListener('click', () => this.sendCommand(`ped.${ch.id}.cal_max!`));

      calRow.append(btnMin, btnMax);
      card.appendChild(calRow);
      this.dom.pedalsConfigGrid.appendChild(card);
    }
  }

  _populatePresets() {
    for (const [id, preset] of Object.entries(PRESETS)) {
      const opt = document.createElement('option');
      opt.value = id;
      opt.textContent = preset.name;
      this.dom.presetSelect.appendChild(opt);
    }
  }

  _bindEvents() {
    document.querySelectorAll('.tab-btn').forEach((btn) => {
      btn.addEventListener('click', () => {
        document.querySelectorAll('.tab-btn').forEach((b) => b.classList.remove('active'));
        document.querySelectorAll('.tab-content').forEach((t) => t.classList.remove('active'));
        btn.classList.add('active');
        document.getElementById(`tab-${btn.dataset.tab}`)?.classList.add('active');
      });
    });

    this.dom.transportSelect.addEventListener('change', async () => {
      await this._selectTransport(this.dom.transportSelect.value);
    });

    this.dom.btnRefreshPorts.addEventListener('click', () => this._refreshPorts());

    this.dom.btnConnect.addEventListener('click', async () => {
      if (this.connected) {
        await this._disconnectGracefully();
      } else {
        await this._connect();
      }
    });

    this.dom.teleHzSelect.addEventListener('change', () => {
      if (this.connected) {
        this.sendCommand(`sys.tele=${this.dom.teleHzSelect.value}`);
      }
    });

    for (const btn of [this.dom.btnCal, this.dom.btnZero, this.dom.btnArm, this.dom.btnDisarm, this.dom.btnClear]) {
      btn.addEventListener('click', () => {
        if (btn.dataset.cmd) {
          this.sendCommand(btn.dataset.cmd);
        }
      });
    }

    this.dom.btnSave.addEventListener('click', () => {
      if (isFlashSaveBlocked(this.fsmState)) {
        this._appendLog('sys', 'Save blocked: Disarm wheel first (cannot erase Flash in ACTIVE_FFB or CALIBRATE).');
        return;
      }
      this.pendingSaveSnapshot = { ...this.currentParams };
      this.sendCommand('sys.save!');
    });

    this.dom.btnDefaults.addEventListener('click', () => {
      if (window.confirm('Reset all RAM parameters to firmware defaults?')) {
        this.sendCommand('sys.defaults!');
      }
    });

    this.dom.presetSelect.addEventListener('change', async () => {
      const id = this.dom.presetSelect.value;
      if (!id || !PRESETS[id]) return;
      await this._applyParamBatch(PRESETS[id].params, `Preset: ${PRESETS[id].name}`);
      this.dom.presetSelect.value = '';
    });

    this.dom.btnExportJson.addEventListener('click', () => {
      const json = exportProfile('DIY-FFB-Profile', this.currentParams);
      const blob = new Blob([json], { type: 'application/json' });
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = `ffb-wheel-profile-${new Date().toISOString().slice(0, 10)}.json`;
      a.click();
      URL.revokeObjectURL(url);
    });

    this.dom.btnImportJson.addEventListener('click', () => {
      this.dom.importFileInput.click();
    });

    this.dom.importFileInput.addEventListener('change', async (ev) => {
      const file = ev.target.files?.[0];
      ev.target.value = '';
      if (!file) return;
      try {
        const text = await file.text();
        const imported = importProfile(text);
        await this._applyParamBatch(imported.params, `Imported: ${imported.name}`);
      } catch (err) {
        this._appendLog('err', err.message);
      }
    });

    this.dom.btnScopePause.addEventListener('click', () => {
      const next = this.dom.btnScopePause.textContent === 'Pause';
      this.visualizer.setPaused(next);
      this.dom.btnScopePause.textContent = next ? 'Resume' : 'Pause';
    });

    this.dom.btnScopeClear.addEventListener('click', () => {
      this.visualizer.clearScope();
    });

    this.dom.btnConsoleClear.addEventListener('click', () => {
      this.dom.consoleLog.textContent = '';
    });

    this.dom.consoleForm.addEventListener('submit', (ev) => {
      ev.preventDefault();
      const cmd = this.dom.consoleCmdInput.value.trim();
      if (!cmd) return;
      this.dom.consoleCmdInput.value = '';
      this.sendCommand(cmd);
    });

    const shutdownTele = () => {
      if (this.connected && this.transport) {
        this.transport.sendLine('sys.tele=0').catch(() => {});
      }
    };
    window.addEventListener('pagehide', shutdownTele);
    window.addEventListener('beforeunload', shutdownTele);

    this._updateActionButtons();
  }

  async _initTransport() {
    const recommended = await detectRecommendedTransport();
    if (!WebSerialTransport.isSupported()) {
      const opt = this.dom.transportSelect.querySelector('option[value="webserial"]');
      if (opt) {
        opt.textContent = 'Web Serial (Unavailable in this browser)';
      }
    }
    this.dom.transportSelect.value = recommended;
    await this._selectTransport(recommended);
  }

  async _selectTransport(kind) {
    if (this.connected) {
      await this._disconnectGracefully();
    }
    if (this.transport instanceof WebSocketTransport) {
      this.transport.closeBridgeSocket();
    }

    this.transportKind = kind;
    this.dom.bridgeHint.hidden = true;

    if (kind === 'webserial') {
      this.transport = new WebSerialTransport();
      this.dom.portPickerWrap.hidden = true;
      if (!WebSerialTransport.isSupported()) {
        this._showHint(
          'Web Serial API is unavailable in this browser (e.g. Firefox / Zen Browser). Switch to "WebSocket Bridge" and run: python3 ui/server.py'
        );
      }
    } else {
      this.transport = new WebSocketTransport();
      this.dom.portPickerWrap.hidden = false;
    }

    this.transport.addEventListener('line', (e) => this._handleRxLine(e.detail));
    this.transport.addEventListener('status', (e) => this._handleStatus(e.detail));
    this.transport.addEventListener('ports', (e) => this._handlePorts(e.detail));
    this.transport.addEventListener('error', (e) => {
      this._appendLog('err', String(e.detail));
      this._showHint(String(e.detail));
    });

    await this._refreshPorts();
  }

  _showHint(msg) {
    this.dom.bridgeHint.textContent = msg;
    this.dom.bridgeHint.hidden = false;
  }

  async _refreshPorts() {
    if (!this.transport) return;
    try {
      await this.transport.listPorts();
      this.dom.bridgeHint.hidden = true;
    } catch (err) {
      if (this.transportKind === 'websocket') {
        this._showHint(
          `${err.message}. Start the local bridge with "python3 ui/server.py" or switch to Web Serial in Chromium.`
        );
      }
    }
  }

  _handlePorts({ ports, autoPort }) {
    const prev = this.dom.portSelect.value;
    this.dom.portSelect.innerHTML = '';

    const autoOpt = document.createElement('option');
    autoOpt.value = 'auto';
    autoOpt.textContent = autoPort ? `Auto (${autoPort} · STM32)` : 'Auto (VID 1209 / PID FFB0)';
    this.dom.portSelect.appendChild(autoOpt);

    for (const p of ports) {
      const opt = document.createElement('option');
      opt.value = p.device;
      opt.textContent = p.is_stm32 ? `${p.device} — ${p.description} [STM32]` : `${p.device} — ${p.description}`;
      this.dom.portSelect.appendChild(opt);
    }

    if ([...this.dom.portSelect.options].some((o) => o.value === prev)) {
      this.dom.portSelect.value = prev;
    }
  }

  async _connect() {
    if (!this.transport) return;
    this.dom.bridgeHint.hidden = true;
    try {
      const port = this.dom.portSelect.value || 'auto';
      await this.transport.connect(port, DEFAULT_BAUD);
    } catch (err) {
      this._appendLog('err', err.message);
      this._showHint(err.message);
    }
  }

  async _disconnectGracefully() {
    this._stopStatePoll();
    if (this.transport) {
      try {
        if (this.connected) {
          await this.transport.sendLine('sys.tele=0');
        }
      } catch (_) {
        // ignore
      }
      await this.transport.disconnect();
    }
  }

  _handleStatus(status) {
    const wasConnected = this.connected;
    this.connected = Boolean(status.connected);

    this.dom.connDot.classList.toggle('connected', this.connected);
    this.dom.connDot.classList.toggle('reconnecting', Boolean(status.reconnecting));
    this.dom.btnConnect.textContent = this.connected ? 'Disconnect' : 'Connect';

    if (status.reconnecting) {
      this.dom.fwInfoBadge.textContent = `Reconnecting (${status.reason || 'link lost'})…`;
    } else if (!this.connected) {
      this._stopStatePoll();
      this.fsmState = 'OFFLINE';
      this.vbusVolts = null;
      this.odriveErr = 0;
      this.dom.fwInfoBadge.textContent = 'STM32F303 + ODrive · Disconnected';
      this.visualizer.reset();
      this._updateStatusDisplay();
    } else if (!wasConnected) {
      this.dom.fwInfoBadge.textContent = `Connected on ${status.port || 'Serial'} @ ${status.baud || DEFAULT_BAUD}`;
      this._appendLog('sys', `Connected (${status.port || 'Serial'})`);
      this._runInitialSync();
      this._startStatePoll();
    }

    this._updateActionButtons();
  }

  async _runInitialSync() {
    this.syncingDump = true;
    await this.sendCommand('sys.info?');
    await this.sendCommand('sys.state?');
    await this.sendCommand('sys.dump?');
    const hz = Number.parseInt(this.dom.teleHzSelect.value, 10) || 0;
    if (hz > 0) {
      await this.sendCommand(`sys.tele=${hz}`);
    }
  }

  _startStatePoll() {
    this._stopStatePoll();
    this._statePollTimer = setInterval(() => {
      if (this.connected) {
        this.sendCommand('sys.state?', { silent: true });
      }
    }, 500);
  }

  _stopStatePoll() {
    if (this._statePollTimer !== null) {
      clearInterval(this._statePollTimer);
      this._statePollTimer = null;
    }
  }

  async sendCommand(cmd, opts = {}) {
    if (!this.transport || !this.connected) {
      if (!opts.silent) {
        this._appendLog('err', `Not connected: ${cmd}`);
      }
      return;
    }
    try {
      if (!opts.silent) {
        this._appendLog('tx', `> ${cmd}`);
      }
      await this.transport.sendLine(cmd);
    } catch (err) {
      this._appendLog('err', err.message);
    }
  }

  _handleRxLine(rawLine) {
    const parsed = parseLine(rawLine);

    if (parsed.type === 'telemetry') {
      const t = parsed.data;
      this.fsmState = t.stateName;
      this.vbusVolts = t.vbus;
      this.dom.btnHexReadout.textContent = `0x${t.btnHex.padStart(8, '0')}`;
      this.visualizer.pushFrame(t);
      this._updateStatusDisplay();
      this._updateActionButtons();
      if (!this.dom.consoleHideTele.checked) {
        this._appendLog('rx', rawLine);
      }
      return;
    }

    this._appendLog('rx', rawLine);

    if (parsed.type === 'response') {
      this._handleCommandResponse(parsed.data);
    }
  }

  _handleCommandResponse(resp) {
    if (resp.key === 'sys.info') {
      const info = parseSysInfo(resp.payload);
      if (info) {
        this.dom.fwInfoBadge.textContent = `FW ${info.fw || '?'} · MCU ${info.mcu || '?'} · ${info.caps || ''}`;
      }
      return;
    }

    if (resp.key === 'sys.state') {
      const st = parseSysState(resp.payload);
      if (st) {
        this.fsmState = st.stateName;
        this.vbusVolts = st.vbus;
        this.odriveErr = st.err;
        this._updateStatusDisplay();
        this._updateActionButtons();
      }
      return;
    }

    if (resp.key === 'sys.save') {
      if (resp.payload === 'OK') {
        this.flashParams = { ...(this.pendingSaveSnapshot || this.currentParams) };
        this.pendingSaveSnapshot = null;
        this._refreshDirtyHighlights();
        this._appendLog('sys', 'Configuration saved to STM32 Flash.');
      } else {
        this.pendingSaveSnapshot = null;
        this._appendLog('err', `Flash save failed: ${resp.payload}`);
      }
      return;
    }

    if (resp.key === 'sys.defaults' && resp.payload === 'OK') {
      this.syncingDump = true;
      this.sendCommand('sys.dump?');
      return;
    }

    if (resp.key === 'sys.tele') {
      if (resp.kind === 'dump_entry') {
        this.syncingDump = false;
        const hzVal = Number.parseInt(resp.payload, 10);
        if (Number.isInteger(hzVal) && [...this.dom.teleHzSelect.options].some((o) => Number(o.value) === hzVal)) {
          this.dom.teleHzSelect.value = String(hzVal);
        }
        this._refreshAllControlInputs();
        this._refreshDirtyHighlights();
      }
      return;
    }

    // Parameter value update from sys.dump?, setter echo, query, or ped.<ch>.cal_min!/cal_max!
    let targetKey = resp.key;
    if (targetKey.endsWith('.cal_min')) {
      targetKey = targetKey.replace(/\.cal_min$/, '.min');
    } else if (targetKey.endsWith('.cal_max')) {
      targetKey = targetKey.replace(/\.cal_max$/, '.max');
    }

    if (PARAM_SCHEMA[targetKey] && !resp.isError) {
      const norm = normalizeParamValue(targetKey, resp.valueStr);
      if (norm !== null) {
        this.currentParams[targetKey] = norm;
        if (resp.kind === 'dump_entry' || this.syncingDump) {
          this.flashParams[targetKey] = norm;
        }
        this._syncSingleControl(targetKey);
        this._refreshDirtyHighlights();
        this._syncVisualizerLimits();
      }
    }
  }

  _onUserParamChange(key, value, immediate) {
    const norm = normalizeParamValue(key, value);
    if (norm === null) return;
    this.currentParams[key] = norm;
    this._refreshDirtyHighlights();
    this._syncVisualizerLimits();

    if (!this.connected) return;

    const sendNow = () => {
      this._debounceTimers.delete(key);
      try {
        const cmd = formatParamCommand(key, this.currentParams[key]);
        this.sendCommand(cmd);
      } catch (err) {
        this._appendLog('err', err.message);
      }
    };

    if (this._debounceTimers.has(key)) {
      clearTimeout(this._debounceTimers.get(key));
    }
    if (immediate) {
      sendNow();
    } else {
      this._debounceTimers.set(key, setTimeout(sendNow, 45));
    }
  }

  async _applyParamBatch(paramMap, label) {
    let applied = 0;
    for (const [key, rawVal] of Object.entries(paramMap)) {
      if (!PARAM_SCHEMA[key]) continue;
      const norm = normalizeParamValue(key, rawVal);
      if (norm === null) continue;
      this.currentParams[key] = norm;
      this._syncSingleControl(key);
      if (this.connected) {
        await this.sendCommand(formatParamCommand(key, norm));
      }
      applied++;
    }
    this._syncVisualizerLimits();
    this._refreshDirtyHighlights();
    this._appendLog('sys', `${label} (${applied} parameters applied to RAM)`);
  }

  _syncSingleControl(key) {
    const ref = this._controlRefs.get(key);
    const spec = PARAM_SCHEMA[key];
    if (!ref || !spec) return;
    const val = this.currentParams[key];

    if (ref.checkbox) {
      ref.checkbox.checked = Boolean(val);
      if (ref.stateText) {
        ref.stateText.textContent = val ? 'Enabled (1)' : 'Disabled (0)';
      }
      return;
    }
    if (ref.slider) {
      ref.slider.value = String(Math.max(Number(ref.slider.min), val));
    }
    if (ref.num) {
      ref.num.value = spec.type === 'float' ? val.toFixed(spec.decimals ?? 2) : String(val);
    }
  }

  _refreshAllControlInputs() {
    for (const key of this._controlRefs.keys()) {
      this._syncSingleControl(key);
    }
    this._syncVisualizerLimits();
  }

  _syncVisualizerLimits() {
    if (!this.visualizer) return;
    this.visualizer.setConfigLimits({
      steeringRangeDeg: this.currentParams['axis.range'],
      maxTorqueNm: this.currentParams['axis.max_nm'],
    });
  }

  _refreshDirtyHighlights() {
    const dirty = computeDirtyKeys(this.currentParams, this.flashParams);
    for (const [key, ref] of this._controlRefs.entries()) {
      if (ref.row) {
        ref.row.classList.toggle('dirty', dirty.has(key));
      }
    }
    const count = dirty.size;
    this.dom.dirtyCount.textContent = String(count);
    this.dom.dirtyCount.hidden = count === 0;
    this.dom.btnSave.classList.toggle('has-dirty', count > 0);
  }

  _updateStatusDisplay() {
    this.dom.fsmStatePill.textContent = this.fsmState;
    this.dom.fsmStatePill.className = `state-pill state-${this.fsmState}`;

    if (this.vbusVolts === null) {
      this.dom.vbusReadout.textContent = '--.- V';
      this.dom.vbusReadout.classList.remove('bad');
    } else {
      this.dom.vbusReadout.textContent = `${this.vbusVolts.toFixed(1)} V`;
      this.dom.vbusReadout.classList.toggle('bad', !isVbusNominal(this.vbusVolts));
    }

    this.dom.errReadout.textContent = String(this.odriveErr);
    this.dom.errReadout.classList.toggle('bad', this.odriveErr !== 0);
  }

  _updateActionButtons() {
    const off = !this.connected;
    const flashBlocked = isFlashSaveBlocked(this.fsmState);

    this.dom.btnCal.disabled = off || this.fsmState === 'ACTIVE_FFB' || this.fsmState === 'CALIBRATE';
    this.dom.btnZero.disabled = off;
    this.dom.btnArm.disabled = off || this.fsmState === 'ACTIVE_FFB' || this.fsmState === 'CALIBRATE';
    this.dom.btnDisarm.disabled = off;
    this.dom.btnClear.disabled = off;
    this.dom.btnSave.disabled = off || flashBlocked;
    this.dom.btnSave.title = flashBlocked
      ? `Blocked during ${this.fsmState} (Disarm before saving to Flash)`
      : 'Save current parameters to STM32 Flash Page 127';
    this.dom.btnDefaults.disabled = off;
    this.dom.teleHzSelect.disabled = off;
  }

  _appendLog(kind, text) {
    const el = this.dom.consoleLog;
    const line = document.createElement('div');
    line.className = `log-${kind}`;
    const ts = new Date().toLocaleTimeString('en-GB', { hour12: false });
    line.textContent = `[${ts}] ${text}`;
    el.appendChild(line);
    while (el.childElementCount > 400) {
      el.removeChild(el.firstChild);
    }
    el.scrollTop = el.scrollHeight;
  }
}

window.addEventListener('DOMContentLoaded', () => {
  window.__ffbApp = new ConfiguratorApp();
});
