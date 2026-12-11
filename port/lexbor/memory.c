/* PhobOS implementation of Lexbor's public allocator port. All DOM and URL
 * allocations share a hard budget, separate from the rest of the kernel. */
#include "memory.h"
#include "lexbor/core/base.h"
#define BUDGET (12u * 1024u * 1024u)
typedef struct {
    size_t size;
    uint64_t align;
} Header;
static size_t used;
size_t ph_browser_parser_memory(void) { return used; }
void *lexbor_malloc(size_t size) {
    if (size > BUDGET - used || size > SIZE_MAX - sizeof(Header))
        return NULL;
    Header *h = kmalloc(sizeof(Header) + size);
    if (!h)
        return NULL;
    h->size = size;
    used += size;
    return h + 1;
}
void *lexbor_free(void *p) {
    if (p) {
        Header *h = (Header *)p - 1;
        used -= h->size;
        kfree(h);
    }
    return NULL;
}
void *lexbor_calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size)
        return NULL;
    size_t n = count * size;
    void *p = lexbor_malloc(n);
    if (p)
        memset(p, 0, n);
    return p;
}
void *lexbor_realloc(void *p, size_t size) {
    if (!p)
        return lexbor_malloc(size);
    if (!size)
        return lexbor_free(p);
    Header *h = (Header *)p - 1;
    size_t old = h->size;
    if (size > BUDGET - (used - old) || size > SIZE_MAX - sizeof(Header))
        return NULL;
    Header *next = krealloc(h, size + sizeof(Header));
    if (!next)
        return NULL;
    next->size = size;
    used = used - old + size;
    return next + 1;
}
