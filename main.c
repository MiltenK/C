#include "horse.h"

#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum { HORSE_COUNT = 3 };

typedef struct {
    const char *name;
    int length;
} Location;

typedef enum {
    PHASE_GATHERING,
    PHASE_RACE
} Phase;

typedef struct {
    Horse *horses;
    size_t horse_count;

    Location meadow;
    Location track;

    pthread_mutex_t mutex;
    pthread_cond_t work_available;
    pthread_cond_t step_completed;

    unsigned long generation;
    size_t completed;
    Phase phase;
    int stop;
} Simulation;

typedef struct {
    Simulation *simulation;
    size_t horse_index;
} WorkerContext;

static void advance_position(int *position, int speed, int limit)
{
    if (*position >= limit) {
        return;
    }

    int remaining = limit - *position;

    if (speed >= remaining) {
        *position = limit;
    } else {
        *position += speed;
    }
}

/* Поток одной лошади: за сигнал главного потока делает один шаг. */
static void *horse_thread(void *argument)
{
    WorkerContext *context = argument;
    Simulation *simulation = context->simulation;
    unsigned long seen_generation = 0;

    pthread_mutex_lock(&simulation->mutex);

    for (;;) {
        while (!simulation->stop &&
               simulation->generation == seen_generation) {
            pthread_cond_wait(&simulation->work_available,
                              &simulation->mutex);
        }

        if (simulation->stop) {
            break;
        }

        seen_generation = simulation->generation;
        Phase phase = simulation->phase;

        pthread_mutex_unlock(&simulation->mutex);

        Horse *horse = &simulation->horses[context->horse_index];

        if (phase == PHASE_GATHERING) {
            advance_position(&horse->staging_position,
                             horse->speed,
                             simulation->meadow.length);
        } else {
            advance_position(&horse->race_position,
                             horse->speed,
                             simulation->track.length);
        }

        pthread_mutex_lock(&simulation->mutex);

        ++simulation->completed;

        if (simulation->completed == simulation->horse_count) {
            pthread_cond_signal(&simulation->step_completed);
        }
    }

    pthread_mutex_unlock(&simulation->mutex);
    return NULL;
}

static int init_synchronization(Simulation *simulation)
{
    int error = pthread_mutex_init(&simulation->mutex, NULL);

    if (error != 0) {
        fprintf(stderr, "Не удалось создать mutex: код %d\n", error);
        return 0;
    }

    error = pthread_cond_init(&simulation->work_available, NULL);

    if (error != 0) {
        fprintf(stderr, "Не удалось создать work condition: код %d\n", error);
        pthread_mutex_destroy(&simulation->mutex);
        return 0;
    }

    error = pthread_cond_init(&simulation->step_completed, NULL);

    if (error != 0) {
        fprintf(stderr, "Не удалось создать step condition: код %d\n", error);
        pthread_cond_destroy(&simulation->work_available);
        pthread_mutex_destroy(&simulation->mutex);
        return 0;
    }

    return 1;
}

static void destroy_synchronization(Simulation *simulation)
{
    pthread_cond_destroy(&simulation->step_completed);
    pthread_cond_destroy(&simulation->work_available);
    pthread_mutex_destroy(&simulation->mutex);
}

static void stop_workers(
    Simulation *simulation,
    pthread_t threads[],
    size_t thread_count)
{
    pthread_mutex_lock(&simulation->mutex);
    simulation->stop = 1;
    pthread_cond_broadcast(&simulation->work_available);
    pthread_mutex_unlock(&simulation->mutex);

    for (size_t i = 0; i < thread_count; ++i) {
        int error = pthread_join(threads[i], NULL);

        if (error != 0) {
            fprintf(stderr, "Не удалось дождаться потока: код %d\n", error);
        }
    }
}

/*
 * Запускает один общий такт, ждёт все потоки и выводит
 * по одной строке на каждую лошадь.
 * Возвращает 1, когда все достигли конца текущей локации.
 */
static int perform_tick(Simulation *simulation, Phase phase, int tick)
{
    pthread_mutex_lock(&simulation->mutex);

    simulation->phase = phase;
    simulation->completed = 0;
    ++simulation->generation; // ++(simulation->generation)


    pthread_cond_broadcast(&simulation->work_available);

    while (simulation->completed < simulation->horse_count) {
        pthread_cond_wait(&simulation->step_completed,
                          &simulation->mutex);
    }

    const Location *location =
        phase == PHASE_GATHERING
            ? &simulation->meadow
            : &simulation->track;

    printf("\n%s — tick %d:\n", location->name, tick);

    int all_arrived = 1;

    for (size_t i = 0; i < simulation->horse_count; ++i) {
        const Horse *horse = &simulation->horses[i];

        int position =
            phase == PHASE_GATHERING
                ? horse->staging_position
                : horse->race_position;

        int arrived = position >= location->length;

        if (!arrived) {
            all_arrived = 0;
        }

        const char *status = "";

        if (arrived) {
            status = phase == PHASE_GATHERING
                         ? " (ready, waiting)"
                         : " (finish)";
        }

        printf("%s | позиция: %d/%d%s\n",
               horse->name,
               position,
               location->length,
               status);
    }

    fflush(stdout);
    pthread_mutex_unlock(&simulation->mutex);

    return all_arrived;
}

static void run_phase(Simulation *simulation, Phase phase)
{
    for (int tick = 1; ; ++tick) {
        if (perform_tick(simulation, phase, tick)) {
            return;
        }
    }
}

int main(void)
{
    Horse horses[HORSE_COUNT];

    horse_init(&horses[0], "Storm", 60, "Сильный рывок");
    horse_init(&horses[1], "Whisp", 80, "Быстрый старт");
    horse_init(&horses[2], "Thunder", 45, "Высокая выносливость");

    const size_t horse_count = sizeof horses / sizeof horses[0];

    for (size_t i = 0; i < horse_count; ++i) {
        if (horses[i].speed <= 0) {
            fprintf(stderr, "Скорость лошади должна быть больше нуля.\n");
            return EXIT_FAILURE;
        }
    }

    Simulation simulation = {0};
    simulation.horses = horses;
    simulation.horse_count = horse_count;
    simulation.meadow = (Location){"Start field", 200};
    simulation.track = (Location){"Track", 1000};

    if (!init_synchronization(&simulation)) {
        return EXIT_FAILURE;
    }

    pthread_t threads[HORSE_COUNT];
    WorkerContext contexts[HORSE_COUNT];
    size_t created_threads = 0;

    for (size_t i = 0; i < horse_count; ++i) {
        contexts[i].simulation = &simulation;
        contexts[i].horse_index = i;

        int error = pthread_create(
            &threads[i],
            NULL,
            horse_thread,
            &contexts[i]);

        if (error != 0) {
            fprintf(stderr, "Не удалось создать поток: код %d\n", error);
            break;
        }

        ++created_threads;
    }

    if (created_threads != horse_count) {
        stop_workers(&simulation, threads, created_threads);
        destroy_synchronization(&simulation);
        return EXIT_FAILURE;
    }

    puts("Horses prepears...");
    run_phase(&simulation, PHASE_GATHERING);

    puts("\nAll horses are ready. Race begins!");
    run_phase(&simulation, PHASE_RACE);

    puts("\nAll horses have finished.");

    stop_workers(&simulation, threads, created_threads);
    destroy_synchronization(&simulation);

    return EXIT_SUCCESS;
}