// Member 2: arrival generator (parents + family requests)
#define _GNU_SOURCE

#include "workers.h"
#include "supervisor.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

// Percentage of families that get one deliberately invalid birth date
// (day 0 or an impossible day such as 31 April). Used to prove that the
// counters' validation works. Set to 0 for fully valid data.
// Agree on this value with Member 3.
#ifndef INVALID_DATE_PERCENT
#define INVALID_DATE_PERCENT 5
#endif

// Maximum gap between two shutdown checks while waiting (seconds)
#define SLEEP_CHUNK_SEC 0.05

// ---------------------------------------------------------------
// Random helpers (drand48 is seeded per process after fork)
// ---------------------------------------------------------------

static void seed_random(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_REALTIME, &ts);

    srand48((long)(ts.tv_nsec ^ ts.tv_sec ^
                   ((long)getpid() << 16)));
}

// Uniform integer in [low, high]
static int rand_range(int low, int high)
{
    return low + (int)(drand48() * (high - low + 1));
}

// Uniform integer in [0, n)
static size_t rand_index(size_t n)
{
    return (size_t)(drand48() * (double)n);
}

// ---------------------------------------------------------------
// Time handling
// ---------------------------------------------------------------

// 1 = running, 0 = stop requested, -1 = error
static int generator_running(const IPCResources *ipc)
{
    if (supervisor_stop_requested())
        return 0;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    int running = ipc->shared->running;

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return running;
}

// Sleep without holding any lock, waking up regularly to check shutdown.
// Returns 1 if the full time elapsed, 0 on shutdown, -1 on error.
static int interruptible_sleep(const IPCResources *ipc,
                               double seconds)
{
    struct timespec start, now;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0)
        return -1;

    while (1) {

        int running = generator_running(ipc);

        if (running <= 0)
            return running;

        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
            return -1;

        double elapsed =
            (double)(now.tv_sec - start.tv_sec) +
            (now.tv_nsec - start.tv_nsec) / 1e9;

        double remaining = seconds - elapsed;

        if (remaining <= 0)
            return 1;

        double chunk = remaining < SLEEP_CHUNK_SEC ?
                       remaining : SLEEP_CHUNK_SEC;

        struct timespec delay = {
            .tv_sec = (time_t)chunk,
            .tv_nsec = (long)((chunk - (time_t)chunk) * 1e9)
        };

        nanosleep(&delay, NULL);
    }
}

// Time until the next family arrives
static double next_arrival_delay(const Config *config)
{
    if (config->arrival_mode == ARRIVAL_POISSON) {

        // Exponential inter-arrival time, rate in families/minute
        double lambda = config->arrival_rate / 60.0;
        double u = drand48();

        if (u < 1e-12)
            u = 1e-12;

        return -log(u) / lambda;
    }

    return config->arrival_min +
           drand48() * (config->arrival_max - config->arrival_min);
}

// ---------------------------------------------------------------
// Family data generation
// ---------------------------------------------------------------

// Number of babies in this family (1 = single, 2 = twins, ...)
static int pick_baby_count(const Config *config)
{
    if (config->births_mode == BIRTHS_RANGE)
        return rand_range(config->min_babies,
                          config->max_babies);

    double total = 0;

    for (size_t i = 0; i < config->births_weights_count; i++)
        total += config->births_weights[i];

    double r = drand48() * total;
    double sum = 0;

    for (size_t i = 0; i < config->births_weights_count; i++) {

        sum += config->births_weights[i];

        if (r < sum)
            return (int)i + 1;
    }

    return (int)config->births_weights_count;
}

static int is_leap(int year)
{
    return (year % 4 == 0 && year % 100 != 0) ||
           year % 400 == 0;
}

