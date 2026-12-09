#include "secrets.h"

#include <Arduino.h>
#include <AlteriomPainlessMesh.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiUdp.h>

#if ENABLE_BLE_MAYOR_BOOST
#include <NimBLEDevice.h>  // NimBLE: ~50 KB less heap than Bluedroid (needed alongside mesh + Wi-Fi)
#endif

#include "city_logic.h"
#include "city_protocol.h"
#include "pin_config.h"

// ============================================================================
// BlockCity RTOS v2 — ESP32-1 (Land A Master, Mesh Root, Node-RED & Supabase)
// Sensors: DHT11 (GPIO21) + MQ-02 Gas (GPIO34 ADC1)
// Syllabus Coverage: Modules 1-5 (FreeRTOS), 6 (BLE), 7 (WiFi/HTTP),
//                    8 (Power Mgmt Sync), 9 (Node-RED 3D Twin), 10 (ESP-MESH)
// ============================================================================

struct VisionFrameMsg {
    uint8_t count;
    VisionDetection objs[MAX_BUILDINGS];
};

struct MeshMessage {
    uint32_t fromNode;
    char payload[256];
};

struct SupabaseJob {
    bool isEvent;
    char body[640];
};

// FreeRTOS Primitives (Modules 1-5)
static SemaphoreHandle_t cityMutex = nullptr;          // [MODUL 4] Mutex
static SemaphoreHandle_t hourTickSemaphore = nullptr;  // [MODUL 5] Timer Semaphore
static QueueHandle_t visionQueue = nullptr;            // [MODUL 3] Queues
static QueueHandle_t meshRxQueue = nullptr;
static QueueHandle_t meshTxQueue = nullptr;
static QueueHandle_t supabaseQueue = nullptr;
// Heap is tight with mesh + Wi-Fi AP/STA. A TLS handshake (~40 KB) and the BLE
// host stack (~20 KB) can't both be resident, so they take turns via this mutex.
static SemaphoreHandle_t radioHeapMutex = nullptr;
static TimerHandle_t hourTimer = nullptr;              // [MODUL 5] Dynamic Software Timer

// Core Objects
static Scheduler userScheduler;
static painlessMesh mesh;                              // [MODUL 10] ESP-MESH Root
static WebServer masterHttpServer(MASTER_HTTP_PORT);   // [MODUL 7 & 9] HTTP REST for CAM & Node-RED
static WiFiUDP discoveryUdp;
static constexpr uint16_t DISCOVERY_UDP_PORT = 4210;
static DHT dhtLandA(PIN_DHT, DHT11);
static Preferences prefs;
static CityState cityState;

// ============================================================================
// External 24h Sun LEDs (Blue/White GPIO25 Day + Orange/Yellow GPIO26 Night)
// ============================================================================
static void updateSunLeds(uint8_t gameHour) {
#if ENABLE_SUN_LEDS
    uint8_t dayDuty = 0;
    uint8_t nightDuty = 0;
    if (gameHour >= 7 && gameHour <= 16) {
        dayDuty = 55;     // Soft daytime cap to minimize ESP32-CAM glare
        nightDuty = 0;
    } else if (gameHour == 6 || gameHour == 17) {
        dayDuty = 25;     // Dawn / dusk transition
        nightDuty = 180;
    } else {
        dayDuty = 0;
        nightDuty = 255;  // Full vibrance warm night glow
    }
    ledcWrite(PIN_LED_WHITE, dayDuty);
    ledcWrite(PIN_LED_YELLOW, nightDuty);
#else
    (void)gameHour;
#endif
}

