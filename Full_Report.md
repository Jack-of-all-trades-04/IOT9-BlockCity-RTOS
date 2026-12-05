# Full_Report.md — BlockCity RTOS v2: Technical Report, System Status & Deployment Manual

**Project Title:** BlockCity RTOS: A Tangible Smart City Simulation Using ESP-MESH, Edge Vision, and Node-RED 3D Twin  
**Repository:** [IOT9-BlockCity-RTOS](https://github.com/Jack-of-all-trades-04/IOT9-BlockCity-RTOS) (`PUBLIC`, branch `main`)  
**Last Verified:** December 5, 2026

---

## 1. Project Status Dashboard

| Subsystem | Current Status | Hardware / Endpoint | Verification Evidence |
| :--- | :--- | :--- | :--- |
| **ESP32-1 (`block_a` — Land A Master)** | **Live & Verified (PR #1 `285c1f2` + NimBLE)** | `COM7` / `192.168.137.116:8080` | RAM `19.6%` (`64,340 B`), Flash `68.6%` (`2,156,891 B`). Live `GET /api/state` confirmed `money=1000`, `blockBOnline=true`, `BlockCityMesh` Ch 1 (`10.31.57.1:5555`). |
| **ESP32-2 (`block_b` — Land B Leaf)** | **Flashed & Verified Live** | `COM3` (CP210x) | RAM `16.0%` (`52,384 B`), Flash `51.8%` (`1,629,363 B`). Boots into `[LAND_B] LOCKED: Power-save standby (CPU 80MHz)`, auto-detects `BlockCityMesh` on Ch 1 with **0 scan errors**. |
| **ESP32-CAM (`esp32_cam` — 7-Class FOMO)** | **Flashed & Verified Live (`200 ms` loop)** | `COM9` / `192.168.137.179` | RAM `21.2%` (`69,360 B`), Flash `46.6%` (`1,465,801 B`). Live `/detections` confirmed `hutan (0.61)`, `gedung (0.95)`, `pabrik (0.77)`, `rumah (0.86)` at `timingMs: 6489`, soft fill `25/255`, global `monitor_rts/dtr=0`. |
| **Edge Impulse FOMO Model** | **`v3 (160×160 int8)` Trained (84/20 split)** | `raw_data/batch_2/` & `lib/Novanest-project-1_inferencing` | **v3 Winner:** `Macro F1 = 0.879`, `non_bg F1 = 0.864`, **`Recall = 93.7%`**, `0` cross-class errors (deploy v3 Arduino zip into `lib/` before final flash). |
| **Node-RED 3D Web Twin & Dashboard 2.0** | **Deployed & Verified Live (`0.6 s` poll)** | `http://localhost:1880/blockcity` & `/dashboard` | `GET /blockcity` (`HTTP 200`), `GET /dashboard/telemetry` (`HTTP 200`), `POST /api/cmd` verified against ESP32-1 via `global.set('esp32Url')`. |
| **Supabase PostgreSQL (v2 Schema)** | **Live & Verified** | `oxnijotqkrunpjbovpnm.supabase.co` | `GET /rest/v1/city_telemetry?limit=1` returned `HTTP 200 OK` (row `id: 1` present) with `sb_publishable_*` `apikey` auth + SQL `GRANT`s. |
| **Host C++17 Unit Tests** | **Passing** | `test/test_city_logic.cpp` | **6 / 6 test suites passed** (7 buildings, `22×23` mapping, `TwoFrameFilter`, climate/blackout/anarchy penalties, monthly events). |
| **Course Report `.docx` + Photos** | **Completed & Illustrated (`0` placeholders)** | `docs/IOT9-BlockCity-RTOS_Report.docx` | Populated via `scripts/fill_report.py` with 4 engineering diagrams (`docs/figures/`), 7 tables, and all 5 physical hardware photos (`docs/Foto_Sisi_*.jpeg`); needs group names/NPMs and PDF export. |

---

## 2. GitHub PR #1 Analysis & Firmware Bug Fixes

### 2.1 Upstream PR #1 (`285c1f2` / `a23b48e` by `GanendrPratama`)
Pulling `origin/main` resolved two critical runtime failures on ESP32-1:
1. **`lwIP` Core-Lock Boot Crash (`assert failed: xQueueSemaphoreTake queue.c:1709`):**
   - *Root Cause:* `taskHttpApi` (`WebServer::begin()`) and `taskBleMayor` started before `mesh.init()` initialized `lwIP`'s core lock.
   - *Fix:* Added `netStackReady = true;` right after `mesh.init()` + `mesh.setContainsRoot(true)` and gated both tasks on `netStackReady`.
2. **Bluedroid OOM & Supabase TLS Heap Exhaustion:**
   - *Root Cause:* Stock `BLE` (Bluedroid) failed `bta_sys_init` with ~66 KB free heap alongside `AlteriomPainlessMesh` + Wi-Fi AP/STA, starving `WiFiClientSecure` (~40 KB TLS).
   - *Fix:* Switched to `h2zero/NimBLE-Arduino @ ^2.3.0` (`lib_ignore = BLE`), reclaiming ~50 KB heap and shrinking `block_a` Flash from `80.8%` to **`68.6%`**. Added `radioHeapMutex` so `NimBLEDevice::init()/deinit(true)` and TLS never occupy heap simultaneously, shrunk queues (`16→8`, `12→4`), and added TLS diagnostics.

### 2.2 Additional Fixes Applied & Verified on Live Hardware
1. **ESP32-2 (`block_b`) Mesh Scan Loop (`scan could not start, retrying in 15 s` on `COM3`):**
   - *Root Cause:* Calling `esp_wifi_set_ps(WIFI_PS_MAX_MODEM)` or `WIFI_PS_MIN_MODEM` breaks `WiFi.scanNetworks(true)` in `WIFI_AP_STA` mode on Arduino Core 3.3.12, and hardcoded channel `1` prevented following a router channel change. Also, `460800` baud upload on `COM3` dropped after stub upload (`Unable to verify flash chip connection`).
   - *Fix ([main_block_b.cpp](src/block_b/main_block_b.cpp), [platformio.ini](platformio.ini)):* Initialized `mesh.init(..., WIFI_AP_STA, 0)` (auto-detect root channel), kept `esp_wifi_set_ps(WIFI_PS_NONE)`, implemented **Module 8 Power Management** via **CPU Frequency Scaling** (`setCpuFrequencyMhz(80)` locked / `240` unlocked), and pinned `upload_speed = 115200`. Verified live on `COM3`: `Mesh channel auto-detected: 1` with **0 scan errors**.
2. **ESP32-CAM (`esp32_cam`) Wi-Fi Reconnect ([main_cam.cpp](src/esp32_cam/main_cam.cpp)):**
   - Added `WiFi.setAutoReconnect(true)` and periodic 10s `WiFi.reconnect()` logging when `"PCNA"` is offline so ESP32-CAM recovers automatically once the hotspot starts.
3. **Wired External LEDs Glare Protection (`GPIO 25` & `GPIO 26`):**
   - Because external LEDs are physically wired while `ENABLE_SUN_LEDS` is `0`, `setup()` on both `block_a` and `block_b` drives `GPIO 25` and `GPIO 26` `OUTPUT LOW` so floating pins never dimly trigger NPN transistors and glare out the ESP32-CAM.

---

## 3. System Architecture & 10/10 Syllabus Alignment

```text
  [22x23 LEGO Baseplate]
   ├── Top (Rows 0..11): Land A ──(DHT11 GPIO21, MQ-02 GPIO34)──► ESP32-1 (COM7, Mesh Root, Core0/1 RTOS, NimBLE, NVS)
   ├── Bot (Rows 12..22): Land B ─(DHT11 GPIO21, MQ-02 GPIO34)──► ESP32-2 (COM3, Mesh Leaf, CPU 80/240MHz Power Mgmt)
   └── Overhead Rig (~40cm) ─────────────────────────────────────► ESP32-CAM (COM9, OV2640 + 160x160 FOMO)
                                                                       │ HTTP POST /api/vision
                                                                       ▼
  [Supabase PostgreSQL] ◄── HTTPS PostgREST (Core 0, radioHeapMutex) ── ESP32-1 (:8080 HTTP + CORS)
                                                                       ▲
                                                    HTTP Poll + Cmds   │
                                                                       ▼
                                                            Node-RED (:1880)
                                                 ├── /blockcity  (Three.js 3D Web Twin + 24h Sky)
                                                 └── /dashboard  (Dashboard 2.0 Sensor Charts)
```

| Syllabus Module | Implementation |
| :--- | :--- |
| **1. SMP Dual-Core** | `xTaskCreatePinnedToCore`: `NetMesh`, `HttpApi`, `Supabase` on Core 0; `CityEngine`, `SensorA`, `BleMayor` on Core 1 |
| **2. Task Management** | Priority hierarchy: Mesh/HTTP (`3`) > CityEngine/Sensors (`2`) > Supabase/NimBLE (`1`) |
| **3. Memory & Queues** | `visionQueue`, `meshRxQueue`, `meshTxQueue`, `supabaseQueue` + PSRAM `eiRgbBuf` on ESP32-CAM |
| **4. Deadlock & Sync** | `cityMutex` (200 ms timeout) + `radioHeapMutex` serializing NimBLE and TLS |
| **5. Software Timers** | Dynamic `xTimerCreate("HourTick", ...)` switching `60s / 10s / 5s` per hour via `xTimerChangePeriod` |
| **6. Bluetooth / BLE** | `NimBLEDevice` periodic 2s scan for `MayorPhone` (`RSSI > -75 dBm`, `+10%` income boost) |
| **7. Wi-Fi & HTTP/S** | `WebServer` `:8080` (`/api/state`, `/api/vision`, `/api/command`) + `WiFiClientSecure` PostgREST |
| **8. Power Mgmt** | `setCpuFrequencyMhz(80)` standby on ESP32-2 while Land B is locked; scales to `240 MHz` on `UNLOCK_BLOCK_B` |
| **9. IoT Platform** | Node-RED bridge serving Three.js 3D City (`/blockcity`) and Dashboard 2.0 (`/dashboard`) |
| **10. ESP-MESH** | `AlteriomPainlessMesh` links ESP32-1 (Root) & ESP32-2 (Leaf) on `BlockCityMesh:5555` |

---

## 4. Hardware Wiring & Pinout (`include/pin_config.h`)

Both **ESP32-1 (Land A)** and **ESP32-2 (Land B)** use identical pin assignments:

| Peripheral | Pin / Signal | ESP32 GPIO | Wiring & Notes |
| :--- | :--- | :--- | :--- |
| **DHT11** | `DATA` | `GPIO 21` | `VCC → 3.3V`, `GND → GND` (`4.7k–10kΩ` pull-up if bare 4-pin module) |
| **MQ-02 Gas** | `AO` | `GPIO 34` (`ADC1_CH6`) | `VCC → 5V`, `GND → GND`. **Divider mandatory:** `AO → 1kΩ → GPIO34 → 2kΩ → GND` (`≤3.33V`) |
| **Status LED** | Onboard | `GPIO 2` | Heartbeat on Land A; lock blink / solid ON on Land B |
| **Wake Button** | Switch | `GPIO 33` | Land B manual `HELLO_EXPANSION` trigger (`INPUT_PULLUP`, switch to `GND`) |
| **Wired LEDs (Postponed)** | White / Yellow | `GPIO 25` / `GPIO 26` | Kept `OUTPUT LOW` in firmware (`ENABLE_SUN_LEDS 0`) so lights stay off during FOMO capture |

> **USB Flash Note (`COM7`):** If `esptool` reports `Wrong boot mode detected (0x13)`, hold the **BOOT** button on ESP32-1 while `Connecting...` prints, then release once `Writing at 0x00010000...` begins.

---

## 5. Game Economy, 7-Building Ruleset & Environmental Equations

- **Starter State:** `Rp 1,000`, `10` Population (`MaxPop = 10`), `70%` Happiness, `Land A (rows 0..11)` active, `Land B (rows 12..22)` locked (`Rp 1,500` to unlock).
- **Clock:** `24 hrs/day`, `30 days/month` (`1× = 60s/hr`, `6× = 10s/hr`, `12× = 5s/hr`).

| Building ID | Grid Size | Cost | Requirement | Hourly / Daily Effect |
| :--- | :--- | :--- | :--- | :--- |
| `rumah` | `2×2` | `Rp 200` | — | `+10 MaxPop`, `+5` move-in, `+1 Pop/day`, `-1 Energy/hr` |
| `pltn` | `2×2` | `Rp 300` | — | `+10 Energy/hr` (`-40%` under extreme climate) |
| `sungai` | `4×2` | `Rp 100` | — | `-2 Pollution/hr`, `+3 Happiness/hr` |
| `hutan` | `2×1` | `Rp 100` | — | `-4 Pollution/hr`, `+1 Happiness/hr` |
| `pabrik` | `4×2` | `Rp 300` | `>=10 Pop / unit` | `+Rp 100/hr`, `+5 Pollution/hr`, `-5 Energy/hr` |
| `gedung` | `4×2` | `Rp 1,000` | — | `+50 MaxPop`, `+15` move-in, `+5 Pop/day`, `+Rp 50/hr`, `-10 Energy/hr` |
| `patung_merdeka` | `8×2` | `Rp 5,000` | `>=50 Pop` | `+20 Happiness/hr` |

---

## 6. Complete Live Demo Runbook (Why It Wasn't Connecting & How to Turn It On)

1. **Turn on the `"PCNA"` Wi-Fi Hotspot (`Qwerty05*`) and connect this laptop to `"PCNA"`** (right now the laptop is on `HotSpot - UI` while `"PCNA"` is off, so ESP32-1 and ESP32-CAM cannot join the router subnet).
2. **Flash the latest `block_a` patch onto `COM7`** *(hold **BOOT** on ESP32-1 when `Connecting...` prints)*:
   ```powershell
   pio run -e block_a -t upload --upload-port COM7
   pio device monitor -e block_a -p COM7
   ```
   Copy the STA IP printed in `[NET] Wi-Fi connected! Master API: http://<ESP32_1_IP>:8080/api/state`.
3. **Update `MASTER_HTTP_HOST` & Re-flash ESP32-CAM (`COM9`):**
   - Put `<ESP32_1_IP>` (the `"PCNA"` STA IP, **not** `10.31.57.1` which is the Mesh SoftAP IP!) into `MASTER_HTTP_HOST` inside `include/secrets.h`, then run:
   ```powershell
   pio run -e esp32_cam -t upload --upload-port COM9
   ```
4. **Point Node-RED to ESP32-1 & Open 3D Web Twin:**
   - Open `http://localhost:1880/` → double-click **"Set ESP32-1 URL"** → change to `http://<ESP32_1_IP>:8080` → **Deploy**.
   - Open **`http://localhost:1880/blockcity`** (confirm badge switches to **`ESP32-1 Live`**) and **`http://localhost:1880/dashboard`**.
5. **Finalize Course Report PDF:**
   - Fill group member names, student IDs (NPM), and class code in `docs/IOT9-BlockCity-RTOS_Report.docx` (already embedded with schematic, flowchart, FOMO v3 charts, and all 5 physical hardware photos), export `.pdf`, commit, and push (**never force push**).
