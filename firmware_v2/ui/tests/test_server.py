import asyncio
from dataclasses import dataclass
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest

UI_DIR = Path(__file__).resolve().parents[1]
if str(UI_DIR) not in sys.path:
    sys.path.insert(0, str(UI_DIR))

import server  # noqa: E402


@dataclass
class FakePortMeta:
    device: str
    description: str
    vid: int | None
    pid: int | None


class FakeSerial:
    """In-memory non-blocking serial port mock for testing SerialBridge."""

    def __init__(self, port: str, baud: int) -> None:
        self.port = port
        self.baud = baud
        self.closed = False
        self.tx_log: list[bytes] = []
        self._rx_lock = threading.Lock()
        self._rx_buf = bytearray()
        self.fail_on_read = False

    def feed_rx(self, data: bytes) -> None:
        with self._rx_lock:
            self._rx_buf.extend(data)

    @property
    def in_waiting(self) -> int:
        with self._rx_lock:
            return len(self._rx_buf)

    def write(self, data: bytes) -> int:
        if self.closed:
            raise RuntimeError("Serial port is closed")
        self.tx_log.append(bytes(data))
        return len(data)

    def flush(self) -> None:
        return None

    def read(self, size: int = 1) -> bytes:
        if self.closed:
            raise RuntimeError("Serial port closed")
        if self.fail_on_read:
            raise OSError("Simulated USB unplug")
        with self._rx_lock:
            if not self._rx_buf:
                pass
            else:
                n = min(size, len(self._rx_buf))
                out = bytes(self._rx_buf[:n])
                del self._rx_buf[:n]
                return out
        threading.Event().wait(0.01)
        return b""

    def close(self) -> None:
        self.closed = True


class FakeWebSocket:
    def __init__(self) -> None:
        self.sent: list[dict] = []

    async def send(self, payload: str) -> None:
        self.sent.append(json.loads(payload))


class TestPortDiscoveryAndStaticFiles(unittest.TestCase):
    def test_find_stm32_port_prioritizes_vid_pid(self) -> None:
        raw = [
            FakePortMeta("/dev/ttyUSB0", "USB-UART", 0x1A86, 0x7523),
            FakePortMeta("/dev/ttyACM0", "DIY FFB Wheel", server.STM32_VID, server.STM32_PID),
            FakePortMeta("COM3", "Bluetooth", None, None),
        ]
        ports = server.list_available_ports(lambda: raw)
        self.assertEqual(len(ports), 3)
        self.assertTrue(ports[0].is_stm32)
        self.assertEqual(ports[0].device, "/dev/ttyACM0")
        self.assertEqual(server.find_stm32_port(ports), "/dev/ttyACM0")

    def test_resolve_static_file_serves_allowed_and_blocks_traversal(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "index.html").write_text("<h1>FFB</h1>", encoding="utf-8")
            (root / "style.css").write_text("body{}", encoding="utf-8")
            (root / "js").mkdir()
            (root / "js" / "app.js").write_text("console.log(1);", encoding="utf-8")
            (root / "server.py").write_text("secret", encoding="utf-8")
            (root / "tests").mkdir()
            (root / "tests" / "test_server.py").write_text("secret", encoding="utf-8")

            code, ctype, body = server.resolve_static_file(root, "/")
            self.assertEqual(code, 200)
            self.assertIn("text/html", ctype)
            self.assertEqual(body, b"<h1>FFB</h1>")

            code, ctype, _ = server.resolve_static_file(root, "/js/app.js?v=1")
            self.assertEqual(code, 200)
            self.assertIn("javascript", ctype)

            for blocked in ("/../etc/passwd", "/server.py", "/tests/test_server.py", "/.git/config"):
                code, _, _ = server.resolve_static_file(root, blocked)
                self.assertEqual(code, 403, f"Expected 403 for {blocked}")

            code, _, _ = server.resolve_static_file(root, "/js/missing.js")
            self.assertEqual(code, 404)


