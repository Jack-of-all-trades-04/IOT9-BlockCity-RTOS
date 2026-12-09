#pragma once

#include "city_protocol.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// ============================================================================
// BlockCity RTOS v2 — Pure Portable C++17 Simulation Engine
// 7 Building Types, 22x23 Grid, DHT11 + MQ-02 Sensor Fusion, Events & Clock
// ============================================================================

struct BuildingSpec {
    const char* id;
    const char* displayName;
    uint8_t w;
    uint8_t h;
    int32_t cost;
    int16_t reqPop;
    int16_t maxPopAdd;
    int16_t dailyPopGrow;
    int16_t moveInPop;
    int32_t hourlyMoney;
    int16_t hourlyEnergy;     // positive = produces, negative = consumes
    float   hourlyPollution;  // positive = pollutes, negative = cleans
    float   hourlyHappiness;
};

struct VisionDetection {
    BuildingType type;
    uint8_t gx;
    uint8_t gy;
    float conf;
};

struct PlacedBuilding {
    uint16_t id;
    BuildingType type;
    uint8_t gx;
    uint8_t gy;
    BuildingStatus status;
    uint8_t missingFrames;
};

struct LandTelemetry {
    float tempC;
    float humPct;
    uint16_t mqRaw;
    float mqPollution;
    bool valid;
    float realTempC;
    float realHumPct;
    float realMqPollution;
    float virtualTempC;
    float virtualHumPct;
    float virtualPollution;
    bool rawInitialized;
};

struct CityState {
    int32_t money;
    int16_t population;
    int16_t maxPopulation;
    int16_t energyProduced;
    int16_t energyConsumed;
    float happiness;
    float cityPollution;
    int32_t lastHourlyMoney;

    uint16_t gameMonth;
    uint8_t gameDay;         // 1..30
    uint8_t gameHour;        // 0..23
    uint32_t totalHours;
    uint8_t speedMultiplier; // 1 (60s/hr), 6 (10s/hr), 12 (5s/hr)

    bool isBlockBUnlocked;
    bool isBlockBOnline;
    bool mayorOnSite;
    bool blackoutActive;
    bool anarchyActive;
    bool extremeClimate;

    RandomEventType activeEvent;
    uint8_t eventHoursRemaining;
    uint8_t eventsThisMonth;

    uint16_t nextBuildingId;
    uint8_t pendingPermits[NUM_BUILDING_TYPES];
    PlacedBuilding buildings[MAX_BUILDINGS];

    LandTelemetry landA;
    LandTelemetry landB;
    char lastAlert[160];
};