static void initSunLedsWithBootTest() {
#if ENABLE_SUN_LEDS
    ledcAttach(PIN_LED_WHITE, PWM_FREQ_HZ, PWM_RES_BITS);
    ledcAttach(PIN_LED_YELLOW, PWM_FREQ_HZ, PWM_RES_BITS);
    Serial.println("[LED_A] Self-test: GPIO25 (White/Blue) -> GPIO26 (Yellow/Orange)");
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

// ============================================================================
// NVS Flash Persistence
// ============================================================================
static void saveStateToNvs(const CityState& s) {
    prefs.begin("blockcity2", false);
    prefs.putInt("money", s.money);
    prefs.putShort("pop", s.population);
    prefs.putFloat("hap", s.happiness);
    prefs.putFloat("pol", s.cityPollution);
    prefs.putUShort("mon", s.gameMonth);
    prefs.putUChar("day", s.gameDay);
    prefs.putUChar("hr", s.gameHour);
    prefs.putUInt("totHr", s.totalHours);
    prefs.putBool("unlkB", s.isBlockBUnlocked);
    prefs.putUShort("nextId", s.nextBuildingId);
    prefs.putBytes("permits", s.pendingPermits, sizeof(s.pendingPermits));
    prefs.putBytes("bldgs", s.buildings, sizeof(s.buildings));
    prefs.end();
}

static void loadStateFromNvs(CityState& s) {
    prefs.begin("blockcity2", true);
    if (prefs.isKey("money")) {
        s.money = prefs.getInt("money", STARTER_MONEY);
        s.population = prefs.getShort("pop", STARTER_POP);
        s.happiness = prefs.getFloat("hap", STARTER_HAPPINESS);
        s.cityPollution = prefs.getFloat("pol", 10.0f);
        s.gameMonth = prefs.getUShort("mon", 1);
        s.gameDay = prefs.getUChar("day", 1);
        s.gameHour = prefs.getUChar("hr", 8);
        s.totalHours = prefs.getUInt("totHr", 0);
        s.isBlockBUnlocked = prefs.getBool("unlkB", false);
        s.nextBuildingId = prefs.getUShort("nextId", 1);
        prefs.getBytes("permits", s.pendingPermits, sizeof(s.pendingPermits));
        prefs.getBytes("bldgs", s.buildings, sizeof(s.buildings));
        recomputeCapacityAndStats(s);
    }
    prefs.end();
}

static void enqueueMeshBroadcast(const char* jsonStr) {
    if (!meshTxQueue || !jsonStr) return;
    MeshMessage msg{};
    snprintf(msg.payload, sizeof(msg.payload), "%s", jsonStr);
    xQueueSend(meshTxQueue, &msg, 0);
}

static void enqueueSupabaseTelemetry(const CityState& s) {
    if (!supabaseQueue) return;
    if (strstr(SUPABASE_URL, "YOUR-PROJECT") != nullptr) return;

    int counts[NUM_BUILDING_TYPES] = {0};
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (s.buildings[i].status == BSTATUS_ACTIVE) {
            counts[static_cast<uint8_t>(s.buildings[i].type)]++;
        }
    }

    JsonDocument doc;
    doc["game_month"] = s.gameMonth;
    doc["game_day"] = s.gameDay;
    doc["game_hour"] = s.gameHour;
    doc["money"] = s.money;
    doc["population"] = s.population;
    doc["max_population"] = s.maxPopulation;
    doc["energy_produced"] = s.energyProduced;
    doc["energy_consumed"] = s.energyConsumed;
    doc["happiness"] = s.happiness;
    doc["city_pollution"] = s.cityPollution;
    doc["active_event"] = randomEventToName(s.activeEvent);
    doc["block_b_unlocked"] = s.isBlockBUnlocked;
    doc["block_b_online"] = s.isBlockBOnline;
    doc["mayor_on_site"] = s.mayorOnSite;
    doc["land_a_temp"] = s.landA.tempC;
    doc["land_a_hum"] = s.landA.humPct;
    doc["land_a_mq_raw"] = s.landA.mqRaw;
    doc["land_b_temp"] = s.landB.tempC;
    doc["land_b_hum"] = s.landB.humPct;
    doc["land_b_mq_raw"] = s.landB.mqRaw;
    doc["cnt_rumah"] = counts[BLDG_RUMAH];
    doc["cnt_pltn"] = counts[BLDG_PLTN];
    doc["cnt_sungai"] = counts[BLDG_SUNGAI];
    doc["cnt_hutan"] = counts[BLDG_HUTAN];
    doc["cnt_pabrik"] = counts[BLDG_PABRIK];
    doc["cnt_gedung"] = counts[BLDG_GEDUNG];
    doc["cnt_patung"] = counts[BLDG_PATUNG_MERDEKA];

    SupabaseJob job{};
    job.isEvent = false;
    serializeJson(doc, job.body, sizeof(job.body));
    xQueueSend(supabaseQueue, &job, 0);
}

static void enqueueSupabaseEvent(int gx, int gy, const char* bldg, const char* evtType,
                                 int32_t moneyAfter, const char* details) {
    if (!supabaseQueue) return;
    if (strstr(SUPABASE_URL, "YOUR-PROJECT") != nullptr) return;

    JsonDocument doc;
    doc["grid_x"] = gx;
    doc["grid_y"] = gy;
    doc["land"] = (gy > LAND_A_MAX_ROW) ? "B" : "A";
    doc["building_type"] = bldg;
    doc["event_type"] = evtType;
    doc["money_after"] = moneyAfter;
    doc["details"] = details ? details : "";

    SupabaseJob job{};
    job.isEvent = true;
    serializeJson(doc, job.body, sizeof(job.body));
    xQueueSend(supabaseQueue, &job, 0);
}

