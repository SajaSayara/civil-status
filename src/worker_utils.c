#include "worker_utils.h"
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <math.h>

void worker_seed_random(void)
{
    struct timespec t = {0};
    clock_gettime(CLOCK_MONOTONIC, &t);
    srand((unsigned)t.tv_nsec ^ (unsigned)t.tv_sec ^ (unsigned)getpid());
}

double random_unit(void)
{
    /* Open interval (0,1), suitable for logarithms. */
    return ((double)rand() + 0.5) / ((double)RAND_MAX + 1.0);
}

size_t random_index(size_t count)
{
    if (!count) return 0;
    size_t i = (size_t)(random_unit() * count);
    return i < count ? i : count - 1;
}

int random_between(int low, int high)
{
    return low + (int)random_index((size_t)((int64_t)high - low + 1));
}

int worker_running(const IPCResources *ipc)
{
    if (sem_lock(ipc, SEM_STATE) != 0) return -1;
    int running = ipc->shared->running;
    return sem_unlock(ipc, SEM_STATE) == 0 ? running : -1;
}

int worker_delay(const IPCResources *ipc, double seconds)
{
    struct timespec start, now;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) return -1;
    for (;;) {
        int running = worker_running(ipc);
        if (running <= 0) return running;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return -1;
        double elapsed = (double)(now.tv_sec - start.tv_sec) +
            (now.tv_nsec - start.tv_nsec) / 1e9;
        if (elapsed >= seconds) return 1;
        double slice = fmin(seconds - elapsed, 0.05);
        struct timespec pause = {0, (long)(slice * 1e9)};
        if (nanosleep(&pause, NULL) != 0 && errno != EINTR) return -1;
    }
}
