#include "horse_loader.h"
#include "simulation.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include <limits.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define DEFAULT_DELAY_MS 1000

static int parse_unsigned(const char *text, unsigned *out)
{
    if (!text || text[0] < '0' || text[0] > '9') {
        return 0;
    }

    char *end;

    errno = 0;

    unsigned long value = strtoul(text, &end, 10);

    if (errno || *end != '\0' || value > UINT_MAX) {
        return 0;
    }

    *out = (unsigned)value;

    return 1;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    const char *filename =
        argc > 1 ? argv[1] : "horses.csv";

    unsigned seed = (unsigned)time(NULL);

    unsigned delay = DEFAULT_DELAY_MS;

    if (argc > 4 ||
        (argc > 2 && !parse_unsigned(argv[2], &seed)) ||
        (argc > 3 && !parse_unsigned(argv[3], &delay))) {

        fprintf(
            stderr,
            "Usage: race [horses.csv] [seed] [delay_ms]\n"
        );

        return EXIT_FAILURE;
    }

    int horse_count = 0;

    Horse *horses = horse_load_csv(
        filename,
        &horse_count
    );

    if (!horses) {
        return EXIT_FAILURE;
    }

    printf("Loaded horses: %d\n", horse_count);

    for (int i = 0; i < horse_count; ++i) {
        horse_print(&horses[i]);
    }

    int result = simulation_run(
        horses,
        horse_count,
        seed,
        delay
    );

    horse_free(horses);

    return result ? EXIT_SUCCESS : EXIT_FAILURE;
}