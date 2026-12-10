
#ifndef COMMON_H
#define COMMON_H

#include <sys/types.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>

// Counter states
typedef enum {
    COUNTER_IDLE,
    COUNTER_BUSY,
    COUNTER_RESTING,
    COUNTER_STOPPED
} CounterState;

// Family states
typedef enum {
    FAMILY_FREE,
    FAMILY_RESERVED,
    FAMILY_WAITING,
    FAMILY_IN_SERVICE,
    FAMILY_REGISTERED,
    FAMILY_UNHAPPY,
    FAMILY_REJECTED
} FamilyState;

// Simulation termination reasons
typedef enum {
    STOP_NONE,
    STOP_TIME_LIMIT,
    STOP_REGISTERED_LIMIT,
    STOP_UNHAPPY_LIMIT,
    STOP_COUNTER_LIMIT,
    STOP_EXTERNAL,
    STOP_ERROR
} StopReason;

// Date of birth
typedef struct {
    int day;
    int month;
    int year;
} BirthDate;

// Time of birth
typedef struct {
    int hour;
    int minute;
    int second;
} BirthTime;

// Individual baby information
typedef struct {

    uint64_t registration_id;

    size_t first_name_index;

    char gender;

    BirthDate birth_date;
    BirthTime birth_time;

} Baby;

// Shared family information
typedef struct {

    uint64_t ticket;

    FamilyState state;

    int num_babies;

    uint32_t father_id;
    uint32_t mother_id;

    size_t last_name_index;
    size_t hospital_index;

    struct timespec arrival_time;
    struct timespec service_start;

    int assigned_counter;

    // Offset of the babies array in shared memory
    size_t babies_offset;

} Family;

// Individual counter information
typedef struct {

    int counter_id;
    pid_t pid;

    CounterState state;

    uint64_t current_ticket;
    uint64_t registered_babies;
    uint64_t served_families;

} Counter;

// Shared simulation statistics
typedef struct {

    int running;
    int num_counters;

    StopReason stop_reason;

    struct timespec start_time;

    uint64_t next_ticket;
    uint64_t next_registration_id;

    uint64_t total_arrived_families;
    uint64_t capacity_stalls;
    uint64_t failed_requests;
    uint64_t cancelled_requests;
    uint64_t waiting_families;

    uint64_t registered_babies;

    uint64_t happy_families;
    uint64_t unhappy_families;
    uint64_t rejected_families;

    // Dynamic shared memory layout
    size_t family_capacity;
    size_t max_babies_per_family;

    size_t families_offset;
    size_t babies_offset;

    Counter counters[];

} SharedState;

// Message queue request
typedef struct {

    long mtype;

    uint64_t ticket;

    size_t family_slot;

} RegistrationRequest;

#endif
