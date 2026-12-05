# IOT9-BlockCity-RTOS

**BlockCity RTOS: A Tangible Smart City Simulation Using ESP-MESH, Edge Vision, and Node-RED 3D Twin**

A FreeRTOS & IoT Physical–Digital Twin smart city built with **3× ESP32 nodes** (`ESP32-1` Land A Master, `ESP32-2` Land B Expansion, `ESP32-CAM` Overhead 7-Class FOMO Vision), per-land **DHT11** & **MQ-02** sensors, a **Node-RED + Three.js 3D Web City** (`http://localhost:1880/blockcity`), **Dashboard 2.0** charts (`/dashboard`), and **Supabase PostgreSQL**.

- **Deep Technical Documentation:** [Full_Explanation.md](Full_Explanation.md)
- **Technical Status & Live Bring-Up Manual:** [Full_Report.md](Full_Report.md)
- **7-Class FOMO LEGO Training Guide:** [Train_Documentation.md](Train_Documentation.md)
- **Node-RED 3D & Supabase Setup Guide:** [NodeRED_Supabase_Setup.md](NodeRED_Supabase_Setup.md)
- **Final Report (`.docx`):** [docs/IOT9-BlockCity-RTOS_Report.docx](docs/IOT9-BlockCity-RTOS_Report.docx)

---

## Introduction

**BlockCity RTOS** models smart-city telemetry and urban planning as an interactive physical–digital twin on a **22×23 LEGO baseplate** (`Land A: rows 0..11`, `Land B: rows 12..22`). Players purchase permits in the **Node-RED 3D Web City**, physically snap any of **7 LEGO building types** (`rumah`, `pltn`, `sungai`, `hutan`, `pabrik`, `gedung`, `patung_merdeka`) onto the board, and have placements verified overhead by an **ESP32-CAM** running **Edge Impulse FOMO**.

Real-world **DHT11** (temperature/humidity) and **MQ-02** (gas/smoke) sensors on both Land A and Land B directly govern city pollution, citizen happiness, population mortality, and power plant (`PLTN`) efficiency. Accumulating `Rp 1,500` unlocks **Land B** over **ESP-MESH**, waking **ESP32-2** from modem power-save standby into synchronized telemetry streaming. This satisfies **10 out of 10** course practicum modules (FreeRTOS SMP, Task Management, Queues, Mutex Synchronization, Dynamic Software Timers, BLE Mayor Proximity, Wi-Fi/HTTP, Power Management, Node-RED, and ESP-MESH).

---

## Implementation

### Repository Structure
```text
├── include/
│   ├── city_logic.h          # Pure C++17 7-building, 22x23 grid & climate/event engine
│   ├── city_protocol.h       # Economy constants (Rp), 7 building types, Mesh commands
│   ├── pin_config.h          # Symmetric Land A/B DHT11+MQ-02 pinout + AI Thinker CAM
│   └── secrets.h.example     # Template for Wi-Fi, Node-RED & Supabase credentials
├── src/
│   ├── block_a/main_block_a.cpp  # ESP32-1: FreeRTOS SMP, Mesh Root, HTTP API, Supabase, BLE
│   ├── block_b/main_block_b.cpp  # ESP32-2: Mesh Leaf, Land B DHT11+MQ-02, Power Management
│   └── esp32_cam/                # ESP32-CAM: OV2640 Capture/FOMO UI + 22x23 Board Mapper
├── nodered/
│   ├── city3d.html           # Three.js interactive 3D LEGO city twin & HUD (/blockcity)
│   └── flows.json            # Node-RED ESP32 bridge, local sim fallback & Dashboard 2.0
├── raw_data/                 # 86 unique 240x240 LEGO captures + layout/spec references
├── supabase/schema.sql       # PostgreSQL v2 tables, GRANTs & RLS policies
├── test/test_city_logic.cpp  # Host C++17 unit tests for 7-building rules & board mapper
├── scripts/fill_report.py    # Populates the UI Final Report template (.docx)
├── Train_Documentation.md    # 7-class FOMO dataset & Edge Impulse training guide
├── NodeRED_Supabase_Setup.md # Node-RED 3D Twin & Supabase setup guide
└── Full_Explanation.md       # Complete system, RTOS, hardware & balancing reference
```

### Hardware Schematic & Physical Prototype Photos

![BlockCity RTOS Hardware Architecture & Schematic](docs/figures/fig2_hardware_schematic.png)

| Top View (22x23 Grid & Overhead CAM) | Front View (DHT11 + MQ-02) |
| :---: | :---: |
| ![Top View](docs/figures/photos/Foto_Sisi_Atas.jpeg) | ![Front View](docs/figures/photos/Foto_Sisi_Depan.jpeg) |
| **Right View (ESP32-1, MB102 & Divider)** | **Left View (ESP32-2 Expansion & Routing)** |
| ![Right View](docs/figures/photos/Foto_Sisi_Kanan.jpeg) | ![Left View](docs/figures/photos/Foto_Sisi_Kiri.jpeg) |

> Additional photos (`Foto_Sisi_Belakang.jpeg`, `Size_Each_Building_In_Grid.png`) and engineering diagrams are included in `docs/` and embedded inside [docs/IOT9-BlockCity-RTOS_Report.docx](docs/IOT9-BlockCity-RTOS_Report.docx).