inline int strCaseEq(const char* a, const char* b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char ca = (*a >= 'a' && *a <= 'z') ? (*a - 32) : *a;
        char cb = (*b >= 'a' && *b <= 'z') ? (*b - 32) : *b;
        if (ca != cb) return 0;
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

inline void setCityAlert(CityState& s, const char* msg) {
    if (!msg) return;
    snprintf(s.lastAlert, sizeof(s.lastAlert), "%s", msg);
}

inline const BuildingSpec& getBuildingSpec(BuildingType t) {
    static const BuildingSpec SPECS[NUM_BUILDING_TYPES] = {
        {"none",           "Empty",          0, 0,    0,  0,  0, 0,  0,    0,   0,  0.0f,  0.0f},
        {"rumah",          "Rumah",          2, 2,  200,  0, 10, 1,  5,    0,  -1,  0.0f,  0.0f},
        {"pltn",           "PLTN",           2, 2,  300,  0,  0, 0,  0,    0,  10,  0.0f,  0.0f},
        {"sungai",         "Sungai",         4, 2,  100,  0,  0, 0,  0,    0,   0, -2.0f,  3.0f},
        {"hutan",          "Hutan",          2, 1,  100,  0,  0, 0,  0,    0,   0, -4.0f,  1.0f},
        {"pabrik",         "Pabrik",         4, 2,  300, 10,  0, 0,  0,  100,  -5,  5.0f,  0.0f},
        {"gedung",         "Gedung",         4, 2, 1000,  0, 50, 5, 15,   50, -10,  0.0f,  0.0f},
        {"patung_merdeka", "Patung Merdeka", 8, 2, 5000, 50,  0, 0,  0,    0,   0,  0.0f, 20.0f}
    };
    uint8_t idx = static_cast<uint8_t>(t);
    if (idx >= NUM_BUILDING_TYPES) idx = 0;
    return SPECS[idx];
}

inline BuildingType buildingNameToType(const char* name) {
    if (!name) return BLDG_NONE;
    if (strCaseEq(name, "rumah") || strCaseEq(name, "house")) return BLDG_RUMAH;
    if (strCaseEq(name, "pltn") || strCaseEq(name, "power")) return BLDG_PLTN;
    if (strCaseEq(name, "sungai") || strCaseEq(name, "river")) return BLDG_SUNGAI;
    if (strCaseEq(name, "hutan") || strCaseEq(name, "pohon") || strCaseEq(name, "forest")) return BLDG_HUTAN;
    if (strCaseEq(name, "pabrik") || strCaseEq(name, "factory")) return BLDG_PABRIK;
    if (strCaseEq(name, "gedung") || strCaseEq(name, "building")) return BLDG_GEDUNG;
    if (strCaseEq(name, "patung_merdeka") || strCaseEq(name, "patung")) return BLDG_PATUNG_MERDEKA;
    return BLDG_NONE;
}

inline const char* buildingTypeToName(BuildingType t) {
    return getBuildingSpec(t).id;
}

inline const char* buildingStatusToName(BuildingStatus st) {
    switch (st) {
        case BSTATUS_ACTIVE:      return "ACTIVE";
        case BSTATUS_ILLEGAL:     return "ILLEGAL";
        case BSTATUS_WAIT_REMOVE: return "WAIT_REMOVE";
        default:                  return "EMPTY";
    }
}

inline const char* randomEventToName(RandomEventType ev) {
    switch (ev) {
        case EVT_FESTIVAL:      return "Festival Kota";
        case EVT_BOOM:          return "Booming Ekonomi";
        case EVT_HEATWAVE:      return "Gelombang Panas";
        case EVT_SMOG:          return "Kabut Asap";
        case EVT_BLACKOUT:      return "Pemadaman Parsial";
        case EVT_IMMIGRATION:   return "Gelombang Imigrasi";
        case EVT_GREEN_SUBSIDY: return "Subsidi Hijau";
        default:                return "Normal";
    }
}

inline void recomputeCapacityAndStats(CityState& s) {
    int16_t maxPop = STARTER_MAX_POP;
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (s.buildings[i].status == BSTATUS_ACTIVE) {
            maxPop += getBuildingSpec(s.buildings[i].type).maxPopAdd;
        }
    }
    s.maxPopulation = maxPop;
    if (s.population > s.maxPopulation) s.population = s.maxPopulation;
    if (s.population < 0) s.population = 0;
}

inline float clampFloat(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline void updateLandSensorRaw(LandTelemetry& land, float tempC, float humPct,
                                uint16_t mqRaw, float mqPol, bool markValid = true) {
    land.realTempC = tempC;
    land.realHumPct = humPct;
    land.mqRaw = mqRaw;
    land.realMqPollution = mqPol;
    land.rawInitialized = true;
    land.valid = markValid;
}

inline void updateFusedLandTelemetry(CityState& s) {
    float tOffA = 0.0f, hOffA = 0.0f, pOffA = 0.0f;
    float tOffB = 0.0f, hOffB = 0.0f, pOffB = 0.0f;

    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        const PlacedBuilding& b = s.buildings[i];
        if (b.status != BSTATUS_ACTIVE) continue;

        float dt = 0.0f, dh = 0.0f, dp = 0.0f;
        switch (b.type) {
            case BLDG_SUNGAI: dt = -4.0f; dh =  6.0f; dp = -6.0f;  break;
            case BLDG_HUTAN:  dt = -5.0f; dh =  8.0f; dp = -10.0f; break;
            case BLDG_PABRIK: dt =  6.0f; dh = -4.0f; dp =  20.0f; break;
            case BLDG_PLTN:   dt =  2.0f; dh =  0.0f; dp =  2.0f;  break;
            case BLDG_GEDUNG: dt =  2.0f; dh =  0.0f; dp =  3.0f;  break;
            case BLDG_RUMAH:  dt =  1.0f; dh =  0.0f; dp =  0.0f;  break;
            default: break;
        }
        if (b.gy <= LAND_A_MAX_ROW) {
            tOffA += dt; hOffA += dh; pOffA += dp;
        } else {
            tOffB += dt; hOffB += dh; pOffB += dp;
        }
    }

    float evtTemp = (s.activeEvent == EVT_HEATWAVE) ? 4.0f : 0.0f;
    float evtPol  = (s.activeEvent == EVT_SMOG)     ? 25.0f : 0.0f;

    auto fuseOne = [&](LandTelemetry& land, float tOff, float hOff, float pOff) {
        if (!land.rawInitialized) {
            land.realTempC = land.tempC;
            land.realHumPct = land.humPct;
            land.realMqPollution = land.mqPollution;
            land.rawInitialized = true;
        }
        land.virtualTempC     = clampFloat(land.realTempC + tOff + evtTemp, 15.0f, 45.0f);
        land.virtualHumPct    = clampFloat(land.realHumPct + hOff, 20.0f, 95.0f);
        land.virtualPollution = clampFloat(land.realMqPollution + pOff + evtPol, 0.0f, 120.0f);

        // Average = (Real + Virtual) / 2
        land.tempC       = (land.realTempC + land.virtualTempC) * 0.5f;
        land.humPct      = (land.realHumPct + land.virtualHumPct) * 0.5f;
        land.mqPollution = (land.realMqPollution + land.virtualPollution) * 0.5f;
    };

    fuseOne(s.landA, tOffA, hOffA, pOffA);
    fuseOne(s.landB, tOffB, hOffB, pOffB);
}

