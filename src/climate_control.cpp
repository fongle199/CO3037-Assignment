#include "climate_control.h"
#include "config.h"
#include "app_state.h"
#include "ui_display.h"
#include "network_manager.h"
#include <Wire.h>
#include <DHT20.h>

static DHT20 dht20(&Wire);

static float tempBuf[10] = {0};
static float humBuf[10] = {0};
static uint8_t dhtSampleCount = 0;
static uint8_t dhtSampleIdx = 0;
static unsigned long lastDhtReadMs = 0;
static unsigned long lastPresenceMs = 0;

static float avgBuffer(const float *buf, uint8_t count) {
    if (count == 0) return 0.0f;
    float sum = 0.0f;
    for (uint8_t i = 0; i < count; i++) {
        sum += buf[i];
    }
    return sum / count;
}

static void applyFanSpeed(uint8_t speed) {
#if USE_PHYSICAL_FAN
    digitalWrite(PIN_FAN_INB, LOW);
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
    ledcWrite(PIN_FAN_INA, speed);
#else
    ledcWrite(FAN_PWM_CHANNEL, speed);
#endif
#else
    (void)speed; // Fan state is indicated visually via Zone 3 RGB LED (LED 3)
#endif
}

void initClimateControl() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    dht20.begin();

#if USE_PHYSICAL_FAN
    pinMode(PIN_FAN_INB, OUTPUT);
    digitalWrite(PIN_FAN_INB, LOW);
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
    ledcAttach(PIN_FAN_INA, FAN_PWM_FREQ, FAN_PWM_RES);
    ledcWrite(PIN_FAN_INA, 0);
#else
    ledcSetup(FAN_PWM_CHANNEL, FAN_PWM_FREQ, FAN_PWM_RES);
    ledcAttachPin(PIN_FAN_INA, FAN_PWM_CHANNEL);
    ledcWrite(FAN_PWM_CHANNEL, 0);
#endif
#endif

    pinMode(PIN_RELAY, OUTPUT);
    digitalWrite(PIN_RELAY, LOW);

    initUIDisplay();
}

void Task_ClimateAndI2C(void *pvParameters) {
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(200);

    float avgTemp = 27.0f;
    float avgHum = 60.0f;

    for (;;) {
        unsigned long now = millis();

        // Read DHT20 every 1000ms (10-sample moving average)
        if (now - lastDhtReadMs >= 1000UL || dhtSampleCount == 0) {
            lastDhtReadMs = now;
            int status = dht20.read();
            if (status == DHT20_OK) {
                float t = dht20.getTemperature();
                float h = dht20.getHumidity();
                if (!isnan(t) && !isnan(h)) {
                    tempBuf[dhtSampleIdx] = t;
                    humBuf[dhtSampleIdx] = h;
                    dhtSampleIdx = (dhtSampleIdx + 1) % 10;
                    if (dhtSampleCount < 10) dhtSampleCount++;
                    avgTemp = avgBuffer(tempBuf, dhtSampleCount);
                    avgHum = avgBuffer(humBuf, dhtSampleCount);
                }
            }
        }

        SystemState localCopy;
        if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            if (dhtSampleCount > 0) {
                g_sysState.temperature = avgTemp;
                g_sysState.humidity = avgHum;
            }

            if (g_sysState.pirDetected) {
                lastPresenceMs = now;
            }
            bool isOccupied = g_sysState.pirDetected ||
                              (lastPresenceMs > 0 && (now - lastPresenceMs < ROOM_VACANT_TIMEOUT_MS));

            if (g_sysState.sysMode == MODE_SECURITY) {
                g_sysState.fanSpeed = 0;
                g_sysState.relayOn = (g_sysState.alarmLevel == 2);
            } else {
                // MODE_NORMAL
                if (!g_sysState.climateManualOverride) {
                    if (g_sysState.temperature > g_sysState.tempDangerThresh) {
                        g_sysState.fanSpeed = 255;
                        g_sysState.relayOn = true;
                        g_sysState.alarmLevel = 3;
                    } else {
                        g_sysState.relayOn = false;
                        if (g_sysState.alarmLevel == 3) {
                            g_sysState.alarmLevel = 0;
                        }

                        if (isOccupied && g_sysState.temperature > g_sysState.tempHighThresh) {
                            g_sysState.fanSpeed = 150;
                        } else if (!isOccupied || g_sysState.temperature < g_sysState.tempLowThresh) {
                            g_sysState.fanSpeed = 0;
                        }
                    }
                }
            }

            applyFanSpeed(g_sysState.fanSpeed);
            digitalWrite(PIN_RELAY, g_sysState.relayOn ? HIGH : LOW);

            localCopy = g_sysState;
            xSemaphoreGive(g_stateMutex);
        }

        char ipBuf[24];
        getLocalIPString(ipBuf, sizeof(ipBuf));
        updateLCDDisplay(localCopy, ipBuf, isStaConnected());

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}
