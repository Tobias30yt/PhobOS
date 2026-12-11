#ifndef SHELL_H
#define SHELL_H

void shell_init(void);
void shell_run(void);
void shell_execute(char *command);
void shell_history_add(const char *command);
int shell_history_count(void);
const char *shell_history_get(int index);
const char *shell_complete(const char *prefix);

#endif
/* Somebody made this format decades ago. We are just here with the consequences. */
