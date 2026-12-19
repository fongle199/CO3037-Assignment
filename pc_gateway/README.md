# Thư mục `pc_gateway/` — PC Gateway & Streamlit Dashboard (Đường chạy chính)

Module cầu nối USB Serial ↔ **CoreIoT MQTT Gateway API** (`v1/gateway/connect`, `v1/gateway/telemetry`, `v1/gateway/rpc`), tích hợp AI phát hiện bất thường (`IsolationForest` kết hợp `Z-score`), ghi nhật ký sự kiện và giao diện Web Streamlit.

## Cấu trúc file
- `config.py`: Cấu hình cổng `SERIAL_PORT` (ví dụ `COM7`), `BAUD_RATE` (`115200`), `COREIOT_HOST`, `GATEWAY_TOKEN` và tên thiết bị con (`YoloUNO_SmartHome`).
- `gateway.py`: Tiến trình đọc JSON từ Serial, chạy mô hình AI, ghi `events.csv`, cập nhật `latest_state.json`, đẩy telemetry lên CoreIoT và chuyển RPC về ESP32-S3.
- `dashboard.py`: Giao diện Web thời gian thực bằng Streamlit đọc `latest_state.json`, vẽ biểu đồ và hiển thị lịch sử sự kiện.
- `events.csv`: Nhật ký sự kiện (`GATE_CHANGE`, `ALARM`, `AI_ANOMALY`) tự sinh khi chạy.
- `latest_state.json`: Snapshot trạng thái gần nhất tự sinh khi chạy.
- `requirements.txt`: Danh sách thư viện Python cần thiết.

## Cài đặt & Chạy

1. Cài đặt thư viện (nếu chưa cài):
```powershell
pip install -r pc_gateway/requirements.txt
```

2. Cấu hình `SERIAL_PORT` và `GATEWAY_TOKEN` (Access Token của **Gateway Device** trên `app.coreiot.io`) trong `pc_gateway/config.py`.

3. Mở **Terminal 1** tại thư mục gốc để chạy Gateway:
```powershell
python pc_gateway/gateway.py
```

4. Mở **Terminal 2** tại thư mục gốc để chạy giao diện Streamlit:
```powershell
python -m streamlit run pc_gateway/dashboard.py
```