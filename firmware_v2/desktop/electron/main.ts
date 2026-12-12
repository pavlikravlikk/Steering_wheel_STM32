import { app, BrowserWindow, ipcMain, session } from 'electron';
import path from 'node:path';
import {
  ElectronSerialPortInfo,
  isStm32FfbPort,
  normalizePortList,
  selectSerialPortId,
  SerialSelectionMode,
} from './serialMatcher';

let mainWindow: BrowserWindow | null = null;
let knownPorts: ElectronSerialPortInfo[] = [];
let pendingTarget: { mode: SerialSelectionMode; portId: string | null } = {
  mode: 'auto',
  portId: null,
};

let quitInProgress = false;
let quitCleanupDone = false;
let quitFallbackTimer: NodeJS.Timeout | null = null;

function pushPortsToRenderer(): void {
  if (mainWindow && !mainWindow.isDestroyed()) {
    mainWindow.webContents.send('serial:ports-updated', normalizePortList(knownPorts));
  }
}

function registerSerialHandlers(): void {
  const ses = session.defaultSession;

  ses.setPermissionCheckHandler((_webContents, permission) => {
    return permission === 'serial' || permission === 'clipboard-sanitized-write';
  });

  ses.setDevicePermissionHandler((details) => {
    if (details.deviceType === 'serial') {
      return true;
    }
    return false;
  });

  ses.on('select-serial-port', (event, portList, _webContents, callback) => {
    event.preventDefault();
    knownPorts = [...portList];
    pushPortsToRenderer();

    const targetMode = pendingTarget.mode;
    const targetPortId = pendingTarget.portId;
    pendingTarget = { mode: 'auto', portId: null };

    const chosenPortId = selectSerialPortId(portList, targetMode, targetPortId);
    callback(chosenPortId);
  });

  ses.on('serial-port-added', (_event, port) => {
    const idx = knownPorts.findIndex((p) => p.portId === port.portId);
    if (idx >= 0) {
      knownPorts[idx] = port;
    } else {
      knownPorts = [...knownPorts, port];
    }
    pushPortsToRenderer();
    if (mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.webContents.send('serial:port-added', {
        portId: port.portId,
        portName: port.portName,
        isStm32: isStm32FfbPort(port),
      });
    }
  });

  ses.on('serial-port-removed', (_event, port) => {
    knownPorts = knownPorts.filter((p) => p.portId !== port.portId);
    pushPortsToRenderer();
    if (mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.webContents.send('serial:port-removed', {
        portId: port.portId,
        portName: port.portName,
        isStm32: isStm32FfbPort(port),
      });
    }
  });
}

function finishGracefulQuit(): void {
  if (quitFallbackTimer) {
    clearTimeout(quitFallbackTimer);
    quitFallbackTimer = null;
  }
  quitCleanupDone = true;
  quitInProgress = false;
  app.quit();
}

function triggerGracefulQuit(event: Electron.Event): void {
  if (quitCleanupDone) {
    return;
  }
  event.preventDefault();
  if (quitInProgress) {
    return;
  }
  quitInProgress = true;

  if (!mainWindow || mainWindow.isDestroyed()) {
    finishGracefulQuit();
    return;
  }

  ipcMain.once('app:quit-ready', () => {
    finishGracefulQuit();
  });

  quitFallbackTimer = setTimeout(() => {
    finishGracefulQuit();
  }, 750);

  mainWindow.webContents.send('app:prepare-quit');
}

function createWindow(): void {
  const iconPath = path.join(__dirname, '../assets/icon.png');

  mainWindow = new BrowserWindow({
    width: 1420,
    height: 900,
    minWidth: 1120,
    minHeight: 700,
    frame: false,
    backgroundColor: '#090B0E',
    title: 'STM32 FFB Wheel Studio',
    icon: iconPath,
    show: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.cjs'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
    },
  });

  mainWindow.once('ready-to-show', () => {
    mainWindow?.show();
  });

  mainWindow.on('maximize', () => {
    mainWindow?.webContents.send('window:maximized-changed', true);
  });

  mainWindow.on('unmaximize', () => {
    mainWindow?.webContents.send('window:maximized-changed', false);
  });

  mainWindow.on('close', (event) => {
    triggerGracefulQuit(event);
  });

  mainWindow.on('closed', () => {
    mainWindow = null;
  });

  const devUrl = process.env.VITE_DEV_SERVER_URL;
  if (devUrl) {
    void mainWindow.loadURL(devUrl);
  } else {
    void mainWindow.loadFile(path.join(__dirname, '../dist/index.html'));
  }
}

function registerIpcHandlers(): void {
  ipcMain.handle('window:minimize', () => {
    mainWindow?.minimize();
  });

  ipcMain.handle('window:maximize-toggle', () => {
    if (!mainWindow) return false;
    if (mainWindow.isMaximized()) {
      mainWindow.unmaximize();
    } else {
      mainWindow.maximize();
    }
    return mainWindow.isMaximized();
  });

  ipcMain.handle('window:close', () => {
    mainWindow?.close();
  });

  ipcMain.handle('window:is-maximized', () => {
    return mainWindow?.isMaximized() ?? false;
  });

  ipcMain.handle('serial:set-target', (_event, payload: { mode: SerialSelectionMode; portId?: string | null }) => {
    pendingTarget = {
      mode: payload?.mode || 'auto',
      portId: payload?.portId ?? null,
    };
  });

  ipcMain.handle('serial:get-known-ports', () => {
    return normalizePortList(knownPorts);
  });
}

app.whenReady().then(() => {
  registerSerialHandlers();
  registerIpcHandlers();
  createWindow();

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) {
      createWindow();
    }
  });
});

app.on('before-quit', (event) => {
  triggerGracefulQuit(event);
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') {
    app.quit();
  }
});
