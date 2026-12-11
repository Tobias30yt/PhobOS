#include "shell.h"
#include "console.h"
#include "diagnostics.h"
#include "fat32.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "io.h"
#include "keyboard.h"
#include "memory.h"
#include "network.h"
#include "shell_commands.h"
#include "timer.h"

#define INPUT_SIZE 128
#define HISTORY_SIZE 32

static char input[INPUT_SIZE];

static int input_length;
static int input_cursor;
static int rendered_length;

static int prompt_column;
static int prompt_row;

static char history[HISTORY_SIZE][INPUT_SIZE];
static char history_draft[INPUT_SIZE];

static int history_count;
static int history_position;

// ========================================
// String utilities
// ========================================

static int string_equals(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b)
            return 0;

        a++;
        b++;
    }

    return *a == *b;
}

static int string_length(const char *text) {
    int length = 0;

    while (text[length])
        length++;

    return length;
}

static void string_copy(char *dest, const char *source) {
    int i = 0;

    while (i < INPUT_SIZE - 1 && source[i]) {
        dest[i] = source[i];
        i++;
    }

    dest[i] = '\0';
}

// ========================================
// Command history
// ========================================

void shell_history_add(const char *command) {
    if (!*command)
        return;

    if (history_count > 0 && string_equals(history[history_count - 1], command)) {
        return;
    }

    if (history_count >= HISTORY_SIZE) {
        for (int i = 1; i < HISTORY_SIZE; i++) {
            string_copy(history[i - 1], history[i]);
        }

        history_count--;
    }

    string_copy(history[history_count], command);

    history_count++;
}

// ========================================
// Prompt and input rendering
// ========================================

static void shell_prompt(void) {
    console_set_color(CONSOLE_WHITE);
    console_write("PhobOS> ");

    console_get_position(&prompt_column, &prompt_row);

    rendered_length = 0;
}

static int input_limit(void) {
    int limit = console_get_columns() - prompt_column - 1;

    if (limit > INPUT_SIZE - 1)
        limit = INPUT_SIZE - 1;

    return limit > 0 ? limit : 0;
}

static void render_input(void) {
    framebuffer_begin();
    console_cursor_hide();

    console_set_position(prompt_column, prompt_row);

    console_write(input);

    for (int i = input_length; i < rendered_length; i++) {
        console_putchar(' ');
    }

    rendered_length = input_length;

    console_set_position(prompt_column + input_cursor, prompt_row);

    console_cursor_show();
    framebuffer_present();
}

static void load_input(const char *text) {
    string_copy(input, text);

    input_length = string_length(input);

    if (input_length > input_limit())
        input_length = input_limit();

    input[input_length] = '\0';

    input_cursor = input_length;

    render_input();
}

static void history_up(void) {
    if (history_count == 0)
        return;

    if (history_position == history_count)
        string_copy(history_draft, input);

    if (history_position > 0) {
        history_position--;

        load_input(history[history_position]);
    }
}

static void history_down(void) {
    if (history_position >= history_count)
        return;

    history_position++;

    if (history_position == history_count)
        load_input(history_draft);
    else
        load_input(history[history_position]);
}

// ========================================
// Input editing
// ========================================

static void insert_character(char character) {
    if (input_length >= input_limit())
        return;

    for (int i = input_length; i >= input_cursor; i--) {
        input[i + 1] = input[i];
    }

    input[input_cursor] = character;

    input_cursor++;
    input_length++;

    render_input();
}

static void delete_character(void) {
    if (input_cursor >= input_length)
        return;

    for (int i = input_cursor; i < input_length; i++) {
        input[i] = input[i + 1];
    }

    input_length--;

    render_input();
}

static void backspace_character(void) {
    if (input_cursor <= 0)
        return;

    input_cursor--;

    delete_character();
}

// ========================================
// Commands
// ========================================

void shell_print_history(void) {
    for (int i = 0; i < history_count; i++) {
        console_write_uint(i + 1);
        console_write("  ");
        console_writeln(history[i]);
    }
}
void shell_init(void) {
    input_length = 0;
    input_cursor = 0;

    input[0] = '\0';

    history_count = 0;
    history_position = 0;
    history_draft[0] = '\0';

    console_writeln("");
    console_writeln("PhobOS Shell v0.5");
    console_writeln("Type 'help' for available commands.");
    console_writeln("");

    shell_prompt();

    console_cursor_show();
}
void shell_run(void) {
    while (1) {
        ph_net_poll();
        console_cursor_update();
        diagnostics_update();

        __asm__ volatile("cli" ::: "memory");

        if (!keyboard_has_key()) {
            __asm__ volatile("sti; hlt" ::: "memory");

            continue;
        }

        uint16_t key = keyboard_getchar();

        __asm__ volatile("sti" ::: "memory");

        switch (key) {
        case '\n':

            console_cursor_hide();

            console_set_position(prompt_column + input_length, prompt_row);

            console_putchar('\n');

            shell_history_add(input);

            shell_execute(input);

            input_length = 0;
            input_cursor = 0;

            input[0] = '\0';

            history_position = history_count;
            history_draft[0] = '\0';

            shell_prompt();

            console_cursor_show();

            break;

        case '\b':

            backspace_character();

            break;

        case KEY_DELETE:

            delete_character();

            break;

        case KEY_LEFT:

            if (input_cursor > 0)
                input_cursor--;

            render_input();

            break;

        case KEY_RIGHT:

            if (input_cursor < input_length)
                input_cursor++;

            render_input();

            break;

        case KEY_HOME:

            input_cursor = 0;

            render_input();

            break;

        case KEY_END:

            input_cursor = input_length;

            render_input();

            break;

        case KEY_UP:

            history_up();

            break;

        case KEY_DOWN:

            history_down();

            break;

        case 27:

            input_length = 0;
            input_cursor = 0;
            input[0] = '\0';

            render_input();

            break;

        default:

            if (key >= 32 && key <= 126)
                insert_character((char)key);

            break;
        }
    }
}

int shell_history_count(void) { return history_count; }
const char *shell_history_get(int index) {
    return index >= 0 && index < history_count ? history[index] : 0;
}
