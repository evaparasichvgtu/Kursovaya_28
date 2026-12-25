#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <locale.h>
#define LINE_SIZE 160
#define MAX_EVENTS 10 // максимальное количество событий в буфере
#define ARCHIVE_FILE "archive.txt" // имя файла для сохранения обработанных событий

typedef struct // структура хранит данные об одном событии сервиса поиска
{
    int h, m;
    int node;
    int queries;
    int latency;  
} Event;

// возможные результаты чтения строки: ошибка чтения (-2), неверная строка (-1), конец ввода (0), успешное чтение (1)
enum LineStatus { LINE_ERROR = -2, LINE_INVALID, LINE_END, LINE_OK }; 
int read_line(FILE* input, char line[LINE_SIZE]);
int read_number(const char* text, int* result);
int read_latency(char* text, int* result);
int read_event(const char* line, Event* event);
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
    // массив buffer хранит события текущего периода, а event хранит очередное событие
    // в nearest записывается ближайшее событие периода, в best сохраняется лучшее за весь ввод
    Event buffer[MAX_EVENTS], event, nearest, best;
    char line[LINE_SIZE];   // массив line хранит введённую строку
    FILE* file;     

    // в target хранится искомое число запросов, в status хранится результат чтения строки
    // флаг finished становится равным 1 при завершении ввода
    // флаг success сбрасывается в 0 при ошибке чтения, записи, вывода или закрытия файла

    int target, status, finished = 0, success = 1;

    // счётчик count показывает, сколько событий находится в буфере
    // в saved хранится число записанных за период событий или -1 при ошибке
    // флаг has_best показывает, есть ли уже найденная запись в best

    int count = 0, saved, has_best = 0;

    // счётчик received учитывает все сообщения, а invalid только некорректные
    size_t received = 0, invalid = 0;
    // счётчик total_saved хранит число записанных событий, duplicates считает удалённые дубли
    size_t total_saved = 0, duplicates = 0;
    puts("Введите одно целое число для поиска, например 118:");
    if (read_line(stdin, line) != LINE_OK || !read_number(line, &target)) // передаём адрес target, чтобы read_number могла записать туда число
    {
        puts("Некорректное число запросов.");
        return 1;
    }

    file = fopen(ARCHIVE_FILE, "w"); 

    if (file == NULL)
    {
        perror("Ошибка открытия архива");
        return 1;
    }
    puts("Формат: час:минута узел запросы задержка_в_мс (например: 10:08 02 120 15.5). Для завершения введите end.");

    while (!finished)
    {
        status = read_line(stdin, line);

        if (status == LINE_ERROR)
        {
            perror("Ошибка чтения");
            success = 0;
            break;
        }

        finished = status == LINE_END // ввод завершается при достижении конца потока или при вводе команды end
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

            buffer[count++] = event; // сначала записываем событие в buffer[count], затем увеличиваем count на 1

            if (!should_archive(count)) // если буфер заполнен менее чем на 90 %, переходим к следующей строке
                continue;
        }

        if (count == 0) // при завершении ввода обрабатываем остаток буфера, если в нём есть события
            break;

        // передаём адрес nearest, чтобы получить ближайшую запись текущего периода
        saved = process_buffer(file, buffer, count, target, &nearest);

        if (saved < 0)
        {
            perror("Ошибка записи");
            success = 0;
            break;
        }

        // первую найденную запись сохраняем сразу
        // при равном отклонении от цели оставляем запись, которая поступила раньше
        if (!has_best
            || abs(nearest.queries - target) < abs(best.queries - target))
        {
            best = nearest;
            has_best = 1;
        }

        total_saved += saved;
        // разность между числом событий до и после фильтрации даёт число дублей за период
        duplicates += count - saved;

        printf("Записано за период: %d\n", saved);
        printf("Ближайшая запись периода: ");

        if (!print_event(stdout, &nearest))
        {
            perror("Ошибка вывода");
            success = 0;
            break;
        }

        count = 0; // начинаем следующий период с нулевого количества записей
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

