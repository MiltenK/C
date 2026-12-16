#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "simulation.h"
#include "location.h"
#include "road.h"
#include "weather.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <pthread.h>

#ifdef _WIN32

#include <windows.h>

#else

#include <time.h>
#include <errno.h>

#endif

/*
 * Настройки локаций.
 */

#define MEADOW_LENGTH 200

#define FOOTHILL_LENGTH 300

#define MOUNTAIN_LENGTH 450

#define SWAMP_LENGTH 250

#define MOUNTAIN_LIMIT 10

#define SWAMP_SPEED_PERCENT 60

#define SWAMP_FATIGUE_LIMIT 70

/*
 * Расход стамины за один такт движения.
 *
 * MEADOW       = 2
 * FOOTHILL     = 3
 * COUNTRY_ROAD = 3
 * MOUNTAIN     = 4
 * SWAMP        = 4
 */

static const int stamina_cost[LOCATION_COUNT] = {

    2,

    3,

    3,

    4,

    4
};

/*
 * Общая структура симуляции.
 */

typedef struct {

    Horse *horses;

    int count;

    int completed;

    int ready_threads;

    Location locations[LOCATION_COUNT];

    CountryRoad road;

    Weather foothill_weather;

    Weather swamp_weather;

    pthread_mutex_t mutex;

    pthread_cond_t work_available;

    pthread_cond_t step_completed;

    pthread_cond_t workers_ready;

    unsigned long generation;

    unsigned long race_tick;

    bool stop;

    bool started;

#ifdef _WIN32

    LARGE_INTEGER timer_frequency;

#endif

} Simulation;

/*
 * Контекст отдельного потока.
 */

typedef struct {

    Simulation *simulation;

    Horse *horse;

    int worker_id;

} WorkerContext;

/*
 * Информация о выполненном шаге.
 */

typedef struct {

    int distance;

    int effective_speed;

    int ability_percent;

    int stamina_before;

    const char *message;

    RoadStepResult road;

} StepInfo;

/*
 * =====================================
 * ИЗМЕРЕНИЕ ВРЕМЕНИ
 * =====================================
 */

#ifdef _WIN32

static double time_us(
    const Simulation *simulation)
{
    LARGE_INTEGER counter;

    QueryPerformanceCounter(&counter);

    return

        (double)counter.QuadPart *

        1000000.0 /

        (double)simulation
            ->timer_frequency.QuadPart;
}

static void delay_tick(unsigned ms)
{
    Sleep(ms);
}

#else

static double time_us(
    const Simulation *simulation)
{
    (void)simulation;

    struct timespec value;

    clock_gettime(
        CLOCK_MONOTONIC,
        &value
    );

    return

        (double)value.tv_sec *
        1000000.0 +

        (double)value.tv_nsec /
        1000.0;
}

static void delay_tick(unsigned ms)
{
    struct timespec delay = {

        (time_t)(ms / 1000),

        (long)(ms % 1000) * 1000000L

    };

    while (
        nanosleep(&delay, &delay) == -1 &&
        errno == EINTR
    ) {

    }
}

#endif

/*
 * =====================================
 * ЗАВЕРШЕНИЕ ГОНКИ ДЛЯ ЛОШАДИ
 * =====================================
 */

static void terminate_horse(
    Simulation *simulation,
    Horse *horse,
    HorseStatus status,
    const char *reason)
{
    location_leave(

        horse,

        &simulation->locations[
            horse->location_index
        ]
    );

    horse->location_index = -1;

    horse->status = status;

    horse->finish_tick =
        simulation->race_tick;

    horse->lost_reason = reason;
}

/*
 * =====================================
 * КОЭФФИЦИЕНТ СКОРОСТИ ЛОКАЦИИ
 * =====================================
 */

static int terrain_percent(
    const Simulation *simulation,
    LocationType type)
{
    switch (type) {

        /*
         * Предгорье — влияние погоды.
         */

        case FOOTHILL:

            return weather_percent(
                simulation->foothill_weather
            );

        /*
         * Болото — постоянный дебаф 40%
         * и дополнительное влияние погоды.
         */

        case SWAMP:

            return

                SWAMP_SPEED_PERCENT *

                weather_percent(
                    simulation->swamp_weather
                ) / 100;

        default:

            return 100;
    }
}

