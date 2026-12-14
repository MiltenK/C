#include "weather.h"

#include <stdlib.h>

Weather weather_random(void)
{
    return (Weather)(rand() % 3);
}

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

int weather_percent(Weather weather)
{
    switch (weather) {

        case CLEAR:
            return 100;

        case RAIN:
            return 80;

        case STORM:
            return 60;

        default:
            return 100;
    }
}