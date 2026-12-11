/* Temporary headless worker. Member 4 replaces this via GRAPHICS_SRC. */
#include "workers.h"
#include "worker_utils.h"
int run_graphics(const Config *config, const DataSet *data, IPCResources *ipc)
{
    (void)config; (void)data;
    int status;
    do { status = worker_delay(ipc, 0.1); } while (status > 0);
    return status;
}
