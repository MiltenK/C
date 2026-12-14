#ifndef HORSE_H
#define HORSE_H

#define HORSE_NAME_CAPACITY 64
#define HORSE_FEATURE_CAPACITY 128

typedef enum {
    MOVING,
    READY,
    WAITING,
    FINISHED,
    LOST
} HorseStatus;

typedef struct Horse {
    char name[HORSE_NAME_CAPACITY];
    char feature[HORSE_FEATURE_CAPACITY];

    int speed;
    int fatigue;

    int position;
    int mountain_ticks;
    int location_index;

    HorseStatus status;
} Horse;

void horse_init(Horse *horse,
                const char *name,
                int speed,
                const char *feature);

void horse_print(const Horse *horse);

void horse_move(Horse *horse, int speed, int limit);

void horse_rest(Horse *horse);

#endif