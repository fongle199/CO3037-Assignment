import csv
import json
import os
import time
from collections import deque
from datetime import datetime

import numpy as np
import paho.mqtt.client as mqtt
import serial
from sklearn.ensemble import IsolationForest

import config


class AnomalyDetector:
    """Local AI anomaly detector (T09) using IsolationForest on a sliding window."""

    def __init__(self, window_size: int = 200, min_samples: int = 30):
        self.window = deque(maxlen=window_size)
        self.min_samples = min_samples
        self.model = IsolationForest(contamination=0.05, random_state=42)
        self.is_fitted = False
        self.samples_since_fit = 0

    def evaluate(self, temp: float, hum: float, dist: float, light: int):
        sample = [float(temp), float(hum), float(dist), float(light)]
        self.window.append(sample)
        self.samples_since_fit += 1

        if len(self.window) < self.min_samples:
            return False, f"warming_up ({len(self.window)}/{self.min_samples})"

        if not self.is_fitted or self.samples_since_fit >= 20:
            X = np.array(self.window)
            self.model.fit(X)
            self.is_fitted = True
            self.samples_since_fit = 0

        pred = self.model.predict([sample])[0]
        if pred == -1:
            X = np.array(self.window)
            means = X.mean(axis=0)
            stds = np.maximum(X.std(axis=0), 1e-3)
            z_scores = np.abs((np.array(sample) - means) / stds)
            names = ["temp", "hum", "dist", "light"]
            top_idx = int(np.argmax(z_scores))
            return True, f"anomaly_{names[top_idx]} (z={z_scores[top_idx]:.1f})"

        return False, "normal"


