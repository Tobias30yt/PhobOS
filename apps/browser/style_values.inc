/* Temporary cascade data. Values are resolved after all declarations, so a
 * variable can be declared after its use and inherit from an ancestor. */
#define CSS_VALUES 512
typedef struct {
    BrowserStyle *style;
    uint64_t rank;
    char name[64], raw[256], resolved[256];
    unsigned state, visited;
} CustomValue;
typedef struct {
    BrowserStyle *style;
    uint64_t rank;
    char name[64], raw[256];
} PendingValue;
typedef struct {
    BrowserDocument *doc;
    CustomValue vars[CSS_VALUES];
    PendingValue pending[CSS_VALUES];
    unsigned var_count, pending_count;
    CustomValue *path[17];
} Cascade;
static void trim(char *s) {
    size_t n = strlen(s), start = 0;
    while (start < n && (unsigned char)s[start] <= ' ')
        start++;
    while (n > start && (unsigned char)s[n - 1] <= ' ')
        n--;
    memmove(s, s + start, n - start);
    s[n - start] = 0;
}
static CustomValue *lookup(Cascade *c, lxb_dom_node_t *node, const char *name) {
    for (unsigned depth = 0; node && depth < 128; node = node->parent, depth++)
        for (unsigned i = 0; i < c->var_count; i++)
            if (c->vars[i].style->node == node && !strcmp(c->vars[i].name, name))
                return &c->vars[i];
    return NULL;
}
static int substitute(Cascade *, lxb_dom_node_t *, const char *, char *, unsigned);
/* Dependency cycles include references in fallbacks, even unused fallbacks.
 * Only members of the cycle become invalid; callers may still use a fallback. */
