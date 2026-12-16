#include "weather.h"

#include <stdlib.h>

/*
 * Генерация случайной погоды.
 */

Weather weather_random(void)
{
    return (Weather)(rand() % 3);
}

/*
 * Получение названия погоды.
 */

const char *weather_name(Weather weather)
{
    switch (weather) {

        case CLEAR:

            return "Clear";

        case RAIN:

            return "Rain";

        case STORM:

            return "Storm";

        default:

            return "Unknown";
    }
}

/*
 * Коэффициент скорости.
 */

int weather_percent(Weather weather)
{
    switch (weather) {

        case RAIN:

            return 80;

        case STORM:

            return 60;

        default:

            return 100;
    }
}