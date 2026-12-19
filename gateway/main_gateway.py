"""Laptop IoT Gateway (T08) for SmartHome 3 Zones.

Bridges YoloUNO ESP32-S3 (Serial JSON 115200 baud) <-> AI Detector <-> CoreIOT MQTT.
Supports --mock mode for testing without physical hardware.
"""

import argparse
import json
import random
import threading
import time
from typing import Any, Callable, Dict, Optional

try:
    import serial
    HAS_SERIAL = True
except ImportError:
    HAS_SERIAL = False

try:
    import paho.mqtt.client as mqtt
    HAS_MQTT = True
except ImportError:
    HAS_MQTT = False

from ai_detector import AnomalyDetector
from config import (
    COREIOT_ACCESS_TOKEN,
    COREIOT_HOST,
    COREIOT_PORT,
    MQTT_TOPIC_RPC_RESP_PREFIX,
    MQTT_TOPIC_RPC_SUB,
    MQTT_TOPIC_TELEMETRY,
    SERIAL_BAUDRATE,
    SERIAL_PORT,
    SERIAL_TIMEOUT_SEC,
)


def translate_rpc_to_command(method: str, params: Any) -> Optional[Dict[str, Any]]:
    """Translate CoreIOT RPC method + params into YoloUNO Serial JSON command."""
    m = method.strip()
    if m == "setSecurityMode":
        if isinstance(params, str):
            p = params.strip().upper()
            val = "NORMAL" if p in ("NORMAL", "DISARMED", "OFF", "FALSE", "0") else "SECURITY"
        else:
            val = "SECURITY" if bool(params) else "NORMAL"
        return {"cmd": "SET_MODE", "val": val}
    if m == "setGate":
        if isinstance(params, bool):
            return {"cmd": "GATE", "val": "OPEN" if params else "CLOSE"}
        p = str(params).strip().upper()
        if p in ("OPEN", "UNLOCK", "UNLOCKED", "TRUE", "1"):
            return {"cmd": "GATE", "val": "OPEN"}
        return {"cmd": "GATE", "val": "CLOSE"}
    if m == "setGateLock":
        # Door-lock widget semantics: True = Lock (CLOSE), False = Unlock (OPEN)
        return {"cmd": "GATE", "val": "CLOSE" if bool(params) else "OPEN"}
    if m == "setUsbLight":
        return {"cmd": "USB", "val": 1 if bool(params) else 0}
    if m == "changeLedColor":
        return {"cmd": "LED_COLOR"}
    if m == "setFanSpeed":
        if isinstance(params, bool):
            spd = 150 if params else 0
        else:
            raw = int(params)
            level_map = {0: 0, 1: 100, 2: 180, 3: 255}
            spd = level_map[raw] if raw in level_map else max(0, min(255, raw))
        return {"cmd": "FAN", "val": spd}
    if m == "setRelay":
        return {"cmd": "RELAY", "val": 1 if bool(params) else 0}
    if m == "autoReset":
        return {"cmd": "AUTO_RESET"}
    if m == "setThresholds" and isinstance(params, dict):
        cmd = {"cmd": "THRESH"}
        for k in ("temp_high", "temp_low", "temp_danger", "light_dark"):
            if k in params:
                cmd[k] = params[k]
        return cmd
    if m == "rawCmd" and isinstance(params, dict) and "cmd" in params:
        return params
    return None


