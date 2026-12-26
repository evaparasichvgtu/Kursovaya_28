#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <locale.h>
#define INPUT_FILE "input.txt"
#define ARCHIVE_FILE "archive.txt" // имя файла для сохранения обработанных событий
#define MAX_EVENTS 10

typedef struct // структура хранит данные об одном событии сервиса поиска
{
    int h, m;
    int node;
    int queries;
    int latency;  
} Event;

// возможные результаты чтения строки: ошибка чтения (-2), неверная строка (-1), конец ввода (0), успешное чтение (1)
enum LineStatus { LINE_ERROR = -2, LINE_INVALID, LINE_END, LINE_OK };
int read_event(FILE* input, Event* event);
int print_event(FILE* file, const Event* event);
int process_buffer(FILE* file, const Event buffer[], int count, int target, Event* nearest);
int should_archive(int count);
int is_duplicate(const Event* a, const Event* b);
int filter_duplicates(const Event buffer[], int count, Event clean[]);
int find_event(const Event events[], int count, int target);
void sort_events(Event events[], int count);

int main(void)
{
    setlocale(LC_ALL, "RUS");
    setlocale(LC_NUMERIC, "C");

    Event buffer[MAX_EVENTS], event, nearest, best;
    FILE* input;
    FILE* file;

    int target, status, finished = 0, success = 1;
    int count = 0, saved, has_best = 0;

    size_t received = 0, invalid = 0;
    size_t total_saved = 0, duplicates = 0;

    puts("Введите одно целое число для поиска, например 118:");

    if (scanf("%d", &target) != 1 || target < 0)
    {
        puts("Некорректное число запросов.");
        return 1;
    }

    input = fopen(INPUT_FILE, "r");

    if (input == NULL)
    {
        perror("Ошибка открытия входного файла");
        return 1;
    }

    file = fopen(ARCHIVE_FILE, "w");

    if (file == NULL)
    {
        perror("Ошибка открытия архива");
        fclose(input);
        return 1;
    }

    printf("Чтение событий из %s\n", INPUT_FILE);

    while (!finished)
    {
        status = read_event(input, &event);

        if (status == LINE_ERROR)
        {
            perror("Ошибка чтения");
            success = 0;
            break;
        }

        finished = status == LINE_END;

        if (!finished)
        {
            received++;

            if (status == LINE_INVALID)
            {
                invalid++;
                printf("Сообщение %zu пропущено.\n", received);
                continue;
            }

            buffer[count++] = event;

            if (!should_archive(count))
                continue;
        }

        if (count == 0)
            break;

        saved = process_buffer(file, buffer, count, target, &nearest);

        if (saved < 0)
        {
            perror("Ошибка записи");
            success = 0;
            break;
        }

        if (!has_best ||
            abs(nearest.queries - target) < abs(best.queries - target))
        {
            best = nearest;
            has_best = 1;
        }

        total_saved += saved;
        duplicates += count - saved;

        printf("Записано за период: %d\n", saved);
        printf("Ближайшая запись периода: ");

        if (!print_event(stdout, &nearest))
        {
            perror("Ошибка вывода");
            success = 0;
            break;
        }

        count = 0;
    }

    if (fclose(input) != 0)
    {
        perror("Ошибка закрытия входного файла");
        success = 0;
    }

    if (fclose(file) != 0)
    {
        perror("Ошибка закрытия архива");
        success = 0;
    }

    if (!success)
        return 1;

    printf("Архив сохранён в %s\n", ARCHIVE_FILE);
    printf("Получено сообщений: %zu\n", received);
    printf("Некорректных: %zu\n", invalid);
    printf("Записей до фильтрации: %zu\n", received - invalid);
    printf("Удалено дублей: %zu\n", duplicates);
    printf("Всего сохранено записей: %zu\n", total_saved);

    if (has_best)
    {
        printf("Ближайшая к %d за весь ввод: ", target);

        if (!print_event(stdout, &best))
        {
            perror("Ошибка вывода");
            return 1;
        }
    }
    else
    {
        puts("Архив пуст. Записи для поиска отсутствуют.");
    }

    return 0;
}



