#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "board_mapper.h"
#include "city_logic.h"

static int testsPassed = 0;

#define RUN_TEST(fn)                                                    \
    do {                                                                \
        fn();                                                           \
        testsPassed++;                                                  \
        printf("[PASS] %s\n", #fn);                                     \
    } while (0)

static void testInitialStateAnd7Specs() {
    CityState s;
    initCityState(s);
    assert(s.money == 1000);
    assert(s.population == 10);
    assert(s.maxPopulation == 10);
    assert(fabsf(s.happiness - 70.0f) < 0.01f);
    assert(s.isBlockBUnlocked == false);
    assert(s.gameMonth == 1 && s.gameDay == 1 && s.gameHour == 8);

    assert(getBuildingSpec(BLDG_RUMAH).w == 2 && getBuildingSpec(BLDG_RUMAH).h == 2);
    assert(getBuildingSpec(BLDG_HUTAN).w == 2 && getBuildingSpec(BLDG_HUTAN).h == 1);
    assert(getBuildingSpec(BLDG_PATUNG_MERDEKA).w == 8 && getBuildingSpec(BLDG_PATUNG_MERDEKA).h == 2);
}

static void testPermitsRequirementsAndVisionReconciliation() {
    CityState s;
    initCityState(s);

    // Patung Merdeka requires >= 50 pop
    s.money = 10000;
    assert(purchaseBuildingPermit(s, BLDG_PATUNG_MERDEKA) == false);

    // 1st Pabrik allowed (10 pop >= 10), 2nd Pabrik rejected (need 20 pop)
    assert(purchaseBuildingPermit(s, BLDG_PABRIK) == true);
    assert(purchaseBuildingPermit(s, BLDG_PABRIK) == false);

    // Place Pabrik on Land A (gx=4, gy=4) -> activates!
    VisionDetection d1 = {BLDG_PABRIK, 4, 4, 0.92f};
    assert(reconcileVisionFrame(s, &d1, 1) == 1);
    assert(s.buildings[0].status == BSTATUS_ACTIVE);

    // Unpermitted Rumah on Land A (gx=10, gy=5) -> flagged ILLEGAL
    VisionDetection d2[2] = {d1, {BLDG_RUMAH, 10, 5, 0.88f}};
    assert(reconcileVisionFrame(s, d2, 2) == 1);
    assert(s.buildings[1].status == BSTATUS_ILLEGAL);

    // Land B detection (gy=15 > 11) ignored while locked
    VisionDetection d3[3] = {d2[0], d2[1], {BLDG_HUTAN, 6, 15, 0.9f}};
    reconcileVisionFrame(s, d3, 3);
    assert(s.buildings[2].status == BSTATUS_EMPTY);

    // Missing for 3 consecutive frames removes building 1 (illegal rumah)
    for (int f = 0; f < REMOVE_MISS_FRAMES; ++f) {
        reconcileVisionFrame(s, &d1, 1);
    }
    assert(s.buildings[1].status == BSTATUS_EMPTY);
}

static void testEconomyEnergyBlackoutAndBleBoost() {
    CityState s;
    initCityState(s);
    s.money = 2000;

    // Buy PLTN (+10E) and Pabrik (+Rp100, -5E, +5 Pol)
    assert(purchaseBuildingPermit(s, BLDG_PLTN) == true);
    assert(purchaseBuildingPermit(s, BLDG_PABRIK) == true);
    VisionDetection objs[2] = {
        {BLDG_PLTN, 2, 2, 0.95f},
        {BLDG_PABRIK, 8, 4, 0.91f}
    };
    reconcileVisionFrame(s, objs, 2);
    int32_t moneyBefore = s.money;

    // Normal hourly tick: +Rp100, Energy 10 >= 5 (no blackout)
    runHourlyTick(s);
    assert(s.blackoutActive == false);
    assert(s.lastHourlyMoney == 100);
    assert(s.money == moneyBefore + 100);

    // BLE Mayor On-Site (+10%): +Rp110
    s.mayorOnSite = true;
    runHourlyTick(s);
    assert(s.lastHourlyMoney == 110);

    // Remove PLTN -> Blackout (0 < 5), income halved: 100/2 = 50, +10% = 55
    for (int f = 0; f < REMOVE_MISS_FRAMES; ++f) {
        reconcileVisionFrame(s, &objs[1], 1);
    }
    runHourlyTick(s);
    assert(s.blackoutActive == true);
    assert(s.lastHourlyMoney == 55);
}

static void testDht11ClimateAndAnarchyPenalties() {
    CityState s;
    initCityState(s);
    s.money = 2000;
    assert(purchaseBuildingPermit(s, BLDG_PLTN) == true);
    VisionDetection pltn = {BLDG_PLTN, 2, 2, 0.9f};
    reconcileVisionFrame(s, &pltn, 1);

    // Extreme heat (39 C) -> -40% PLTN energy (6 instead of 10), -6 Hap, -2 Pop mortality
    s.landA = {39.0f, 60.0f, 300, 10.0f, true};
    runHourlyTick(s);
    assert(s.extremeClimate == true);
    assert(s.energyProduced == 6);
    assert(s.population == 8);
    assert(fabsf(s.happiness - 64.0f) < 0.01f);

    // Force Anarchy (<30 happiness) -> -2 Pop mortality & anarchyActive=true
    s.landA = {27.0f, 60.0f, 300, 10.0f, true};
    s.happiness = 20.0f;
    runHourlyTick(s);
    assert(s.anarchyActive == true);
    assert(s.population == 6);
}

static void testLandBUnlockDailyPopAndMonthlyEvents() {
    CityState s;
    initCityState(s);
    s.money = 3000;

    // Buy Land B (Rp 1500) + Rumah (Rp 200) -> +10 MaxPop (20), +5 move-in (15)
    assert(purchaseLandB(s) == true);
    assert(s.money == 1500);
    assert(purchaseBuildingPermit(s, BLDG_RUMAH) == true);
    VisionDetection rumahB = {BLDG_RUMAH, 6, 16, 0.9f};
    reconcileVisionFrame(s, &rumahB, 1);
    assert(s.maxPopulation == 20);
    assert(s.population == 15);

    // Sell Rumah -> 50% refund (+Rp 100)
    uint16_t rid = s.buildings[0].id;
    assert(sellBuildingById(s, rid) == true);
    assert(s.money == 1400);

    // Run 30 days (720 hours) -> must trigger >= 3 random events in month 1
    CityState evTest;
    initCityState(evTest);
    int maxEventsSeen = 0;
    for (int h = 0; h < 720; ++h) {
        runHourlyTick(evTest);
        if (evTest.eventsThisMonth > maxEventsSeen) {
            maxEventsSeen = evTest.eventsThisMonth;
        }
    }
    assert(maxEventsSeen >= 3);
}

static void testBoardMapperAndDeduplication() {
    uint8_t gx = 0, gy = 0;
    assert(mapNormToGrid(0.10f, 0.10f, gx, gy) == true);
    assert(isLandBCoord(gy) == false);

    assert(mapNormToGrid(0.80f, 0.85f, gx, gy) == true);
    assert(isLandBCoord(gy) == true);
    assert(gx >= 15 && gy >= 17);

    // Deduplicate two nearby FOMO boxes for same building
    VisionDetection raw[3] = {
        {BLDG_GEDUNG, 10, 6, 0.72f},
        {BLDG_GEDUNG, 11, 6, 0.91f},
        {BLDG_SUNGAI, 2, 14, 0.85f}
    };
    VisionDetection out[MAX_BUILDINGS];
    int n = deduplicateDetections(raw, 3, out, MAX_BUILDINGS);
    assert(n == 2);
    assert(out[0].type == BLDG_GEDUNG && out[0].gx == 11);

    // TwoFrameFilter: frame 1 phantom rejected, frame 2 persistent accepted
    TwoFrameFilter tf;
    VisionDetection filtered[MAX_BUILDINGS];
    assert(tf.filter(out, n, filtered, MAX_BUILDINGS) == 0);
    assert(tf.filter(out, n, filtered, MAX_BUILDINGS) == 2);
}

static void testRealPlusVirtualAveragingAndCooling() {
    CityState s;
    initCityState(s);
    s.money = 2000;
    updateLandSensorRaw(s.landA, 30.0f, 60.0f, 100, 10.0f, true);
    updateFusedLandTelemetry(s);
    assert(fabsf(s.landA.tempC - 30.0f) < 0.01f);

    // Place Sungai (-4.0C virtual, +6% hum) + Hutan (-5.0C virtual, +8% hum) on Land A
    assert(purchaseBuildingPermit(s, BLDG_SUNGAI) == true);
    assert(purchaseBuildingPermit(s, BLDG_HUTAN) == true);
    VisionDetection cool[2] = {
        {BLDG_SUNGAI, 4, 4, 0.90f},
        {BLDG_HUTAN, 10, 5, 0.90f}
    };
    reconcileVisionFrame(s, cool, 2);
    // Real = 30.0C, Virtual = 30 - 9 = 21.0C -> Avg = 25.5C; Hum Real=60, Virtual=74 -> Avg=67%
    assert(fabsf(s.landA.realTempC - 30.0f) < 0.01f);
    assert(fabsf(s.landA.virtualTempC - 21.0f) < 0.01f);
    assert(fabsf(s.landA.tempC - 25.5f) < 0.01f);
    assert(fabsf(s.landA.humPct - 67.0f) < 0.01f);
}

int main() {
    RUN_TEST(testInitialStateAnd7Specs);
    RUN_TEST(testPermitsRequirementsAndVisionReconciliation);
    RUN_TEST(testEconomyEnergyBlackoutAndBleBoost);
    RUN_TEST(testDht11ClimateAndAnarchyPenalties);
    RUN_TEST(testLandBUnlockDailyPopAndMonthlyEvents);
    RUN_TEST(testBoardMapperAndDeduplication);
    RUN_TEST(testRealPlusVirtualAveragingAndCooling);

    printf("\nAll %d unit tests passed!\n", testsPassed);
    return 0;
}