static String buildStateJson() {
    CityState snap{};
    if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
        snap = cityState;
        xSemaphoreGive(cityMutex);
    }

    JsonDocument doc;
    doc["money"] = snap.money;
    doc["lastHourlyMoney"] = snap.lastHourlyMoney;
    doc["population"] = snap.population;
    doc["maxPopulation"] = snap.maxPopulation;
    doc["energyProduced"] = snap.energyProduced;
    doc["energyConsumed"] = snap.energyConsumed;
    doc["happiness"] = snap.happiness;
    doc["cityPollution"] = snap.cityPollution;
    doc["gameMonth"] = snap.gameMonth;
    doc["gameDay"] = snap.gameDay;
    doc["gameHour"] = snap.gameHour;
    doc["totalHours"] = snap.totalHours;
    doc["speedMultiplier"] = snap.speedMultiplier;
    doc["blockBUnlocked"] = snap.isBlockBUnlocked;
    doc["blockBOnline"] = snap.isBlockBOnline;
    doc["mayorOnSite"] = snap.mayorOnSite;
    doc["blackoutActive"] = snap.blackoutActive;
    doc["anarchyActive"] = snap.anarchyActive;
    doc["extremeClimate"] = snap.extremeClimate;
    doc["activeEvent"] = randomEventToName(snap.activeEvent);
    doc["eventsThisMonth"] = snap.eventsThisMonth;
    doc["alert"] = snap.lastAlert;

    JsonObject la = doc["landA"].to<JsonObject>();
    la["temp"] = snap.landA.tempC;
    la["realTemp"] = snap.landA.realTempC;
    la["virtualTemp"] = snap.landA.virtualTempC;
    la["hum"] = snap.landA.humPct;
    la["realHum"] = snap.landA.realHumPct;
    la["virtualHum"] = snap.landA.virtualHumPct;
    la["mqRaw"] = snap.landA.mqRaw;
    la["mqPol"] = snap.landA.mqPollution;
    la["realPol"] = snap.landA.realMqPollution;
    la["virtualPol"] = snap.landA.virtualPollution;
    la["valid"] = snap.landA.valid;

    JsonObject lb = doc["landB"].to<JsonObject>();
    lb["temp"] = snap.landB.tempC;
    lb["realTemp"] = snap.landB.realTempC;
    lb["virtualTemp"] = snap.landB.virtualTempC;
    lb["hum"] = snap.landB.humPct;
    lb["realHum"] = snap.landB.realHumPct;
    lb["virtualHum"] = snap.landB.virtualHumPct;
    lb["mqRaw"] = snap.landB.mqRaw;
    lb["mqPol"] = snap.landB.mqPollution;
    lb["realPol"] = snap.landB.realMqPollution;
    lb["virtualPol"] = snap.landB.virtualPollution;
    lb["valid"] = snap.landB.valid;

    JsonObject perm = doc["pendingPermits"].to<JsonObject>();
    for (int t = 1; t < NUM_BUILDING_TYPES; ++t) {
        perm[buildingTypeToName(static_cast<BuildingType>(t))] = snap.pendingPermits[t];
    }

    JsonArray arr = doc["buildings"].to<JsonArray>();
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (snap.buildings[i].status == BSTATUS_EMPTY) continue;
        const BuildingSpec& spec = getBuildingSpec(snap.buildings[i].type);
        JsonObject o = arr.add<JsonObject>();
        o["id"] = snap.buildings[i].id;
        o["type"] = spec.id;
        o["name"] = spec.displayName;
        o["w"] = spec.w;
        o["h"] = spec.h;
        o["gx"] = snap.buildings[i].gx;
        o["gy"] = snap.buildings[i].gy;
        o["land"] = (snap.buildings[i].gy > LAND_A_MAX_ROW) ? "B" : "A";
        o["status"] = buildingStatusToName(snap.buildings[i].status);
    }

    String out;
    serializeJson(doc, out);
    return out;
}

// ============================================================================
// [MODUL 5] FreeRTOS Software Timer Callback
// ============================================================================
static void onHourTimer(TimerHandle_t xTimer) {
    (void)xTimer;
    xSemaphoreGive(hourTickSemaphore);
}

