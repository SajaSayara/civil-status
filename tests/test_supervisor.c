
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <signal.h>

#include "config.h"
#include "ipc.h"
#include "supervisor.h"

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "[FAIL] %s\n", message); \
            goto cleanup; \
        } \
        printf("[PASS] %s\n", message); \
    } while (0)

// Reset simulation state between test cases
static void reset_state(SharedState *s)
{
    s->running = 1;
    s->stop_reason = STOP_NONE;

    s->registered_babies = 0;
    s->unhappy_families = 0;

    for (int i = 0; i < s->num_counters; i++)
        s->counters[i].registered_babies = 0;

    clock_gettime(CLOCK_MONOTONIC, &s->start_time);
}

int main(int argc, char *argv[])
{
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    IPCResources ipc;

    size_t capacity;

    int result = EXIT_FAILURE;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (calculate_family_capacity(
            &config, &capacity) != 0 ||
        ipc_init(&config, capacity, &ipc) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    SharedState *s = ipc.shared;

    printf("\n=== Supervisor Tests ===\n\n");

    // Test normal operation
    reset_state(s);

    CHECK(supervisor_check_stop(&config, &ipc) == 0 &&
          s->running == 1,
          "Normal simulation continues");

    // Test time limit
    reset_state(s);

    s->start_time.tv_sec -=
        config.max_simulation_time + 1;

    CHECK(supervisor_check_stop(&config, &ipc) == 1 &&
          s->stop_reason == STOP_TIME_LIMIT,
          "Simulation time limit");

    // Test registered babies limit
    reset_state(s);

    s->registered_babies =
        config.max_registered_babies;

    CHECK(supervisor_check_stop(&config, &ipc) == 0 &&
          s->running == 1,
          "Registered babies: equality does not stop simulation");

    s->registered_babies++;

    CHECK(supervisor_check_stop(&config, &ipc) == 1 &&
          s->stop_reason == STOP_REGISTERED_LIMIT,
          "Registered babies limit");

    // Test unhappy families limit
    reset_state(s);

    s->unhappy_families =
        config.max_unhappy_families;

    CHECK(supervisor_check_stop(&config, &ipc) == 0 &&
          s->running == 1,
          "Unhappy families: equality does not stop simulation");

    s->unhappy_families++;

    CHECK(supervisor_check_stop(&config, &ipc) == 1 &&
          s->stop_reason == STOP_UNHAPPY_LIMIT,
          "Unhappy families limit");

    // Test individual counter limit
    reset_state(s);

    s->counters[0].registered_babies =
        config.max_babies_per_counter;

    CHECK(supervisor_check_stop(&config, &ipc) == 0 &&
          s->running == 1,
          "Individual counter: equality does not stop simulation");

    s->counters[0].registered_babies++;

    CHECK(supervisor_check_stop(&config, &ipc) == 1 &&
          s->stop_reason == STOP_COUNTER_LIMIT,
          "Individual counter limit");

    // Test explicit error shutdown
    reset_state(s);

    CHECK(supervisor_request_stop(
              &ipc, STOP_ERROR) == 0 &&
          s->running == 0 &&
          s->stop_reason == STOP_ERROR,
          "System error shutdown");

    // Test preservation of original stop reason
    CHECK(supervisor_request_stop(
              &ipc, STOP_EXTERNAL) == 0 &&
          s->stop_reason == STOP_ERROR,
          "Original stop reason preserved");

    // Test signal handling
    reset_state(s);

    CHECK(supervisor_install_signals() == 0,
          "Signal handlers installed");

    CHECK(raise(SIGINT) == 0 &&
          supervisor_stop_requested(),
          "SIGINT detected");

    CHECK(supervisor_check_stop(&config, &ipc) == 1 &&
          s->stop_reason == STOP_EXTERNAL,
          "External shutdown handled");

    CHECK(s->running == 0,
          "Simulation running flag cleared");

    result = EXIT_SUCCESS;

cleanup:

    ipc_cleanup(&ipc);
    free_config(&config);

    printf("\nSupervisor test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}
