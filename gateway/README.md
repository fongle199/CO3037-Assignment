# Thư mục `gateway/` — Desktop GUI (Tkinter) & Trợ lý ảo Gemini LLM

Nhánh bổ sung cung cấp giao diện ứng dụng Desktop bằng **Tkinter**, kết nối CoreIoT qua **Device MQTT API** (`v1/devices/me/telemetry`), phát hiện bất thường và **trợ lý ảo tiếng Việt Gemini**.

> **Lưu ý:** Chỉ chạy `gateway/` hoặc `pc_gateway/` tại một thời điểm để tránh xung đột cổng Serial (`COM7`).

## Cấu trúc file
- `config.py`: Cấu hình `SERIAL_PORT`, `COREIOT_ACCESS_TOKEN`, `GEMINI_API_KEY` và `GEMINI_MODEL` (mặc định `gemini-2.5-flash`).
- `ai_detector.py`: Module phát hiện bất thường kết hợp luật ngưỡng và `IsolationForest` / `Z-score`.
- `llm_assistant.py`: Gọi Google Gemini API (`google-genai`) chuyển câu hỏi/lệnh tiếng Việt thành điều khiển nhà thông minh.
- `local_gui.py`: Giao diện Desktop Tkinter tích hợp giám sát, điều khiển và khung chat trợ lý ảo.
- `main_gateway.py`: Tiến trình chạy nền không giao diện.
- `requirements.txt`: Danh sách thư viện Python cần thiết.

## Cài đặt & Chạy

1. Cài đặt thư viện (nếu chưa cài):
```powershell
pip install -r gateway/requirements.txt
```

2. Điền `SERIAL_PORT`, `COREIOT_ACCESS_TOKEN` và `GEMINI_API_KEY` (lấy tại `https://aistudio.google.com/apikey`) vào `gateway/config.py`.

3. Chạy giao diện Desktop Tkinter (thay `COM7` bằng cổng thực tế):
```powershell
python gateway/local_gui.py --port COM7
```