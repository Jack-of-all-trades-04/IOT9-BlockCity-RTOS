#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "esp_camera.h"
#include "img_converters.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"

#include "board_mapper.h"
#include "city_logic.h"
#include "city_protocol.h"
#include "fomo_config.h"
#include "pin_config.h"
#include "secrets.h"

#if USE_EDGE_IMPULSE_FOMO
#include <Novanest-project-1_inferencing.h>
#include "edge-impulse-sdk/dsp/image/image.hpp"
#endif

// ============================================================================
// BlockCity RTOS v2 — ESP32-CAM Overhead 22x23 Vision & Dataset Capture Node
// ============================================================================

static WebServer camServer(80);
static WiFiUDP discoveryUdp;
static constexpr uint16_t DISCOVERY_UDP_PORT = 4210;
static char masterHost[40] = MASTER_HTTP_HOST;
static uint16_t masterPort = MASTER_HTTP_PORT;
static SemaphoreHandle_t camMutex = nullptr;
#if USE_TWO_FRAME_FILTER
static TwoFrameFilter frameFilter;
#endif
static String lastDetectionsJson = "{\"objects\":[],\"timingMs\":0}";
static uint8_t softFillDuty = CAM_SOFT_FILL_DUTY;
static bool cameraReady = false;

static void checkMasterDiscovery() {
    int pktSize = discoveryUdp.parsePacket();
    if (pktSize > 0 && pktSize < 64) {
        char buf[64];
        int n = discoveryUdp.read(buf, sizeof(buf) - 1);
        buf[n > 0 ? n : 0] = '\0';
        if (strncmp(buf, "BLOCKCITY_MASTER:", 17) == 0) {
            uint16_t newPort = static_cast<uint16_t>(atoi(buf + 17));
            if (newPort == 0) newPort = MASTER_HTTP_PORT;
            String newIp = discoveryUdp.remoteIP().toString();
            if (newIp != masterHost || newPort != masterPort) {
                snprintf(masterHost, sizeof(masterHost), "%s", newIp.c_str());
                masterPort = newPort;
                Serial.printf("[CAM] Auto-discovered ESP32-1 Master at http://%s:%u\n", masterHost, masterPort);
            }
        }
    }
}

#if USE_EDGE_IMPULSE_FOMO
static uint8_t* eiRgbBuf = nullptr;
static size_t eiRgbBufLen = 0;

static int eiGetFeatureData(size_t offset, size_t length, float* outPtr) {
    size_t pixelIx = offset * 3;
    for (size_t i = 0; i < length; i++) {
        // Swap BGR to RGB due to esp32-camera fmt2rgb888 byte order
        uint8_t b = eiRgbBuf[pixelIx + 0];
        uint8_t g = eiRgbBuf[pixelIx + 1];
        uint8_t r = eiRgbBuf[pixelIx + 2];
        outPtr[i] = static_cast<float>((r << 16) | (g << 8) | b);
        pixelIx += 3;
    }
    return 0;
}
#endif

static bool initCamera() {
    pinMode(PWDN_GPIO_NUM, OUTPUT);
    digitalWrite(PWDN_GPIO_NUM, HIGH);
    delay(100);
    digitalWrite(PWDN_GPIO_NUM, LOW);
    delay(100);

    camera_config_t config = {};
    config.ledc_channel  = LEDC_CHANNEL_0;
    config.ledc_timer    = LEDC_TIMER_0;
    config.pin_d0        = Y2_GPIO_NUM;
    config.pin_d1        = Y3_GPIO_NUM;
    config.pin_d2        = Y4_GPIO_NUM;
    config.pin_d3        = Y5_GPIO_NUM;
    config.pin_d4        = Y6_GPIO_NUM;
    config.pin_d5        = Y7_GPIO_NUM;
    config.pin_d6        = Y8_GPIO_NUM;
    config.pin_d7        = Y9_GPIO_NUM;
    config.pin_xclk      = XCLK_GPIO_NUM;
    config.pin_pclk      = PCLK_GPIO_NUM;
    config.pin_vsync     = VSYNC_GPIO_NUM;
    config.pin_href      = HREF_GPIO_NUM;
    config.pin_sccb_sda  = SIOD_GPIO_NUM;
    config.pin_sccb_scl  = SIOC_GPIO_NUM;
    config.pin_pwdn      = PWDN_GPIO_NUM;
    config.pin_reset     = RESET_GPIO_NUM;
    config.xclk_freq_hz  = 10000000;
    config.sccb_i2c_port = 0;
    // PIXFORMAT_JPEG matches exact Edge Impulse training captures and fast /capture.jpg serving
    config.pixel_format  = PIXFORMAT_JPEG;
    config.frame_size    = FRAMESIZE_240X240;
    config.jpeg_quality  = 12;
    config.fb_count      = psramFound() ? 2 : 1;
    config.fb_location   = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
    config.grab_mode     = CAMERA_GRAB_LATEST;

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("[CAM] Camera init failed: 0x%x\n", err);
        return false;
    }
    sensor_t* s = esp_camera_sensor_get();
    if (s) {
        s->set_brightness(s, 0);
        s->set_contrast(s, 1);
        s->set_saturation(s, 1);
    }
    Serial.printf("[CAM] OV2640 ready (PSRAM=%s)\n", psramFound() ? "YES" : "NO");
    return true;
}

