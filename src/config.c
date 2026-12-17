
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    TYPE_INT,
    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_ARRIVAL_MODE,
    TYPE_BIRTHS_MODE,
    TYPE_WEIGHTS,
    TYPE_CAPACITY_MODE
} FieldType;

typedef struct {
    const char *key;
    FieldType type;
    size_t offset;
} ConfigField;

#define FIELD(key, type, member) \
    {key, type, offsetof(Config, member)}

static const ConfigField fields[] = {

    FIELD("NUM_COUNTERS", TYPE_INT, num_counters),

    FIELD("SUPERVISOR_POLL_MS", TYPE_INT, supervisor_poll_ms),
    FIELD("SHUTDOWN_GRACE_MS", TYPE_INT, shutdown_grace_ms),
    FIELD("IPC_WAIT_TIMEOUT_MS", TYPE_INT, ipc_wait_timeout_ms),
    FIELD("MESSAGE_RETRY_DELAY_MS", TYPE_INT, message_retry_delay_ms),
    FIELD("MESSAGE_SEND_TIMEOUT_MS", TYPE_INT, message_send_timeout_ms),

    FIELD("CAPACITY_MODE", TYPE_CAPACITY_MODE, capacity_mode),
    FIELD("CAPACITY_SAFETY_FACTOR", TYPE_DOUBLE, capacity_safety_factor),
    FIELD("CAPACITY_EXTRA", TYPE_INT, capacity_extra),
    FIELD("FAMILY_CAPACITY", TYPE_INT, family_capacity),

    FIELD("ARRIVAL_MODE", TYPE_ARRIVAL_MODE, arrival_mode),
    FIELD("ARRIVAL_RATE", TYPE_DOUBLE, arrival_rate),
    FIELD("ARRIVAL_MIN", TYPE_DOUBLE, arrival_min),
    FIELD("ARRIVAL_MAX", TYPE_DOUBLE, arrival_max),

    FIELD("BIRTHS_MODE", TYPE_BIRTHS_MODE, births_mode),
    FIELD("BIRTHS_WEIGHTS", TYPE_WEIGHTS, births_weights),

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

    FIELD("GENERATE_INVALID_BIRTH_DATES", TYPE_INT, generate_invalid_birth_dates),
    FIELD("BIRTH_GAP_MIN_SEC", TYPE_INT, birth_gap_min_sec),
    FIELD("BIRTH_GAP_MAX_SEC", TYPE_INT, birth_gap_max_sec),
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


// Convert text to integer safely
static int parse_int(const char *text, int *result)
{
    char *end;

    errno = 0;

    long value = strtol(text, &end, 10);

    if (errno != 0 ||
        end == text ||
        *end != '\0' ||
        value < INT_MIN ||
        value > INT_MAX)
        return -1;

    *result = (int)value;

    return 0;
}


// Convert text to double safely
static int parse_double(const char *text, double *result)
{
    char *end;

    errno = 0;

    double value = strtod(text, &end);

    if (errno != 0 ||
        end == text ||
        *end != '\0' ||
        !isfinite(value))
        return -1;

    *result = value;

    return 0;
}


// Parse a dynamic list of probability weights
static int parse_weights(const char *text, Config *config)
{
    char *copy = strdup(text);

    if (copy == NULL)
        return -1;

    char *cursor = copy;
    char *token;

    double *weights = NULL;

    size_t count = 0;

    double sum = 0.0;

    while ((token = strsep(&cursor, ",")) != NULL) {

        token = trim(token);

        double value;

        if (parse_double(token, &value) != 0 ||
            value < 0.0 ||
            value > 100.0)
            goto error;

        if (count >= SIZE_MAX / sizeof(double) ||
            count >= INT_MAX)
            goto error;

        double *temp = realloc(
            weights,
            (count + 1) * sizeof(double)
        );

        if (temp == NULL)
            goto error;

        weights = temp;

        weights[count] = value;

        count++;

        sum += value;
    }

    if (count == 0 || fabs(sum - 100.0) > 1e-6)
        goto error;

    config->births_weights = weights;

    config->births_weights_count = count;

    free(copy);

    return 0;

error:

    free(weights);
    free(copy);

    return -1;
}


// Release dynamically allocated configuration memory
void free_config(Config *config)
{
    if (config == NULL)
        return;

    free(config->births_weights);

    free(config->first_names_file);
    free(config->last_names_file);
    free(config->hospitals_file);
    free(config->output_file);

    memset(config, 0, sizeof(*config));
}


// Assign a value to its corresponding configuration field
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

        case TYPE_ARRIVAL_MODE:

            if (strcmp(value, "poisson") == 0) {

                *(ArrivalMode *)target = ARRIVAL_POISSON;

                return 0;
            }

            if (strcmp(value, "uniform") == 0) {

                *(ArrivalMode *)target = ARRIVAL_UNIFORM;

                return 0;
            }

            return -1;

        case TYPE_BIRTHS_MODE:

            if (strcmp(value, "weighted") == 0) {

                *(BirthsMode *)target = BIRTHS_WEIGHTED;

                return 0;
            }

            if (strcmp(value, "range") == 0) {

                *(BirthsMode *)target = BIRTHS_RANGE;

                return 0;
            }

            return -1;

        case TYPE_CAPACITY_MODE:

            if (strcmp(value, "auto") == 0) {
                *(CapacityMode *)target = CAPACITY_AUTO;
                return 0;
            }

            if (strcmp(value, "fixed") == 0) {
                *(CapacityMode *)target = CAPACITY_FIXED;
                return 0;
            }

            return -1;

        case TYPE_WEIGHTS:

            return parse_weights(value, config);
    }

    return -1;
}


