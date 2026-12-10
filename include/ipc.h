
#ifndef IPC_H
#define IPC_H

#include "common.h"
#include "config.h"

// Semaphore identifiers
typedef enum {
    SEM_STATE,
    SEM_FILE,
    SEM_FREE_SLOTS,
    SEM_COUNT
} SemaphoreIndex;

// IPC resource information
typedef struct {

    int shm_id;
    int msg_id;
    int sem_id;

    size_t shm_size;
    int wait_timeout_ms;
    int message_retry_delay_ms;
    int message_send_timeout_ms;

    SharedState *shared;

} IPCResources;

int calculate_family_capacity(const Config *config, size_t *capacity);

// Initialize all IPC resources
int ipc_init(const Config *config,
             size_t family_capacity,
             IPCResources *ipc);

// Remove all IPC resources
void ipc_cleanup(IPCResources *ipc);

// Detach shared memory in a child process
void ipc_detach(IPCResources *ipc);

// Semaphore operations
int sem_lock(const IPCResources *ipc,
             SemaphoreIndex index);

int sem_unlock(const IPCResources *ipc,
               SemaphoreIndex index);

// Access shared memory arrays
Family *ipc_get_families(const IPCResources *ipc);

Baby *ipc_get_babies(const IPCResources *ipc,
                    size_t family_slot);

// Message queue operations
int ipc_send_request(const IPCResources *ipc,
                     const RegistrationRequest *request,
                     int flags);

int ipc_receive_request(const IPCResources *ipc,
                        RegistrationRequest *request,
                        int flags);


// Family slot management

int ipc_reserve_family(
    const IPCResources *ipc,
    size_t *slot,
    uint64_t *ticket
);

int ipc_publish_family(
    const IPCResources *ipc,
    size_t slot,
    uint64_t ticket
);

int ipc_claim_family(
    const IPCResources *ipc,
    const RegistrationRequest *request,
    int counter_index,
    int max_waiting_time
);

int ipc_release_family(
    const IPCResources *ipc,
    size_t slot,
    uint64_t ticket
);

int ipc_check_invariants(const IPCResources *ipc);
int ipc_expire_waiting_families(const IPCResources *ipc, int max_waiting_time);

// Shutdown-aware message operations
int ipc_send_request_safe(
    const IPCResources *ipc,
    const RegistrationRequest *request
);

int ipc_receive_request_safe(
    const IPCResources *ipc,
    RegistrationRequest *request
);

int ipc_finalize_families(const IPCResources *ipc);
#endif
