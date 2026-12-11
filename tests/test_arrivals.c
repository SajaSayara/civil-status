// Member 2: arrival ranges + data file checks
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <sys/msg.h>

#include "config.h"
#include "data.h"
#include "ipc.h"
#include "workers.h"
#include "supervisor.h"

#define MAX_SAMPLES 4000

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "[FAIL] %s\n", message); \
            goto cleanup; \
        } \
        printf("[PASS] %s\n", message); \
    } while (0)

static double diff(struct timespec a, struct timespec b)
{
    return (double)(b.tv_sec - a.tv_sec) +
           (b.tv_nsec - a.tv_nsec) / 1e9;
}

// Run the generator for 'seconds' and collect gaps between arrivals
static int collect_gaps(const Config *config, const DataSet *data,
                        int seconds, double *gaps, int *count)
{
    size_t capacity;
    IPCResources ipc;

    *count = 0;

    if (calculate_family_capacity(config, &capacity) != 0 ||
        ipc_init(config, capacity, &ipc) != 0)
        return -1;

    pid_t pid = fork();

    if (pid == 0) {
        int r = run_generator(config, data, &ipc);
        ipc_detach(&ipc);
        _exit(r == 0 ? 0 : 1);
    }

    struct timespec prev = {0, 0};
    int have_prev = 0;
    time_t t0 = time(NULL);

    while (time(NULL) - t0 < seconds && *count < MAX_SAMPLES) {

        RegistrationRequest r;

        if (ipc_receive_request(&ipc, &r, IPC_NOWAIT) != 0) {
            usleep(2000);
            continue;
        }

        // arrival_time is stamped at publish time by the IPC layer
        sem_lock(&ipc, SEM_STATE);

        Family *f = &ipc_get_families(&ipc)[r.family_slot];
        struct timespec arrival = f->arrival_time;

        f->state = FAMILY_REGISTERED;
        ipc.shared->waiting_families--;

        sem_unlock(&ipc, SEM_STATE);
        ipc_release_family(&ipc, r.family_slot, r.ticket);

        if (have_prev)
            gaps[(*count)++] = diff(prev, arrival);

        prev = arrival;
        have_prev = 1;
    }

    sem_lock(&ipc, SEM_STATE);
    ipc.shared->running = 0;
    ipc.shared->stop_reason = STOP_EXTERNAL;
    sem_unlock(&ipc, SEM_STATE);

    int status;
    waitpid(pid, &status, 0);

    ipc_cleanup(&ipc);

    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

int main(int argc, char *argv[])
{
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    DataSet data;
    int result = EXIT_FAILURE;
    static double gaps[MAX_SAMPLES];
    int n;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (load_data(&config, &data) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    supervisor_install_signals();

    printf("\n=== Data Files ===\n\n");

    CHECK(data.first_names.count >= 200, "At least 200 first names");
    CHECK(data.male_count >= 100 && data.female_count >= 100,
          "At least 100 male and 100 female names");
    CHECK(data.last_names.count >= 100, "At least 100 last names");
    CHECK(data.hospitals.count >= 20, "At least 20 hospitals");

    // Typos such as "Najj ar": a space is only accepted after Abu/Al
    int typos = 0;

    for (size_t i = 0; i < data.last_names.count; i++) {

        const char *name = data.last_names.items[i];

        if (strchr(name, ' ') && strncmp(name, "Abu ", 4) != 0) {
            fprintf(stderr, "Suspicious last name: \"%s\"\n", name);
            typos++;
        }
    }

    CHECK(typos == 0, "No suspicious spaces in last names");

    printf("\n=== Uniform arrivals (0.10 - 0.30 s) ===\n\n");

    config.arrival_mode = ARRIVAL_UNIFORM;
    config.arrival_min = 0.10;
    config.arrival_max = 0.30;

    CHECK(collect_gaps(&config, &data, 5, gaps, &n) == 0,
          "Generator ran and exited cleanly");

    CHECK(n >= 15, "Enough arrivals collected");

    double lo = 1e9, hi = 0, sum = 0;

    for (int i = 0; i < n; i++) {
        if (gaps[i] < lo) lo = gaps[i];
        if (gaps[i] > hi) hi = gaps[i];
        sum += gaps[i];
    }

    printf("Samples=%d  min=%.3f  max=%.3f  mean=%.3f\n",
           n, lo, hi, sum / n);

    CHECK(lo >= 0.10 - 0.01, "No arrival earlier than the minimum");
    CHECK(hi <= 0.30 + 0.15, "No arrival later than the maximum");
    CHECK(sum / n > 0.15 && sum / n < 0.25,
          "Mean gap close to the middle of the range");

    printf("\n=== Poisson arrivals (600 families/min = 0.10 s mean) ===\n\n");

    config.arrival_mode = ARRIVAL_POISSON;
    config.arrival_rate = 600;

    CHECK(collect_gaps(&config, &data, 8, gaps, &n) == 0,
          "Generator ran and exited cleanly");

    CHECK(n >= 50, "Enough arrivals collected");

    sum = 0;

    for (int i = 0; i < n; i++)
        sum += gaps[i];

    printf("Samples=%d  mean=%.3f s (expected 0.100)\n", n, sum / n);

    CHECK(sum / n > 0.075 && sum / n < 0.135,
          "Mean inter-arrival time matches the configured rate");

    result = EXIT_SUCCESS;

cleanup:

    free_data(&data);
    free_config(&config);

    printf("\nArrival test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}
