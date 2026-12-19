#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// Firmware version (for OTA & LCD/Serial)
#define FIRMWARE_VERSION "1.0.0"

// ============================================================
// GPIO Pin Mapping - YoloUNO (ESP32-S3)
// Matches 01_DIEM_QUAN_TRONG_261.md
// ============================================================

// Zone 1: Gate & Security
#define PIN_ULTRASONIC_TRIG 4   // A3 (Cong Grove A3-A2)
#define PIN_ULTRASONIC_ECHO 3   // A2 (Cong Grove A3-A2)
#define PIN_SERVO_GATE      38  // D11 (Hang chan 3-pin G-5V-S canh duoi)

// Zone 2: Living Room
#define PIN_LIGHT_ADC       1   // A0 (Cong Grove A1-A0, ADC 12-bit: 0-4095)
#define PIN_PIR             10  // D7 (Cong Grove D8-D7)
#define PIN_IR_RECV         8   // D5 (Cong Grove D6-D5)
#define PIN_USB_LIGHT       2   // A1 (Cong Grove A2-A1)

// Zone 3: Climate Control (I2C1..I2C4 share SDA=11, SCL=12 on YoloUNO)
#define PIN_I2C_SDA         11  // I2C3 / I2C4 SDA
#define PIN_I2C_SCL         12  // I2C3 / I2C4 SCL
#define DHT20_I2C_ADDR      0x38
#define LCD_I2C_ADDR        0x27

#define PIN_FAN_INA         48  // D13 (PWM)
#define PIN_FAN_INB         47  // D12 (LOW)
#define PIN_RELAY           18  // D9 (Cong Grove D10-D9)

// Shared Peripherals
#define PIN_NEOPIXEL        6   // D3 (Cong Grove D4-D3, 4 RGB LEDs)
#define NUM_NEOPIXELS       4
#define PIN_BOOT_BTN        0   // Onboard BOOT button (INPUT_PULLUP)

// ============================================================
// Automation Thresholds & Timings
// ============================================================
#define GATE_OPEN_DIST_CM       15.0f
#define GATE_SECURITY_DIST_CM   20.0f
#define GATE_HOLD_MS            4000UL
#define SERVO_CLOSED_ANGLE      0
#define SERVO_OPEN_ANGLE        90

#define DEFAULT_TEMP_HIGH       30.0f
#define DEFAULT_TEMP_LOW        28.5f
#define DEFAULT_TEMP_DANGER     34.0f
#define DEFAULT_LIGHT_DARK      2500
#define ROOM_VACANT_TIMEOUT_MS  15000UL

#define FAN_PWM_CHANNEL         4
#define FAN_PWM_FREQ            1000
#define FAN_PWM_RES             8
#define USE_PHYSICAL_FAN        0   // 0: Dung LED 3 thay quat, 1: Dung quat vat ly GPIO 48/47

#define LCD_PAGE_INTERVAL_MS    3000UL
#define SERIAL_TELEMETRY_MS     500UL
#define BOOT_BTN_HOLD_MS        100UL

// ============================================================
// Wi-Fi AP Configuration
// ============================================================
#define AP_SSID                 "SmartHome-3Zones"
#define AP_PASS                 "123456789"
#define STA_CONNECT_TIMEOUT_MS  10000UL
#define AP_GRACE_PERIOD_MS      5000UL

// ============================================================
// IR Remote Key Codes (NEC 32-bit standard)
// ============================================================
#define IR_KEY_0                0xFF6897UL
#define IR_KEY_1                0xFF30CFUL
#define IR_KEY_2                0xFF18E7UL
#define IR_KEY_3                0xFF7A85UL
#define IR_KEY_4                0xFF10EFUL
#define IR_KEY_5                0xFF38C7UL
#define IR_KEY_6                0xFF5AA5UL

// Alternative NEC LSB-first / Elegoo / Keyes codes
#define IR_ALT_KEY_0            0xE916FF00UL
#define IR_ALT_KEY_1            0xF30CFF00UL
#define IR_ALT_KEY_2            0xE718FF00UL
#define IR_ALT_KEY_3            0xA15EFF00UL
#define IR_ALT_KEY_4            0xF708FF00UL
#define IR_ALT_KEY_5            0xE31CFF00UL
#define IR_ALT_KEY_6            0xA55AFF00UL

// ============================================================
// CoreIoT (ThingsBoard MQTT) Configuration
// ============================================================
#define COREIOT_HOST            "app.coreiot.io"
#define COREIOT_PORT            1883
#define COREIOT_TOKEN           "Access_Token" // Thay bằng token Device trên CoreIoT
#define COREIOT_TELEMETRY_MS    5000UL                     // Chu kỳ gửi telemetry: 5 giây

// (Tùy chọn) Điền SSID/PASS 2.4GHz nếu muốn tự kết nối STA khi khởi động
#define DEFAULT_STA_SSID        ""
#define DEFAULT_STA_PASS        ""

#endif // CONFIG_H
