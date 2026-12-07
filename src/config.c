
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>

typedef enum {
    TYPE_INT,
    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_MODE
} FieldType;

typedef struct {
    const char *key;
    FieldType type;
    size_t offset;
} ConfigField;

// Configuration field definitions
#define FIELD(key, type, member) \
    {key, type, offsetof(Config, member)}

static const ConfigField fields[] = {

    FIELD("NUM_COUNTERS", TYPE_INT, num_counters),

    FIELD("ARRIVAL_MODE", TYPE_MODE, arrival_mode),
    FIELD("ARRIVAL_RATE", TYPE_DOUBLE, arrival_rate),
    FIELD("ARRIVAL_MIN", TYPE_DOUBLE, arrival_min),
    FIELD("ARRIVAL_MAX", TYPE_DOUBLE, arrival_max),

    FIELD("MIN_BABIES", TYPE_INT, min_babies),
    FIELD("MAX_BABIES", TYPE_INT, max_babies),

    FIELD("MAX_WAITING_TIME", TYPE_INT, max_waiting_time),

    FIELD("SERVICE_MIN", TYPE_INT, service_min),
    FIELD("SERVICE_MAX", TYPE_INT, service_max),

    FIELD("REST_MIN", TYPE_INT, rest_min),
    FIELD("REST_MAX", TYPE_INT, rest_max),

    FIELD("MAX_SIMULATION_TIME", TYPE_INT, max_simulation_time),
    FIELD("MAX_REGISTERED_BABIES", TYPE_INT, max_registered_babies),
    FIELD("MAX_UNHAPPY_FAMILIES", TYPE_INT, max_unhappy_families),
    FIELD("MAX_BABIES_PER_COUNTER", TYPE_INT, max_babies_per_counter),

    FIELD("MIN_BIRTH_YEAR", TYPE_INT, min_birth_year),
    FIELD("MAX_BIRTH_YEAR", TYPE_INT, max_birth_year),

    FIELD("FIRST_NAMES_FILE", TYPE_STRING, first_names_file),
    FIELD("LAST_NAMES_FILE", TYPE_STRING, last_names_file),
    FIELD("HOSPITALS_FILE", TYPE_STRING, hospitals_file),
    FIELD("OUTPUT_FILE", TYPE_STRING, output_file)
};

#define FIELD_COUNT (sizeof(fields) / sizeof(fields[0]))


// Remove leading and trailing whitespace
static char *trim(char *str)
{
    while (isspace((unsigned char)*str))
        str++;

    if (*str == '\0')
        return str;

    char *end = str + strlen(str) - 1;

    while (end > str && isspace((unsigned char)*end))
        end--;

    *(end + 1) = '\0';

    return str;
}


// Convert text into an integer safely
static int parse_int(const char *text, int *result)
{
    char *end;

    errno = 0;
    long value = strtol(text, &end, 10);

    if (errno != 0 || end == text || *end != '\0' ||
        value < INT_MIN || value > INT_MAX)
        return -1;

    *result = (int)value;

    return 0;
}


// Convert text into a double safely
static int parse_double(const char *text, double *result)
{
    char *end;

    errno = 0;
    double value = strtod(text, &end);

    if (errno != 0 || end == text ||
        *end != '\0' || !isfinite(value))
        return -1;

    *result = value;

    return 0;
}


// Release dynamically allocated configuration strings
void free_config(Config *config)
{
    if (config == NULL)
        return;

    free(config->first_names_file);
    free(config->last_names_file);
    free(config->hospitals_file);
    free(config->output_file);

    memset(config, 0, sizeof(*config));
}


// Assign a configuration value to its matching field
static int assign_value(Config *config,
                        const ConfigField *field,
                        const char *value)
{
    void *target = (char *)config + field->offset;

    switch (field->type) {

        case TYPE_INT:
            return parse_int(value, (int *)target);

        case TYPE_DOUBLE:
            return parse_double(value, (double *)target);

        case TYPE_STRING:
            if (*value == '\0')
                return -1;

            *(char **)target = strdup(value);

            return (*(char **)target != NULL) ? 0 : -1;

        case TYPE_MODE:
            if (strcmp(value, "poisson") == 0) {
                *(ArrivalMode *)target = ARRIVAL_POISSON;
                return 0;
            }

            if (strcmp(value, "uniform") == 0) {
                *(ArrivalMode *)target = ARRIVAL_UNIFORM;
                return 0;
            }

            return -1;
    }

    return -1;
}


