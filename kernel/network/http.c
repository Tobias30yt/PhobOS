/* Bounded HTTP/1.1 GET with Content-Length, chunked, or close delimiting.
 * One absolute deadline covers DNS, connect, headers and body. No TLS downgrade,
 * transparent redirects, decompression or cookie store. */
#include "memory.h"
#include "network.h"
#include "timer.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    int socket;
    int secure;
    uint32_t start, timeout;
    uint8_t bytes[2048];
    size_t position, length;
} Reader;
static uint32_t remaining(Reader *r) {
    uint32_t used = timer_get_ticks() - r->start;
    return used < r->timeout ? r->timeout - used : 0;
}
static int take(Reader *r) {
    if (!remaining(r))
        return PH_NET_TIMEOUT;
    if (r->position == r->length) {
        int n = r->secure ? ph_net_tls_recv(r->socket, r->bytes, sizeof(r->bytes), remaining(r))
                          : ph_net_tcp_recv(r->socket, r->bytes, sizeof(r->bytes), remaining(r));
        if (n < 0)
            return n;
        if (!n)
            return PH_NET_CLOSED;
        r->position = 0;
        r->length = (size_t)n;
    }
    return r->bytes[r->position++];
}
static int line(Reader *r, char *out, size_t cap, size_t *budget) {
    size_t n = 0;
    for (;;) {
        int c = take(r);
        if (c < 0)
            return c;
        if (!*budget)
            return PH_NET_OVERFLOW;
        --*budget;
        if (c == '\r') {
            c = take(r);
            if (c < 0)
                return c;
            if (c != '\n')
                return PH_NET_PROTOCOL;
            if (!*budget)
                return PH_NET_OVERFLOW;
            --*budget;
            out[n] = 0;
            return (int)n;
        }
        if (!c || c == '\n' || (c < 32 && c != '\t') || c == 127)
            return PH_NET_PROTOCOL;
        if (n + 1 >= cap)
            return PH_NET_OVERFLOW;
        out[n++] = (char)c;
    }
}
static int same(const char *a, const char *b) {
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'A' && x <= 'Z')
            x += 32;
        if (y >= 'A' && y <= 'Z')
            y += 32;
        if (x != y)
            return 0;
    }
    return *a == *b;
}
static int number(const char *s, unsigned base, size_t *value, int chunk) {
    size_t n = 0;
    unsigned digits = 0;
    for (; *s; s++) {
        unsigned d;
        if (*s >= '0' && *s <= '9')
            d = (unsigned)(*s - '0');
        else if (*s >= 'a' && *s <= 'f')
            d = (unsigned)(*s - 'a' + 10);
        else if (*s >= 'A' && *s <= 'F')
            d = (unsigned)(*s - 'A' + 10);
        else
            break;
        if (d >= base || n > (SIZE_MAX - d) / base)
            return PH_NET_PROTOCOL;
        n = n * base + d;
        digits++;
    }
    if (!digits)
        return PH_NET_PROTOCOL;
    if (*s && !(chunk && *s == ';'))
        return PH_NET_PROTOCOL;
    *value = n;
    return 0;
}
static int parse_url(const char *url, char host[254], unsigned *port, char authority[272],
                     char path[2048], int *secure) {
    if (!url)
        return PH_NET_INVALID;
    const char *start;
    if (!strncmp(url, "https://", 8)) {
        *secure = 1;
        start = url + 8;
    } else if (!strncmp(url, "http://", 7)) {
        *secure = 0;
        start = url + 7;
    } else {
        return PH_NET_UNSUPPORTED;
    }
    if (strlen(url) > 2300)
        return PH_NET_INVALID;
    for (const char *p = url; *p; p++)
        if ((unsigned char)*p <= 32 || *p == 127)
            return PH_NET_INVALID;
    const char *end = start;
    while (*end && *end != '/' && *end != '?' && *end != '#')
        end++;
    size_t n = (size_t)(end - start);
    if (!n || n >= 272)
        return PH_NET_INVALID;
    memcpy(authority, start, n);
    authority[n] = 0;
    if (strchr(authority, '@') || strchr(authority, '\\'))
        return PH_NET_INVALID;
    const char *hs = start, *he = end, *ps = NULL;
    if (*hs == '[') {
        hs++;
        he = hs;
        while (he < end && *he != ']')
            he++;
        if (he == end)
            return PH_NET_INVALID;
        if (he + 1 < end) {
            if (he[1] != ':')
                return PH_NET_INVALID;
            ps = he + 2;
        }
    } else {
        for (const char *p = start; p < end; p++)
            if (*p == ':') {
                he = p;
                ps = p + 1;
                break;
            }
    }
    n = (size_t)(he - hs);
    if (!n || n >= 254)
        return PH_NET_INVALID;
    memcpy(host, hs, n);
    host[n] = 0;
    *port = *secure ? 443 : 80;
    if (ps) {
        unsigned v = 0;
        if (ps == end)
            return PH_NET_INVALID;
        for (; ps < end; ps++) {
            if (*ps < '0' || *ps > '9')
                return PH_NET_INVALID;
            v = v * 10 + (unsigned)(*ps - '0');
            if (v > 65535)
                return PH_NET_INVALID;
        }
        if (!v)
            return PH_NET_INVALID;
        *port = v;
    }
    const char *pe = end;
    while (*pe && *pe != '#')
        pe++;
    n = (size_t)(pe - end);
    size_t prefix = *end == '/' ? 0 : 1;
    if (n + prefix >= 2048)
        return PH_NET_INVALID;
    if (prefix)
        path[0] = '/';
    memcpy(path + prefix, end, n);
    path[n + prefix] = 0;
    return 0;
}
int ph_net_http_get_ex(const char *url, uint8_t **body, size_t *length, unsigned *status, size_t limit,
                    uint32_t timeout, PhHttpHeaders *headers) {
    if (headers) memset(headers, 0, sizeof(*headers));
    if (!body || !length || !status || !limit || limit > 4 * 1024 * 1024 || !timeout)
        return PH_NET_INVALID;
    *body = NULL;
    *length = 0;
    *status = 0;
    char host[254], authority[272], path[2048];
    unsigned port;
    int secure = 0;
    int result = parse_url(url, host, &port, authority, path, &secure);
    if (result)
        return result;
    Reader r = {.socket = -1, .secure = secure, .start = timer_get_ticks(), .timeout = timeout};
    r.socket = secure ? ph_net_tls_connect(host, port, remaining(&r))
                      : ph_net_tcp_connect(host, port, remaining(&r));
    if (r.socket < 0)
        return r.socket;
    char request[2560];
    int request_size =
        snprintf(request, sizeof(request),
                 "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: PhobOS/0.0.54\r\n"
                 "Accept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
                 path, authority);
    if (request_size < 0 || (size_t)request_size >= sizeof(request)) {
        result = PH_NET_INVALID;
        goto done;
    }
    result = secure ? ph_net_tls_send(r.socket, request, (size_t)request_size, remaining(&r))
                    : ph_net_tcp_send(r.socket, request, (size_t)request_size, remaining(&r));
    if (result != request_size) {
        if (result >= 0)
            result = PH_NET_IO;
        goto done;
    }
    char header[4096];
    size_t budget = 16384, content_length = 0;
    int has_length = 0, chunked = 0;
    for (unsigned interim = 0;; interim++) {
        has_length = 0;
        chunked = 0;
        result = line(&r, header, sizeof(header), &budget);
        if (result < 0)
            goto done;
        if (result < 12 || (strncmp(header, "HTTP/1.1 ", 9) && strncmp(header, "HTTP/1.0 ", 9)) ||
            header[9] < '1' || header[9] > '5' || header[10] < '0' || header[10] > '9' ||
            header[11] < '0' || header[11] > '9' || (header[12] && header[12] != ' ')) {
            result = PH_NET_PROTOCOL;
            goto done;
        }
        *status = (unsigned)(header[9] - '0') * 100 + (unsigned)(header[10] - '0') * 10 +
                  (unsigned)(header[11] - '0');
        if (headers) memset(headers, 0, sizeof(*headers));
        for (;;) {
            result = line(&r, header, sizeof(header), &budget);
            if (result < 0)
                goto done;
            if (!result)
                break;
            char *colon = strchr(header, ':');
            if (!colon || colon == header) {
                result = PH_NET_PROTOCOL;
                goto done;
            }
            *colon = 0;
            for (char *p = header; *p; p++)
                if (*p <= 32 || *p >= 127) {
                    result = PH_NET_PROTOCOL;
                    goto done;
                }
            char *v = colon + 1;
            while (*v == ' ' || *v == '\t')
                v++;
            char *end = v + strlen(v);
            while (end > v && (end[-1] == ' ' || end[-1] == '\t'))
                *--end = 0;
            if (same(header, "content-length")) {
                if (has_length) {
                    result = PH_NET_PROTOCOL;
                    goto done;
                }
                result = number(v, 10, &content_length, 0);
                if (result)
                    goto done;
                has_length = 1;
            } else if (same(header, "transfer-encoding")) {
                if (chunked || !same(v, "chunked")) {
                    result = PH_NET_PROTOCOL;
                    goto done;
                }
                chunked = 1;
            } else if (headers && (same(header, "content-type") || same(header, "location"))) {
                char *dest = same(header, "location") ? headers->location : headers->content_type;
                size_t cap = same(header, "location") ? sizeof(headers->location) : sizeof(headers->content_type);
                if (*dest || strlen(v) >= cap) { result = PH_NET_PROTOCOL; goto done; }
                strcpy(dest, v);
            } else if (same(header, "content-encoding") && !same(v, "identity")) {
                result = PH_NET_PROTOCOL;
                goto done;
            }
        }
        if (chunked && has_length) {
            result = PH_NET_PROTOCOL;
            goto done;
        }
        if (*status >= 200)
            break;
        if (*status == 101 || interim >= 3) {
            result = PH_NET_PROTOCOL;
            goto done;
        }
    }
    if (*status == 204 || *status == 304) {
        chunked = 0;
        has_length = 1;
        content_length = 0;
    }
    if (has_length && content_length > limit) {
        result = PH_NET_OVERFLOW;
        goto done;
    }
    *body = kmalloc(limit + 1);
    if (!*body) {
        result = PH_NET_NOMEM;
        goto done;
    }
    if (chunked) {
        for (;;) {
            size_t chunk;
            budget = 4096;
            result = line(&r, header, sizeof(header), &budget);
            if (result < 0)
                goto done;
            result = number(header, 16, &chunk, 1);
            if (result)
                goto done;
            if (!chunk) {
                budget = 16384;
                do {
                    result = line(&r, header, sizeof(header), &budget);
                    if (result < 0)
                        goto done;
                    if (result && !strchr(header, ':')) {
                        result = PH_NET_PROTOCOL;
                        goto done;
                    }
                } while (result);
                break;
            }
            if (chunk > limit - *length) {
                result = PH_NET_OVERFLOW;
                goto done;
            }
            while (chunk--) {
                result = take(&r);
                if (result < 0)
                    goto done;
                (*body)[(*length)++] = (uint8_t)result;
            }
            result = take(&r);
            if (result < 0)
                goto done;
            if (result != '\r') {
                result = PH_NET_PROTOCOL;
                goto done;
            }
            result = take(&r);
            if (result < 0)
                goto done;
            if (result != '\n') {
                result = PH_NET_PROTOCOL;
                goto done;
            }
        }
    } else {
        while (!has_length || *length < content_length) {
            result = take(&r);
            if (result == PH_NET_CLOSED && !has_length)
                break;
            if (result < 0)
                goto done;
            if (*length == limit) {
                result = PH_NET_OVERFLOW;
                goto done;
            }
            (*body)[(*length)++] = (uint8_t)result;
        }
    }
    (*body)[*length] = 0;
    result = 0;
done:
    if (secure)
        ph_net_tls_close(r.socket);
    else
        ph_net_close(r.socket);
    if (result < 0) {
        if (*body)
            kfree(*body);
        *body = NULL;
        *length = 0;
    }
    return result;
}
int ph_net_http_get(const char *url, uint8_t **body, size_t *length, unsigned *status,
                    size_t limit, uint32_t timeout) {
    return ph_net_http_get_ex(url, body, length, status, limit, timeout, NULL);
}
/* This pixel is in bounds. Its neighbor is currently under investigation. */
