
#include "workers.h"

#include <time.h>
#include <errno.h>

// Temporary worker loop for testing
static int worker_loop(IPCResources *ipc)
{
    while (1) {

        if (sem_lock(ipc, SEM_STATE) != 0)
            return -1;

        int running = ipc->shared->running;

        if (sem_unlock(ipc, SEM_STATE) != 0)
            return -1;

        if (!running)
            return 0;

        struct timespec delay = {
            .tv_sec = 0,
            .tv_nsec = 20000000L
        };

        nanosleep(&delay, NULL);
    }
}

int run_generator(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc)
{
    (void)config;
    (void)data;

    return worker_loop(ipc);
}

int run_counter(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc,
    int counter_index)
{
    (void)config;
    (void)data;
    (void)counter_index;

    return worker_loop(ipc);
}

int run_graphics(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc)
{
    (void)config;
    (void)data;

    return worker_loop(ipc);
}
