#include "console.h"
#include "fat32.h"
#include "framebuffer.h"
#include "glyph_cache.h"
#include "io.h"
#include "keyboard.h"
#include "memory.h"
#include "shell.h"
#include "timer.h"

#include "mouse.h"
#include "shell_commands.h"
void command_mouseinfo(char *args) {
    (void)args;
    MouseState state = mouse_get_state();
    console_write("Position X: ");
    console_write_uint(state.x);
    console_putchar('\n');
    console_write("Position Y: ");
    console_write_uint(state.y);
    console_putchar('\n');
    console_write("Left: ");
    console_writeln(state.buttons & MOUSE_LEFT ? "Pressed" : "Released");
    console_write("Right: ");
    console_writeln(state.buttons & MOUSE_RIGHT ? "Pressed" : "Released");
    console_write("Middle: ");
    console_writeln(state.buttons & MOUSE_MIDDLE ? "Pressed" : "Released");
    console_write("Packets: ");
    console_write_uint(state.sequence);
    console_putchar('\n');
    console_write("Protocol: ");
    int protocol = mouse_protocol();
    console_writeln(protocol == 4 ? "PS/2 Explorer (wheel, 5 buttons)" :
                    protocol == 3 ? "PS/2 IntelliMouse (wheel)" :
                    protocol == 0 ? "PS/2 standard" : "Unavailable");
    console_write("Wheel counter: ");
    console_write_uint(state.wheel);
    console_putchar('\n');
}
/* A callback arriving late is still late. The generation token agrees. */
