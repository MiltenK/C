#ifndef WEATHER_H
#define WEATHER_H

typedef enum {
    CLEAR,
    RAIN,
    STORM
} Weather;

Weather weather_random(void);

const char *weather_name(
    Weather weather
);

int weather_percent(
    Weather weather
);

#endif