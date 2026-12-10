
#include "supervisor.h"

#include <stdio.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>

// Local signal-safe shutdown flag
static volatile sig_atomic_t stop_requested = 0;

// Signal handler
static void handle_stop_signal(int signo)
{
    (void)signo;
    stop_requested = 1;
}

// Install signal handlers
int supervisor_install_signals(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));

    action.sa_handler = handle_stop_signal;

    sigemptyset(&action.sa_mask);

    action.sa_flags = 0;

    if (sigaction(SIGINT, &action, NULL) == -1)
        return -1;

    if (sigaction(SIGTERM, &action, NULL) == -1)
        return -1;

    return 0;
}

// Check local shutdown flag
int supervisor_stop_requested(void)
{
    return stop_requested != 0;
}

// Stop the simulation while holding SEM_STATE
static void stop_locked(
    SharedState *shared,
    StopReason reason)
{
    if (shared->running) {

        shared->running = 0;
        shared->stop_reason = reason;
    }
}

// Request simulation shutdown
int supervisor_request_stop(
    const IPCResources *ipc,
    StopReason reason)
{
    if (!ipc || !ipc->shared ||
        reason == STOP_NONE)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    stop_locked(ipc->shared, reason);

    return sem_unlock(ipc, SEM_STATE);
}

// Evaluate termination conditions
int supervisor_check_stop(
    const Config *config,
    const IPCResources *ipc)
{
    if (!config || !ipc || !ipc->shared)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    SharedState *shared = ipc->shared;

    StopReason reason = STOP_NONE;

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {

        sem_unlock(ipc, SEM_STATE);
        return -1;
    }

    double elapsed =
        (double)(now.tv_sec -
                 shared->start_time.tv_sec) +

        (now.tv_nsec -
         shared->start_time.tv_nsec) / 1e9;

    if (stop_requested) {

        reason = STOP_EXTERNAL;

    } else if (elapsed >=
               config->max_simulation_time) {

        reason = STOP_TIME_LIMIT;

    } else if (shared->registered_babies >=
               (uint64_t)config->max_registered_babies) {

        reason = STOP_REGISTERED_LIMIT;

    } else if (shared->unhappy_families >=
               (uint64_t)config->max_unhappy_families) {

        reason = STOP_UNHAPPY_LIMIT;

    } else {

        for (int i = 0;
             i < shared->num_counters;
             i++) {

            if (shared->counters[i].registered_babies >=
                (uint64_t)config->max_babies_per_counter) {

                reason = STOP_COUNTER_LIMIT;
                break;
            }
        }
    }

    if (reason != STOP_NONE)
        stop_locked(shared, reason);

    int stopped = !shared->running;

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return stopped;
}

// Convert stop reason to readable text
const char *supervisor_stop_reason(
    StopReason reason)
{
    switch (reason) {

        case STOP_NONE:
            return "Simulation running";

        case STOP_TIME_LIMIT:
            return "Simulation time limit reached";

        case STOP_REGISTERED_LIMIT:
            return "Registered babies limit reached";

        case STOP_UNHAPPY_LIMIT:
            return "Unhappy families limit reached";

        case STOP_COUNTER_LIMIT:
            return "Counter registration limit reached";

        case STOP_EXTERNAL:
            return "External shutdown requested";

        case STOP_ERROR:
            return "Simulation error";

        default:
            return "Unknown stop reason";
    }
}

// Print summary after all children have exited
void supervisor_print_summary(
    const IPCResources *ipc)
{
    if (!ipc || !ipc->shared)
        return;

    const SharedState *s = ipc->shared;

    printf("\n====================================\n");
    printf("       FINAL SIMULATION SUMMARY\n");
    printf("====================================\n");

    printf("Stop reason: %s\n",
           supervisor_stop_reason(s->stop_reason));

    printf("Arrived families: %" PRIu64 "\n",
           s->total_arrived_families);

    printf("Waiting families: %" PRIu64 "\n",
           s->waiting_families);

    printf("Registered babies: %" PRIu64 "\n",
           s->registered_babies);

    printf("Happy families: %" PRIu64 "\n",
           s->happy_families);

    printf("Unhappy families: %" PRIu64 "\n",
           s->unhappy_families);

    printf("Rejected families: %" PRIu64 "\n",
           s->rejected_families);

    printf("Failed requests: %" PRIu64 "\n",
           s->failed_requests);

    printf("Cancelled requests: %" PRIu64 "\n",
           s->cancelled_requests);

    printf("Capacity stalls: %" PRIu64 "\n",
           s->capacity_stalls);

    printf("Family capacity: %zu\n",
           s->family_capacity);

    printf("\n=== Counter Statistics ===\n");

    for (int i = 0; i < s->num_counters; i++) {

        const Counter *c = &s->counters[i];

        printf("\nCounter %d\n", c->counter_id);

        printf("Registered babies: %" PRIu64 "\n",
               c->registered_babies);

        printf("Served families: %" PRIu64 "\n",
               c->served_families);
    }

    printf("\n====================================\n");
}

