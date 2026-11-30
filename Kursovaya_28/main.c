#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#endif
#define LINE_SIZE 160

typedef struct {
    int h, m;
    int node;
    int queries;
    int latency;  //тыс.доли миллисекунды
} Event;

enum LineStatus { LINE_ERROR = -2, LINE_INVALID, LINE_END, LINE_OK };
int read_line(FILE* input, char line[LINE_SIZE]);


int main(void)
{
    char line[LINE_SIZE];
    int target;
    if (read_line(stdin, line) != LINE_OK)
        return 1;
    puts(line);

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    puts("Введите одно целое число для поиска, например 118:");
    if (read_line(stdin, line) != LINE_OK || !read_number(line, &target)) {
        puts("Некорректное число запросов.");
        return 1;
    }
    printf("Цель поиска: %d\n", target);

    return 0;
}


int read_line(FILE* input, char line[LINE_SIZE]) //чтение всей физической строки, даже если она не помещается в массив.
{
    int ch, length = 0, invalid = 0;
    while ((ch = fgetc(input)) != '\n' && ch != EOF) {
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