/*
 * =====================================
 * ОДИН ШАГ ЛОШАДИ
 * =====================================
 */

static StepInfo horse_step(
    Simulation *simulation,
    Horse *horse)
{
    StepInfo info = {

        .message = "Moving",

        .road = {
            .section_index = -1
        },

        .stamina_before = horse->stamina,

        .ability_percent = 100

    };

    /*
     * Определяем текущую локацию.
     */

    Location *location =

        &simulation->locations[
            horse->location_index
        ];

    /*
     * Проверяем достижение конца локации.
     */

    if (horse->position >= location->length) {

        /*
         * Луга.
         *
         * Ждем готовности всех участников.
         */

        if (location->type == MEADOW &&
            !simulation->started) {

            horse->status = READY;

            horse_rest(horse);

            info.message =

                "Ready; resting until "
                "everyone arrives";

            return info;
        }

        /*
         * Болото — последняя локация.
         */

        if (location->type == SWAMP) {

            terminate_horse(

                simulation,

                horse,

                FINISHED,

                NULL
            );

            info.message = "Finished!";

            return info;
        }

        /*
         * Определяем следующую локацию.
         */

        Location *next =

            &simulation->locations[
                horse->location_index + 1
            ];

        /*
         * Проверка усталости перед болотом.
         *
         * Если усталость больше 70%,
         * лошадь считается потерянной.
         */

        if (next->type == SWAMP &&

            horse_too_tired(

                horse,

                SWAMP_FATIGUE_LIMIT
            )) {

            terminate_horse(

                simulation,

                horse,

                LOST,

                "fatigue above 70% at swamp entry"
            );

            info.message =
                horse->lost_reason;

            return info;
        }

        /*
         * Пытаемся войти
         * в следующую локацию.
         */

        int result = location_enter(

            horse,

            next
        );

        /*
         * Если следующая локация заполнена,
         * лошадь ждет и восстанавливает силы.
         */

        if (result == LOCATION_FULL) {

            horse->status = WAITING;

            horse_rest(horse);

            info.message =

                "Next location full; resting";

            return info;
        }

        /*
         * Ошибка входа в локацию.
         */

        if (result == LOCATION_ERROR) {

            terminate_horse(

                simulation,

                horse,

                LOST,

                "location entry error"
            );

            info.message =
                horse->lost_reason;

            return info;
        }

        /*
         * Успешный вход.
         * Покидаем предыдущую локацию.
         */

        location_leave(

            horse,

            location
        );

        ++horse->location_index;

        horse->position = 0;

        location = next;

        info.message =
            "Entered new location";

        /*
         * При входе на гору обнуляем
         * счетчик времени пребывания.
         */

        if (location->type == MOUNTAIN) {

            horse->mountain_ticks = 0;
        }
    }

    horse->status = MOVING;

    /*
     * Проверяем лимит времени на горе.
     */

    if (location->type == MOUNTAIN) {

        ++horse->mountain_ticks;

        if (horse->mountain_ticks >
            MOUNTAIN_LIMIT) {

            terminate_horse(

                simulation,

                horse,

                LOST,

                "mountain time limit exceeded"
            );

            info.message =
                horse->lost_reason;

            return info;
        }
    }

    /*
     * Определяем, началась ли непосредственно гонка.
     */

    bool racing =
        location->type != MEADOW;

    /*
     * Получаем бонус индивидуальной способности.
     */

    info.ability_percent =

        horse_speed_percent(

            horse,

            racing
        );

    /*
     * Расход выносливости в данной локации.
     */

    int cost =
        stamina_cost[location->type];

    /*
     * =====================================
     * РОССИЙСКИЙ ПРОСЕЛОК
     * =====================================
     */

    if (location->type == COUNTRY_ROAD) {

        /*
         * road_move содержит
         * критическую секцию.
         */

        info.road = road_move(

            &simulation->road,

            horse,

            cost
        );

        info.distance =
            info.road.distance;

        info.effective_speed =
            info.road.effective_speed;

        info.message =
            "Country road";

    } else {

        /*
         * Обычное движение.
         */

        info.effective_speed =

            horse_effective_speed(

                horse,

                terrain_percent(

                    simulation,

                    location->type
                ),

                racing
            );

        int old_position =
            horse->position;

        horse_move(

            horse,

            info.effective_speed,

            location->length,

            cost,

            racing
        );

        info.distance =

            horse->position -
            old_position;
    }

    /*
     * Проверяем достижение конца локации.
     */

    if (horse->position == location->length) {

        if (location->type == MEADOW) {

            horse->status = READY;

            info.message = "Ready!";

        } else if (location->type == SWAMP) {

            terminate_horse(

                simulation,

                horse,

                FINISHED,

                NULL
            );

            info.message = "Finished!";
        }
    }

    return info;
}

