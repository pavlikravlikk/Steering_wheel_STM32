# DIY FFB Wheel Configurator (`ui/`)

Universal browser-based configurator for the STM32F303 + ODrive DIY Force Feedback Steering Wheel (`CommandRouter` USB CDC protocol).

Works across **all browsers and OSes**:
- **Universal WebSocket Mode (`ui/server.py`)**: Works in **Zen Browser, Firefox, Safari, Chrome, Edge, Brave** on Linux and Windows via a lightweight local Python HTTP + WebSocket-to-Serial bridge (`pyserial` + `websockets`).
- **Direct Web Serial Mode (Chromium only)**: Works directly in Chrome / Edge / Brave without running the Python bridge if served over `localhost` or HTTPS.

---

## 1. Linux USB Permissions (Fedora / Ubuntu / Arch)

Install the udev rule for STM32 Composite USB (`VID 0x1209`, `PID 0xFFB0`) so `ttyACM*` and `hidraw*` work without `root`:

```bash
./scripts/install-udev.sh
```

Then unplug and replug the **USB USER** micro-USB cable.  
*(Optional fallback if your distro needs group membership for non-uaccess serial tools: `sudo usermod -aG dialout "$USER"` and re-login.)*

---

## 2. Running with Python Bridge (Recommended for Firefox / Zen / All Browsers)

### Install dependencies (`pyserial` + `websockets` only)

```bash
python3 -m venv ui/.venv
source ui/.venv/bin/activate        # Windows PowerShell: ui\.venv\Scripts\Activate.ps1
pip install -r ui/requirements.txt
```

### Start the Configurator

```bash
python3 ui/server.py --open
```

Then open **http://127.0.0.1:8765** in any browser (Zen Browser, Firefox, Chrome, Edge, Safari).

- The bridge auto-detects the STM32 virtual COM port by **VID `0x1209` / PID `0xFFB0`** (`115200` baud).
- You can also list/select explicit ports (`COMx` on Windows, `/dev/ttyACMx` on Linux).
- When the browser tab closes or disconnects, `ui/server.py` automatically sends `sys.tele=0\n` to stop the telemetry stream cleanly.

---

## 3. Running Direct Web Serial Mode (Chromium without Python)

If you use Chrome, Edge, or Brave and do not want to install Python packages, serve `ui/` with any static server (e.g. `python3 -m http.server 8080 -d ui`), open `http://127.0.0.1:8080`, select **Web Serial (Chromium Direct)**, and click **Connect**.

---

## 4. Safety & Workflow Notes

- **Flash Save Guard:** `Save to Flash` (`sys.save!`) is automatically disabled in the UI while the wheel is in `ACTIVE_FFB` or `CALIBRATE` (STM32F303 single-bank Flash erase stalls CPU fetch). Disarm (`sys.disarm!`) first before saving.
- **Unsaved Highlight:** Any slider or field modified in RAM that differs from the last `sys.dump?` / `sys.save!` baseline is highlighted in amber.
- **Profiles:** Use **Export JSON** / **Import JSON** or built-in presets (Safe Test, GT3, Drift, Rally) to switch setups quickly.

---

## 5. Automated Tests (No Hardware Required)

```bash
# JS protocol parser, schema, and JSON profile tests (Node.js built-in test runner)
node --test ui/tests/test_protocol.mjs

# Python WebSocket-Serial bridge and static server tests (mocked serial/WS)
python3 -m unittest discover -s ui/tests -v
```
