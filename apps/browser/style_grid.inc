/* Bounded track grammar layered on Lexbor's declaration tokenizer. */
static void grid_trim(char *s) {
    size_t n = strlen(s), start = 0;
    while (start < n && (unsigned char)s[start] <= ' ')
        start++;
    while (n > start && (unsigned char)s[n - 1] <= ' ')
        n--;
    memmove(s, s + start, n - start);
    s[n - start] = 0;
}
static int grid_line(const char *v, int *out) {
    if (!strcmp(v, "auto")) {
        *out = 0;
        return 1;
    }
    int span = !strncmp(v, "span ", 5);
    if (span)
        v += 5;
    char *end;
    long n = strtol(v, &end, 10);
    if (end == v || *end || !n || n > 64 || n < -17 || (span && n < 1))
        return 0;
    *out = span ? -CSS_GRID_SPAN - (int)n : n < 0 ? -1000 + (int)n : (int)n;
    return 1;
}
static int grid_breadth(const char *v, int *out) {
    if (!strcmp(v, "auto")) {
        *out = -1;
        return 1;
    }
    if (!strcmp(v, "min-content")) {
        *out = -3;
        return 1;
    }
    if (!strcmp(v, "max-content")) {
        *out = -4;
        return 1;
    }
    char *end;
    long whole = strtol(v, &end, 10);
    int fraction = 0;
    if (*v == '-')
        return 0;
    if (*end == '.') {
        end++;
        for (int place = 100; place && *end >= '0' && *end <= '9'; place /= 10)
            fraction += (*end++ - '0') * place;
        while (*end >= '0' && *end <= '9')
            end++;
    }
    if (end != v && !strcmp(end, "fr")) {
        if ((v[0] == '.' && (v[1] < '0' || v[1] > '9')) || whole > 1000)
            return 0;
        *out = CSS_FR + (int)whole * 1000 + fraction;
        return 1;
    }
    return length(v, out);
}
static int grid_tracks(const char *raw, BrowserTracks *out, unsigned depth) {
    if (depth > 4 || strlen(raw) >= 256)
        return 0;
    char input[256];
    strcpy(input, raw);
    grid_trim(input);
    if (!strcmp(input, "none"))
        return depth == 0;
    char *p = input;
    while (*p) {
        while (*p && (unsigned char)*p <= ' ')
            p++;
        if (!*p)
            break;
        char *start = p;
        unsigned nesting = 0;
        while (*p) {
            if (*p == '(')
                nesting++;
            else if (*p == ')') {
                if (!nesting)
                    return 0;
                nesting--;
            }
            if (!nesting && (unsigned char)*p <= ' ')
                break;
            p++;
        }
        if (nesting)
            return 0;
        if (*p)
            *p++ = 0;
        if (!strncmp(start, "repeat(", 7)) {
            char *end;
            long count = strtol(start + 7, &end, 10);
            int auto_repeat = 0;
            if (!strncmp(start + 7, "auto-fit", 8)) {
                end = start + 15;
                count = 1;
                auto_repeat = 1;
            } else if (!strncmp(start + 7, "auto-fill", 9)) {
                end = start + 16;
                count = 1;
                auto_repeat = 2;
            }
            while (*end == ' ')
                end++;
            size_t n = strlen(start);
            if (end == start + 7 || *end != ',' || count < 1 || count > 16 || start[n - 1] != ')')
                return 0;
            start[n - 1] = 0;
            BrowserTracks nested = {0};
            if (!grid_tracks(end + 1, &nested, depth + 1) || !nested.count)
                return 0;
            if (auto_repeat) {
                if (depth || out->count || nested.count != 1 || *p || nested.track[0].min < 0 ||
                    nested.track[0].min >= CSS_FR || nested.track[0].min == 0)
                    return 0;
                out->auto_repeat = auto_repeat;
            }
            if (out->count + (unsigned)count * nested.count > BROWSER_GRID_TRACKS)
                return 0;
            for (long i = 0; i < count; i++)
                for (unsigned j = 0; j < nested.count; j++)
                    out->track[out->count++] = nested.track[j];
        } else {
            BrowserTrack t;
            if (!strncmp(start, "minmax(", 7)) {
                char *comma = strchr(start + 7, ',');
                size_t n = strlen(start);
                if (!comma || start[n - 1] != ')')
                    return 0;
                start[n - 1] = 0;
                *comma++ = 0;
                grid_trim(start + 7);
                grid_trim(comma);
                if (!grid_breadth(start + 7, &t.min) || !grid_breadth(comma, &t.max) ||
                    t.min >= CSS_FR)
                    return 0;
            } else {
                if (!grid_breadth(start, &t.max))
                    return 0;
                t.min = t.max >= CSS_FR ? -1 : t.max;
            }
            if (out->count == BROWSER_GRID_TRACKS)
                return 0;
            out->track[out->count++] = t;
        }
    }
    return out->count > 0;
}
