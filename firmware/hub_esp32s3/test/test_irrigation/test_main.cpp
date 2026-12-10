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

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_auto_does_not_start_before_field_node_reports);
    RUN_TEST(test_auto_starts_on_real_dry_reading);
    RUN_TEST(test_auto_run_stops_when_field_node_goes_offline);
    RUN_TEST(test_ai_does_not_start_without_field_node_data);
    RUN_TEST(test_schedule_does_not_start_without_field_node_data);
    RUN_TEST(test_manual_on_works_without_field_node_data);
    return UNITY_END();
}
