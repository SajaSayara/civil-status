
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/sem.h>

#include "config.h"
#include "ipc.h"

int main(int argc, char *argv[])
{
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    IPCResources ipc;

    size_t capacity;
    size_t slot;
    uint64_t ticket;

    int result = EXIT_FAILURE;
    pid_t pid = -1;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (calculate_family_capacity(
            &config, &capacity) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    if (ipc_init(&config, capacity, &ipc) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    // Occupy every available family slot
    for (size_t i = 0; i < capacity; i++) {

        if (ipc_reserve_family(
                &ipc, &slot, &ticket) != 0)
            goto cleanup;
    }

    printf("All %zu family slots occupied.\n", capacity);

    printf("Available slots: %d\n",
           semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL));

    fflush(stdout);

    pid = fork();

    if (pid < 0) {
        perror("fork");
        goto cleanup;
    }

    if (pid == 0) {

        printf("[Child] Waiting for a free slot...\n");
        fflush(stdout);

        int rc = ipc_reserve_family(
            &ipc, &slot, &ticket
        );

        int saved_errno = errno;

        int passed =
            rc == -1 && saved_errno == ECANCELED;

        printf("[Child] Shutdown detected: %s\n",
               passed ? "YES" : "NO");

        fflush(stdout);

        ipc_detach(&ipc);

        _exit(passed ? EXIT_SUCCESS : EXIT_FAILURE);
    }

    // Wait until the child records a capacity stall.
    int stalled = 0;

    for (int i = 0; i < 200; i++) {

        if (sem_lock(&ipc, SEM_STATE) != 0)
            goto cleanup;

        stalled = ipc.shared->capacity_stalls == 1;

        if (sem_unlock(&ipc, SEM_STATE) != 0)
            goto cleanup;

        if (stalled)
            break;

        usleep(10000);
    }

    if (!stalled) {
        fprintf(stderr, "Child did not enter stall.\n");
        goto cleanup;
    }

    printf("[Parent] Capacity stall detected.\n");

    // Stop the simulation
    if (sem_lock(&ipc, SEM_STATE) != 0)
        goto cleanup;

    ipc.shared->running = 0;
    ipc.shared->stop_reason = STOP_EXTERNAL;

    if (sem_unlock(&ipc, SEM_STATE) != 0)
        goto cleanup;

    printf("[Parent] Simulation stopped.\n");
    fflush(stdout);

    int status;
    int finished = 0;

    // Bounded wait for the child to exit
    for (int i = 0; i < 200; i++) {

        pid_t w = waitpid(pid, &status, WNOHANG);

        if (w == pid) {
            finished = 1;
            pid = -1;
            break;
        }

        if (w < 0 && errno != EINTR)
            goto cleanup;

        usleep(10000);
    }

    printf("Capacity stalls: %llu\n",
           (unsigned long long)
           ipc.shared->capacity_stalls);

    if (finished &&
        WIFEXITED(status) &&
        WEXITSTATUS(status) == EXIT_SUCCESS &&
        ipc.shared->capacity_stalls == 1) {

        result = EXIT_SUCCESS;
    }

cleanup:

    if (pid > 0) {
        kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) < 0 &&
               errno == EINTR) {}
    }

    // Cancel remaining reserved families
    Family *families = ipc_get_families(&ipc);

    for (size_t i = 0; i < capacity; i++) {

        if (families[i].state == FAMILY_RESERVED) {

            if (ipc_release_family(
                    &ipc, i, families[i].ticket) != 0)
                result = EXIT_FAILURE;
        }
    }

    if (ipc_check_invariants(&ipc) == 0) {

        printf("Final invariant check: PASSED\n");

    } else {

        printf("Final invariant check: FAILED\n");
        result = EXIT_FAILURE;
    }

    ipc_cleanup(&ipc);
    free_config(&config);

    printf("\nShutdown test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}
