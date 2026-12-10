#include "horse.h"

#include <stddef.h>
#include <stdio.h>

#define INITIAL_FATIGUE 100

void horse_init(Horse *horse, const char *name, int speed,
                const char *feature)
{
    if (horse == NULL) {
        return;
    }

    (void)snprintf(horse->name, sizeof horse->name, "%s",
                   name != NULL ? name : "");

    (void)snprintf(horse->feature, sizeof horse->feature, "%s",
                   feature != NULL ? feature : "");

    horse->speed = speed;
    horse->fatigue = INITIAL_FATIGUE;
    horse->staging_position = 0;
    horse->race_position = 0;
}

void horse_print(const Horse *horse)
{
    if (horse == NULL) {
        return;
    }

    printf("Name: %s\n", horse->name);
    printf("Speed: %d\n", horse->speed);
    printf("Feature: %s\n", horse->feature);
    printf("Fatigue: %d\n", horse->fatigue);
}