// Validate the configuration values
int validate_config(const Config *c)
{
    if (c == NULL)
        return -1;

    if (c->num_counters <= 0) {
        fprintf(stderr, "Invalid number of counters.\n");
        return -1;
    }

    if (c->arrival_mode == ARRIVAL_POISSON) {

        if (!isfinite(c->arrival_rate) || c->arrival_rate <= 0) {
            fprintf(stderr, "Invalid Poisson arrival rate.\n");
            return -1;
        }

    } else if (c->arrival_mode == ARRIVAL_UNIFORM) {

        if (!isfinite(c->arrival_min) ||
            !isfinite(c->arrival_max) ||
            c->arrival_min <= 0 ||
            c->arrival_max < c->arrival_min) {

            fprintf(stderr, "Invalid uniform arrival range.\n");
            return -1;
        }

    } else {
        fprintf(stderr, "Unknown arrival mode.\n");
        return -1;
    }

    if (c->min_babies <= 0 ||
        c->max_babies < c->min_babies) {

        fprintf(stderr, "Invalid babies range.\n");
        return -1;
    }

    if (c->max_waiting_time <= 0) {
        fprintf(stderr, "Invalid maximum waiting time.\n");
        return -1;
    }

    if (c->service_min <= 0 ||
        c->service_max < c->service_min) {

        fprintf(stderr, "Invalid service time range.\n");
        return -1;
    }

    if (c->rest_min < 0 ||
        c->rest_max < c->rest_min) {

        fprintf(stderr, "Invalid rest time range.\n");
        return -1;
    }

    if (c->max_simulation_time <= 0 ||
        c->max_registered_babies <= 0 ||
        c->max_unhappy_families < 0 ||
        c->max_babies_per_counter <= 0) {

        fprintf(stderr, "Invalid termination thresholds.\n");
        return -1;
    }

    if (c->min_birth_year < 2026 ||
        c->max_birth_year > 2030 ||
        c->max_birth_year < c->min_birth_year) {

        fprintf(stderr, "Invalid birth year range.\n");
        return -1;
    }

    if (!c->first_names_file ||
        !c->last_names_file ||
        !c->hospitals_file ||
        !c->output_file) {

        fprintf(stderr, "Missing file paths.\n");
        return -1;
    }

    return 0;
}


// Load configuration from an external text file
int load_config(const char *filename, Config *config)
{
    memset(config, 0, sizeof(*config));

    FILE *file = fopen(filename, "r");

    if (file == NULL) {
        perror("Cannot open configuration file");
        return -1;
    }

    char *line = NULL;
    size_t capacity = 0;
    int line_number = 0;

    int seen[FIELD_COUNT] = {0};

    while (getline(&line, &capacity, file) != -1) {

        line_number++;

        // Remove comments
        char *comment = strchr(line, '#');

        if (comment != NULL)
            *comment = '\0';

        char *entry = trim(line);

        // Skip empty lines
        if (*entry == '\0')
            continue;

        char *separator = strchr(entry, '=');

        if (separator == NULL) {
            fprintf(stderr,
                    "Invalid format at line %d.\n",
                    line_number);

            goto error;
        }

        *separator = '\0';

        char *key = trim(entry);
        char *value = trim(separator + 1);

        size_t i;

        // Find the matching configuration field
        for (i = 0; i < FIELD_COUNT; i++) {

            if (strcmp(key, fields[i].key) == 0)
                break;
        }

        if (i == FIELD_COUNT) {
            fprintf(stderr,
                    "Unknown configuration key: %s\n",
                    key);

            goto error;
        }

        if (seen[i]) {
            fprintf(stderr,
                    "Duplicate configuration key: %s\n",
                    key);

            goto error;
        }

        if (assign_value(config, &fields[i], value) != 0) {
            fprintf(stderr,
                    "Invalid value for %s at line %d.\n",
                    key, line_number);

            goto error;
        }

        seen[i] = 1;
    }

    if (ferror(file)) {
        perror("Configuration read error");
        goto error;
    }

    // Check for missing required fields
    for (size_t i = 0; i < FIELD_COUNT; i++) {

        const char *key = fields[i].key;

        // Unused arrival parameters are optional
        if (config->arrival_mode == ARRIVAL_POISSON &&
            (strcmp(key, "ARRIVAL_MIN") == 0 ||
             strcmp(key, "ARRIVAL_MAX") == 0))
            continue;

        if (config->arrival_mode == ARRIVAL_UNIFORM &&
            strcmp(key, "ARRIVAL_RATE") == 0)
            continue;

        if (!seen[i]) {
            fprintf(stderr,
                    "Missing configuration key: %s\n",
                    key);

            goto error;
        }
    }

    if (validate_config(config) != 0)
        goto error;

    free(line);
    fclose(file);

    return 0;

error:
    free(line);
    fclose(file);
    free_config(config);

    return -1;
}


// Display the loaded configuration
void print_config(const Config *config)
{
    printf("\n====================================\n");
    printf(" Civil Status Department Simulation\n");
    printf("====================================\n");

    for (size_t i = 0; i < FIELD_COUNT; i++) {

        const void *value =
            (const char *)config + fields[i].offset;

        printf("%-28s : ", fields[i].key);

        switch (fields[i].type) {

            case TYPE_INT:
                printf("%d", *(const int *)value);
                break;

            case TYPE_DOUBLE:
                printf("%.2f", *(const double *)value);
                break;

            case TYPE_STRING:
                printf("%s", *(char *const *)value);
                break;

            case TYPE_MODE:
                printf("%s",
                       *(const ArrivalMode *)value ==
                       ARRIVAL_POISSON ?
                       "poisson" : "uniform");
                break;
        }

        printf("\n");
    }

    printf("====================================\n");
}
