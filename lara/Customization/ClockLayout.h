#pragma once
#include <stdbool.h>

typedef struct {
    double height;
    double width;
    double spacing;
    unsigned glyphCount;
} LarpClockLayout;

// Fits hours, minutes and optional seconds and AM/PM within the available portrait screen width.
LarpClockLayout LarpClockMakeLayout(double requestedHeight, double availableWidth,
                                  double digitAspect, double colonAspect, bool seconds, bool twelveHour);
