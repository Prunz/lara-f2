#pragma once

#include <stdbool.h>
#include <stdint.h>

// Use fixed-width digits. A final 00...23 field selects the AM/PM image
// from the same timestamp, even on the tick crossing noon or midnight.
static inline const char *LaraClockPattern(bool twelveHour, bool seconds) {
    if (twelveHour) return seconds ? "hhmmssHH" : "hhmmHH";
    return seconds ? "HHmmss" : "HHmm";
}

enum { LaraClockMaxFrames = 128, LaraClockMaxSlots = 400, LaraClockCustomBudget = 20 };

typedef struct {
    unsigned durationMS;
    unsigned slots;
    unsigned index[LaraClockMaxSlots];
} LaraClockTimeline;

// UIImage plays a uniform sequence. Preserve short animations' exact timing
// where possible. For large custom GIFs sample elapsed time, not frame number.
// Repeated indices refer to a single image. Never rewrite the user's file.
static inline LaraClockTimeline LaraClockPlan(const unsigned *delay, unsigned count, bool custom) {
    LaraClockTimeline plan = {0};
    if (!delay || !count || count > LaraClockMaxFrames) return plan;
    unsigned quantum = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (!delay[i] || delay[i] > 10000) return (LaraClockTimeline){0};
        plan.durationMS += delay[i];
        unsigned b = delay[i];
        while (b) {
            unsigned next = quantum % b;
            quantum = b;
            b = next;
        }
    }
    plan.slots = plan.durationMS / quantum;
    if (plan.slots > LaraClockMaxSlots) plan.slots = LaraClockMaxSlots;
    if (custom && count > LaraClockCustomBudget) plan.slots = LaraClockCustomBudget;
    unsigned frame = 0, end = delay[0];
    for (unsigned slot = 0; slot < plan.slots; ++slot) {
        unsigned t = (unsigned)((uint64_t)slot * plan.durationMS / plan.slots);
        while (frame + 1 < count && t >= end) end += delay[++frame];
        plan.index[slot] = frame;
    }
    return plan;
}
