#include "network.h"
#include "console.h"
#include "memory.h"
#include <string.h>

static void field(const char *name, const char *value) {
    console_write(name);
    console_writeln(value);
}
void command_netinfo(char *args) {
    if (args && !strcmp(args, "wait")) {
        int r = ph_net_wait(10000);
        if (r)
            console_writeln(ph_net_error(r));
    }
    PhNetInfo i;
    ph_net_info(&i);
    if (!i.present) {
        console_writeln(
            "No network adapter. QEMU requires -netdev user,id=net0 -device rtl8139,netdev=net0");
        return;
    }
    console_writeln(i.link ? "en0: RTL8139 link up, lwIP 2.2.1" : "en0: RTL8139 link down");
    static const char hex[] = "0123456789abcdef";
    char mac[18];
    for (unsigned j = 0; j < 6; j++) {
        mac[j * 3] = hex[i.mac[j] >> 4];
        mac[j * 3 + 1] = hex[i.mac[j] & 15];
        mac[j * 3 + 2] = ':';
    }
    mac[17] = 0;
    field("MAC: ", mac);
    field("IPv4: ", i.ipv4);
    field("Mask: ", i.mask);
    field("Gateway: ", i.gateway);
    field("DNS: ", i.dns);
    for (unsigned j = 0; j < 3; j++)
        if (i.ipv6[j][0])
            field("IPv6: ", i.ipv6[j]);
    console_write("RX: ");
    console_write_uint(i.rx);
    console_write(" TX: ");
    console_write_uint(i.tx);
    console_write(" Dropped: ");
    console_write_uint(i.dropped);
    console_putchar('\n');
    if (!i.configured)
        console_writeln("DHCP pending; use netinfo wait.");
}
void command_nslookup(char *args) {
    int ipv6 = 0;
    if (args && !strncmp(args, "-6 ", 3)) {
        ipv6 = 1;
        args += 3;
    }
    if (!args || !*args) {
        console_writeln("Usage: nslookup [-6] HOST");
        return;
    }
    char address[48];
    int r = ph_net_resolve(args, address, ipv6, 10000);
    console_writeln(r ? ph_net_error(r) : address);
}
void command_httpget(char *args) {
    if (!args || !*args) {
        console_writeln("Usage: httpget http://HOST[:PORT]/PATH");
        return;
    }
    uint8_t *body;
    size_t length;
    unsigned status;
    int r = ph_net_http_get(args, &body, &length, &status, 1024 * 1024, 15000);
    if (r) {
        console_writeln(ph_net_error(r));
        return;
    }
    console_write("HTTP ");
    console_write_uint(status);
    console_write(" / ");
    console_write_uint((uint32_t)length);
    console_writeln(" bytes");
    size_t show = length > 4096 ? 4096 : length;
    for (size_t j = 0; j < show; j++) {
        unsigned c = body[j];
        console_putchar((c >= 32 && c < 127) || c == '\n' || c == '\t' ? (char)c : '.');
    }
    console_putchar('\n');
    if (show < length)
        console_writeln("[Display limited to 4096 bytes; Python API returns full body.]");
    kfree(body);
}
/* No deterministic fallback here; security does not accept vibes as entropy. */
