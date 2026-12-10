
#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "data.h"

int main(int argc, char *argv[])
{
    if (argc != 2)
        return EXIT_FAILURE;

    Config config;
    DataSet data;

    if (load_config(argv[1], &config) != 0)
        return EXIT_FAILURE;

    if (load_data(&config, &data) != 0) {
        free_config(&config);
        return EXIT_FAILURE;
    }

    print_data_summary(&data);

    printf("\n=== Data Content Verification ===\n");

    printf("First male name: %s\n",
           data.first_names.items[0]);

    printf("Last male name: %s\n",
           data.first_names.items[data.male_count - 1]);

    printf("First female name: %s\n",
           data.first_names.items[data.male_count]);

    printf("Last female name: %s\n",
           data.first_names.items[
               data.first_names.count - 1]);

    printf("First family name: %s\n",
           data.last_names.items[0]);

    printf("First hospital: %s\n",
           data.hospitals.items[0]);

    free_data(&data);
    free_config(&config);

    printf("\nData loader test: PASSED\n");

    return EXIT_SUCCESS;
}
