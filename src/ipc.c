#define _GNU_SOURCE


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
    ipc->wait_timeout_ms = config->ipc_wait_timeout_ms;
    ipc->message_retry_delay_ms = config->message_retry_delay_ms;
    ipc->message_send_timeout_ms = config->message_send_timeout_ms;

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

// Calculate elapsed time in seconds
static double elapsed_seconds(struct timespec start,
                              struct timespec end)
{
    return (double)(end.tv_sec - start.tv_sec) +
           (end.tv_nsec - start.tv_nsec) / 1e9;
}


// Wait for a free slot with periodic shutdown checks
static int wait_for_free_slot(const IPCResources *ipc)
{
    struct sembuf op = {
        .sem_num = SEM_FREE_SLOTS,
        .sem_op = -1,
        .sem_flg = 0
    };

    while (1) {

        if (sem_lock(ipc, SEM_STATE) != 0)
            return -1;

        int running = ipc->shared->running;

        if (sem_unlock(ipc, SEM_STATE) != 0)
            return -1;

        if (!running) {
            errno = ECANCELED;
            return -1;
        }

        struct timespec timeout = {
            .tv_sec = ipc->wait_timeout_ms / 1000,
            .tv_nsec =
                (ipc->wait_timeout_ms % 1000) * 1000000L
        };

        if (semtimedop(ipc->sem_id,
                       &op, 1, &timeout) == 0)
            return 0;

        if (errno == EAGAIN || errno == EINTR)
            continue;

        return -1;
    }
}

// Reserve a free family slot
int ipc_reserve_family(const IPCResources *ipc,
                       size_t *slot,
                       uint64_t *ticket)
{
    if (!ipc || !ipc->shared || !slot || !ticket)
        return -1;

    struct sembuf op = {
        .sem_num = SEM_FREE_SLOTS,
        .sem_op = -1,
        .sem_flg = IPC_NOWAIT
    };

    // Try to reserve a slot immediately
    if (semop(ipc->sem_id, &op, 1) == -1) {

        if (errno != EAGAIN)
            return -1;

        // Record a capacity stall
        if (sem_lock(ipc, SEM_STATE) != 0)
            return -1;

        ipc->shared->capacity_stalls++;

        if (sem_unlock(ipc, SEM_STATE) != 0)
            return -1;

        // Wait for an available slot
        if (wait_for_free_slot(ipc) != 0)
            return -1;
    }

    if (sem_lock(ipc, SEM_STATE) != 0) {
        sem_unlock(ipc, SEM_FREE_SLOTS);
        return -1;
    }

    SharedState *shared = ipc->shared;
    Family *families = ipc_get_families(ipc);

    if (!shared->running ||
        shared->next_ticket == UINT64_MAX)
        goto reserve_error;

    for (size_t i = 0; i < shared->family_capacity; i++) {

        if (families[i].state != FAMILY_FREE)
            continue;

        size_t offset = families[i].babies_offset;

        memset(&families[i], 0, sizeof(Family));

        families[i].babies_offset = offset;
        families[i].state = FAMILY_RESERVED;
        families[i].ticket = shared->next_ticket++;
        families[i].assigned_counter = -1;

        memset(ipc_get_babies(ipc, i), 0,
               shared->max_babies_per_family *
               sizeof(Baby));

        *slot = i;
        *ticket = families[i].ticket;

        return sem_unlock(ipc, SEM_STATE);
    }

reserve_error:

    sem_unlock(ipc, SEM_STATE);
    sem_unlock(ipc, SEM_FREE_SLOTS);

    return -1;
}


// Publish a completed family request
int ipc_publish_family(const IPCResources *ipc,
                       size_t slot,
                       uint64_t ticket)
{
    if (!ipc || !ipc->shared ||
        slot >= ipc->shared->family_capacity)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    Family *family = &ipc_get_families(ipc)[slot];

    int result = -1;

    if (ipc->shared->running &&
        family->ticket == ticket &&
        family->state == FAMILY_RESERVED &&
        family->num_babies > 0 &&
        (size_t)family->num_babies <=
            ipc->shared->max_babies_per_family) {

        if (clock_gettime(CLOCK_MONOTONIC,
                          &family->arrival_time) == 0) {

            family->state = FAMILY_WAITING;

            ipc->shared->total_arrived_families++;
            ipc->shared->waiting_families++;

            result = 0;
        }
    }

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return result;
}


