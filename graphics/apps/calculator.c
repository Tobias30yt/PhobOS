#include "calculator.h"
#include "keyboard.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define VALUE_LIMIT 1000000000000.0
#define INPUT_LIMIT 95
typedef struct { const char *p; double answer; unsigned depth; const char *error; } Parser;
static void space(Parser *p) { while (*p->p == ' ' || *p->p == '\t') p->p++; }
static double bounded(Parser *p, double value) {
    if (value != value || value > VALUE_LIMIT || value < -VALUE_LIMIT) {
        p->error = "Result out of range (+/- 1 trillion).";
        return 0;
    }
    return value;
}
static double expression(Parser *p);
static double factor(Parser *p) {
    space(p);
    if (p->error) return 0;
    if (++p->depth > 16) { p->error = "Too many nested parentheses or signs."; p->depth--; return 0; }
    double value = 0;
    if (*p->p == '+' || *p->p == '-') {
        int negative = *p->p++ == '-';
        value = factor(p);
        if (negative) value = -value;
    } else if (*p->p == '(') {
        p->p++;
        value = expression(p);
        space(p);
        if (*p->p == ')') p->p++;
        else p->error = "Missing closing parenthesis.";
    } else if (p->p[0] == 'a' && p->p[1] == 'n' && p->p[2] == 's') {
        p->p += 3;
        value = p->answer;
    } else {
        unsigned digits = 0;
        while (*p->p >= '0' && *p->p <= '9') {
            value = bounded(p, value * 10 + (*p->p++ - '0'));
            digits++;
        }
        if (*p->p == '.' || *p->p == ',') {
            p->p++;
            double place = .1;
            while (*p->p >= '0' && *p->p <= '9') {
                value += (*p->p++ - '0') * place;
                place *= .1;
                digits++;
            }
        }
        if (!digits) p->error = "Expected a number, ans or parentheses.";
    }
    p->depth--;
    return bounded(p, value);
}
static double term(Parser *p) {
    double value = factor(p);
    space(p);
    while (!p->error && (*p->p == '*' || *p->p == '/')) {
        char op = *p->p++;
        double rhs = factor(p);
        if (op == '/' && rhs == 0) { p->error = "Cannot divide by zero."; return 0; }
        value = bounded(p, op == '*' ? value * rhs : value / rhs);
        space(p);
    }
    return value;
}
static double expression(Parser *p) {
    double value = term(p);
    space(p);
    while (!p->error && (*p->p == '+' || *p->p == '-')) {
        char op = *p->p++;
        double rhs = term(p);
        value = bounded(p, op == '+' ? value + rhs : value - rhs);
        space(p);
    }
    return value;
}
int calculator_evaluate(const char *input, double answer, double *value, char error[96]) {
    if (!input || !value || !error) return -1;
    unsigned n = 0;
    while (input[n] && n <= INPUT_LIMIT) n++;
    if (n > INPUT_LIMIT) { snprintf(error, 96, "Expression is too long."); return -1; }
    Parser parser = {.p = input, .answer = answer};
    double result = expression(&parser);
    space(&parser);
    if (!parser.error && *parser.p) parser.error = "Unexpected character or missing operator.";
    snprintf(error, 96, "%s", parser.error ? parser.error : "");
    if (parser.error) return -1;
    *value = result;
    return 0;
}
void calculator_format(double value, char output[96]) {
    if (value != value || value > VALUE_LIMIT || value < -VALUE_LIMIT) {
        snprintf(output, 96, "Out of range"); return;
    }
    int negative = value < 0;
    if (negative) value = -value;
    /* Scale only the fractional part: multiplying a large integer by 1e6
     * would introduce spurious decimal digits through binary rounding. */
    uint64_t whole = (uint64_t)value;
    unsigned fraction = (unsigned)((value - (double)whole) * 1000000.0 + .5);
    if (fraction == 1000000) { whole++; fraction = 0; }
    if (!whole && !fraction) negative = 0;
    if (fraction) {
        snprintf(output, 96, "%s%llu.%06u", negative ? "-" : "",
                 (unsigned long long)whole, fraction);
        unsigned n = strlen(output);
        while (n && output[n - 1] == '0') output[--n] = 0;
    } else snprintf(output, 96, "%s%llu", negative ? "-" : "",
                    (unsigned long long)whole);
}

