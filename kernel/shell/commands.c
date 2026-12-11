#include "audio.h"
#include "browser.h"
#include "console.h"
#include "ffmpeg_port.h"
#include "network.h"
#include "python_runtime.h"
#include "shell.h"
#include "shell_commands.h"

// ==========================================
// Command registry
// ==========================================

typedef struct {
    const char *name;
    const char *description;
    void (*run)(char *);

} ShellCommand;

static const ShellCommand commands[] = {
    {"calculator", "Open Calculator, or evaluate: calculator EXPRESSION", command_calculator},
    {"monitor", "Open the live System Monitor", command_monitor},
    {"clock", "Open the Clock and month calendar", command_clock},
    {"date", "Show the current date and time", command_date},
    {"clocktest", "Read the CMOS real-time clock twice and report PASS/FAIL", command_clocktest},
    {"screenshot", "Save the screen as BMP: screenshot [FILE.BMP]", command_screenshot},
    {"screenshottest", "Capture the screen, re-read the BMP and report PASS/FAIL", command_screenshottest},
    {"browser", "Open the graphical browser: browser [URL]", command_browser},
    {"browsertest", "Run browser model tests; optional local fixture URL", command_browsertest},
    {"netinfo", "Network addresses and counters: netinfo [wait]", command_netinfo},
    {"nslookup", "Resolve DNS: nslookup [-6] HOST", command_nslookup},
    {"httpget", "HTTP/1.1 GET: httpget http://HOST[:PORT]/PATH", command_httpget},
    {"audio", "Test AC97 stereo audio output", command_audio},
    {"media", "Play WAV or MP3 audio through AC97: media FILE", command_media},
    {"ffmpeg", "Legacy WAV/MP3 audio alias; not the FFmpeg CLI", command_ffmpeg},
    {"ffplay", "Legacy WAV/MP3 audio alias; not the FFmpeg player", command_ffplay},
    {"python", "Run built-in CPython: python -c CODE or python FILE.PY", command_python},
    {"proctest", "Test synchronous user process and argv", command_proctest},
    {"ring3test", "Test controlled Ring 3 round trip", command_ring3test},
    {"vmmtest", "Test virtual page mapping", command_vmmtest},
    {"runelf", "Run trusted native ELF64 app", command_runelf},
    {"fputest", "Test x87 and SSE2 arithmetic", command_fputest},
    {"runtimetest", "Test native runtime", command_runtimetest},
    {"help", "Show commands", command_help},
    {"clear", "Clear console", command_clear},
    {"cls", "Alias for clear", command_clear},
    {"version", "Show system version", command_version},
    {"ver", "Alias for version", command_version},
    {"echo", "Print text", command_echo},
    {"mem", "Show heap information", command_mem},
    {"sysinfo", "Show system information", command_sysinfo},
    {"ls", "List directory", command_ls},
    {"dir", "Alias for ls", command_ls},
    {"cat", "Read a file", command_cat},
    {"mkdir", "Create directory", command_mkdir},
    {"write", "Create text file: write PATH TEXT", command_write},
    {"history", "Show command history", command_history},
    {"cacheinfo", "Show glyph cache statistics", command_cacheinfo},
    {"uptime", "Show system uptime", command_uptime},
    {"mouseinfo", "Show mouse state", command_mouseinfo},
    {"desktop", "Launch graphical desktop", command_desktop},
    {"reboot", "Restart system", command_reboot},
    {"halt", "Halt system", command_halt},
};

#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))

// ==========================================
// String utilities
// ==========================================

static int string_equals(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b)
            return 0;

        a++;
        b++;
    }

    return *a == *b;
}

static char *skip_spaces(char *text) {
    while (*text == ' ')
        text++;

    return text;
}

// ==========================================
// Help command
// ==========================================

void command_help(char *args) {
    (void)args;

    console_writeln("Available commands:");

    for (unsigned i = 0; i < COMMAND_COUNT; i++) {
        console_write(commands[i].name);
        console_write(" - ");
        console_writeln(commands[i].description);
    }
}

// ==========================================
// Command execution
// ==========================================

void shell_execute(char *command) {
    if (!command)
        return;

    command = skip_spaces(command);

    if (!*command)
        return;

    // Separate command name and arguments.

    char *args = command;

    while (*args && *args != ' ')
        args++;

    if (*args) {
        *args++ = '\0';

        args = skip_spaces(args);
    }

    // Search command registry.

    for (unsigned i = 0; i < COMMAND_COUNT; i++) {
        if (string_equals(command, commands[i].name)) {
            commands[i].run(args);

            return;
        }
    }

    // Unknown command.

    console_set_color(CONSOLE_RED);

    console_write("Unknown command: ");
    console_writeln(command);

    console_set_color(CONSOLE_WHITE);
}
const char *shell_complete(const char *prefix) {
    const char *match = 0;
    if (!prefix || !*prefix)
        return 0;
    for (unsigned i = 0; i < COMMAND_COUNT; i++) {
        const char *a = prefix, *b = commands[i].name;
        while (*a && *a == *b) {
            a++;
            b++;
        }
        if (!*a) {
            if (!*b)
                return commands[i].name;
            if (match)
                return 0;
            match = commands[i].name;
        }
    }
    return match;
}
