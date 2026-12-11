#ifndef MOUSE_H
#define MOUSE_H

#include <stdint.h>

#define MOUSE_LEFT 0x01
#define MOUSE_RIGHT 0x02
#define MOUSE_MIDDLE 0x04
#define MOUSE_BACK 0x08
#define MOUSE_FORWARD 0x10

typedef struct {
    int32_t x;
    int32_t y;

    uint8_t buttons;

    uint32_t sequence;
    /* Cumulative wheel steps, positive down; unsigned wrap is intentional. */
    uint32_t wheel;

} MouseState;

int mouse_init(void);

void mouse_handler(void);

MouseState mouse_get_state(void);

int mouse_is_pressed(uint8_t button);
/* -1 when unavailable, otherwise PS/2 device ID 0, 3 or 4. */
int mouse_protocol(void);

typedef struct { int32_t dx, dy, wheel; uint8_t buttons; } MousePacket;
int mouse_decode_packet(const uint8_t *bytes, unsigned protocol, MousePacket *out);

#endif
