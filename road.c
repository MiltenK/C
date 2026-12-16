#include "road.h"

#include <stdio.h>

/*
 * Инициализация всех участков дороги.
 */

int road_init(CountryRoad *road)
{
    for (int i = 0;
         i < ROAD_SECTION_COUNT;
         ++i) {

        road->sections[i].damage = 0;

        road->sections[i].passes = 0;

        if (pthread_mutex_init(
                &road->sections[i].mutex,
                NULL
            ) != 0) {

            /*
             * Если произошла ошибка,
             * удаляем уже созданные mutex.
             */

            for (int j = 0; j < i; ++j) {

                pthread_mutex_destroy(
                    &road->sections[j].mutex
                );
            }

            return 0;
        }
    }

    return 1;
}

/*
 * Удаление mutex всех участков.
 */

void road_destroy(CountryRoad *road)
{
    for (int i = 0;
         i < ROAD_SECTION_COUNT;
         ++i) {

        pthread_mutex_destroy(
            &road->sections[i].mutex
        );
    }
}

/*
 * Шаг лошади по проселочной дороге.
 */

RoadStepResult road_move(
    CountryRoad *road,
    Horse *horse,
    int stamina_cost)
{
    RoadStepResult result = {

        .section_index = -1
    };

    if (!road ||
        !horse ||
        horse->position < 0 ||
        horse->position >= ROAD_LENGTH) {

        return result;
    }

    /*
     * Определяем текущий участок дороги.
     */

    int index =
        horse->position /
        ROAD_SECTION_LENGTH;

    RoadSection *section =
        &road->sections[index];

    result.section_index = index;

    /*
     * =====================================
     * НАЧАЛО КРИТИЧЕСКОЙ СЕКЦИИ
     * =====================================
     *
     * Блокируем только текущий элемент
     * массива участков дороги.
     */

    pthread_mutex_lock(
        &section->mutex
    );

    /*
     * Чтение общего ресурса.
     */

    result.damage_before =
        section->damage;

    /*
     * Учет индивидуальной способности.
     *
     * Shadow игнорирует половину штрафа.
     */

    result.applied_damage =
        horse_road_damage(
            horse,
            section->damage
        );

    /*
     * Расчет эффективной скорости.
     */

    result.effective_speed =
        horse_effective_speed(

            horse,

            100 - result.applied_damage,

            true
        );

    int previous = horse->position;

    /*
     * За один такт нельзя перескочить
     * через границу текущего участка.
     */

    horse_move(

        horse,

        result.effective_speed,

        (index + 1) * ROAD_SECTION_LENGTH,

        stamina_cost,

        true
    );

    result.distance =
        horse->position - previous;

    /*
     * Изменение общего ресурса.
     *
     * Каждая движущаяся лошадь
     * увеличивает разбитость.
     */

    if (result.distance > 0) {

        section->damage +=
            ROAD_DAMAGE_PER_STEP;

        if (section->damage > ROAD_MAX_DAMAGE) {

            section->damage =
                ROAD_MAX_DAMAGE;
        }

        ++section->passes;
    }

    result.damage_after =
        section->damage;

    pthread_mutex_unlock(
        &section->mutex
    );

    /*
     * =====================================
     * КОНЕЦ КРИТИЧЕСКОЙ СЕКЦИИ
     * =====================================
     */

    return result;
}

/*
 * Вывод состояния массива участков.
 */

void road_print(CountryRoad *road)
{
    printf("Road:");

    for (int i = 0;
         i < ROAD_SECTION_COUNT;
         ++i) {

        RoadSection *section =
            &road->sections[i];

        pthread_mutex_lock(
            &section->mutex
        );

        int damage = section->damage;

        unsigned long passes =
            section->passes;

        pthread_mutex_unlock(
            &section->mutex
        );

        printf(
            " [%d:%d%%/%lu]",

            i + 1,

            damage,

            passes
        );
    }

    putchar('\n');
}