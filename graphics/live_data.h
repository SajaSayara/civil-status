#ifndef LIVE_DATA_H
#define LIVE_DATA_H

#include "ipc.h"

#define MAX_VISIBLE_FAMILIES 8

typedef struct {
    uint64_t ticket;
    int num_babies;
    struct timespec arrival_time;
} WaitingFamily;

typedef struct {
    int running;
    int num_counters;

    StopReason stop_reason;

    double elapsed_time;

    uint64_t arrived_families;
    uint64_t waiting_families;
    uint64_t registered_babies;
    uint64_t happy_families;
    uint64_t unhappy_families;
    uint64_t rejected_families;

    uint64_t failed_requests;
    uint64_t cancelled_requests;
    uint64_t capacity_stalls;
    
    int visible_waiting_count;
WaitingFamily waiting_list[MAX_VISIBLE_FAMILIES];

    Counter *counters;

} DashboardData;

int initLiveData(const IPCResources *ipc);

int updateLiveData(void);

const DashboardData *getLiveData(void);

void closeLiveData(void);

#endif