#include "workers.h"
#include "registration.h"
#include "worker_utils.h"
#include <errno.h>

static int set_counter_state(IPCResources *ipc, int index, CounterState state)
{
    if (sem_lock(ipc, SEM_STATE) != 0) return -1;
    Counter *counter = &ipc->shared->counters[index];
    counter->state = state;
    counter->current_ticket = 0;
    return sem_unlock(ipc, SEM_STATE);
}

int run_counter(const Config *c, const DataSet *d, IPCResources *ipc, int index)
{
    worker_seed_random();
    int result = 0;
    for (;;) {
        RegistrationRequest request;
        if (ipc_receive_request_safe(ipc, &request) != 0) {
            result = errno == ECANCELED ? 0 : -1; break;
        }
        int claimed = ipc_claim_family(ipc, &request, index, c->max_waiting_time);
        if (claimed < 0) { result = -1; break; }
        if (claimed == 0) continue; /* Expired or stale ticket. */
        if (register_family(c, d, ipc, &request, index) != 0) { result = -1; break; }
        int status = worker_delay(ipc, random_between(c->rest_min, c->rest_max));
        if (status <= 0) { result = status; break; }
        if (set_counter_state(ipc, index, COUNTER_IDLE) != 0) { result = -1; break; }
    }
    if (result == 0 && set_counter_state(ipc, index, COUNTER_STOPPED) != 0) return -1;
    return result;
}
