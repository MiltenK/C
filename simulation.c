#include "simulation.h"
#include "location.h"
#include "weather.h"
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>

/* Настройки локаций. */
#define TICK_DELAY_MS 1000
#define MEADOW_LENGTH 200
#define FOOTHILL_LENGTH 300
#define MOUNTAIN_LENGTH 450
#define SWAMP_LENGTH 250


#define MOUNTAIN_LIMIT 10

#define SWAMP_SPEED_PERCENT 60
#define SWAMP_FATIGUE_LIMIT 70

/*
 * Общая структура симуляции.
 */

typedef struct {
    Horse *horses;

    int count;
    int completed;

    Location locations[LOCATION_COUNT];

    Weather foothill_weather;
    Weather swamp_weather;

    pthread_mutex_t mutex;

    pthread_cond_t work_available;
    pthread_cond_t step_completed;

    unsigned long generation;

    bool stop;
    bool started;

} Simulation;

/*
 * Контекст отдельного потока.
 */

typedef struct {
    Simulation *simulation;
    Horse *horse;

} WorkerContext;

/*
 * Завершение гонки для конкретной лошади.
 */

static void terminate_horse(Simulation *simulation,
                            Horse *horse,
                            HorseStatus status)
{
    Location *location =
        &simulation->locations[horse->location_index];

    location_leave(horse, location);

    horse->location_index = -1;
    horse->status = status;
}

/*
 * Расчёт эффективной скорости.
 */

static int calculate_speed(const Simulation *simulation,
                           const Horse *horse,
                           const Location *location)
{
    int percent = 100;

    switch (location->type) {

        case MEADOW:
            percent = 100;
            break;

        case FOOTHILL:
            percent = weather_percent(
                simulation->foothill_weather
            );
            break;

        case MOUNTAIN:
            percent = 100;
            break;

        case SWAMP:

            /*
             * Постоянный дебаф болота: -40%.
             * Дополнительно учитываем погоду.
             */

            percent =
                SWAMP_SPEED_PERCENT *
                weather_percent(simulation->swamp_weather)
                / 100;

            break;

        default:
            break;
    }

    int speed = (int)(
        (int64_t)horse->speed * percent / 100
    );

    /* Не позволяем скорости стать нулевой. */

    if (speed < 1) {
        speed = 1;
    }

    return speed;
}

/*
 * Выполнение одного такта одной лошадью.
 */

static void horse_step(Simulation *simulation,
                       Horse *horse)
{
    /*
     * Лошадь уже завершила гонку
     * или считается потерянной.
     */

    if (horse->status == LOST ||
        horse->status == FINISHED) {
        return;
    }

    Location *location =
        &simulation->locations[horse->location_index];

    /*
     * Проверяем, достигла ли лошадь
     * конца текущей локации.
     */

    if (horse->position >= location->length) {

        /*
         * Луга: ждём готовности всех лошадей.
         */

        if (location->type == MEADOW &&
            !simulation->started) {

            horse->status = READY;

            horse_rest(horse);

            return;
        }

        /*
         * Болото — последняя локация.
         */

        if (location->type == SWAMP) {

            terminate_horse(
                simulation,
                horse,
                FINISHED
            );

            return;
        }

        /*
         * Определяем следующую локацию.
         */

        Location *next_location =
            &simulation->locations[
                horse->location_index + 1
            ];

        /*
         * Проверка усталости перед болотом.
         */

        if (next_location->type == SWAMP &&
            horse->fatigue > SWAMP_FATIGUE_LIMIT) {

            terminate_horse(
                simulation,
                horse,
                LOST
            );

            return;
        }

        /*
         * Пытаемся войти в следующую локацию.
         */

        int result = location_enter(
            horse,
            next_location
        );

        /*
         * Если локация заполнена,
         * лошадь остаётся в текущей.
         */

        if (result != LOCATION_OK) {

            horse->status = WAITING;

            horse_rest(horse);

            return;
        }

        /*
         * Вход успешен.
         * Покидаем предыдущую локацию.
         */

        location_leave(horse, location);

        ++horse->location_index;

        horse->position = 0;

        location = next_location;
    }

    horse->status = MOVING;

    /*
     * Проверяем время пребывания на горе.
     */

    if (location->type == MOUNTAIN) {

        ++horse->mountain_ticks;

        if (horse->mountain_ticks > MOUNTAIN_LIMIT) {

            terminate_horse(
                simulation,
                horse,
                LOST
            );

            return;
        }
    }

    /*
     * Рассчитываем скорость с учётом
     * текущей локации и погоды.
     */

    int speed = calculate_speed(
        simulation,
        horse,
        location
    );

    /*
     * Перемещаем лошадь.
     * Усталость увеличивается внутри horse_move().
     */

    horse_move(
        horse,
        speed,
        location->length
    );

    /*
     * Проверяем достижение конца локации.
     */

    if (horse->position == location->length) {

        if (location->type == MEADOW) {
            horse->status = READY;
        }

        if (location->type == SWAMP) {

            terminate_horse(
                simulation,
                horse,
                FINISHED
            );
        }
    }
}

