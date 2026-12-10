
#ifndef DATA_H
#define DATA_H

#include <stddef.h>
#include "config.h"

// Dynamically allocated list of names
typedef struct {
    char **items;
    size_t count;
} NameList;

// All input datasets
typedef struct {
    NameList first_names;
    NameList last_names;
    NameList hospitals;

    size_t male_count;
    size_t female_count;
} DataSet;

// Load all input files
int load_data(const Config *config, DataSet *data);

// Release all allocated data
void free_data(DataSet *data);

// Print dataset information
void print_data_summary(const DataSet *data);

#endif
