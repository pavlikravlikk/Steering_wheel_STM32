#!/usr/bin/env python3
"""Cross-platform HTTP static server + WebSocket-to-Serial bridge for DIY FFB Wheel.

Serves the web configurator UI on http://127.0.0.1:8765 and bridges newline-delimited
CommandRouter lines ([cmd|val] and #T,... telemetry) over ws://127.0.0.1:8765/ws.
Only depends on pyserial and websockets (plus Python 3 stdlib).
"""

from __future__ import annotations

import argparse
import asyncio
import dataclasses
import http
import json
import mimetypes
from pathlib import Path
import queue
import sys
import threading
import urllib.parse
import webbrowser
from typing import Any, Callable

try:
    import serial  # type: ignore
    import serial.tools.list_ports  # type: ignore
except ImportError:
    serial = None  # type: ignore

try:
    import websockets  # type: ignore
    from websockets.asyncio.server import serve as ws_serve  # type: ignore
    from websockets.datastructures import Headers  # type: ignore
    from websockets.http11 import Response as WsHttpResponse  # type: ignore
except ImportError:
    websockets = None  # type: ignore
    ws_serve = None  # type: ignore
    Headers = None  # type: ignore
    WsHttpResponse = None  # type: ignore


STM32_VID = 0x1209
STM32_PID = 0xFFB0
DEFAULT_BAUD = 115200
DEFAULT_HOST = "127.0.0.1"
DEFAULT_PORT = 8765

UI_ROOT = Path(__file__).resolve().parent

ALLOWED_EXACT_FILES = {
    "index.html",
    "style.css",
}
ALLOWED_SUBDIRS = {"js"}
ALLOWED_EXTENSIONS = {".html", ".css", ".js", ".svg", ".png", ".ico"}

MIME_OVERRIDES = {
    ".html": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
    ".svg": "image/svg+xml",
    ".png": "image/png",
    ".ico": "image/x-icon",
}


@dataclasses.dataclass(frozen=True)
class PortInfo:
    """Normalized serial port metadata sent to UI clients."""

    device: str
    description: str
    vid: int | None
    pid: int | None
    is_stm32: bool

    def to_dict(self) -> dict[str, Any]:
        return {
            "device": self.device,
            "description": self.description,
            "vid": self.vid,
            "pid": self.pid,
            "is_stm32": self.is_stm32,
        }


def _default_port_lister() -> list[Any]:
    if serial is None:
        return []
    return list(serial.tools.list_ports.comports())


def _default_serial_factory(port: str, baud: int) -> Any:
    if serial is None:
        raise RuntimeError("pyserial is not installed")
    return serial.Serial(
        port=port,
        baudrate=baud,
        timeout=0.05,
        write_timeout=0.5,
    )


def list_available_ports(
    port_lister: Callable[[], list[Any]] | None = None,
) -> list[PortInfo]:
    """Return sorted serial ports, prioritizing STM32 VID 0x1209 / PID 0xFFB0."""
    lister = port_lister or _default_port_lister
    raw_ports = lister()
    result: list[PortInfo] = []
    for item in raw_ports:
        device = str(getattr(item, "device", "") or "")
        if not device:
            continue
        desc = str(getattr(item, "description", "") or device)
        vid = getattr(item, "vid", None)
        pid = getattr(item, "pid", None)
        vid_int = int(vid) if vid is not None else None
        pid_int = int(pid) if pid is not None else None
        is_stm32 = (vid_int == STM32_VID) and (pid_int == STM32_PID)
        result.append(
            PortInfo(
                device=device,
                description=desc,
                vid=vid_int,
                pid=pid_int,
                is_stm32=is_stm32,
            )
        )
    result.sort(key=lambda p: (not p.is_stm32, p.device))
    return result


def find_stm32_port(ports: list[PortInfo]) -> str | None:
    """Return device path for the first port matching STM32 VID/PID."""
    for p in ports:
        if p.is_stm32:
            return p.device
    return None