inline void initCityState(CityState& s) {
    memset(&s, 0, sizeof(CityState));
    s.money = STARTER_MONEY;
    s.population = STARTER_POP;
    s.maxPopulation = STARTER_MAX_POP;
    s.happiness = STARTER_HAPPINESS;
    s.cityPollution = 10.0f;
    s.gameMonth = 1;
    s.gameDay = 1;
    s.gameHour = 8; // Start morning 08:00
    s.speedMultiplier = 1;
    s.nextBuildingId = 1;
    updateLandSensorRaw(s.landA, 27.5f, 60.0f, 350, 10.0f, false);
    updateLandSensorRaw(s.landB, 27.5f, 60.0f, 350, 10.0f, false);
    updateFusedLandTelemetry(s);
    setCityAlert(s, "BlockCity RTOS ready. Starter Rp1.000, Pop 10. Land B locked.");
}

inline int countActiveOrPendingType(const CityState& s, BuildingType t) {
    int cnt = s.pendingPermits[static_cast<uint8_t>(t)];
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (s.buildings[i].status == BSTATUS_ACTIVE && s.buildings[i].type == t) {
            cnt++;
        }
    }
    return cnt;
}

inline bool purchaseBuildingPermit(CityState& s, BuildingType t) {
    if (t == BLDG_NONE || static_cast<uint8_t>(t) >= NUM_BUILDING_TYPES) {
        setCityAlert(s, "Tipe bangunan tidak valid.");
        return false;
    }

    const BuildingSpec& spec = getBuildingSpec(t);
    if (s.money < spec.cost) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Uang kurang untuk %s (butuh Rp%ld, ada Rp%ld).",
                 spec.displayName, static_cast<long>(spec.cost), static_cast<long>(s.money));
        setCityAlert(s, buf);
        return false;
    }

    if (t == BLDG_PABRIK) {
        int totalPabrik = countActiveOrPendingType(s, BLDG_PABRIK) + 1;
        int16_t requiredPop = static_cast<int16_t>(totalPabrik * PABRIK_POP_PER_UNIT);
        if (s.population < requiredPop) {
            char buf[160];
            snprintf(buf, sizeof(buf), "Pabrik ke-%d butuh %d populasi (saat ini %d).",
                     totalPabrik, requiredPop, s.population);
            setCityAlert(s, buf);
            return false;
        }
    } else if (t == BLDG_PATUNG_MERDEKA && s.population < PATUNG_MIN_POP) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Patung Merdeka butuh populasi >= %d (saat ini %d).",
                 PATUNG_MIN_POP, s.population);
        setCityAlert(s, buf);
        return false;
    }

    s.money -= spec.cost;
    s.pendingPermits[static_cast<uint8_t>(t)]++;

    char buf[160];
    snprintf(buf, sizeof(buf), "Izin %s dibeli (-Rp%ld)! Silakan pasang LEGO di baseplate.",
             spec.displayName, static_cast<long>(spec.cost));
    setCityAlert(s, buf);
    return true;
}

