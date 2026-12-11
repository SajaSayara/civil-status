#ifndef GENERATOR_H
#define GENERATOR_H
#include "workers.h"
double generate_arrival_delay(const Config *config);
int generate_baby_count(const Config *config);
void generate_family_data(const Config *config, const DataSet *data,
                          Family *family, Baby *babies, int count);
#endif
