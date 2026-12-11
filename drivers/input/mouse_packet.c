#include "mouse.h"

/* IntelliMouse packet layouts:
 * https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/keyboard-and-mouse-hid-client-drivers
 * The controller collects exactly 3 bytes for ID 0, and 4 for IDs 3/4. */
int mouse_decode_packet(const uint8_t *p, unsigned protocol, MousePacket *out) {
    if (!p || !out || !(p[0] & 8) || (protocol != 0 && protocol != 3 && protocol != 4))
        return -1;
    out->dx = out->dy = out->wheel = 0;
    out->buttons = p[0] & 7;
    if (!(p[0] & 0xC0)) {
        out->dx = (int32_t)p[1] - ((p[0] & 0x10) ? 256 : 0);
        out->dy = (int32_t)p[2] - ((p[0] & 0x20) ? 256 : 0);
    }
    if (protocol == 3) out->wheel = (int8_t)p[3];
    if (protocol == 4) {
        out->wheel = (p[3] & 15) - ((p[3] & 8) ? 16 : 0);
        out->buttons |= (p[3] & 0x30) >> 1;
    }
    return 0;
}