// ============================================================================
// [MODUL 1 & 2] Core 0 Tasks (Mesh Root, HTTP API for CAM & Node-RED, Supabase)
// ============================================================================
// Set once mesh.init() has brought up Wi-Fi + the lwIP TCP/IP stack.
// Any socket user (WebServer, HTTPClient) must wait for this, otherwise lwIP's
// core-lock mutex is still NULL and xQueueSemaphoreTake() asserts.
static volatile bool netStackReady = false;

static void taskNetworkMesh(void* pv) {
    (void)pv;
    mesh.setDebugMsgTypes(ERROR | STARTUP);
    mesh.init(MESH_PREFIX, MESH_PASSWORD, &userScheduler, MESH_PORT);
    mesh.stationManual(WIFI_SSID, WIFI_PASSWORD);
    mesh.setRoot(true);
    mesh.setContainsRoot(true);
    netStackReady = true;

    mesh.onReceive([](uint32_t from, String& msg) {
        MeshMessage item{};
        item.fromNode = from;
        snprintf(item.payload, sizeof(item.payload), "%s", msg.c_str());
        xQueueSend(meshRxQueue, &item, 0);
    });

    mesh.onNewConnection([](uint32_t nodeId) {
        Serial.printf("[MESH] Node connected: %u\n", nodeId);
    });

    for (;;) {
        mesh.update();
        static bool wifiLogged = false;
        static uint32_t lastBeaconMs = 0;
        if (WiFi.status() == WL_CONNECTED) {
            if (!wifiLogged) {
                wifiLogged = true;
                Serial.printf("[NET] Wi-Fi connected! Master API: http://%s:%d/api/state\n",
                              WiFi.localIP().toString().c_str(), MASTER_HTTP_PORT);
                if (MDNS.begin("blockcity")) {
                    MDNS.addService("http", "tcp", MASTER_HTTP_PORT);
                    Serial.println("[NET] mDNS active: http://blockcity.local:8080/api/state");
                }
            }
            if (millis() - lastBeaconMs >= 3000) {
                lastBeaconMs = millis();
                discoveryUdp.beginPacket(IPAddress(255, 255, 255, 255), DISCOVERY_UDP_PORT);
                discoveryUdp.printf("BLOCKCITY_MASTER:%d", MASTER_HTTP_PORT);
                discoveryUdp.endPacket();
            }
        }
        MeshMessage out{};
        while (xQueueReceive(meshTxQueue, &out, 0) == pdTRUE) {
            String s(out.payload);
            mesh.sendBroadcast(s);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void sendCorsHeaders() {
    masterHttpServer.sendHeader("Access-Control-Allow-Origin", "*");
    masterHttpServer.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    masterHttpServer.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

static void handleOptions() {
    sendCorsHeaders();
    masterHttpServer.send(204);
}

static void handleApiState() {
    sendCorsHeaders();
    masterHttpServer.send(200, "application/json", buildStateJson());
}

static void handleApiVision() {
    sendCorsHeaders();
    if (!masterHttpServer.hasArg("plain")) {
        masterHttpServer.send(400, "application/json", "{\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, masterHttpServer.arg("plain")) != DeserializationError::Ok) {
        masterHttpServer.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
    }

    VisionFrameMsg frame{};
    JsonArray objs = doc["objects"].as<JsonArray>();
    if (!objs.isNull()) {
        for (JsonObject o : objs) {
            if (frame.count >= MAX_BUILDINGS) break;
            BuildingType bt = buildingNameToType(o["type"] | "");
            if (bt == BLDG_NONE) continue;
            uint8_t gx = static_cast<uint8_t>(constrain(o["gx"] | 0, 0, GRID_COLS - 1));
            uint8_t gy = static_cast<uint8_t>(constrain(o["gy"] | 0, 0, GRID_ROWS - 1));
            float conf = o["conf"] | 1.0f;
            frame.objs[frame.count++] = {bt, gx, gy, conf};
        }
    }

    xQueueSend(visionQueue, &frame, pdMS_TO_TICKS(50));
    masterHttpServer.send(200, "application/json", "{\"ok\":true}");
}

static void handleApiCommand() {
    sendCorsHeaders();
    if (!masterHttpServer.hasArg("plain")) {
        masterHttpServer.send(400, "application/json", "{\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, masterHttpServer.arg("plain")) != DeserializationError::Ok) {
        masterHttpServer.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
    }

    const char* cmd = doc["cmd"] | "";
    bool triggerUnlockMesh = false;
    bool triggerResetMesh = false;
    bool syncTimeMesh = false;
    uint8_t syncedHour = 8;
    uint32_t newPeriodMs = 0;

    if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        if (strCaseEq(cmd, "BUY")) {
            BuildingType bt = buildingNameToType(doc["type"] | "");
            if (purchaseBuildingPermit(cityState, bt)) {
                enqueueSupabaseEvent(0, 0, buildingTypeToName(bt), "PERMIT_BOUGHT",
                                     cityState.money, cityState.lastAlert);
            }
        } else if (strCaseEq(cmd, "SELL")) {
            uint16_t id = doc["id"] | 0;
            if (sellBuildingById(cityState, id)) {
                enqueueSupabaseEvent(0, 0, "sold", "SOLD", cityState.money, cityState.lastAlert);
            }
        } else if (strCaseEq(cmd, "UNLOCK_B")) {
            if (purchaseLandB(cityState)) {
                triggerUnlockMesh = true;
                syncTimeMesh = true;
                enqueueSupabaseEvent(0, 12, "land_b", "LAND_B_UNLOCKED",
                                     cityState.money, cityState.lastAlert);
            }
        } else if (strCaseEq(cmd, "SPEED")) {
            int spd = doc["value"] | 1;
            if (spd != 1 && spd != 6 && spd != 12) spd = 1;
            cityState.speedMultiplier = static_cast<uint8_t>(spd);
            newPeriodMs = BASE_GAME_HOUR_MS / static_cast<uint32_t>(spd);
            char buf[96];
            snprintf(buf, sizeof(buf), "Kecepatan simulasi diatur ke %dx (%lus/jam).",
                     spd, static_cast<unsigned long>(newPeriodMs / 1000));
            setCityAlert(cityState, buf);
        } else if (strCaseEq(cmd, "EVENT")) {
            triggerRandomEvent(cityState, millis());
        } else if (strCaseEq(cmd, "STEP_HOUR")) {
            runHourlyTick(cityState);
            syncTimeMesh = true;
        } else if (strCaseEq(cmd, "RESET")) {
            initCityState(cityState);
            triggerResetMesh = true;
            syncTimeMesh = true;
            newPeriodMs = BASE_GAME_HOUR_MS;
        } else if (strCaseEq(cmd, "SIM_PLACE")) {
            // Helper for testing placement directly from 3D Web UI without physical CAM
            VisionFrameMsg vf{};
            for (int i = 0; i < MAX_BUILDINGS && vf.count < MAX_BUILDINGS; ++i) {
                if (cityState.buildings[i].status != BSTATUS_EMPTY) {
                    vf.objs[vf.count++] = {cityState.buildings[i].type,
                                           cityState.buildings[i].gx,
                                           cityState.buildings[i].gy, 1.0f};
                }
            }
            BuildingType bt = buildingNameToType(doc["type"] | "");
            if (bt != BLDG_NONE && vf.count < MAX_BUILDINGS) {
                uint8_t gx = static_cast<uint8_t>(constrain(doc["gx"] | 4, 0, GRID_COLS - 1));
                uint8_t gy = static_cast<uint8_t>(constrain(doc["gy"] | 4, 0, GRID_ROWS - 1));
                vf.objs[vf.count++] = {bt, gx, gy, 1.0f};
            }
            reconcileVisionFrame(cityState, vf.objs, vf.count);
        }
        syncedHour = cityState.gameHour;
        saveStateToNvs(cityState);
        xSemaphoreGive(cityMutex);
    }

    if (syncTimeMesh) {
        updateSunLeds(syncedHour);
        JsonDocument tm;
        tm["cmd"] = CMD_SYNC_TIME;
        tm["hour"] = syncedHour;
        char tbuf[64];
        serializeJson(tm, tbuf, sizeof(tbuf));
        enqueueMeshBroadcast(tbuf);
    }

    if (newPeriodMs > 0 && hourTimer) {
        xTimerChangePeriod(hourTimer, pdMS_TO_TICKS(newPeriodMs), 0);
    }
    if (triggerUnlockMesh) {
        JsonDocument m;
        m["cmd"] = CMD_UNLOCK_BLOCK_B;
        char buf[96];
        serializeJson(m, buf, sizeof(buf));
        enqueueMeshBroadcast(buf);
    }
    if (triggerResetMesh) {
        JsonDocument m;
        m["cmd"] = CMD_LOCK_BLOCK_B;
        char buf[96];
        serializeJson(m, buf, sizeof(buf));
        enqueueMeshBroadcast(buf);
    }

    masterHttpServer.send(200, "application/json", buildStateJson());
}

static void taskHttpApi(void* pv) {
    (void)pv;
    masterHttpServer.on("/api/state", HTTP_GET, handleApiState);
    masterHttpServer.on("/api/vision", HTTP_POST, handleApiVision);
    masterHttpServer.on("/api/command", HTTP_POST, handleApiCommand);
    masterHttpServer.on("/api/state", HTTP_OPTIONS, handleOptions);
    masterHttpServer.on("/api/vision", HTTP_OPTIONS, handleOptions);
    masterHttpServer.on("/api/command", HTTP_OPTIONS, handleOptions);
    while (!netStackReady) vTaskDelay(pdMS_TO_TICKS(50));
    masterHttpServer.begin();
    Serial.printf("[HTTP] Master API listening on port %d\n", MASTER_HTTP_PORT);

    for (;;) {
        masterHttpServer.handleClient();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void taskSupabaseCloud(void* pv) {
    (void)pv;
    SupabaseJob job{};
    for (;;) {
        if (xQueueReceive(supabaseQueue, &job, pdMS_TO_TICKS(1000)) == pdTRUE) {
            if (WiFi.status() == WL_CONNECTED && strstr(SUPABASE_URL, "YOUR-PROJECT") == nullptr) {
                xSemaphoreTake(radioHeapMutex, portMAX_DELAY);
                {
                WiFiClientSecure client;
                client.setInsecure();
                client.setTimeout(8);
                HTTPClient http;
                String endpoint = String(SUPABASE_URL) +
                                  (job.isEvent ? "/rest/v1/building_events" : "/rest/v1/city_telemetry");
                if (http.begin(client, endpoint)) {
                    http.setTimeout(8000);
                    http.addHeader("Content-Type", "application/json");
                    http.addHeader("apikey", SUPABASE_ANON_KEY);
                    if (strncmp(SUPABASE_ANON_KEY, "eyJ", 3) == 0) {
                        http.addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
                    }
                    http.addHeader("Prefer", "return=minimal");
                    int code = http.POST(job.body);
                    if (code > 0) {
                        Serial.printf("[SUPABASE] POST %s -> %d (heap %u)\n",
                                      job.isEvent ? "event" : "telemetry", code, (unsigned)ESP.getFreeHeap());
                    } else {
                        char tlsErr[96] = {0};
                        int e = client.lastError(tlsErr, sizeof(tlsErr));
                        Serial.printf("[SUPABASE] POST %s failed: %s | tls %d %s | heap %u\n",
                                      job.isEvent ? "event" : "telemetry",
                                      http.errorToString(code).c_str(), e, tlsErr,
                                      (unsigned)ESP.getFreeHeap());
                    }
                    http.end();
                }
                }  // client destroyed here -> TLS buffers freed before BLE may run
                xSemaphoreGive(radioHeapMutex);
            }
        }
    }
}

// ============================================================================
// [MODUL 1 & 2] Core 1 Tasks (CityEngine, DHT11 + MQ-02 SensorA, BLE Mayor)
// ============================================================================
static void taskCityEngine(void* pv) {
    (void)pv;
    VisionFrameMsg vFrame{};
    MeshMessage mRx{};

    for (;;) {
        bool unlockSyncNeeded = false;
        bool helloTimeSync = false;
        uint8_t curHour = 8;

        // 1. Reconcile incoming ESP32-CAM 22x23 object frames [MODUL 3]
        while (xQueueReceive(visionQueue, &vFrame, 0) == pdTRUE) {
            if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
                reconcileVisionFrame(cityState, vFrame.objs, vFrame.count);
                xSemaphoreGive(cityMutex);
            }
        }

        // 2. Process incoming ESP-MESH packets from Land B [MODUL 10]
        while (xQueueReceive(meshRxQueue, &mRx, 0) == pdTRUE) {
            JsonDocument doc;
            if (deserializeJson(doc, mRx.payload) == DeserializationError::Ok) {
                const char* cmd = doc["cmd"] | "";
                if (strcmp(cmd, CMD_HELLO_EXPANSION) == 0) {
                    if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
                        cityState.isBlockBOnline = true;
                        helloTimeSync = true;
                        curHour = cityState.gameHour;
                        if (cityState.isBlockBUnlocked) {
                            unlockSyncNeeded = true;
                        }
                        xSemaphoreGive(cityMutex);
                    }
                } else if (strcmp(cmd, CMD_TELEMETRY_B) == 0) {
                    if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
                        cityState.isBlockBOnline = true;
                        float rt = doc["temp"] | cityState.landB.realTempC;
                        float rh = doc["hum"] | cityState.landB.realHumPct;
                        uint16_t rmq = doc["mqRaw"] | cityState.landB.mqRaw;
                        float rpol = doc["mqPol"] | cityState.landB.realMqPollution;
                        updateLandSensorRaw(cityState.landB, rt, rh, rmq, rpol, true);
                        updateFusedLandTelemetry(cityState);
                        xSemaphoreGive(cityMutex);
                    }
                }
            }
        }

        if (unlockSyncNeeded) {
            JsonDocument m;
            m["cmd"] = CMD_UNLOCK_BLOCK_B;
            char buf[96];
            serializeJson(m, buf, sizeof(buf));
            enqueueMeshBroadcast(buf);
        }
        if (helloTimeSync) {
            JsonDocument tm;
            tm["cmd"] = CMD_SYNC_TIME;
            tm["hour"] = curHour;
            char tbuf[64];
            serializeJson(tm, tbuf, sizeof(tbuf));
            enqueueMeshBroadcast(tbuf);
        }

        // 3. Process Hourly Simulation Tick [MODUL 5]
        if (xSemaphoreTake(hourTickSemaphore, 0) == pdTRUE) {
            CityState snap{};
            if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
                runHourlyTick(cityState);
                saveStateToNvs(cityState);
                snap = cityState;
                xSemaphoreGive(cityMutex);
            }

            digitalWrite(PIN_STATUS_LED, !digitalRead(PIN_STATUS_LED));
            updateSunLeds(snap.gameHour);
            {
                JsonDocument tm;
                tm["cmd"] = CMD_SYNC_TIME;
                tm["hour"] = snap.gameHour;
                char tbuf[64];
                serializeJson(tm, tbuf, sizeof(tbuf));
                enqueueMeshBroadcast(tbuf);
            }
            enqueueSupabaseTelemetry(snap);

            Serial.printf("[M%u D%u %02u:00] Rp%ld (%+ld) Pop=%d/%d Hap=%.0f Pol=%.1f E=%d/%d\n",
                          snap.gameMonth, snap.gameDay, snap.gameHour,
                          static_cast<long>(snap.money), static_cast<long>(snap.lastHourlyMoney),
                          snap.population, snap.maxPopulation,
                          snap.happiness, snap.cityPollution,
                          snap.energyProduced, snap.energyConsumed);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static uint16_t readAdcAveraged(uint8_t pin) {
    uint32_t sum = 0;
    for (int i = 0; i < 16; ++i) {
        sum += analogRead(pin);
        delayMicroseconds(150);
    }
    return static_cast<uint16_t>(sum / 16);
}

static void taskSensorLandA(void* pv) {
    (void)pv;
    pinMode(PIN_DHT, INPUT_PULLUP);
    dhtLandA.begin(60);
    uint32_t lastDiagMs = 0;

    for (;;) {
        float t = NAN;
        float h = NAN;
        for (int attempt = 0; attempt < 3; ++attempt) {
            t = dhtLandA.readTemperature();
            h = dhtLandA.readHumidity();
            if (!isnan(t) && !isnan(h)) break;
            vTaskDelay(pdMS_TO_TICKS(250));
        }

        uint16_t mqRaw = readAdcAveraged(PIN_MQ_AO);
        float mqPol = (mqRaw / 4095.0f) * 120.0f; // MQ-02 0..120 baseline pollution

        if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
            float rt = isnan(t) ? cityState.landA.realTempC : t;
            float rh = isnan(h) ? cityState.landA.realHumPct : h;
            updateLandSensorRaw(cityState.landA, rt, rh, mqRaw, mqPol, true);
            updateFusedLandTelemetry(cityState);
            xSemaphoreGive(cityMutex);
        }

        if (millis() - lastDiagMs >= 10000) {
            lastDiagMs = millis();
            if (isnan(t) || isnan(h)) {
                Serial.printf("[SENSOR_A] WARN: DHT11 returned NaN on GPIO%d (check DATA/3.3V/GND); MQ=%u ADC\n",
                              PIN_DHT, mqRaw);
            } else {
                Serial.printf("[SENSOR_A] DHT11 OK: %.1fC %.0f%% | MQ=%u ADC\n", t, h, mqRaw);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(SENSOR_POLL_MS));
    }
}

#if ENABLE_BLE_MAYOR_BOOST
// [MODUL 6] BLE Mayor Proximity Scanner (+10% Income Bonus)
static void taskBleMayor(void* pv) {
    (void)pv;
    // Wait until mesh/Wi-Fi is fully up; BLE + Wi-Fi init racing on boot corrupts heap.
    while (!netStackReady) vTaskDelay(pdMS_TO_TICKS(100));
    vTaskDelay(pdMS_TO_TICKS(3000));

    for (;;) {
        bool mayorNear = false;
        // BLE is only resident for the ~2 s scan, then fully released so the
        // Supabase TLS client has enough heap.
        xSemaphoreTake(radioHeapMutex, portMAX_DELAY);
        if (NimBLEDevice::init("BlockCity-Master")) {
            NimBLEScan* pScan = NimBLEDevice::getScan();
            pScan->setActiveScan(false);
            pScan->setInterval(160);
            pScan->setWindow(40);
            NimBLEScanResults results = pScan->getResults(1000, false);
            for (int i = 0; i < results.getCount(); ++i) {
                const NimBLEAdvertisedDevice* dev = results.getDevice(i);
                if (dev && dev->haveName() && dev->getName() == MAYOR_BLE_NAME && dev->getRSSI() > -75) {
                    mayorNear = true;
                    break;
                }
            }
            pScan->clearResults();
            NimBLEDevice::deinit(true);
        } else {
            Serial.printf("[BLE] init failed, free heap %u\n", (unsigned)ESP.getFreeHeap());
        }
        xSemaphoreGive(radioHeapMutex);

        if (xSemaphoreTake(cityMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            cityState.mayorOnSite = mayorNear;
            xSemaphoreGive(cityMutex);
        }
        vTaskDelay(pdMS_TO_TICKS(45000));
    }
}
#endif

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== BlockCity RTOS v2: ESP32-1 (Land A Master, Node-RED GW) ===");

    pinMode(PIN_DHT, INPUT_PULLUP);
    dhtLandA.begin(60);
    delay(1200);
    {
        float bt = dhtLandA.readTemperature();
        float bh = dhtLandA.readHumidity();
        if (isnan(bt) || isnan(bh)) {
            Serial.printf("[BOOT_DHT11_A] NaN on GPIO%d before Wi-Fi/Mesh (check wiring or pull-up).\n", PIN_DHT);
        } else {
            Serial.printf("[BOOT_DHT11_A] OK: Temp=%.1fC Hum=%.0f%%\n", bt, bh);
        }
    }

    pinMode(PIN_STATUS_LED, OUTPUT);
    digitalWrite(PIN_STATUS_LED, HIGH);
    initSunLedsWithBootTest();

    initCityState(cityState);
    loadStateFromNvs(cityState);
    updateFusedLandTelemetry(cityState);
    updateSunLeds(cityState.gameHour);

    cityMutex = xSemaphoreCreateMutex();
    radioHeapMutex = xSemaphoreCreateMutex();
    hourTickSemaphore = xSemaphoreCreateBinary();
    visionQueue = xQueueCreate(8, sizeof(VisionFrameMsg));
    meshRxQueue = xQueueCreate(8, sizeof(MeshMessage));
    meshTxQueue = xQueueCreate(8, sizeof(MeshMessage));
    supabaseQueue = xQueueCreate(4, sizeof(SupabaseJob));

    hourTimer = xTimerCreate("HourTick", pdMS_TO_TICKS(BASE_GAME_HOUR_MS), pdTRUE, nullptr, onHourTimer);
    xTimerStart(hourTimer, 0);

    // [MODUL 1] Dual-Core SMP Task Pinning
    xTaskCreatePinnedToCore(taskNetworkMesh,   "NetMesh",   6144, nullptr, 3, nullptr, 0);
    xTaskCreatePinnedToCore(taskHttpApi,       "HttpApi",   6144, nullptr, 3, nullptr, 0);
    xTaskCreatePinnedToCore(taskSupabaseCloud, "Supabase",  6144, nullptr, 1, nullptr, 0);

    xTaskCreatePinnedToCore(taskCityEngine,    "CityEngine",6144, nullptr, 2, nullptr, 1);
    xTaskCreatePinnedToCore(taskSensorLandA,   "SensorA",   3072, nullptr, 2, nullptr, 1);

#if ENABLE_BLE_MAYOR_BOOST
    xTaskCreatePinnedToCore(taskBleMayor,      "BleMayor",  4096, nullptr, 1, nullptr, 1);
#endif
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