static void dependencies(Cascade *c, CustomValue *v, unsigned depth) {
    if (v->visited == 2)
        return;
    if (v->visited == 1) {
        unsigned begin = 0;
        while (begin < depth && c->path[begin] != v)
            begin++;
        for (unsigned i = begin; i < depth; i++)
            c->path[i]->state = 3;
        return;
    }
    if (depth == 16) {
        v->state = 3;
        return;
    }
    v->visited = 1;
    c->path[depth] = v;
    int quote = 0;
    for (const char *p = v->raw; *p; p++) {
        if (*p == '\\' && p[1]) {
            p++;
            continue;
        }
        if (*p == '\'' || *p == '"') {
            if (quote == *p)
                quote = 0;
            else if (!quote)
                quote = *p;
            continue;
        }
        if (quote || strncmp(p, "var(", 4))
            continue;
        const char *name = p + 4, *end = name;
        while (*end && *end != ',' && *end != ')')
            end++;
        size_t n = (size_t)(end - name);
        char key[64];
        if (n >= sizeof(key))
            continue;
        memcpy(key, name, n);
        key[n] = 0;
        trim(key);
        CustomValue *target = lookup(c, v->style->node, key);
        if (target)
            dependencies(c, target, depth + 1);
    }
    v->visited = 2;
}
static int resolve(Cascade *c, CustomValue *v, unsigned depth) {
    if (v->state == 2)
        return 1;
    if (v->state == 1 || v->state == 3 || depth > 16) {
        v->state = 3;
        return 0;
    }
    v->state = 1;
    int ok;
    if (!strcmp(v->raw, "initial"))
        ok = 0;
    else if (!strcmp(v->raw, "inherit") || !strcmp(v->raw, "unset")) {
        CustomValue *parent = lookup(c, v->style->node->parent, v->name);
        ok = parent && resolve(c, parent, depth + 1);
        if (ok)
            strcpy(v->resolved, parent->resolved);
    } else
        ok = substitute(c, v->style->node, v->raw, v->resolved, depth + 1);
    if (v->state == 3)
        ok = 0;
    v->state = ok ? 2 : 3;
    return ok;
}
static int substitute(Cascade *c, lxb_dom_node_t *node, const char *raw, char *out,
                      unsigned depth) {
    if (depth > 16)
        return 0;
    size_t used = 0;
    int quote = 0;
    while (*raw) {
        if (*raw == '\\' && raw[1]) {
            if (used + 2 >= 256)
                return 0;
            out[used++] = *raw++;
            out[used++] = *raw++;
            continue;
        }
        if (*raw == '\'' || *raw == '"') {
            if (quote == *raw)
                quote = 0;
            else if (!quote)
                quote = *raw;
        }
        if (!quote && !strncmp(raw, "var(", 4)) {
            const char *start = raw + 4, *p = start, *comma = NULL;
            unsigned nesting = 1;
            int q = 0;
            for (; *p && nesting; p++) {
                if (*p == '\\' && p[1]) {
                    p++;
                    continue;
                }
                if (*p == '\'' || *p == '"') {
                    if (q == *p)
                        q = 0;
                    else if (!q)
                        q = *p;
                    continue;
                }
                if (q)
                    continue;
                if (*p == '(')
                    nesting++;
                else if (*p == ')')
                    nesting--;
                else if (*p == ',' && nesting == 1 && !comma)
                    comma = p;
            }
            if (nesting)
                return 0;
            const char *end = p - 1;
            size_t n = (size_t)((comma ? comma : end) - start);
            char name[64], replacement[256];
            if (n >= sizeof(name))
                return 0;
            memcpy(name, start, n);
            name[n] = 0;
            trim(name);
            if (strncmp(name, "--", 2))
                return 0;
            CustomValue *v = lookup(c, node, name);
            if (v && resolve(c, v, depth + 1))
                strcpy(replacement, v->resolved);
            else {
                if (!comma)
                    return 0;
                char fallback[256];
                n = (size_t)(end - comma - 1);
                if (n >= sizeof(fallback))
                    return 0;
                memcpy(fallback, comma + 1, n);
                fallback[n] = 0;
                trim(fallback);
                if (!substitute(c, node, fallback, replacement, depth + 1))
                    return 0;
            }
            n = strlen(replacement);
            if (n >= 256 - used)
                return 0;
            memcpy(out + used, replacement, n);
            used += n;
            raw = p;
        } else {
            if (used == 255)
                return 0;
            out[used++] = *raw++;
        }
    }
    out[used] = 0;
    trim(out);
    return 1;
}
static void cascade_value(Cascade *c, BrowserStyle *s, const char *name, const char *raw,
                          uint64_t rank) {
    if (strlen(name) >= 64)
        return;
    if (!strncmp(name, "--", 2)) {
        CustomValue *v = NULL;
        for (unsigned i = 0; i < c->var_count; i++)
            if (c->vars[i].style == s && !strcmp(c->vars[i].name, name)) {
                v = &c->vars[i];
                break;
            }
        if (!v) {
            if (c->var_count == CSS_VALUES)
                goto limit;
            v = &c->vars[c->var_count++];
        }
        if (rank >= v->rank) {
            v->style = s;
            v->rank = rank;
            strcpy(v->name, name);
            strcpy(v->raw, raw);
            trim(v->raw);
        }
        return;
    }
    if (strstr(raw, "var(")) {
        if (c->pending_count == CSS_VALUES)
            goto limit;
        PendingValue *p = &c->pending[c->pending_count++];
        p->style = s;
        p->rank = rank;
        strcpy(p->name, name);
        strcpy(p->raw, raw);
        return;
    }
    apply_value(s, name, raw, rank);
    return;
limit:
    snprintf(c->doc->warning, sizeof(c->doc->warning), "CSS variable/declaration limit reached.");
}
static void resolve_pending(Cascade *c) {
    for (unsigned i = 0; i < c->var_count; i++)
        dependencies(c, &c->vars[i], 0);
    for (unsigned i = 0; i < c->pending_count; i++) {
        PendingValue *p = &c->pending[i];
        char resolved[256];
        /* An invalid computed value wins the cascade too: do not resurrect an
         * earlier declaration. Probe the shorthand's property mask first. */
        BrowserStyle probe = {0};
        apply_value(&probe, p->name, "0", 1);
        for (int k = 0; k < C_COUNT; k++)
            if (!strcmp(p->name, names[k]))
                probe.mask |= 1ull << k;
        if (!strcmp(p->name, "place-items"))
            probe.mask |= (1ull << C_ALIGN_ITEMS) | (1ull << C_JUSTIFY_ITEMS);
        if (!strcmp(p->name, "place-self"))
            probe.mask |= (1ull << C_ALIGN_SELF) | (1ull << C_JUSTIFY_SELF);
        if (!strcmp(p->name, "grid-column"))
            probe.mask |= (1ull << C_GRID_COL_START) | (1ull << C_GRID_COL_END);
        if (!strcmp(p->name, "grid-row"))
            probe.mask |= (1ull << C_GRID_ROW_START) | (1ull << C_GRID_ROW_END);
        if (!strcmp(p->name, "background"))
            probe.mask |= 1ull << C_BACKGROUND;
        if (!strcmp(p->name, "border"))
            probe.mask |= (1ull << C_BORDER) | (1ull << C_BORDER_COLOR);
        for (int k = 0; k < C_COUNT; k++)
            if ((probe.mask & (1ull << k)) && p->rank >= p->style->priority[k]) {
                p->style->mask &= ~(1ull << k);
                p->style->priority[k] = p->rank;
            }
        if (substitute(c, p->style->node, p->raw, resolved, 0))
            apply_value(p->style, p->name, resolved, p->rank);
    }
}
/* Width media features use the viewport, not a nested containing block.
 * Unknown features evaluate false; unsupported queries never apply globally. */