static String serializeDetections(const VisionDetection* objs, int count, uint32_t timingMs) {
    JsonDocument doc;
    doc["timingMs"] = timingMs;
    JsonArray arr = doc["objects"].to<JsonArray>();
    for (int i = 0; i < count; ++i) {
        JsonObject o = arr.add<JsonObject>();
        o["type"] = buildingTypeToName(objs[i].type);
        o["gx"]   = objs[i].gx;
        o["gy"]   = objs[i].gy;
        o["conf"] = objs[i].conf;
    }
    String payload;
    serializeJson(doc, payload);
    return payload;
}

static void postVisionFrame(const VisionDetection* objs, int count, uint32_t timingMs) {
    String payload = serializeDetections(objs, count, timingMs);
    if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        lastDetectionsJson = payload;
        xSemaphoreGive(camMutex);
    }

    if (WiFi.status() != WL_CONNECTED) {
        static uint32_t lastReconnectMs = 0;
        if (millis() - lastReconnectMs > 10000) {
            lastReconnectMs = millis();
            Serial.printf("[CAM] Wi-Fi not connected (SSID=%s); skipping POST to %s:%u, reconnecting...\n",
                          WIFI_SSID, masterHost, masterPort);
            WiFi.reconnect();
        }
        return;
    }

    checkMasterDiscovery();

    HTTPClient http;
    String url = String("http://") + masterHost + ":" + String(masterPort) + "/api/vision";
    http.begin(url);
    http.setConnectTimeout(3000);
    http.setTimeout(4000);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(payload);
    if (code <= 0) {
        IPAddress mdnsIp = MDNS.queryHost("blockcity", 800);
        if (mdnsIp != IPAddress(0, 0, 0, 0) && mdnsIp.toString() != masterHost) {
            snprintf(masterHost, sizeof(masterHost), "%s", mdnsIp.toString().c_str());
            Serial.printf("[CAM] Updated Master IP via mDNS: http://%s:%u\n", masterHost, masterPort);
        }
    }
    Serial.printf("[CAM] POST %d objs to %s:%u (%lums) -> HTTP %d\n",
                  count, masterHost, masterPort, static_cast<unsigned long>(timingMs), code);
    http.end();
}

