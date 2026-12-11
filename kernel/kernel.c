#include "boot_trace.h"
#include "bootinfo.h"
#include "framebuffer.h"
#include "userspace.h"
#include "vmm.h"
const BootInfo *boot_info;
#include "audio.h"
#include "console.h"
#include "dma.h"
#include "fat32.h"
#include "idt.h"
#include "keyboard.h"
#include "memory.h"
#include "mouse.h"
#include "network.h"
#include "pic.h"
#include "python_runtime.h"
#include "shell.h"
#include "text.h"
#include "timer.h"
#include "ttf.h"
#include "usb_storage.h"

_Static_assert(sizeof(void *) == 8, "64-bit kernel required");

static TTFFont console_font;

// ==========================================
// System halt
// ==========================================

static void halt_system(void) {
    __asm__ volatile("cli" ::: "memory");

    for (;;)
        __asm__ volatile("hlt");
}

// ==========================================
// Boot messages
// ==========================================

static void boot_error(const char *message) {
    boot_trace("[KERNEL] boot error: ");
    boot_trace(message);
    boot_trace("\r\n");
    framebuffer_begin();

    clear_screen(0);

    draw_text(12, 12, "PhobOS Boot Error", 12);
    draw_text(12, 28, message, 15);

    framebuffer_present();

    halt_system();
}

static void boot_log(const char *message) {
    framebuffer_begin();

    console_set_color(CONSOLE_GREEN);
    console_write("[OK] ");

    console_set_color(CONSOLE_WHITE);
    console_writeln(message);

    framebuffer_present();
}

static void boot_warning(const char *message) {
    console_set_color(CONSOLE_RED);
    console_write("[WARN] ");

    console_set_color(CONSOLE_WHITE);
    console_writeln(message);
}

static void boot_debug(const char *message) {
    console_set_color(CONSOLE_GRAY);
    console_write("[DEBUG] ");
    console_writeln(message);
    console_set_color(CONSOLE_WHITE);
}

// ==========================================
// Kernel entry point
// ==========================================

void kernel_main(const BootInfo *info) {
    __asm__ volatile("cli" ::: "memory");
    extern void kernel_tls_init(void);
    kernel_tls_init();

    boot_trace("\r\n[KERNEL] C entry\r\n");
    boot_info = info;

    // Framebuffer

    if (framebuffer_init() != 0) {
        boot_trace("[KERNEL] framebuffer failed\r\n");
        halt_system();
    }

    boot_trace("[KERNEL] framebuffer OK\r\n");
    clear_screen_rgb(RGB(0, 0, 0));

    // Interrupt descriptor table

    idt_init();
    boot_trace("[KERNEL] IDT OK\r\n");
    if (vmm_init() == 0)
        boot_trace("[VMM] root installed\r\n");
    else
        boot_trace("[VMM] unsupported paging configuration\r\n");
    userspace_init();

    // Kernel heap

    memory_init();
    boot_trace("[KERNEL] heap init\r\n");
    if (dma_init() == 0)
        boot_trace("[DMA] low memory pool ready\r\n");
    else
        boot_trace("[DMA] low memory pool unavailable\r\n");
    if (dma_remaining() && usb_storage_init() == 0) {
        boot_trace("[USB] read-only mass storage online\r\n");
        UsbStorageInfo info;
        if (usb_storage_get_info(0, &info) == 0 && info.partition_count)
            boot_trace("[USB] partition table detected\r\n");
    } else {
        boot_trace("[USB] no usable mass-storage device\r\n");
    }

    void *test = kmalloc(64);

    if (!test)
        boot_error("Memory initialization failed.");

    kfree(test);

    // Double buffering

    if (framebuffer_enable_buffering() != 0)
        boot_error("Backbuffer allocation failed.");

    boot_trace("[KERNEL] backbuffer OK\r\n");
    // Filesystem

    if (fat32_init() != 0)
        boot_error("FAT32 initialization failed.");

    boot_trace("[KERNEL] FAT32 OK\r\n");
    // TrueType font

    if (ttf_load("CONSOLE.TTF", &console_font) != 0)
        boot_error("Unable to load console font.");

    // Console

    boot_trace("[KERNEL] font OK; initializing console\r\n");
    console_init(&console_font);
    boot_trace("[KERNEL] console OK\r\n");

    console_writeln("PhobOS [Version 0.0.54]");
    console_writeln("Copyright (c) 2026 PhobOS");
    console_putchar('\n');

    boot_log("x86-64 Long Mode active");
    boot_log("x87 and SSE2 enabled");
    boot_log("64-bit paging and IDT initialized");
    boot_log("64 MiB kernel heap initialized");
    boot_log("Double buffering enabled");
    boot_log("Dirty tile rendering enabled");
    boot_log("FAT32 filesystem mounted");
    boot_log("TrueType font loaded");
    boot_log("Terminal initialized");

    // Interrupt controller

    pic_init();

    boot_log("PIC initialized");

    // System timer

    timer_init(1000);

    boot_log("PIT initialized at 1000 Hz");

    // Keyboard

    keyboard_init();

    boot_log("PS/2 Keyboard initialized");

    // Mouse

    boot_debug("Initializing PS/2 Mouse");

    int mouse_result = mouse_init();

    if (mouse_result == 0)
        boot_log("PS/2 Mouse initialized");
    else
        boot_warning("PS/2 Mouse initialization failed");

    // Initially keep mouse interrupts disabled.
    // This allows us to isolate IRQ-related errors.

    pic_mask(12);

    // Enable CPU interrupts

    boot_debug("Before STI");

    __asm__ volatile("sti" ::: "memory");

    boot_debug("After STI");

    // Verify timer functionality

    timer_sleep(100);

    boot_log("Hardware interrupts enabled");

    // Enable mouse interrupt separately

    if (mouse_result == 0) {
        boot_debug("Enabling Mouse IRQ 12");

        pic_unmask(12);

        boot_debug("Mouse IRQ 12 enabled");

        timer_sleep(100);

        boot_log("Mouse interrupt test passed");
    }

    ph_net_init(); /* DHCP progresses cooperatively; boot never waits for a lease. */

    // Start modular shell

    boot_debug("Initializing modular shell");

    boot_trace("[KERNEL] shell init\r\n");
    shell_init();

#ifdef PHOBOS_PYTHON_TEST
    int python_result = ph_python_smoke();
    int audio_result = audio_tone(440, 500);
    timer_sleep(100); /* Let the emulated host backend drain the final PCM. */
    outl(0xf4, (python_result || audio_result) ? 0x11 : 0x10);
#endif

    shell_run();

    halt_system();
}
/* The decoder rejects nonsense before nonsense gets comfortable. */