/*
 * =====================================
 * ОСНОВНАЯ ФУНКЦИЯ ПОТОКА ЛОШАДИ
 * =====================================
 */

static void *horse_thread(void *argument)
{
    WorkerContext *context = argument;

    Simulation *simulation =
        context->simulation;

    Horse *horse =
        context->horse;

    unsigned long seen_generation = 0;

    pthread_mutex_lock(
        &simulation->mutex
    );

    printf(

        "[Worker %d] %s ready | %s (%s)\n",

        context->worker_id,

        horse->name,

        horse_ability_name(
            horse->ability
        ),

        horse->feature
    );

#ifdef _WIN32

    printf(

        "[Worker %d] Windows thread ID: %lu\n",

        context->worker_id,

        (unsigned long)GetCurrentThreadId()
    );

#endif

    /*
     * Сообщаем главному потоку,
     * что рабочий поток готов.
     */

    ++simulation->ready_threads;

    pthread_cond_signal(
        &simulation->workers_ready
    );

    /*
     * Основной цикл потока.
     *
     * На каждом такте лошадь
     * выполняет одно действие.
     */

    for (;;) {

        /*
         * Ждем общего сигнала
         * начала нового такта.
         */

        while (

            !simulation->stop &&

            simulation->generation ==
                seen_generation

        ) {

            pthread_cond_wait(

                &simulation->work_available,

                &simulation->mutex
            );
        }

        /*
         * Проверяем сигнал завершения.
         */

        if (simulation->stop) {

            break;
        }

        seen_generation =
            simulation->generation;

        /*
         * Освобождаем глобальный mutex.
         *
         * Теперь рабочие потоки
         * выполняют действия параллельно.
         */

        pthread_mutex_unlock(
            &simulation->mutex
        );

        bool active =

            horse->status != FINISHED &&

            horse->status != LOST;

        StepInfo info = {0};

        if (active) {

            /*
             * Начало измерения времени.
             */

            double begin =
                time_us(simulation);

            /*
             * Выполняем действие лошади.
             */

            info = horse_step(

                simulation,

                horse
            );

            /*
             * Завершение измерения.
             */

            horse->last_step_time =

                time_us(simulation) -
                begin;

            horse->total_step_time +=

                horse->last_step_time;
        }

        /*
         * Защищаем вывод информации
         * и общий счетчик завершенных шагов.
         */

        pthread_mutex_lock(
            &simulation->mutex
        );

        if (active) {

            printf(

                "[Worker %d] "
                "%-8s | "
                "+%d | "
                "speed=%d | "
                "stamina=%d->%d/%d | "
                "%.3f us | "
                "%s\n",

                context->worker_id,

                horse->name,

                info.distance,

                info.effective_speed,

                info.stamina_before,

                horse->stamina,

                horse->max_stamina,

                horse->last_step_time,

                info.message
            );

            /*
             * Вывод срабатывания
             * скоростной способности.
             */

            if (info.ability_percent != 100) {

                printf(

                    "  Ability %s: speed %d%%\n",

                    horse_ability_name(
                        horse->ability
                    ),

                    info.ability_percent
                );
            }

            /*
             * Вывод работы критической секции.
             */

            if (info.road.section_index >= 0) {

                printf(

                    "  [CRITICAL SECTION] "
                    "%s | "
                    "section=%d | "
                    "damage=%d->%d%% | "
                    "applied=%d%%\n",

                    horse->name,

                    info.road.section_index + 1,

                    info.road.damage_before,

                    info.road.damage_after,

                    info.road.applied_damage
                );
            }
        }

        /*
         * Сообщаем главному потоку
         * о завершении такта.
         */

        if (++simulation->completed ==
            simulation->count) {

            pthread_cond_signal(

                &simulation->step_completed
            );
        }
    }

    printf(

        "[Worker %d] %s stopped\n",

        context->worker_id,

        horse->name
    );

    pthread_mutex_unlock(
        &simulation->mutex
    );

    return NULL;
}

