#include "system_monitor.h"
#include "bootinfo.h"
#include "framebuffer.h"
#include "memory.h"
#include "mouse.h"
#include "network.h"
#include "timer.h"
#include "usb_storage.h"
#include <stdio.h>

static uint32_t last_update;
static int paused;
int system_monitor_key(unsigned key) {
    if (key == 'p' || key == 'P') { paused = !paused; return 1; }
    return key == 'r' || key == 'R';
}
int system_monitor_poll(GD_Output *out, unsigned windows, int force) {
    uint32_t now = timer_get_ticks();
    if (!force && (paused || now - last_update < 1000)) return 0;
    last_update = now;
    unsigned seconds = now / 1000;
    size_t total = memory_get_total(), used = memory_get_used(), free = memory_get_free();
    PhNetInfo net;
    ph_net_info(&net);
    int mouse = mouse_protocol();
    out->count = 0;
#define ROW(...) snprintf(out->lines[out->count++], GD_COLUMNS, __VA_ARGS__)
    ROW("%s | P: pause/resume | R: refresh", paused ? "Paused" : "Live (1 second)");
    ROW("Uptime: %u:%02u:%02u | Open windows: %u", seconds / 3600, seconds / 60 % 60, seconds % 60, windows);
    ROW("Kernel heap: %llu / %llu KiB used (%u%%)",
        (unsigned long long)(used / 1024), (unsigned long long)(total / 1024),
        total ? (unsigned)((uint64_t)used * 100 / total) : 0);
    ROW("Heap free: %llu KiB", (unsigned long long)(free / 1024));
    ROW("Display: %u x %u | UEFI GOP software renderer", framebuffer_width, framebuffer_height);
    ROW("Storage: %s", boot_info && boot_info->magic == BOOTINFO_MAGIC && boot_info->storage ?
        "RAM disk (changes lost on restart)" : "Legacy ATA (persistent)");
    ROW("USB storage devices: %u", usb_storage_count());
    ROW("Mouse: %s", mouse == 4 ? "PS/2 Explorer, wheel + 5 buttons" :
        mouse == 3 ? "PS/2 IntelliMouse, wheel" : mouse == 0 ? "PS/2 standard" : "Unavailable");
    ROW("Keyboard: PS/2 | Timer: PIT");
    ROW("");
    ROW("Network: %s", !net.present ? "No supported adapter" :
        !net.link ? "Link down" : net.configured ? "Configured" : "Waiting for address");
    ROW("IPv4: %s", net.present && net.configured ? net.ipv4 : "Unavailable");
    ROW("Received: %u packets | Sent: %u | Dropped: %u", net.rx, net.tx, net.dropped);
    ROW("");
    ROW("Heap figures describe the kernel heap, not total physical RAM.");
    ROW("CPU utilization and per-process accounting are not available yet.");
#undef ROW
    return 1;
}
