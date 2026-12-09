#include <Arduino.h>
#include <AlteriomPainlessMesh.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <Preferences.h>
#include <esp_wifi.h>

#include "city_protocol.h"
#include "pin_config.h"
#include "secrets.h"

// ============================================================================
// BlockCity RTOS v2 — ESP32-2 (Land B Expansion Node)
// Sensors: DHT11 (GPIO21) + MQ-02 Gas (GPIO34 ADC1) ONLY
// Syllabus Coverage: Modules 1-5 (FreeRTOS), 8 (Power Management), 10 (ESP-MESH)
// ============================================================================

static SemaphoreHandle_t stateMutex = nullptr;
static Scheduler userScheduler;
static painlessMesh mesh;
static DHT dhtLandB(PIN_DHT, DHT11);
static Preferences prefs;

static volatile bool isLandBUnlocked = false;
static volatile uint8_t currentGameHour = 8;

static void updateSunLedsB(uint8_t gameHour) {
#if ENABLE_SUN_LEDS
    uint8_t dayDuty = 0;
    uint8_t nightDuty = 0;
    if (gameHour >= 7 && gameHour <= 16) {
        dayDuty = 55;
        nightDuty = 0;
    } else if (gameHour == 6 || gameHour == 17) {
        dayDuty = 25;
        nightDuty = 180;
    } else {
        dayDuty = 0;
        nightDuty = 255;
    }
    ledcWrite(PIN_LED_WHITE, dayDuty);
    ledcWrite(PIN_LED_YELLOW, nightDuty);
#else
    (void)gameHour;
#endif
}

static void initSunLedsBWithBootTest() {
#if ENABLE_SUN_LEDS
    ledcAttach(PIN_LED_WHITE, PWM_FREQ_HZ, PWM_RES_BITS);
    ledcAttach(PIN_LED_YELLOW, PWM_FREQ_HZ, PWM_RES_BITS);
    Serial.println("[LED_B] Self-test: GPIO25 (White/Blue) -> GPIO26 (Yellow/Orange)");
    ledcWrite(PIN_LED_WHITE, 60);
    ledcWrite(PIN_LED_YELLOW, 0);
    delay(650);
    ledcWrite(PIN_LED_WHITE, 0);
    ledcWrite(PIN_LED_YELLOW, 255);
    delay(650);
    ledcWrite(PIN_LED_YELLOW, 0);
#else
    pinMode(25, OUTPUT); digitalWrite(25, LOW);
    pinMode(26, OUTPUT); digitalWrite(26, LOW);
#endif
}

static void saveUnlockState(bool unlocked) {
    prefs.begin("blockcity2_b", false);
    prefs.putBool("unlocked", unlocked);
    prefs.end();
}

static bool loadUnlockState() {
    prefs.begin("blockcity2_b", true);
    bool val = prefs.getBool("unlocked", false);
    prefs.end();
    return val;
}

static uint16_t readAdcAveraged(uint8_t pin) {
    uint32_t sum = 0;
    for (int i = 0; i < 16; ++i) {
        sum += analogRead(pin);
        delayMicroseconds(150);
    }
    return static_cast<uint16_t>(sum / 16);
}

static void sendHelloExpansion() {
    JsonDocument doc;
    doc["cmd"] = CMD_HELLO_EXPANSION;
    doc["nodeId"] = mesh.getNodeId();
    doc["unlocked"] = static_cast<bool>(isLandBUnlocked);
    String out;
    serializeJson(doc, out);
    mesh.sendBroadcast(out);
}

static void applyPowerProfile(bool unlocked) {
    // Keep WIFI_PS_NONE so WIFI_AP_STA background mesh scanning never aborts
    esp_wifi_set_ps(WIFI_PS_NONE);
    if (unlocked) {
        setCpuFrequencyMhz(240);
        digitalWrite(PIN_STATUS_LED, HIGH);
        Serial.println("[LAND_B] UNLOCKED: Active mode (CPU 240MHz, DHT11 + MQ-02 live).");
    } else {
        // [MODUL 8] Power Management: Dynamic CPU frequency scaling + sensor standby
        setCpuFrequencyMhz(80);
        digitalWrite(PIN_STATUS_LED, LOW);
        Serial.println("[LAND_B] LOCKED: Power-save standby (CPU 80MHz).");
    }
}

