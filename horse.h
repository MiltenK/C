#ifndef HORSE_H
#define HORSE_H

#include <stdbool.h>

#define HORSE_NAME_CAPACITY 64
#define HORSE_FEATURE_CAPACITY 128

typedef enum {
    MOVING,
    READY,
    WAITING,
    FINISHED,
    LOST
} HorseStatus;

typedef enum {
    ABILITY_NONE,
    ABILITY_BURST,
    ABILITY_FAST_START,
    ABILITY_ENDURANCE,
    ABILITY_AGILITY,
    ABILITY_ACCELERATION,
    ABILITY_RESERVE
} HorseAbility;

typedef struct Horse {

    char name[HORSE_NAME_CAPACITY];

    char feature[HORSE_FEATURE_CAPACITY];

    HorseAbility ability;

    int speed;

    int max_stamina;
    int stamina;
    int fatigue;

    int position;
    int location_index;
    int mountain_ticks;

    unsigned long steps;
    unsigned long race_steps;
    unsigned long waiting_ticks;
    unsigned long consecutive_steps;
    unsigned long finish_tick;

    double last_step_time;
    double total_step_time;

    HorseStatus status;

    const char *lost_reason;

} Horse;

bool horse_ability_parse(
    const char *text,
    HorseAbility *ability
);

const char *horse_ability_name(
    HorseAbility ability
);

void horse_init(
    Horse *horse,
    const char *name,
    int speed,
    int max_stamina,
    HorseAbility ability,
    const char *feature
);

void horse_print(const Horse *horse);

const char *horse_status_name(
    HorseStatus status
);

int horse_speed_percent(
    const Horse *horse,
    bool racing
);

int horse_effective_speed(
    const Horse *horse,
    int terrain_percent,
    bool racing
);

int horse_road_damage(
    const Horse *horse,
    int damage
);

void horse_move(
    Horse *horse,
    int speed,
    int limit,
    int stamina_cost,
    bool racing
);

void horse_rest(Horse *horse);

bool horse_too_tired(
    const Horse *horse,
    int fatigue_limit
);

#endif