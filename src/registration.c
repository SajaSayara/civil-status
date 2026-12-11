#include "registration.h"
#include "storage.h"
#include "validation.h"
#include "worker_utils.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum { COMPLETED, INVALID, CANCELLED, FAILED } Outcome;

/* One terminal transition, accounting and counter transition under SEM_STATE. */
static int finish(IPCResources *ipc, const RegistrationRequest *r, int index,
                  Outcome outcome, const Baby *babies)
{
    if (sem_lock(ipc, SEM_STATE) != 0) return -1;
    SharedState *s = ipc->shared;
    Family *f = &ipc_get_families(ipc)[r->family_slot];
    Counter *c = &s->counters[index];
    if (f->ticket != r->ticket || f->state != FAMILY_IN_SERVICE ||
        f->assigned_counter != index || c->current_ticket != r->ticket) {
        sem_unlock(ipc, SEM_STATE); return -1;
    }
    if (outcome == COMPLETED) {
        memcpy(ipc_get_babies(ipc, r->family_slot), babies, (size_t)f->num_babies * sizeof(*babies));
        f->state = FAMILY_REGISTERED;
        s->registered_babies += (uint64_t)f->num_babies;
        c->registered_babies += (uint64_t)f->num_babies;
        s->happy_families++;
        c->served_families++;
    } else {
        f->state = FAMILY_REJECTED;
        if (outcome == INVALID) s->rejected_families++;
        else if (outcome == CANCELLED) s->cancelled_requests++;
        else s->failed_requests++;
    }
    c->current_ticket = 0;
    c->state = s->running ? COUNTER_RESTING : COUNTER_STOPPED;
    if (sem_unlock(ipc, SEM_STATE) != 0) return -1;
    return ipc_release_family(ipc, r->family_slot, r->ticket);
}

int register_family(const Config *cfg, const DataSet *data, IPCResources *ipc,
                    const RegistrationRequest *r, int index)
{
    Family family;
    Baby *babies = NULL;
    Outcome outcome = FAILED;
    int counter_id = 0;
    if (sem_lock(ipc, SEM_STATE) != 0) return -1;
    family = ipc_get_families(ipc)[r->family_slot];
    counter_id = ipc->shared->counters[index].counter_id;
    if (family.num_babies > 0 && (size_t)family.num_babies <= ipc->shared->max_babies_per_family) {
        babies = malloc((size_t)family.num_babies * sizeof(*babies));
        if (babies) memcpy(babies, ipc_get_babies(ipc, r->family_slot),
                           (size_t)family.num_babies * sizeof(*babies));
    }
    if (sem_unlock(ipc, SEM_STATE) != 0) { free(babies); return -1; }
    if (family.num_babies <= 0 || (size_t)family.num_babies > ipc->shared->max_babies_per_family) {
        outcome = INVALID; goto done;
    }
    if (!babies) goto done;
    if (!validate_family(cfg, data, &family, babies, ipc->shared->max_babies_per_family)) {
        outcome = INVALID; goto done;
    }
    /* Simulate service per baby; cancel the entire uncommitted batch on shutdown. */
    for (int i = 0; i < family.num_babies; ++i) {
        int status = worker_delay(ipc, random_between(cfg->service_min, cfg->service_max));
        if (status <= 0) { outcome = status == 0 ? CANCELLED : FAILED; goto done; }
    }
    if (sem_lock(ipc, SEM_STATE) != 0) goto done;
    SharedState *s = ipc->shared;
    if (!s->running) outcome = CANCELLED;
    else if (UINT64_MAX - s->next_registration_id >= (uint64_t)family.num_babies) {
        for (int i = 0; i < family.num_babies; ++i)
            babies[i].registration_id = s->next_registration_id++;
        outcome = COMPLETED; /* Ready to commit; not counted until storage succeeds. */
    }
    if (sem_unlock(ipc, SEM_STATE) != 0) { outcome = FAILED; goto done; }
    if (outcome == COMPLETED && storage_append_family(cfg, data, ipc, &family, babies, counter_id) != 0) {
        perror("append registration records");
        outcome = FAILED;
    }
    /* Once writing starts, finish accounting even if supervisor requests shutdown. */
done:
    int result = finish(ipc, r, index, outcome, babies);
    free(babies);
    return result == 0 && outcome != FAILED ? 0 : -1;
}
