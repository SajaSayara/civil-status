#ifndef ANIMATION_H
#define ANIMATION_H

#include "live_data.h"

int initAnimation(int num_counters);

void updateAnimation(
    const DashboardData *data,
    float deltaTime
);

void drawAnimation(void);

int isFamilyMoving(int counter_index);

void closeAnimation(void);

#endif