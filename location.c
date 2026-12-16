#include "location.h"

#include <stdlib.h>

/*
 * Инициализация локации.
 */

int location_init(
    Location *location,
    const char *name,
    LocationType type,
    int length,
    int capacity)
{
    if (!location ||
        length < 1 ||
        capacity < 1) {

        return 0;
    }

    *location = (Location){

        .name = name,

        .type = type,

        .length = length,

        .capacity = capacity
    };

    /*
     * Выделяем память под список лошадей.
     */

    location->horses = calloc(

        (size_t)capacity,

        sizeof *location->horses
    );

    if (!location->horses) {

        return 0;
    }

    /*
     * Создаем mutex локации.
     */

    if (pthread_mutex_init(
            &location->mutex,
            NULL
        ) != 0) {

        free(location->horses);

        location->horses = NULL;

        return 0;
    }

    return 1;
}

/*
 * Удаление локации.
 */

void location_destroy(Location *location)
{
    pthread_mutex_destroy(
        &location->mutex
    );

    free(location->horses);
}

/*
 * Вход лошади в локацию.
 */

int location_enter(
    Horse *horse,
    Location *location)
{
    if (!horse || !location) {

        return LOCATION_ERROR;
    }

    /*
     * Начало критической секции.
     */

    pthread_mutex_lock(
        &location->mutex
    );

    int result = LOCATION_FULL;

    /*
     * Проверяем, находится ли лошадь
     * уже внутри этой локации.
     */

    for (int i = 0;
         i < location->horse_count;
         ++i) {

        if (location->horses[i] == horse) {

            result = LOCATION_ERROR;

            goto done;
        }
    }

    /*
     * Проверяем наличие свободного места.
     */

    if (!location->is_full) {

        location->horses[
            location->horse_count++
        ] = horse;

        location->is_full =
            location->horse_count ==
            location->capacity;

        result = LOCATION_OK;
    }

done:

    pthread_mutex_unlock(
        &location->mutex
    );

    /*
     * Конец критической секции.
     */

    return result;
}

/*
 * Выход лошади из локации.
 */

int location_leave(
    Horse *horse,
    Location *location)
{
    if (!horse || !location) {

        return LOCATION_ERROR;
    }

    pthread_mutex_lock(
        &location->mutex
    );

    int result = LOCATION_ERROR;

    /*
     * Ищем лошадь в массиве.
     */

    for (int i = 0;
         i < location->horse_count;
         ++i) {

        if (location->horses[i] == horse) {

            /*
             * Сдвигаем элементы массива.
             */

            for (int j = i + 1;
                 j < location->horse_count;
                 ++j) {

                location->horses[j - 1] =
                    location->horses[j];
            }

            location->horses[
                --location->horse_count
            ] = NULL;

            location->is_full = false;

            result = LOCATION_OK;

            break;
        }
    }

    pthread_mutex_unlock(
        &location->mutex
    );

    return result;
}