// читает одну строку и удаляет пробельные символы в конце
// принимает поток input и массив line, в который записывает строку
// возвращает один из четырёх статусов перечисления LineStatus
int read_line(FILE* input, char line[LINE_SIZE]) 
{
    // переменная ch хранит код прочитанного символа или EOF
    // счётчик length хранит число записанных символов
    // флаг invalid отмечает слишком длинную строку или строку с нулевым символом
    int ch, length = 0, invalid = 0;
    while ((ch = fgetc(input)) != '\n' && ch != EOF) // даже неверную строку дочитываем до конца, чтобы её остаток не стал новым сообщением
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

// преобразует строку цифр в неотрицательное целое число
// принимает строку text и указатель result на переменную для записи числа
int read_number(const char* text, int* result)
{
    int value = 0;  // переменная value хранит число, составленное из уже обработанных цифр
    int i, digit; // индекс i задаёт позицию символа в строке, digit хранит значение очередной цифры

    if (text[0] == '\0')
        return 0;

    for (i = 0; text[i] != '\0'; i++)
    {
        if (text[i] < '0' || text[i] > '9')
            return 0;

        digit = text[i] - '0';

        if (value > (INT_MAX - digit) / 10) // проверяем заранее, поместится ли результат умножения и сложения в тип int
            return 0;

        value = value * 10 + digit;
    }

    *result = value;

    return 1;
}

// переводит задержку из миллисекунд в целое число микросекунд
// принимает изменяемую строку text и указатель result для записи результата
int read_latency(char* text, int* result)
{
    char* dot = strchr(text, '.'); // указатель dot указывает на первую точку в строке или равен NULL, если точки нет
    int whole, fraction = 0; // переменная whole хранит целую часть, а fraction хранит цифры дробной части как число
    size_t digits; // переменная digits хранит количество цифр после точки
    if (dot != NULL) {
        *dot = '\0'; 
        digits = strlen(dot + 1);
        if (digits == 0 || digits > 3 || !read_number(dot + 1, &fraction))
            return 0;
        while (digits < 3) // дополняем дробную часть нулями справа до трёх разрядов, например 5 превращается в 500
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

// разбирает строку сообщения и проверяет время, номер узла, число запросов и задержку
// принимает строку line и указатель event на структуру для записи проверенных данных
int read_event(const char* line, Event* event)
{
    char time[LINE_SIZE], node[LINE_SIZE], queries[LINE_SIZE], latency[LINE_SIZE]; 
    char hours[3], minutes[3], extra; // переменная extra помогает обнаружить лишнее поле или символ после времени
    Event value; // временная структура value копируется в *event только после успешной проверки всех полей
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

int should_archive(int count) // проверяет, заполнен ли буфер хотя бы на 90 %
{
    return count * 100 >= MAX_EVENTS * 90;
}

int is_duplicate(const Event* a, const Event* b) // проверяет, являются ли два события дубликатами
{
    return a->node == b->node && a->queries == b->queries
        && abs(a->latency - b->latency) <= 1000;
}

// удаляет повторные события в пределах одного периода
// принимает массив buffer с исходными событиями, их количество count и массив clean, в который записывает оставленные события
// возвращает количество записей в clean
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

// находит событие с минимальным отклонением числа запросов от заданного значения
// принимает массив events, количество событий count и искомое число запросов target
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

// сортирует события по возрастанию времени методом вставок
// принимает массив events и количество событий count
// изменяет порядок записей в самом массиве и ничего не возвращает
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

// выводит одну запись на экран или в архив
// принимает поток вывода file и указатель event на выводимое событие
int print_event(FILE* file, const Event* event)
{
    return fprintf(file, "%02d:%02d %02d %d %d.%03d\n", event->h, event->m,
        event->node, event->queries, event->latency / 1000,
        event->latency % 1000) >= 0;
}

// обрабатывает один период и записывает события в архив
// принимает поток file для записи, массив buffer и количество событий count
// параметр target задаёт искомое число запросов
// по адресу nearest сохраняет копию ближайшего события периода
// возвращает число сохранённых записей, 0 при пустом буфере или -1 при ошибке записи
int process_buffer(FILE* file, const Event buffer[], int count, int target, Event* nearest)
{
    Event clean[MAX_EVENTS]; // массив clean хранит события текущего периода после удаления дублей
    int i, kept, index; // в kept хранится число оставленных событий, в index хранится индекс ближайшего события в clean
    if (count == 0)
        return 0;
    kept = filter_duplicates(buffer, count, clean);
    index = find_event(clean, kept, target);
    *nearest = clean[index];  // копируем событие до сортировки, так как после неё по этому индексу может оказаться другая запись
    sort_events(clean, kept);
    for (i = 0; i < kept; i++) 
    {
        if (!print_event(file, &clean[i]))
            return -1;
    }
    if (fflush(file) != 0) // передаём накопленные в потоке данные на запись и проверяем результат
        return -1;
    return kept;
}
