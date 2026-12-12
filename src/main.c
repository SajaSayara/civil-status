#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>

#include "config.h"
#include "data.h"
#include "ipc.h"
#include "process.h"
#include "supervisor.h"
#include "summary.h"
#include "settings.h"

// Supervisor polling delay
static void polling_delay(int milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,
        .tv_nsec = (milliseconds % 1000) * 1000000L
    };

    nanosleep(&delay, NULL);
}

// Run the supervisor monitoring loop
static int run_supervisor(
    const Config *config,
    IPCResources *ipc,
    ProcessManager *manager)
{
    while (1) {

        // Handle external shutdown
        if (supervisor_stop_requested()) {

            return supervisor_request_stop(
                ipc, STOP_EXTERNAL
            );
        }

        // Check termination before monitoring workers
        int stopped =
            supervisor_check_stop(config, ipc);

        if (stopped < 0)
            return -1;

        if (stopped == 1)
            return 0;

        // Detect unexpected worker termination
        int child_status =
            monitor_workers(manager);

        if (child_status != 0) {

            // Recheck for concurrent shutdown
            if (child_status > 0) {

                if (sem_lock(ipc, SEM_STATE) != 0)
                    return -1;

                int running = ipc->shared->running;

                StopReason reason =
                    ipc->shared->stop_reason;

                if (sem_unlock(ipc, SEM_STATE) != 0)
                    return -1;

                if (!running && reason != STOP_ERROR)
                    return 0;
            }

            supervisor_request_stop(
                ipc, STOP_ERROR
            );

            return -1;
        }

        // Expire waiting families
        int expired =
            ipc_expire_waiting_families(
                ipc,
                config->max_waiting_time
            );

        if (expired < 0) {

            supervisor_request_stop(
                ipc, STOP_ERROR
            );

            return -1;
        }

        // Check termination after updating statistics
        stopped =
            supervisor_check_stop(config, ipc);

        if (stopped < 0)
            return -1;

        if (stopped == 1)
            return 0;

        polling_delay(
            config->supervisor_poll_ms
        );
    }
}

// Main simulation entry point
int main(int argc, char *argv[])
{
    if (argc != 2) {

        fprintf(stderr,
                "Usage: %s <config_file>\n",
                argv[0]);

        return EXIT_FAILURE;
    }

    Config config = {0};
    DataSet data = {0};
    IPCResources ipc;
    ProcessManager manager = {0};
    FinalSummary final_summary = {0};

    int summary_ready = 0;
    int simulation_started = 0;

    int config_loaded = 0;
    int data_loaded = 0;
    int ipc_initialized = 0;

    int result = EXIT_FAILURE;

    size_t family_capacity;

    // Install signal handlers before initialization
    if (supervisor_install_signals() != 0) {

        perror("Signal initialization");
        goto cleanup;
    }

    // Load configuration
    if (load_config(argv[1], &config) != 0)
        goto cleanup;

    config_loaded = 1;

int settings_result = showSettings(&config);

if (settings_result <= 0) {

    result = settings_result == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;

    goto cleanup;
}

if (supervisor_stop_requested()) {

    result = EXIT_SUCCESS;
    goto cleanup;
}

print_config(&config);

    // Load input datasets
    if (load_data(&config, &data) != 0)
        goto cleanup;

    data_loaded = 1;

    print_data_summary(&data);

    // Calculate shared memory capacity
    if (calculate_family_capacity(
            &config, &family_capacity) != 0)
        goto cleanup;

    printf("\nFamily capacity: %zu\n",
           family_capacity);

    // Initialize IPC resources
    if (ipc_init(
            &config,
            family_capacity,
            &ipc) != 0)
        goto cleanup;

    ipc_initialized = 1;

    printf("Shared memory size: %zu bytes\n",
           ipc.shm_size);

    printf("Shared memory ID: %d\n",
           ipc.shm_id);

    printf("Message queue ID: %d\n",
           ipc.msg_id);

    printf("Semaphore ID: %d\n",
           ipc.sem_id);

    // Check for shutdown during initialization
    if (supervisor_stop_requested()) {

        supervisor_request_stop(
            &ipc, STOP_EXTERNAL
        );

        result = EXIT_SUCCESS;
        goto cleanup;
    }

    // Create all worker processes
    if (start_workers(
            &config, &data,
            &ipc, &manager) != 0) {

        supervisor_request_stop(
            &ipc,
            supervisor_stop_requested() ?
            STOP_EXTERNAL : STOP_ERROR
        );

        goto cleanup;
    }

    printf("\nSimulation started successfully.\n");
    simulation_started = 1;

    printf("Child processes: %zu\n",
           manager.count);

    fflush(stdout);

    // Monitor the simulation
    if (run_supervisor(
            &config, &ipc,
            &manager) == 0)
        result = EXIT_SUCCESS;

cleanup:

    // Stop workers before removing IPC resources
    if (ipc_initialized) {

        StopReason reason =
            supervisor_stop_requested() ?
            STOP_EXTERNAL : STOP_ERROR;

        if (supervisor_request_stop(
                &ipc, reason) != 0)
            result = EXIT_FAILURE;

        if (stop_workers(
                &manager,
                config.shutdown_grace_ms) != 0)
            result = EXIT_FAILURE;

        // Verify that every child process has been reaped
        int all_reaped = 1;

        for (size_t i = 0; i < manager.count; i++) {
            if (manager.items[i].pid > 0)
                all_reaped = 0;
        }

        if (!all_reaped) {
            fprintf(stderr,
                    "Unsafe cleanup: workers still present.\\n");

            free_workers(&manager);
            free_data(&data);
            free_config(&config);

            return EXIT_FAILURE;
        }

        // Finalize remaining family slots
        if (ipc_finalize_families(&ipc) != 0) {
            fprintf(stderr,
                    "Family finalization failed.\\n");
            result = EXIT_FAILURE;
        }

        supervisor_print_summary(&ipc);

        if (ipc_check_invariants(&ipc) == 0) {

            printf("Final invariant check: PASSED\n");

        } else {

            fprintf(stderr,
                    "Final invariant check: FAILED\n");

            result = EXIT_FAILURE;
        }

        if (ipc.shared->stop_reason == STOP_ERROR)
    result = EXIT_FAILURE;

if (simulation_started &&
    captureFinalSummary(
        &final_summary,
        ipc.shared,
        result == EXIT_SUCCESS
    ) == 0) {

    summary_ready = 1;
}

ipc_cleanup(&ipc);

        printf("IPC cleanup completed.\n");
    }

    free_workers(&manager);

    if (data_loaded)
        free_data(&data);

    if (config_loaded)
        free_config(&config);

    printf("\nSimulation exit status: %s\n",
           result == EXIT_SUCCESS ?
           "SUCCESS" : "FAILURE");
fflush(stdout);

int restart = 0;

if (summary_ready &&
    !supervisor_stop_requested()) {

    restart = showFinalSummary(
        &final_summary
    );
}

freeFinalSummary(&final_summary);

if (restart == 1 &&
    result == EXIT_SUCCESS &&
    !supervisor_stop_requested()) {

    printf(
        "\n[Supervisor] Restarting simulation...\n"
    );

    fflush(NULL);

    execvp(argv[0], argv);

    perror("Simulation restart failed");

    return EXIT_FAILURE;
}

return result;
}
