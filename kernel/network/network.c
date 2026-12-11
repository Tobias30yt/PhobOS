#include "network.h"
#include "boot_trace.h"
#include "lwip/dhcp.h"
#include "lwip/dhcp6.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"
#include "memory.h"
#include "netif/ethernet.h"
#include "rtl8139.h"
#include "timer.h"
#include <string.h>
#include <sys/random.h>

#define SLOTS 16
#define RX_CAP 32768u
#define UDP_QUEUE 8
typedef struct {
    int kind, connected, eof, error, pending, owner;
    unsigned generation;
    struct tcp_pcb *tcp;
    struct udp_pcb *udp;
    uint8_t *rx;
    size_t head, count;
    struct pbuf *packets[UDP_QUEUE];
    ip_addr_t peers[UDP_QUEUE];
    unsigned ports[UDP_QUEUE], qhead, qcount;
} Socket;
static Socket sockets[SLOTS];
static struct netif interface;
static int initialized, present, pumping;
static unsigned generation = 1;

u32_t sys_now(void) { return timer_get_ticks(); }
void ph_net_assert(const char *message) {
    boot_trace("[NET] lwIP assertion: ");
    boot_trace(message);
    boot_trace("\r\n");
    __asm__ volatile("cli" ::: "memory");
    for (;;)
        __asm__ volatile("hlt");
}
uint32_t ph_net_random(void) {
    uint32_t value;
    if (getrandom(&value, sizeof(value), 0) == sizeof(value))
        return value;
    /* No deterministic fallback for DNS IDs / TCP initial sequence numbers. */
    ph_net_assert("hardware entropy unavailable");
    return 0;
}
static err_t transmit(struct netif *n, struct pbuf *p) {
    (void)n;
    uint8_t frame[1514];
    if (p->tot_len > sizeof(frame))
        return ERR_BUF;
    pbuf_copy_partial(p, frame, p->tot_len, 0);
    return rtl8139_send(frame, p->tot_len) ? ERR_MEM : ERR_OK;
}
static err_t interface_init(struct netif *n) {
    n->name[0] = 'e';
    n->name[1] = 'n';
    n->hostname = "phobos";
    n->hwaddr_len = 6;
    n->mtu = 1500;
    n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET | NETIF_FLAG_IGMP |
               NETIF_FLAG_MLD6;
    n->output = etharp_output;
    n->output_ip6 = ethip6_output;
    n->linkoutput = transmit;
    return ERR_OK;
}
static void receive(const void *frame, size_t length) {
    struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)length, PBUF_POOL);
    if (!p)
        return;
    if (pbuf_take(p, frame, length) != ERR_OK || interface.input(p, &interface) != ERR_OK)
        pbuf_free(p);
}
static void status_changed(struct netif *n) {
    if (!ip4_addr_isany_val(*netif_ip4_addr(n))) {
        boot_trace("[NET] IPv4 ");
        boot_trace(ip4addr_ntoa(netif_ip4_addr(n)));
        boot_trace("\r\n");
    }
}
int ph_net_init(void) {
    if (initialized)
        return present ? 0 : PH_NET_IO;
    initialized = 1;
    uint32_t entropy;
    if (getrandom(&entropy, sizeof(entropy), 0) != sizeof(entropy)) {
        boot_trace("[NET] RDRAND unavailable; network disabled\r\n");
        return PH_NET_IO;
    }
    uint8_t mac[6];
    if (rtl8139_init(mac)) {
        boot_trace("[NET] No RTL8139 adapter\r\n");
        return PH_NET_IO;
    }
    lwip_init();
    if (!netif_add(&interface, NULL, NULL, NULL, NULL, interface_init, ethernet_input))
        return PH_NET_IO;
    memcpy(interface.hwaddr, mac, 6);
    netif_set_default(&interface);
    netif_set_status_callback(&interface, status_changed);
    interface.ip6_autoconfig_enabled = 1;
    netif_create_ip6_linklocal_address(&interface, 1);
    netif_set_up(&interface);
    if (rtl8139_link())
        netif_set_link_up(&interface);
    present = 1;
    dhcp_start(&interface);
    dhcp6_enable_stateless(&interface);
    boot_trace("[NET] RTL8139 / lwIP 2.2.1 ready; DHCP + IPv6 SLAAC\r\n");
    return 0;
}
void ph_net_poll(void) {
    if (!present || pumping)
        return;
    /* Callbacks can wander back here; one network pump at a time, please. */
    pumping = 1;
    int link = rtl8139_link();
    if (link != !!netif_is_link_up(&interface)) {
        if (link)
            netif_set_link_up(&interface);
        else
            netif_set_link_down(&interface);
    }
    rtl8139_poll(receive);
    sys_check_timeouts();
    pumping = 0;
}
static int elapsed(uint32_t start, uint32_t timeout) {
    return (uint32_t)(sys_now() - start) >= timeout;
}
static void step(void) {
    ph_net_poll();
    timer_sleep(1);
}
int ph_net_wait(uint32_t timeout) {
    if (!present)
        return PH_NET_IO;
    uint32_t start = sys_now();
    do {
        ph_net_poll();
        if (netif_is_link_up(&interface) && !ip4_addr_isany_val(*netif_ip4_addr(&interface)))
            return 0;
        if (elapsed(start, timeout))
            break;
        step();
    } while (1);
    return PH_NET_TIMEOUT;
}
void ph_net_info(PhNetInfo *i) {
    memset(i, 0, sizeof(*i));
    i->present = present;
    if (!present)
        return;
    ph_net_poll();
    i->link = netif_is_link_up(&interface);
    i->configured = !ip4_addr_isany_val(*netif_ip4_addr(&interface));
    memcpy(i->mac, interface.hwaddr, 6);
    ip4addr_ntoa_r(netif_ip4_addr(&interface), i->ipv4, 48);
    ip4addr_ntoa_r(netif_ip4_netmask(&interface), i->mask, 48);
    ip4addr_ntoa_r(netif_ip4_gw(&interface), i->gateway, 48);
    ipaddr_ntoa_r(dns_getserver(0), i->dns, 48);
    for (unsigned j = 0; j < 3 && j < LWIP_IPV6_NUM_ADDRESSES; j++)
        if (ip6_addr_isvalid(netif_ip6_addr_state(&interface, j)))
            ip6addr_ntoa_r(netif_ip6_addr(&interface, j), i->ipv6[j], 48);
    rtl8139_stats(&i->rx, &i->tx, &i->dropped);
}
const char *ph_net_error(int e) {
    switch (e) {
    case PH_NET_IO:
        return "Network unavailable or connection failed";
    case PH_NET_TIMEOUT:
        return "Network timeout";
    case PH_NET_INVALID:
        return "Invalid network argument or handle";
    case PH_NET_NOMEM:
        return "Network buffers or sockets exhausted";
    case PH_NET_DNS:
        return "DNS lookup failed";
    case PH_NET_CLOSED:
        return "Connection closed";
    case PH_NET_UNSUPPORTED:
        return "Unsupported protocol";
    case PH_NET_OVERFLOW:
        return "Response exceeds buffer limit";
    case PH_NET_PROTOCOL:
        return "Malformed or unsupported HTTP response";
    case PH_NET_TLS:
        return "TLS negotiation failed";
    case PH_NET_CERT:
        return "TLS certificate validation failed";
    case PH_NET_TIME:
        return "System time unavailable for certificate validation";
    default:
        return "Network operation succeeded";
    }
}
/* DNS callbacks can arrive after caller timeout. A generation token prevents
 * late replies from writing into another request or expired stack storage. */
