#include "living_room.h"
#include "config.h"
#include "app_state.h"
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRutils.h>
#include <Adafruit_NeoPixel.h>

static IRrecv irrecv(PIN_IR_RECV);
static decode_results irResults;
static Adafruit_NeoPixel strip(NUM_NEOPIXELS, PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);

static unsigned long lastSecurityPirMs = 0;
static unsigned long lastBlinkMs = 0;
static bool blinkState = false;

static int mapIRKey(uint64_t code) {
    if (code == IR_KEY_0 || code == IR_ALT_KEY_0) return 0;
    if (code == IR_KEY_1 || code == IR_ALT_KEY_1) return 1;
    if (code == IR_KEY_2 || code == IR_ALT_KEY_2) return 2;
    if (code == IR_KEY_3 || code == IR_ALT_KEY_3) return 3;
    if (code == IR_KEY_4 || code == IR_ALT_KEY_4) return 4;
    if (code == IR_KEY_5 || code == IR_ALT_KEY_5) return 5;
    if (code == IR_KEY_6 || code == IR_ALT_KEY_6) return 6;
    return -1;
}

static uint32_t getRoomColor(uint8_t idx) {
    switch (idx % 4) {
        case 0: return strip.Color(255, 180, 100); // Warm white
        case 1: return strip.Color(255, 255, 255); // Cool white
        case 2: return strip.Color(80, 150, 255);  // Soft blue
        case 3: return strip.Color(80, 255, 120);  // Soft green
        default: return strip.Color(255, 180, 100);
    }
}

static void updateNeoPixels(const SystemState &s, unsigned long now) {
    if (now - lastBlinkMs >= 200UL) {
        lastBlinkMs = now;
        blinkState = !blinkState;
    }

    if (s.sysMode == MODE_SECURITY) {
        if (s.alarmLevel == 2) {
            uint32_t c = blinkState ? strip.Color(255, 0, 0) : strip.Color(0, 0, 0);
            for (int i = 0; i < NUM_NEOPIXELS; i++) {
                strip.setPixelColor(i, c);
            }
        } else if (s.alarmLevel == 1) {
            strip.setPixelColor(0, blinkState ? strip.Color(255, 0, 0) : strip.Color(0, 0, 0));
            strip.setPixelColor(1, 0);
            strip.setPixelColor(2, 0);
            strip.setPixelColor(3, 0);
        } else {
            // Armed indicator
            strip.setPixelColor(0, strip.Color(40, 0, 0));
            strip.setPixelColor(1, 0);
            strip.setPixelColor(2, 0);
            strip.setPixelColor(3, 0);
        }
    } else {
        // MODE_NORMAL
        // LED 0: Gate
        if (s.gateState != GATE_CLOSED) {
            strip.setPixelColor(0, strip.Color(0, 0, 255)); // Blue when open
        } else {
            strip.setPixelColor(0, strip.Color(0, 25, 0)); // Dim green when closed
        }

        // LED 1, 2: Living room
        if (s.usbLightOn) {
            uint32_t roomCol = getRoomColor(s.roomLedColorIdx);
            strip.setPixelColor(1, roomCol);
            strip.setPixelColor(2, roomCol);
        } else {
            strip.setPixelColor(1, 0);
            strip.setPixelColor(2, 0);
        }

        // LED 3: Climate (also indicates Fan MED/HIGH when USE_PHYSICAL_FAN == 0)
        if (s.temperature > s.tempDangerThresh || s.alarmLevel == 3) {
            strip.setPixelColor(3, blinkState ? strip.Color(255, 0, 0) : strip.Color(80, 0, 0)); // Red overheat
        } else if (s.fanSpeed >= 255) {
            strip.setPixelColor(3, strip.Color(0, 220, 255)); // Bright Cyan = Fan HIGH
        } else if (s.fanSpeed > 0) {
            strip.setPixelColor(3, strip.Color(255, 160, 0)); // Orange = Fan MED
        } else {
            strip.setPixelColor(3, 0); // Off = Fan OFF
        }
    }
    strip.show();
}

