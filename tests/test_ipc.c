
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/sem.h>

#include "config.h"
#include "common.h"
#include "ipc.h"

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr,
                "Usage: %s <config_file>\n", argv[0]);
        return EXIT_FAILURE;
    }

    Config config;
    IPCResources ipc;

    // Load configuration
    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    // Temporary capacity for IPC testing
    size_t family_capacity;

    if (calculate_family_capacity(
            &config, &family_capacity) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    // Initialize IPC resources
    if (ipc_init(&config, family_capacity, &ipc) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    printf("IPC resources created successfully.\n");

    printf("Shared Memory ID: %d\n", ipc.shm_id);
    printf("Message Queue ID: %d\n", ipc.msg_id);
    printf("Semaphore ID: %d\n", ipc.sem_id);
    printf("Shared Memory Size: %zu bytes\n",
           ipc.shm_size);

    printf("Number of counters: %d\n",
           ipc.shared->num_counters);

    printf("Family capacity: %zu\n",
           ipc.shared->family_capacity);

    printf("Max babies per family: %zu\n",
           ipc.shared->max_babies_per_family);

    int slots = semctl(ipc.sem_id,
                       SEM_FREE_SLOTS, GETVAL);

    printf("Free slots semaphore: %d\n", slots);

    if (slots < 0 || (size_t)slots != family_capacity) {
        ipc_cleanup(&ipc);
        free_config(&config);
        return EXIT_FAILURE;
    }

    fflush(stdout);

    // Create a test child process
    pid_t pid = fork();

    if (pid < 0) {

        perror("fork");

        ipc_cleanup(&ipc);
        free_config(&config);

        return EXIT_FAILURE;
    }

    if (pid == 0) {

        RegistrationRequest request;

        // Receive a message from the parent
        if (ipc_receive_request(
                &ipc, &request, 0) != 0) {

            perror("Receive request");
            ipc_detach(&ipc);
            _exit(EXIT_FAILURE);
        }

        printf("[Child] Received ticket: %llu\n",
               (unsigned long long)request.ticket);

        // Protect the shared memory
        if (sem_lock(&ipc, SEM_STATE) != 0) {

            perror("Semaphore lock");
            ipc_detach(&ipc);
            _exit(EXIT_FAILURE);
        }

        ipc.shared->registered_babies++;

        printf("[Child] Updated shared memory.\n");

        if (sem_unlock(&ipc, SEM_STATE) != 0) {

            perror("Semaphore unlock");
            ipc_detach(&ipc);
            _exit(EXIT_FAILURE);
        }

        ipc_detach(&ipc);

        fflush(stdout);

        _exit(EXIT_SUCCESS);
    }

    // Parent sends a test request
    RegistrationRequest request = {
        .mtype = 1,
        .ticket = 1,
        .family_slot = 0
    };

    if (ipc_send_request(&ipc, &request, 0) != 0) {

        perror("Send request");

        // Removing the queue releases the blocked child
        ipc_cleanup(&ipc);
        waitpid(pid, NULL, 0);
        free_config(&config);

        return EXIT_FAILURE;
    }

    printf("[Parent] Request sent.\n");
    fflush(stdout);

    // Wait for child to finish
    int status;

    int passed =
        waitpid(pid, &status, 0) == pid &&
        WIFEXITED(status) &&
        WEXITSTATUS(status) == EXIT_SUCCESS &&
        ipc.shared->registered_babies == 1;

    printf("[Parent] Registered babies: %llu\n",
           (unsigned long long)
           ipc.shared->registered_babies);

    printf("\nIPC test: %s\n",
           passed ? "PASSED" : "FAILED");

    // Remove IPC resources
    ipc_cleanup(&ipc);

    free_config(&config);

    printf("IPC cleanup completed.\n");

    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
