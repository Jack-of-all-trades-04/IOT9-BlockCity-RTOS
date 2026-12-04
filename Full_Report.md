# Full_Report.md — BlockCity RTOS v2: Technical Report, System Status & Deployment Manual

**Project Title:** BlockCity RTOS: A Tangible Smart City Simulation Using ESP-MESH, Edge Vision, and Node-RED 3D Twin  
**Repository:** [IOT9-BlockCity-RTOS](https://github.com/Jack-of-all-trades-04/IOT9-BlockCity-RTOS) (`PUBLIC`, branch `main`)  
**Last Verified:** December 4, 2026

---

## 1. Project Status Dashboard

| Subsystem | Current Status | Hardware / Endpoint | Verification Evidence |
| :--- | :--- | :--- | :--- |
| **ESP32-1 (`block_a` — Land A Master)** | **Compiled (`285c1f2` + patch); waiting physical `BOOT` button flash on `COM7`** | `COM7` (CP210x) | RAM `19.6%` (`64,340 B`), Flash `68.6%` (`2,156,891 B`). Auto-reset hit `Wrong boot mode (0x13)` on `COM7`; requires holding `BOOT` button during upload. |
| **ESP32-2 (`block_b` — Land B Leaf)** | **Flashed & Verified Live** | `COM3` (CP210x) | RAM `16.0%` (`52,384 B`), Flash `51.8%` (`1,629,363 B`). Boots cleanly into `BlockCityMesh` (`10.233.97.1:5555`) + `[LAND_B] LOCKED` standby with 0 mesh scan errors. |
| **ESP32-CAM (`esp32_cam` — 7-Class FOMO)** | **Flashed & Verified Live** | `COM9` (CH340) | RAM `21.2%` (`69,360 B`), Flash `46.6%` (`1,465,297 B`). Boots cleanly: `OV2640 ready (PSRAM=YES, FreeHeap=248296)`, connecting to `PCNA`. |
| **Edge Impulse FOMO Model** | **Trained & Embedded (`160×160` int8)** | `lib/Novanest-project-1_inferencing` | `Macro F1 = 0.793`, `non_background F1 = 0.779` (`Recall 81.5%`, `Precision 74.6%`), **`0` inter-class errors** across all 7 classes + `TwoFrameFilter`. |
| **Node-RED 3D Web Twin & Dashboard 2.0** | **Deployed & Running Locally** | `http://localhost:1880/blockcity` & `/dashboard` | `GET /blockcity` (`HTTP 200`), `GET /dashboard/telemetry` (`HTTP 200`), `POST /api/cmd` verified (`BUY rumah` / `RESET`). Currently in Simulator fallback until ESP32-1 is on `"PCNA"`. |
| **Supabase PostgreSQL (v2 Schema)** | **Live & Verified** | `oxnijotqkrunpjbovpnm.supabase.co` | `GET /rest/v1/city_telemetry?limit=1` returned `HTTP 200 OK` (row `id: 1` present) with `sb_publishable_*` `apikey` auth + SQL `GRANT`s. |
| **Host C++17 Unit Tests** | **Passing** | `test/test_city_logic.cpp` | **6 / 6 test suites passed** (covering 7 buildings, `22×23` mapping, `TwoFrameFilter`, climate/blackout/anarchy penalties, and monthly events). |
| **Course Report `.docx`** | **Populated (needs team names/photos & PDF export)** | `docs/IOT9-BlockCity-RTOS_Report.docx` | `0` leftover `Lorem ipsum` placeholders; add student names/NPMs, wiring schematic, and live photos, then export `.pdf`. |

---

## 2. GitHub PR #1 Analysis & Firmware Bug Fixes

### 2.1 Upstream PR #1 (`285c1f2` / `a23b48e` by `GanendrPratama`)
Pulling `origin/main` resolved two critical runtime failures observed on ESP32-1 hardware:
1. **`lwIP` Core-Lock Boot Crash (`assert failed: xQueueSemaphoreTake queue.c:1709`):**
   - *Root Cause:* `taskHttpApi` (`Core 0`) called `masterHttpServer.begin()` and `taskBleMayor` (`Core 1`) initialized BLE concurrently with `taskNetworkMesh` before `mesh.init()` finished initializing the Wi-Fi / `lwIP` TCP/IP lock.
   - *Fix:* Added `static volatile bool netStackReady = false;` set immediately after `mesh.init()` + `mesh.setContainsRoot(true)`. Both `taskHttpApi` and `taskBleMayor` wait on `netStackReady` before touching sockets or radios.
2. **Bluedroid OOM & Supabase TLS Heap Exhaustion:**
   - *Root Cause:* Stock ESP32 `BLE` (Bluedroid) failed `bta_sys_init` (`StoreProhibited`) with ~66 KB free heap alongside `AlteriomPainlessMesh` + Wi-Fi AP/STA, leaving insufficient contiguous heap for a ~40 KB `WiFiClientSecure` TLS handshake.
   - *Fix:* Replaced `BLE` (`lib_ignore = BLE`) with `h2zero/NimBLE-Arduino @ ^2.3.0` (`NimBLE-Arduino@2.6.0` installed), cutting `block_a` Flash from `80.8%` to **`68.6%`** and reclaiming ~50 KB heap. Added `radioHeapMutex` so `NimBLEDevice::init()`/`deinit(true)` (~20 KB during 2s scans) and `WiFiClientSecure` TLS (~40 KB) never reside in RAM simultaneously, plus shrunk queue depths (`meshRxQueue`/`meshTxQueue` `16→8`, `supabaseQueue` `12→4`) and added TLS diagnostic logging.

### 2.2 Additional Fixes Applied After Pulling PR #1
1. **ESP32-2 (`block_b`) Mesh Scan Loop (`not start, retrying in 15 s` on `COM3`):**
   - *Root Cause:* `setup()` called `esp_wifi_set_ps(WIFI_PS_MAX_MODEM)` before `mesh.init()`, causing Wi-Fi `WIFI_AP_STA` background scanning on Core 3.3.12 to abort repeatedly.
   - *Fix ([main_block_b.cpp](src/block_b/main_block_b.cpp)):* Moved `applyPowerProfile()` inside `taskMeshLeaf` **after** `mesh.init()` and switched standby mode to `WIFI_PS_MIN_MODEM`. Verified live on `COM3` with clean mesh AP/TCP startup.
2. **External Wired LEDs Glare Protection (`GPIO 25` & `GPIO 26`):**
   - Because external LEDs are physically wired on the board while `ENABLE_SUN_LEDS` is `0`, `setup()` in both [main_block_a.cpp](src/block_a/main_block_a.cpp) and [main_block_b.cpp](src/block_b/main_block_b.cpp) explicitly sets `GPIO 25` and `GPIO 26` to `OUTPUT` `LOW` so floating pins cannot dimly trigger NPN transistors and create glare on the ESP32-CAM.
3. **ESP32-1 IP Logging:** Added one-shot `[NET] Wi-Fi connected! Master API: http://<IP>:8080/api/state` logging in `taskNetworkMesh` so `MASTER_HTTP_HOST` and `ESP32_1_URL` are immediately visible in Serial Monitor.

---

## 3. System Architecture & 10/10 Syllabus Alignment

```text
  [22x23 LEGO Baseplate]
   ├── Top (Rows 0..11): Land A ──(DHT11 GPIO21, MQ-02 GPIO34)──► ESP32-1 (COM7, Mesh Root, Core0/1 RTOS, NimBLE, NVS)
   ├── Bot (Rows 12..22): Land B ─(DHT11 GPIO21, MQ-02 GPIO34)──► ESP32-2 (COM3, Mesh Leaf, Power Mgmt)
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
| **4. Deadlock & Sync** | `cityMutex` (200 ms bounded timeout) + `radioHeapMutex` serializing NimBLE and TLS |
| **5. Software Timers** | Dynamic `xTimerCreate("HourTick", ...)` switching `60s / 10s / 5s` per hour via `xTimerChangePeriod` |
| **6. Bluetooth / BLE** | `NimBLEDevice` periodic 2s scan for `MayorPhone` (`RSSI > -75 dBm`, `+10%` income boost) |
| **7. Wi-Fi & HTTP/S** | `WebServer` `:8080` (`/api/state`, `/api/vision`, `/api/command`) + `WiFiClientSecure` PostgREST |
| **8. Power Mgmt** | `WIFI_PS_MIN_MODEM` standby on ESP32-2 while Land B is locked; wakes on `UNLOCK_BLOCK_B` |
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

> **USB Flash Troubleshooting (`COM7`):** If `esptool` reports `Wrong boot mode detected (0x13)`, hold the **BOOT** button on the ESP32 DevKit while `Connecting...` prints, then release once `Writing at 0x00010000...` begins.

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

- **Penalties & Events:** Blackout (`EnergyConsumed > EnergyProduced` → `-50%` income, `-5 Hap/hr`); Pollution (`>60` `-4 Hap/hr`, `>100` `-8 Hap/hr` & `-2 Pop/hr`); Anarchy (`Hap < 30` → `-50%` income, `-2 Pop/hr`); DHT11 Ideal (`20–32°C / 40–75%`), Abnormal (`-3 Hap/hr`), Extreme (`<18 or >36°C`, `<30 or >85%` → `-6 Hap/hr`, `-2 Pop/hr`, `-40%` PLTN); `>=3` Random Events/month (auto days 8, 16, 24).

---

## 6. Complete Setup & Live Demo Runbook

1. **Network Alignment:** Turn on the **`PCNA`** Wi-Fi hotspot (`Qwerty05*`) and connect your laptop to **`PCNA`** (so laptop, ESP32-1, ESP32-2, and ESP32-CAM share the same subnet).
2. **Flash ESP32-1 (`COM7`)** *(hold **BOOT** on ESP32-1 during `Connecting...`)*:
   ```powershell
   pio run -e block_a -t upload --upload-port COM7
   pio device monitor -e block_a -p COM7
   ```
   Copy the printed IP from `[NET] Wi-Fi connected! Master API: http://<ESP32_1_IP>:8080/api/state`.
3. **Update ESP32-CAM Master IP & Reflash (`COM9`):**
   - Put `<ESP32_1_IP>` into `MASTER_HTTP_HOST` inside `include/secrets.h`, then run:
   ```powershell
   pio run -e esp32_cam -t upload --upload-port COM9
   ```
4. **Point Node-RED to ESP32-1 & Open Dashboards:**
   - Restart `node-red` with `$env:ESP32_1_URL="http://<ESP32_1_IP>:8080"; node-red` (or update **"Set ESP32-1 URL"** at `http://localhost:1880/` and click **Deploy**).
   - Open **`http://localhost:1880/blockcity`** (confirm badge switches from `Node-RED Sim Mode` to **`ESP32-1 Live`**) and **`http://localhost:1880/dashboard`**.
5. **Export Final Report PDF:**
   - Fill group member names/IDs, schematic diagram, and live photos in `docs/IOT9-BlockCity-RTOS_Report.docx`, export to `.pdf`, commit, and push to `origin main` (**never force push**).