def resolve_static_file(ui_root: Path, url_path: str) -> tuple[int, str, bytes]:
    """Safely resolve a static UI asset inside ui_root.

    Blocks directory traversal and prevents exposing server.py, tests, or docs.
    """
    parsed = urllib.parse.urlsplit(url_path)
    raw_rel = urllib.parse.unquote(parsed.path).lstrip("/")
    if raw_rel == "":
        raw_rel = "index.html"

    # Reject backslashes, null bytes, or hidden segments before path resolution.
    if "\\" in raw_rel or "\x00" in raw_rel:
        return 403, "text/plain; charset=utf-8", b"Forbidden"

    rel_parts = Path(raw_rel).parts
    if not rel_parts or any(part in ("..", ".", "") or part.startswith(".") for part in rel_parts):
        return 403, "text/plain; charset=utf-8", b"Forbidden"

    if len(rel_parts) == 1:
        if rel_parts[0] not in ALLOWED_EXACT_FILES and Path(rel_parts[0]).suffix.lower() not in {
            ".svg",
            ".png",
            ".ico",
        }:
            return 403, "text/plain; charset=utf-8", b"Forbidden"
    elif len(rel_parts) == 2 and rel_parts[0] in ALLOWED_SUBDIRS:
        if Path(rel_parts[1]).suffix.lower() not in ALLOWED_EXTENSIONS:
            return 403, "text/plain; charset=utf-8", b"Forbidden"
    else:
        return 403, "text/plain; charset=utf-8", b"Forbidden"

    root_resolved = ui_root.resolve()
    target = (root_resolved / raw_rel).resolve()
    try:
        target.relative_to(root_resolved)
    except ValueError:
        return 403, "text/plain; charset=utf-8", b"Forbidden"

    if not target.is_file():
        return 404, "text/plain; charset=utf-8", b"Not Found"

    ext = target.suffix.lower()
    ctype = MIME_OVERRIDES.get(ext) or mimetypes.guess_type(target.name)[0] or "application/octet-stream"
    return 200, ctype, target.read_bytes()


