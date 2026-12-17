#ifndef VALIDATION_H
#define VALIDATION_H
#include "workers.h"
int days_in_month(int month, int year);
int validate_family(const Config *config, const DataSet *data,
                    const Family *family, const Baby *babies, size_t capacity);
#endif
