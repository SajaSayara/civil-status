#ifndef REGISTRATION_H
#define REGISTRATION_H
#include "workers.h"
/* Caller owns an atomically claimed family. 0: handled, -1: fatal error. */
int register_family(const Config *config, const DataSet *data,
                    IPCResources *ipc, const RegistrationRequest *request,
                    int counter_index);
#endif
