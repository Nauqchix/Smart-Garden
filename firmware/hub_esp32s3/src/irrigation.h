#pragma once

// Irrigation controller: modes, trigger priority, AUTO thresholds, schedule slots, AI mode.
// Ported from Watering_System_gateway/gateway_v3_no_pump_cmd.py. Plain C++ (no Arduino calls)
// so the logic does not depend on hardware timing.

#include <stddef.h>
#include <stdint.h>

#include "garden_types.h"

struct IrrigationEvent {
    bool start;
    Trigger trigger;
    uint32_t durationS;  // only for STOP
    int soilPct;
};

struct LocalTime {
    bool valid = false;  // NTP synced
    int yday = 0;        // day of year
    int minuteOfDay = 0; // 0..1439
    int second = 0;
};

class Irrigation {
public:
    static constexpr size_t MAX_SLOTS = 8;
    static constexpr size_t MAX_EVENTS = 8;

    void setMode(Mode m, uint32_t nowMs);
    Mode mode() const { return mode_; }

    void setThresholds(int minSoil, int maxSoil);
    int minSoil() const { return minSoil_; }
    int maxSoil() const { return maxSoil_; }
    int stopTarget() const { return (minSoil_ + maxSoil_) / 2; }

    // "06:00/300,17:30/300" -> HH:MM start, duration in seconds. Returns slots parsed.
    size_t setSchedule(const char *spec);
    size_t slotCount() const { return slotCount_; }

    // Manual command (RPC setPump, web UI, push button). Returns true if the pump state matches.
    bool manual(bool on, uint32_t nowMs, int soilPct);

    // Call every loop.
    void tick(uint32_t nowMs, const SensorData &s, const LocalTime &t);

    bool pumpOn() const { return active_ != Trigger::NONE; }
    Trigger trigger() const { return active_; }
    uint32_t runningS(uint32_t nowMs) const { return pumpOn() ? (nowMs - startMs_) / 1000 : 0; }

    void nextIrrigationText(char *out, size_t n, const LocalTime &t) const;

    bool popEvent(IrrigationEvent &ev);

private:
    struct Slot { int minuteOfDay; uint32_t durationS; int firedYday; };

    static int priority(Trigger t);
    bool start(Trigger t, uint32_t durationS, int prio, uint32_t nowMs, int soilPct);
    void stop(uint32_t nowMs, int soilPct);
    void pushEvent(const IrrigationEvent &ev);
    bool allowedInMode(Trigger t) const;

    Mode mode_ = Mode::AUTO;
    int minSoil_ = 40;
    int maxSoil_ = 80;
    Slot slots_[MAX_SLOTS] = {};
    size_t slotCount_ = 0;

    Trigger active_ = Trigger::NONE;
    int activePrio_ = 0;
    uint32_t startMs_ = 0;
    uint32_t plannedS_ = 0;     // 0 = no duration limit (still capped by MAX_PUMP_RUN_S)
    uint32_t lockUntilMs_ = 0;  // AUTO/AI blocked until then (manual OFF / AI cooldown)
    bool lockSet_ = false;
    int lastSoil_ = 0;

    IrrigationEvent events_[MAX_EVENTS] = {};
    size_t evHead_ = 0, evCount_ = 0;
};
