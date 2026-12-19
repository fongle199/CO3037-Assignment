#include "gate_security.h"
#include "config.h"
#include "app_state.h"
#include <ESP32Servo.h>
#include <algorithm>

static Servo gateServo;
static float distSamples[5] = {400.0f, 400.0f, 400.0f, 400.0f, 400.0f};
static uint8_t sampleIdx = 0;
static unsigned long gateOpenTimestamp = 0;
static int lastServoAngle = -1;

static uint8_t activeTrigPin = PIN_ULTRASONIC_TRIG;
static uint8_t activeEchoPin = PIN_ULTRASONIC_ECHO;
static uint8_t consecutiveTimeouts = 0;
static bool pinPairLocked = false;
static unsigned long lastSwapLogMs = 0;

static void setGateServoAngle(int angle) {
    if (angle != lastServoAngle) {
        gateServo.write(angle);
        lastServoAngle = angle;
    }
}

static void configureUltrasonicPins(uint8_t trig, uint8_t echo) {
    activeTrigPin = trig;
    activeEchoPin = echo;
    pinMode(activeTrigPin, OUTPUT);
    pinMode(activeEchoPin, INPUT);
    digitalWrite(activeTrigPin, LOW);
}

static float readUltrasonicSingle() {
    digitalWrite(activeTrigPin, LOW);
    delayMicroseconds(2);
    digitalWrite(activeTrigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(activeTrigPin, LOW);

    unsigned long duration = pulseIn(activeEchoPin, HIGH, 25000UL);
    if (duration == 0) {
        if (!pinPairLocked) {
            consecutiveTimeouts++;
            if (consecutiveTimeouts >= 10) {
                consecutiveTimeouts = 0;
                uint8_t nextTrig = (activeTrigPin == PIN_ULTRASONIC_TRIG) ? PIN_ULTRASONIC_ECHO : PIN_ULTRASONIC_TRIG;
                uint8_t nextEcho = (activeEchoPin == PIN_ULTRASONIC_ECHO) ? PIN_ULTRASONIC_TRIG : PIN_ULTRASONIC_ECHO;
                configureUltrasonicPins(nextTrig, nextEcho);
                if (millis() - lastSwapLogMs >= 5000UL) {
                    lastSwapLogMs = millis();
                    Serial.printf("[GATE] Ultrasonic no echo -> trying TRIG=%u, ECHO=%u\n", activeTrigPin, activeEchoPin);
                }
            }
        }
        return 400.0f;
    }
    consecutiveTimeouts = 0;
    if (!pinPairLocked) {
        pinPairLocked = true;
        Serial.printf("[GATE] Ultrasonic locked on TRIG=%u, ECHO=%u\n", activeTrigPin, activeEchoPin);
    }
    return (duration * 0.0343f) / 2.0f;
}

static float getMedianDistance() {
    distSamples[sampleIdx] = readUltrasonicSingle();
    sampleIdx = (sampleIdx + 1) % 5;

    float sorted[5];
    for (int i = 0; i < 5; i++) {
        sorted[i] = distSamples[i];
    }
    std::sort(sorted, sorted + 5);
    return sorted[2];
}

void initGateSecurity() {
    configureUltrasonicPins(PIN_ULTRASONIC_TRIG, PIN_ULTRASONIC_ECHO);

    gateServo.setPeriodHertz(50);
    gateServo.attach(PIN_SERVO_GATE, 500, 2400);
    setGateServoAngle(SERVO_CLOSED_ANGLE);
}

void Task_GateSecurity(void *pvParameters) {
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(50);

    for (;;) {
        float dist = getMedianDistance();
        unsigned long now = millis();

        if (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            g_sysState.distanceCm = dist;

            if (g_sysState.sysMode == MODE_SECURITY) {
                setGateServoAngle(SERVO_CLOSED_ANGLE);
                g_sysState.gateState = GATE_CLOSED;
                g_sysState.gateManualOverride = false;

                if (dist < GATE_SECURITY_DIST_CM) {
                    if (g_sysState.alarmLevel < 1) {
                        g_sysState.alarmLevel = 1;
                    }
                } else {
                    if (g_sysState.alarmLevel == 1) {
                        g_sysState.alarmLevel = 0;
                    }
                }
            } else {
                // MODE_NORMAL
                if (g_sysState.alarmLevel == 1) {
                    g_sysState.alarmLevel = 0;
                }

                switch (g_sysState.gateState) {
                    case GATE_CLOSED:
                        setGateServoAngle(SERVO_CLOSED_ANGLE);
                        if (g_sysState.gateManualOverride || dist < GATE_OPEN_DIST_CM) {
                            g_sysState.gateState = GATE_OPENING;
                        }
                        break;

                    case GATE_OPENING:
                        setGateServoAngle(SERVO_OPEN_ANGLE);
                        gateOpenTimestamp = now;
                        g_sysState.gateState = GATE_OPEN_HOLD;
                        break;

                    case GATE_OPEN_HOLD:
                        setGateServoAngle(SERVO_OPEN_ANGLE);
                        if (!g_sysState.gateManualOverride && (now - gateOpenTimestamp >= GATE_HOLD_MS)) {
                            if (dist < GATE_OPEN_DIST_CM) {
                                g_sysState.gateState = GATE_OBSTACLE_WAIT;
                            } else {
                                g_sysState.gateState = GATE_CLOSING;
                            }
                        }
                        break;

                    case GATE_OBSTACLE_WAIT:
                        setGateServoAngle(SERVO_OPEN_ANGLE);
                        if (g_sysState.gateManualOverride) {
                            g_sysState.gateState = GATE_OPEN_HOLD;
                        } else if (dist >= GATE_OPEN_DIST_CM) {
                            g_sysState.gateState = GATE_CLOSING;
                        }
                        break;

                    case GATE_CLOSING:
                        setGateServoAngle(SERVO_CLOSED_ANGLE);
                        g_sysState.gateManualOverride = false;
                        g_sysState.gateState = GATE_CLOSED;
                        break;
                }
            }

            xSemaphoreGive(g_stateMutex);
        }

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}
