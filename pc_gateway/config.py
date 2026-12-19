import os

BASE_DIR = os.path.dirname(os.path.abspath(__file__))

SERIAL_PORT = os.getenv("SERIAL_PORT", "COM7")  # Đổi thành cổng COM thực tế của YoloUNO
BAUD_RATE = int(os.getenv("BAUD_RATE", "115200"))

COREIOT_HOST = os.getenv("COREIOT_HOST", "app.coreiot.io")
COREIOT_PORT = int(os.getenv("COREIOT_PORT", "1883"))
GATEWAY_TOKEN = os.getenv("GATEWAY_TOKEN", "ACCESS_TOKEN")
DEVICE_NAME = os.getenv("DEVICE_NAME", "YoloUNO_SmartHome")

LATEST_STATE_FILE = os.path.join(BASE_DIR, "latest_state.json")
CMD_QUEUE_FILE = os.path.join(BASE_DIR, "cmd_queue.json")
EVENTS_LOG_FILE = os.path.join(BASE_DIR, "events.csv")