inline bool purchaseLandB(CityState& s) {
    if (s.isBlockBUnlocked) {
        setCityAlert(s, "Land B sudah terbuka.");
        return false;
    }
    if (s.money < COST_LAND_B) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Butuh Rp%ld untuk membuka Land B (ada Rp%ld).",
                 static_cast<long>(COST_LAND_B), static_cast<long>(s.money));
        setCityAlert(s, buf);
        return false;
    }
    s.money -= COST_LAND_B;
    s.isBlockBUnlocked = true;
    setCityAlert(s, "Land B terbuka (-Rp1.500)! Mengirim UNLOCK_BLOCK_B via ESP-MESH.");
    return true;
}

inline bool sellBuildingById(CityState& s, uint16_t id) {
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        PlacedBuilding& b = s.buildings[i];
        if (b.id == id && (b.status == BSTATUS_ACTIVE || b.status == BSTATUS_ILLEGAL)) {
            int32_t refund = (b.status == BSTATUS_ACTIVE) ? (getBuildingSpec(b.type).cost / 2) : 0;
            s.money += refund;
            const char* name = getBuildingSpec(b.type).displayName;
            b.status = BSTATUS_WAIT_REMOVE;
            recomputeCapacityAndStats(s);
            char buf[160];
            snprintf(buf, sizeof(buf), "Menjual %s #%u (+Rp%ld). Angkat LEGO dari grid (%u,%u).",
                     name, static_cast<unsigned>(id), static_cast<long>(refund), b.gx, b.gy);
            setCityAlert(s, buf);
            updateFusedLandTelemetry(s);
            return true;
        }
    }
    setCityAlert(s, "Bangunan tidak ditemukan untuk dijual.");
    return false;
}

inline int reconcileVisionFrame(CityState& s, const VisionDetection* objs, int count) {
    bool matched[MAX_BUILDINGS] = {false};
    int changes = 0;

    for (int k = 0; k < count; ++k) {
        const VisionDetection& d = objs[k];
        if (d.type == BLDG_NONE) continue;
        if (d.gx >= GRID_COLS || d.gy >= GRID_ROWS) continue;

        // Ignore Land B region while locked
        if (d.gy > LAND_A_MAX_ROW && !s.isBlockBUnlocked) {
            setCityAlert(s, "Deteksi LEGO di Land B diabaikan (Land B masih terkunci).");
            continue;
        }

        // Match against existing tracked building within +/- MATCH_TOLERANCE studs
        int foundIdx = -1;
        int bestDist = 999;
        for (int i = 0; i < MAX_BUILDINGS; ++i) {
            if (s.buildings[i].status == BSTATUS_EMPTY || matched[i]) continue;
            if (s.buildings[i].type != d.type) continue;
            int dx = abs(static_cast<int>(s.buildings[i].gx) - static_cast<int>(d.gx));
            int dy = abs(static_cast<int>(s.buildings[i].gy) - static_cast<int>(d.gy));
            if (dx <= MATCH_TOLERANCE && dy <= MATCH_TOLERANCE && (dx + dy) < bestDist) {
                bestDist = dx + dy;
                foundIdx = i;
            }
        }

        if (foundIdx >= 0) {
            matched[foundIdx] = true;
            s.buildings[foundIdx].gx = d.gx;
            s.buildings[foundIdx].gy = d.gy;
            s.buildings[foundIdx].missingFrames = 0;
            continue;
        }

        // New physical LEGO placed -> find free slot
        int emptySlot = -1;
        for (int i = 0; i < MAX_BUILDINGS; ++i) {
            if (s.buildings[i].status == BSTATUS_EMPTY) {
                emptySlot = i;
                break;
            }
        }
        if (emptySlot < 0) continue;

        uint8_t tIdx = static_cast<uint8_t>(d.type);
        PlacedBuilding& nb = s.buildings[emptySlot];
        nb.id = s.nextBuildingId++;
        nb.type = d.type;
        nb.gx = d.gx;
        nb.gy = d.gy;
        nb.missingFrames = 0;
        matched[emptySlot] = true;

        if (s.pendingPermits[tIdx] > 0) {
            s.pendingPermits[tIdx]--;
            nb.status = BSTATUS_ACTIVE;
            recomputeCapacityAndStats(s);
            const BuildingSpec& spec = getBuildingSpec(d.type);
            if (spec.moveInPop > 0) {
                s.population += spec.moveInPop;
                if (s.population > s.maxPopulation) s.population = s.maxPopulation;
            }
            char buf[160];
            snprintf(buf, sizeof(buf), "%s aktif di (%u,%u)!", spec.displayName, d.gx, d.gy);
            setCityAlert(s, buf);
        } else {
            nb.status = BSTATUS_ILLEGAL;
            char buf[160];
            snprintf(buf, sizeof(buf), "ILEGAL: %s di (%u,%u) tanpa izin! Beli izin atau angkat.",
                     getBuildingSpec(d.type).displayName, d.gx, d.gy);
            setCityAlert(s, buf);
        }
        changes++;
    }

    // Increment missingFrames for unmatched buildings; clear after REMOVE_MISS_FRAMES
    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (s.buildings[i].status == BSTATUS_EMPTY || matched[i]) continue;
        s.buildings[i].missingFrames++;
        if (s.buildings[i].missingFrames >= REMOVE_MISS_FRAMES) {
            s.buildings[i].status = BSTATUS_EMPTY;
            s.buildings[i].type = BLDG_NONE;
            s.buildings[i].id = 0;
            s.buildings[i].missingFrames = 0;
            recomputeCapacityAndStats(s);
            changes++;
        }
    }

    updateFusedLandTelemetry(s);
    return changes;
}

