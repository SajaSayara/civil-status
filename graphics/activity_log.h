#ifndef ACTIVITY_LOG_H
#define ACTIVITY_LOG_H

#include "live_data.h"

int initActivityLog(const DashboardData *data);

void updateActivityLog(const DashboardData *data);

void drawActivityLog(void);

void closeActivityLog(void);

#endif