def append_event(event_type: str, detail: str):
    file_exists = os.path.exists(config.EVENTS_LOG_FILE)
    with open(config.EVENTS_LOG_FILE, "a", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        if not file_exists:
            writer.writerow(["timestamp", "event_type", "detail"])
        writer.writerow([datetime.now().strftime("%Y-%m-%d %H:%M:%S"), event_type, detail])


def rpc_to_serial_cmd(data: dict) -> dict | None:
    """Convert ThingsBoard Gateway RPC payload to YoloUNO Serial JSON command."""
    if not isinstance(data, dict):
        return None
    if "cmd" in data:
        return data

    method = data.get("method", "")
    params = data.get("params")

    if isinstance(params, dict) and "cmd" in params:
        return params
    if method == "setSecurityMode":
        return {"cmd": "SET_MODE", "val": "SECURITY" if params else "NORMAL"}
    if method == "setGate":
        return {"cmd": "GATE", "val": "OPEN" if params else "CLOSE"}
    if method == "setUsb":
        return {"cmd": "USB", "val": 1 if params else 0}
    if method == "setFan":
        return {"cmd": "FAN", "val": int(params) if params is not None else 0}
    if method == "setRelay":
        return {"cmd": "RELAY", "val": 1 if params else 0}
    if method == "autoReset":
        return {"cmd": "AUTO_RESET"}
    return None


class SmartHomeGateway:
    def __init__(self):
        self.ser = None
        self.mqtt_connected = False
        self.detector = AnomalyDetector()
        self.history = deque(maxlen=120)
        self.last_gate = None
        self.last_alarm = 0
        self.last_anomaly = False
        self.last_mqtt_pub = 0.0

        self.mqtt = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
        if config.GATEWAY_TOKEN and config.GATEWAY_TOKEN != "YOUR_GATEWAY_ACCESS_TOKEN":
            self.mqtt.username_pw_set(config.GATEWAY_TOKEN)
        self.mqtt.on_connect = self._on_mqtt_connect
        self.mqtt.on_disconnect = self._on_mqtt_disconnect
        self.mqtt.on_message = self._on_mqtt_message

    def _on_mqtt_connect(self, client, userdata, flags, reason_code, properties=None):
        if reason_code == 0:
            self.mqtt_connected = True
            print(f"[MQTT] Connected to {config.COREIOT_HOST}:{config.COREIOT_PORT}")
            client.publish("v1/gateway/connect", json.dumps({"device": config.DEVICE_NAME}))
            client.subscribe("v1/gateway/rpc")
        else:
            print(f"[MQTT] Connection failed: {reason_code}")

    def _on_mqtt_disconnect(self, client, userdata, flags, reason_code, properties=None):
        self.mqtt_connected = False
        print(f"[MQTT] Disconnected ({reason_code})")

    def _on_mqtt_message(self, client, userdata, msg):
        try:
            payload = json.loads(msg.payload.decode("utf-8"))
            if payload.get("device") != config.DEVICE_NAME:
                return
            cmd_obj = rpc_to_serial_cmd(payload.get("data", {}))
            if cmd_obj:
                self._send_serial_cmd(cmd_obj)
                append_event("RPC_CMD", json.dumps(cmd_obj))
        except Exception as exc:
            print(f"[MQTT] RPC parse error: {exc}")

    def _send_serial_cmd(self, cmd_obj: dict):
        if self.ser and self.ser.is_open:
            line = json.dumps(cmd_obj) + "\n"
            self.ser.write(line.encode("utf-8"))
            self.ser.flush()
            print(f"[SERIAL TX] {line.strip()}")

    def _poll_cmd_queue(self):
        if not os.path.exists(config.CMD_QUEUE_FILE):
            return
        try:
            with open(config.CMD_QUEUE_FILE, "r", encoding="utf-8") as f:
                raw = json.load(f)
            os.remove(config.CMD_QUEUE_FILE)
            cmds = raw if isinstance(raw, list) else [raw]
            for c in cmds:
                if isinstance(c, dict):
                    self._send_serial_cmd(c)
        except Exception as exc:
            print(f"[QUEUE] Error reading cmd_queue.json: {exc}")

    def _write_latest_state(self, telemetry: dict):
        payload = {
            "updated_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
            "mqtt_connected": self.mqtt_connected,
            "telemetry": telemetry,
            "history": list(self.history),
        }
        tmp_path = config.LATEST_STATE_FILE + ".tmp"
        with open(tmp_path, "w", encoding="utf-8") as f:
            json.dump(payload, f, ensure_ascii=False)
        for _ in range(5):
            try:
                os.replace(tmp_path, config.LATEST_STATE_FILE)
                return
            except PermissionError:
                time.sleep(0.02)
        try:
            with open(config.LATEST_STATE_FILE, "w", encoding="utf-8") as f:
                json.dump(payload, f, ensure_ascii=False)
        except PermissionError:
            pass

    def _connect_serial(self):
        while self.ser is None or not self.ser.is_open:
            try:
                self.ser = serial.Serial(config.SERIAL_PORT, config.BAUD_RATE, timeout=0.5)
                print(f"[SERIAL] Connected to {config.SERIAL_PORT} @ {config.BAUD_RATE}")
            except serial.SerialException as exc:
                msg = str(exc)
                if "Access is denied" in msg or "PermissionError" in msg:
                    print(f"[SERIAL] {config.SERIAL_PORT} dang bi chiem boi chuong trinh khac (hay tat PlatformIO Serial Monitor!). Thu lai sau 3s...")
                else:
                    print(f"[SERIAL] Waiting for {config.SERIAL_PORT} ({exc}). Retry in 3s...")
                time.sleep(3)

    def run(self):
        if config.GATEWAY_TOKEN and config.GATEWAY_TOKEN != "YOUR_GATEWAY_ACCESS_TOKEN":
            try:
                self.mqtt.connect(config.COREIOT_HOST, config.COREIOT_PORT, keepalive=60)
                self.mqtt.loop_start()
            except Exception as exc:
                print(f"[MQTT] Could not connect: {exc}")
        else:
            print("[MQTT] GATEWAY_TOKEN not set; running in Local Gateway mode only.")

        self._connect_serial()

        while True:
            try:
                self._poll_cmd_queue()

                if not self.ser or not self.ser.is_open:
                    self._connect_serial()

                raw_line = self.ser.readline().decode("utf-8", errors="ignore").strip()
                if not raw_line:
                    continue
                if not raw_line.startswith("{"):
                    continue

                data = json.loads(raw_line)
                ai_anomaly, ai_reason = self.detector.evaluate(
                    data.get("temp", 0.0),
                    data.get("hum", 0.0),
                    data.get("dist", 400.0),
                    data.get("light", 0),
                )
                data["ai_anomaly"] = ai_anomaly
                data["ai_reason"] = ai_reason

                now_str = datetime.now().strftime("%H:%M:%S")
                self.history.append({
                    "time": now_str,
                    "temp": data.get("temp", 0.0),
                    "hum": data.get("hum", 0.0),
                    "dist": data.get("dist", 0.0),
                })

                # Event logging (N06)
                gate = data.get("gate")
                alarm = int(data.get("alarm", 0))
                important_change = False

                if self.last_gate is not None and gate != self.last_gate:
                    append_event("GATE_CHANGE", f"{self.last_gate} -> {gate}")
                    important_change = True
                self.last_gate = gate

                if alarm > 0 and alarm != self.last_alarm:
                    append_event("ALARM", f"Alarm level {alarm} (mode={data.get('mode')})")
                    important_change = True
                self.last_alarm = alarm

                if ai_anomaly and not self.last_anomaly:
                    append_event("AI_ANOMALY", ai_reason)
                    important_change = True
                self.last_anomaly = ai_anomaly

                self._write_latest_state(data)

                # Publish to CoreIoT Gateway API (T15)
                now = time.time()
                if self.mqtt_connected and (important_change or (now - self.last_mqtt_pub >= 2.0)):
                    self.last_mqtt_pub = now
                    gw_payload = {config.DEVICE_NAME: [data]}
                    self.mqtt.publish("v1/gateway/telemetry", json.dumps(gw_payload))

            except serial.SerialException as exc:
                print(f"[SERIAL] Connection lost ({exc}). Reconnecting...")
                if self.ser:
                    try:
                        self.ser.close()
                    except Exception:
                        pass
                self.ser = None
                time.sleep(3)
            except json.JSONDecodeError:
                continue
            except KeyboardInterrupt:
                print("\n[GATEWAY] Stopping...")
                break


if __name__ == "__main__":
    SmartHomeGateway().run()
