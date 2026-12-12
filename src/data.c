
#include "data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

// Remove leading and trailing whitespace
static char *trim_name(char *text)
{
    while (isspace((unsigned char)*text))
        text++;

    size_t len = strlen(text);

    while (len > 0 &&
           isspace((unsigned char)text[len - 1])) {

        text[--len] = '\0';
    }

    return text;
}

// Free a dynamically allocated name list
static void free_list(NameList *list)
{
    for (size_t i = 0; i < list->count; i++)
        free(list->items[i]);

    free(list->items);

    list->items = NULL;
    list->count = 0;
}

// Load one input file
static int load_list(const char *filename,
                     NameList *list)
{
    FILE *file = fopen(filename, "r");

    if (!file) {
        perror(filename);
        return -1;
    }

    char *line = NULL;
    size_t capacity = 0;

    while (getline(&line, &capacity, file) != -1) {

        char *name = trim_name(line);

        // Reject empty names
        if (*name == '\0') {
            fprintf(stderr,
                    "Empty entry in %s\n", filename);
            goto error;
        }

        // Prevent allocation overflow
        if (list->count >= SIZE_MAX / sizeof(char *))
            goto error;

        char **temp = realloc(
            list->items,
            (list->count + 1) * sizeof(char *)
        );

        if (!temp)
            goto error;

        list->items = temp;

        char *copy = strdup(name);

        if (!copy)
            goto error;

        list->items[list->count++] = copy;
    }

    if (ferror(file) || list->count == 0)
        goto error;

    free(line);
    fclose(file);

    return 0;

error:

    free(line);
    fclose(file);
    free_list(list);

    return -1;
}

// Release all datasets
void free_data(DataSet *data)
{
    if (!data)
        return;

    free_list(&data->first_names);
    free_list(&data->last_names);
    free_list(&data->hospitals);

    memset(data, 0, sizeof(*data));
}

// Load all datasets
int load_data(const Config *config, DataSet *data)
{
    if (!config || !data)
        return -1;

    memset(data, 0, sizeof(*data));

    if (load_list(config->first_names_file,
                  &data->first_names) != 0)
        goto error;

    if (load_list(config->last_names_file,
                  &data->last_names) != 0)
        goto error;

    if (load_list(config->hospitals_file,
                  &data->hospitals) != 0)
        goto error;

    // Validate the instructor-provided datasets
    if (data->first_names.count < 200 ||
        data->first_names.count % 2 != 0 ||
        data->last_names.count < 100 ||
        data->hospitals.count < 20) {

        fprintf(stderr,
                "Expected at least 200 first names (equal gender halves), 100 last names and 20 hospitals.\n");

        goto error;
    }

    // First half: boys, second half: girls
    data->male_count =
        data->first_names.count / 2;

    data->female_count =
        data->first_names.count - data->male_count;

    return 0;

error:

    free_data(data);

    return -1;
}

// Print dataset information
void print_data_summary(const DataSet *data)
{
    printf("\n=== Dataset Summary ===\n");

    printf("First names : %zu\n",
           data->first_names.count);

    printf("Male names  : %zu\n",
           data->male_count);

    printf("Female names: %zu\n",
           data->female_count);

    printf("Last names  : %zu\n",
           data->last_names.count);

    printf("Hospitals   : %zu\n",
           data->hospitals.count);
}
