#include "generator.h"
#include "worker_utils.h"
#include "validation.h"
#include "storage.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <time.h>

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
    /* Siblings share family information and related birth timestamps. */
    struct tm first_date = {
        .tm_year = c->min_birth_year - 1900,
        .tm_mon = 0,
        .tm_mday = 1
    };

    struct tm last_date = {
        .tm_year = c->max_birth_year - 1900,
        .tm_mon = 11,
        .tm_mday = 31,
        .tm_hour = 23,
        .tm_min = 59,
        .tm_sec = 59
    };

    time_t earliest = timegm(&first_date);
    time_t latest = timegm(&last_date);

    latest -= (time_t)(count - 1) * c->birth_gap_max_sec;

    time_t birth_timestamp = earliest +
        random_between(0, (int)(latest - earliest));

    int invalid_submitted_date = 0;
    BirthDate submitted_date = {0};

    if (c->generate_invalid_birth_dates) {
        struct tm candidate;
        gmtime_r(&birth_timestamp, &candidate);

        int year = candidate.tm_year + 1900;
        int month = candidate.tm_mon + 1;
        int day = random_between(0, 31);

        if (day < 1 || day > days_in_month(month, year)) {
            invalid_submitted_date = 1;
            submitted_date = (BirthDate){day, month, year};
        } else {
            candidate.tm_mday = day;
            time_t adjusted = timegm(&candidate);

            if (adjusted >= earliest && adjusted <= latest)
                birth_timestamp = adjusted;
        }
    }

    for (int i = 0; i < count; ++i) {
        Baby *b = &babies[i];
        b->registration_id = 0;
        b->gender = random_between(0, 1) ? 'M' : 'F';
        b->first_name_index = b->gender == 'M' ? random_index(d->male_count) :
            d->male_count + random_index(d->female_count);
        struct tm birth;
        gmtime_r(&birth_timestamp, &birth);

        b->birth_date = (BirthDate){
            birth.tm_mday,
            birth.tm_mon + 1,
            birth.tm_year + 1900
        };

        if (i == 0 && invalid_submitted_date)
            b->birth_date = submitted_date;

        b->birth_time = (BirthTime){
            birth.tm_hour,
            birth.tm_min,
            birth.tm_sec
        };

        if (i + 1 < count) {
            birth_timestamp += random_between(
                c->birth_gap_min_sec,
                c->birth_gap_max_sec
            );
        }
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
