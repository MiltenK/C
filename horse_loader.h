#ifndef HORSE_LOADER_H
#define HORSE_LOADER_H

#include "horse.h"

Horse *horse_load_csv(
    const char *filename,
    int *count
);

void horse_free(Horse *horses);

#endif