static void handleRoot() {
    static const char HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8" />
  <title>BlockCity RTOS v2 — ESP32-CAM 22x23 FOMO Monitor</title>
  <style>
    body { font-family: Arial, sans-serif; background: #0f172a; color: #f8fafc; text-align: center; margin: 20px; }
    .stage { position: relative; display: inline-block; border: 2px solid #38bdf8; }
    img { display: block; width: 480px; height: 480px; }
    .land-a { position: absolute; left: 2%; top: 2%; width: 96%; height: 50%; border: 2px dashed #22c55e; color: #22c55e; font-weight: bold; font-size: 13px; box-sizing: border-box; pointer-events: none; text-align: left; padding: 6px; }
    .land-b { position: absolute; left: 2%; top: 52%; width: 96%; height: 46%; border: 2px dashed #eab308; color: #eab308; font-weight: bold; font-size: 13px; box-sizing: border-box; pointer-events: none; text-align: left; padding: 6px; }
    .controls { margin-top: 14px; display: flex; gap: 10px; justify-content: center; flex-wrap: wrap; align-items: center; }
    button, a.btn { background: #0284c7; color: white; border: none; padding: 8px 14px; border-radius: 6px; cursor: pointer; text-decoration: none; font-size: 14px; }
    pre { max-width: 520px; margin: 14px auto; background: #1e293b; padding: 10px; border-radius: 8px; text-align: left; font-size: 12px; overflow-x: auto; }
  </style>
</head>
<body>
  <h2>BlockCity RTOS v2 — 22x23 Overhead FOMO & Alignment</h2>
  <div class="stage">
    <img id="preview" src="/capture.jpg" alt="Camera Frame" />
    <div class="land-a">LAND A (Rows 0..11)</div>
    <div class="land-b">LAND B (Rows 12..22)</div>
  </div>
  <div class="controls">
    <button onclick="refreshImg()">Refresh Frame + Detections</button>
    <a class="btn" id="dl" href="/capture.jpg" download="blockcity_sample.jpg">Download Sample JPEG</a>
    <label>Flash Fill LED (<span id="fval">12</span>/255): <input type="range" min="0" max="255" value="12" oninput="document.getElementById('fval').textContent=this.value" onchange="fetch('/flash?duty='+this.value)"></label>
  </div>
  <pre id="det">Loading FOMO detections...</pre>
  <script>
    async function refreshImg() {
      const ts = Date.now();
      document.getElementById('preview').src = '/capture.jpg?t=' + ts;
      document.getElementById('dl').href = '/capture.jpg?t=' + ts;
      document.getElementById('dl').download = 'capture_' + ts + '.jpg';
      try {
        const r = await fetch('/detections');
        document.getElementById('det').textContent = JSON.stringify(await r.json(), null, 2);
      } catch (_) {}
    }
    refreshImg();
  </script>
</body>
</html>
)rawliteral";
    camServer.send_P(200, "text/html", HTML);
}

static void handleCaptureJpg() {
    if (!cameraReady) {
        camServer.send(503, "text/plain", "Camera not ready");
        return;
    }
    if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        camServer.send(503, "text/plain", "Camera busy");
        return;
    }
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) {
        xSemaphoreGive(camMutex);
        camServer.send(500, "text/plain", "Capture failed");
        return;
    }

    camServer.sendHeader("Content-Disposition", "inline; filename=capture.jpg");
    camServer.send_P(200, "image/jpeg", reinterpret_cast<const char*>(fb->buf), fb->len);
    esp_camera_fb_return(fb);
    xSemaphoreGive(camMutex);
}

static void handleDetections() {
    String snap;
    if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        snap = lastDetectionsJson;
        xSemaphoreGive(camMutex);
    } else {
        snap = "{\"objects\":[]}";
    }
    camServer.send(200, "application/json", snap);
}

static void handleFlashDuty() {
    if (camServer.hasArg("duty")) {
        int val = camServer.arg("duty").toInt();
        softFillDuty = static_cast<uint8_t>(constrain(val, 0, 255));
        ledcWrite(CAM_FLASH_LED, softFillDuty);
    }
    camServer.send(200, "text/plain", String(softFillDuty));
}

static void handleInject() {
    if (!camServer.hasArg("type") || !camServer.hasArg("gx") || !camServer.hasArg("gy")) {
        camServer.send(400, "text/plain", "Usage: POST /inject?type=rumah&gx=5&gy=5");
        return;
    }
    VisionDetection d{};
    d.type = buildingNameToType(camServer.arg("type").c_str());
    d.gx = static_cast<uint8_t>(constrain(camServer.arg("gx").toInt(), 0, GRID_COLS - 1));
    d.gy = static_cast<uint8_t>(constrain(camServer.arg("gy").toInt(), 0, GRID_ROWS - 1));
    d.conf = 1.0f;
    postVisionFrame(&d, 1, 0);
    camServer.send(200, "application/json", "{\"ok\":true}");
}

static void taskWebServer(void* pv) {
    (void)pv;
    for (;;) {
        checkMasterDiscovery();
        camServer.handleClient();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void taskVisionInference(void* pv) {
    (void)pv;
    for (;;) {
#if CAM_MODE == CAM_OPERATING_MODE_CAPTURE || !USE_EDGE_IMPULSE_FOMO
        vTaskDelay(pdMS_TO_TICKS(500));
#else
        if (cameraReady && xSemaphoreTake(camMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
            camera_fb_t* fb = esp_camera_fb_get();
            bool decoded = false;
            size_t fbW = 0, fbH = 0;

            if (fb) {
                fbW = fb->width;
                fbH = fb->height;
                size_t needed = fbW * fbH * 3;
                if (!eiRgbBuf || eiRgbBufLen < needed) {
                    eiRgbBuf = static_cast<uint8_t*>(ps_malloc(needed));
                    eiRgbBufLen = eiRgbBuf ? needed : 0;
                }
                if (eiRgbBuf && fmt2rgb888(fb->buf, fb->len, fb->format, eiRgbBuf)) {
                    decoded = true;
                }
                esp_camera_fb_return(fb);
            }
            xSemaphoreGive(camMutex);

            if (decoded) {
                if (fbW != EI_CLASSIFIER_INPUT_WIDTH || fbH != EI_CLASSIFIER_INPUT_HEIGHT) {
                    ei::image::processing::crop_and_interpolate_rgb888(
                        eiRgbBuf, static_cast<int>(fbW), static_cast<int>(fbH),
                        eiRgbBuf, EI_CLASSIFIER_INPUT_WIDTH, EI_CLASSIFIER_INPUT_HEIGHT);
                }

                ei::signal_t signal;
                signal.total_length = EI_CLASSIFIER_INPUT_WIDTH * EI_CLASSIFIER_INPUT_HEIGHT;
                signal.get_data = &eiGetFeatureData;

                VisionDetection raw[MAX_BUILDINGS];
                VisionDetection dedup[MAX_BUILDINGS];
                VisionDetection stable[MAX_BUILDINGS];
                int rawCount = 0;
                uint32_t timingMs = 0;

                ei_impulse_result_t result = {0};
                if (run_classifier(&signal, &result, false) == EI_IMPULSE_OK) {
                    timingMs = static_cast<uint32_t>(result.timing.dsp + result.timing.classification);
                    for (size_t ix = 0; ix < result.bounding_boxes_count && rawCount < MAX_BUILDINGS; ix++) {
                        auto bb = result.bounding_boxes[ix];
                        if (bb.value >= 0.30f) {
                            Serial.printf("[FOMO-RAW] %s (%.2f) x=%u y=%u w=%u h=%u\n",
                                          bb.label, bb.value, bb.x, bb.y, bb.width, bb.height);
                        }
                        if (bb.value < FOMO_CONFIDENCE_THRESHOLD) continue;
                        float cx = (bb.x + bb.width * 0.5f) / EI_CLASSIFIER_INPUT_WIDTH;
                        float cy = (bb.y + bb.height * 0.5f) / EI_CLASSIFIER_INPUT_HEIGHT;
                        uint8_t gx = 0, gy = 0;
                        BuildingType bt = buildingNameToType(bb.label);
                        if (bt != BLDG_NONE && mapNormToGrid(cx, cy, gx, gy)) {
                            raw[rawCount++] = {bt, gx, gy, bb.value};
                        }
                    }
                }

                int dedupCount = deduplicateDetections(raw, rawCount, dedup, MAX_BUILDINGS);
#if USE_TWO_FRAME_FILTER
                int stableCount = frameFilter.filter(dedup, dedupCount, stable, MAX_BUILDINGS);
                postVisionFrame(stable, stableCount, timingMs);
#else
                postVisionFrame(dedup, dedupCount, timingMs);
#endif
            }
        }
        vTaskDelay(pdMS_TO_TICKS(VISION_SCAN_INTERVAL_MS));
#endif
    }
}

void setup() {
#if DISABLE_BROWNOUT_DETECTOR
    WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
#endif

    pinMode(CAM_FLASH_LED, OUTPUT);
    digitalWrite(CAM_FLASH_LED, LOW);

    Serial.begin(115200);
    delay(500);
    Serial.printf("\n[CAM] Booting BlockCity RTOS v2 ESP32-CAM... (PSRAM=%s, FreeHeap=%lu)\n",
                  psramFound() ? "YES" : "NO",
                  static_cast<unsigned long>(ESP.getFreeHeap()));

    camMutex = xSemaphoreCreateMutex();
    cameraReady = initCamera();

    ledcAttachChannel(CAM_FLASH_LED, PWM_FREQ_HZ, PWM_RES_BITS, CAM_FLASH_LEDC_CHANNEL);
    ledcWrite(CAM_FLASH_LED, 0);

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_17dBm);
    delay(200);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.printf("[CAM] Connecting to Wi-Fi %s", WIFI_SSID);
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[CAM] IP: http://%s/\n", WiFi.localIP().toString().c_str());
        MDNS.begin("blockcity-cam");
        discoveryUdp.begin(DISCOVERY_UDP_PORT);
        IPAddress mdnsIp = MDNS.queryHost("blockcity", 1000);
        if (mdnsIp != IPAddress(0, 0, 0, 0)) {
            snprintf(masterHost, sizeof(masterHost), "%s", mdnsIp.toString().c_str());
            Serial.printf("[CAM] Resolved blockcity.local -> %s\n", masterHost);
        }
    } else {
        Serial.println("[CAM] Wi-Fi timeout — check secrets.h");
    }

    ledcWrite(CAM_FLASH_LED, softFillDuty);

    camServer.on("/", HTTP_GET, handleRoot);
    camServer.on("/capture.jpg", HTTP_GET, handleCaptureJpg);
    camServer.on("/detections", HTTP_GET, handleDetections);
    camServer.on("/flash", HTTP_GET, handleFlashDuty);
    camServer.on("/inject", HTTP_POST, handleInject);
    camServer.begin();

    xTaskCreatePinnedToCore(taskWebServer, "CamWeb", 4096, nullptr, 2, nullptr, 0);
    xTaskCreatePinnedToCore(taskVisionInference, "CamFOMO", 16384, nullptr, 2, nullptr, 1);
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
