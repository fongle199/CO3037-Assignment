#include "ui_display.h"
#include "config.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

static LiquidCrystal_I2C *lcd = nullptr;
static bool lcdReady = false;
static unsigned long lastPageSwitchMs = 0;
static uint8_t currentPage = 0;

static bool i2cProbe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return (Wire.endTransmission() == 0);
}

void initUIDisplay() {
    Serial.println("[I2C] Scanning I2C bus (SDA=11, SCL=12)...");
    uint8_t foundCount = 0;
    uint8_t firstOtherAddr = 0;
    for (uint8_t a = 0x08; a <= 0x77; a++) {
        if (i2cProbe(a)) {
            Serial.printf("[I2C] Found device at 0x%02X\n", a);
            foundCount++;
            if (a != DHT20_I2C_ADDR && firstOtherAddr == 0) {
                firstOtherAddr = a;
            }
        }
    }
    if (foundCount == 0) {
        Serial.println("[I2C] WARNING: No I2C devices found! Check I2C3/I2C4 cables.");
    }

    uint8_t addr = LCD_I2C_ADDR;
    const uint8_t candidates[] = {0x27, 0x3F, 0x21, 0x20};
    bool matched = false;
    for (uint8_t c : candidates) {
        if (i2cProbe(c)) {
            addr = c;
            matched = true;
            break;
        }
    }
    if (!matched && firstOtherAddr != 0) {
        addr = firstOtherAddr;
    }

    Serial.printf("[LCD] Initializing LiquidCrystal_I2C at 0x%02X...\n", addr);
    lcd = new LiquidCrystal_I2C(addr, 16, 2);
    lcd->init();
    // LiquidCrystal_I2C::init() calls Wire.begin() without args, resetting pins on ESP32-S3!
    // Restore custom I2C pins (11, 12) and re-run begin().
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    lcd->begin(16, 2);
    lcd->backlight();
    lcd->clear();
    lcd->setCursor(0, 0);
    lcd->print("SmartHome 3Zones");
    lcd->setCursor(0, 1);
    lcd->print("FW v");
    lcd->print(FIRMWARE_VERSION);
    lcdReady = true;
    lastPageSwitchMs = millis();
}

static void printPaddedLine(uint8_t row, const char *text) {
    char buf[17];
    int len = strlen(text);
    for (int i = 0; i < 16; i++) {
        buf[i] = (i < len) ? text[i] : ' ';
    }
    buf[16] = '\0';
    lcd->setCursor(0, row);
    lcd->print(buf);
}

void updateLCDDisplay(const SystemState &state, const char *ipStr, bool wifiConnected) {
    if (!lcdReady || lcd == nullptr) return;

    unsigned long now = millis();
    if (now - lastPageSwitchMs >= LCD_PAGE_INTERVAL_MS) {
        lastPageSwitchMs = now;
        currentPage = (currentPage + 1) % 2;
    }

    char line0[17];
    char line1[17];

    if (currentPage == 0) {
        const char *mStr = (state.sysMode == MODE_SECURITY) ? "SEC" : "NRM";
        const char *gStr = (state.gateState == GATE_CLOSED) ? "CLS" : "OPN";
        const char *rStr = state.pirDetected ? "OCC" : "EMP";
        snprintf(line0, sizeof(line0), "%s GT:%s RM:%s", mStr, gStr, rStr);

        if (state.alarmLevel > 0) {
            snprintf(line1, sizeof(line1), "ALARM LVL:%u!", state.alarmLevel);
        } else if (wifiConnected) {
            snprintf(line1, sizeof(line1), "%s", ipStr);
        } else {
            snprintf(line1, sizeof(line1), "AP:%s", ipStr);
        }
    } else {
        snprintf(line0, sizeof(line0), "T:%.1fC H:%.0f%%", state.temperature, state.humidity);
        snprintf(line1, sizeof(line1), "F:%u R:%d v%s", state.fanSpeed, state.relayOn ? 1 : 0, FIRMWARE_VERSION);
    }

    printPaddedLine(0, line0);
    printPaddedLine(1, line1);
}
