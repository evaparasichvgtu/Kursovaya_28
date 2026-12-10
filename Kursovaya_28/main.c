#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#endif
#define LINE_SIZE 160
#define MAX_EVENTS 10
#define TEMP_NAME_SIZE 48
#define ARCHIVE_FILE "archive.txt"

typedef struct 
{
    int h, m;
    int node;
    int queries;
    int latency;  
} Event;

enum LineStatus { LINE_ERROR = -2, LINE_INVALID, LINE_END, LINE_OK };
int read_line(FILE* input, char line[LINE_SIZE]);
int read_number(const char* text, int* result);
int read_latency(char* text, int* result);
int read_event(const char* line, Event* event);
int print_event(FILE* file, const Event* event);
int process_buffer(FILE* file, const Event buffer[], int count, int target, Event* nearest);
int publish_archive(const char* name);
FILE* open_work_file(char name[TEMP_NAME_SIZE]);
int should_archive(int count);
int is_duplicate(const Event* a, const Event* b);
int filter_duplicates(const Event buffer[], int count, Event clean[]);
int find_event(const Event events[], int count, int target);
void sort_events(Event events[], int count);

int main(int argc, char* argv[])
{
    Event buffer[MAX_EVENTS], event, nearest, best;
    char line[LINE_SIZE], name[TEMP_NAME_SIZE];
    FILE* work;
    int target, status, finished = 0, success = 1;
    int count = 0, saved, has_best = 0;
    size_t received = 0, invalid = 0;
    size_t total_saved = 0, duplicates = 0;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    if (argc > 2)
    {
        printf("Запуск: %s [число_запросов]\n", argv[0]);
        return 1;
    }
    if (argc == 2)
    {
        if (!read_number(argv[1], &target))
        {
            puts("Некорректное число запросов.");
            return 1;
        }
    }
    else
    {
        puts("Введите одно целое число для поиска, например 118:");
        if (read_line(stdin, line) != LINE_OK || !read_number(line, &target))
        {
            puts("Некорректное число запросов.");
            return 1;
        }
    }
    work = open_work_file(name);
    if (work == NULL)
    {
        perror("Ошибка создания рабочего файла");
        return 1;
    }
    puts("Формат: час:минута узел запросы задержка_в_мс. Для завершения введите end.");
    while (!finished)
    {
        status = read_line(stdin, line);
        if (status == LINE_ERROR)
        {
            perror("Ошибка чтения");
            success = 0;
            break;
        }
        finished = status == LINE_END
            || (status == LINE_OK && strcmp(line, "end") == 0);
        if (!finished)
        {
            received++;
            if (status == LINE_INVALID || !read_event(line, &event))
            {
                invalid++;
                printf("Сообщение %zu пропущено: неверный формат или значение.\n",
                    received);
                continue;
            }
            buffer[count++] = event;
            if (!should_archive(count))
                continue;
        }
        if (count == 0)
            break;
        saved = process_buffer(work, buffer, count, target, &nearest);
        if (saved < 0)
        {
            perror("Ошибка записи");
            success = 0;
            break;
        }
        if (!has_best
            || abs(nearest.queries - target) < abs(best.queries - target))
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
    if (fclose(work) != 0)
    {
        perror("Ошибка закрытия рабочего файла");
        success = 0;
    }
    if (!success)
    {
        remove(name);
        return 1;
    }
    if (!publish_archive(name))
    {
        fputs("Не удалось сохранить archive.txt. Проверьте доступ к файлу.\n",
            stderr);
        remove(name);
        return 1;
    }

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

int read_line(FILE* input, char line[LINE_SIZE]) 
{
    int ch, length = 0, invalid = 0;
    while ((ch = fgetc(input)) != '\n' && ch != EOF) 
    {
        if (ch == '\0' || length == LINE_SIZE - 1)
            invalid = 1;
        else
            line[length++] = (char)ch;
    }
    if (ferror(input))
        return LINE_ERROR;
    if (ch == EOF && length == 0 && !invalid)
        return LINE_END;
    while (length > 0 && isspace((unsigned char)line[length - 1]))
        length--;
    line[length] = '\0';
    return invalid ? LINE_INVALID : LINE_OK;
}

int read_number(const char* text, int* result)
{
    long value;
    if (*text == '\0' || text[strspn(text, "0123456789")] != '\0')
        return 0;
    errno = 0;
    value = strtol(text, NULL, 10);
    if (errno == ERANGE || value > INT_MAX)
        return 0;
    *result = (int)value;
    return 1;
}

int read_latency(char* text, int* result)
{
    char* dot = strchr(text, '.');
    int whole, fraction = 0;
    size_t digits;
    if (dot != NULL) {
        *dot = '\0';
        digits = strlen(dot + 1);
        if (digits == 0 || digits > 3 || !read_number(dot + 1, &fraction))
            return 0;
        while (digits < 3) 
        {
            fraction *= 10;
            digits++;
        }
    }
    if (!read_number(text, &whole) || whole > (INT_MAX - fraction) / 1000)
        return 0;
    *result = whole * 1000 + fraction;
    return 1;
}

int read_event(const char* line, Event* event)
{
    char time[LINE_SIZE], node[LINE_SIZE], queries[LINE_SIZE], latency[LINE_SIZE];
    char hours[3], minutes[3], extra;
    Event value;
    if (sscanf(line, "%159s %159s %159s %159s %c", time, node, queries, latency, &extra) != 4)
        return 0;
    if (sscanf(time, "%2[0-9]:%2[0-9]%c", hours, minutes, &extra) != 2)
        return 0;
    if (!read_number(hours, &value.h) || !read_number(minutes, &value.m)
        || value.h > 23 || value.m > 59 || !read_number(node, &value.node)
        || !read_number(queries, &value.queries) || !read_latency(latency, &value.latency))
        return 0;
    *event = value;
    return 1;
}

int should_archive(int count)
{
    return count * 100 >= MAX_EVENTS * 90;
}

int is_duplicate(const Event* a, const Event* b)
{
    return a->node == b->node && a->queries == b->queries
        && abs(a->latency - b->latency) <= 1000;
}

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

int find_event(const Event events[], int count, int target)
{
    int i, best = 0;
    if (count == 0)
        return -1;
    for (i = 1; i < count; i++) {
        if (abs(events[i].queries - target) < abs(events[best].queries - target))
            best = i;
    }
    return best;
}

void sort_events(Event events[], int count)
{
    Event current;
    int i, j, time;
    for (i = 1; i < count; i++) 
    {
        current = events[i];
        time = current.h * 60 + current.m;
        j = i;

        while (j > 0 && events[j - 1].h * 60 + events[j - 1].m > time) 
        {
            events[j] = events[j - 1];
            j--;
        }
        events[j] = current;
    }
}

int print_event(FILE* file, const Event* event)
{
    return fprintf(file, "%02d:%02d %02d %d %d.%03d\n", event->h, event->m,
        event->node, event->queries, event->latency / 1000,
        event->latency % 1000) >= 0;
}

int process_buffer(FILE* file, const Event buffer[], int count, int target, Event* nearest)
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

FILE* open_work_file(char name[TEMP_NAME_SIZE])
{
    FILE* file;
    unsigned int number;
    for (number = 1; number != 0; number++) 
    {
        snprintf(name, TEMP_NAME_SIZE, "archive-%u.tmp", number);
        file = fopen(name, "wx");
        if (file != NULL || errno != EEXIST)
            return file;
    }
    return NULL;
}

int publish_archive(const char* name)
{
#ifdef _WIN32
    return MoveFileExA(name, ARCHIVE_FILE,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(name, ARCHIVE_FILE) == 0;
#endif
}