#include "console.h"
#include "boot_trace.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "memory.h"
#include "timer.h"

#define MARGIN_X 12
#define MARGIN_Y 6

#define FONT_SIZE 18
#define LINE_HEIGHT 24

#define CURSOR_INTERVAL 500

typedef struct {
    char character;
    uint8_t color;
} ConsoleCell;

static ConsoleCell *cells;
static void (*output_sink)(char);
static void (*clear_sink)(void);
void console_redirect(void (*put)(char), void (*clear)(void)) {
    output_sink = put;
    clear_sink = clear;
}
int console_is_redirected(void) { return output_sink != 0; }

static int columns;
static int rows;

static int cursor_column;
static int cursor_row;

static int char_width = 10;

static uint8_t foreground = CONSOLE_WHITE;
static uint8_t cursor_visible;

static uint32_t last_blink;

// ==========================================
// Cell management
// ==========================================

static ConsoleCell *get_cell(int column, int row) { return &cells[row * columns + column]; }

static void render_cell(int column, int row) {
    if (!cells)
        return;

    if (column < 0 || column >= columns || row < 0 || row >= rows)
        return;

    ConsoleCell *cell = get_cell(column, row);

    int x = MARGIN_X + column * char_width;
    int y = MARGIN_Y + row * LINE_HEIGHT;

    fill_rect(x, y, char_width, LINE_HEIGHT, RGB(0, 0, 0));

    if (cell->character && cell->character != ' ') {
        glyph_cache_draw((uint8_t)cell->character, x, y + FONT_SIZE,
                         framebuffer_palette(cell->color));
    }
}

// ==========================================
// Initialization
// ==========================================

void console_init(TTFFont *font) {
    boot_trace("[CONSOLE] glyph cache init\r\n");
    glyph_cache_init(font, FONT_SIZE);
    boot_trace("[CONSOLE] glyph cache OK\r\n");

    if (font && font->hmtx.length >= 2 && font->units_per_em) {
        char_width = ttf_read16(font->data + font->hmtx.offset) * FONT_SIZE / font->units_per_em;

        if (char_width <= 0)
            char_width = 10;
    }

    columns = (SCREEN_WIDTH - MARGIN_X * 2) / char_width;

    rows = (SCREEN_HEIGHT - MARGIN_Y * 2) / LINE_HEIGHT;

    if (columns <= 0 || rows <= 0)
        goto failure;

    boot_trace("[CONSOLE] allocating cells\r\n");
    cells = kcalloc((size_t)columns * rows, sizeof(ConsoleCell));

    if (!cells)
        goto failure;

    cursor_visible = 0;
    last_blink = 0;

    boot_trace("[CONSOLE] clearing screen\r\n");
    console_clear();

    return;

failure:
    boot_trace("[CONSOLE] initialization failed\r\n");

    while (1)
        __asm__ volatile("cli; hlt");
}

// ==========================================
// Cursor
// ==========================================

void console_cursor_hide(void) {
    if (!cursor_visible)
        return;

    framebuffer_begin();

    cursor_visible = 0;

    render_cell(cursor_column, cursor_row);

    framebuffer_present();
}

void console_cursor_show(void) {
    if (cursor_visible || !cells)
        return;

    framebuffer_begin();

    int x = MARGIN_X + cursor_column * char_width;

    int y = MARGIN_Y + cursor_row * LINE_HEIGHT;

    fill_rect(x, y + FONT_SIZE + 2, char_width, 2, RGB(255, 255, 255));

    cursor_visible = 1;

    framebuffer_present();
}

void console_cursor_update(void) {
    uint32_t now = timer_get_ticks();

    if ((uint32_t)(now - last_blink) < CURSOR_INTERVAL)
        return;

    last_blink = now;

    if (cursor_visible)
        console_cursor_hide();
    else
        console_cursor_show();
}

// ==========================================
// Clear console
// ==========================================

void console_clear(void) {
    if (output_sink) {
        if (clear_sink)
            clear_sink();
        return;
    }
    framebuffer_begin();

    cursor_visible = 0;

    if (cells) {
        for (int i = 0; i < columns * rows; i++) {
            cells[i].character = ' ';
            cells[i].color = foreground;
        }
    }

    cursor_column = 0;
    cursor_row = 0;

    clear_screen_rgb(RGB(0, 0, 0));

    framebuffer_present();
}

// ==========================================
// Fast scrolling
// ==========================================

