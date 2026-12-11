#include "native_runtime.h"
#include <errno.h>
#include <ph_process.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static ph_exit_handler exit_handler;
static void (*exit_callbacks[32])(void);
static unsigned exit_count;
static int exiting;
static char initial_home[] = "HOME=/";
static char initial_path[] = "PATH=/";
static char *initial_environment[] = {initial_home, initial_path, 0};
char **environ = initial_environment;
static size_t environment_count = 2;
static size_t environment_capacity = 2;

static int default_environment_entry(const char *entry) {
    return entry == initial_home || entry == initial_path;
}

static size_t environment_index(const char *name, size_t name_length) {
    for (size_t i = 0; i < environment_count; i++) {
        if (!strncmp(environ[i], name, name_length) && environ[i][name_length] == '=')
            return i;
    }
    return environment_count;
}

char *getenv(const char *name) {
    if (!name)
        return 0;
    size_t length = strlen(name);
    size_t index = environment_index(name, length);
    return index == environment_count ? 0 : environ[index] + length + 1;
}

int setenv(const char *name, const char *value, int overwrite) {
    if (!name || !*name || strchr(name, '=') || !value) {
        errno = EINVAL;
        return -1;
    }
    size_t name_length = strlen(name);
    size_t value_length = strlen(value);
    if (value_length > SIZE_MAX - 2 || name_length > SIZE_MAX - value_length - 2) {
        errno = ENOMEM;
        return -1;
    }
    size_t index = environment_index(name, name_length);
    if (index != environment_count && !overwrite)
        return 0;

    char *entry = malloc(name_length + value_length + 2);
    if (!entry) {
        errno = ENOMEM;
        return -1;
    }
    memcpy(entry, name, name_length);
    entry[name_length] = '=';
    memcpy(entry + name_length + 1, value, value_length + 1);

    if (index == environment_count && environment_count == environment_capacity) {
        if (environment_capacity > SIZE_MAX / 2 / sizeof(*environ)) {
            free(entry);
            errno = ENOMEM;
            return -1;
        }
        size_t capacity = environment_capacity ? environment_capacity * 2 : 4;
        char **expanded = malloc((capacity + 1) * sizeof(*environ));
        if (!expanded) {
            free(entry);
            errno = ENOMEM;
            return -1;
        }
        memcpy(expanded, environ, environment_count * sizeof(*environ));
        expanded[environment_count] = 0;
        if (environ != initial_environment)
            free(environ);
        environ = expanded;
        environment_capacity = capacity;
    }

    if (index == environment_count) {
        environ[environment_count++] = entry;
        environ[environment_count] = 0;
    } else {
        if (!default_environment_entry(environ[index]))
            free(environ[index]);
        environ[index] = entry;
    }
    return 0;
}

int unsetenv(const char *name) {
    if (!name || !*name || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    size_t index = environment_index(name, strlen(name));
    if (index == environment_count)
        return 0;
    if (!default_environment_entry(environ[index]))
        free(environ[index]);
    while (index < environment_count) {
        environ[index] = environ[index + 1];
        index++;
    }
    environment_count--;
    return 0;
}
void ph_sdk_set_exit_handler(ph_exit_handler handler) { exit_handler = handler; }
int atexit(void (*callback)(void)) {
    if (!callback || exit_count == 32 || exiting)
        return -1;
    exit_callbacks[exit_count++] = callback;
    return 0;
}
_Noreturn void _exit(int status) {
    if (exit_handler)
        exit_handler(status);
    __builtin_trap();
}
_Noreturn void exit(int status) {
    if (!exiting) {
        exiting = 1;
        while (exit_count)
            exit_callbacks[--exit_count]();
        fflush(NULL);
    }
    _exit(status);
}
_Noreturn void abort(void) {
    raise(SIGABRT);
    _exit(128 + SIGABRT);
}