/*
 * =====================================
 * ВЫВОД СОСТОЯНИЯ СИМУЛЯЦИИ
 * =====================================
 */

static void print_simulation(
    Simulation *simulation)
{
    for (int i = 0;
         i < simulation->count;
         ++i) {

        const Horse *horse =
            &simulation->horses[i];

        if (horse->location_index >= 0) {

            const Location *loc =

                &simulation->locations[
                    horse->location_index
                ];

            printf(

                "%-8s "
                "%-8s "
                "%-12s "
                "%3d/%-3d | "
                "fatigue=%3d%% | "
                "mountain=%d\n",

                horse->name,

                horse_status_name(
                    horse->status
                ),

                loc->name,

                horse->position,

                loc->length,

                horse->fatigue,

                horse->mountain_ticks
            );

        } else {

            printf(

                "%-8s "
                "%-8s | "
                "fatigue=%3d%% | "
                "race tick=%lu\n",

                horse->name,

                horse_status_name(
                    horse->status
                ),

                horse->fatigue,

                horse->finish_tick
            );
        }
    }

    /*
     * Вывод заполненности локаций.
     */

    printf("Locations:");

    for (int i = 0;
         i < LOCATION_COUNT;
         ++i) {

        const Location *loc =
            &simulation->locations[i];

        printf(

            " %s=%d/%d%s",

            loc->name,

            loc->horse_count,

            loc->capacity,

            loc->is_full
                ? "*"
                : ""
        );
    }

    putchar('\n');

    /*
     * Вывод общего массива проселка.
     */

    road_print(
        &simulation->road
    );

    /*
     * Вывод погодных условий.
     */

    printf(

        "Weather: "
        "Foothill=%s | "
        "Swamp=%s\n",

        weather_name(
            simulation->foothill_weather
        ),

        weather_name(
            simulation->swamp_weather
        )
    );

    fflush(stdout);
}

/*
 * =====================================
 * ВЫПОЛНЕНИЕ ОДНОГО ОБЩЕГО ТАКТА
 * =====================================
 */

static void perform_tick(
    Simulation *simulation)
{
    pthread_mutex_lock(
        &simulation->mutex
    );

    simulation->completed = 0;

    ++simulation->generation;

    /*
     * Отдельный счетчик тактов гонки,
     * без учета подготовки на лугу.
     */

    if (simulation->started) {

        ++simulation->race_tick;
    }

    printf(

        "\n=== TICK %lu | RACE %lu ===\n",

        simulation->generation,

        simulation->race_tick
    );

    /*
     * Пробуждаем все потоки одновременно
     * в рамках одного общего такта.
     */

    pthread_cond_broadcast(

        &simulation->work_available
    );

    /*
     * Главный поток ожидает,
     * пока лошади завершат свои действия.
     */

    while (

        simulation->completed <
        simulation->count

    ) {

        pthread_cond_wait(

            &simulation->step_completed,

            &simulation->mutex
        );
    }

    /*
     * Все потоки завершили текущий такт.
     * Можно безопасно читать их состояние.
     */

    print_simulation(simulation);

    pthread_mutex_unlock(
        &simulation->mutex
    );
}

/*
 * =====================================
 * ПРОВЕРКА ГОТОВНОСТИ ВСЕХ ЛОШАДЕЙ
 * =====================================
 */

static bool all_horses_ready(
    const Simulation *simulation)
{
    for (int i = 0;
         i < simulation->count;
         ++i) {

        if (simulation->horses[i].status != READY) {

            return false;
        }
    }

    return true;
}

/*
 * =====================================
 * ПРОВЕРКА ЗАВЕРШЕНИЯ ГОНКИ
 * =====================================
 */

static bool race_finished(
    const Simulation *simulation)
{
    for (int i = 0;
         i < simulation->count;
         ++i) {

        if (

            simulation->horses[i].status != FINISHED &&

            simulation->horses[i].status != LOST

        ) {

            return false;
        }
    }

    return true;
}

/*
 * =====================================
 * ОСТАНОВКА ВСЕХ ПОТОКОВ
 * =====================================
 */

