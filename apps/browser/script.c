#include "boot_trace.h"
#include "internal.h"
#include "lexbor/css/css.h"
#include "lexbor/selectors/selectors.h"
#include "memory.h"
#include "quickjs.h"
#include "timer.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

struct BrowserScript {
    BrowserDocument *doc;
    JSRuntime *runtime;
    JSContext *context;
    lxb_dom_node_t *nodes[BROWSER_NODES];
    unsigned node_count, interrupts;
    uint32_t started, last_tick;
    size_t mutation_bytes;
    int stopped;
};
typedef struct {
    size_t size;
    uint64_t alignment;
} Allocation;
static size_t alloc_size(const void *p) { return p ? ((const Allocation *)p - 1)->size : 0; }
static void *allocate(JSMallocState *s, size_t n) {
    if (n > 8 * 1024 * 1024 || n + sizeof(Allocation) > s->malloc_limit - s->malloc_size)
        return NULL;
    Allocation *p = kmalloc(sizeof(*p) + n);
    if (!p)
        return NULL;
    p->size = n;
    s->malloc_size += sizeof(*p) + n;
    s->malloc_count++;
    return p + 1;
}
static void release(JSMallocState *s, void *p) {
    if (p) {
        s->malloc_size -= sizeof(Allocation) + alloc_size(p);
        s->malloc_count--;
        kfree((Allocation *)p - 1);
    }
}
static void *resize(JSMallocState *s, void *p, size_t n) {
    if (!p)
        return allocate(s, n);
    if (!n) {
        release(s, p);
        return NULL;
    }
    size_t old = alloc_size(p);
    if (n > 8 * 1024 * 1024 || n > s->malloc_limit - (s->malloc_size - old))
        return NULL;
    Allocation *next = krealloc((Allocation *)p - 1, sizeof(*next) + n);
    if (!next)
        return NULL;
    next->size = n;
    s->malloc_size = s->malloc_size - old + n;
    return next + 1;
}
static const JSMallocFunctions allocator = {allocate, release, resize, alloc_size};
/* QuickJS Date uses the existing system clock; no host services are exposed. */
int gettimeofday(struct timeval *tv, void *zone) {
    (void)zone;
    struct timespec t;
    if (clock_gettime(CLOCK_REALTIME, &t))
        return -1;
    tv->tv_sec = t.tv_sec;
    tv->tv_usec = t.tv_nsec / 1000;
    return 0;
}
static int interrupt(JSRuntime *runtime, void *opaque) {
    (void)runtime;
    BrowserScript *s = opaque;
    if (++s->interrupts > 2000 || (uint32_t)(timer_get_ticks() - s->started) > 150) {
        s->stopped = 1;
        return 1;
    }
    return 0;
}
static void begin(BrowserScript *s) {
    s->started = timer_get_ticks();
    s->interrupts = 0;
    JS_UpdateStackTop(s->runtime);
}
static void exception(BrowserScript *s) {
    s->doc->dirty = 1;
    JSValue e = JS_GetException(s->context);
    const char *v = JS_ToCString(s->context, e);
    snprintf(s->doc->warning, sizeof(s->doc->warning), "JavaScript: %.130s",
             s->stopped ? "execution limit reached"
             : v        ? v
                        : "exception");
    boot_trace("[BROWSER JS] ");
    boot_trace(s->doc->warning);
    boot_trace("\r\n");
    if (v)
        JS_FreeCString(s->context, v);
    JS_FreeValue(s->context, e);
}
static unsigned handle(BrowserScript *s, lxb_dom_node_t *n) {
    if (!n || n->type == LXB_DOM_NODE_TYPE_DOCUMENT)
        return 0;
    for (unsigned i = 0; i < s->node_count; i++)
        if (s->nodes[i] == n)
            return i + 1;
    if (s->node_count == BROWSER_NODES)
        return 0;
    s->nodes[s->node_count++] = n;
    return s->node_count;
}
static void invalidate_children(BrowserScript *s, lxb_dom_node_t *parent) {
    /* Check every live handle before Lexbor frees any descendants. */
    unsigned char remove[BROWSER_NODES] = {0};
    for (unsigned i = 0; i < s->node_count; i++)
        if (s->nodes[i] && s->nodes[i] != parent) {
            lxb_dom_node_t *p = s->nodes[i]->parent;
            unsigned depth = 0;
            while (p && depth++ < 2048) {
                if (p == parent) {
                    remove[i] = 1;
                    break;
                }
                p = p->parent;
            }
        }
    for (unsigned i = 0; i < s->node_count; i++)
        if (remove[i])
            s->nodes[i] = NULL;
    for(unsigned i=0;i<s->doc->resource_count;i++) {
        lxb_dom_node_t *n=s->doc->resources[i].node;
        if(!n||n==parent)continue;
        for(lxb_dom_node_t *p=n->parent;p;p=p->parent)if(p==parent){s->doc->resources[i].node=NULL;break;}
    }
}
typedef struct {
    BrowserScript *script;
    JSValue result;
    unsigned count;
    int all;
} Query;
static lxb_status_t query_match(lxb_dom_node_t *node, lxb_css_selector_specificity_t spec,
                                void *opaque) {
    (void)spec;
    Query *q = opaque;
    unsigned id = handle(q->script, node);
    if (q->all) {
        if (q->count < 256)
            JS_SetPropertyUint32(q->script->context, q->result, q->count++,
                                 JS_NewInt32(q->script->context, (int)id));
        return q->count == 256 ? LXB_STATUS_STOP : LXB_STATUS_OK;
    }
    q->result = JS_NewInt32(q->script->context, (int)id);
    return LXB_STATUS_STOP;
}
static JSValue query(BrowserScript *s, lxb_dom_node_t *node, const char *selector, int all) {
    Query q = {s, all ? JS_NewArray(s->context) : JS_NewInt32(s->context, 0), 0, all};
    lxb_css_parser_t *p = lxb_css_parser_create();
    lxb_selectors_t *select = NULL;
    lxb_css_selector_list_t *list = NULL;
    if (!p || strlen(selector) > 512 || lxb_css_parser_init(p, NULL) != LXB_STATUS_OK)
        goto done;
    list = lxb_css_selectors_parse(p, (const uint8_t *)selector, strlen(selector));
    if (!list)
        goto done;
    select = lxb_selectors_create();
    if (!select || lxb_selectors_init(select) != LXB_STATUS_OK)
        goto done;
    lxb_selectors_opt_set(select, LXB_SELECTORS_OPT_MATCH_FIRST);
    lxb_selectors_find(select, node, list, query_match, &q);
done:
    if (select)
        lxb_selectors_destroy(select, true);
    if (p)
        lxb_css_parser_destroy(p, true);
    if (list)
        lxb_css_selector_list_destroy_memory(list);
    return q.result;
}
typedef struct {
    char *data;
    size_t length;
} HtmlOutput;
static lxb_status_t html_output(const uint8_t *data, size_t len, void *opaque) {
    HtmlOutput *o = opaque;
    if (len > 65536 - o->length)
        return LXB_STATUS_ERROR_SMALL_BUFFER;
    memcpy(o->data + o->length, data, len);
    o->length += len;
    return LXB_STATUS_OK;
}
static JSValue native_dom(JSContext *ctx, JSValueConst self, int argc, JSValueConst *argv) {
    (void)self;
    BrowserScript *s = JS_GetContextOpaque(ctx);
    BrowserDocument *d = s->doc;
    if (argc < 2)
        return JS_UNDEFINED;
    const char *op = JS_ToCString(ctx, argv[0]);
    int id = 0;
    JS_ToInt32(ctx, &id, argv[1]);
    if (!op)
        return JS_EXCEPTION;
    lxb_dom_node_t *node = id > 0 && (unsigned)id <= s->node_count ? s->nodes[id - 1]
                           : id == 0                               ? lxb_dom_interface_node(d->dom)
                                                                   : NULL;
    const char *a = NULL, *b = NULL;
    size_t alen = 0, blen = 0;
    JSValue out = JS_UNDEFINED;
    if (argc > 2) {
        a = JS_ToCStringLen(ctx, &alen, argv[2]);
        if (!a) {
            out = JS_EXCEPTION;
            goto done;
        }
    }
    if (argc > 3) {
        b = JS_ToCStringLen(ctx, &blen, argv[3]);
        if (!b) {
            out = JS_EXCEPTION;
            goto done;
        }
    }
    if (alen > 65536 || blen > 65536) {
        out = JS_ThrowRangeError(ctx, "DOM string limit");
        goto done;
    }
    if (!strcmp(op, "now")) {
        out = JS_NewFloat64(ctx, timer_get_ticks());
        goto done;
    }
    if (!strcmp(op, "log")) {
        boot_trace("[PAGE] ");
        if (a)
            boot_trace(a);
        boot_trace("\r\n");
        goto done;
    }
    if (!node) {
        out = JS_ThrowTypeError(ctx, "Detached or replaced DOM handle");
        goto done;
    }
    if (!strcmp(op, "body"))
        out = JS_NewInt32(ctx, handle(s, lxb_dom_interface_node(d->dom->body)));
    else if (!strcmp(op, "head"))
        out = JS_NewInt32(ctx, handle(s, lxb_dom_interface_node(d->dom->head)));
    else if (!strcmp(op, "root"))
        out = JS_NewInt32(ctx, handle(s, lxb_dom_interface_node(d->dom->dom_document.element)));
    else if (!strcmp(op, "url"))
        out = JS_NewString(ctx, d->origin);
    else if (!strcmp(op, "title")) {
        browser_document_refresh_title(d);
        out = JS_NewString(ctx, d->title);
    } else if (!strcmp(op, "setTitle") && a) {
        lxb_html_document_title_set(d->dom, (const uint8_t *)a, alen);
        browser_document_refresh_title(d);
        d->dirty = 1;
    } else if (!strcmp(op, "query") && a)
        out = query(s, node, a, 0);
    else if (!strcmp(op, "queryAll") && a)
        out = query(s, node, a, 1);
    else if (!strcmp(op, "id") && a) {
        lxb_dom_node_t *root = lxb_dom_interface_node(d->dom);
        out = JS_NewInt32(ctx, 0);
        unsigned visits = 0;
        for (lxb_dom_node_t *n = root; n && visits++ < 65536; n = browser_next_node(n, root))
            if (n->type == LXB_DOM_NODE_TYPE_ELEMENT) {
                size_t len;
                const uint8_t *v = browser_attribute(n, "id", &len);
                if (v && len == alen && !memcmp(v, a, len)) {
                    out = JS_NewInt32(ctx, handle(s, n));
                    break;
                }
            }
    } else if (!strcmp(op, "text")) {
        size_t len;
        uint8_t *v = lxb_dom_node_text_content(node, &len);
        out = v ? JS_NewStringLen(ctx, (const char *)v, len) : JS_NewString(ctx, "");
        if (v)
            lxb_dom_document_destroy_text(node->owner_document, v);
    } else if (!strcmp(op, "html")) {
        HtmlOutput o = {kmalloc(65537), 0};
        if (!o.data) {
            out = JS_ThrowOutOfMemory(ctx);
            goto done;
        }
        if (lxb_html_serialize_deep_cb(node, html_output, &o) == LXB_STATUS_OK)
            out = JS_NewStringLen(ctx, o.data, o.length);
        else
            out = JS_ThrowRangeError(ctx, "HTML serialization limit");
        kfree(o.data);
    } else if ((!strcmp(op, "setText") || !strcmp(op, "setHTML")) && a) {
        if (s->mutation_bytes + alen > 512 * 1024) {
            out = JS_ThrowRangeError(ctx, "DOM mutation budget");
            goto done;
        }
        if (node->type == LXB_DOM_NODE_TYPE_DOCUMENT) {
            out = JS_ThrowTypeError(ctx, "Cannot replace document");
            goto done;
        }
        s->mutation_bytes += alen;
        invalidate_children(s, node);
        if (!strcmp(op, "setText"))
            lxb_dom_node_text_content_set(node, (const uint8_t *)a, alen);
        else if (node->type == LXB_DOM_NODE_TYPE_ELEMENT)
            lxb_html_element_inner_html_set(lxb_html_interface_element(node), (const uint8_t *)a,
                                            alen);
        d->dirty = 1;
    } else if (!strcmp(op, "attr") && a) {
        size_t len;
        const uint8_t *v =
            node->type == LXB_DOM_NODE_TYPE_ELEMENT ? browser_attribute(node, a, &len) : NULL;
        out = v ? JS_NewStringLen(ctx, (const char *)v, len) : JS_NULL;
    } else if (!strcmp(op, "setAttr") && a && b && node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
        if (s->mutation_bytes + alen + blen > 512 * 1024) {
            out = JS_ThrowRangeError(ctx, "DOM mutation budget");
            goto done;
        }
        s->mutation_bytes += alen + blen;
        lxb_dom_element_set_attribute(lxb_dom_interface_element(node), (const uint8_t *)a, alen,
                                      (const uint8_t *)b, blen);
        d->dirty = 1;
    } else if (!strcmp(op, "removeAttr") && a && node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
        lxb_dom_element_remove_attribute(lxb_dom_interface_element(node), (const uint8_t *)a, alen);
        d->dirty = 1;
    } else if (!strcmp(op, "tag")) {
        size_t len;
        const uint8_t *v = node->type == LXB_DOM_NODE_TYPE_ELEMENT
                               ? lxb_dom_element_tag_name(lxb_dom_interface_element(node), &len)
                               : NULL;
        out = v ? JS_NewStringLen(ctx, (const char *)v, len) : JS_NewString(ctx, "");
    } else if (!strcmp(op, "parent"))
        out = JS_NewInt32(ctx, handle(s, node->parent));
    else if (!strcmp(op, "children")) {
        out = JS_NewArray(ctx);
        unsigned k = 0;
        for (lxb_dom_node_t *n = node->first_child; n && k < 256; n = n->next)
            if (n->type == LXB_DOM_NODE_TYPE_ELEMENT)
                JS_SetPropertyUint32(ctx, out, k++, JS_NewInt32(ctx, handle(s, n)));
    } else if ((!strcmp(op, "create") || !strcmp(op, "createText")) && a) {
        if (s->node_count == BROWSER_NODES || s->mutation_bytes + alen > 512 * 1024) {
            out = JS_ThrowRangeError(ctx, "DOM node limit");
            goto done;
        }
        lxb_dom_node_t *n = !strcmp(op, "create")
                                ? lxb_dom_interface_node(lxb_dom_document_create_element(
                                      &d->dom->dom_document, (const uint8_t *)a, alen, NULL))
                                : lxb_dom_interface_node(lxb_dom_document_create_text_node(
                                      &d->dom->dom_document, (const uint8_t *)a, alen));
        s->mutation_bytes += alen;
        out = n ? JS_NewInt32(ctx, handle(s, n)) : JS_ThrowOutOfMemory(ctx);
    } else if (!strcmp(op, "append") && argc > 2) {
        int child = 0;
        JS_ToInt32(ctx, &child, argv[2]);
        lxb_dom_node_t *n =
            child > 0 && (unsigned)child <= s->node_count ? s->nodes[child - 1] : NULL;
        if (!n || node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
            out = JS_ThrowTypeError(ctx, "Invalid append");
            goto done;
        }
        unsigned depth = 0;
        for (lxb_dom_node_t *p = node; p; p = p->parent)
            if (p == n || ++depth > 128) {
                out = JS_ThrowTypeError(ctx, "DOM cycle or depth limit");
                goto done;
            }
        if (n->parent)
            lxb_dom_node_remove_wo_events(n);
        lxb_dom_node_insert_child_wo_events(node, n);
        d->dirty = 1;
    } else if (!strcmp(op, "remove") && id) {
        lxb_dom_node_remove_wo_events(node);
        d->dirty = 1;
    }
done:
    if (a)
        JS_FreeCString(ctx, a);
    if (b)
        JS_FreeCString(ctx, b);
    JS_FreeCString(ctx, op);
    return out;
}
static const char bootstrap[] =
#include "bootstrap.inc"
    ;