static char input[INPUT_LIMIT + 1], result[96], history[12][96];
static unsigned length, cursor, history_count;
static double answer;
static int completed;
static const char *buttons[] = {
    "C", "Back", "(", ")", "7", "8", "9", "/", "4", "5", "6", "*",
    "1", "2", "3", "-", "0", ".", "ans", "+", "="
};
void calculator_init(void) {
    input[0] = 0; length = cursor = history_count = 0; answer = 0; completed = 0;
    snprintf(result, sizeof(result), "Ready");
}
static void clear(void) {
    length = cursor = 0; input[0] = 0; completed = 0;
    snprintf(result, sizeof(result), "Ready");
}
int calculator_key(unsigned key) {
    if (key == '\n' || key == '\r' || key == '=') {
        double value;
        if (!length) return 1;
        if (calculator_evaluate(input, answer, &value, result)) { completed = 0; return 1; }
        answer = value;
        calculator_format(value, result);
        if (history_count == 12) { memmove(history, history + 1, 11 * sizeof(history[0])); history_count--; }
        snprintf(history[history_count++], 96, "%.54s = %.35s", input, result);
        completed = 1;
        return 1;
    }
    if (key == 'c' || key == 'C') { clear(); return 1; }
    if (key == KEY_LEFT || key == KEY_RIGHT || key == KEY_HOME || key == KEY_END) {
        completed = 0;
        if (key == KEY_LEFT && cursor) cursor--;
        if (key == KEY_RIGHT && cursor < length) cursor++;
        if (key == KEY_HOME) cursor = 0;
        if (key == KEY_END) cursor = length;
        return 1;
    }
    if (key == 8 || key == KEY_DELETE) {
        completed = 0;
        if (key == 8 && cursor) {
            memmove(input + cursor - 1, input + cursor, length - cursor + 1); cursor--; length--;
        } else if (key == KEY_DELETE && cursor < length) {
            memmove(input + cursor, input + cursor + 1, length - cursor); length--;
        }
        return 1;
    }
    if (key >= 32 && key < 127) {
        if (completed) {
            if (key == '+' || key == '-' || key == '*' || key == '/') {
                memcpy(input, "ans", 4); length = cursor = 3;
            } else { length = cursor = 0; input[0] = 0; }
            completed = 0;
        }
        if (length == INPUT_LIMIT) snprintf(result, 96, "Expression limit: 95 characters.");
        else {
            memmove(input + cursor + 1, input + cursor, length - cursor + 1);
            input[cursor++] = (char)key; length++;
        }
        return 1;
    }
    return 0;
}
void calculator_button(unsigned button) {
    if (button >= sizeof(buttons) / sizeof(buttons[0])) return;
    if (button == 1) { calculator_key(8); return; }
    const char *s = buttons[button];
    while (*s) calculator_key((unsigned char)*s++);
}
const char *calculator_button_label(unsigned button) {
    return button < sizeof(buttons) / sizeof(buttons[0]) ? buttons[button] : "";
}
const char *calculator_result(void) { return result; }
void calculator_input(char output[96], unsigned columns) {
    if (columns > 94) columns = 94;
    if (columns < 2) columns = 2;
    unsigned start = cursor >= columns ? cursor - columns + 1 : 0, n = 0;
    for (unsigned i = start; i <= length && n < columns; i++) {
        if (i == cursor) output[n++] = '|';
        if (i < length && n < columns) output[n++] = input[i];
    }
    output[n] = 0;
}
unsigned calculator_history_count(void) { return history_count; }
const char *calculator_history(unsigned index) { return index < history_count ? history[index] : ""; }
