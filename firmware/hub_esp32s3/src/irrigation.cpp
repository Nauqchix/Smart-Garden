#include "irrigation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ai_model.h"

namespace {
constexpr uint32_t AI_COOLDOWN_S = 600;  // let water soak in before AI decides again
}  // namespace

int Irrigation::priority(Trigger t) {
    switch (t) {
        case Trigger::MANUAL: return 100;
        case Trigger::SCHEDULE: return 75;
        case Trigger::PROFILE: return 50;
        case Trigger::AI: return 25;
        case Trigger::DEVICE: return 10;
        default: return 0;
    }
}

bool Irrigation::allowedInMode(Trigger t) const {
    switch (t) {
        case Trigger::PROFILE: return mode_ == Mode::AUTO;
        case Trigger::SCHEDULE: return mode_ == Mode::SCHEDULE;
        case Trigger::AI: return mode_ == Mode::AI;
        default: return true;  // MANUAL / DEVICE keep running across modes
    }
}

void Irrigation::setMode(Mode m, uint32_t nowMs) {
    if (m == mode_) return;
    mode_ = m;
    // Changing mode hands the pump to the new mode: an automatic run that does not belong
    // to it stops, and so does a manual run unless the new mode is MANUAL. Otherwise a pump
    // switched on by hand kept running in AUTO even with wet soil. The new mode decides on
    // the next tick (AUTO starts again right away if the soil is dry).
    if (pumpOn() && (!allowedInMode(active_) || (active_ == Trigger::MANUAL && m != Mode::MANUAL))) {
        stop(nowMs, lastSoil_);
    }
}

void Irrigation::lockFor(uint32_t nowMs, uint32_t seconds) {
    const uint32_t until = nowMs + seconds * 1000UL;
    if (lockSet_ && (int32_t)(lockUntilMs_ - until) > 0) return;  // keep the longer lock
    lockUntilMs_ = until;
    lockSet_ = true;
}

void Irrigation::setThresholds(int minSoil, int maxSoil) {
    if (minSoil < 0) minSoil = 0;
    if (maxSoil > 100) maxSoil = 100;
    if (maxSoil <= minSoil) maxSoil = minSoil + 1;
    minSoil_ = minSoil;
    maxSoil_ = maxSoil;
}

void Irrigation::setRainStop(int pct) {
    if (pct < 10) pct = 10;
    if (pct > 100) pct = 100;
    rainStop_ = pct;
}

size_t Irrigation::setSchedule(const char *spec) {
    slotCount_ = 0;
    if (!spec) return 0;
    const char *p = spec;
    while (*p && slotCount_ < MAX_SLOTS) {
        while (*p == ' ' || *p == ',' || *p == ';') ++p;
        if (!*p) break;
        int hh = -1, mm = -1;
        unsigned long dur = 0;
        int consumed = 0;
        if (sscanf(p, "%d:%d/%lu%n", &hh, &mm, &dur, &consumed) == 3 && hh >= 0 && hh < 24 &&
            mm >= 0 && mm < 60 && dur > 0) {
            slots_[slotCount_++] = {hh * 60 + mm, (uint32_t)dur, -1};
            p += consumed;
        } else {
            while (*p && *p != ',' && *p != ';') ++p;
        }
    }
    return slotCount_;
}

void Irrigation::pushEvent(const IrrigationEvent &ev) {
    if (evCount_ == MAX_EVENTS) {
        evHead_ = (evHead_ + 1) % MAX_EVENTS;
        --evCount_;
    }
    events_[(evHead_ + evCount_) % MAX_EVENTS] = ev;
    ++evCount_;
}

bool Irrigation::popEvent(IrrigationEvent &ev) {
    if (!evCount_) return false;
    ev = events_[evHead_];
    evHead_ = (evHead_ + 1) % MAX_EVENTS;
    --evCount_;
    return true;
}

bool Irrigation::start(Trigger t, uint32_t durationS, int prio, uint32_t nowMs, int soilPct) {
    if (pumpOn()) {
        if (activePrio_ >= prio) return false;
        stop(nowMs, soilPct);
    }
    active_ = t;
    activePrio_ = prio;
    startMs_ = nowMs;
    plannedS_ = durationS;
    pushEvent({true, t, 0, soilPct});
    return true;
}

void Irrigation::stop(uint32_t nowMs, int soilPct) {
    if (!pumpOn()) return;
    const Trigger t = active_;
    pushEvent({false, t, (nowMs - startMs_) / 1000, soilPct});
    if (t == Trigger::AI) lockFor(nowMs, AI_COOLDOWN_S);
    active_ = Trigger::NONE;
    activePrio_ = 0;
    plannedS_ = 0;
}

bool Irrigation::manual(bool on, uint32_t nowMs, int soilPct) {
    if (on) {
        if (active_ == Trigger::MANUAL) return true;
        // in an automatic mode the flood interlock wins over a manual ON (the C3 would
        // cut the relay anyway); in MANUAL mode the user is in full control
        if (flooding()) return false;
        return start(Trigger::MANUAL, 0, priority(Trigger::MANUAL), nowMs, soilPct) || pumpOn();
    }
    stop(nowMs, soilPct);
    lockFor(nowMs, MANUAL_OFF_LOCKOUT_S);
    return true;
}

