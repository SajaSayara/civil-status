
#include "ipc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <math.h>

#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/msg.h>
#include <sys/sem.h>

// Semaphore control arguments
union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

// Common message type for registration requests
#define REQUEST_TYPE 1L

// Safe size addition
static int add_size(size_t a, size_t b, size_t *result)
{
    if (a > SIZE_MAX - b)
        return -1;

    *result = a + b;

    return 0;
}

// Safe size multiplication
static int multiply_size(size_t a, size_t b,
                         size_t *result)
{
    if (a != 0 && b > SIZE_MAX / a)
        return -1;

    *result = a * b;

    return 0;
}

// Align a shared memory offset
static int align_size(size_t value, size_t alignment,
                      size_t *result)
{
    size_t remainder = value % alignment;

    size_t padding = remainder ?
                     alignment - remainder : 0;

    return add_size(value, padding, result);
}

// Calculate dynamic shared memory layout
static int calculate_layout(
    const Config *config,
    size_t family_capacity,
    size_t *total_size,
    size_t *families_offset,
    size_t *babies_offset,
    size_t *max_babies)
{
    size_t counters_size;
    size_t families_size;
    size_t babies_count;
    size_t babies_size;
    size_t offset;

    if (config->births_mode == BIRTHS_WEIGHTED)
        *max_babies = config->births_weights_count;
    else
        *max_babies = (size_t)config->max_babies;

    if (*max_babies == 0 || family_capacity == 0)
        return -1;

    // Counters array
    if (multiply_size(
            (size_t)config->num_counters,
            sizeof(Counter),
            &counters_size) != 0)
        return -1;

    if (add_size(sizeof(SharedState),
                 counters_size, &offset) != 0)
        return -1;

    // Families array
    if (align_size(offset, _Alignof(Family),
                   families_offset) != 0)
        return -1;

    if (multiply_size(family_capacity,
                      sizeof(Family),
                      &families_size) != 0)
        return -1;

    if (add_size(*families_offset,
                 families_size, &offset) != 0)
        return -1;

    // Babies array
    if (align_size(offset, _Alignof(Baby),
                   babies_offset) != 0)
        return -1;

    if (multiply_size(family_capacity,
                      *max_babies,
                      &babies_count) != 0)
        return -1;

    if (multiply_size(babies_count,
                      sizeof(Baby),
                      &babies_size) != 0)
        return -1;

    if (add_size(*babies_offset,
                 babies_size, total_size) != 0)
        return -1;

    return 0;
}

// Access the families array
Family *ipc_get_families(const IPCResources *ipc)
{
    if (ipc == NULL || ipc->shared == NULL)
        return NULL;

    return (Family *)(
        (char *)ipc->shared +
        ipc->shared->families_offset
    );
}

// Access the babies of a particular family
Baby *ipc_get_babies(const IPCResources *ipc,
                    size_t family_slot)
{
    if (ipc == NULL || ipc->shared == NULL)
        return NULL;

    if (family_slot >= ipc->shared->family_capacity)
        return NULL;

    Family *families = ipc_get_families(ipc);

    return (Baby *)(
        (char *)ipc->shared +
        families[family_slot].babies_offset
    );
}

// Initialize IPC resources
int ipc_init(const Config *config,
             size_t family_capacity,
             IPCResources *ipc)
{
    if (ipc == NULL)
        return -1;

    ipc->shm_id = -1;
    ipc->msg_id = -1;
    ipc->sem_id = -1;
    ipc->shm_size = 0;
    ipc->shared = NULL;

    if (validate_config(config) != 0 ||
        family_capacity == 0 ||
        family_capacity > 32767)
        return -1;

    size_t families_offset;
    size_t babies_offset;
    size_t max_babies;

    // Calculate required shared memory size
    if (calculate_layout(
            config,
            family_capacity,
            &ipc->shm_size,
            &families_offset,
            &babies_offset,
            &max_babies) != 0) {

        fprintf(stderr,
                "Shared memory size calculation failed.\n");

        return -1;
    }

    // Create shared memory
    ipc->shm_id = shmget(
        IPC_PRIVATE,
        ipc->shm_size,
        IPC_CREAT | 0600
    );

    if (ipc->shm_id == -1) {
        perror("shmget");
        goto error;
    }

    // Attach shared memory
    void *address = shmat(
        ipc->shm_id, NULL, 0
    );

    if (address == (void *)-1) {
        perror("shmat");
        goto error;
    }

    ipc->shared = address;

    memset(ipc->shared, 0, ipc->shm_size);

    // Create message queue
    ipc->msg_id = msgget(
        IPC_PRIVATE,
        IPC_CREAT | 0600
    );

    if (ipc->msg_id == -1) {
        perror("msgget");
        goto error;
    }

    // Create semaphores
    ipc->sem_id = semget(
        IPC_PRIVATE,
        SEM_COUNT,
        IPC_CREAT | 0600
    );

    if (ipc->sem_id == -1) {
        perror("semget");
        goto error;
    }

    // Initialize all semaphores to unlocked
    unsigned short values[SEM_COUNT];

    for (int i = 0; i < SEM_COUNT; i++)
        values[i] = 1;

    values[SEM_FREE_SLOTS] =
        (unsigned short)family_capacity;

    union semun arg;

    arg.array = values;

    if (semctl(ipc->sem_id, 0,
               SETALL, arg) == -1) {

        perror("semctl SETALL");

        goto error;
    }

    // Initialize shared state
    SharedState *shared = ipc->shared;

    shared->running = 1;
    shared->stop_reason = STOP_NONE;

    shared->num_counters = config->num_counters;

    shared->next_ticket = 1;
    shared->next_registration_id = 1;

    shared->family_capacity = family_capacity;

    shared->max_babies_per_family = max_babies;

    shared->families_offset = families_offset;
    shared->babies_offset = babies_offset;

    if (clock_gettime(CLOCK_MONOTONIC,
                      &shared->start_time) == -1) {

        perror("clock_gettime");

        goto error;
    }

    // Initialize counters
    for (int i = 0; i < config->num_counters; i++) {

        shared->counters[i].counter_id = i + 1;
        shared->counters[i].pid = 0;
        shared->counters[i].state = COUNTER_IDLE;
    }

    // Initialize family slots
    Family *families = ipc_get_families(ipc);

    for (size_t i = 0; i < family_capacity; i++) {

        families[i].state = FAMILY_FREE;

        families[i].assigned_counter = -1;

        families[i].babies_offset =
            babies_offset +
            i * max_babies * sizeof(Baby);
    }

    return 0;

error:

    ipc_cleanup(ipc);

    return -1;
}

