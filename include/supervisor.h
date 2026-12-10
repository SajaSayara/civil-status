
#ifndef SUPERVISOR_H
#define SUPERVISOR_H

#include "config.h"
#include "common.h"
#include "ipc.h"

// Install supervisor signal handlers
int supervisor_install_signals(void);

// Check whether shutdown was requested
int supervisor_stop_requested(void);

// Evaluate simulation termination conditions
int supervisor_check_stop(
    const Config *config,
    const IPCResources *ipc
);

// Request simulation termination
int supervisor_request_stop(
    const IPCResources *ipc,
    StopReason reason
);

// Convert stop reason to readable text
const char *supervisor_stop_reason(
    StopReason reason
);

// Print final simulation statistics
void supervisor_print_summary(
    const IPCResources *ipc
);

#endif
