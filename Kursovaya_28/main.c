#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <ctype.h>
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
    if (read_line(stdin, line) != LINE_OK)
        return 1;
    puts(line);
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