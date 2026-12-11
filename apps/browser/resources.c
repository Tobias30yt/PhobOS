#include "internal.h"
#include "memory.h"
#include "network.h"
#include "png.h"
#include "timer.h"
#include <stdio.h>
#include <string.h>

static int same_origin(const char *a, const char *b) {
    const char *pa = strstr(a, "://"), *pb = strstr(b, "://");
    if (!pa || !pb)
        return 0;
    const char *ea = strchr(pa + 3, '/'), *eb = strchr(pb + 3, '/');
    size_t na = ea ? (size_t)(ea - a) : strlen(a), nb = eb ? (size_t)(eb - b) : strlen(b);
    return na == nb && !memcmp(a, b, na);
}
static int mime(const char *value, const char *wanted) {
    size_t n = strlen(wanted);
    return !strncmp(value, wanted, n) && (!value[n] || value[n] == ';');
}
static void fetch_resources(BrowserDocument *d) {
    uint32_t started = timer_get_ticks();
    size_t total = 0;
    unsigned visits = 0;
    lxb_dom_node_t *root = lxb_dom_interface_node(d->dom);
    for (lxb_dom_node_t *n = root; n && visits++ < 65536; n = browser_next_node(n, root)) {
        if (n->type != LXB_DOM_NODE_TYPE_ELEMENT)
            continue;
        size_t len;
        const uint8_t *ref = NULL;
        int kind = n->local_name == LXB_TAG_SCRIPT ? BROWSER_RESOURCE_SCRIPT :
                   n->local_name == LXB_TAG_IMG ? BROWSER_RESOURCE_IMAGE :
                   BROWSER_RESOURCE_CSS;
        if (kind == BROWSER_RESOURCE_SCRIPT)
            ref = browser_attribute(n, "src", &len);
        else if (kind == BROWSER_RESOURCE_IMAGE)
            ref = browser_attribute(n, "src", &len);
        else if (n->local_name == LXB_TAG_LINK) {
            size_t count;
            const uint8_t *rel = browser_attribute(n, "rel", &count);
            if (rel && count == 10 && !memcmp(rel, "stylesheet", 10))
                ref = browser_attribute(n, "href", &len);
        } else
            continue;
        if (!ref)
            continue;
        if (d->resource_count == BROWSER_RESOURCES || total >= 256 * 1024 ||
            (uint32_t)(timer_get_ticks() - started) >= 8000) {
            snprintf(d->warning, sizeof(d->warning), "Subresource loading limit reached.");
            break;
        }
        char raw[BROWSER_URL], url[BROWSER_URL];
        if (len >= sizeof(raw))
            continue;
        memcpy(raw, ref, len);
        raw[len] = 0;
        if (browser_url_resolve(d->base, raw, url) || !same_origin(d->origin, url)) {
            snprintf(d->warning, sizeof(d->warning),
                     "Cross-origin subresource loading is not supported yet.");
            continue;
        }
        uint8_t *body = NULL;
        size_t length = 0;
        unsigned status = 0;
        PhHttpHeaders headers;
        int result = -1;
        for (unsigned redirects = 0; redirects < 4; redirects++) {
            uint32_t elapsed = timer_get_ticks() - started;
            if (elapsed >= 8000)
                break;
            result =
                ph_net_http_get_ex(url, &body, &length, &status, 65536, 8000 - elapsed, &headers);
            if (result)
                break;
            if (status >= 300 && status < 400) {
                char next[BROWSER_URL];
                kfree(body);
                body = NULL;
                result = -1;
                if (!headers.location[0] || browser_url_resolve(url, headers.location, next) ||
                    !same_origin(d->origin, next))
                    break;
                strcpy(url, next);
                continue;
            }
            break;
        }
        if (!result && status >= 200 && status < 300 && length <= 256 * 1024 - total &&
            ((kind == BROWSER_RESOURCE_CSS &&
              (!headers.content_type[0] || mime(headers.content_type, "text/css"))) ||
             (kind == BROWSER_RESOURCE_SCRIPT &&
              (!headers.content_type[0] || mime(headers.content_type, "text/javascript") ||
               mime(headers.content_type, "application/javascript"))) ||
             (kind == BROWSER_RESOURCE_IMAGE && mime(headers.content_type, "image/png")))) {
            PngImage image = {0};
            if (kind == BROWSER_RESOURCE_IMAGE &&
                (png_decode(body, length, &image) ||
                 (size_t)image.width * image.height > 2097152 - d->image_pixels)) {
                kfree(image.pixels);
                kfree(body);
                snprintf(d->warning, sizeof(d->warning), "A PNG image could not be decoded.");
                continue;
            }
            unsigned i = d->resource_count++;
            d->resources[i].node = n;
            d->resources[i].data = kind == BROWSER_RESOURCE_IMAGE ? NULL : body;
            d->resources[i].length = kind == BROWSER_RESOURCE_IMAGE ? 0 : length;
            d->resources[i].pixels = image.pixels;
            d->resources[i].width = image.width;
            d->resources[i].height = image.height;
            d->resources[i].kind = kind;
            if (kind == BROWSER_RESOURCE_IMAGE) {
                d->image_pixels += (size_t)image.width * image.height;
                kfree(body);
            }
            total += length;
        } else {
            kfree(body);
            snprintf(d->warning, sizeof(d->warning), "A subresource could not be loaded.");
        }
    }
}
void browser_document_activate(BrowserDocument *d) {
    if (d && d->dom) {
        fetch_resources(d);
        browser_script_start(d);
        d->dirty = 1;
    }
}
