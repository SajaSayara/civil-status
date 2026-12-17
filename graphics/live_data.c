#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "live_data.h"

static const IPCResources *live_ipc = NULL;
static DashboardData snapshot = {0};

int initLiveData(const IPCResources *ipc)
{
    if (!ipc || !ipc->shared)
        return -1;

    live_ipc = ipc;

    snapshot.num_counters = ipc->shared->num_counters;

    if (snapshot.num_counters <= 0)
        return -1;

    snapshot.counters = calloc(
        (size_t)snapshot.num_counters,
        sizeof(Counter)
    );

    if (!snapshot.counters)
        return -1;

    if (updateLiveData() != 0) {
        closeLiveData();
        return -1;
    }

    return 0;
}

static void copyWaitingFamilies(void)
{
    const SharedState *s = live_ipc->shared;

    const Family *families =
        ipc_get_families(live_ipc);

    snapshot.visible_waiting_count = 0;

    for (size_t i = 0; i < s->family_capacity; i++) {

        const Family *family = &families[i];

        if (family->state != FAMILY_WAITING)
            continue;

        int count = snapshot.visible_waiting_count;
        int pos = 0;

        while (pos < count &&
               snapshot.waiting_list[pos].ticket <
               family->ticket) {
            pos++;
        }

        if (pos >= MAX_VISIBLE_FAMILIES)
            continue;

        if (count < MAX_VISIBLE_FAMILIES)
            count++;

        for (int j = count - 1; j > pos; j--) {
            snapshot.waiting_list[j] =
                snapshot.waiting_list[j - 1];
        }

        snapshot.waiting_list[pos].ticket =
            family->ticket;

        snapshot.waiting_list[pos].num_babies =
            family->num_babies;

        snapshot.waiting_list[pos].arrival_time =
            family->arrival_time;

        snapshot.visible_waiting_count = count;
    }
}

int updateLiveData(void)
{
    if (!live_ipc || !snapshot.counters)
        return -1;

    if (sem_lock(live_ipc, SEM_STATE) != 0)
        return -1;

    const SharedState *s = live_ipc->shared;

    snapshot.running = s->running;
    snapshot.stop_reason = s->stop_reason;

    snapshot.arrived_families =
        s->total_arrived_families;

    snapshot.waiting_families =
        s->waiting_families;

    snapshot.registered_babies =
        s->registered_babies;

    snapshot.happy_families =
        s->happy_families;

    snapshot.unhappy_families =
        s->unhappy_families;

    snapshot.rejected_families =
        s->rejected_families;

    snapshot.failed_requests =
        s->failed_requests;

    snapshot.cancelled_requests =
        s->cancelled_requests;

    snapshot.capacity_stalls =
        s->capacity_stalls;

    memcpy(
        snapshot.counters,
        s->counters,
        (size_t)snapshot.num_counters * sizeof(Counter)
    );
    copyWaitingFamilies();

    struct timespec start = s->start_time;

    if (sem_unlock(live_ipc, SEM_STATE) != 0)
        return -1;

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return -1;

    snapshot.elapsed_time =
        (double)(now.tv_sec - start.tv_sec) +
        (now.tv_nsec - start.tv_nsec) / 1e9;

    return 0;
}

const DashboardData *getLiveData(void)
{
    return &snapshot;
}

void closeLiveData(void)
{
    free(snapshot.counters);

    memset(&snapshot, 0, sizeof(snapshot));

    live_ipc = NULL;
}