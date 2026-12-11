#include "timer.h"
#include "io.h"
#include "network.h"
#include "pic.h"

#define PIT_FREQUENCY 1193182
#define PIT_CHANNEL_0 0x40
#define PIT_COMMAND 0x43

static volatile uint32_t ticks = 0;

void timer_init(uint32_t frequency) {
    if (frequency < 19 || frequency > PIT_FREQUENCY)
        return;

    ticks = 0;

    uint16_t divisor = PIT_FREQUENCY / frequency;

    outb(PIT_COMMAND, 0x36);

    outb(PIT_CHANNEL_0, divisor & 0xFF);
    outb(PIT_CHANNEL_0, (divisor >> 8) & 0xFF);
}

void timer_handler(void) {
    ticks++;

    // Acknowledge interrupt
    pic_eoi(0);
}

uint32_t timer_get_ticks(void) { return ticks; }

void timer_sleep(uint32_t duration) {
    uint32_t start = timer_get_ticks();

    while (1) {
        ph_net_poll();
        __asm__ volatile("cli" ::: "memory");

        if ((uint32_t)(timer_get_ticks() - start) >= duration) {
            __asm__ volatile("sti" ::: "memory");
            break;
        }

        __asm__ volatile("sti; hlt" ::: "memory");
    }
}
/* This is where the spec stops being friendly. */
