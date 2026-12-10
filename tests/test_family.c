
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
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

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
        return EXIT_FAILURE;
    }

    Config config;
    IPCResources ipc;

    int result = EXIT_FAILURE;

    size_t capacity;
    size_t slot1, slot2;
    uint64_t ticket1, ticket2;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (calculate_family_capacity(&config, &capacity) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    if (ipc_init(&config, capacity, &ipc) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    SharedState *shared = ipc.shared;
    Family *families = ipc_get_families(&ipc);

    printf("\n=== Family Lifecycle Testing ===\n\n");

    printf("Calculated capacity: %zu\n\n", capacity);

    // Test initial consistency
    CHECK(ipc_check_invariants(&ipc) == 0,
          "Initial state is consistent");

    // Test family reservation
    CHECK(ipc_reserve_family(&ipc, &slot1, &ticket1) == 0,
          "Family slot reserved");

    CHECK(families[slot1].state == FAMILY_RESERVED,
          "Family state is RESERVED");

    CHECK(semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL)
          == (int)capacity - 1,
          "Free slot count decreased");

    // Prepare family data
    families[slot1].num_babies = 1;

    // Test publishing
    CHECK(ipc_publish_family(&ipc, slot1, ticket1) == 0,
          "Family published successfully");

    CHECK(families[slot1].state == FAMILY_WAITING,
          "Family state is WAITING");

    RegistrationRequest request = {
        .mtype = 1,
        .ticket = ticket1,
        .family_slot = slot1
    };

    // Test claiming
    CHECK(ipc_claim_family(&ipc, &request, 0,
                           config.max_waiting_time) == 1,
          "Counter claimed family");

    CHECK(families[slot1].state == FAMILY_IN_SERVICE,
          "Family state is IN_SERVICE");

    CHECK(ipc_claim_family(&ipc, &request, 0,
                           config.max_waiting_time) == 0,
          "Duplicate claim prevented");

    CHECK(ipc_check_invariants(&ipc) == 0,
          "State consistent during service");

    // Simulate successful registration
    CHECK(sem_lock(&ipc, SEM_STATE) == 0,
          "Shared state locked");

    families[slot1].state = FAMILY_REGISTERED;

    shared->registered_babies++;
    shared->happy_families++;

    shared->counters[0].registered_babies++;
    shared->counters[0].served_families++;
    shared->counters[0].state = COUNTER_IDLE;
    shared->counters[0].current_ticket = 0;

    CHECK(sem_unlock(&ipc, SEM_STATE) == 0,
          "Registration statistics updated");

    // Test release
    CHECK(ipc_release_family(&ipc, slot1, ticket1) == 0,
          "Registered family released");

    CHECK(families[slot1].state == FAMILY_FREE,
          "Slot returned to FREE");

    CHECK(ipc_release_family(&ipc, slot1, ticket1) != 0,
          "Double release prevented");

    CHECK(semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL)
          == (int)capacity,
          "Full capacity restored");

    // Test slot reuse
    CHECK(ipc_reserve_family(&ipc, &slot2, &ticket2) == 0,
          "New family reserved");

    CHECK(slot1 == slot2,
          "Previously released slot reused");

    CHECK(ticket2 > ticket1,
          "New unique ticket assigned");

    families[slot2].num_babies = 1;

    CHECK(ipc_publish_family(&ipc, slot2, ticket2) == 0,
          "New family published");

    // Test stale message
    CHECK(ipc_claim_family(&ipc, &request, 0,
                           config.max_waiting_time) == 0,
          "Stale message rejected");

    CHECK(families[slot2].state == FAMILY_WAITING,
          "New family remains unaffected");

    // Simulate an expired waiting time
    CHECK(sem_lock(&ipc, SEM_STATE) == 0,
          "Lock acquired for timeout test");

    families[slot2].arrival_time.tv_sec -=
        (time_t)config.max_waiting_time + 1;

    CHECK(sem_unlock(&ipc, SEM_STATE) == 0,
          "Expired arrival time simulated");

    // Test timeout sweeper
    CHECK(ipc_expire_waiting_families(
              &ipc, config.max_waiting_time) == 1,
          "Expired family detected");

    CHECK(shared->unhappy_families == 1,
          "Unhappy statistics updated");

    CHECK(shared->waiting_families == 0,
          "Waiting count updated");

    CHECK(families[slot2].state == FAMILY_FREE,
          "Expired family slot released");

    // Final invariant checks
    CHECK(ipc_check_invariants(&ipc) == 0,
          "Final invariant check passed");

    CHECK(semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL)
          == (int)capacity,
          "All family slots recovered");

    printf("\n=== ALL FAMILY TESTS PASSED ===\n");

    result = EXIT_SUCCESS;

cleanup:

    ipc_cleanup(&ipc);
    free_config(&config);

    printf("IPC cleanup completed.\n");

    return result;
}
