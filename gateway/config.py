"""Configuration for SmartHome 3 Zones Laptop IoT Gateway."""

import os

# Serial communication with YoloUNO (ESP32-S3)
SERIAL_PORT = os.getenv("IOT_SERIAL_PORT", "COM7")
SERIAL_BAUDRATE = int(os.getenv("IOT_SERIAL_BAUDRATE", "115200"))
SERIAL_TIMEOUT_SEC = 1.0

# CoreIOT Cloud MQTT (ThingsBoard-compatible)
COREIOT_HOST = os.getenv("COREIOT_HOST", "app.coreiot.io")
COREIOT_PORT = int(os.getenv("COREIOT_PORT", "1883"))
COREIOT_ACCESS_TOKEN = os.getenv("COREIOT_ACCESS_TOKEN", "ACCESS_TOKEN")

MQTT_TOPIC_TELEMETRY = "v1/devices/me/telemetry"
MQTT_TOPIC_RPC_SUB = "v1/devices/me/rpc/request/+"
MQTT_TOPIC_RPC_RESP_PREFIX = "v1/devices/me/rpc/response/"

# Google Gemini API (LLM Assistant - N01)
GEMINI_API_KEY = os.getenv("GEMINI_API_KEY", "API_KEY")
GEMINI_MODEL = os.getenv("GEMINI_MODEL", "gemini-2.5-flash")

# AI Anomaly Detection (T09)
AI_WINDOW_SIZE = 30
AI_MIN_SAMPLES_FOR_IF = 15
AI_CONTAMINATION = 0.08
AI_ZSCORE_THRESH = 3.0
