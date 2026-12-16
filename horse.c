#include "horse.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define REST_PER_TICK 7

static const char *const abilities[] = {
    "NONE",
    "BURST",
    "FAST_START",
    "ENDURANCE",
    "AGILITY",
    "ACCELERATION",
    "RESERVE"
};

/*
 * Преобразование текстового идентификатора
 * способности из CSV в enum.
 */

bool horse_ability_parse(
    const char *text,
    HorseAbility *ability)
{
    if (!text || !ability) {
        return false;
    }

    for (size_t i = 0;
         i < sizeof abilities / sizeof abilities[0];
         ++i) {

        if (strcmp(text, abilities[i]) == 0) {

            *ability = (HorseAbility)i;

            return true;
        }
    }

    return false;
}

const char *horse_ability_name(HorseAbility ability)
{
    if ((unsigned)ability >=
        sizeof abilities / sizeof abilities[0]) {

        return "UNKNOWN";
    }

    return abilities[ability];
}

const char *horse_status_name(HorseStatus status)
{
    static const char *const states[] = {
        "MOVING",
        "READY",
        "WAITING",
        "FINISHED",
        "LOST"
    };

    return
        (unsigned)status <
        sizeof states / sizeof states[0]
            ? states[status]
            : "UNKNOWN";
}

/*
 * Пересчет усталости на основе
 * оставшегося запаса стамины.
 */

static void update_fatigue(Horse *horse)
{
    horse->fatigue = (int)(
        (
            (int64_t)(
                horse->max_stamina - horse->stamina
            ) * 100
            + horse->max_stamina - 1
        ) / horse->max_stamina
    );
}

/*
 * Инициализация лошади.
 */

void horse_init(
    Horse *horse,
    const char *name,
    int speed,
    int max_stamina,
    HorseAbility ability,
    const char *feature)
{
    *horse = (Horse){0};

    snprintf(
        horse->name,
        sizeof horse->name,
        "%s",
        name
    );

    snprintf(
        horse->feature,
        sizeof horse->feature,
        "%s",
        feature
    );

    horse->speed = speed;

    horse->max_stamina = max_stamina;

    horse->stamina = max_stamina;

    horse->ability = ability;

    horse->location_index = -1;

    horse->status = MOVING;
}

void horse_print(const Horse *horse)
{
    printf(
        "%s | speed=%d | stamina=%d/%d | "
        "ability=%s | %s\n",

        horse->name,

        horse->speed,

        horse->stamina,

        horse->max_stamina,

        horse_ability_name(horse->ability),

        horse->feature
    );
}

/*
 * Расчет бонуса индивидуальной способности.
 *
 * 100 означает отсутствие изменения скорости.
 */

int horse_speed_percent(
    const Horse *horse,
    bool racing)
{
    /*
     * Скоростные способности не работают
     * на этапе подготовки на лугу.
     */

    if (!racing) {
        return 100;
    }

    switch (horse->ability) {

        /*
         * Storm:
         * каждый пятый шаг +50% скорости.
         */

        case ABILITY_BURST:

            return
                horse->race_steps % 5 == 4
                    ? 150
                    : 100;

        /*
         * Whisp:
         * первые три шага +25%.
         */

        case ABILITY_FAST_START:

            return
                horse->race_steps < 3
                    ? 125
                    : 100;

        /*
         * Blaze:
         * +5% за предыдущий непрерывный шаг.
         * Максимальный бонус +30%.
         */

        case ABILITY_ACCELERATION: {

            unsigned long n =
                horse->consecutive_steps;

            return
                100 + 5 * (int)(n < 6 ? n : 6);
        }

        default:

            return 100;
    }
}

/*
 * Расчет итоговой скорости.
 *
 * Учитывается коэффициент локации
 * и индивидуальная способность.
 */

int horse_effective_speed(
    const Horse *horse,
    int terrain_percent,
    bool racing)
{
    int64_t speed =
        (int64_t)horse->speed *
        terrain_percent *
        horse_speed_percent(horse, racing)
        / 10000;

    if (speed < 1) {
        return 1;
    }

    if (speed > INT_MAX) {
        return INT_MAX;
    }

    return (int)speed;
}

/*
 * Shadow игнорирует половину
 * штрафа разбитости дороги.
 */

int horse_road_damage(
    const Horse *horse,
    int damage)
{
    return
        horse->ability == ABILITY_AGILITY
            ? damage / 2
            : damage;
}

/*
 * Выполнение одного шага лошади.
 */

void horse_move(
    Horse *horse,
    int speed,
    int limit,
    int stamina_cost,
    bool racing)
{
    if (speed <= 0 ||
        horse->position >= limit) {

        return;
    }

    int remaining =
        limit - horse->position;

    horse->position +=
        speed < remaining
            ? speed
            : remaining;

    /*
     * Thunder расходует 60%
     * стандартного количества стамины.
     *
     * Результат округляется
     * до ближайшего целого.
     */

    if (horse->ability == ABILITY_ENDURANCE) {

        stamina_cost =
            (stamina_cost * 60 + 50) / 100;
    }

    if (stamina_cost < 1) {
        stamina_cost = 1;
    }

    /*
     * Уменьшаем запас сил.
     */

    horse->stamina =
        horse->stamina > stamina_cost
            ? horse->stamina - stamina_cost
            : 0;

    update_fatigue(horse);

    ++horse->steps;

    /*
     * Счетчики непосредственно гонки,
     * без учета стартового луга.
     */

    if (racing) {

        ++horse->race_steps;

        if (horse->consecutive_steps < 6) {

            ++horse->consecutive_steps;
        }
    }
}

/*
 * Восстановление стамины во время ожидания.
 */

void horse_rest(Horse *horse)
{
    int recovery = REST_PER_TICK;

    /*
     * Titan восстанавливает больше:
     * 7 + 3 = 10 единиц.
     */

    if (horse->ability == ABILITY_RESERVE) {

        recovery += recovery / 2;
    }

    int missing =
        horse->max_stamina - horse->stamina;

    horse->stamina +=
        recovery < missing
            ? recovery
            : missing;

    update_fatigue(horse);

    ++horse->waiting_ticks;

    /*
     * Сбрасываем накопленное ускорение Blaze.
     */

    horse->consecutive_steps = 0;
}

/*
 * Точная проверка процента усталости.
 */

bool horse_too_tired(
    const Horse *horse,
    int fatigue_limit)
{
    return
        (int64_t)(
            horse->max_stamina - horse->stamina
        ) * 100
        >
        (int64_t)horse->max_stamina *
        fatigue_limit;
}