static int ensure(BrowserDocument *d) {
    if (d->script)
        return d->script->context ? 0 : -1;
    BrowserScript *s = kcalloc(1, sizeof(*s));
    if (!s)
        return -1;
    d->script = s;
    s->doc = d;
    s->runtime = JS_NewRuntime2(&allocator, NULL);
    if (!s->runtime)
        return -1;
    JS_SetMemoryLimit(s->runtime, 8 * 1024 * 1024);
    JS_SetMaxStackSize(s->runtime, 48 * 1024);
    JS_SetInterruptHandler(s->runtime, interrupt, s);
    s->context = JS_NewContext(s->runtime);
    if (!s->context)
        return -1;
    JS_SetContextOpaque(s->context, s);
    JSValue global = JS_GetGlobalObject(s->context);
    JS_SetPropertyStr(s->context, global, "__dom",
                      JS_NewCFunction(s->context, native_dom, "__dom", 4));
    JS_FreeValue(s->context, global);
    begin(s);
    JSValue result =
        JS_Eval(s->context, bootstrap, sizeof(bootstrap) - 1, "phobos-dom.js", JS_EVAL_TYPE_GLOBAL);
    int failed = JS_IsException(result);
    if (failed)
        exception(s);
    JS_FreeValue(s->context, result);
    return failed ? -1 : 0;
}
static void jobs(BrowserScript *s) {
    for (unsigned i = 0; i < 32 && !s->stopped && JS_IsJobPending(s->runtime); i++) {
        JSContext *ctx;
        int result = JS_ExecutePendingJob(s->runtime, &ctx);
        if (result < 0) {
            exception(s);
            break;
        }
    }
}
int browser_script_eval(BrowserDocument *d, const char *source, size_t length) {
    if (!d || !d->dom || length > 65536 || ensure(d))
        return -1;
    BrowserScript *s = d->script;
    if (s->stopped)
        return -1;
    char *copy = kmalloc(length + 1);
    if (!copy)
        return -1;
    memcpy(copy, source, length);
    copy[length] = 0;
    begin(s);
    JSValue result = JS_Eval(s->context, copy, length, "page.js", JS_EVAL_TYPE_GLOBAL);
    kfree(copy);
    int failed = JS_IsException(result);
    if (failed)
        exception(s);
    JS_FreeValue(s->context, result);
    if (!failed)
        jobs(s);
    browser_document_refresh_title(d);
    return failed ? -1 : 0;
}
static int invoke(BrowserScript *s, const char *name, int argc, JSValue *args) {
    if (!s || !s->context || s->stopped)
        return 0;
    begin(s);
    JSValue global = JS_GetGlobalObject(s->context),
            fn = JS_GetPropertyStr(s->context, global, name);
    JSValue result = JS_Call(s->context, fn, global, argc, args);
    int value = 0;
    if (JS_IsException(result))
        exception(s);
    else
        value = JS_ToBool(s->context, result);
    JS_FreeValue(s->context, result);
    JS_FreeValue(s->context, fn);
    JS_FreeValue(s->context, global);
    jobs(s);
    return value;
}
void browser_script_start(BrowserDocument *d) {
    if (!d || !d->dom || ensure(d))
        return;
    /* Snapshot scripts before evaluation; DOM mutations cannot invalidate the iterator. */
    char *scripts[24] = {0};
    size_t lengths[24] = {0};
    unsigned count = 0;
    lxb_dom_node_t *root = lxb_dom_interface_node(d->dom);
    unsigned visits = 0;
    for (lxb_dom_node_t *n = root; n && visits++ < 65536 && count < 24;
         n = browser_next_node(n, root))
        if (n->local_name == LXB_TAG_SCRIPT && n->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            size_t len;
            const uint8_t *type = browser_attribute(n, "type", &len);
            if (type && len && (len != 15 || memcmp(type, "text/javascript", 15)) &&
                (len != 22 || memcmp(type, "application/javascript", 22)))
                continue;
            const uint8_t *src = browser_attribute(n, "src", &len);
            uint8_t *owned = NULL;
            const uint8_t *text = NULL;
            if (src) {
                for (unsigned i = 0; i < d->resource_count; i++)
                    if (d->resources[i].node == n &&
                        d->resources[i].kind == BROWSER_RESOURCE_SCRIPT) {
                        text = d->resources[i].data;
                        len = d->resources[i].length;
                        break;
                    }
            } else {
                owned = lxb_dom_node_text_content(n, &len);
                text = owned;
            }
            if (text && len <= 65536) {
                scripts[count] = kmalloc(len + 1);
                if (scripts[count]) {
                    memcpy(scripts[count], text, len);
                    scripts[count][len] = 0;
                    lengths[count++] = len;
                }
            }
            if (owned)
                lxb_dom_document_destroy_text(n->owner_document, owned);
        }
    for (unsigned i = 0; i < count; i++) {
        browser_script_eval(d, scripts[i], lengths[i]);
        kfree(scripts[i]);
    }
    invoke(d->script, "__ready", 0, NULL);
    browser_document_refresh_title(d);
}
int browser_script_click(BrowserDocument *d, lxb_dom_node_t *node) {
    if (!d || !d->script || !d->script->context)
        return 0;
    BrowserScript *s = d->script;
    JSValue args[] = {JS_NewInt32(s->context, handle(s, node)), JS_NewString(s->context, "click")};
    int result = invoke(s, "__dispatch", 2, args);
    JS_FreeValue(s->context, args[1]);
    browser_document_refresh_title(d);
    return result;
}
int browser_script_tick(BrowserDocument *d) {
    if (!d || !d->script || !d->script->context || d->script->stopped)
        return d && d->dirty;
    BrowserScript *s = d->script;
    uint32_t now = timer_get_ticks();
    if ((uint32_t)(now - s->last_tick) < 10)
        return d->dirty;
    s->last_tick = now;
    invoke(s, "__pump", 0, NULL);
    return d->dirty;
}
void browser_script_destroy(BrowserDocument *d) {
    BrowserScript *s = d->script;
    if (!s)
        return;
    if (s->context)
        JS_FreeContext(s->context);
    if (s->runtime)
        JS_FreeRuntime(s->runtime);
    kfree(s);
    d->script = NULL;
}