static uintptr_t dns_generation;
static int dns_done, dns_ok;
static ip_addr_t dns_result;
static void resolved(const char *name, const ip_addr_t *address, void *arg) {
    (void)name;
    if ((uintptr_t)arg != dns_generation)
        return;
    dns_done = 1;
    dns_ok = address != NULL;
    if (address)
        ip_addr_copy(dns_result, *address);
}
static int resolve(const char *host, ip_addr_t *address, int ipv6, uint32_t timeout) {
    if (!host || !*host || strlen(host) > 253)
        return PH_NET_INVALID;
    if (!present)
        return PH_NET_IO;
    if (ipaddr_aton(host, address))
        return 0;
    uint32_t start = sys_now();
    if (!ipv6) {
        int r = ph_net_wait(timeout);
        if (r)
            return r;
    }
    dns_done = 0;
    dns_ok = 0;
    ++dns_generation;
    err_t e = dns_gethostbyname_addrtype(host, address, resolved, (void *)dns_generation,
                                         ipv6 ? LWIP_DNS_ADDRTYPE_IPV6 : LWIP_DNS_ADDRTYPE_IPV4);
    if (e == ERR_OK)
        return 0;
    if (e != ERR_INPROGRESS)
        return PH_NET_DNS;
    while (!dns_done && !elapsed(start, timeout))
        step();
    ++dns_generation;
    if (!dns_done)
        return PH_NET_TIMEOUT;
    if (!dns_ok)
        return PH_NET_DNS;
    ip_addr_copy(*address, dns_result);
    return 0;
}
int ph_net_resolve(const char *host, char address[48], int ipv6, uint32_t timeout) {
    if (!address)
        return PH_NET_INVALID;
    ip_addr_t ip;
    int r = resolve(host, &ip, ipv6, timeout);
    if (!r)
        ipaddr_ntoa_r(&ip, address, 48);
    return r;
}
static int handle(Socket *s) { return (int)(s - sockets) + (int)s->generation * SLOTS; }
static Socket *lookup(int h, int kind) {
    if (h < SLOTS)
        return NULL;
    Socket *s = &sockets[(unsigned)h % SLOTS];
    return s->kind == kind && s->generation == (unsigned)h / SLOTS ? s : NULL;
}
static Socket *allocate(int kind) {
    for (unsigned i = 0; i < SLOTS; i++)
        if (!sockets[i].kind) {
            Socket *s = &sockets[i];
            memset(s, 0, sizeof(*s));
            if (kind == 1) {
                s->rx = kmalloc(RX_CAP);
                if (!s->rx)
                    return NULL;
            }
            s->kind = kind;
            s->generation = generation++;
            if (generation > 0x7fffffffu / SLOTS)
                generation = 1;
            return s;
        }
    return NULL;
}
static void failed(void *arg, err_t e) {
    Socket *s = arg;
    (void)e;
    s->tcp = NULL;
    s->error = PH_NET_IO;
}
static err_t connected(void *arg, struct tcp_pcb *pcb, err_t e) {
    (void)pcb;
    Socket *s = arg;
    if (e != ERR_OK)
        s->error = PH_NET_IO;
    else
        s->connected = 1;
    return ERR_OK;
}
static err_t tcp_received(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t e) {
    (void)pcb;
    Socket *s = arg;
    if (!p) {
        s->eof = 1;
        return ERR_OK;
    }
    if (e != ERR_OK) {
        pbuf_free(p);
        s->error = PH_NET_IO;
        return ERR_OK;
    }
    if (p->tot_len > RX_CAP - s->count)
        return ERR_MEM;
    size_t tail = (s->head + s->count) % RX_CAP;
    size_t first = p->tot_len;
    if (first > RX_CAP - tail)
        first = RX_CAP - tail;
    pbuf_copy_partial(p, s->rx + tail, (u16_t)first, 0);
    if (first < p->tot_len)
        pbuf_copy_partial(p, s->rx, p->tot_len - first, (u16_t)first);
    s->count += p->tot_len;
    pbuf_free(p);
    /* Credit only consumed bytes in recv, preserving TCP backpressure. */
    return ERR_OK;
}
static void attach(Socket *s, struct tcp_pcb *pcb) {
    s->tcp = pcb;
    tcp_arg(pcb, s);
    tcp_err(pcb, failed);
    tcp_recv(pcb, tcp_received);
}
int ph_net_tcp_connect_family(const char *host, unsigned port, int ipv6, uint32_t timeout) {
    if (!port || port > 65535)
        return PH_NET_INVALID;
    uint32_t start = sys_now();
    ip_addr_t ip;
    int r = resolve(host, &ip, ipv6, timeout);
    if (r)
        return r;
    if (IP_IS_V4(&ip)) {
        uint32_t used = sys_now() - start;
        r = ph_net_wait(used < timeout ? timeout - used : 0);
        if (r)
            return r;
    }
    Socket *s = allocate(1);
    if (!s)
        return PH_NET_NOMEM;
    struct tcp_pcb *pcb = tcp_new_ip_type(IP_GET_TYPE(&ip));
    if (!pcb) {
        kfree(s->rx);
        s->kind = 0;
        return PH_NET_NOMEM;
    }
    attach(s, pcb);
    r = tcp_connect(pcb, &ip, (u16_t)port, connected);
    if (r != ERR_OK) {
        ph_net_close(handle(s));
        return PH_NET_IO;
    }
    while (!s->connected && !s->error && !elapsed(start, timeout))
        step();
    if (!s->connected) {
        r = s->error ? s->error : PH_NET_TIMEOUT;
        ph_net_close(handle(s));
        return r;
    }
    return handle(s);
}
int ph_net_tcp_connect(const char *host, unsigned port, uint32_t timeout) {
    return ph_net_tcp_connect_family(host, port, 0, timeout);
}
static err_t accepted(void *arg, struct tcp_pcb *pcb, err_t error) {
    Socket *listener = arg;
    if (error != ERR_OK)
        return error;
    Socket *s = allocate(1);
    if (!s) {
        tcp_abort(pcb);
        return ERR_ABRT;
    }
    attach(s, pcb);
    s->connected = 1;
    s->pending = 1;
    s->owner = handle(listener);
    tcp_backlog_delayed(pcb);
    return ERR_OK;
}
int ph_net_tcp_listen(unsigned port, int ipv6) {
    if (!present)
        return PH_NET_IO;
    if (!port || port > 65535)
        return PH_NET_INVALID;
    Socket *s = allocate(3);
    if (!s)
        return PH_NET_NOMEM;
    struct tcp_pcb *pcb = tcp_new_ip_type(ipv6 ? IPADDR_TYPE_V6 : IPADDR_TYPE_V4);
    if (!pcb) {
        s->kind = 0;
        return PH_NET_NOMEM;
    }
    if (tcp_bind(pcb, IP_ANY_TYPE, (u16_t)port) != ERR_OK) {
        tcp_abort(pcb);
        s->kind = 0;
        return PH_NET_IO;
    }
    s->tcp = tcp_listen_with_backlog(pcb, 4);
    if (!s->tcp) {
        tcp_abort(pcb);
        s->kind = 0;
        return PH_NET_NOMEM;
    }
    tcp_arg(s->tcp, s);
    tcp_accept(s->tcp, accepted);
    return handle(s);
}
int ph_net_tcp_accept(int h, uint32_t timeout) {
    if (!lookup(h, 3))
        return PH_NET_INVALID;
    uint32_t start = sys_now();
    do {
        ph_net_poll();
        for (unsigned i = 0; i < SLOTS; i++) {
            Socket *s = &sockets[i];
            if (s->kind == 1 && s->pending && s->owner == h) {
                s->pending = 0;
                if (s->tcp)
                    tcp_backlog_accepted(s->tcp);
                return handle(s);
            }
        }
        if (elapsed(start, timeout))
            return PH_NET_TIMEOUT;
        step();
    } while (1);
}
int ph_net_tcp_send(int h, const void *data, size_t length, uint32_t timeout) {
    Socket *s = lookup(h, 1);
    if (!s || (!data && length) || length > INT32_MAX)
        return PH_NET_INVALID;
    uint32_t start = sys_now();
    size_t done = 0;
    while (done < length) {
        ph_net_poll();
        if (s->error || !s->tcp)
            return done ? (int)done : PH_NET_CLOSED;
        size_t n = tcp_sndbuf(s->tcp);
        if (n > length - done)
            n = length - done;
        if (n) {
            err_t e =
                tcp_write(s->tcp, (const uint8_t *)data + done, (u16_t)n, TCP_WRITE_FLAG_COPY);
            if (e == ERR_OK) {
                done += n;
                tcp_output(s->tcp);
                continue;
            }
            if (e != ERR_MEM)
                return done ? (int)done : PH_NET_IO;
        }
        if (elapsed(start, timeout))
            return done ? (int)done : PH_NET_TIMEOUT;
        step();
    }
    return (int)done;
}
int ph_net_tcp_recv(int h, void *data, size_t capacity, uint32_t timeout) {
    Socket *s = lookup(h, 1);
    if (!s || (!data && capacity) || capacity > INT32_MAX)
        return PH_NET_INVALID;
    if (!capacity)
        return 0;
    uint32_t start = sys_now();
    for (;;) {
        ph_net_poll();
        if (s->count)
            break;
        if (s->error)
            return s->error;
        if (s->eof)
            return 0;
        if (elapsed(start, timeout))
            return PH_NET_TIMEOUT;
        step();
    }
    size_t n = s->count;
    if (n > capacity)
        n = capacity;
    size_t first = n;
    if (first > RX_CAP - s->head)
        first = RX_CAP - s->head;
    memcpy(data, s->rx + s->head, first);
    if (first < n)
        memcpy((uint8_t *)data + first, s->rx, n - first);
    s->head = (s->head + n) % RX_CAP;
    s->count -= n;
    if (s->tcp)
        tcp_recved(s->tcp, (u16_t)n);
    return (int)n;
}
static void udp_received(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *ip,
                         u16_t port) {
    (void)pcb;
    Socket *s = arg;
    if (s->qcount == UDP_QUEUE) {
        pbuf_free(p);
        return;
    }
    unsigned i = (s->qhead + s->qcount) % UDP_QUEUE;
    s->packets[i] = p;
    ip_addr_copy(s->peers[i], *ip);
    s->ports[i] = port;
    s->qcount++;
}
int ph_net_udp_open(unsigned port, int ipv6) {
    if (!present)
        return PH_NET_IO;
    if (port > 65535)
        return PH_NET_INVALID;
    Socket *s = allocate(2);
    if (!s)
        return PH_NET_NOMEM;
    s->udp = udp_new_ip_type(ipv6 ? IPADDR_TYPE_V6 : IPADDR_TYPE_V4);
    if (!s->udp) {
        s->kind = 0;
        return PH_NET_NOMEM;
    }
    if (udp_bind(s->udp, IP_ANY_TYPE, (u16_t)port) != ERR_OK) {
        ph_net_close(handle(s));
        return PH_NET_IO;
    }
    udp_recv(s->udp, udp_received, s);
    return handle(s);
}
int ph_net_udp_send(int h, const char *host, unsigned port, const void *data, size_t length,
                    uint32_t timeout) {
    Socket *s = lookup(h, 2);
    if (!s || !port || port > 65535 || (!data && length) || length > 65507)
        return PH_NET_INVALID;
    uint32_t start = sys_now();
    ip_addr_t ip;
    int r = resolve(host, &ip, IP_IS_V6(&s->udp->local_ip), timeout);
    if (r)
        return r;
    if (IP_IS_V4(&ip)) {
        uint32_t used = sys_now() - start;
        r = ph_net_wait(used < timeout ? timeout - used : 0);
        if (r)
            return r;
    }
    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)length, PBUF_RAM);
    if (!p)
        return PH_NET_NOMEM;
    err_t e = pbuf_take(p, data, (u16_t)length);
    if (e == ERR_OK)
        e = udp_sendto(s->udp, p, &ip, (u16_t)port);
    pbuf_free(p);
    return e == ERR_OK ? (int)length : PH_NET_IO;
}
int ph_net_udp_recv(int h, void *data, size_t capacity, char address[48], unsigned *port,
                    uint32_t timeout) {
    Socket *s = lookup(h, 2);
    if (!s || (!data && capacity) || !address || !port)
        return PH_NET_INVALID;
    uint32_t start = sys_now();
    for (;;) {
        ph_net_poll();
        if (s->qcount)
            break;
        if (elapsed(start, timeout))
            return PH_NET_TIMEOUT;
        step();
    }
    unsigned i = s->qhead;
    struct pbuf *p = s->packets[i];
    int n = p->tot_len;
    if ((size_t)n > capacity)
        n = PH_NET_OVERFLOW;
    else
        pbuf_copy_partial(p, data, (u16_t)n, 0);
    ipaddr_ntoa_r(&s->peers[i], address, 48);
    *port = s->ports[i];
    pbuf_free(p);
    s->packets[i] = NULL;
    s->qhead = (i + 1) % UDP_QUEUE;
    s->qcount--;
    return n;
}
int ph_net_close(int h) {
    Socket *s = lookup(h, 1);
    if (!s)
        s = lookup(h, 2);
    if (!s)
        s = lookup(h, 3);
    if (!s)
        return PH_NET_INVALID;
    if (s->kind == 3) {
        for (unsigned i = 0; i < SLOTS; i++)
            if (sockets[i].kind == 1 && sockets[i].pending && sockets[i].owner == h)
                ph_net_close(handle(&sockets[i]));
    }
    if (s->tcp) {
        tcp_arg(s->tcp, NULL);
        if (s->kind != 3) {
            tcp_recv(s->tcp, NULL);
            tcp_err(s->tcp, NULL);
        } else
            tcp_accept(s->tcp, NULL);
        if (tcp_close(s->tcp) != ERR_OK)
            tcp_abort(s->tcp);
    }
    if (s->udp)
        udp_remove(s->udp);
    while (s->qcount) {
        pbuf_free(s->packets[s->qhead]);
        s->qhead = (s->qhead + 1) % UDP_QUEUE;
        s->qcount--;
    }
    if (s->rx)
        kfree(s->rx);
    memset(s, 0, sizeof(*s));
    return 0;
}