class SerialBridge:
    """Manages one STM32 CDC serial connection and broadcasts lines to WS clients."""

    def __init__(
        self,
        loop: asyncio.AbstractEventLoop,
        serial_factory: Callable[[str, int], Any] | None = None,
        port_lister: Callable[[], list[Any]] | None = None,
        reconnect_interval_s: float = 1.0,
    ) -> None:
        self.loop = loop
        self._serial_factory = serial_factory or _default_serial_factory
        self._port_lister = port_lister or _default_port_lister
        self._reconnect_interval_s = reconnect_interval_s

        self._clients: set[Any] = set()
        self._state_lock = threading.Lock()
        self._tx_queue: queue.Queue[bytes] = queue.Queue()

        self._desired_connected = False
        self._requested_port = "auto"
        self._active_port: str | None = None
        self._baud = DEFAULT_BAUD
        self._reconnecting = False

        self._stop_event = threading.Event()
        self._worker_thread: threading.Thread | None = None
        self._serial_handle: Any = None
        self._closed = False

    @property
    def is_connected(self) -> bool:
        with self._state_lock:
            return self._serial_handle is not None

    def status_payload(self, reason: str = "") -> dict[str, Any]:
        with self._state_lock:
            return {
                "type": "status",
                "connected": self._serial_handle is not None,
                "port": self._active_port,
                "baud": self._baud,
                "reconnecting": self._reconnecting,
                "reason": reason,
            }

    def ports_payload(self) -> dict[str, Any]:
        ports = list_available_ports(self._port_lister)
        return {
            "type": "ports",
            "ports": [p.to_dict() for p in ports],
            "auto_port": find_stm32_port(ports),
        }

    async def attach_client(self, ws: Any) -> None:
        self._clients.add(ws)
        await self._send_json(ws, self.ports_payload())
        await self._send_json(ws, self.status_payload())

    async def detach_client(self, ws: Any) -> None:
        self._clients.discard(ws)
        if not self._clients and self._desired_connected:
            await self.disconnect("All browser clients disconnected")

    async def _send_json(self, ws: Any, payload: dict[str, Any]) -> None:
        try:
            await ws.send(json.dumps(payload, separators=(",", ":")))
        except Exception:
            self._clients.discard(ws)

    async def _broadcast(self, payload: dict[str, Any]) -> None:
        if not self._clients:
            return
        msg = json.dumps(payload, separators=(",", ":"))
        dead: list[Any] = []
        for client in list(self._clients):
            try:
                await client.send(msg)
            except Exception:
                dead.append(client)
        for client in dead:
            self._clients.discard(client)

    def _schedule_broadcast(self, payload: dict[str, Any]) -> None:
        if self._closed or self.loop.is_closed():
            return
        try:
            self.loop.call_soon_threadsafe(
                lambda: asyncio.create_task(self._broadcast(payload))
            )
        except RuntimeError:
            pass

    def _resolve_target_port(self, requested_port: str) -> str | None:
        if requested_port and requested_port != "auto":
            return requested_port
        ports = list_available_ports(self._port_lister)
        return find_stm32_port(ports)

    def _clear_tx_queue(self) -> None:
        while True:
            try:
                self._tx_queue.get_nowait()
            except queue.Empty:
                break

    def _close_serial_locked(self, disable_telemetry: bool) -> None:
        handle = self._serial_handle
        self._serial_handle = None
        if handle is None:
            return
        if disable_telemetry:
            try:
                handle.write(b"sys.tele=0\n")
                flush_fn = getattr(handle, "flush", None)
                if callable(flush_fn):
                    flush_fn()
            except Exception:
                pass
        try:
            handle.close()
        except Exception:
            pass

    def _stop_worker(self, disable_telemetry: bool, reason: str) -> None:
        self._stop_event.set()
        worker = self._worker_thread
        if worker is not None and worker is not threading.current_thread():
            worker.join(timeout=1.5)
        self._worker_thread = None

        with self._state_lock:
            self._desired_connected = False
            self._reconnecting = False
            self._active_port = None
            self._close_serial_locked(disable_telemetry=disable_telemetry)
        self._clear_tx_queue()

    async def connect(self, port: str = "auto", baud: int = DEFAULT_BAUD) -> None:
        if self._desired_connected:
            await self.disconnect("Switching serial port")

        resolved = self._resolve_target_port(port)
        if not resolved:
            await self._broadcast(
                {
                    "type": "error",
                    "message": "STM32 device (VID 0x1209 / PID 0xFFB0) not found",
                }
            )
            await self._broadcast(self.status_payload("Device not found"))
            return

        try:
            baud_int = int(baud)
            if baud_int <= 0:
                raise ValueError("Invalid baudrate")
        except (TypeError, ValueError):
            await self._broadcast({"type": "error", "message": f"Invalid baudrate: {baud}"})
            return

        try:
            handle = await asyncio.to_thread(self._serial_factory, resolved, baud_int)
        except Exception as exc:
            await self._broadcast(
                {"type": "error", "message": f"Failed to open {resolved}: {exc}"}
            )
            await self._broadcast(self.status_payload(str(exc)))
            return

        self._clear_tx_queue()
        self._stop_event.clear()
        with self._state_lock:
            self._desired_connected = True
            self._requested_port = port or "auto"
            self._active_port = resolved
            self._baud = baud_int
            self._reconnecting = False
            self._serial_handle = handle

        self._worker_thread = threading.Thread(
            target=self._io_worker,
            name="stm32-serial-bridge",
            daemon=True,
        )
        self._worker_thread.start()
        await self._broadcast(self.status_payload("Connected"))

    async def disconnect(self, reason: str = "Disconnected") -> None:
        await asyncio.to_thread(self._stop_worker, True, reason)
        await self._broadcast(self.status_payload(reason))

    async def shutdown(self) -> None:
        self._closed = True
        await asyncio.to_thread(self._stop_worker, True, "Server shutdown")

    async def handle_message(self, ws: Any, raw_text: str) -> None:
        try:
            msg = json.loads(raw_text)
        except json.JSONDecodeError:
            await self._send_json(ws, {"type": "error", "message": "Invalid JSON frame"})
            return

        if not isinstance(msg, dict):
            await self._send_json(ws, {"type": "error", "message": "JSON payload must be object"})
            return

        msg_type = msg.get("type")
        if msg_type == "list_ports":
            await self._send_json(ws, self.ports_payload())
        elif msg_type == "connect":
            port = str(msg.get("port") or "auto")
            baud = msg.get("baud", DEFAULT_BAUD)
            await self.connect(port=port, baud=baud)
        elif msg_type == "disconnect":
            await self.disconnect("Disconnected by client")
        elif msg_type == "tx":
            line = msg.get("line")
            if not isinstance(line, str) or not line.strip():
                await self._send_json(ws, {"type": "error", "message": "Empty tx command"})
                return
            if not self.is_connected:
                await self._send_json(ws, {"type": "error", "message": "Serial port is not connected"})
                return
            clean = line.replace("\r", "").replace("\n", "")
            self._tx_queue.put((clean + "\n").encode("utf-8", errors="replace"))
        else:
            await self._send_json(ws, {"type": "error", "message": f"Unknown message type: {msg_type}"})

    def _io_worker(self) -> None:
        rx_buf = bytearray()
        while not self._stop_event.is_set():
            with self._state_lock:
                desired = self._desired_connected
                handle = self._serial_handle
                req_port = self._requested_port
                baud = self._baud

            if not desired:
                break

            if handle is None:
                with self._state_lock:
                    self._reconnecting = True
                target = self._resolve_target_port(req_port)
                if target:
                    try:
                        new_handle = self._serial_factory(target, baud)
                        with self._state_lock:
                            if not self._desired_connected or self._stop_event.is_set():
                                try:
                                    new_handle.close()
                                except Exception:
                                    pass
                                break
                            self._serial_handle = new_handle
                            self._active_port = target
                            self._reconnecting = False
                        rx_buf.clear()
                        self._schedule_broadcast(self.status_payload("Reconnected"))
                        continue
                    except Exception:
                        pass
                self._stop_event.wait(self._reconnect_interval_s)
                continue

            try:
                # Drain pending TX commands first without blocking.
                while True:
                    try:
                        chunk = self._tx_queue.get_nowait()
                    except queue.Empty:
                        break
                    handle.write(chunk)
                    flush_fn = getattr(handle, "flush", None)
                    if callable(flush_fn):
                        flush_fn()

                in_waiting = getattr(handle, "in_waiting", 0)
                to_read = max(1, min(512, int(in_waiting))) if in_waiting else 1
                data = handle.read(to_read)
                if data:
                    rx_buf.extend(data)
                    while True:
                        nl_idx = rx_buf.find(b"\n")
                        if nl_idx < 0:
                            break
                        raw_line = bytes(rx_buf[:nl_idx])
                        del rx_buf[: nl_idx + 1]
                        text_line = raw_line.rstrip(b"\r").decode("utf-8", errors="replace")
                        if text_line:
                            self._schedule_broadcast({"type": "rx", "line": text_line})
                    if len(rx_buf) > 4096:
                        rx_buf.clear()
            except Exception as exc:
                with self._state_lock:
                    self._close_serial_locked(disable_telemetry=False)
                    still_desired = self._desired_connected and not self._stop_event.is_set()
                    self._reconnecting = still_desired
                if still_desired:
                    self._schedule_broadcast(self.status_payload(f"Link lost: {exc}"))
                    self._stop_event.wait(self._reconnect_interval_s)
                else:
                    break