static void stop_workers(

    Simulation *simulation,

    pthread_t *threads,

    int count)
{
    pthread_mutex_lock(
        &simulation->mutex
    );

    simulation->stop = true;

    pthread_cond_broadcast(

        &simulation->work_available
    );

    pthread_mutex_unlock(
        &simulation->mutex
    );

    for (int i = 0; i < count; ++i) {

        pthread_join(

            threads[i],

            NULL
        );
    }
}

/*
 * =====================================
 * ИТОГОВЫЕ РЕЗУЛЬТАТЫ ГОНКИ
 * =====================================
 */

static void print_results(
    const Simulation *simulation)
{
    int finished = 0;

    int lost = 0;

    puts("\n=== RACE RESULTS ===");

    for (int i = 0;
         i < simulation->count;
         ++i) {

        const Horse *horse =
            &simulation->horses[i];

        printf(

            "RESULT %s %s | "
            "race_tick=%lu | "
            "steps=%lu | "
            "wait=%lu | "
            "fatigue=%d%% | "
            "execution=%.3f us",

            horse->name,

            horse_status_name(
                horse->status
            ),

            horse->finish_tick,

            horse->race_steps,

            horse->waiting_ticks,

            horse->fatigue,

            horse->total_step_time
        );

        /*
         * Определение места лошади.
         */

        if (horse->status == FINISHED) {

            ++finished;

            int place = 1;

            for (int j = 0;
                 j < simulation->count;
                 ++j) {

                if (

                    simulation->horses[j].status ==
                        FINISHED &&

                    simulation->horses[j].finish_tick <
                        horse->finish_tick

                ) {

                    ++place;
                }
            }

            printf(

                " | place=%d",

                place
            );

        } else {

            ++lost;

            /*
             * Вывод причины выбывания.
             */

            printf(

                " | reason=%s",

                horse->lost_reason
                    ? horse->lost_reason
                    : "unknown"
            );
        }

        putchar('\n');
    }

    printf(

        "Finished: %d | Lost: %d\n",

        finished,

        lost
    );
}

/*
 * =====================================
 * ЗАПУСК СИМУЛЯЦИИ
 * =====================================
 */