// Atomically claim a valid waiting family
int ipc_claim_family(const IPCResources *ipc,
                     const RegistrationRequest *request,
                     int counter_index,
                     int max_waiting_time)
{
    if (!ipc || !ipc->shared || !request ||
        max_waiting_time <= 0 ||
        counter_index < 0 ||
        counter_index >= ipc->shared->num_counters ||
        request->family_slot >=
            ipc->shared->family_capacity)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    SharedState *shared = ipc->shared;

    Family *family =
        &ipc_get_families(ipc)[request->family_slot];

    Counter *counter =
        &shared->counters[counter_index];

    int result = 0;
    int expired = 0;

    // Reject stale or already claimed requests
    if (!shared->running ||
        family->ticket != request->ticket ||
        family->state != FAMILY_WAITING)
        goto claim_end;

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        result = -1;
        goto claim_end;
    }

    double waited =
        elapsed_seconds(family->arrival_time, now);

    if (waited > max_waiting_time) {

        family->state = FAMILY_UNHAPPY;

        shared->waiting_families--;
        shared->unhappy_families++;

        expired = 1;

        goto claim_end;
    }

    if (counter->state != COUNTER_IDLE) {
        result = -1;
        goto claim_end;
    }

    // Claim the family atomically
    family->state = FAMILY_IN_SERVICE;
    family->service_start = now;
    family->assigned_counter = counter_index;

    shared->waiting_families--;

    counter->state = COUNTER_BUSY;
    counter->current_ticket = family->ticket;

    result = 1;

claim_end:

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    if (expired) {

        if (ipc_release_family(
                ipc,
                request->family_slot,
                request->ticket) != 0)
            return -1;
    }

    return result;
}



// Release a slot while SEM_STATE is already held
static int release_family_locked(
    const IPCResources *ipc,
    size_t slot,
    uint64_t ticket)
{
    Family *family = &ipc_get_families(ipc)[slot];

    if (family->ticket != ticket ||
        (family->state != FAMILY_REGISTERED &&
         family->state != FAMILY_UNHAPPY &&
         family->state != FAMILY_REJECTED &&
         family->state != FAMILY_RESERVED))
        return -1;

    size_t offset = family->babies_offset;

    if (sem_unlock(ipc, SEM_FREE_SLOTS) != 0)
        return -1;

    memset(family, 0, sizeof(Family));

    family->babies_offset = offset;
    family->assigned_counter = -1;
    family->state = FAMILY_FREE;

    return 0;
}

// Public family release function
int ipc_release_family(const IPCResources *ipc,
                       size_t slot,
                       uint64_t ticket)
{
    if (!ipc || !ipc->shared ||
        slot >= ipc->shared->family_capacity)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    int result = release_family_locked(
        ipc, slot, ticket
    );

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return result;
}

// Check shared state consistency.
// Call only when slot allocation/release is quiescent.
int ipc_check_invariants(const IPCResources *ipc)
{
    if (!ipc || !ipc->shared)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    SharedState *shared = ipc->shared;
    Family *families = ipc_get_families(ipc);

    size_t free_slots = 0;
    size_t waiting = 0;
    size_t in_service = 0;
    size_t busy_counters = 0;

    uint64_t registered = 0;
    int valid = 1;

    for (size_t i = 0; i < shared->family_capacity; i++) {

        Family *f = &families[i];

        switch (f->state) {

            case FAMILY_FREE:
                free_slots++;
                break;

            case FAMILY_RESERVED:
                break;

            case FAMILY_WAITING:
                waiting++;
                break;

            case FAMILY_IN_SERVICE:
                in_service++;
                break;

            case FAMILY_REGISTERED:
            case FAMILY_UNHAPPY:
            case FAMILY_REJECTED:
                break;

            default:
                valid = 0;
        }

        if (f->state != FAMILY_FREE && f->ticket == 0)
            valid = 0;

        if (f->state != FAMILY_FREE &&
            f->state != FAMILY_RESERVED &&
            (f->num_babies <= 0 ||
             (size_t)f->num_babies >
                 shared->max_babies_per_family))
            valid = 0;
    }

    for (int i = 0; i < shared->num_counters; i++) {

        Counter *c = &shared->counters[i];

        registered += c->registered_babies;

        if (c->state == COUNTER_BUSY)
            busy_counters++;
    }

    int semaphore_value = semctl(
        ipc->sem_id, SEM_FREE_SLOTS, GETVAL
    );

    if (semaphore_value < 0 ||
        (size_t)semaphore_value != free_slots)
        valid = 0;

    if (waiting != shared->waiting_families)
        valid = 0;

    if (busy_counters != in_service)
        valid = 0;

    if (registered != shared->registered_babies)
        valid = 0;

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return valid ? 0 : -1;
}

// Expire families that exceeded their waiting limit
int ipc_expire_waiting_families(
    const IPCResources *ipc,
    int max_waiting_time)
{
    if (!ipc || !ipc->shared ||
        max_waiting_time <= 0)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    SharedState *shared = ipc->shared;
    Family *families = ipc_get_families(ipc);

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        sem_unlock(ipc, SEM_STATE);
        return -1;
    }

    int expired = 0;

    for (size_t i = 0;
         i < shared->family_capacity;
         i++) {

        Family *family = &families[i];

        if (family->state != FAMILY_WAITING)
            continue;

        double waited =
            elapsed_seconds(family->arrival_time, now);

        if (waited <= max_waiting_time)
            continue;

        uint64_t ticket = family->ticket;

        family->state = FAMILY_UNHAPPY;

        if (release_family_locked(
                ipc, i, ticket) != 0) {

            family->state = FAMILY_WAITING;

            sem_unlock(ipc, SEM_STATE);
            return -1;
        }

        shared->waiting_families--;
        shared->unhappy_families++;

        expired++;
    }

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return expired;
}