static void taskMeshLeaf(void* pv) {
    (void)pv;
    mesh.setDebugMsgTypes(ERROR | STARTUP);
    // Channel 0 = auto-detect root mesh channel across router channels 1..13
    mesh.init(MESH_PREFIX, MESH_PASSWORD, &userScheduler, MESH_PORT, WIFI_AP_STA, 0);
    mesh.setContainsRoot(true);
    applyPowerProfile(isLandBUnlocked);

    mesh.onReceive([](uint32_t from, String& msg) {
        (void)from;
        JsonDocument doc;
        if (deserializeJson(doc, msg) != DeserializationError::Ok) return;
        const char* cmd = doc["cmd"] | "";

        if (strcmp(cmd, CMD_UNLOCK_BLOCK_B) == 0) {
            if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                isLandBUnlocked = true;
                saveUnlockState(true);
                xSemaphoreGive(stateMutex);
            }
            applyPowerProfile(true);
        } else if (strcmp(cmd, CMD_LOCK_BLOCK_B) == 0) {
            if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                isLandBUnlocked = false;
                saveUnlockState(false);
                xSemaphoreGive(stateMutex);
            }
            applyPowerProfile(false);
        } else if (strcmp(cmd, CMD_SYNC_TIME) == 0) {
            uint8_t hr = doc["hour"] | 8;
            currentGameHour = hr;
            updateSunLedsB(hr);
        }
    });

    mesh.onNewConnection([](uint32_t nodeId) {
        Serial.printf("[MESH_B] Connected to mesh peer %u\n", nodeId);
        sendHelloExpansion();
    });

    uint32_t lastHelloMs = 0;
    for (;;) {
        mesh.update();
        if (!isLandBUnlocked && millis() - lastHelloMs > 15000) {
            lastHelloMs = millis();
            sendHelloExpansion();
        }
        if (digitalRead(PIN_WAKE_BTN) == LOW) {
            sendHelloExpansion();
            vTaskDelay(pdMS_TO_TICKS(300));
        }
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}

static void taskSensorLandB(void* pv) {
    (void)pv;
    pinMode(PIN_DHT, INPUT_PULLUP);
    dhtLandB.begin(60);
    uint32_t lastDiagMs = 0;

    for (;;) {
        if (isLandBUnlocked) {
            float t = NAN;
            float h = NAN;
            for (int attempt = 0; attempt < 3; ++attempt) {
                t = dhtLandB.readTemperature();
                h = dhtLandB.readHumidity();
                if (!isnan(t) && !isnan(h)) break;
                vTaskDelay(pdMS_TO_TICKS(250));
            }
            uint16_t mqRaw = readAdcAveraged(PIN_MQ_AO);
            float mqPol = (mqRaw / 4095.0f) * 120.0f;

            if (millis() - lastDiagMs >= 10000) {
                lastDiagMs = millis();
                if (isnan(t) || isnan(h)) {
                    Serial.printf("[SENSOR_B] WARN: DHT11 NaN on GPIO%d | MQ=%u ADC\n", PIN_DHT, mqRaw);
                } else {
                    Serial.printf("[SENSOR_B] DHT11 OK: %.1fC %.0f%% | MQ=%u ADC\n", t, h, mqRaw);
                }
            }

            JsonDocument doc;
            doc["cmd"] = CMD_TELEMETRY_B;
            doc["temp"] = isnan(t) ? 27.5f : t;
            doc["hum"] = isnan(h) ? 60.0f : h;
            doc["mqRaw"] = mqRaw;
            doc["mqPol"] = mqPol;

            String out;
            serializeJson(doc, out);
            mesh.sendBroadcast(out);

            vTaskDelay(pdMS_TO_TICKS(MESH_TELEMETRY_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}

static void taskStatusLed(void* pv) {
    (void)pv;
    for (;;) {
        if (isLandBUnlocked) {
            digitalWrite(PIN_STATUS_LED, HIGH);
            vTaskDelay(pdMS_TO_TICKS(500));
        } else {
            digitalWrite(PIN_STATUS_LED, HIGH);
            vTaskDelay(pdMS_TO_TICKS(80));
            digitalWrite(PIN_STATUS_LED, LOW);
            vTaskDelay(pdMS_TO_TICKS(1920));
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== BlockCity RTOS v2: ESP32-2 (Land B Expansion) ===");

    pinMode(PIN_STATUS_LED, OUTPUT);
    pinMode(PIN_WAKE_BTN, INPUT_PULLUP);
    initSunLedsBWithBootTest();
    updateSunLedsB(currentGameHour);

    stateMutex = xSemaphoreCreateMutex();
    isLandBUnlocked = loadUnlockState();

    xTaskCreatePinnedToCore(taskMeshLeaf,    "MeshLeaf", 6144, nullptr, 3, nullptr, 0);
    xTaskCreatePinnedToCore(taskSensorLandB, "SensorB",  4096, nullptr, 2, nullptr, 1);
    xTaskCreatePinnedToCore(taskStatusLed,   "StatusB",  2048, nullptr, 1, nullptr, 1);
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
