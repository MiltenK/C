#include "location.h"

#include <stdlib.h>

int location_init(Location *location,
                  const char *name,
                  LocationType type,
                  int length,
                  int capacity)
{
    if (location == NULL ||
        capacity < 1 ||
        length < 1) {
        return 0;
    }

    *location = (Location){0};

    location->name = name;
    location->type = type;
    location->length = length;

    location->horse_count = 0;
    location->capacity = capacity;
    location->is_full = false;

    location->horses = calloc(
        (size_t)capacity,
        sizeof *location->horses
    );

    if (location->horses == NULL) {
        return 0;
    }

    if (pthread_mutex_init(&location->mutex, NULL) != 0) {
        free(location->horses);
        location->horses = NULL;
        return 0;
    }

    return 1;
}

void location_destroy(Location *location)
{
    pthread_mutex_destroy(&location->mutex);

    free(location->horses);

    location->horses = NULL;
    location->horse_count = 0;
    location->is_full = false;
}

/*
 * Лошадь пытается зайти в локацию.
 *
 *  1 — успешно.
 *  0 — локация заполнена.
 * -1 — ошибка.
 */
int location_enter(Horse *horse, Location *location)
{
    if (horse == NULL || location == NULL) {
        return LOCATION_ERROR;
    }

    pthread_mutex_lock(&location->mutex);

    /* Проверяем, нет ли уже этой лошади внутри. */

    for (int i = 0; i < location->horse_count; ++i) {
        if (location->horses[i] == horse) {

            pthread_mutex_unlock(&location->mutex);

            return LOCATION_ERROR;
        }
    }

    /* Проверяем вместимость локации. */

    if (location->is_full) {

        pthread_mutex_unlock(&location->mutex);

        return LOCATION_FULL;
    }

    /* Добавляем лошадь в список. */

    location->horses[location->horse_count] = horse;

    ++location->horse_count;

    /* Обновляем флаг заполненности. */

    if (location->horse_count >= location->capacity) {
        location->is_full = true;
    }

    pthread_mutex_unlock(&location->mutex);

    return LOCATION_OK;
}

/*
 * Лошадь покидает локацию.
 *
 *  1 — успешно.
 * -1 — лошадь не найдена или ошибка.
 */
int location_leave(Horse *horse, Location *location)
{
    if (horse == NULL || location == NULL) {
        return LOCATION_ERROR;
    }

    pthread_mutex_lock(&location->mutex);

    for (int i = 0; i < location->horse_count; ++i) {

        if (location->horses[i] == horse) {

            /* Сдвигаем оставшиеся элементы списка. */

            for (int j = i + 1;
                 j < location->horse_count;
                 ++j) {

                location->horses[j - 1] =
                    location->horses[j];
            }

            --location->horse_count;

            location->horses[location->horse_count] = NULL;

            location->is_full = false;

            pthread_mutex_unlock(&location->mutex);

            return LOCATION_OK;
        }
    }

    pthread_mutex_unlock(&location->mutex);

    return LOCATION_ERROR;
}