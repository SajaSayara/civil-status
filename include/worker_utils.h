#ifndef WORKER_UTILS_H
#define WORKER_UTILS_H
#include "ipc.h"
void worker_seed_random(void);
double random_unit(void);
int random_between(int low, int high);
size_t random_index(size_t count);
int worker_running(const IPCResources *ipc);
/* 1: elapsed, 0: shutdown, -1: error. Never holds a lock while sleeping. */
int worker_delay(const IPCResources *ipc, double seconds);
#endif
