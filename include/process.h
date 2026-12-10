
#ifndef PROCESS_H
#define PROCESS_H

#include <sys/types.h>
#include <stddef.h>

#include "workers.h"

// Types of child processes
typedef enum {
    WORKER_GENERATOR,
    WORKER_COUNTER,
    WORKER_GRAPHICS
} WorkerType;

// Information about one child process
typedef struct {
    pid_t pid;
    WorkerType type;
    int counter_index;
} Worker;

// Dynamically allocated worker table
typedef struct {
    Worker *items;
    size_t count;
    size_t capacity;
} ProcessManager;

// Create all worker processes
int start_workers(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc,
    ProcessManager *manager
);

// Detect unexpected child termination
int monitor_workers(ProcessManager *manager);

// Stop and reap all remaining workers
int stop_workers(
    ProcessManager *manager,
    int grace_period_ms
);

// Release the local worker table
void free_workers(ProcessManager *manager);

#endif