class IoTGateway:
    """Manages Serial/Mock ingestion, AI analysis, and CoreIOT MQTT communication."""

    def __init__(
        self,
        port: str = SERIAL_PORT,
baudrate: int = SERIAL_BAUDRATE,
        mock: bool = False,
        on_telemetry: Optional[Callable[[Dict[str, Any]], None]] = None,
        on_log: Optional[Callable[[str], None]] = None,
    ) -> None:
        self.port = port
        self.baudrate = baudrate
        self.mock = mock
        self.on_telemetry = on_telemetry
        self.on_log = on_log

        self.detector = AnomalyDetector()
        self.running = False
        self._thread: Optional[threading.Thread] = None
        self._serial_lock = threading.Lock()
        self._ser = None
        self._mqtt_client = None
        self.mqtt_connected = False
        self.latest_telemetry: Dict[str, Any] = {}

        # Internal state for --mock simulation
        self._mock_state: Dict[str, Any] = {
            "mode": "NORMAL",
            "gate": "CLOSED",
            "dist": 85.0,
            "pir": 0,
            "light": 1850,
            "usb": 0,
            "temp": 28.4,
            "hum": 62.0,
            "fan": 0,
            "relay": 0,
            "alarm": 0,
        }

    def _log(self, msg: str) -> None:
        ts = time.strftime("%H:%M:%S")
        line = f"[{ts}] {msg}"
        if self.on_log:
            self.on_log(line)
        else:
            print(line)

    def _setup_mqtt(self) -> None:
        if not HAS_MQTT:
            self._log("WARNING: paho-mqtt chưa được cài đặt, bỏ qua kết nối CoreIOT.")
            return
        if not COREIOT_ACCESS_TOKEN or COREIOT_ACCESS_TOKEN == "YOUR_COREIOT_ACCESS_TOKEN":
            self._log("INFO: Chưa cấu hình COREIOT_ACCESS_TOKEN, chạy ở chế độ Local.")
            return

        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
        client.username_pw_set(COREIOT_ACCESS_TOKEN)

        def on_connect(cli, _userdata, _flags, reason_code, _properties=None):
            if reason_code == 0:
                self.mqtt_connected = True
                cli.subscribe(MQTT_TOPIC_RPC_SUB)
                self._log(f"MQTT: Đã kết nối CoreIOT ({COREIOT_HOST}:{COREIOT_PORT})")
            else:
                self.mqtt_connected = False
                self._log(f"MQTT: Kết nối thất bại (code={reason_code})")

        def on_disconnect(_cli, _userdata, _flags, reason_code, _properties=None):
            self.mqtt_connected = False
            self._log(f"MQTT: Mất kết nối CoreIOT (code={reason_code})")

        def on_message(cli, _userdata, msg):
            try:
                req_id = msg.topic.split("/")[-1]
                payload = json.loads(msg.payload.decode("utf-8"))
                method = payload.get("method", "")
                params = payload.get("params")
                self._log(f"RPC <- CoreIOT: {method}({params})")
                cmd = translate_rpc_to_command(method, params)
                if cmd:
                    self.send_command(cmd)
                    cli.publish(f"{MQTT_TOPIC_RPC_RESP_PREFIX}{req_id}", json.dumps({"ok": True}))
                else:
                    cli.publish(f"{MQTT_TOPIC_RPC_RESP_PREFIX}{req_id}", json.dumps({"ok": False, "error": "unknown_method"}))
            except Exception as exc:
                self._log(f"RPC Error: {exc}")

        client.on_connect = on_connect
        client.on_disconnect = on_disconnect
        client.on_message = on_message
        try:
            client.connect_async(COREIOT_HOST, COREIOT_PORT, keepalive=60)
            client.loop_start()
            self._mqtt_client = client
        except Exception as exc:
            self._log(f"MQTT Init Error: {exc}")

    def send_command(self, cmd: Dict[str, Any]) -> bool:
        """Send a JSON command down to YoloUNO over Serial (or update mock state)."""
        raw = json.dumps(cmd, separators=(",", ":"))
        if self.mock:
            self._apply_mock_command(cmd)
            self._log(f"TX [MOCK] -> YoloUNO: {raw}")
            return True

        with self._serial_lock:
            if self._ser is not None and self._ser.is_open:
                self._ser.write((raw + "\n").encode("utf-8"))
                self._ser.flush()
                self._log(f"TX -> YoloUNO: {raw}")
                return True

        self._log(f"TX Failed (Serial chưa sẵn sàng): {raw}")
        return False

    def _apply_mock_command(self, cmd: Dict[str, Any]) -> None:
        c = cmd.get("cmd")
        val = cmd.get("val")
        if c == "SET_MODE":
            self._mock_state["mode"] = str(val).upper()
            self._mock_state["alarm"] = 0
            if self._mock_state["mode"] == "SECURITY":
                self._mock_state["gate"] = "CLOSED"
                self._mock_state["usb"] = 0
                self._mock_state["fan"] = 0
                self._mock_state["relay"] = 0
        elif c == "GATE":
            self._mock_state["gate"] = "OPEN_HOLD" if str(val).upper() == "OPEN" else "CLOSED"
        elif c == "USB":
            self._mock_state["usb"] = 1 if int(val) else 0
        elif c == "FAN":
            self._mock_state["fan"] = max(0, min(255, int(val)))
        elif c == "RELAY":
            self._mock_state["relay"] = 1 if int(val) else 0
        elif c == "AUTO_RESET":
            self._mock_state["alarm"] = 0

    def _generate_mock_packet(self) -> Dict[str, Any]:
        self._mock_state["temp"] = round(max(22.0, min(37.0, self._mock_state["temp"] + random.uniform(-0.25, 0.25))), 1)
        self._mock_state["hum"] = round(max(40.0, min(85.0, self._mock_state["hum"] + random.uniform(-0.5, 0.5))), 1)
        self._mock_state["dist"] = round(max(5.0, min(200.0, self._mock_state["dist"] + random.uniform(-3.0, 3.0))), 1)
        self._mock_state["light"] = int(max(300, min(4000, self._mock_state["light"] + random.randint(-40, 40))))
        if random.random() < 0.08:
            self._mock_state["pir"] = 1 - self._mock_state["pir"]
        return dict(self._mock_state)

    def _handle_packet(self, packet: Dict[str, Any]) -> None:
        ai_res = self.detector.analyze(packet)
        fan_pwm = int(packet.get("fan", 0))
        if fan_pwm <= 0:
            fan_level = 0
        elif fan_pwm <= 120:
            fan_level = 1
        elif fan_pwm <= 200:
            fan_level = 2
        else:
            fan_level = 3

        enriched = {
            **packet,
            **ai_res,
            "gate_locked": str(packet.get("gate", "CLOSED")).upper() == "CLOSED",
            "fan_level": fan_level,
            "security_state": "away" if str(packet.get("mode", "NORMAL")).upper() == "SECURITY" else "disarmed",
        }
        self.latest_telemetry = enriched

        if self._mqtt_client is not None and self.mqtt_connected:
            self._mqtt_client.publish(MQTT_TOPIC_TELEMETRY, json.dumps(enriched))

        if self.on_telemetry:
            self.on_telemetry(enriched)
        else:
            self._log(f"RX <- {json.dumps(enriched)}")

    def _run_loop(self) -> None:
        self._setup_mqtt()

        if not self.mock:
            if not HAS_SERIAL:
                self._log("ERROR: pyserial chưa được cài đặt. Hãy chạy với --mock hoặc pip install pyserial.")
                self.running = False
                return
            try:
                self._ser = serial.Serial(self.port, self.baudrate, timeout=SERIAL_TIMEOUT_SEC)
                self._log(f"Serial: Đã mở cổng {self.port} @ {self.baudrate} baud")
            except Exception as exc:
                self._log(f"Serial Error: Không thể mở {self.port}: {exc}")
                self.running = False
                return
        else:
            self._log("Gateway đang chạy ở chế độ --mock (giả lập dữ liệu YoloUNO)")

        while self.running:
            if self.mock:
                pkt = self._generate_mock_packet()
                self._handle_packet(pkt)
                time.sleep(0.5)
            else:
                try:
                    raw_line = self._ser.readline().decode("utf-8", errors="ignore").strip()
                    if raw_line.startswith("{") and raw_line.endswith("}"):
                        pkt = json.loads(raw_line)
                        self._handle_packet(pkt)
                except json.JSONDecodeError:
                    self._log(f"Serial: Dữ liệu JSON không hợp lệ: {raw_line}")
                except Exception as exc:
                    self._log(f"Serial Read Error: {exc}")
                    time.sleep(0.5)

        if self._ser is not None and self._ser.is_open:
            self._ser.close()
        if self._mqtt_client is not None:
            self._mqtt_client.loop_stop()
            self._mqtt_client.disconnect()

    def start(self, blocking: bool = False) -> None:
        if self.running:
            return
        self.running = True
        if blocking:
            self._run_loop()
        else:
            self._thread = threading.Thread(target=self._run_loop, daemon=True)
            self._thread.start()

    def stop(self) -> None:
        self.running = False
        if self._thread is not None and self._thread.is_alive():
            self._thread.join(timeout=2.0)


def main() -> None:
    parser = argparse.ArgumentParser(description="SmartHome 3 Zones Laptop IoT Gateway")
    parser.add_argument("--port", default=SERIAL_PORT, help="Serial COM port (e.g., COM5 or /dev/ttyACM0)")
    parser.add_argument("--baud", type=int, default=SERIAL_BAUDRATE, help="Serial baudrate (default: 115200)")
    parser.add_argument("--mock", action="store_true", help="Run in mock mode without YoloUNO hardware")
    args = parser.parse_args()

    gw = IoTGateway(port=args.port, baudrate=args.baud, mock=args.mock)
    try:
        gw.start(blocking=True)
    except KeyboardInterrupt:
        print("\nĐang dừng IoT Gateway...")
        gw.stop()


if __name__ == "__main__":
    main()