### Quick Build & Launch
1. Copy `include/secrets.h.example` to `include/secrets.h` and configure Wi-Fi, `MASTER_HTTP_HOST`, and Supabase `sb_publishable_...` key (see [NodeRED_Supabase_Setup.md](NodeRED_Supabase_Setup.md)).
2. Flash firmware targets via PlatformIO:
   ```powershell
   pio run -e block_a -t upload
   pio run -e block_b -t upload
   pio run -e esp32_cam -t upload
   ```
3. Run `node-red`, import [nodered/flows.json](nodered/flows.json), and open **`http://localhost:1880/blockcity`** (3D Web Twin) and **`http://localhost:1880/dashboard`** (Sensor Charts).

---

## Testing and Evaluation

### Automated Host Unit Tests (`test/test_city_logic.cpp`)
Compiled with `g++ -std=c++17 -Wall -Wextra` — **6 / 6 test suites passed**:
1. `testInitialStateAnd7Specs` — Verifies `Rp 1,000` starter funds, `10` pop, `70%` happiness, and all 7 building footprints.
2. `testPermitsRequirementsAndVisionReconciliation` — Verifies `pabrik` (`10 pop/unit`) and `patung_merdeka` (`>=50 pop`) checks, illegal placement flagging, Land B masking while locked, and 3-frame removal.
3. `testEconomyEnergyBlackoutAndBleBoost` — Verifies `+Rp 100/hr` factory income, energy blackout `-50%` penalty, and BLE `+10%` Mayor boost.
4. `testDht11ClimateAndAnarchyPenalties` — Verifies extreme temperature `-40%` PLTN energy reduction, `-2` pop mortality, and `<30%` happiness anarchy.
5. `testLandBUnlockDailyPopAndMonthlyEvents` — Verifies `Rp 1,500` Land B unlock, 50% sell refund, and `>= 3` monthly random events across 720 game-hours.
6. `testBoardMapperAndDeduplication` — Verifies normalized `(cx, cy)` → `22×23` `(gx, gy)` mapping and multi-centroid deduplication.

### PlatformIO Firmware Compilation Results (`espressif32 @ 8.0.0`, `huge_app.csv`)

| Target Environment | Board | RAM Usage | Flash Usage | Build & Live Status |
| :--- | :--- | :--- | :--- | :--- |
| `block_a` (PR #1 NimBLE) | `nodemcu-32s` | `64,340 B` (19.6%) | `2,156,891 B` (68.6%) | **SUCCESS** (Live `:8080`, `blockBOnline=true`) |
| `block_b` | `nodemcu-32s` | `52,384 B` (16.0%) | `1,629,363 B` (51.8%) | **SUCCESS** (Live `COM3`, Mesh Ch 1 auto-detect, `0` scan errors) |
| `esp32_cam` | `esp32cam` | `69,360 B` (21.2%) | `1,465,801 B` (46.6%) | **SUCCESS** (Live `/detections`, `PSRAM=YES`) |

### Edge Impulse FOMO int8 Validation Progression

![FOMO Progression and Firmware Memory Footprint](docs/figures/fig4_testing_results.png)

| Model Version | Input & Split | Non-BG P / R / F1 | Macro F1 | Notes |
| :--- | :--- | :--- | :--- | :--- |
| `v1` (Baseline) | `160×160` (Initial) | `0.746 / 0.815 / 0.779` | `0.793` | `0` cross-class errors; lower `hutan`/`pltn` recall |
| `v2` (Compact) | `96×96` (84 train / 20 test) | `0.823 / 0.849 / 0.836` | `0.860` | `0` cross-class errors; weaker on `pabrik` (`64.3%`) & `sungai` (`70.6%`) |
| **`v3` (Recommended)** | **`160×160` (84 train / 20 test)** | **`0.802 / 0.937 / 0.864`** | **`0.879`** | **`90%–100%` recall across all 7 classes, `0` cross-class errors** |

---

## Conclusion

**BlockCity RTOS v2** integrates FreeRTOS SMP, ESP-MESH territory expansion, 7-class Edge Impulse FOMO vision on a `22×23` grid, real DHT11 + MQ-02 environmental sensing, Node-RED Three.js 3D city visualization, and Supabase PostgreSQL logging. All three firmware targets compile cleanly and all six host unit test suites pass.

---

## References

1. Espressif Systems, *ESP32 Technical Reference Manual*, v5.2, 2024. [Online]. Available: https://www.espressif.com/sites/default/files/documentation/esp32_technical_reference_manual_en.pdf
2. FreeRTOS, *FreeRTOS Kernel Developer Guide — Task Management, Queues, Semaphores, and Software Timers*. [Online]. Available: https://www.freertos.org/Documentation/RTOS_book.html
3. Alteriom / painlessMesh Contributors, *AlteriomPainlessMesh Library v2.1.1*. [Online]. Available: https://github.com/Alteriom/painlessMesh
4. H. O'Connor et al., *NimBLE-Arduino: Lightweight Bluetooth Low Energy Stack for ESP32 (v2.3.0)*. [Online]. Available: https://github.com/h2zero/NimBLE-Arduino
5. Edge Impulse, *FOMO: Object Detection for Constrained Devices*. [Online]. Available: https://docs.edgeimpulse.com/docs/edge-impulse-studio/learning-blocks/object-detection/fomo-object-detection-for-constrained-devices
6. OpenJS Foundation & FlowFuse, *Node-RED & Dashboard 2.0 Documentation*. [Online]. Available: https://dashboard.flowfuse.com/
7. Three.js Contributors, *Three.js 3D WebGL Library Documentation*. [Online]. Available: https://threejs.org/docs/
8. Supabase Inc., *Supabase PostgREST API & Row Level Security Documentation*. [Online]. Available: https://supabase.com/docs