inline void computeClimateState(const CityState& s, float& happinessDelta,
                                int16_t& mortality, float& energyFactor, bool& isExtreme) {
    float temp = s.landA.tempC;
    float hum  = s.landA.humPct;
    if (s.isBlockBUnlocked && s.landB.valid) {
        temp = (s.landA.tempC + s.landB.tempC) * 0.5f;
        hum  = (s.landA.humPct + s.landB.humPct) * 0.5f;
    }

    bool extTemp = (temp < TEMP_EXTREME_MIN || temp > TEMP_EXTREME_MAX);
    bool extHum  = (hum  < HUM_EXTREME_MIN  || hum  > HUM_EXTREME_MAX);
    bool abnTemp = (temp < TEMP_IDEAL_MIN   || temp > TEMP_IDEAL_MAX);
    bool abnHum  = (hum  < HUM_IDEAL_MIN    || hum  > HUM_IDEAL_MAX);

    if (extTemp || extHum) {
        isExtreme = true;
        happinessDelta = -6.0f;
        mortality = 2;
        energyFactor = 0.60f; // -40% energy production under extreme climate
    } else if (abnTemp || abnHum) {
        isExtreme = false;
        happinessDelta = -3.0f;
        mortality = 0;
        energyFactor = 1.0f;
    } else {
        isExtreme = false;
        happinessDelta = 0.0f;
        mortality = 0;
        energyFactor = 1.0f;
    }
}

inline void triggerRandomEvent(CityState& s, uint32_t seed) {
    uint8_t idx = static_cast<uint8_t>((seed % (NUM_RANDOM_EVENTS - 1)) + 1);
    RandomEventType ev = static_cast<RandomEventType>(idx);
    s.activeEvent = ev;
    s.eventHoursRemaining = EVENT_DURATION_HRS;
    s.eventsThisMonth++;

    switch (ev) {
        case EVT_FESTIVAL:
            s.happiness += 15.0f;
            break;
        case EVT_BOOM:
            s.money += 300;
            break;
        case EVT_HEATWAVE:
            s.happiness -= 10.0f;
            s.cityPollution += 10.0f;
            break;
        case EVT_SMOG:
            s.cityPollution += 25.0f;
            s.happiness -= 8.0f;
            break;
        case EVT_BLACKOUT:
            s.happiness -= 10.0f;
            break;
        case EVT_IMMIGRATION:
            s.population += 8;
            if (s.population > s.maxPopulation) s.population = s.maxPopulation;
            break;
        case EVT_GREEN_SUBSIDY:
            s.money += 200;
            s.cityPollution = fmaxf(0.0f, s.cityPollution - 10.0f);
            break;
        default:
            break;
    }
    if (s.happiness > 100.0f) s.happiness = 100.0f;
    if (s.happiness < 0.0f) s.happiness = 0.0f;

    char buf[160];
    snprintf(buf, sizeof(buf), "Event Acak: %s!", randomEventToName(ev));
    setCityAlert(s, buf);
    updateFusedLandTelemetry(s);
}

