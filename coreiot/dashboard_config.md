# HƯỚNG DẪN CẤU HÌNH COREIOT (`app.coreiot.io`) — TV2 (`T11`, `T12`, `T13`)

## 1. Tạo Device & Lấy Access Token
1. Đăng nhập `https://app.coreiot.io`.
2. Vào **Entities → Devices → Add new device**:
   * Name: `SmartHome_3Zones_Gateway`
   * Device Profile: `default`
3. Sao chép **Access Token** và gán vào biến môi trường `COREIOT_ACCESS_TOKEN` (hoặc sửa trong `gateway/config.py`).

## 2. Danh sách Telemetry Keys (Gateway đẩy lên `v1/devices/me/telemetry`)
| Key | Kiểu | Mô tả |
| :--- | :--- | :--- |
| `mode` | String | `"NORMAL"` hoặc `"SECURITY"` |
| `gate` | String | `"CLOSED"`, `"OPENING"`, `"OPEN_HOLD"`, `"OBSTACLE_WAIT"`, `"CLOSING"` |
| `dist` | Float | Khoảng cách siêu âm (cm) |
| `pir` | Int | `0`: không người, `1`: có người |
| `light` | Int | Giá trị ADC ánh sáng (`0–4095`) |
| `usb` | Int | Trạng thái đèn bàn USB (`0`/`1`) |
| `temp` | Float | Nhiệt độ DHT20 (°C) |
| `hum` | Float | Độ ẩm DHT20 (%) |
| `fan` | Int | Tốc độ quạt PWM (`0`, `150`, `255`) |
| `relay` | Int | Trạng thái Relay (`0`/`1`) |
| `alarm` | Int | Mức cảnh báo (`0`: bình thường, `1`: cổng, `2`: trong nhà) |
| `ai_anomaly` | Bool | Cờ bất thường từ `ai_detector.py` (`T09`) |
| `ai_score` | Float | Điểm bất thường (`0.0 – 1.0`) |
| `ai_reason` | String | Lý do phát hiện bất thường |

## 3. Cấu hình Dashboard (`T11`)
Tạo Dashboard `SmartHome 3 Zones` với các Widget:
* **Khu 1 (Cổng & An ninh):** Value card hiển thị `gate`, `dist`; Switch RPC gọi method `setGate` (`params: true/false`) và `setSecurityMode` (`params: true/false`).
* **Khu 2 (Phòng khách):** LED indicator cho `pir`, Gauge cho `light`, Switch RPC gọi `setUsbLight` (`params: true/false`).
* **Khu 3 (Vi khí hậu):** Gauge/Timeseries Chart cho `temp`, `hum`; Knob/Button gọi `setFanSpeed` (`0 / 150 / 255`) và Switch `setRelay` (`true/false`).
* **AI & An ninh:** Status card hiển thị `alarm`, `ai_anomaly`, `ai_score`, `ai_reason` và nút `autoReset`.

## 4. Cấu hình RuleChain (`T12`) & Cảnh báo Telegram (`T13`)
1. Vào **Rule Chains → Root Rule Chain** (hoặc tạo RuleChain mới gắn vào Device Profile):
2. Thêm node **Script Filter** lọc sự kiện nguy hiểm:
   ```javascript
   return (msg.alarm !== undefined && msg.alarm > 0) ||
          (msg.ai_anomaly === true) ||
          (msg.temp !== undefined && msg.temp >= 34.0);
   ```
3. Nối nhánh `True` sang:
   * **RPC Call Request** (tự động hóa `T12`): Nếu `msg.temp >= 34.0` gửi RPC `setFanSpeed` = `255` và `setRelay` = `true`.
   * **REST API Call** (`T13`): Gửi POST tới Telegram Bot API:
     `https://api.telegram.org/bot<BOT_TOKEN>/sendMessage`
     với payload JSON:
     ```json
     {
       "chat_id": "<CHAT_ID>",
       "text": "CANH BAO SMARTHOME! Mode: ${mode}, Temp: ${temp}C, Alarm: ${alarm}, AI: ${ai_reason}"
     }
     ```
4. Sau khi hoàn tất, export JSON Dashboard và RuleChain từ CoreIOT lưu vào thư mục `coreiot/`.
