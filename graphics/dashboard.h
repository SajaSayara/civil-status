#ifndef DASHBOARD_H
#define DASHBOARD_H

#include "config.h"

#define DASHBOARD_COUNTERS_PER_PAGE 5

void initDashboard(const Config *config);

void drawDashboard(void);

int getCounterPageStart(void);

int getVisibleCounterCount(void);

int getCounterCardGeometry(
    int counter_index,
    float *x,
    float *width
);

int dashboardMouse(float x, float y);

#endif