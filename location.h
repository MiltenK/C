#ifndef LOCATION_H
#define LOCATION_H

#include "horse.h"

#include <stdbool.h>
#include <pthread.h>

typedef enum {
    MEADOW,
    FOOTHILL,
    MOUNTAIN,
    SWAMP,
    LOCATION_COUNT
} LocationType;

typedef enum {
    LOCATION_ERROR = -1,
    LOCATION_FULL = 0,
    LOCATION_OK = 1
} LocationResult;

typedef struct {
    const char *name;

    LocationType type;

    int length;

    int horse_count;
    int capacity;

    bool is_full;

    Horse **horses;

    pthread_mutex_t mutex;

} Location;

int location_init(Location *location,
                  const char *name,
                  LocationType type,
                  int length,
                  int capacity);

void location_destroy(Location *location);

int location_enter(Horse *horse, Location *location);

int location_leave(Horse *horse, Location *location);

#endif