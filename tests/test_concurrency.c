
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>

#include "config.h"
#include "ipc.h"

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <config_file>\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    Config config;
    IPCResources ipc;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    size_t family_capacity =
        (size_t)config.num_counters + 1;

    if (ipc_init(&config, family_capacity, &ipc) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    // Number of increments per process (test workload)
    const int iterations = 10000;

    int created = 0;
    int failed = 0;

    printf("Testing %d concurrent processes.\n",
           config.num_counters);

    fflush(stdout);

    // Dynamically create counter processes
    for (int i = 0; i < config.num_counters; i++) {

        pid_t pid = fork();

        if (pid < 0) {
            perror("fork");
            failed = 1;
            break;
        }

        if (pid == 0) {

            for (int j = 0; j < iterations; j++) {

                if (sem_lock(&ipc, SEM_STATE) != 0) {
                    perror("sem_lock");
                    ipc_detach(&ipc);
                    _exit(EXIT_FAILURE);
                }

                ipc.shared->registered_babies++;

                if (sem_unlock(&ipc, SEM_STATE) != 0) {
                    perror("sem_unlock");
                    ipc_detach(&ipc);
                    _exit(EXIT_FAILURE);
                }
            }

            printf("Process %d completed.\n", i + 1);

            fflush(stdout);

            ipc_detach(&ipc);

            _exit(EXIT_SUCCESS);
        }

        created++;
    }

    // Wait for all created processes
    for (int i = 0; i < created; i++) {

        int status;
        pid_t result;

        do {
            result = waitpid(-1, &status, 0);
        } while (result == -1 && errno == EINTR);

        if (result == -1 ||
            !WIFEXITED(status) ||
            WEXITSTATUS(status) != EXIT_SUCCESS) {

            failed = 1;
        }
    }

    uint64_t expected =
        (uint64_t)config.num_counters * iterations;

    uint64_t actual =
        ipc.shared->registered_babies;

    printf("\nExpected total: %llu\n",
           (unsigned long long)expected);

    printf("Actual total:   %llu\n",
           (unsigned long long)actual);

    int passed = !failed && expected == actual;

    printf("\nConcurrency test: %s\n",
           passed ? "PASSED" : "FAILED");

    ipc_cleanup(&ipc);
    free_config(&config);

    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
