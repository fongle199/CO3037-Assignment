#include <Arduino.h>
#include "config.h"
#include "app_state.h"
#include "gate_security.h"
#include "living_room.h"
#include "climate_control.h"
#include "network_manager.h"

SystemState g_sysState;
SemaphoreHandle_t g_stateMutex = nullptr;
SemaphoreHandle_t xBinarySemaphoreInternet = nullptr;

void initAppState() {
    g_stateMutex = xSemaphoreCreateMutex();
    xBinarySemaphoreInternet = xSemaphoreCreateBinary();

    g_sysState.sysMode = MODE_NORMAL;
    // Zone 1: Gate & Security
    g_sysState.distanceCm = 400.0f;
    g_sysState.gateState = GATE_CLOSED;
    g_sysState.gateManualOverride = false;
    // Zone 2: Living Room
    g_sysState.pirDetected = false;
    g_sysState.lightAdc = 4095;
    g_sysState.usbLightOn = false;
    g_sysState.roomLedColorIdx = 0;
    g_sysState.roomManualOverride = false;
    // Zone 3: Climate Control
    g_sysState.temperature = 27.0f;
    g_sysState.humidity = 60.0f;
    g_sysState.fanSpeed = 0;
    g_sysState.relayOn = false;
    g_sysState.climateManualOverride = false;
    // Thresholds
    g_sysState.tempHighThresh = DEFAULT_TEMP_HIGH;
    g_sysState.tempLowThresh = DEFAULT_TEMP_LOW;
    g_sysState.tempDangerThresh = DEFAULT_TEMP_DANGER;
    g_sysState.lightDarkThresh = DEFAULT_LIGHT_DARK;
    // Alarm
    g_sysState.alarmLevel = 0;
}

const char* modeToStr(SystemMode m) {
    return (m == MODE_SECURITY) ? "SECURITY" : "NORMAL";
}

const char* gateStateToStr(GateState s) {
    switch (s) {
        case GATE_CLOSED:        return "CLOSED";
        case GATE_OPENING:       return "OPENING";
        case GATE_OPEN_HOLD:     return "OPEN_HOLD";
        case GATE_OBSTACLE_WAIT: return "OBSTACLE_WAIT";
        case GATE_CLOSING:       return "CLOSING";
        default:                 return "CLOSED";
    }
}

void setup() {
    Serial.begin(115200);
#if ARDUINO_USB_MODE
    Serial.setTxTimeoutMs(0);
#endif
    delay(1500);
    Serial.println();
    Serial.println("========================================");
    Serial.printf("[BOOT] SmartHome 3Zones FW v%s\n", FIRMWARE_VERSION);
    Serial.println("========================================");

    initAppState();
    Serial.println("[BOOT] Init Gate & Security...");
    initGateSecurity();
    Serial.println("[BOOT] Init Living Room & IR & NeoPixel...");
    initLivingRoom();
    Serial.println("[BOOT] Init Climate (I2C DHT20 + LCD)...");
    initClimateControl();
    Serial.println("[BOOT] Init Network & WebServer...");
    initNetworkManager();

    xTaskCreatePinnedToCore(Task_GateSecurity,      "Task_GateSecurity",      4096, nullptr, 4, nullptr, 1);
    xTaskCreatePinnedToCore(Task_ClimateAndI2C,     "Task_ClimateAndI2C",     4096, nullptr, 3, nullptr, 1);
    xTaskCreatePinnedToCore(Task_RoomAndIR,         "Task_RoomAndIR",         4096, nullptr, 2, nullptr, 1);
    xTaskCreatePinnedToCore(Task_NetworkAndGateway, "Task_NetworkAndGateway", 8192, nullptr, 1, nullptr, 0);
    Serial.println("[BOOT] All 4 FreeRTOS tasks started!");
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
