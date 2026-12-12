#ifndef STORAGE_H
#define STORAGE_H
#include "workers.h"
/* Reset output once at simulation startup. */
int storage_prepare(const char *path);
/* Append all siblings as one batch under SEM_FILE; no SEM_STATE held. */
int storage_append_family(const Config *config, const DataSet *data,
                          const IPCResources *ipc, const Family *family,
                          const Baby *babies, int counter_id);
#endif
