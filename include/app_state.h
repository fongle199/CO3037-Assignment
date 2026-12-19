#ifndef APP_STATE_H
#define APP_STATE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

enum SystemMode {
    MODE_NORMAL = 0,
    MODE_SECURITY = 1
};

enum GateState {
    GATE_CLOSED = 0,
    GATE_OPENING,
    GATE_OPEN_HOLD,
    GATE_OBSTACLE_WAIT,
    GATE_CLOSING
};

struct SystemState {
    SystemMode sysMode;
    // Zone 1: Gate & Security
    float distanceCm;
    GateState gateState;
    bool gateManualOverride;
    // Zone 2: Living Room
    bool pirDetected;
    int lightAdc;
    bool usbLightOn;
    uint8_t roomLedColorIdx;
    bool roomManualOverride;
    // Zone 3: Climate Control
    float temperature;
    float humidity;
    uint8_t fanSpeed;         // 0: OFF, 150: MEDIUM, 255: HIGH
    bool relayOn;
    bool climateManualOverride;
    // Remote Configurable Thresholds
    float tempHighThresh;     // Default: 30.0
    float tempLowThresh;      // Default: 28.5
    float tempDangerThresh;   // Default: 34.0
    int lightDarkThresh;      // Default: 1500
    // System Alarm
    uint8_t alarmLevel;       // 0: Normal, 1: Gate intrusion, 2: Room intrusion, 3: Overheat
};

extern SystemState g_sysState;
extern SemaphoreHandle_t g_stateMutex;
extern SemaphoreHandle_t xBinarySemaphoreInternet;

void initAppState();
const char* modeToStr(SystemMode m);
const char* gateStateToStr(GateState s);

#endif // APP_STATE_H
