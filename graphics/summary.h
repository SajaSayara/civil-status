#ifndef SUMMARY_H
#define SUMMARY_H

#include "common.h"

typedef struct {
    StopReason stop_reason;

    int num_counters;
    int success;

    double elapsed_time;

    uint64_t arrived_families;
    uint64_t registered_babies;
    uint64_t happy_families;
    uint64_t unhappy_families;
    uint64_t rejected_families;
    uint64_t cancelled_requests;
    uint64_t failed_requests;
    uint64_t capacity_stalls;

    Counter *counters;

} FinalSummary;

int captureFinalSummary(
    FinalSummary *summary,
    const SharedState *shared,
    int success
);

int showFinalSummary(
    const FinalSummary *summary
);

void freeFinalSummary(
    FinalSummary *summary
);

#endif