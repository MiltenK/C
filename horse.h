#ifndef HORSE_H
#define HORSE_H

#define HORSE_NAME_CAPACITY 64
#define HORSE_FEATURE_CAPACITY 128

typedef struct {
    char name[HORSE_NAME_CAPACITY];
    int speed;
    char feature[HORSE_FEATURE_CAPACITY];
    int fatigue;

    int staging_position; // позиция на стартовом лугу 
    int race_position;    // позиция на трассе 
} Horse;

void horse_init(Horse *horse, const char *name, int speed,
                const char *feature);
void horse_print(const Horse *horse);

#endif