static int days_in_month(int month, int year)
{
    static const int days[] =
        {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    if (month == 2 && is_leap(year))
        return 29;

    return days[month - 1];
}

// Random birth date. If 'invalid' is set, the day is deliberately
// impossible (0, or beyond the end of the month, never above 31).
static BirthDate random_date(const Config *config, int invalid)
{
    BirthDate date;

    date.year = rand_range(config->min_birth_year,
                           config->max_birth_year);
    date.month = rand_range(1, 12);

    int dim = days_in_month(date.month, date.year);

    if (!invalid)
        date.day = rand_range(1, dim);
    else if (dim < 31)
        date.day = rand_range(dim + 1, 31);
    else
        date.day = 0;

    return date;
}

// 9-digit national ID: 100000000 .. 999999999
static uint32_t random_national_id(void)
{
    return (uint32_t)rand_range(100000000, 999999999);
}

// Fill the family (still RESERVED, owned only by this process) and its babies
static void fill_family(const Config *config,
                        const DataSet *data,
                        Family *family,
                        Baby *babies,
                        int count)
{
    family->num_babies = count;

    // Siblings share parents, surname, hospital and birth date
    family->father_id = random_national_id();
    family->mother_id = random_national_id();

    family->last_name_index = rand_index(data->last_names.count);
    family->hospital_index = rand_index(data->hospitals.count);

    int invalid =
        drand48() * 100.0 < INVALID_DATE_PERCENT;

    BirthDate date = random_date(config, invalid);

    // Time of day of the previous sibling; each next sibling is born later
    int seconds = rand_range(0, 24 * 3600 - 1);

    for (int i = 0; i < count; i++) {

        // Gender first, then a name from the matching half of the file
        // (lines 1..male_count = boys, the rest = girls)
        if (drand48() < 0.5) {

            babies[i].gender = 'M';
            babies[i].first_name_index =
                rand_index(data->male_count);

        } else {

            babies[i].gender = 'F';
            babies[i].first_name_index =
                data->male_count +
                rand_index(data->female_count);
        }

        babies[i].birth_date = date;

        // Multiple births: 1 to 15 minutes after the previous sibling
        // (the gaps accumulate), never past midnight
        if (i > 0)
            seconds += rand_range(60, 900);

        if (seconds > 24 * 3600 - 1)
            seconds = 24 * 3600 - 1;

        babies[i].birth_time.hour = seconds / 3600;
        babies[i].birth_time.minute = (seconds % 3600) / 60;
        babies[i].birth_time.second = seconds % 60;

        // registration_id is assigned later by the counter
    }
}

// ---------------------------------------------------------------
// Generator process
// ---------------------------------------------------------------

int run_generator(const Config *config,
                  const DataSet *data,
                  IPCResources *ipc)
{
    if (!config || !data || !ipc || !ipc->shared)
        return -1;

    seed_random();

    while (1) {

        // Wait for the next family to show up
        int slept = interruptible_sleep(
            ipc, next_arrival_delay(config));

        if (slept < 0)
            return -1;

        if (slept == 0)
            return 0;

        // Take a slot + serial number (blocks if the department is full)
        size_t slot;
        uint64_t ticket;

        if (ipc_reserve_family(ipc, &slot, &ticket) != 0) {

            int running = generator_running(ipc);

            if (running == 0)
                return 0;

            return -1;
        }

        Family *family = &ipc_get_families(ipc)[slot];
        Baby *babies = ipc_get_babies(ipc, slot);

        fill_family(config, data, family, babies,
                    pick_baby_count(config));

        // RESERVED -> WAITING (arrival time is stamped here)
        if (ipc_publish_family(ipc, slot, ticket) != 0) {

            ipc_release_family(ipc, slot, ticket);

            int running = generator_running(ipc);

            if (running == 0)
                return 0;

            return -1;
        }

        // Queue the request in arrival order
        if (ipc_send_request_safe(ipc, &(RegistrationRequest){
                .mtype = 1,
                .ticket = ticket,
                .family_slot = slot}) != 0) {

            // ETIMEDOUT: family already cancelled and counted by IPC layer
            if (errno == ECANCELED)
                return 0;

            if (errno != ETIMEDOUT)
                return -1;
        }
    }
}