// Validate the configuration
int validate_config(const Config *c)
{
    if (c == NULL)
        return -1;

    if (c->num_counters <= 0) {

        fprintf(stderr, "Invalid number of counters.\n");

        return -1;
    }

    // Validate IPC timing parameters
    if (c->shutdown_grace_ms <= 0 ||
        c->supervisor_poll_ms <= 0 ||
        c->ipc_wait_timeout_ms <= 0 ||
        c->message_retry_delay_ms <= 0 ||
        c->message_send_timeout_ms <= 0 ||
        c->message_retry_delay_ms >
            c->message_send_timeout_ms) {

        fprintf(stderr, "Invalid IPC timing configuration.\n");
        return -1;
    }

    // Validate capacity configuration
    if (c->capacity_mode == CAPACITY_AUTO) {

        if (!isfinite(c->capacity_safety_factor) ||
            c->capacity_safety_factor < 0 ||
            c->capacity_extra < 0) {

            fprintf(stderr, "Invalid automatic capacity settings.\n");
            return -1;
        }

    } else if (c->capacity_mode == CAPACITY_FIXED) {

        if (c->family_capacity <= 0) {

            fprintf(stderr, "Invalid fixed family capacity.\n");
            return -1;
        }

    } else {
        return -1;
    }

    // Validate arrival generation mode
    if (c->arrival_mode == ARRIVAL_POISSON) {

        if (!isfinite(c->arrival_rate) ||
            c->arrival_rate <= 0) {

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

    // Validate baby count generation mode
    if (c->births_mode == BIRTHS_WEIGHTED) {

        if (c->births_weights == NULL ||
            c->births_weights_count == 0 ||
            c->births_weights_count > INT_MAX) {

            fprintf(stderr, "Missing or invalid birth weights.\n");

            return -1;
        }

        double sum = 0.0;

        for (size_t i = 0;
             i < c->births_weights_count;
             i++) {

            double weight = c->births_weights[i];

            if (!isfinite(weight) ||
                weight < 0.0 ||
                weight > 100.0) {

                fprintf(stderr, "Invalid birth weight.\n");

                return -1;
            }

            sum += weight;
        }

        if (fabs(sum - 100.0) > 1e-6) {

            fprintf(stderr,
                    "Birth weights must sum to 100.\n");

            return -1;
        }

    } else if (c->births_mode == BIRTHS_RANGE) {

        if (c->min_babies <= 0 ||
            c->max_babies < c->min_babies) {

            fprintf(stderr, "Invalid babies range.\n");

            return -1;
        }

    } else {

        fprintf(stderr, "Unknown births mode.\n");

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

    if (c->generate_invalid_birth_dates != 0 &&
        c->generate_invalid_birth_dates != 1) {
        fprintf(stderr, "Invalid birth date generation mode.\n");
        return -1;
    }

    if (c->birth_gap_min_sec < 0 ||
        c->birth_gap_max_sec < c->birth_gap_min_sec) {
        fprintf(stderr, "Invalid birth gap range.\n");
        return -1;
    }

    if (c->min_birth_year < 2026 ||
        c->max_birth_year > 2030 ||
        c->max_birth_year < c->min_birth_year) {

        fprintf(stderr, "Invalid birth year range.\n");

        return -1;
    }

    size_t max_birth_count_for_gap = 0;

    if (c->births_mode == BIRTHS_WEIGHTED) {
        for (size_t i = 0; i < c->births_weights_count; ++i) {
            if (c->births_weights[i] > 0)
                max_birth_count_for_gap = i + 1;
        }
    } else {
        max_birth_count_for_gap = c->max_babies;
    }

    long long available_days = 0;

    for (int y = c->min_birth_year; y <= c->max_birth_year; ++y) {
        int leap = (y % 4 == 0 &&
                   (y % 100 != 0 || y % 400 == 0));

        available_days += leap ? 366 : 365;
    }

    long long available_seconds = available_days * 86400LL;

    long long maximum_birth_span =
        (long long)(max_birth_count_for_gap - 1) *
        c->birth_gap_max_sec;

    if (maximum_birth_span >= available_seconds) {
        fprintf(stderr, "Birth gaps exceed the configured year range.\n");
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


// Determine whether a configuration key is required
static int is_required(const Config *config, const char *key)
{
    if (config->capacity_mode == CAPACITY_AUTO &&
        strcmp(key, "FAMILY_CAPACITY") == 0)
        return 0;

    if (config->capacity_mode == CAPACITY_FIXED &&
        (strcmp(key, "CAPACITY_SAFETY_FACTOR") == 0 ||
         strcmp(key, "CAPACITY_EXTRA") == 0))
        return 0;

    if (config->arrival_mode == ARRIVAL_POISSON &&
        (strcmp(key, "ARRIVAL_MIN") == 0 ||
         strcmp(key, "ARRIVAL_MAX") == 0))
        return 0;

    if (config->arrival_mode == ARRIVAL_UNIFORM &&
        strcmp(key, "ARRIVAL_RATE") == 0)
        return 0;

    if (config->births_mode == BIRTHS_WEIGHTED &&
        (strcmp(key, "MIN_BABIES") == 0 ||
         strcmp(key, "MAX_BABIES") == 0))
        return 0;

    if (config->births_mode == BIRTHS_RANGE &&
        strcmp(key, "BIRTHS_WEIGHTS") == 0)
        return 0;

    return 1;
}


// Load configuration from an external file
int load_config(const char *filename, Config *config)
{
    if (filename == NULL || config == NULL)
        return -1;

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

    // Check missing required configuration fields
    for (size_t i = 0; i < FIELD_COUNT; i++) {

        if (strcmp(fields[i].key, "GENERATE_INVALID_BIRTH_DATES") != 0 &&
            strcmp(fields[i].key, "BIRTH_GAP_MIN_SEC") != 0 &&
            strcmp(fields[i].key, "BIRTH_GAP_MAX_SEC") != 0 &&
            is_required(config, fields[i].key) &&
            !seen[i]) {

            fprintf(stderr,
                    "Missing configuration key: %s\n",
                    fields[i].key);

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


// Print the loaded configuration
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

            case TYPE_ARRIVAL_MODE:

                printf("%s",
                       config->arrival_mode ==
                       ARRIVAL_POISSON ?
                       "poisson" : "uniform");

                break;

            case TYPE_BIRTHS_MODE:

                printf("%s",
                       config->births_mode ==
                       BIRTHS_WEIGHTED ?
                       "weighted" : "range");

                break;

            case TYPE_CAPACITY_MODE:

                printf("%s",
                       config->capacity_mode == CAPACITY_AUTO ?
                       "auto" : "fixed");

                break;

            case TYPE_WEIGHTS:

                if (config->births_weights_count == 0)
                    printf("Not configured");

                for (size_t j = 0;
                     j < config->births_weights_count;
                     j++) {

                    if (j > 0)
                        printf(", ");

                    printf("%.4g",
                           config->births_weights[j]);
                }

                break;
        }

        if (!is_required(config, fields[i].key))
            printf(" (inactive)");

        printf("\n");
    }

    if (config->births_mode == BIRTHS_WEIGHTED) {

        double expected = 0.0;

        for (size_t i = 0;
             i < config->births_weights_count;
             i++) {

            expected += (i + 1) *
                        config->births_weights[i] / 100.0;
        }

        printf("\nBirth distribution entries : %zu\n",
               config->births_weights_count);

        printf("Expected babies per family : %.3f\n",
               expected);

    } else {

        double expected =
            ((double)config->min_babies +
             config->max_babies) / 2.0;

        printf("\nExpected babies per family : %.3f\n",
               expected);
    }

    printf("====================================\n");
}
