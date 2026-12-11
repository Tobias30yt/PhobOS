#include "browser.h"
#include "boot_trace.h"
#include "memory.h"
#include "network.h"
#include "timer.h"
#include <stdio.h>
#include <string.h>

#define HISTORY 16
static BrowserDocument *page;
static char current[BROWSER_URL], pending[BROWSER_URL], history[HISTORY][BROWSER_URL];
static char status_text[256];
static unsigned count, index;
static int busy, history_target = -1, requested_scroll = -1, force_reload;
static const char home[] =
    "<!doctype html><meta charset=utf-8><title>PhobOS Browser</title>"
    "<style>body{color:#e5eaf2;background-color:#17212e;padding:22px;}"
    "h1{font-size:36px;color:#8bc5ff;}h2{font-size:24px;}"
    ".card{background-color:#22364c;padding:18px;margin-top:18px;width:600px;}"
    "button{display:block;color:white;background-color:#245fa0;padding:12px;width:240px;}"
    "#count{font-size:30px;color:#92e4b7;}a{color:#8bc5ff;}</style>"
    "<h1>PhobOS Browser</h1><p>Native HTML, CSS and JavaScript.</p>"
    "<p>Ctrl+L: enter an address. Page Up / Down: scroll.</p>"
    "<div class=card><h2>Try JavaScript</h2><p id=count>Clicks: 0</p>"
    "<button id=counter>Click me</button></div>"
    "<div class=card><h2>Built with open source</h2>"
    "<p>Lexbor parses HTML and CSS. QuickJS executes JavaScript.</p>"
    "<p><a href='http://example.com/'>Open Example Domain</a></p>"
    "<p>Grid and Flex layouts, responsive CSS, PNG images and DOM events are available. Full web compatibility is still in development.</p></div>"
    "<script>let clicks=0;document.getElementById('counter').addEventListener('click',()=>{"
    "document.getElementById('count').textContent='Clicks: '+(++clicks);});</script>";

