
#ifndef CONFIG_H
#define CONFIG_H

// Supported arrival generation modes
typedef enum {
    ARRIVAL_POISSON,
    ARRIVAL_UNIFORM
} ArrivalMode;

// Simulation configuration
typedef struct {

    // Registration counters
    int num_counters;

    // Arrival generation
    ArrivalMode arrival_mode;
    double arrival_rate;
    double arrival_min;
    double arrival_max;

    // Babies per family
    int min_babies;
    int max_babies;

    // Waiting time
    int max_waiting_time;

    // Service duration per baby
    int service_min;
    int service_max;

    // Employee rest duration
    int rest_min;
    int rest_max;

    // Termination conditions
    int max_simulation_time;
    int max_registered_babies;
    int max_unhappy_families;
    int max_babies_per_counter;

    // Birth year range
    int min_birth_year;
    int max_birth_year;

    // Input and output file paths
    char *first_names_file;
    char *last_names_file;
    char *hospitals_file;
    char *output_file;

} Config;

// Configuration functions
int load_config(const char *filename, Config *config);

int validate_config(const Config *config);

void print_config(const Config *config);

void free_config(Config *config);

#endif