/*
 * Функция отдельного потока лошади.
 */

static void *horse_thread(void *argument)
{
    WorkerContext *context = argument;

    Simulation *simulation = context->simulation;
    Horse *horse = context->horse;

    unsigned long seen_generation = 0;

    pthread_mutex_lock(&simulation->mutex);

    for (;;) {

        /*
         * Ожидаем начала нового такта.
         */

        while (!simulation->stop &&
               simulation->generation == seen_generation) {

            pthread_cond_wait(
                &simulation->work_available,
                &simulation->mutex
            );
        }

        if (simulation->stop) {
            break;
        }

        seen_generation = simulation->generation;

        /*
         * Освобождаем общий mutex.
         * Лошади выполняют шаг параллельно.
         */

        pthread_mutex_unlock(&simulation->mutex);

        horse_step(simulation, horse);

        /*
         * Сообщаем главному потоку,
         * что такт завершён.
         */

        pthread_mutex_lock(&simulation->mutex);

        ++simulation->completed;

        if (simulation->completed == simulation->count) {

            pthread_cond_signal(
                &simulation->step_completed
            );
        }
    }

    pthread_mutex_unlock(&simulation->mutex);

    return NULL;
}

/*
 * Получение текстового состояния лошади.
 */

static const char *status_name(HorseStatus status)
{
    switch (status) {

        case MOVING:
            return "MOVING";

        case READY:
            return "READY";

        case WAITING:
            return "WAITING";

        case FINISHED:
            return "FINISHED";

        case LOST:
            return "LOST";

        default:
            return "UNKNOWN";
    }
}

/*
 * Вывод состояния всех лошадей и локаций.
 */

static void print_simulation(const Simulation *simulation,
                             unsigned long tick)
{
    printf("\n====================================\n");
    printf("Tick %lu\n", tick);
    printf("====================================\n");

    for (int i = 0; i < simulation->count; ++i) {

        const Horse *horse = &simulation->horses[i];

        const char *location_name = "-";

        if (horse->location_index >= 0) {

            location_name =
                simulation->locations[
                    horse->location_index
                ].name;
        }

        printf(
            "%-8s | %-8s | %-10s | "
            "Position: %3d | Fatigue: %3d%% | "
            "Mountain ticks: %d\n",

            horse->name,
            status_name(horse->status),
            location_name,
            horse->position,
            horse->fatigue,
            horse->mountain_ticks
        );
    }

    printf("\nLocations:\n");

    for (int i = 0; i < LOCATION_COUNT; ++i) {

        const Location *location =
            &simulation->locations[i];

        printf(
            "%-10s | Horses: %d/%d | Full: %s\n",

            location->name,
            location->horse_count,
            location->capacity,
            location->is_full ? "true" : "false"
        );
    }

    printf(
        "\nWeather: Foothill = %s | Swamp = %s\n",

        weather_name(simulation->foothill_weather),
        weather_name(simulation->swamp_weather)
    );

    fflush(stdout);
}

/*
 * Выполнение одного общего такта.
 */

static void perform_tick(Simulation *simulation,
                         unsigned long tick)
{
    pthread_mutex_lock(&simulation->mutex);

    simulation->completed = 0;

    ++simulation->generation;

    /*
     * Пробуждаем все потоки лошадей.
     */

    pthread_cond_broadcast(
        &simulation->work_available
    );

    /*
     * Ожидаем завершения всех потоков.
     */

    while (simulation->completed < simulation->count) {

        pthread_cond_wait(
            &simulation->step_completed,
            &simulation->mutex
        );
    }

    /*
     * Все потоки завершили текущий такт.
     * Теперь можно безопасно читать их состояние.
     */

    print_simulation(simulation, tick);

    pthread_mutex_unlock(&simulation->mutex);
}

/*
 * Проверка готовности всех лошадей.
 */

static bool all_horses_ready(const Simulation *simulation)
{
    for (int i = 0; i < simulation->count; ++i) {

        if (simulation->horses[i].status != READY) {
            return false;
        }
    }

    return true;
}

/*
 * Проверка завершения гонки.
 */

static bool race_finished(const Simulation *simulation)
{
    for (int i = 0; i < simulation->count; ++i) {

        HorseStatus status =
            simulation->horses[i].status;

        if (status != FINISHED && status != LOST) {
            return false;
        }
    }

    return true;
}

/*
 * Остановка всех созданных потоков.
 */

static void stop_workers(Simulation *simulation,
                         pthread_t *threads,
                         int thread_count)
{
    pthread_mutex_lock(&simulation->mutex);

    simulation->stop = true;

    pthread_cond_broadcast(
        &simulation->work_available
    );

    pthread_mutex_unlock(&simulation->mutex);

    for (int i = 0; i < thread_count; ++i) {

        pthread_join(threads[i], NULL);
    }
}

