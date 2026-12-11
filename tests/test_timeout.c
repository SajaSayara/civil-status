// Member 2: timeout tests
// Verifies that expired families are counted exactly once as unhappy and
// that an expired request can never be claimed (= never registered).
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <sys/sem.h>

#include "config.h"
#include "ipc.h"

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "[FAIL] %s\n", message); \
            goto cleanup; \
        } \
        printf("[PASS] %s\n", message); \
    } while (0)

#define MAX_TEST_FAMILIES 20

// Create one WAITING family and return its request
static int make_waiting(IPCResources *ipc, RegistrationRequest *req)
{
    size_t slot;
    uint64_t ticket;

    if (ipc_reserve_family(ipc, &slot, &ticket) != 0)
        return -1;

    ipc_get_families(ipc)[slot].num_babies = 1;

    if (ipc_publish_family(ipc, slot, ticket) != 0)
        return -1;

    req->mtype = 1;
    req->ticket = ticket;
    req->family_slot = slot;

    return 0;
}

// Pretend the family arrived 'seconds' ago
static int age_family(IPCResources *ipc, size_t slot, int seconds)
{
    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    ipc_get_families(ipc)[slot].arrival_time.tv_sec -= seconds;

    return sem_unlock(ipc, SEM_STATE);
}

int main(int argc, char *argv[])
{
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    IPCResources ipc;
    size_t capacity;
    int result = EXIT_FAILURE;

    RegistrationRequest reqs[MAX_TEST_FAMILIES];
    int n = 0;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (calculate_family_capacity(&config, &capacity) != 0 ||
        ipc_init(&config, capacity, &ipc) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    SharedState *s = ipc.shared;
    Family *families = ipc_get_families(&ipc);
    int expired_age = config.max_waiting_time + 1;

    n = capacity - 1 < MAX_TEST_FAMILIES ?
        (int)capacity - 1 : MAX_TEST_FAMILIES;

    printf("\n=== Timeout Tests (member 2) ===\n\n");

    // ---- 1. Fresh family is not expired ----
    RegistrationRequest fresh;

    CHECK(make_waiting(&ipc, &fresh) == 0, "Fresh family published");

    CHECK(ipc_expire_waiting_families(
              &ipc, config.max_waiting_time) == 0,
          "Fresh family is NOT expired");

    CHECK(s->unhappy_families == 0, "No unhappy family yet");

    // ---- 2. Expired family counted exactly once ----
    CHECK(age_family(&ipc, fresh.family_slot, expired_age) == 0,
          "Family aged past the waiting limit");

    CHECK(ipc_expire_waiting_families(
              &ipc, config.max_waiting_time) == 1,
          "Sweeper expires the family");

    CHECK(ipc_expire_waiting_families(
              &ipc, config.max_waiting_time) == 0,
          "Second sweep finds nothing (no double counting)");

    CHECK(s->unhappy_families == 1, "Unhappy counted exactly once");
    CHECK(s->waiting_families == 0, "Waiting count back to zero");
    CHECK(families[fresh.family_slot].state == FAMILY_FREE,
          "Expired family slot released");

    // ---- 3. Stale request of an expired family is not registered ----
    CHECK(ipc_claim_family(&ipc, &fresh, 0,
                           config.max_waiting_time) == 0,
          "Stale request of expired family rejected");

    CHECK(s->counters[0].state == COUNTER_IDLE &&
          s->registered_babies == 0,
          "Counter untouched and nothing registered");

    CHECK(s->unhappy_families == 1, "Still counted only once");

    // ---- 4. Claim path discovers the expiry itself ----
    RegistrationRequest late;

    CHECK(make_waiting(&ipc, &late) == 0, "Second family published");
    CHECK(age_family(&ipc, late.family_slot, expired_age) == 0,
          "Second family aged");

    CHECK(ipc_claim_family(&ipc, &late, 0,
                           config.max_waiting_time) == 0,
          "Counter cannot claim an expired family");

    CHECK(s->unhappy_families == 2, "Unhappy counted once via claim");

    CHECK(ipc_expire_waiting_families(
              &ipc, config.max_waiting_time) == 0,
          "Sweeper does not count it again");

    CHECK(s->unhappy_families == 2, "Total unhappy still 2");

    // ---- 5. Control: a fresh family is claimable ----
    RegistrationRequest ok;

    CHECK(make_waiting(&ipc, &ok) == 0, "Fresh family published");

    CHECK(ipc_claim_family(&ipc, &ok, 0,
                           config.max_waiting_time) == 1,
          "Fresh family claimed normally");

    // finish it like a counter would
    CHECK(sem_lock(&ipc, SEM_STATE) == 0, "Lock for completion");
    families[ok.family_slot].state = FAMILY_REGISTERED;
    s->registered_babies++;
    s->happy_families++;
    s->counters[0].registered_babies++;
    s->counters[0].served_families++;
    s->counters[0].state = COUNTER_IDLE;
    s->counters[0].current_ticket = 0;
    CHECK(sem_unlock(&ipc, SEM_STATE) == 0, "Unlock after completion");
    CHECK(ipc_release_family(&ipc, ok.family_slot, ok.ticket) == 0,
          "Registered family released");

    uint64_t unhappy_before = s->unhappy_families;
    uint64_t registered_before = s->registered_babies;

    // ---- 6. Race: 1 sweeper + 2 counters vs. many expired families ----
    for (int i = 0; i < n; i++) {
        CHECK(make_waiting(&ipc, &reqs[i]) == 0, "Race family published");
        CHECK(age_family(&ipc, reqs[i].family_slot, expired_age) == 0,
              "Race family aged");
    }

    pid_t pids[3];

    for (int p = 0; p < 3; p++) {

        pids[p] = fork();

        if (pids[p] < 0)
            goto cleanup;

        if (pids[p] == 0) {

            int bad = 0;

            if (p == 0) {

                // sweeper
                for (int k = 0; k < 300; k++) {
                    if (ipc_expire_waiting_families(
                            &ipc, config.max_waiting_time) < 0)
                        bad = 1;
                    usleep(500);
                }

            } else {

                // counter p-1: tries to claim every request
                for (int k = 0; k < 300; k++) {
                    for (int i = 0; i < n; i++) {
                        if (ipc_claim_family(
                                &ipc, &reqs[i], p - 1,
                                config.max_waiting_time) == 1)
                            bad = 1;   // an expired request got registered!
                    }
                    usleep(500);
                }
            }

            ipc_detach(&ipc);
            _exit(bad ? EXIT_FAILURE : EXIT_SUCCESS);
        }
    }

    int children_ok = 1;

    for (int p = 0; p < 3; p++) {
        int status;
        if (waitpid(pids[p], &status, 0) != pids[p] ||
            !WIFEXITED(status) ||
            WEXITSTATUS(status) != EXIT_SUCCESS)
            children_ok = 0;
    }

    CHECK(children_ok, "No process registered an expired request");

    CHECK(s->unhappy_families == unhappy_before + (uint64_t)n,
          "Every expired family counted exactly once under race");

    CHECK(s->registered_babies == registered_before,
          "No registration happened for expired families");

    CHECK(s->waiting_families == 0, "No family left waiting");

    CHECK(semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL) == (int)capacity,
          "All family slots recovered");

    CHECK(ipc_check_invariants(&ipc) == 0, "Final invariant check");

    printf("\nRace: %d families, unhappy counted %llu (expected %d)\n",
           n,
           (unsigned long long)(s->unhappy_families - unhappy_before), n);

    result = EXIT_SUCCESS;

cleanup:

    ipc_cleanup(&ipc);
    free_config(&config);

    printf("\nTimeout test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}