int simulation_run(

    Horse *horses,

    int count,

    unsigned seed,

    unsigned delay_ms)
{
    if (!horses || count < 2) {

        return 0;
    }

    /*
     * Проверка корректности
     * характеристик лошадей.
     */

    for (int i = 0; i < count; ++i) {

        if (

            horses[i].speed <= 0 ||

            horses[i].max_stamina <= 0 ||

            horses[i].stamina !=
                horses[i].max_stamina ||

            horses[i].location_index != -1

        ) {

            return 0;
        }
    }

    Simulation simulation = {

        .horses = horses,

        .count = count
    };

    int initialized = 0;

    int created = 0;

    int success = 0;

    /*
     * Инициализация таймера Windows.
     */

#ifdef _WIN32

    if (!QueryPerformanceFrequency(

            &simulation.timer_frequency

        )) {

        return 0;
    }

#endif

    /*
     * Динамическое выделение памяти
     * под потоки и их контексты.
     */

    pthread_t *threads = calloc(

        (size_t)count,

        sizeof *threads
    );

    WorkerContext *contexts = calloc(

        (size_t)count,

        sizeof *contexts
    );

    if (!threads || !contexts) {

        goto cleanup;
    }

    /*
     * Инициализация mutex симуляции.
     */

    if (pthread_mutex_init(

            &simulation.mutex,

            NULL

        )) {

        goto cleanup;
    }

    /*
     * Инициализация condition variables.
     */

    if (pthread_cond_init(

            &simulation.work_available,

            NULL

        )) {

        goto mutex_cleanup;
    }

    if (pthread_cond_init(

            &simulation.step_completed,

            NULL

        )) {

        goto work_cleanup;
    }

    if (pthread_cond_init(

            &simulation.workers_ready,

            NULL

        )) {

        goto step_cleanup;
    }

    /*
     * Инициализация проселочной дороги.
     */

    if (!road_init(

            &simulation.road

        )) {

        goto ready_cleanup;
    }

    /*
     * Названия всех локаций.
     */

    const char *names[] = {

        "Meadow",

        "Foothill",

        "Country road",

        "Mountain",

        "Swamp"
    };

    /*
     * Длины всех локаций.
     */

    const int lengths[] = {

        MEADOW_LENGTH,

        FOOTHILL_LENGTH,

        ROAD_LENGTH,

        MOUNTAIN_LENGTH,

        SWAMP_LENGTH
    };

    /*
     * Создание локаций.
     */

    for (int i = 0;
         i < LOCATION_COUNT;
         ++i) {

        /*
         * На гору допускается максимум
         * половина всех участников.
         */

        int capacity =

            i == MOUNTAIN
                ? count / 2
                : count;

        if (!location_init(

                &simulation.locations[i],

                names[i],

                (LocationType)i,

                lengths[i],

                capacity

            )) {

            goto locations_cleanup;
        }

        ++initialized;
    }

    /*
     * Инициализация случайной погоды.
     *
     * Выполняется до создания потоков.
     */

    srand(seed);

    simulation.foothill_weather =
        weather_random();

    simulation.swamp_weather =
        weather_random();

    printf(

        "Seed=%u | "
        "Foothill=%s | "
        "Swamp=%s\n",

        seed,

        weather_name(
            simulation.foothill_weather
        ),

        weather_name(
            simulation.swamp_weather
        )
    );

    /*
     * Создание отдельного потока
     * для каждой загруженной лошади.
     */

    for (int i = 0; i < count; ++i) {

        /*
         * Помещаем лошадь на стартовый луг.
         */

        if (location_enter(

                &horses[i],

                &simulation.locations[MEADOW]

            ) != LOCATION_OK) {

            goto stop;
        }

        horses[i].location_index =
            MEADOW;

        /*
         * Создаем контекст потока.
         */

        contexts[i] = (WorkerContext){

            &simulation,

            &horses[i],

            i + 1
        };

        /*
         * Создаем поток.
         */

        int error = pthread_create(

            &threads[i],

            NULL,

            horse_thread,

            &contexts[i]
        );

        if (error) {

            fprintf(

                stderr,

                "pthread_create: %d\n",

                error
            );

            goto stop;
        }

        ++created;
    }

    /*
     * =====================================
     * БАРЬЕР ОБЩЕГО СТАРТА
     * =====================================
     */

    pthread_mutex_lock(
        &simulation.mutex
    );

    /*
     * Главный поток не запускает симуляцию,
     * пока все рабочие потоки не готовы.
     */

    while (simulation.ready_threads < count) {

        pthread_cond_wait(

            &simulation.workers_ready,

            &simulation.mutex
        );
    }

    pthread_mutex_unlock(
        &simulation.mutex
    );

    puts(

        "All workers ready. "
        "Horses are preparing..."
    );

    /*
     * =====================================
     * ОСНОВНОЙ ЦИКЛ СИМУЛЯЦИИ
     * =====================================
     */

    for (;;) {

        /*
         * Выполняем один такт.
         */

        perform_tick(&simulation);

        /*
         * Гонка начинается, когда
         * все лошади готовы.
         */

        if (

            !simulation.started &&

            all_horses_ready(&simulation)

        ) {

            simulation.started = true;

            puts(

                "All horses ready. "
                "Race begins!"
            );
        }

        /*
         * Гонка завершается, когда
         * все участники финишировали
         * или выбыли.
         */

        if (race_finished(&simulation)) {

            break;
        }

        /*
         * Постепенное отображение.
         *
         * Mutex симуляции не удерживается.
         */

        if (delay_ms) {

            delay_tick(delay_ms);
        }
    }

    /*
     * Вывод результатов.
     */

    print_results(&simulation);

    success = 1;

    /*
     * =====================================
     * ОСВОБОЖДЕНИЕ РЕСУРСОВ
     * =====================================
     */

stop:

    stop_workers(

        &simulation,

        threads,

        created
    );

locations_cleanup:

    for (int i = 0;
         i < initialized;
         ++i) {

        location_destroy(

            &simulation.locations[i]
        );
    }

    road_destroy(
        &simulation.road
    );

ready_cleanup:

    pthread_cond_destroy(
        &simulation.workers_ready
    );

step_cleanup:

    pthread_cond_destroy(
        &simulation.step_completed
    );

work_cleanup:

    pthread_cond_destroy(
        &simulation.work_available
    );

mutex_cleanup:

    pthread_mutex_destroy(
        &simulation.mutex
    );

cleanup:

    free(threads);

    free(contexts);

    return success;
}