
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/wait.h>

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
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    IPCResources ipc;

    size_t capacity, slot;
    uint64_t ticket;

    int result = EXIT_FAILURE;
    pid_t pid = -1;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (calculate_family_capacity(&config, &capacity) != 0 ||
        ipc_init(&config, capacity, &ipc) != 0) {

        free_config(&config);
        return EXIT_FAILURE;
    }

    SharedState *shared = ipc.shared;
    Family *families = ipc_get_families(&ipc);

    printf("\n=== Safe Messaging Tests ===\n\n");

    // Test successful message delivery
    CHECK(ipc_reserve_family(&ipc, &slot, &ticket) == 0,
          "Family reserved");

    families[slot].num_babies = 1;

    CHECK(ipc_publish_family(&ipc, slot, ticket) == 0,
          "Family published");

    RegistrationRequest request = {
        .mtype = 1,
        .ticket = ticket,
        .family_slot = slot
    };

    CHECK(ipc_send_request_safe(&ipc, &request) == 0,
          "Safe message sending");

    RegistrationRequest received;

    CHECK(ipc_receive_request_safe(&ipc, &received) == 0,
          "Safe message receiving");

    CHECK(received.ticket == ticket &&
          received.family_slot == slot,
          "Message contents verified");

    // Expire the first test family
    CHECK(sem_lock(&ipc, SEM_STATE) == 0,
          "State locked");

    families[slot].arrival_time.tv_sec -=
        (time_t)config.max_waiting_time + 1;

    CHECK(sem_unlock(&ipc, SEM_STATE) == 0,
          "State unlocked");

    CHECK(ipc_expire_waiting_families(
              &ipc, config.max_waiting_time) == 1,
          "First test family released");

    uint64_t unhappy_before = shared->unhappy_families;

    // Fill the message queue
    RegistrationRequest dummy = {
        .mtype = 1,
        .ticket = 0,
        .family_slot = 0
    };

    size_t messages = 0;

    while (ipc_send_request(
               &ipc, &dummy, IPC_NOWAIT) == 0) {

        messages++;
    }

    CHECK(errno == EAGAIN,
          "Message queue is full");

    printf("Queued test messages: %zu\n", messages);

    // Create another family while the queue is full
    CHECK(ipc_reserve_family(&ipc, &slot, &ticket) == 0,
          "New family reserved");

    families[slot].num_babies = 1;

    CHECK(ipc_publish_family(&ipc, slot, ticket) == 0,
          "New family published");

    request.ticket = ticket;
    request.family_slot = slot;

    int rc = ipc_send_request_safe(&ipc, &request);
    int send_error = errno;

    CHECK(rc == -1 && send_error == ETIMEDOUT,
          "Sending timeout detected");

    CHECK(shared->failed_requests == 1,
          "Failed request counted");

    CHECK(shared->unhappy_families == unhappy_before,
          "Unhappy count unchanged");

    CHECK(families[slot].state == FAMILY_FREE,
          "Failed family slot released");

    CHECK(ipc_check_invariants(&ipc) == 0,
          "State consistent after send failure");

    // Empty the message queue
    while (ipc_receive_request(
               &ipc, &received, IPC_NOWAIT) == 0) {}

    CHECK(errno == ENOMSG,
          "Message queue emptied");

    fflush(stdout);

    // Test receiver shutdown
    pid = fork();

    CHECK(pid >= 0, "Receiver process created");

    if (pid == 0) {

        // Safety limit for this test only
        alarm(5);

        RegistrationRequest msg;

        int rc = ipc_receive_request_safe(&ipc, &msg);
        int saved_errno = errno;

        int passed =
            rc == -1 && saved_errno == ECANCELED;

        printf("[Child] Shutdown detected: %s\n",
               passed ? "YES" : "NO");

        fflush(stdout);
        ipc_detach(&ipc);

        _exit(passed ? EXIT_SUCCESS : EXIT_FAILURE);
    }

    // Allow the receiver to enter its retry loop
    usleep(100000);

    int status;

    pid_t w = waitpid(pid, &status, WNOHANG);

    if (w == pid)
        pid = -1;

    CHECK(w == 0, "Receiver waiting on empty queue");

    CHECK(sem_lock(&ipc, SEM_STATE) == 0,
          "State locked for shutdown");

    shared->running = 0;
    shared->stop_reason = STOP_EXTERNAL;

    CHECK(sem_unlock(&ipc, SEM_STATE) == 0,
          "Simulation stopped");

    do {
        w = waitpid(pid, &status, 0);
    } while (w == -1 && errno == EINTR);

    if (w > 0)
        pid = -1;

    CHECK(w > 0 && WIFEXITED(status) &&
          WEXITSTATUS(status) == EXIT_SUCCESS,
          "Receiver exited safely");

    CHECK(ipc_check_invariants(&ipc) == 0,
          "Final invariant check");

    CHECK(semctl(ipc.sem_id, SEM_FREE_SLOTS, GETVAL)
          == (int)capacity,
          "All family slots recovered");

    result = EXIT_SUCCESS;

cleanup:

    if (pid > 0) {
        kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) < 0 &&
               errno == EINTR) {}
    }

    ipc_cleanup(&ipc);
    free_config(&config);

    printf("\nSafe messaging test: %s\n",
           result == EXIT_SUCCESS ? "PASSED" : "FAILED");

    return result;
}
