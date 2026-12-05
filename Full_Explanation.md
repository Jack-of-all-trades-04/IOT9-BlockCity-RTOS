# Full_Explanation.md — BlockCity RTOS v2: Complete Technical Architecture & Implementation

**Project Title:** BlockCity RTOS: A Tangible Smart City Simulation Using ESP-MESH, Edge Vision, and Node-RED 3D Twin  
**Repository:** [IOT9-BlockCity-RTOS](https://github.com/Jack-of-all-trades-04/IOT9-BlockCity-RTOS)

---

## 1. Project Overview & Physical–Digital Twin Philosophy

**BlockCity RTOS v2** is a hybrid **Physical–Digital Twin** smart city built across three ESP32 nodes (**ESP32-1 Land A**, **ESP32-2 Land B**, **ESP32-CAM**), real **DHT11 + MQ-02** environmental sensors, physical LEGO bricks on a **22×23** stud baseplate, **Edge Impulse FOMO** computer vision, an interactive **Three.js 3D Web City** served via **Node-RED**, and **Supabase PostgreSQL** historical logging.

### Key Architectural Updates (v2 Hardware & Platform Pivot)
- **Hardware Simplification:** External White/Yellow Sun LEDs are postponed (`ENABLE_SUN_LEDS 0`) and LDR sensors are removed. Day/night sky lighting and fog haze are rendered dynamically in the **3D Web City** driven by the 24-hour game clock and pollution index.
- **Node-RED + Three.js 3D Digital Twin:** Replaces Blynk Cloud with a local **Node-RED** bridge (`nodered/flows.json`) serving a live **Three.js 3D City** (`/blockcity`) and **Dashboard 2.0** sensor charts (`/dashboard`).
- **7-Building 22×23 Free-Placement Ruleset:** Derived directly from `raw_data/Plan_Details.md.txt`, `Layout.png`, and `Size_Each_Building_In_Grid.png`.

---

## 2. System Architecture & Data Flow

```mermaid
flowchart LR
    subgraph Physical["Physical 22x23 LEGO Baseplate"]
        LA["Land A (Rows 0..11)\nDHT11 + MQ-02"]
        LB["Land B (Rows 12..22)\nDHT11 + MQ-02"]
    end

    CAM["ESP32-CAM (OV2640)\n7-Class FOMO + 22x23 Mapper"]
    ESP1["ESP32-1 (Land A Master)\nFreeRTOS SMP + Mesh Root + BLE + NVS"]
    ESP2["ESP32-2 (Land B Expansion)\nFreeRTOS + Power Mgmt + Mesh Leaf"]
    NR["Node-RED Server (:1880)\n/blockcity (3D Web) + /dashboard"]
    SUPA["Supabase PostgreSQL\ncity_telemetry & building_events"]

    LA <--> ESP1
    LB <--> ESP2
    CAM -- "HTTP POST /api/vision" --> ESP1
    ESP1 <-- "ESP-MESH (AlteriomPainlessMesh)\nUNLOCK_BLOCK_B / TELEMETRY_B" --> ESP2
    NR <-- "HTTP /api/state & /api/command\n+ WebSocket /ws/city" --> ESP1
    ESP1 -- "HTTPS PostgREST (WiFiClientSecure)" --> SUPA
```

---

## 3. Hardware Design, Per-Land Pinout & Power Budget

### 3.1 Symmetric Per-Land Pinout (`include/pin_config.h`)

Both **ESP32-1 (Land A)** and **ESP32-2 (Land B)** use identical pin assignments for **DHT11 + MQ-02 only**:

| Signal | GPIO | Direction / Peripheral | Hardware Notes |
| :--- | :--- | :--- | :--- |
| `PIN_DHT` | `GPIO 21` | Digital Bidirectional | DHT11 data line (add 4.7k–10kΩ pull-up if bare 4-pin module) |
| `PIN_MQ_AO` | `GPIO 34` | `ADC1_CH6` (Input Only) | MQ-02 5V `AO` stepped down via `1kΩ` + `2kΩ` divider → max `3.33V` |
| `PIN_STATUS_LED` | `GPIO 2` | Digital Output | Onboard Blue LED (Land A heartbeat; Land B lock pulse / solid active) |
| `PIN_WAKE_BTN` | `GPIO 33` | Digital Input (`INPUT_PULLUP`) | Land B manual hello/wake button |

> **Why ADC1 Only?** ESP32 disables ADC2 channels while Wi-Fi / ESP-MESH is active. Placing MQ-02 strictly on `GPIO 34` (`ADC1_CH6`) guarantees clean analog readings at all times.

### 3.2 ESP32-CAM Stability & Vision Settings (`platformio.ini`, `fomo_config.h`, `main_cam.cpp`)
- `monitor_rts = 0` & `monitor_dtr = 0` globally in `[env]` so ESP32-CAM-MB does not hold `EN` in reset while Serial Monitor is open.
- `xclk_freq_hz = 10000000`, `PWDN` hardware reset before `esp_camera_init()`, `WiFi.setTxPower(WIFI_POWER_11dBm)`, isolated Flash LED channel (`LEDC_CHANNEL_7` with `CAM_SOFT_FILL_DUTY = 25`), `VISION_SCAN_INTERVAL_MS = 200`, and `DISABLE_BROWNOUT_DETECTOR 1` to avoid USB boot-loops.

---

## 4. FreeRTOS SMP Architecture & 10/10 Syllabus Alignment

### 4.1 ESP32-1 Task Allocation (`src/block_a/main_block_a.cpp`)

| Task Name | Core | Priority | Stack | Responsibility |
| :--- | :--- | :--- | :--- | :--- |
| `NetMesh` | Core 0 | 3 | 6144 B | `AlteriomPainlessMesh` update loop & TX queue drain |
| `HttpApi` | Core 0 | 3 | 6144 B | HTTP REST (`:8080`) with CORS for ESP32-CAM (`/api/vision`) & Node-RED (`/api/state`, `/api/command`) |
| `Supabase` | Core 0 | 1 | 6144 B | HTTPS PostgREST (`apikey` header for `sb_publishable_*` keys) |
| `CityEngine` | Core 1 | 2 | 6144 B | Reconciles `visionQueue`, `meshRxQueue`, `hourTickSemaphore` under `cityMutex`; persists NVS |
| `SensorA` | Core 1 | 2 | 3072 B | Polls Land A DHT11 + 16× averaged MQ-02 ADC1 every 2.5 s |
| `BleMayor` | Core 1 | 1 | 4096 B | Periodic 2s BLE scan for `MayorPhone` (`RSSI > -75 dBm`, `+10%` tax boost) |

### 4.2 Complete 10/10 Practicum Syllabus Coverage

| Module | Topic | Implementation in BlockCity RTOS v2 |
| :--- | :--- | :--- |
| **Modul 1** | Briefing & SMP | `xTaskCreatePinnedToCore()` separates networking (Core 0) from simulation/sensors (Core 1) |
| **Modul 2** | Task Management | Priority hierarchy: Mesh/HTTP (3) > CityEngine/Sensors (2) > Supabase/BLE (1) |
| **Modul 3** | Memory & Queue | `visionQueue`, `meshRxQueue`, `meshTxQueue`, `supabaseQueue`, plus PSRAM camera buffers |
| **Modul 4** | Deadlock & Sync | `cityMutex` (`xSemaphoreCreateMutex()`) guards `CityState`; `radioHeapMutex` + `netStackReady` serialize NimBLE & TLS |
| **Modul 5** | Software Timer | Dynamic-period `xTimerCreate()` (`HourTick`: 60 s at `1×`, 10 s at `6×`, 5 s at `12×`) |
| **Modul 6** | Bluetooth & BLE | `NimBLEDevice` periodic scan (`taskBleMayor`) detects `MayorPhone` (`RSSI > -75 dBm`) for `+10%` income multiplier |
| **Modul 7** | MQTT, HTTP & Wi-Fi | Wi-Fi STA + HTTP REST (`/api/vision`, `/api/state`, `/api/command`) + HTTPS to Supabase |
| **Modul 8** | Power Management | `setCpuFrequencyMhz(80)` standby on ESP32-2 while Land B is locked (`WIFI_PS_NONE` preserves mesh scan); scales to `240 MHz` on `UNLOCK_BLOCK_B` |
| **Modul 9** | IoT Platform (Node-RED) | Node-RED serves Three.js 3D Web City (`/blockcity`) + Dashboard 2.0 (`/dashboard`) |
| **Modul 10** | ESP-MESH | `AlteriomPainlessMesh` links ESP32-1 (Root) and ESP32-2 (Leaf) for Land B unlock & telemetry |

---

## 5. 7-Building Ruleset, Balancing & Environmental Mechanics

**Starter State:** `Rp 1,000`, `10` Population (`MaxPop = 10`), `70%` Happiness, `Land A (rows 0..11)` active, `Land B (rows 12..22)` locked (`Rp 1,500` to unlock).  
**Game Clock:** `24 hours/day`, `30 days/month`. Default `1× = 60 s/game-hour`; live demo speeds `6× (10 s/hr)` and `12× (5 s/hr)`.

| Class ID | Size (`W×H`) | Cost (`Rp`) | Requirement | Per-Hour / Per-Day Effects |
| :--- | :--- | :--- | :--- | :--- |
| `rumah` | `2×2` | `Rp 200` | — | `+10 MaxPop`, `+5` move-in pop, `+1 Pop/day`, `-1 Energy/hr` |
| `pltn` | `2×2` | `Rp 300` | — | `+10 Energy/hr` (`-40%` under extreme DHT11 climate) |
| `sungai` | `4×2` | `Rp 100` | — | `-2 Pollution/hr`, `+3 Happiness/hr` |
| `hutan` | `2×1` | `Rp 100` | — | `-4 Pollution/hr`, `+1 Happiness/hr` |
| `pabrik` | `4×2` | `Rp 300` | `>= 10 Pop` per Pabrik | `+Rp 100/hr`, `+5 Pollution/hr`, `-5 Energy/hr` |
| `gedung` | `4×2` | `Rp 1,000` | — | `+50 MaxPop`, `+15` move-in, `+5 Pop/day`, `+Rp 50/hr`, `-10 Energy/hr` |
| `patung_merdeka` | `8×2` | `Rp 5,000` | `>= 50 Pop` | `+20 Happiness/hr` |

### Penalties & Random Events
- **Energy Blackout (`energyConsumed > energyProduced`):** `-50%` hourly money income, `-5 Happiness/hr`.
- **Pollution:** `> 60` (`-4 Happiness/hr`); `> 100` (`-8 Happiness/hr` and `-2 Pop/hr` mortality).
- **Anarchy (`happiness < 30`):** `-50%` hourly money income, `-2 Pop/hr` unrest, halts daily growth.
- **DHT11 Climate:** Ideal `20–32 °C / 40–75% RH`; Abnormal (`<20 or >32 °C`, `<40 or >75%`) `-3 Hap/hr`; Extreme (`<18 or >36 °C`, `<30 or >85%`) `-6 Hap/hr`, `-2 Pop/hr` mortality, `-40%` PLTN energy output.
- **Monthly Random Events (`>= 3 / month`):** Auto-triggered on days 8, 16, 24 (plus manual Node-RED trigger): *Festival Kota*, *Booming Ekonomi*, *Gelombang Panas*, *Kabut Asap*, *Pemadaman Parsial*, *Gelombang Imigrasi*, *Subsidi Hijau*.

---

## 6. Verified Build & Unit Test Benchmarks

1. **Host Unit Tests (`test/test_city_logic.cpp`, `g++ -std=c++17`):** **6 / 6 test suites passed** (`testInitialStateAnd7Specs`, `testPermitsRequirementsAndVisionReconciliation`, `testEconomyEnergyBlackoutAndBleBoost`, `testDht11ClimateAndAnarchyPenalties`, `testLandBUnlockDailyPopAndMonthlyEvents`, `testBoardMapperAndDeduplication`).
2. **Node-RED Flow (`nodered/flows.json`):** Validated JSON (**32 nodes** across `BlockCity 3D & ESP32 Bridge` and `BlockCity Dashboard 2.0`).
3. **PlatformIO Firmware Builds (`espressif32 @ 8.0.0`, `huge_app.csv`):**

| Environment | Target Board | RAM Used | Flash Used | Status |
| :--- | :--- | :--- | :--- | :--- |
| `block_a` (PR #1 NimBLE) | `nodemcu-32s` | `64,340 B` (**19.6%** of 320 KB) | `2,156,891 B` (**68.6%** of 3.0 MB app) | **SUCCESS** |
| `block_b` | `nodemcu-32s` | `52,384 B` (**16.0%** of 320 KB) | `1,629,363 B` (**51.8%** of 3.0 MB app) | **SUCCESS** |
| `esp32_cam` | `esp32cam` | `69,360 B` (**21.2%** of 320 KB) | `1,465,801 B` (**46.6%** of 3.0 MB app) | **SUCCESS** |
