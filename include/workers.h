
#ifndef WORKERS_H
#define WORKERS_H

#include "config.h"
#include "ipc.h"
#include "data.h"

// Arrival generator interface
int run_generator(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc
);

// Registration counter interface
int run_counter(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc,
    int counter_index
);

// Graphics process interface
int run_graphics(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc
);

#endif
