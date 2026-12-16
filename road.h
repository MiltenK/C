#ifndef ROAD_H
#define ROAD_H

#include "horse.h"

#include <pthread.h>

#define ROAD_SECTION_COUNT 5

#define ROAD_SECTION_LENGTH 100

#define ROAD_LENGTH \
    (ROAD_SECTION_COUNT * ROAD_SECTION_LENGTH)

#define ROAD_DAMAGE_PER_STEP 5

#define ROAD_MAX_DAMAGE 50

/*
 * Один участок проселочной дороги.
 */

typedef struct {

    int damage;

    unsigned long passes;

    pthread_mutex_t mutex;

} RoadSection;

/*
 * Массив участков.
 */

typedef struct {

    RoadSection sections[ROAD_SECTION_COUNT];

} CountryRoad;

/*
 * Результат выполнения шага.
 */

typedef struct {

    int section_index;

    int damage_before;

    int damage_after;

    int applied_damage;

    int effective_speed;

    int distance;

} RoadStepResult;

int road_init(
    CountryRoad *road
);

void road_destroy(
    CountryRoad *road
);

RoadStepResult road_move(
    CountryRoad *road,
    Horse *horse,
    int stamina_cost
);

void road_print(
    CountryRoad *road
);

#endif