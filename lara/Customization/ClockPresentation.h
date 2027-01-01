#pragma once

#include <stdbool.h>
#include <stdint.h>

// The image row takes exactly four or six decimal digits in either mode.
static inline const char *LaraClockPattern(bool use24Hour, bool seconds) {
    if (use24Hour) return seconds ? "HHmmss" : "HHmm";
    return seconds ? "hhmmss" : "hhmm";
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
