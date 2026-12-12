import { spawn } from 'node:child_process';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const rootDir = path.resolve(__dirname, '..');
const devUrl = 'http://127.0.0.1:5173';

function binPath(name) {
  const ext = process.platform === 'win32' ? '.cmd' : '';
  return path.join(rootDir, 'node_modules', '.bin', `${name}${ext}`);
}

function runSyncLike(cmd, args) {
  return new Promise((resolve, reject) => {
    const child = spawn(cmd, args, { cwd: rootDir, stdio: 'inherit' });
    child.on('exit', (code) => {
      if (code === 0) resolve();
      else reject(new Error(`${cmd} exited with code ${code}`));
    });
    child.on('error', reject);
  });
}

function waitForServer(url, timeoutMs = 20000) {
  const started = Date.now();
  return new Promise((resolve, reject) => {
    const check = () => {
      const req = http.get(url, (res) => {
        res.resume();
        resolve();
      });
      req.on('error', () => {
        if (Date.now() - started > timeoutMs) {
          reject(new Error(`Timed out waiting for Vite dev server at ${url}`));
          return;
        }
        setTimeout(check, 200);
      });
    };
    check();
  });
}

await runSyncLike(process.execPath, [path.join(rootDir, 'scripts/build-electron.mjs')]);

const viteProc = spawn(binPath('vite'), ['--host', '127.0.0.1', '--port', '5173', '--strictPort'], {
  cwd: rootDir,
  stdio: 'inherit',
  shell: process.platform === 'win32',
});

let electronProc = null;
const cleanup = () => {
  if (electronProc && !electronProc.killed) {
    electronProc.kill();
  }
  if (!viteProc.killed) {
    viteProc.kill();
  }
};

process.on('SIGINT', () => {
  cleanup();
  process.exit(0);
});
process.on('SIGTERM', () => {
  cleanup();
  process.exit(0);
});

try {
  await waitForServer(devUrl);
  electronProc = spawn(binPath('electron'), ['.'], {
    cwd: rootDir,
    stdio: 'inherit',
    shell: process.platform === 'win32',
    env: {
      ...process.env,
      VITE_DEV_SERVER_URL: devUrl,
    },
  });

  electronProc.on('exit', (code) => {
    cleanup();
    process.exit(code ?? 0);
  });
} catch (err) {
  console.error(err);
  cleanup();
  process.exit(1);
}
