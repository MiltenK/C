#include "horse_loader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include <errno.h>

#define LINE_CAPACITY 1024
#define INITIAL_CAPACITY 4

/*
 * Преобразование строки
 * в положительное целое число.
 */

static bool positive_int(
    const char *text,
    int *result)
{
    char *end;

    errno = 0;

    long value = strtol(text, &end, 10);

    if (errno == ERANGE ||
        end == text ||
        *end != '\0' ||
        value <= 0 ||
        value > INT_MAX) {

        return false;
    }

    *result = (int)value;

    return true;
}

/*
 * Разделение строки CSV на поля.
 */

static bool split_fields(
    char *line,
    char **fields,
    int count)
{
    fields[0] = line;

    for (int i = 1; i < count; ++i) {

        char *separator =
            strchr(fields[i - 1], ';');

        if (!separator) {
            return false;
        }

        *separator = '\0';

        fields[i] = separator + 1;
    }

    if (strchr(fields[count - 1], ';')) {

        return false;
    }

    for (int i = 0; i < count; ++i) {

        if (!*fields[i]) {
            return false;
        }
    }

    return true;
}

/*
 * Основная функция загрузки лошадей.
 */

Horse *horse_load_csv(
    const char *filename,
    int *count)
{
    if (!filename || !count) {

        return NULL;
    }

    *count = 0;

    FILE *file = fopen(filename, "r");

    if (!file) {

        perror(filename);

        return NULL;
    }

    int capacity = INITIAL_CAPACITY;

    int n = 0;

    Horse *horses = malloc(
        (size_t)capacity *
        sizeof *horses
    );

    if (!horses) {

        fclose(file);

        return NULL;
    }

    char line[LINE_CAPACITY];

    unsigned long line_number = 1;

    /*
     * Читаем заголовок.
     */

    if (!fgets(line, sizeof line, file)) {

        goto invalid;
    }

    if (!strchr(line, '\n') && !feof(file)) {

        goto invalid;
    }

    line[strcspn(line, "\r\n")] = '\0';

    const char *header = line;

    /*
     * Поддержка UTF-8 BOM.
     */

    if (strncmp(header, "\xEF\xBB\xBF", 3) == 0) {

        header += 3;
    }

    if (strcmp(
            header,
            "name;speed;max_stamina;ability;feature"
        ) != 0) {

        fprintf(
            stderr,
            "Expected header: "
            "name;speed;max_stamina;ability;feature\n"
        );

        goto error;
    }

    /*
     * Последовательно читаем строки.
     */

    while (fgets(line, sizeof line, file)) {

        ++line_number;

        if (!strchr(line, '\n') && !feof(file)) {

            goto invalid;
        }

        line[strcspn(line, "\r\n")] = '\0';

        /*
         * Пустые строки пропускаем.
         */

        if (!line[0]) {
            continue;
        }

        char *fields[5];

        int speed;

        int max_stamina;

        HorseAbility ability;

        /*
         * Проверяем поля CSV.
         */

        if (!split_fields(line, fields, 5) ||

            strlen(fields[0]) >=
                HORSE_NAME_CAPACITY ||

            strlen(fields[4]) >=
                HORSE_FEATURE_CAPACITY ||

            !positive_int(fields[1], &speed) ||

            !positive_int(
                fields[2],
                &max_stamina
            ) ||

            !horse_ability_parse(
                fields[3],
                &ability
            )) {

            goto invalid;
        }

        /*
         * Проверка уникальности имени.
         */

        for (int i = 0; i < n; ++i) {

            if (strcmp(
                    horses[i].name,
                    fields[0]
                ) == 0) {

                fprintf(
                    stderr,
                    "Duplicate horse: %s\n",
                    fields[0]
                );

                goto error;
            }
        }

        /*
         * Увеличение динамического массива.
         */

        if (n == capacity) {

            if (capacity > INT_MAX / 2 ||

                (size_t)capacity * 2 >
                SIZE_MAX / sizeof *horses) {

                goto error;
            }

            int next = capacity * 2;

            Horse *resized = realloc(

                horses,

                (size_t)next *
                sizeof *horses
            );

            if (!resized) {
                goto error;
            }

            horses = resized;

            capacity = next;
        }

        /*
         * Инициализация новой лошади.
         */

        horse_init(

            &horses[n++],

            fields[0],

            speed,

            max_stamina,

            ability,

            fields[4]
        );
    }

    if (ferror(file)) {

        goto error;
    }

    /*
     * Минимум две лошади для гонки.
     */

    if (n < 2) {

        fprintf(
            stderr,
            "At least two horses are required\n"
        );

        goto error;
    }

    fclose(file);

    *count = n;

    return horses;

invalid:

    fprintf(
        stderr,
        "Invalid CSV at line %lu\n",
        line_number
    );

error:

    free(horses);

    fclose(file);

    return NULL;
}

void horse_free(Horse *horses)
{
    free(horses);
}