static int media_term(char *text, int width) {
    trim(text);
    int negate = 0;
    if (!strncmp(text, "not ", 4)) {
        negate = 1;
        text += 4;
    }
    if (!strncmp(text, "only ", 5))
        text += 5;
    int matches = 1, seen = 0;
    if (*text != '(') {
        char *end = text;
        while (*end && *end != ' ')
            end++;
        char saved = *end;
        *end = 0;
        matches = !strcmp(text, "screen") || !strcmp(text, "all");
        seen = 1;
        *end = saved;
        text = end;
    }
    while (*text) {
        while (*text == ' ')
            text++;
        if (!*text)
            break;
        if (seen) {
            if (strncmp(text, "and ", 4))
                return 0;
            text += 4;
            while (*text == ' ')
                text++;
        }
        if (*text++ != '(')
            return 0;
        char *end = strchr(text, ')');
        if (!end)
            return 0;
        *end = 0;
        char *colon = strchr(text, ':');
        if (!colon)
            return 0;
        *colon++ = 0;
        trim(text);
        trim(colon);
        int v, ok = length(colon, &v) && v >= 0;
        if (!strcmp(text, "min-width"))
            ok = ok && width >= v;
        else if (!strcmp(text, "max-width"))
            ok = ok && width <= v;
        else if (!strcmp(text, "width"))
            ok = ok && width == v;
        else
            ok = 0;
        matches = matches && ok;
        seen = 1;
        text = end + 1;
    }
    return seen && (negate ? !matches : matches);
}
static int media_matches(const uint8_t *raw, size_t n, int width) {
    if (n >= 256)
        return 0;
    char query[256];
    memcpy(query, raw, n);
    for (size_t i = 0; i < n; i++)
        if (query[i] == '\t' || query[i] == '\n' || query[i] == '\r' || query[i] == '\f')
            query[i] = ' ';
    query[n] = 0;
    char *start = query;
    for (char *p = query;; p++)
        if (*p == ',' || !*p) {
            char saved = *p;
            *p = 0;
            if (media_term(start, width))
                return 1;
            if (!saved)
                break;
            start = p + 1;
        }
    return 0;
}
