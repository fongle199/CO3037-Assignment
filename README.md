# BÀI TẬP LỚN MÔN INTERNET OF THINGS (IoT)

## Thông tin chung

- Học kì: 261
- Môn học: Internet of Things (CO3037)
- Lớp: L02
- Nhóm thực hiện đề tài: 3895
- Giảng viên hướng dẫn: TS. Lê Trọng Nhân

---

## Sinh viên thực hiện

1. Lê Quang Nguyên Phong - 2412638
2. Nguyễn Thành Phát - 2412595

---

## Mô tả dự án

Nhóm hiện thực hệ thống **Nhà thông minh ba phân khu (Smart Home 3 Zones)** trên mạch **YoloUNO (ESP32-S3)** sử dụng FreeRTOS đa tác vụ, kết hợp **PC Gateway (Python)** đồng bộ dữ liệu hai chiều với nền tảng **CoreIoT** qua MQTT và tích hợp AI phát hiện bất thường:

- **Khu 1 – Cổng & An ninh:** Tự động mở cổng bằng Servo khi có vật cản gần cảm biến siêu âm (`dist < 15 cm`), giữ mở 4 giây và chờ vật rời mới đóng; ở chế độ `SECURITY` tự khóa cổng và báo động 2 cấp (cấp 1 tại cổng, cấp 2 khi có chuyển động trong phòng).
- **Khu 2 – Phòng khách:** Tự động bật/tắt đèn USB dựa trên cảm biến chuyển động PIR và cảm biến ánh sáng (ADC); hỗ trợ điều khiển thủ công qua Remote IR, Webserver nội bộ, Dashboard cục bộ và CoreIoT RPC.
- **Khu 3 – Vi khí hậu:** Đọc nhiệt độ/độ ẩm từ cảm biến DHT20 qua I2C, hiển thị luân phiên lên LCD 16×2, điều khiển tốc độ quạt/LED báo trạng thái và tự động kích Relay cảnh báo khi quá nhiệt (`> 34 °C`).
- **Webserver & OTA trên thiết bị:** Cung cấp giao diện giám sát/điều khiển local tại `/` (cấu hình Wi-Fi AP → STA tại `/settings`) và cập nhật firmware không dây qua `/update`.
- **IoT Gateway cục bộ & AI:**
  - Luồng chính (`pc_gateway/`): Cầu nối USB Serial ↔ CoreIoT MQTT Gateway API, phát hiện bất thường đa biến (`IsolationForest` kết hợp `Z-score`), ghi log sự kiện (`events.csv`) và giao diện giám sát thời gian thực bằng Streamlit.
  - Luồng tùy chọn (`gateway/`): Giao diện Desktop App bằng Tkinter, kết nối CoreIoT Device API và trợ lý ảo tiếng Việt Gemini LLM.

---

## Cấu trúc chương trình

```text
CO3037-Assignment/
├── .gitignore
├── README.md
├── platformio.ini
├── boards/
│   └── yolo_uno.json
├── include/
│   ├── app_state.h
│   ├── README.md
│   ├── climate_control.h
│   ├── config.h
│   ├── gate_security.h
│   ├── living_room.h
│   ├── network_manager.h
│   └── ui_display.h
├── src/
│   ├── climate_control.cpp
│   ├── gate_security.cpp
│   ├── living_room.cpp
│   ├── main.cpp
│   ├── network_manager.cpp
│   └── ui_display.cpp
├── pc_gateway/                  # Luồng chính: Gateway API, Streamlit và AI
│   ├── README.md
│   ├── config.py
│   ├── dashboard.py
│   ├── gateway.py
│   └── requirements.txt
├── gateway/                     # Luồng tùy chọn: Device API, Tkinter và Gemini
│   ├── ai_detector.py
│   ├── config.py
│   ├── llm_assistant.py
│   ├── local_gui.py
│   ├── main_gateway.py
│   ├── README.md
│   └── requirements.txt
└── coreiot/
    └── dashboard_config.md
```

---

## Build và nạp chương trình

1. Clone mã nguồn:
```bash
git clone https://github.com/fongle199/CO3037-Assignment.git
```

2. Mở thư mục dự án bằng **VS Code** đã cài extension **PlatformIO IDE**.

3. Kiểm tra cổng COM kết nối với mạch YoloUNO:
```powershell
pio device list
```

4. Biên dịch và nạp firmware (thay `COM7` bằng cổng thực tế trên máy của bạn):
```powershell
pio run -e yolo_uno
pio run -e yolo_uno -t upload --upload-port COM7
```

5. Chạy **PC Gateway & Streamlit Dashboard** (luồng chính `pc_gateway/`):
   - Mở Terminal 1 tại thư mục gốc để chạy Gateway:
```powershell
python pc_gateway/gateway.py
```
   - Mở Terminal 2 tại thư mục gốc để chạy giao diện Streamlit:
```powershell
python -m streamlit run pc_gateway/dashboard.py
```

6. *(Tùy chọn)* Chạy **Desktop App Tkinter & Trợ lý ảo Gemini** (luồng `gateway/`):
   - **Lưu ý:** Dừng `pc_gateway/gateway.py` trước khi chạy để tránh xung đột cổng `COM7`.
```powershell
python gateway/local_gui.py --port COM7
```

---

## Hướng dẫn vận hành

### I. Kết nối Wi-Fi (AP → STA):
Sau khi nạp code, mạch YoloUNO phát sóng Wi-Fi tên **`SmartHome-3Zones`** (không mật khẩu) và hiển thị IP `192.168.4.1` trên màn hình LCD. Kết nối vào mạng này, mở trình duyệt truy cập `http://192.168.4.1/settings` để nhập tên và mật khẩu Wi-Fi 2.4 GHz có Internet. Sau khi kết nối thành công, mạch tự chuyển sang chế độ `STA` để đồng bộ với CoreIoT.

### II. Các chế độ hoạt động:
- **Chế độ bình thường (`NORMAL`):**
  - Cổng tự mở khi `dist < 15 cm`, giữ mở 4 giây và chờ vật rời đi mới đóng.
  - Đèn USB tự bật khi `PIR = 1` và ánh sáng `ADC < 1500`.
  - Quạt/LED tự điều chỉnh theo nhiệt độ phòng; vượt `34 °C` kích quạt mức tối đa và đóng Relay cảnh báo.
- **Chế độ an ninh (`SECURITY`):**
  - Cổng luôn khóa đóng; vật thể lại gần cổng (`dist < 20 cm`) kích cảnh báo **cấp 1**.
  - Phát hiện chuyển động trong phòng (`PIR = 1`) kích cảnh báo **cấp 2**, tự tắt đèn USB và đóng Relay báo động.
- **Cập nhật firmware OTA:**
  - Truy cập `http://<IP_MẠCH>/update`, chọn file `.bin` phiên bản mới đã build từ PlatformIO và nhấn tải lên. Mạch tự khởi động lại và chạy phiên bản mới.

### III. Link video demo & CoreIoT Dashboard:
- Video Demo: `https://drive.google.com/file/d/1gkVUUtZLE30F3Fq4_xRmT-lSr65ZFKYp/view?usp=sharing`
- Dashboard CoreIoT (nếu công khai): `https://app.coreiot.io/dashboard/b12eb640-f275-11f1-8f3c-9d5fb269b645?publicId=4f2693b0-d29e-11f1-9298-f795494fee72`