class TestSerialBridge(unittest.IsolatedAsyncioTestCase):
    async def test_connect_tx_rx_and_disconnect_stops_telemetry(self) -> None:
        loop = asyncio.get_running_loop()
        created_ports: list[FakeSerial] = []

        def fake_factory(port: str, baud: int) -> FakeSerial:
            dev = FakeSerial(port, baud)
            created_ports.append(dev)
            return dev

        fake_ports = [
            FakePortMeta("/dev/ttyACM0", "STM32 Virtual ComPort", server.STM32_VID, server.STM32_PID),
        ]
        bridge = server.SerialBridge(
            loop=loop,
            serial_factory=fake_factory,
            port_lister=lambda: fake_ports,
            reconnect_interval_s=0.05,
        )
        ws = FakeWebSocket()
        await bridge.attach_client(ws)

        self.assertEqual(ws.sent[0]["type"], "ports")
        self.assertEqual(ws.sent[0]["auto_port"], "/dev/ttyACM0")
        self.assertEqual(ws.sent[1]["type"], "status")
        self.assertFalse(ws.sent[1]["connected"])

        await bridge.handle_message(ws, json.dumps({"type": "connect", "port": "auto"}))
        self.assertTrue(bridge.is_connected)
        self.assertEqual(len(created_ports), 1)
        dev = created_ports[0]
        self.assertEqual(dev.port, "/dev/ttyACM0")
        self.assertEqual(dev.baud, 115200)

        # Bidirectional TX -> serial
        await bridge.handle_message(ws, json.dumps({"type": "tx", "line": "axis.range=900"}))
        for _ in range(30):
            if dev.tx_log:
                break
            await asyncio.sleep(0.01)
        self.assertEqual(dev.tx_log, [b"axis.range=900\n"])

        # Partial chunks + CRLF RX -> WS
        dev.feed_rx(b"[axis.range=900|")
        await asyncio.sleep(0.02)
        dev.feed_rx(b"900]\r\n#T,3,12.50,0.0,0.000,24.1,0,0,0,0,0,0,0\n")
        for _ in range(40):
            rx_lines = [m["line"] for m in ws.sent if m.get("type") == "rx"]
            if len(rx_lines) >= 2:
                break
            await asyncio.sleep(0.01)

        rx_lines = [m["line"] for m in ws.sent if m.get("type") == "rx"]
        self.assertIn("[axis.range=900|900]", rx_lines)
        self.assertIn("#T,3,12.50,0.0,0.000,24.1,0,0,0,0,0,0,0", rx_lines)

        # Disconnect must emit sys.tele=0\n before closing serial port
        await bridge.handle_message(ws, json.dumps({"type": "disconnect"}))
        self.assertFalse(bridge.is_connected)
        self.assertTrue(dev.closed)
        self.assertEqual(dev.tx_log[-1], b"sys.tele=0\n")
        await bridge.shutdown()

    async def test_detach_last_client_disables_telemetry_and_closes_port(self) -> None:
        loop = asyncio.get_running_loop()
        created: list[FakeSerial] = []
        bridge = server.SerialBridge(
            loop=loop,
            serial_factory=lambda p, b: created.append(FakeSerial(p, b)) or created[-1],
            port_lister=lambda: [FakePortMeta("COM7", "STM32", server.STM32_VID, server.STM32_PID)],
            reconnect_interval_s=0.05,
        )
        ws = FakeWebSocket()
        await bridge.attach_client(ws)
        await bridge.handle_message(ws, json.dumps({"type": "connect", "port": "auto"}))
        self.assertTrue(bridge.is_connected)

        await bridge.detach_client(ws)
        self.assertFalse(bridge.is_connected)
        self.assertTrue(created[0].closed)
        self.assertEqual(created[0].tx_log[-1], b"sys.tele=0\n")
        await bridge.shutdown()

    async def test_auto_reconnect_on_serial_link_loss(self) -> None:
        loop = asyncio.get_running_loop()
        created: list[FakeSerial] = []

        def factory(p: str, b: int) -> FakeSerial:
            dev = FakeSerial(p, b)
            created.append(dev)
            return dev

        bridge = server.SerialBridge(
            loop=loop,
            serial_factory=factory,
            port_lister=lambda: [FakePortMeta("/dev/ttyACM1", "STM32", server.STM32_VID, server.STM32_PID)],
            reconnect_interval_s=0.05,
        )
        ws = FakeWebSocket()
        await bridge.attach_client(ws)
        await bridge.handle_message(ws, json.dumps({"type": "connect", "port": "auto"}))
        self.assertEqual(len(created), 1)

        # Simulate USB cable glitch causing read error
        created[0].fail_on_read = True
        for _ in range(40):
            if len(created) >= 2 and bridge.is_connected:
                break
            await asyncio.sleep(0.02)

        self.assertGreaterEqual(len(created), 2)
        self.assertTrue(bridge.is_connected)
        statuses = [m for m in ws.sent if m.get("type") == "status"]
        self.assertTrue(any(s.get("reconnecting") for s in statuses))
        self.assertTrue(statuses[-1].get("connected"))
        await bridge.shutdown()


if __name__ == "__main__":
    unittest.main()
