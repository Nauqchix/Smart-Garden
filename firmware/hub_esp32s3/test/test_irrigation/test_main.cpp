// Host-side unit tests for the irrigation controller (pure C++, no Arduino).
// Run: pio test -e native

#include <unity.h>

#include "irrigation.h"

namespace {

const LocalTime kNoClock{};  // NTP not synced

SensorData fieldNode(int soilPct, bool soilOk = true) {
    SensorData s;
    s.soilPct = soilPct;
    s.soilOk = soilOk;
    s.rainPct = 0;
    return s;
}

}  // namespace

void setUp() {}
void tearDown() {}

// --- bug: AUTO watered at boot on the default soil=0 before the C3 reported ---

void test_auto_does_not_start_before_field_node_reports() {
    Irrigation irr;  // default mode AUTO
    SensorData boot;  // soilPct = 0, no field-node data yet
    irr.tick(1000, boot, kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
}

void test_auto_starts_on_real_dry_reading() {
    Irrigation irr;
    irr.tick(1000, fieldNode(30), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    TEST_ASSERT_EQUAL_INT((int)Trigger::PROFILE, (int)irr.trigger());
}

void test_auto_run_stops_when_field_node_goes_offline() {
    Irrigation irr;
    irr.tick(1000, fieldNode(30), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    irr.tick(2000, fieldNode(30, false), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
}

void test_ai_does_not_start_without_field_node_data() {
    Irrigation irr;
    irr.setMode(Mode::AI, 0);
    irr.tick(1000, fieldNode(20, false), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
}

void test_schedule_does_not_start_without_field_node_data() {
    Irrigation irr;
    irr.setMode(Mode::SCHEDULE, 0);
    irr.setSchedule("06:00/300");
    LocalTime sixAm;
    sixAm.valid = true;
    sixAm.yday = 100;
    sixAm.minuteOfDay = 6 * 60;
    sixAm.second = 5;
    irr.tick(1000, fieldNode(30, false), sixAm);
    TEST_ASSERT_FALSE(irr.pumpOn());
}

void test_manual_on_works_without_field_node_data() {
    Irrigation irr;
    irr.setMode(Mode::MANUAL, 0);
    TEST_ASSERT_TRUE(irr.manual(true, 1000, 0));
    irr.tick(2000, SensorData{}, kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
}

// --- bug: a pump switched on by hand kept running after switching to AUTO ---

void test_switch_to_auto_stops_manual_run_when_soil_is_wet() {
    Irrigation irr;
    irr.setMode(Mode::MANUAL, 0);
    irr.manual(true, 1000, 70);
    irr.tick(2000, fieldNode(70), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    irr.setMode(Mode::AUTO, 3000);
    irr.tick(3000, fieldNode(70), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
}

void test_switch_to_auto_hands_dry_soil_to_profile() {
    Irrigation irr;
    irr.setMode(Mode::MANUAL, 0);
    irr.manual(true, 1000, 20);
    irr.setMode(Mode::AUTO, 2000);
    irr.tick(2000, fieldNode(20), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    TEST_ASSERT_EQUAL_INT((int)Trigger::PROFILE, (int)irr.trigger());
}

void test_switch_to_manual_keeps_manual_run() {
    Irrigation irr;  // AUTO
    irr.tick(1000, fieldNode(70), kNoClock);
    irr.manual(true, 1500, 70);  // manual override in AUTO
    irr.setMode(Mode::MANUAL, 2000);
    irr.tick(2500, fieldNode(70), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    TEST_ASSERT_EQUAL_INT((int)Trigger::MANUAL, (int)irr.trigger());
}

// --- bug: AUTO restarted at once after the 15-min safety cut-off (probe reading dry) ---

void test_auto_waits_after_max_run_cutoff() {
    Irrigation irr;
    irr.tick(1000, fieldNode(0), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    const uint32_t cut = 1000 + MAX_PUMP_RUN_S * 1000UL;
    irr.tick(cut, fieldNode(0), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
    irr.tick(cut + 1000, fieldNode(0), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
    irr.tick(cut + MAX_RUN_COOLDOWN_S * 1000UL + 1000, fieldNode(0), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
}

void test_manual_off_does_not_shorten_cooldown() {
    Irrigation irr;
    irr.tick(1000, fieldNode(0), kNoClock);
    const uint32_t cut = 1000 + MAX_PUMP_RUN_S * 1000UL;
    irr.tick(cut, fieldNode(0), kNoClock);  // safety cut-off -> 10 min cooldown
    irr.manual(false, cut + 1000, 0);       // 60 s manual lockout must not replace it
    irr.tick(cut + (MANUAL_OFF_LOCKOUT_S + 5) * 1000UL, fieldNode(0), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
}

// --- bug: hub kept a manual run "on" while the C3 rain fail-safe had cut the relay ---

void test_flood_stops_manual_override_in_auto() {
    Irrigation irr;  // AUTO
    irr.tick(1000, fieldNode(70), kNoClock);
    irr.manual(true, 1500, 70);
    TEST_ASSERT_TRUE(irr.pumpOn());
    SensorData flood = fieldNode(70);
    flood.rainPct = FLOOD_RAIN_PCT;
    irr.tick(2000, flood, kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
    TEST_ASSERT_FALSE(irr.manual(true, 2500, 70));  // refused while flooding in AUTO
    TEST_ASSERT_FALSE(irr.pumpOn());
}

void test_manual_mode_ignores_flood_interlock() {
    Irrigation irr;
    irr.setMode(Mode::MANUAL, 0);
    SensorData flood = fieldNode(70);
    flood.rainPct = 90;
    irr.tick(1000, flood, kNoClock);
    TEST_ASSERT_TRUE(irr.manual(true, 1500, 70));
    irr.tick(2000, flood, kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
}

void test_manual_off_in_auto_blocks_restart_for_lockout() {
    Irrigation irr;
    irr.tick(1000, fieldNode(20), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
    irr.manual(false, 2000, 20);
    irr.tick(3000, fieldNode(20), kNoClock);
    TEST_ASSERT_FALSE(irr.pumpOn());
    irr.tick(2000 + (MANUAL_OFF_LOCKOUT_S + 1) * 1000UL, fieldNode(20), kNoClock);
    TEST_ASSERT_TRUE(irr.pumpOn());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_auto_does_not_start_before_field_node_reports);
    RUN_TEST(test_auto_starts_on_real_dry_reading);
    RUN_TEST(test_auto_run_stops_when_field_node_goes_offline);
    RUN_TEST(test_ai_does_not_start_without_field_node_data);
    RUN_TEST(test_schedule_does_not_start_without_field_node_data);
    RUN_TEST(test_manual_on_works_without_field_node_data);
    RUN_TEST(test_switch_to_auto_stops_manual_run_when_soil_is_wet);
    RUN_TEST(test_switch_to_auto_hands_dry_soil_to_profile);
    RUN_TEST(test_switch_to_manual_keeps_manual_run);
    RUN_TEST(test_auto_waits_after_max_run_cutoff);
    RUN_TEST(test_manual_off_does_not_shorten_cooldown);
    RUN_TEST(test_flood_stops_manual_override_in_auto);
    RUN_TEST(test_manual_mode_ignores_flood_interlock);
    RUN_TEST(test_manual_off_in_auto_blocks_restart_for_lockout);
    return UNITY_END();
}