inline void runHourlyTick(CityState& s) {
    // 1. Advance Game Clock (24 hrs/day, 30 days/month)
    s.totalHours++;
    s.gameHour++;
    bool newDay = false;
    if (s.gameHour >= 24) {
        s.gameHour = 0;
        s.gameDay++;
        newDay = true;
        if (s.gameDay > 30) {
            s.gameDay = 1;
            s.gameMonth++;
            s.eventsThisMonth = 0;
        }
    }

    // 2. Ensure >= 3 Random Events per 30-day Month (days 8, 16, 24)
    if (newDay && (s.gameDay == 8 || s.gameDay == 16 || s.gameDay == 24) && s.eventsThisMonth < 3) {
        triggerRandomEvent(s, s.totalHours * 2654435761u + static_cast<uint32_t>(s.money));
    }
    if (s.eventHoursRemaining > 0) {
        s.eventHoursRemaining--;
        if (s.eventHoursRemaining == 0) {
            s.activeEvent = EVT_NONE;
        }
    }

    // 3. Recompute Real + Virtual averaged land telemetry and evaluate DHT11 Climate
    updateFusedLandTelemetry(s);
    float climateHapDelta = 0.0f;
    int16_t climateMort = 0;
    float energyFactor = 1.0f;
    bool isExt = false;
    computeClimateState(s, climateHapDelta, climateMort, energyFactor, isExt);
    s.extremeClimate = isExt;

    // 4. Accumulate Building Effects
    int32_t grossMoney = 0;
    int16_t eProd = 0;
    int16_t eCons = 0;
    float polDelta = 0.0f;
    float hapDelta = 0.0f;
    int16_t dailyPopGrow = 0;

    for (int i = 0; i < MAX_BUILDINGS; ++i) {
        if (s.buildings[i].status != BSTATUS_ACTIVE) continue;
        const BuildingSpec& spec = getBuildingSpec(s.buildings[i].type);
        grossMoney += spec.hourlyMoney;
        if (spec.hourlyEnergy >= 0) {
            eProd += static_cast<int16_t>(roundf(spec.hourlyEnergy * energyFactor));
        } else {
            eCons += static_cast<int16_t>(-spec.hourlyEnergy);
        }
        polDelta += spec.hourlyPollution;
        hapDelta += spec.hourlyHappiness;
        dailyPopGrow += spec.dailyPopGrow;
    }

    if (s.activeEvent == EVT_BLACKOUT) {
        eProd = (eProd > 10) ? (eProd - 10) : 0;
    }

    s.energyProduced = eProd;
    s.energyConsumed = eCons;
    s.blackoutActive = (eCons > eProd);

    // 5. Hybrid MQ-02 Sensor + Virtual Building Pollution
    float sensorPol = s.landA.mqPollution;
    if (s.isBlockBUnlocked && s.landB.valid) {
        sensorPol = (s.landA.mqPollution + s.landB.mqPollution) * 0.5f;
    }
    // Blend real sensor floor with cumulative virtual building pollution
    float nextPol = (s.cityPollution * 0.7f + sensorPol * 0.3f) + polDelta;
    if (nextPol < 0.0f) nextPol = 0.0f;
    s.cityPollution = nextPol;

    // 6. Pollution & Blackout Penalties
    int16_t polMort = 0;
    if (s.cityPollution > POLLUTION_SEV_THRESH) {
        hapDelta -= 8.0f;
        polMort = 2;
    } else if (s.cityPollution > POLLUTION_MOD_THRESH) {
        hapDelta -= 4.0f;
    }
    if (s.blackoutActive) {
        hapDelta -= 5.0f;
    }

    // 7. Update Happiness & Check Anarchy
    s.happiness += hapDelta + climateHapDelta;
    if (s.happiness > 100.0f) s.happiness = 100.0f;
    if (s.happiness < 0.0f) s.happiness = 0.0f;
    s.anarchyActive = (s.happiness < ANARCHY_HAP_THRESH);

    // 8. Income Penalties (Blackout / Anarchy) & BLE Mayor +10% Boost
    if (s.blackoutActive) grossMoney /= 2;
    if (s.anarchyActive)  grossMoney /= 2;
    if (s.mayorOnSite && grossMoney > 0) {
        grossMoney = static_cast<int32_t>(roundf(grossMoney * 1.10f));
    }
    s.lastHourlyMoney = grossMoney;
    s.money += grossMoney;
    if (s.money < 0) s.money = 0;

    // 9. Daily Population Growth & Mortality
    if (newDay && !s.anarchyActive && !s.extremeClimate) {
        s.population += dailyPopGrow;
    }
    int16_t totalMort = climateMort + polMort + (s.anarchyActive ? 2 : 0);
    s.population -= totalMort;
    if (s.population > s.maxPopulation) s.population = s.maxPopulation;
    if (s.population < 0) s.population = 0;
}