static void message(const char *text) { snprintf(status_text, sizeof(status_text), "%s", text); }
void browser_init(void) {
    if (page)
        return;
    page = browser_document_parse((const uint8_t *)home, sizeof(home) - 1, "about:home", 0);
    if(page)browser_document_activate(page);
    strcpy(current, "about:home");
    strcpy(history[0], current);
    count = 1;
    index = 0;
    message(page ? "Ready - Ctrl+L: address | Page Up/Down: scroll"
                 : "Not enough memory to open the browser.");
}
const char *browser_url(void) { return busy ? pending : current; }
const char *browser_status(void) { return status_text; }
BrowserDocument *browser_document(void) { return page; }
int browser_busy(void) { return busy; }
int browser_history_available(int direction) {
    return !busy && count && (direction < 0 ? index > 0 : index + 1 < count);
}
int browser_take_scroll(void) {
    int value = requested_scroll;
    requested_scroll = -1;
    return value;
}
static int queue(const char *url, int target) {
    if (busy)
        return PH_NET_IO;
    char normalized[BROWSER_URL], entered[BROWSER_URL];
    if (!url || strlen(url) >= BROWSER_URL) {
        message("Address is too long.");
        return PH_NET_INVALID;
    }
    /* Classify address-bar input as either a host/path or a search query. */
    if (!strstr(url, "://") && strncmp(url, "about:", 6)) {
        int whitespace = 0;
        int hostname = !strncmp(url, "localhost", 9) && (!url[9] || url[9] == ':');
        for (const unsigned char *p = (const unsigned char *)url; *p; p++) {
            if (*p <= 32)
                whitespace = 1;
            if (*p == '.')
                hostname = 1;
        }
        if (whitespace || (!hostname && !strchr(url, '/') && !strchr(url, ':'))) {
            static const char prefix[] = "https://www.google.com/search?q=";
            size_t used = sizeof(prefix) - 1;
            memcpy(entered, prefix, used);
            static const char hex[] = "0123456789ABCDEF";
            for (const unsigned char *p = (const unsigned char *)url; *p; p++) {
                unsigned char c = *p;
                int safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
                size_t need = safe ? 1 : 3;
                if (used + need >= sizeof(entered)) {
                    message("Search query is too long.");
                    return PH_NET_INVALID;
                }
                if (safe)
                    entered[used++] = (char)c;
                else {
                    entered[used++] = '%';
                    entered[used++] = hex[c >> 4];
                    entered[used++] = hex[c & 15];
                }
            }
            entered[used] = 0;
            url = entered;
        }
    }
    const char *colon = strchr(url, ':');
    int host_port = colon && (!strncmp(url, "localhost:", 10) ||
                              (memchr(url, '.', (size_t)(colon - url)) != NULL));
    if (!strstr(url, "://") && strncmp(url, "about:", 6) && (!colon || host_port)) {
        if (snprintf(entered, sizeof(entered), "http://%s", url) >= (int)sizeof(entered))
            return PH_NET_INVALID;
        url = entered;
    }
    if (browser_url_resolve(NULL, url, normalized)) {
        message("Invalid address or unsupported URL scheme.");
        return PH_NET_INVALID;
    }
    strcpy(pending, normalized);
    history_target = target;
    force_reload = 0;
    busy = 1;
    message("Loading...");
    return 0;
}
int browser_navigate(const char *url) {
    browser_init();
    return queue(url, -1);
}
int browser_back(void) {
    return browser_history_available(-1) ? queue(history[index - 1], (int)index - 1)
                                         : PH_NET_INVALID;
}
int browser_forward(void) {
    return browser_history_available(1) ? queue(history[index + 1], (int)index + 1)
                                        : PH_NET_INVALID;
}
int browser_reload(void) {
    int result = queue(current, (int)index);
    if (!result)
        force_reload = 1;
    return result;
}
int browser_open_link(unsigned link) {
    const char *url = browser_document_link(page, link);
    return url ? queue(url, -1) : PH_NET_INVALID;
}
static void record(const char *url) {
    if (history_target >= 0) {
        index = (unsigned)history_target;
        strcpy(history[index], url);
        return;
    }
    if (count && !strcmp(history[index], url))
        return;
    count = count ? index + 1 : 0;
    if (count == HISTORY) {
        memmove(history, history + 1, (HISTORY - 1) * BROWSER_URL);
        count--;
    }
    strcpy(history[count], url);
    index = count++;
}
static int media_type(const char *value, const char *type) {
    while (*type) {
        char a = *value++, b = *type++;
        if (a >= 'A' && a <= 'Z')
            a += 32;
        if (a != b)
            return 0;
    }
    return !*value || *value == ';' || *value == ' ';
}
int browser_poll(void) {
    if (!busy)
        return browser_document_tick(page);
    uint8_t *body = NULL;
    size_t length = 0;
    unsigned status = 200;
    char target[BROWSER_URL];
    strcpy(target, pending);
    uint32_t start = timer_get_ticks();
    int result = 0, plain = 0, owned = 0;
    BrowserDocument *next = NULL;
    /* Local fragments need no refetch; keep the current DOM. */
    char *fragment = strchr(target, '#');
    const char *old_fragment = strchr(current, '#');
    size_t old_length = old_fragment ? (size_t)(old_fragment - current) : strlen(current);
    if (!force_reload && fragment && (size_t)(fragment - target) == old_length &&
        !memcmp(current, target, old_length)) {
        strcpy(current, target);
        record(current);
        requested_scroll = browser_document_anchor(page, fragment + 1);
        message("Ready");
        busy = 0;
        return 1;
    }
    if (!strcmp(target, "about:home")) {
        body = (uint8_t *)home;
        length = sizeof(home) - 1;
    } else if (!strcmp(target, "about:blank")) {
        body = (uint8_t *)"";
        length = 0;
    } else
        for (unsigned redirects = 0;; redirects++) {
            PhHttpHeaders headers;
            uint32_t elapsed = timer_get_ticks() - start;
            if (elapsed >= 10000) {
                result = PH_NET_TIMEOUT;
                break;
            }
            result = ph_net_http_get_ex(target, &body, &length, &status, 128 * 1024,
                                        10000 - elapsed, &headers);
            owned = body != NULL;
            if (result)
                break;
            if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                char resolved[BROWSER_URL];
                if (redirects == 5 || !headers.location[0] ||
                    browser_url_resolve(target, headers.location, resolved)) {
                    result = PH_NET_PROTOCOL;
                    break;
                }
                if (!strncmp(target, "https://", 8) && !strncmp(resolved, "http://", 7)) {
                    message("Blocked redirect from HTTPS to unencrypted HTTP.");
                    result = PH_NET_UNSUPPORTED;
                    break;
                }
                kfree(body);
                body = NULL;
                owned = 0;
                strcpy(target, resolved);
                continue;
            }
            plain = media_type(headers.content_type, "text/plain");
            if (headers.content_type[0] && !plain &&
                !media_type(headers.content_type, "text/html")) {
                message("This file type cannot be displayed yet.");
                result = PH_NET_UNSUPPORTED;
            }
            break;
        }
    if (!result) {
        next = browser_document_parse(body, length, target, plain);
        if (!next)
            result = PH_NET_NOMEM;
        else
            browser_document_activate(next);
    }
    if (owned)
        kfree(body);
    if (result) {
        if (result != PH_NET_UNSUPPORTED)
            message(ph_net_error(result));
        else if (!strcmp(status_text, "Loading..."))
            message(ph_net_error(result));
        /* Failed navigation keeps both the previous page and history intact. */
        boot_trace("[BROWSER] load failed: ");
        boot_trace(status_text);
        boot_trace("\r\n");
    } else {
        browser_document_destroy(page);
        page = next;
        strcpy(current, target);
        record(current);
        requested_scroll = 0;
        snprintf(status_text, sizeof(status_text), "HTTP %u - %lu bytes - %s", status,
                 (unsigned long)length, browser_document_title(page));
        if (!strncmp(target, "about:", 6))
            message("Ready - Ctrl+L: address | Page Up/Down: scroll");
        boot_trace("[BROWSER] loaded ");
        boot_trace(current);
        boot_trace(" | ");
        boot_trace(browser_document_title(page));
        boot_trace("\r\n");
    }
    busy = 0;
    return 1;
}
