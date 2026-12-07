
#include <stdio.h>
#include <stdlib.h>

#include "config.h"

int main(int argc, char *argv[])
{
    if (argc != 2) {

        fprintf(stderr,
                "Usage: %s <config_file>\n",
                argv[0]);

        return EXIT_FAILURE;
    }

    Config config;

    if (load_config(argv[1], &config) != 0) {

        fprintf(stderr, "Failed to load configuration.\n");

        return EXIT_FAILURE;
    }

    print_config(&config);

    printf("\nConfiguration loaded successfully.\n");

    free_config(&config);

    return EXIT_SUCCESS;
}