void Irrigation::tick(uint32_t nowMs, const SensorData &s, const LocalTime &t) {
    lastSoil_ = s.soilPct;
    lastRain_ = s.rainPct;
    lastFieldOk_ = s.soilOk;
    // Soil and rain come from the C3 field node. Without live data (boot, node offline)
    // automatic modes must not act on the default/stale values; MANUAL still works.
    const bool haveField = s.soilOk;
    const bool raining = s.rainPct >= rainStop_;

    // 1) stop conditions
    if (pumpOn()) {
        const uint32_t runS = (nowMs - startMs_) / 1000;
        if (runS >= MAX_PUMP_RUN_S) {
            stop(nowMs, s.soilPct);
            // safety cut-off: without a pause AUTO restarted at once when the soil probe
            // kept reading dry (probe out of the soil), so the pump never really stopped
            lockFor(nowMs, MAX_RUN_COOLDOWN_S);
        } else if (active_ != Trigger::MANUAL && !haveField) {
            stop(nowMs, s.soilPct);  // lost field-node data: stop automatic watering
        } else if (active_ != Trigger::MANUAL && raining) {
            stop(nowMs, s.soilPct);  // stop automatic watering when rain is detected
        } else if (flooding()) {
            // flood level in an automatic mode stops a manual override too, the same rule
            // as the C3's local fail-safe, so hub and relay never disagree about the pump
            stop(nowMs, s.soilPct);
        } else if (plannedS_ > 0 && runS >= plannedS_) {
            stop(nowMs, s.soilPct);
        } else if ((active_ == Trigger::PROFILE || active_ == Trigger::AI) && s.soilPct >= stopTarget()) {
            stop(nowMs, s.soilPct);
        } else if (!allowedInMode(active_)) {
            stop(nowMs, s.soilPct);
        }
    }

    // 2) start conditions for the current mode (lock read after the stops above, which may set it)
    const bool locked = lockSet_ && (int32_t)(nowMs - lockUntilMs_) < 0;
    if (lockSet_ && !locked) lockSet_ = false;
    if (!haveField) return;
    switch (mode_) {
        case Mode::MANUAL:
            break;
        case Mode::AUTO:
            if (!pumpOn() && !locked && !raining && s.soilPct <= minSoil_) {
                start(Trigger::PROFILE, 0, priority(Trigger::PROFILE), nowMs, s.soilPct);
            }
            break;
        case Mode::SCHEDULE:
            if (!t.valid || raining) break;
            for (size_t i = 0; i < slotCount_; ++i) {
                Slot &sl = slots_[i];
                const int sinceS = (t.minuteOfDay - sl.minuteOfDay) * 60 + t.second;
                if (sinceS < 0 || sinceS >= (int)SCHEDULE_WINDOW_S || sl.firedYday == t.yday) continue;
                sl.firedYday = t.yday;
                const int prio = s.soilPct < minSoil_ ? priority(Trigger::MANUAL) + 1 : priority(Trigger::SCHEDULE);
                start(Trigger::SCHEDULE, sl.durationS, prio, nowMs, s.soilPct);
            }
            break;
        case Mode::AI:
            if (!pumpOn() && !locked && !raining &&
                ai_should_water(s.tempC, s.humidity, s.soilPct, s.luxOk ? s.lux : NAN, s.rainPct,
                                minSoil_)) {
                start(Trigger::AI, AI_WATER_S, priority(Trigger::AI), nowMs, s.soilPct);
            }
            break;
    }
}

void Irrigation::nextIrrigationText(char *out, size_t n, const LocalTime &t) const {
    if (pumpOn()) {
        snprintf(out, n, "Watering now (%s)", triggerName(active_));
        return;
    }
    switch (mode_) {
        case Mode::MANUAL:
            snprintf(out, n, "Manual control");
            return;
        case Mode::AUTO:
            snprintf(out, n, "Soil<=%d%% & Rain<%d%%", minSoil_, rainStop_);
            return;
        case Mode::AI:
            snprintf(out, n, "AI (TinyML active)");
            return;
        case Mode::SCHEDULE:
            break;
    }
    if (!slotCount_) { snprintf(out, n, "No schedule set"); return; }
    if (!t.valid) { snprintf(out, n, "Clock not synced"); return; }
    int best = -1, bestDelta = 24 * 60 + 1;
    for (size_t i = 0; i < slotCount_; ++i) {
        int d = slots_[i].minuteOfDay - t.minuteOfDay;
        if (d <= 0) d += 24 * 60;
        if (d < bestDelta) { bestDelta = d; best = (int)i; }
    }
    const Slot &sl = slots_[best];
    snprintf(out, n, "%02d:%02d (SCHEDULE, %lu s)", sl.minuteOfDay / 60, sl.minuteOfDay % 60,
             (unsigned long)sl.durationS);
}