void initLivingRoom() {
    pinMode(PIN_PIR, INPUT);
    pinMode(PIN_USB_LIGHT, OUTPUT);
    digitalWrite(PIN_USB_LIGHT, LOW);

    analogReadResolution(12);

    irrecv.enableIRIn();

    strip.begin();
    strip.setBrightness(80);
    strip.clear();
    strip.show();
}

void Task_RoomAndIR(void *pvParameters) {
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(100);

    for (;;) {
        bool pir = (digitalRead(PIN_PIR) == HIGH);
        int lightVal = analogRead(PIN_LIGHT_ADC);
        int irKey = -1;

        if (irrecv.decode(&irResults)) {
            if (irResults.value != 0xFFFFFFFFFFFFFFFFULL) {
                irKey = mapIRKey(irResults.value);
            }
            irrecv.resume();
        }

        unsigned long now = millis();
        SystemState localCopy;

        if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            g_sysState.pirDetected = pir;
            g_sysState.lightAdc = lightVal;

            // Handle IR Remote commands (keys 0..6)
            if (irKey == 0) {
                if (g_sysState.sysMode == MODE_NORMAL) {
                    g_sysState.sysMode = MODE_SECURITY;
                    g_sysState.gateManualOverride = false;
                    g_sysState.roomManualOverride = false;
                    g_sysState.climateManualOverride = false;
                    g_sysState.usbLightOn = false;
                    g_sysState.fanSpeed = 0;
                    g_sysState.relayOn = false;
                    g_sysState.alarmLevel = 0;
                } else {
                    g_sysState.sysMode = MODE_NORMAL;
                    g_sysState.alarmLevel = 0;
                }
            } else if (g_sysState.sysMode == MODE_NORMAL) {
                switch (irKey) {
                    case 1:
                        g_sysState.gateManualOverride = true;
                        g_sysState.gateState = GATE_OPENING;
                        break;
                    case 2:
                        g_sysState.gateManualOverride = false;
                        g_sysState.gateState = GATE_CLOSING;
                        break;
                    case 3:
                        g_sysState.roomManualOverride = true;
                        g_sysState.usbLightOn = !g_sysState.usbLightOn;
                        break;
                    case 4:
                        g_sysState.roomLedColorIdx = (g_sysState.roomLedColorIdx + 1) % 4;
                        break;
                    case 5:
                        g_sysState.climateManualOverride = true;
                        if (g_sysState.fanSpeed == 0) g_sysState.fanSpeed = 150;
                        else if (g_sysState.fanSpeed < 255) g_sysState.fanSpeed = 255;
                        else g_sysState.fanSpeed = 0;
                        break;
                    case 6:
                        g_sysState.climateManualOverride = true;
                        g_sysState.relayOn = !g_sysState.relayOn;
                        break;
                    default:
                        break;
                }
            }

            // Zone 2 Automation
            if (g_sysState.sysMode == MODE_SECURITY) {
                g_sysState.usbLightOn = false;
                if (pir) {
                    g_sysState.alarmLevel = 2;
                    lastSecurityPirMs = now;
                } else if (g_sysState.alarmLevel == 2 && (now - lastSecurityPirMs >= 5000UL)) {
                    g_sysState.alarmLevel = 0;
                }
            } else {
                if (g_sysState.alarmLevel == 2) {
                    g_sysState.alarmLevel = 0;
                }
                if (!g_sysState.roomManualOverride) {
                    g_sysState.usbLightOn = (pir && (lightVal < g_sysState.lightDarkThresh));
                }
            }

            digitalWrite(PIN_USB_LIGHT, g_sysState.usbLightOn ? HIGH : LOW);
            localCopy = g_sysState;
            xSemaphoreGive(g_stateMutex);
        }

        updateNeoPixels(localCopy, now);
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}
