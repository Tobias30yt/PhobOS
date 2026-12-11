#ifndef PH_NETWORK_H
#define PH_NETWORK_H
#include <stddef.h>
#include <stdint.h>
/* Kernel-context API, not the Ring 3 syscall ABI. Negative results are PH_NET_*.
 * IPv4 and IPv6 addresses use textual notation. All timeouts are milliseconds.
 * Calls must come from the single cooperative main context, never an ISR. */
enum {
    PH_NET_IO = -1,
    PH_NET_TIMEOUT = -2,
    PH_NET_INVALID = -3,
    PH_NET_NOMEM = -4,
    PH_NET_DNS = -5,
    PH_NET_CLOSED = -6,
    PH_NET_UNSUPPORTED = -7,
    PH_NET_OVERFLOW = -8,
    PH_NET_PROTOCOL = -9,
    PH_NET_TLS = -10,
    PH_NET_CERT = -11,
    PH_NET_TIME = -12
};
typedef struct {
    int present, link, configured;
    uint8_t mac[6];
    char ipv4[48], mask[48], gateway[48], dns[48], ipv6[3][48];
    uint32_t rx, tx, dropped;
} PhNetInfo;
int ph_net_init(void);
void ph_net_poll(void);
int ph_net_wait(uint32_t timeout);
void ph_net_info(PhNetInfo *info);
const char *ph_net_error(int result);
int ph_net_resolve(const char *host, char address[48], int ipv6, uint32_t timeout);
int ph_net_tcp_connect(const char *host, unsigned port, uint32_t timeout);
int ph_net_tcp_connect_family(const char *host, unsigned port, int ipv6, uint32_t timeout);
int ph_net_tcp_listen(unsigned port, int ipv6);
int ph_net_tcp_accept(int listener, uint32_t timeout);
int ph_net_tcp_send(int handle, const void *data, size_t length, uint32_t timeout);
int ph_net_tcp_recv(int handle, void *data, size_t capacity, uint32_t timeout);
int ph_net_udp_open(unsigned port, int ipv6);
int ph_net_udp_send(int handle, const char *host, unsigned port, const void *data, size_t length,
                    uint32_t timeout);
int ph_net_udp_recv(int handle, void *data, size_t capacity, char address[48], unsigned *port,
                    uint32_t timeout);
int ph_net_close(int handle);
int ph_net_tls_connect(const char *host, unsigned port, uint32_t timeout);
int ph_net_tls_send(int handle, const void *data, size_t length, uint32_t timeout);
int ph_net_tls_recv(int handle, void *data, size_t capacity, uint32_t timeout);
int ph_net_tls_close(int handle);
/* HTTP/1.1 GET, decoded body, bounded allocation. Caller frees *body with kfree.
 * HTTPS uses TLS with required certificate/hostname validation; it never
 * downgrades to plaintext. */
int ph_net_http_get(const char *url, uint8_t **body, size_t *length, unsigned *status, size_t limit,
                    uint32_t timeout);
typedef struct { char content_type[128]; char location[2048]; } PhHttpHeaders;
int ph_net_http_get_ex(const char *url, uint8_t **body, size_t *length, unsigned *status,
                       size_t limit, uint32_t timeout, PhHttpHeaders *headers);
void command_netinfo(char *args);
void command_nslookup(char *args);
void command_httpget(char *args);
#endif
/* The alignment rule is not a suggestion from the hardware. */
