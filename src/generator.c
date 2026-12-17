#include "generator.h"
#include "worker_utils.h"
#include "validation.h"
#include "storage.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>

double generate_arrival_delay(const Config *c)
{
    if (c->arrival_mode == ARRIVAL_POISSON)
        return -log(random_unit()) * 60.0 / c->arrival_rate;
    return c->arrival_min + random_unit() * (c->arrival_max - c->arrival_min);
}

int generate_baby_count(const Config *c)
{
    if (c->births_mode == BIRTHS_RANGE)
        return random_between(c->min_babies, c->max_babies);
    double pick = random_unit() * 100.0, sum = 0;
    size_t last_positive = 0;
    for (size_t i = 0; i < c->births_weights_count; ++i) {
        if (c->births_weights[i] > 0) last_positive = i;
        sum += c->births_weights[i];
        if (pick < sum) return (int)i + 1;
    }
    return (int)last_positive + 1;
}

void generate_family_data(const Config *c, const DataSet *d,
                          Family *f, Baby *babies, int count)
{
    f->num_babies = count;
    f->father_id = (uint32_t)random_between(100000000, 999999999);
    do { f->mother_id = (uint32_t)random_between(100000000, 999999999); }
    while (f->mother_id == f->father_id);
    f->last_name_index = random_index(d->last_names.count);
    f->hospital_index = random_index(d->hospitals.count);
    /* Siblings share the birth date and family information. */
    int year = random_between(c->min_birth_year, c->max_birth_year);
    int month = random_between(1, 12);
    int day = random_between(1, days_in_month(month, year));
    for (int i = 0; i < count; ++i) {
        Baby *b = &babies[i];
        b->registration_id = 0;
        b->gender = random_between(0, 1) ? 'M' : 'F';
        b->first_name_index = b->gender == 'M' ? random_index(d->male_count) :
            d->male_count + random_index(d->female_count);
        b->birth_date = (BirthDate){day, month, year};
        b->birth_time = (BirthTime){random_between(0,23), random_between(0,59), random_between(0,59)};
    }
}

int run_generator(const Config *c, const DataSet *d, IPCResources *ipc)
{
    worker_seed_random();
    /* Single producer initializes the output before publishing any requests. */
    if (storage_prepare(c->output_file) != 0) { perror("prepare registration output"); return -1; }
    for (;;) {
        int status = worker_delay(ipc, generate_arrival_delay(c));
        if (status <= 0) return status;
        size_t slot;
        uint64_t ticket;
        if (ipc_reserve_family(ipc, &slot, &ticket) != 0) {
            int running = worker_running(ipc);
            return running == 0 ? 0 : -1;
        }
        int count = generate_baby_count(c);
        /* Protect writes to RESERVED slots too, for consistent graphics snapshots. */
        if (sem_lock(ipc, SEM_STATE) != 0) return -1;
        Family *f = &ipc_get_families(ipc)[slot];
        generate_family_data(c, d, f, ipc_get_babies(ipc, slot), count);
        if (sem_unlock(ipc, SEM_STATE) != 0) return -1;
        if (ipc_publish_family(ipc, slot, ticket) != 0) {
            if (ipc_release_family(ipc, slot, ticket) != 0) return -1;
            return worker_running(ipc) == 0 ? 0 : -1;
        }
        RegistrationRequest request = {.ticket = ticket, .family_slot = slot};
        if (ipc_send_request_safe(ipc, &request) != 0) {
            int error = errno;
            int running = worker_running(ipc);
            if (running <= 0) return running;
            /* Core helper already reconciles failed/expired requests. */
            if (error == ETIMEDOUT || error == ECANCELED) continue;
            errno = error;
            perror("send registration request");
            return -1;
        }
    }
}