def _build_http_handler(ui_root: Path):
    """Return a websockets process_request hook serving static UI files."""

    async def process_request(connection: Any, request: Any) -> Any:
        path = urllib.parse.urlsplit(request.path).path
        if path == "/ws":
            return None

        method = getattr(connection, "method", None) or getattr(request, "method", "GET")
        if method not in ("GET", "HEAD"):
            return WsHttpResponse(
                http.HTTPStatus.METHOD_NOT_ALLOWED.value,
                "Method Not Allowed",
                Headers([("Content-Type", "text/plain; charset=utf-8")]),
                b"Method Not Allowed",
            )

        status, ctype, body = resolve_static_file(ui_root, request.path)
        headers = Headers(
            [
                ("Content-Type", ctype),
                ("Content-Length", str(len(body))),
                ("Cache-Control", "no-store"),
            ]
        )
        reason = http.HTTPStatus(status).phrase
        return WsHttpResponse(status, reason, headers, b"" if method == "HEAD" else body)

    return process_request


async def run_server(host: str, port: int, open_browser: bool = False) -> None:
    if serial is None or websockets is None or ws_serve is None:
        raise RuntimeError(
            "Missing dependencies. Install with: pip install -r ui/requirements.txt"
        )

    loop = asyncio.get_running_loop()
    bridge = SerialBridge(loop=loop)

    async def ws_handler(websocket: Any) -> None:
        await bridge.attach_client(websocket)
        try:
            async for message in websocket:
                if isinstance(message, bytes):
                    message = message.decode("utf-8", errors="replace")
                await bridge.handle_message(websocket, message)
        finally:
            await bridge.detach_client(websocket)

    url = f"http://{host}:{port}"
    async with ws_serve(
        ws_handler,
        host,
        port,
        process_request=_build_http_handler(UI_ROOT),
    ):
        print(f"[DIY-FFB UI] Serving Configurator at {url} (WebSocket: ws://{host}:{port}/ws)")
        print("[DIY-FFB UI] Press Ctrl+C to stop.")
        if open_browser:
            try:
                webbrowser.open(url)
            except Exception:
                pass
        try:
            await asyncio.Future()
        except asyncio.CancelledError:
            pass
        finally:
            await bridge.shutdown()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Universal HTTP + WebSocket-Serial bridge for DIY FFB Wheel Configurator"
    )
    parser.add_argument("--host", default=DEFAULT_HOST, help="Bind address (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help="HTTP/WS port (default: 8765)")
    parser.add_argument("--open", action="store_true", help="Open the configurator URL in default browser")
    args = parser.parse_args(argv)

    if serial is None or websockets is None:
        print(
            "ERROR: Missing required Python packages (pyserial, websockets).\n"
            "Install them via:\n"
            "  python3 -m pip install -r ui/requirements.txt",
            file=sys.stderr,
        )
        return 1

    try:
        asyncio.run(run_server(args.host, args.port, open_browser=args.open))
    except KeyboardInterrupt:
        print("\n[DIY-FFB UI] Stopped.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
