// From the project root run
// cc -std=c11 -x c tests/ClockPresentationTests.c lara/Customization/ClockLayout.m -lm -o /tmp/clock-tests && /tmp/clock-tests
#include "../lara/Customization/ClockPresentation.h"
#include "../lara/Customization/ClockLayout.h"
#include <assert.h>
#include <math.h>
#include <string.h>

int main(void) {
    assert(!strcmp(LaraClockPattern(false, false), "hhmm"));
    assert(!strcmp(LaraClockPattern(false, true), "hhmmss"));
    assert(!strcmp(LaraClockPattern(true, false), "HHmm"));
    assert(!strcmp(LaraClockPattern(true, true), "HHmmss"));

    for (unsigned mode = 0; mode < 4; ++mode) {
        bool use24Hour = mode & 1, seconds = mode & 2;
        unsigned digits = seconds ? 6 : 4, colons = seconds ? 2 : 1;
        assert(strlen(LaraClockPattern(use24Hour, seconds)) == digits);
        for (unsigned width = 280; width <= 440; ++width) {
            LarpClockLayout row = LarpClockMakeLayout(147.2, width, 0.45, 0.25, seconds);
            assert(row.glyphCount == digits + colons);
            assert(row.height > 0 && row.height <= 147.2);
            assert(row.width <= width + 1e-9);
            double drawn = row.height * (digits * 0.45 + colons * 0.25)
                         + (row.glyphCount - 1) * row.spacing;
            assert(fabs(row.width - drawn) < 1e-9);
        }
    }
    assert(!LarpClockMakeLayout(92, 0, 1, 1, true).height);

    unsigned orb[100];
    for (unsigned i = 0; i < 100; ++i) orb[i] = 20;
    LaraClockTimeline plan = LaraClockPlan(orb, 100, true);
    assert(plan.durationMS == 2000 && plan.slots == 20);
    for (unsigned i = 0; i < plan.slots; ++i) assert(plan.index[i] == 5*i);
    assert(LaraClockPlan(orb, 100, false).slots == 100);
    assert(LaraClockPlan(orb, 1, true).slots == 1);
    unsigned uneven[] = {20, 60, 40};
    plan = LaraClockPlan(uneven, 3, true);
    assert(plan.durationMS == 120 && plan.slots == 6);
    assert(!memcmp(plan.index, (unsigned[]){0,1,1,1,2,2}, 6*sizeof(unsigned)));
    assert(!LaraClockPlan(orb, 129, true).slots);
    assert(!LaraClockPlan(NULL, 1, false).slots);
    orb[25] = 0;
    assert(!LaraClockPlan(orb, 100, true).slots);
    return 0;
}
