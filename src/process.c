
#include "process.h"
#include "supervisor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
#include <time.h>

// Return a readable worker type
static const char *worker_name(WorkerType type)
{
    switch (type) {
        case WORKER_GENERATOR:
            return "Generator";

        case WORKER_COUNTER:
            return "Counter";

        case WORKER_GRAPHICS:
            return "Graphics";

        default:
            return "Unknown";
    }
}

// Create one child process
static int spawn_worker(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc,
    ProcessManager *manager,
    WorkerType type,
    int counter_index)
{
    if (manager->count >= manager->capacity)
        return -1;

    if (supervisor_stop_requested())
        return -1;

    fflush(NULL);

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {

        int result;

        switch (type) {

            case WORKER_GENERATOR:
                result = run_generator(
                    config, data, ipc
                );
                break;

            case WORKER_COUNTER:
                result = run_counter(
                    config, data, ipc,
                    counter_index
                );
                break;

            case WORKER_GRAPHICS:
                result = run_graphics(
                    config, data, ipc
                );
                break;

            default:
                result = -1;
        }

        ipc_detach(ipc);

        fflush(NULL);

        _exit(result == 0 ?
              EXIT_SUCCESS : EXIT_FAILURE);
    }

    Worker *worker =
        &manager->items[manager->count++];

    worker->pid = pid;
    worker->type = type;
    worker->counter_index = counter_index;

    // Store the counter PID in shared memory
    if (type == WORKER_COUNTER) {

        if (sem_lock(ipc, SEM_STATE) != 0)
            return -1;

        ipc->shared->counters[
            counter_index
        ].pid = pid;

        if (sem_unlock(ipc, SEM_STATE) != 0)
            return -1;
    }

    printf("[Supervisor] Started %s: PID=%ld\n",
           worker_name(type), (long)pid);

    return 0;
}


// Create all worker processes dynamically
int start_workers(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc,
    ProcessManager *manager)
{
    if (!manager)
        return -1;

    memset(manager, 0, sizeof(*manager));

    if (!config || !data || !ipc ||
        config->num_counters <= 0)
        return -1;

    // Counters + generator + graphics
    manager->capacity =
        (size_t)config->num_counters + 2;

    if (manager->capacity >
        SIZE_MAX / sizeof(Worker))
        return -1;

    manager->items = calloc(
        manager->capacity,
        sizeof(Worker)
    );

    if (!manager->items) {
        perror("calloc");
        return -1;
    }

    // Create the arrival generator
    if (spawn_worker(
            config, data, ipc, manager,
            WORKER_GENERATOR, -1) != 0)
        return -1;

    // Create registration counters
    for (int i = 0;
         i < config->num_counters;
         i++) {

        if (spawn_worker(
                config, data, ipc, manager,
                WORKER_COUNTER, i) != 0)
            return -1;
    }

    // Create graphics process
    if (spawn_worker(
            config, data, ipc, manager,
            WORKER_GRAPHICS, -1) != 0)
        return -1;

    return 0;
}


// Detect unexpected worker termination
int monitor_workers(ProcessManager *manager)
{
    if (!manager)
        return -1;

    for (size_t i = 0;
         i < manager->count;
         i++) {

        Worker *worker = &manager->items[i];

        if (worker->pid <= 0)
            continue;

        int status;

        pid_t result = waitpid(
            worker->pid,
            &status,
            WNOHANG
        );

        if (result == 0)
            continue;

        if (result < 0) {

            if (errno == EINTR)
                continue;

            perror("waitpid");

            return -1;
        }

        fprintf(stderr,
                "[Supervisor] Unexpected exit: "
                "%s PID=%ld\n",
                worker_name(worker->type),
                (long)worker->pid);

        if (WIFSIGNALED(status)) {

            fprintf(stderr,
                    "Terminated by signal %d\n",
                    WTERMSIG(status));

        } else if (WIFEXITED(status)) {

            fprintf(stderr,
                    "Exit status: %d\n",
                    WEXITSTATUS(status));
        }

        worker->pid = 0;

        return 1;
    }

    return 0;
}


// Stop all remaining workers
int stop_workers(
    ProcessManager *manager,
    int grace_period_ms)
{
    if (!manager || grace_period_ms <= 0)
        return -1;

    int failed = 0;

    // Request termination
    for (size_t i = 0;
         i < manager->count;
         i++) {

        pid_t pid = manager->items[i].pid;

        if (pid > 0 &&
            kill(pid, SIGTERM) == -1 &&
            errno != ESRCH) {

            perror("kill SIGTERM");
            failed = 1;
        }
    }

    struct timespec start, now;

    int timed =
        clock_gettime(
            CLOCK_MONOTONIC, &start
        ) == 0;

    // Allow workers to terminate gracefully
    while (timed) {

        size_t remaining = 0;

        for (size_t i = 0;
             i < manager->count;
             i++) {

            Worker *worker =
                &manager->items[i];

            if (worker->pid <= 0)
                continue;

            int status;

            pid_t result = waitpid(
                worker->pid,
                &status,
                WNOHANG
            );

            if (result == worker->pid) {

                if (!WIFEXITED(status) ||
                    WEXITSTATUS(status) != 0)
                    failed = 1;

                worker->pid = 0;

            } else if (result < 0 &&
                       errno == ECHILD) {

                worker->pid = 0;
                failed = 1;

            } else {
                remaining++;
            }
        }

        if (remaining == 0)
            return failed ? -1 : 0;

        if (clock_gettime(
                CLOCK_MONOTONIC, &now) != 0)
            break;

        double elapsed_ms =
            (double)(now.tv_sec -
                     start.tv_sec) * 1000.0 +

            (now.tv_nsec -
             start.tv_nsec) / 1e6;

        if (elapsed_ms >= grace_period_ms)
            break;

        struct timespec delay = {
            .tv_sec = 0,
            .tv_nsec = 10000000L
        };

        nanosleep(&delay, NULL);
    }

    // Force termination only as a fallback
    for (size_t i = 0;
         i < manager->count;
         i++) {

        Worker *worker = &manager->items[i];

        if (worker->pid <= 0)
            continue;

        fprintf(stderr,
                "[Supervisor] Forced shutdown: "
                "PID=%ld\n",
                (long)worker->pid);

        failed = 1;

        if (kill(worker->pid, SIGKILL) == -1 &&
            errno != ESRCH) {

            perror("kill SIGKILL");
            continue;
        }

        pid_t result;

        do {
            result = waitpid(
                worker->pid, NULL, 0
            );
        } while (result < 0 &&
                 errno == EINTR);

        if (result == worker->pid ||
            (result < 0 && errno == ECHILD)) {

            worker->pid = 0;
        }
    }

    return failed ? -1 : 0;
}


// Release local process information
void free_workers(ProcessManager *manager)
{
    if (!manager)
        return;

    free(manager->items);

    memset(manager, 0, sizeof(*manager));
}