/*
 * Запуск всей симуляции.
 */

int simulation_run(Horse *horses,
                   int count,
                   unsigned seed)
{
    if (horses == NULL || count < 2) {
        return 0;
    }

    for (int i = 0; i < count; ++i) {

        if (horses[i].speed <= 0) {

            fprintf(stderr, "Invalid horse speed\n");

            return 0;
        }
    }

    Simulation simulation = {0};

    simulation.horses = horses;
    simulation.count = count;

    simulation.started = false;
    simulation.stop = false;

    int initialized_locations = 0;
    int created_threads = 0;

    int success = 0;

    /*
     * Выделяем память для потоков и контекстов.
     */

    pthread_t *threads = calloc(
        (size_t)count,
        sizeof *threads
    );

    WorkerContext *contexts = calloc(
        (size_t)count,
        sizeof *contexts
    );

    if (threads == NULL || contexts == NULL) {
        goto cleanup;
    }

    /*
     * Инициализация синхронизации.
     */

    if (pthread_mutex_init(
            &simulation.mutex,
            NULL) != 0) {

        goto cleanup;
    }

    if (pthread_cond_init(
            &simulation.work_available,
            NULL) != 0) {

        goto mutex_cleanup;
    }

    if (pthread_cond_init(
            &simulation.step_completed,
            NULL) != 0) {

        goto work_cleanup;
    }

    /*
     * Параметры всех локаций.
     */

    const char *names[LOCATION_COUNT] = {
        "Meadow",
        "Foothill",
        "Mountain",
        "Swamp"
    };

    int lengths[LOCATION_COUNT] = {
        MEADOW_LENGTH,
        FOOTHILL_LENGTH,
        MOUNTAIN_LENGTH,
        SWAMP_LENGTH
    };

    /*
     * Создаём все четыре локации.
     */

    for (int i = 0; i < LOCATION_COUNT; ++i) {

        int capacity = count;

        /*
         * На горе может находиться
         * максимум половина лошадей.
         */

        if (i == MOUNTAIN) {
            capacity = count / 2;
        }

        if (!location_init(
                &simulation.locations[i],
                names[i],
                (LocationType)i,
                lengths[i],
                capacity)) {

            goto locations_cleanup;
        }

        ++initialized_locations;
    }

    /*
     * Генерируем независимую погоду
     * для предгорья и болота.
     */

    srand(seed);

    simulation.foothill_weather = weather_random();

    simulation.swamp_weather = weather_random();

    printf("Simulation seed: %u\n", seed);

    printf(
        "Foothill weather: %s\n",
        weather_name(simulation.foothill_weather)
    );

    printf(
        "Swamp weather: %s\n",
        weather_name(simulation.swamp_weather)
    );

    /*
     * Помещаем всех лошадей на стартовый луг
     * и создаём отдельный поток для каждой.
     */

    for (int i = 0; i < count; ++i) {

        if (location_enter(
                &horses[i],
                &simulation.locations[MEADOW])
                != LOCATION_OK) {

            goto stop;
        }

        horses[i].location_index = MEADOW;

        contexts[i].simulation = &simulation;
        contexts[i].horse = &horses[i];

        int error = pthread_create(
            &threads[i],
            NULL,
            horse_thread,
            &contexts[i]
        );

        if (error != 0) {

            fprintf(
                stderr,
                "Thread creation error: %d\n",
                error
            );

            goto stop;
        }

        ++created_threads;
    }

    puts("\nHorses are preparing...");

    /*
     * Основной цикл симуляции.
     */

  for (unsigned long tick = 1; ; ++tick) {

    perform_tick(&simulation, tick);

    if (!simulation.started &&
        all_horses_ready(&simulation)) {

        simulation.started = true;

        puts("\nAll horses are ready!");
        puts("Race begins!");
    }

    if (race_finished(&simulation)) {
        break;
    }

    Sleep(TICK_DELAY_MS);
}

    /*
     * Итоговые результаты.
     */

    puts("\n====================================");
    puts("RACE RESULTS");
    puts("====================================");

    int finished_count = 0;
    int lost_count = 0;

    for (int i = 0; i < count; ++i) {

        printf(
            "%s: %s\n",
            horses[i].name,
            status_name(horses[i].status)
        );

        if (horses[i].status == FINISHED) {
            ++finished_count;
        }

        if (horses[i].status == LOST) {
            ++lost_count;
        }
    }

    printf("\nFinished horses: %d\n", finished_count);
    printf("Lost horses: %d\n", lost_count);

    success = 1;

    /*
     * Освобождение ресурсов.
     */

stop:

    stop_workers(
        &simulation,
        threads,
        created_threads
    );

locations_cleanup:

    for (int i = 0; i < initialized_locations; ++i) {

        location_destroy(
            &simulation.locations[i]
        );
    }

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