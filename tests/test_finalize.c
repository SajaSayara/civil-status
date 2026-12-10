
#include <stdio.h>
#include <stdlib.h>
#include <sys/sem.h>

#include "config.h"
#include "ipc.h"
#include "supervisor.h"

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
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    IPCResources ipc;

    size_t capacity;
    size_t slot1, slot2;
    uint64_t ticket1, ticket2;

    int result = EXIT_FAILURE;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (calculate_family_capacity(&config, &capacity) != 0 ||
        ipc_init(&config, capacity, &ipc) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    Family *families = ipc_get_families(&ipc);

    printf("\n=== Shutdown Reconciliation Test ===\n\n");

    CHECK(capacity >= 2,
          "Enough capacity for test");

    // First family remains RESERVED
    CHECK(ipc_reserve_family(&ipc, &slot1, &ticket1) == 0,
          "Reserved family created");

    // Second family becomes WAITING
    CHECK(ipc_reserve_family(&ipc, &slot2, &ticket2) == 0,
          "Second family reserved");

    families[slot2].num_babies = 1;

    CHECK(ipc_publish_family(&ipc, slot2, ticket2) == 0,
          "Waiting family created");

    CHECK(ipc_check_invariants(&ipc) == 0,
          "Initial invariant check");

    CHECK(supervisor_request_stop(&ipc, STOP_EXTERNAL) == 0,
          "Simulation stopped");

    CHECK(ipc_finalize_families(&ipc) == 0,
          "Family finalization successful");

    CHECK(families[slot1].state == FAMILY_FREE,
          "Reserved slot released");

    CHECK(families[slot2].state == FAMILY_FREE,
          "Waiting slot released");

    CHECK(ipc.shared->waiting_families == 0,
          "No remaining waiting families");

    CHECK(ipc.shared->cancelled_requests == 1,
          "Cancelled request counted");

    CHECK(ipc.shared->unhappy_families == 0,
          "Unhappy count unchanged");

    CHECK(semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL)
          == (int)capacity,
          "Full capacity restored");

    CHECK(ipc_finalize_families(&ipc) == 0,
          "Repeated finalization is safe");

    CHECK(ipc.shared->cancelled_requests == 1,
          "No duplicate cancellation");

    CHECK(ipc_check_invariants(&ipc) == 0,
          "Final invariant check");

    result = EXIT_SUCCESS;

cleanup:

    ipc_cleanup(&ipc);
    free_config(&config);

    printf("\nFinalization test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}

