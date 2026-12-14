#include "horse.h"
#include "simulation.h"

#include <stdlib.h>
#include <stdio.h>
#include <time.h>

#define HORSE_COUNT 3

int main(void)
{
    Horse horses[HORSE_COUNT];

    horse_init(&horses[0], "Storm", 60,
               "Сильный рывок");

    horse_init(&horses[1], "Whisp", 80,
               "Быстрый старт");

    horse_init(&horses[2], "Thunder", 45,
               "Высокая выносливость");

    if (!simulation_run(horses, HORSE_COUNT,
                        (unsigned)time(NULL))) {
        fprintf(stderr, "Simulation failed\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}