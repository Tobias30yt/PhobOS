#include "mouse.h"
#include "framebuffer.h"
#include "io.h"
#include "pic.h"

#define PS2_DATA 0x60
#define PS2_STATUS 0x64
#define PS2_COMMAND 0x64

#define PS2_TIMEOUT 100000

static volatile int32_t mouse_x;
static volatile int32_t mouse_y;

static volatile uint8_t mouse_buttons;
static volatile uint32_t mouse_sequence;
static volatile uint32_t mouse_wheel;

static volatile uint8_t initialized;

static uint8_t packet[4];
static uint8_t packet_index;
static uint8_t protocol;

// ==========================================
// Controller communication
// ==========================================

static int wait_write(void) {
    for (uint32_t i = 0; i < PS2_TIMEOUT; i++) {
        if (!(inb(PS2_STATUS) & 0x02))
            return 0;
    }

    return -1;
}

static int wait_read(void) {
    for (uint32_t i = 0; i < PS2_TIMEOUT; i++) {
        if (inb(PS2_STATUS) & 0x01)
            return 0;
    }

    return -1;
}

static int controller_command(uint8_t command) {
    if (wait_write() != 0)
        return -1;

    outb(PS2_COMMAND, command);

    return 0;
}

static int controller_data(uint8_t data) {
    if (wait_write() != 0)
        return -1;

    outb(PS2_DATA, data);

    return 0;
}

static void flush_output(void) {
    for (int i = 0; i < 256; i++) {
        if (!(inb(PS2_STATUS) & 0x01))
            break;

        inb(PS2_DATA);
    }
}

// ==========================================
// Mouse commands
// ==========================================

static int mouse_command(uint8_t command) {
    for (int attempt = 0; attempt < 3; attempt++) {
        if (controller_command(0xD4) != 0)
            return -1;

        if (controller_data(command) != 0)
            return -1;

        int resend = 0;

        for (int i = 0; i < 16; i++) {
            if (wait_read() != 0)
                return -1;

            uint8_t status = inb(PS2_STATUS);
            uint8_t response = inb(PS2_DATA);

            // Ignore keyboard data during initialization.

            if (!(status & 0x20))
                continue;

            if (status & 0xC0)
                continue;

            // ACK

            if (response == 0xFA)
                return 0;

            // RESEND

            if (response == 0xFE) {
                resend = 1;
                break;
            }

            // Ignore unrelated auxiliary data.
        }

        if (!resend)
            return -1;
    }

    return -1;
}

static int sample_rate(uint8_t rate) {
    return mouse_command(0xF3) || mouse_command(rate) ? -1 : 0;
}
static int read_protocol(void) {
    if (mouse_command(0xF2)) return -1;
    for (unsigned i = 0; i < 16; i++) {
        if (wait_read()) return -1;
        uint8_t status = inb(PS2_STATUS), value = inb(PS2_DATA);
        if (!(status & 0x20)) continue;
        if (status & 0xC0) return -1;
        if (value != 0 && value != 3 && value != 4) return -1;
        protocol = value;
        return 0;
    }
    return -1;
}

int mouse_init(void) {
    initialized = 0;

    mouse_x = SCREEN_WIDTH / 2;
    mouse_y = SCREEN_HEIGHT / 2;

    mouse_buttons = 0;
    mouse_sequence = 0;
    mouse_wheel = 0;
    protocol = 0;

    packet_index = 0;

    // Keep IRQ 12 disabled during initialization.

    pic_mask(12);

    // Disable keyboard and auxiliary interfaces.

    if (controller_command(0xAD) != 0)
        goto failure;

    if (controller_command(0xA7) != 0)
        goto failure;

    flush_output();

    // Enable auxiliary interface.

    if (controller_command(0xA8) != 0)
        goto failure;

    // Read controller configuration byte.

    if (controller_command(0x20) != 0)
        goto failure;

    if (wait_read() != 0)
        goto failure;

    uint8_t configuration = inb(PS2_DATA);

    // Enable mouse IRQ and auxiliary clock.

    configuration |= 0x02;
    configuration &= ~0x20;

    // Write configuration.

    if (controller_command(0x60) != 0)
        goto failure;

    if (controller_data(configuration) != 0)
        goto failure;

    // Disable mouse reporting.

    if (mouse_command(0xF5) != 0)
        goto failure;

    // Restore default mouse settings.

    if (mouse_command(0xF6) != 0)
        goto failure;

    /* Standard mice keep ID 0. Wheel mice switch to ID 3; Explorer mice can
     * then switch to ID 4. Always query the resulting format before streaming. */
    if (sample_rate(200) || sample_rate(100) || sample_rate(80)) {
        if (mouse_command(0xF6)) goto failure;
    }
    if (read_protocol()) goto failure;
    if (protocol == 3) {
        if (sample_rate(200) || sample_rate(200) || sample_rate(80)) {
            if (mouse_command(0xF6)) goto failure;
        }
        if (read_protocol()) goto failure;
    }
    if (sample_rate(100)) goto failure;

    if (mouse_command(0xF4) != 0)
        goto failure;

    // Restore keyboard interface.

    if (controller_command(0xAE) != 0)
        goto failure;

    initialized = 1;

    // IRQ 12 is enabled separately by kernel_main().

    return 0;

failure:

    controller_command(0xA7);
    controller_command(0xAE);

    pic_mask(12);

    initialized = 0;

    return -1;
}

// ==========================================
// Process mouse packet
// ==========================================

static void process_packet(void) {
    MousePacket decoded;
    if (mouse_decode_packet(packet, protocol, &decoded)) return;
    mouse_buttons = decoded.buttons;
    mouse_wheel += (uint32_t)decoded.wheel;
    {
        mouse_x += decoded.dx;
        mouse_y -= decoded.dy;

        // Clamp X coordinate.

        if (mouse_x < 0)
            mouse_x = 0;

        if (mouse_x >= SCREEN_WIDTH)
            mouse_x = SCREEN_WIDTH - 1;

        // Clamp Y coordinate.

        if (mouse_y < 0)
            mouse_y = 0;

        if (mouse_y >= SCREEN_HEIGHT)
            mouse_y = SCREEN_HEIGHT - 1;
    }

    mouse_sequence++;
}

// ==========================================
// IRQ 12 handler
// ==========================================

void mouse_handler(void) {
    for (int i = 0; i < 32; i++) {
        uint8_t status = inb(PS2_STATUS);

        // Only read auxiliary device data.

        if ((status & 0x21) != 0x21)
            break;

        uint8_t data = inb(PS2_DATA);

        if (!initialized)
            continue;

        // Transmission error.

        if (status & 0xC0) {
            packet_index = 0;
            continue;
        }

        // First packet byte must contain bit 3.

        if (packet_index == 0 && !(data & 0x08))
            continue;

        packet[packet_index++] = data;

        if (packet_index == (protocol ? 4 : 3)) {
            packet_index = 0;

            process_packet();
        }
    }

    // Acknowledge slave and master PIC.

    pic_eoi(12);
}

// ==========================================
// Public mouse API
// ==========================================

MouseState mouse_get_state(void) {
    uint64_t flags;

    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory", "cc");

    MouseState state = {
        .x = mouse_x, .y = mouse_y, .buttons = mouse_buttons, .sequence = mouse_sequence,
        .wheel = mouse_wheel};

    __asm__ volatile("pushq %0; popfq" : : "r"(flags) : "memory", "cc");

    return state;
}

int mouse_is_pressed(uint8_t button) { return (mouse_buttons & button) != 0; }
int mouse_protocol(void) { return initialized ? protocol : -1; }