void console_scroll(void) {
    if (!cells)
        return;

    framebuffer_begin();

    console_cursor_hide();

    // Shift terminal cells in RAM.

    for (int row = 1; row < rows; row++) {
        for (int col = 0; col < columns; col++) {
            *get_cell(col, row - 1) = *get_cell(col, row);
        }
    }

    for (int col = 0; col < columns; col++) {
        ConsoleCell *cell = get_cell(col, rows - 1);

        cell->character = ' ';
        cell->color = foreground;
    }

    // Shift existing pixels instead of
    // rendering every glyph again.

    framebuffer_scroll(LINE_HEIGHT);

    // Restore the top margin.

    fill_rect(0, 0, SCREEN_WIDTH, MARGIN_Y, RGB(0, 0, 0));

    // Clear the last terminal row and
    // everything below it.

    int last_row_y = MARGIN_Y + (rows - 1) * LINE_HEIGHT;

    fill_rect(0, last_row_y, SCREEN_WIDTH, SCREEN_HEIGHT - last_row_y, RGB(0, 0, 0));

    cursor_row = rows - 1;

    framebuffer_present();
}

static void console_newline(void) {
    cursor_column = 0;

    cursor_row++;

    if (cursor_row >= rows)
        console_scroll();
}

// ==========================================
// Position management
// ==========================================

uint8_t console_get_color(void) { return foreground; }

void console_set_color(uint8_t color) { foreground = color; }

void console_get_position(int *column, int *row) {
    if (column)
        *column = cursor_column;

    if (row)
        *row = cursor_row;
}

void console_set_position(int column, int row) {
    if (!cells)
        return;

    console_cursor_hide();

    if (column < 0)
        column = 0;

    if (row < 0)
        row = 0;

    if (column >= columns)
        column = columns - 1;

    if (row >= rows)
        row = rows - 1;

    cursor_column = column;
    cursor_row = row;
}

int console_get_columns(void) { return columns; }

int console_get_rows(void) { return rows; }

// ==========================================
// Backspace
// ==========================================

void console_backspace(void) {
    if (!cells)
        return;

    framebuffer_begin();

    console_cursor_hide();

    if (cursor_column > 0) {
        cursor_column--;
    } else if (cursor_row > 0) {
        cursor_row--;
        cursor_column = columns - 1;
    } else {
        framebuffer_present();
        return;
    }

    ConsoleCell *cell = get_cell(cursor_column, cursor_row);

    cell->character = ' ';
    cell->color = foreground;

    render_cell(cursor_column, cursor_row);

    framebuffer_present();
}

// ==========================================
// Character output
// ==========================================

void console_putchar(char character) {
    char serial_text[2] = {character, 0};
    boot_trace(serial_text);
    if (output_sink) {
        output_sink(character);
        return;
    }
    if (!cells)
        return;

    framebuffer_begin();

    console_cursor_hide();

    if (character == '\n') {
        console_newline();
        goto done;
    }

    if (character == '\r') {
        cursor_column = 0;
        goto done;
    }

    if (character == '\b') {
        console_backspace();
        goto done;
    }

    if (character == '\t') {
        int count = 4 - (cursor_column % 4);

        while (count--)
            console_putchar(' ');

        goto done;
    }

    if (character < 32 || character > 126)
        goto done;

    ConsoleCell *cell = get_cell(cursor_column, cursor_row);

    if (cell->character != character || cell->color != foreground) {
        cell->character = character;
        cell->color = foreground;

        render_cell(cursor_column, cursor_row);
    }

    cursor_column++;

    if (cursor_column >= columns)
        console_newline();

done:

    framebuffer_present();
}

// ==========================================
// String output
// ==========================================

void console_write(const char *text) {
    if (!text)
        return;
    if (output_sink) {
        while (*text)
            output_sink(*text++);
        return;
    }

    framebuffer_begin();

    while (*text)
        console_putchar(*text++);

    framebuffer_present();
}

void console_writeln(const char *text) {
    if (output_sink) {
        console_write(text);
        output_sink('\n');
        return;
    }
    framebuffer_begin();

    console_write(text);
    console_putchar('\n');

    framebuffer_present();
}

void console_write_uint(uint32_t value) {
    char buffer[11];

    int index = 0;

    if (output_sink) {
        do {
            buffer[index++] = '0' + value % 10;
            value /= 10;
        } while (value);
        while (index)
            output_sink(buffer[--index]);
        return;
    }
    framebuffer_begin();

    if (value == 0) {
        console_putchar('0');
        framebuffer_present();
        return;
    }

    while (value) {
        buffer[index++] = '0' + value % 10;

        value /= 10;
    }

    while (index > 0)
        console_putchar(buffer[--index]);

    framebuffer_present();
}
/* This filename rule is old-fashioned, but it does keep the parser employed. */
