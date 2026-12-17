
#ifndef CONFIG_H
#define CONFIG_H

#include <stddef.h>

// Supported arrival generation modes
typedef enum {
    ARRIVAL_POISSON,
    ARRIVAL_UNIFORM
} ArrivalMode;

// Supported baby count generation modes
typedef enum {
    BIRTHS_WEIGHTED,
    BIRTHS_RANGE
} BirthsMode;

// Family capacity modes
typedef enum {
    CAPACITY_AUTO,
    CAPACITY_FIXED
} CapacityMode;

// Simulation configuration
typedef struct {

    // Registration counters
    int num_counters;

    // Supervisor and IPC timing
    int supervisor_poll_ms;
    int shutdown_grace_ms;
    int ipc_wait_timeout_ms;
    int message_retry_delay_ms;
    int message_send_timeout_ms;

    // Family capacity configuration
    CapacityMode capacity_mode;
    double capacity_safety_factor;
    int capacity_extra;
    int family_capacity;

    // Arrival generation
    ArrivalMode arrival_mode;
    double arrival_rate;
    double arrival_min;
    double arrival_max;

    // Baby count generation
    BirthsMode births_mode;

    // Dynamic probability distribution
    double *births_weights;
    size_t births_weights_count;

    // Alternative range mode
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
    int generate_invalid_birth_dates;
    int birth_gap_min_sec;
    int birth_gap_max_sec;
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