// Internal semaphore operation
static int semaphore_operation(
    const IPCResources *ipc,
    SemaphoreIndex index,
    short operation)
{
    if (ipc == NULL || ipc->sem_id < 0 ||
        index < 0 || index >= SEM_COUNT) {

        errno = EINVAL;

        return -1;
    }

    struct sembuf op;

    op.sem_num = (unsigned short)index;
    op.sem_op = operation;
    op.sem_flg =
        (index == SEM_FREE_SLOTS) ? 0 : SEM_UNDO;

    int result;

    do {

        result = semop(ipc->sem_id, &op, 1);

    } while (result == -1 && errno == EINTR);

    return result;
}

// Lock a semaphore
int sem_lock(const IPCResources *ipc,
             SemaphoreIndex index)
{
    return semaphore_operation(ipc, index, -1);
}

// Unlock a semaphore
int sem_unlock(const IPCResources *ipc,
               SemaphoreIndex index)
{
    return semaphore_operation(ipc, index, 1);
}

// Send a registration request
int ipc_send_request(
    const IPCResources *ipc,
    const RegistrationRequest *request,
    int flags)
{
    if (ipc == NULL || request == NULL ||
        ipc->msg_id < 0) {

        errno = EINVAL;

        return -1;
    }

    RegistrationRequest message = *request;

    message.mtype = REQUEST_TYPE;

    return msgsnd(
        ipc->msg_id,
        &message,
        sizeof(message) - sizeof(long),
        flags
    );
}

// Receive a registration request
int ipc_receive_request(
    const IPCResources *ipc,
    RegistrationRequest *request,
    int flags)
{
    if (ipc == NULL || request == NULL ||
        ipc->msg_id < 0) {

        errno = EINVAL;

        return -1;
    }

    size_t message_size =
        sizeof(*request) - sizeof(long);

    ssize_t received = msgrcv(
        ipc->msg_id,
        request,
        message_size,
        REQUEST_TYPE,
        flags
    );

    if (received == -1)
        return -1;

    if ((size_t)received != message_size) {

        errno = EBADMSG;

        return -1;
    }

    return 0;
}

// Detach shared memory
void ipc_detach(IPCResources *ipc)
{
    if (ipc != NULL && ipc->shared != NULL) {

        if (shmdt(ipc->shared) == -1)
            perror("shmdt");

        ipc->shared = NULL;
    }
}

// Remove all IPC resources
void ipc_cleanup(IPCResources *ipc)
{
    if (ipc == NULL)
        return;

    ipc_detach(ipc);

    if (ipc->msg_id >= 0) {

        if (msgctl(ipc->msg_id,
                   IPC_RMID, NULL) == -1)
            perror("msgctl IPC_RMID");

        ipc->msg_id = -1;
    }

    if (ipc->sem_id >= 0) {

        if (semctl(ipc->sem_id,
                   0, IPC_RMID) == -1)
            perror("semctl IPC_RMID");

        ipc->sem_id = -1;
    }

    if (ipc->shm_id >= 0) {

        if (shmctl(ipc->shm_id,
                   IPC_RMID, NULL) == -1)
            perror("shmctl IPC_RMID");

        ipc->shm_id = -1;
    }

    ipc->shm_size = 0;
}

// Calculate family capacity from runtime configuration
int calculate_family_capacity(const Config *config,
                              size_t *capacity)
{
    if (config == NULL || capacity == NULL ||
        validate_config(config) != 0)
        return -1;

    double result;

    if (config->capacity_mode == CAPACITY_FIXED) {

        result = config->family_capacity;

    } else {

        double lambda;

        if (config->arrival_mode == ARRIVAL_POISSON) {

            lambda = config->arrival_rate / 60.0;

        } else {

            lambda = 2.0 /
                (config->arrival_min +
                 config->arrival_max);
        }

        double mu =
            lambda * config->max_waiting_time;

        result = config->num_counters +
                 ceil(mu +
                 config->capacity_safety_factor *
                 sqrt(mu)) +
                 config->capacity_extra;
    }

    // Linux System V semaphore maximum value
    const int semaphore_max = 32767;

    if (!isfinite(result) ||
        result < 1 ||
        result > semaphore_max) {

        fprintf(stderr,
                "Family capacity exceeds supported limits.\n");

        return -1;
    }

    *capacity = (size_t)result;

    return 0;
}