int read_event(FILE* input, Event* event)
{
    double latency;
    int fields, end;

    fields = fscanf(input, "%2d:%2d %d %d %lf",
        &event->h,
        &event->m,
        &event->node,
        &event->queries,
        &latency);

    if (fields == EOF)
    {
        if (ferror(input))
            return LINE_ERROR;

        return LINE_END;
    }

    // Проверка конца строки
    fscanf(input, "%*[ \t\r]");
    end = fgetc(input);

    if (end != '\n' && end != EOF)
    {
        fscanf(input, "%*[^\n]");
        fgetc(input);

        if (ferror(input))
            return LINE_ERROR;

        return LINE_INVALID;
    }

    if (ferror(input))
        return LINE_ERROR;

    if (fields != 5)
        return LINE_INVALID;

    // Проверка допустимости значений
    if (event->h < 0 || event->h > 23 ||
        event->m < 0 || event->m > 59 ||
        event->node < 0 ||
        event->queries < 0 ||
        !(latency >= 0 && latency <= INT_MAX / 1000.0))
    {
        return LINE_INVALID;
    }

    // Перевод миллисекунд в микросекунды
    event->latency = (int)(latency * 1000.0 + 0.5);

    return LINE_OK;
}

// Проверка заполнения буфера на 90 %
int should_archive(int count)
{
    return count * 100 >= MAX_EVENTS * 90;
}

// Проверка двух событий на совпадение
int is_duplicate(const Event* a, const Event* b)
{
    return a->node == b->node &&
        a->queries == b->queries &&
        abs(a->latency - b->latency) <= 1000;
}

// Удаление дубликатов
int filter_duplicates(const Event buffer[], int count, Event clean[])
{
    int i, j, kept = 0;

    for (i = 0; i < count; i++)
    {
        for (j = 0; j < kept; j++)
        {
            if (is_duplicate(&buffer[i], &clean[j]))
                break;
        }

        if (j == kept)
            clean[kept++] = buffer[i];
    }

    return kept;
}

// Поиск ближайшего события по количеству запросов
int find_event(const Event events[], int count, int target)
{
    int i, best = 0;

    if (count == 0)
        return -1;

    for (i = 1; i < count; i++)
    {
        if (abs(events[i].queries - target) <
            abs(events[best].queries - target))
        {
            best = i;
        }
    }

    return best;
}

// Сортировка событий по времени методом вставок
void sort_events(Event events[], int count)
{
    Event current;
    int i, j, time;

    for (i = 1; i < count; i++)
    {
        current = events[i];
        time = current.h * 60 + current.m;
        j = i;

        while (j > 0 &&
            events[j - 1].h * 60 + events[j - 1].m > time)
        {
            events[j] = events[j - 1];
            j--;
        }

        events[j] = current;
    }
}

// Вывод события в файл или на экран
int print_event(FILE* file, const Event* event)
{
    return fprintf(file, "%02d:%02d %02d %d %d.%03d\n",
        event->h,
        event->m,
        event->node,
        event->queries,
        event->latency / 1000,
        event->latency % 1000) >= 0;
}

// Обработка буфера и запись событий в архив
int process_buffer(FILE* file, const Event buffer[],
    int count, int target, Event* nearest)
{
    Event clean[MAX_EVENTS];
    int i, kept, index;

    if (count == 0)
        return 0;

    kept = filter_duplicates(buffer, count, clean);

    index = find_event(clean, kept, target);
    *nearest = clean[index];

    sort_events(clean, kept);

    for (i = 0; i < kept; i++)
    {
        if (!print_event(file, &clean[i]))
            return -1;
    }

    if (fflush(file) != 0)
        return -1;

    return kept;
}
