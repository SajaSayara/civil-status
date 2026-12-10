
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

#include "config.h"
#include "data.h"
#include "ipc.h"
#include "process.h"
#include "supervisor.h"

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "[FAIL] %s\n", message); \
            goto cleanup; \
        } \
        printf("[PASS] %s\n", message); \
    } while (0)

int main(int argc, char *argv[])
{
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    DataSet data;
    IPCResources ipc;

    ProcessManager manager = {0};

    size_t capacity;

    int result = EXIT_FAILURE;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (load_data(&config, &data) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    if (calculate_family_capacity(
            &config, &capacity) != 0 ||
        ipc_init(&config, capacity, &ipc) != 0) {

        free_data(&data);
        free_config(&config);

        return EXIT_FAILURE;
    }

    printf("\n=== Unexpected Child Death Tests ===\n\n");

    CHECK(supervisor_install_signals() == 0,
          "Signal handlers installed");

    CHECK(start_workers(
              &config, &data,
              &ipc, &manager) == 0,
          "All workers created");

    size_t expected =
        (size_t)config.num_counters + 2;

    CHECK(manager.count == expected,
          "Correct number of child processes");

    printf("Expected workers: %zu\n", expected);
    printf("Actual workers: %zu\n", manager.count);

    // Verify counter PIDs
    for (int i = 0; i < config.num_counters; i++) {

        CHECK(ipc.shared->counters[i].pid > 0,
              "Counter PID stored in shared memory");
    }

    CHECK(monitor_workers(&manager) == 0,
          "All workers running normally");

    // Simulate an unexpected counter crash
    pid_t victim = ipc.shared->counters[0].pid;

    CHECK(victim > 0, "Victim counter selected");

    CHECK(kill(victim, SIGKILL) == 0,
          "Unexpected counter death simulated");

    int detected = 0;

    for (int i = 0; i < 200; i++) {

        int rc = monitor_workers(&manager);

        if (rc == 1) {
            detected = 1;
            break;
        }

        if (rc < 0)
            goto cleanup;

        usleep(10000);
    }

    CHECK(detected == 1,
          "Unexpected child death detected");

    CHECK(supervisor_request_stop(
              &ipc, STOP_ERROR) == 0,
          "Error shutdown requested");

    CHECK(ipc.shared->stop_reason == STOP_ERROR,
          "Correct termination reason");

    CHECK(stop_workers(&manager, 2000) == 0,
          "All workers stopped gracefully");

    for (size_t i = 0; i < manager.count; i++) {

        CHECK(manager.items[i].pid == 0,
              "Child process reaped");
    }

    CHECK(ipc_check_invariants(&ipc) == 0,
          "Final invariant check");

    result = EXIT_SUCCESS;

cleanup:

    supervisor_request_stop(&ipc, STOP_EXTERNAL);

    if (stop_workers(&manager, 2000) != 0)
        result = EXIT_FAILURE;

    free_workers(&manager);

    ipc_cleanup(&ipc);

    free_data(&data);
    free_config(&config);

    printf("\nChild failure test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}
