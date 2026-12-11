#ifndef CALCULATOR_H
#define CALCULATOR_H
#include "gd.h"
int calculator_evaluate(const char *expression, double answer, double *value, char error[96]);
void calculator_format(double value, char output[96]);
void calculator_init(void);
int calculator_key(unsigned key);
void calculator_button(unsigned button);
const char *calculator_button_label(unsigned button);
const char *calculator_result(void);
void calculator_input(char output[96], unsigned columns);
unsigned calculator_history_count(void);
const char *calculator_history(unsigned index);
#endif
