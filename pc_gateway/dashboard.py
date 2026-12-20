import json
import os
import time

import pandas as pd
import streamlit as st

import config

st.set_page_config(
    page_title="SmartHome 3 Zones - PC Gateway",
    page_icon="🏠",
    layout="wide",
)


def send_command(cmd_obj: dict):
    queue = []
    if os.path.exists(config.CMD_QUEUE_FILE):
        try:
            with open(config.CMD_QUEUE_FILE, "r", encoding="utf-8") as f:
                existing = json.load(f)
                queue = existing if isinstance(existing, list) else [existing]
        except Exception:
            queue = []
    queue.append(cmd_obj)
    with open(config.CMD_QUEUE_FILE, "w", encoding="utf-8") as f:
        json.dump(queue, f)


st.title("🏠 SmartHome 3 Zones — IoT Gateway Dashboard")

with st.sidebar:
    st.header("Cấu hình & Kết nối")
    st.text(f"Serial: {config.SERIAL_PORT} @ {config.BAUD_RATE}")
    st.text(f"CoreIoT: {config.COREIOT_HOST}")
    auto_refresh = st.checkbox("Tự động làm mới (2s)", value=True)
    if st.button("🔄 Làm mới ngay"):
        st.rerun()

if not os.path.exists(config.LATEST_STATE_FILE):
    st.warning("Chưa nhận được dữ liệu từ `gateway.py`. Hãy chạy `python pc_gateway/gateway.py` trước.")
else:
    state = None
    for _ in range(3):
        try:
            with open(config.LATEST_STATE_FILE, "r", encoding="utf-8") as f:
                state = json.load(f)
            break
        except (PermissionError, json.JSONDecodeError):
            time.sleep(0.02)
    if state is None:
        st.info("Đang đồng bộ dữ liệu...")
        st.stop()

    t = state.get("telemetry", {})
    mqtt_ok = state.get("mqtt_connected", False)

    # Top status bar
    col_s1, col_s2, col_s3, col_s4 = st.columns(4)
    col_s1.metric("Chế độ hệ thống", t.get("mode", "-"))
    col_s2.metric("Cảnh báo (Alarm)", f"Cấp {t.get('alarm', 0)}" if t.get("alarm", 0) > 0 else "Bình thường")
    col_s3.metric("AI Anomaly (T09)", "⚠️ BẤT THƯỜNG" if t.get("ai_anomaly") else "✅ Bình thường", t.get("ai_reason", ""))
    col_s4.metric("CoreIoT Gateway", "🟢 Đã kết nối" if mqtt_ok else "🟡 Cục bộ", state.get("updated_at", ""))

    st.divider()

    # 3 Zones Metrics
    z1, z2, z3 = st.columns(3)
    with z1:
        st.subheader("🚪 Khu 1: Cổng & An ninh")
        st.metric("Trạng thái cổng", t.get("gate", "-"))
        st.metric("Khoảng cách siêu âm", f"{t.get('dist', 0.0):.1f} cm")
        b1, b2 = st.columns(2)
        if b1.button("Mở cổng", use_container_width=True):
            send_command({"cmd": "GATE", "val": "OPEN"})
        if b2.button("Đóng cổng", use_container_width=True):
            send_command({"cmd": "GATE", "val": "CLOSE"})

    with z2:
        st.subheader("🛋️ Khu 2: Phòng khách")
        st.metric("Cảm biến PIR", "Có người" if t.get("pir") else "Không có người")
        st.metric("Ánh sáng (ADC)", f"{t.get('light', 0)}")
        st.metric("Đèn bàn USB", "BẬT" if t.get("usb") else "TẮT")
        u1, u2 = st.columns(2)
        if u1.button("Bật USB", use_container_width=True):
            send_command({"cmd": "USB", "val": 1})
        if u2.button("Tắt USB", use_container_width=True):
            send_command({"cmd": "USB", "val": 0})

    with z3:
        st.subheader("🌡️ Khu 3: Vi khí hậu")
        fan_val = int(t.get("fan", 0))
        if fan_val == 0:
            fan_label = "OFF (0) — LED Tắt"
        elif fan_val < 200:
            fan_label = f"MED ({fan_val}) — LED Cam"
        else:
            fan_label = f"HIGH ({fan_val}) — LED Xanh"
        st.metric("Nhiệt độ / Độ ẩm", f"{t.get('temp', 0.0):.1f} °C  |  {t.get('hum', 0.0):.1f} %")
        st.metric("Mức Quạt (LED 3) / Relay", f"{fan_label}  |  {'BẬT' if t.get('relay') else 'TẮT'}")
        st.progress(min(max(fan_val / 255.0, 0.0), 1.0))
        f1, f2, f3 = st.columns(3)
        if f1.button("Quạt OFF", use_container_width=True):
            send_command({"cmd": "FAN", "val": 0})
        if f2.button("Quạt MED", use_container_width=True):
            send_command({"cmd": "FAN", "val": 150})
        if f3.button("Quạt HIGH", use_container_width=True):
            send_command({"cmd": "FAN", "val": 255})
        r1, r2 = st.columns(2)
        if r1.button("Bật Relay", use_container_width=True):
            send_command({"cmd": "RELAY", "val": 1})
        if r2.button("Tắt Relay", use_container_width=True):
            send_command({"cmd": "RELAY", "val": 0})

    # System mode controls
    st.subheader("🛡️ Điều khiển chế độ")
    m1, m2, m3 = st.columns(3)
    if m1.button("Chế độ NORMAL", use_container_width=True):
        send_command({"cmd": "SET_MODE", "val": "NORMAL"})
    if m2.button("Chế độ SECURITY", type="primary", use_container_width=True):
        send_command({"cmd": "SET_MODE", "val": "SECURITY"})
    if m3.button("Auto Reset", use_container_width=True):
        send_command({"cmd": "AUTO_RESET"})

    # Charts
    history = state.get("history", [])
    if history:
        st.subheader("📈 Biểu đồ thời gian thực")
        df_hist = pd.DataFrame(history).set_index("time")
        st.line_chart(df_hist[["temp", "hum", "dist"]])

    # Event Log (N06)
    st.subheader("📋 Nhật ký sự kiện (Detect & Record - N06)")
    if os.path.exists(config.EVENTS_LOG_FILE):
        df_ev = pd.read_csv(config.EVENTS_LOG_FILE)
        st.dataframe(df_ev.tail(30).iloc[::-1], use_container_width=True)
        with open(config.EVENTS_LOG_FILE, "rb") as csv_f:
            st.download_button("⬇️ Tải file events.csv", csv_f, file_name="events.csv", mime="text/csv")
    else:
        st.info("Chưa có sự kiện nào được ghi nhận.")

if auto_refresh:
    time.sleep(2)
    st.rerun()