// Read the simulation running flag safely
static int simulation_running(const IPCResources *ipc)
{
    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    int running = ipc->shared->running;

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return running;
}

// Configurable retry delay
static void message_retry_sleep(int milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,
        .tv_nsec = (milliseconds % 1000) * 1000000L
    };

    nanosleep(&delay, NULL);
}

// Recover a waiting family after a failed send
static int cancel_failed_request(
    const IPCResources *ipc,
    const RegistrationRequest *request)
{
    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    SharedState *shared = ipc->shared;

    Family *family =
        &ipc_get_families(ipc)[request->family_slot];

    int result = 0;

    if (family->ticket == request->ticket &&
        family->state == FAMILY_WAITING) {

        family->state = FAMILY_REJECTED;

        if (release_family_locked(
                ipc,
                request->family_slot,
                request->ticket) == 0) {

            shared->waiting_families--;

            if (shared->running)
                shared->failed_requests++;
            else
                shared->cancelled_requests++;

        } else {

            family->state = FAMILY_WAITING;
            result = -1;
        }
    }

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return result;
}


// Send a request with bounded retries
int ipc_send_request_safe(
    const IPCResources *ipc,
    const RegistrationRequest *request)
{
    if (!ipc || !ipc->shared || !request ||
        request->family_slot >=
            ipc->shared->family_capacity) {

        errno = EINVAL;
        return -1;
    }

    struct timespec start, now;

    int error_code = 0;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        error_code = errno;
        goto failed;
    }

    while (1) {

        if (sem_lock(ipc, SEM_STATE) != 0) {
            error_code = errno;
            goto failed;
        }

        Family *family =
            &ipc_get_families(ipc)[request->family_slot];

        int running = ipc->shared->running;

        int valid =
            family->ticket == request->ticket &&
            family->state == FAMILY_WAITING;

        if (sem_unlock(ipc, SEM_STATE) != 0)
            return -1;

        if (!running || !valid) {
            error_code = ECANCELED;
            goto failed;
        }

        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
            error_code = errno;
            goto failed;
        }

        double elapsed_ms =
            elapsed_seconds(start, now) * 1000.0;

        if (elapsed_ms >= ipc->message_send_timeout_ms) {
            error_code = ETIMEDOUT;
            goto failed;
        }

        if (ipc_send_request(
                ipc, request, IPC_NOWAIT) == 0)
            return 0;

        error_code = errno;

        if (error_code != EAGAIN &&
            error_code != EINTR)
            goto failed;

        message_retry_sleep(
            ipc->message_retry_delay_ms
        );
    }

failed:

    if (cancel_failed_request(ipc, request) != 0)
        return -1;

    errno = error_code;

    return -1;
}


// Receive requests without indefinite blocking
int ipc_receive_request_safe(
    const IPCResources *ipc,
    RegistrationRequest *request)
{
    if (!ipc || !ipc->shared || !request) {

        errno = EINVAL;
        return -1;
    }

    while (1) {

        int running = simulation_running(ipc);

        if (running < 0)
            return -1;

        if (!running) {

            errno = ECANCELED;
            return -1;
        }

        if (ipc_receive_request(
                ipc, request, IPC_NOWAIT) == 0)
            return 0;

        if (errno != ENOMSG && errno != EINTR)
            return -1;

        message_retry_sleep(
            ipc->message_retry_delay_ms
        );
    }
}

// Finalize remaining families after all workers have exited
int ipc_finalize_families(const IPCResources *ipc)
{
    if (!ipc || !ipc->shared)
        return -1;

    if (sem_lock(ipc, SEM_STATE) != 0)
        return -1;

    SharedState *shared = ipc->shared;
    Family *families = ipc_get_families(ipc);

    int result = 0;

    if (shared->running) {
        sem_unlock(ipc, SEM_STATE);
        return -1;
    }

    // Check for unfinished registrations before reconciliation
    for (size_t i = 0; i < shared->family_capacity; i++) {

        if (families[i].state == FAMILY_IN_SERVICE) {

            fprintf(stderr,
                    "Unfinished registration: ticket %llu\n",
                    (unsigned long long)families[i].ticket);

            result = -1;
        }
    }

    for (size_t i = 0; i < shared->family_capacity; i++) {

        Family *family = &families[i];

        FamilyState previous = family->state;

        if (previous == FAMILY_FREE ||
            previous == FAMILY_IN_SERVICE)
            continue;

        uint64_t ticket = family->ticket;

        if (previous == FAMILY_WAITING)
            family->state = FAMILY_REJECTED;

        if (release_family_locked(
                ipc, i, ticket) != 0) {

            family->state = previous;
            result = -1;
            continue;
        }

        if (previous == FAMILY_WAITING) {

            shared->waiting_families--;
            shared->cancelled_requests++;
        }
    }

    for (int i = 0; i < shared->num_counters; i++) {

        if (shared->counters[i].state != COUNTER_BUSY) {

            shared->counters[i].state = COUNTER_STOPPED;
            shared->counters[i].current_ticket = 0;
            shared->counters[i].pid = 0;
        }
    }

    if (sem_unlock(ipc, SEM_STATE) != 0)
        return -1;

    return result;
}
