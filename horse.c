#include "horse.h"

#include <stddef.h>
#include <stdio.h>

#define INITIAL_FATIGUE 0
#define MAX_FATIGUE 100
#define FATIGUE_PER_TICK 4
#define REST_PER_TICK 6

void horse_init(Horse *horse,
                const char *name,
                int speed,
                const char *feature)
{
    if (horse == NULL) {
        return;
    }

    *horse = (Horse){0};

    snprintf(horse->name,
             sizeof horse->name,
             "%s",
             name != NULL ? name : "");

    snprintf(horse->feature,
             sizeof horse->feature,
             "%s",
             feature != NULL ? feature : "");

    horse->speed = speed;
    horse->fatigue = INITIAL_FATIGUE;

    horse->position = 0;
    horse->mountain_ticks = 0;
    horse->location_index = -1;

    horse->status = MOVING;
}

void horse_print(const Horse *horse)
{
    if (horse == NULL) {
        return;
    }

    printf("Name: %s\n", horse->name);
    printf("Speed: %d\n", horse->speed);
    printf("Feature: %s\n", horse->feature);
    printf("Fatigue: %d%%\n", horse->fatigue);
    printf("Position: %d\n", horse->position);
}

void horse_move(Horse *horse, int speed, int limit)
{
    if (horse->position >= limit || speed <= 0) {
        return;
    }

    int remaining = limit - horse->position;

    if (speed >= remaining) {
        horse->position = limit;
    } else {
        horse->position += speed;
    }

    horse->fatigue += FATIGUE_PER_TICK;

    if (horse->fatigue > MAX_FATIGUE) {
        horse->fatigue = MAX_FATIGUE;
    }
}

void horse_rest(Horse *horse)
{
    horse->fatigue -= REST_PER_TICK;

    if (horse->fatigue < 0) {
        horse->fatigue = 0;
    }
}