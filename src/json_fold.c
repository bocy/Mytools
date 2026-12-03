#include "json_fold.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct FoldRange {
    int open_line;
    int close_line;
    int kind; /* 0 object, 1 array */
    int count;
    int collapsed;
} FoldRange;

struct JsonFold {
    char* full;
    char* line_store;
    char** lines;
    int nlines;
    FoldRange* ranges;
    int nranges;
    int* map_src;
    int* map_fold;
    int nmap;
    char* display;
};

typedef struct Buf {
    char* data;
    size_t len;
    size_t cap;
} Buf;

static int buf_add(Buf* b, const char* s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 128;
        while (cap < b->len + n + 1) {
            if (cap > (size_t)-1 / 2) return 0;
            cap *= 2;
        }
        {
            char* p = (char*)realloc(b->data, cap);
            if (!p) return 0;
            b->data = p;
            b->cap = cap;
        }
    }
    if (n) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 1;
}

static int buf_str(Buf* b, const char* s) {
    return buf_add(b, s, strlen(s));
}

static int buf_ch(Buf* b, char c) {
    return buf_add(b, &c, 1);
}

JsonFold* json_fold_new(void) {
    JsonFold* f = (JsonFold*)calloc(1, sizeof(JsonFold));
    return f;
}

static void fold_reset(JsonFold* fold) {
    free(fold->full);
    free(fold->line_store);
    free(fold->lines);
    free(fold->ranges);
    free(fold->map_src);
    free(fold->map_fold);
    free(fold->display);
    memset(fold, 0, sizeof *fold);
}

void json_fold_free(JsonFold* fold) {
    if (!fold) return;
    fold_reset(fold);
    free(fold);
}

static int indent_of(const char* s) {
    int n = 0;
    while (s[n] == ' ') n++;
    return n;
}

static int is_close_line(const char* s) {
    int i = indent_of(s);
    return s[i] == '}' || s[i] == ']';
}

static int open_kind(const char* s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == ',')) n--;
    if (n == 0) return -1;
    if (s[n - 1] == '{') return 0;
    if (s[n - 1] == '[') return 1;
    return -1;
}

static int push_range(JsonFold* fold, int open_line, int kind) {
    FoldRange* p;
    if (fold->nranges > 1000000) return -1;
    p = (FoldRange*)realloc(fold->ranges, (size_t)(fold->nranges + 1) * sizeof(FoldRange));
    if (!p) return -1;
    fold->ranges = p;
    memset(&fold->ranges[fold->nranges], 0, sizeof(FoldRange));
    fold->ranges[fold->nranges].open_line = open_line;
    fold->ranges[fold->nranges].close_line = -1;
    fold->ranges[fold->nranges].kind = kind;
    fold->nranges++;
    return fold->nranges - 1;
}

static int build_ranges(JsonFold* fold) {
    typedef struct {
        int range;
        int indent;
    } Frame;
    Frame stack[64];
    int sp = 0;
    int i;
    for (i = 0; i < fold->nlines; i++) {
        const char* line = fold->lines[i];
        int ind = indent_of(line);
        int kind;
        if (is_close_line(line)) {
            while (sp > 0 && stack[sp - 1].indent >= ind) {
                fold->ranges[stack[sp - 1].range].close_line = i;
                sp--;
            }
            continue;
        }
        if (sp > 0 && ind == stack[sp - 1].indent + 2) fold->ranges[stack[sp - 1].range].count++;
        kind = open_kind(line);
        if (kind >= 0 && sp < 64) {
            int id = push_range(fold, i, kind);
            if (id < 0) return 0;
            stack[sp].range = id;
            stack[sp].indent = ind;
            sp++;
        }
    }
    /* Drop containers that never closed, or that sit on one line. */
    {
        int w = 0;
        for (i = 0; i < fold->nranges; i++) {
            if (fold->ranges[i].close_line > fold->ranges[i].open_line) {
                if (w != i) fold->ranges[w] = fold->ranges[i];
                w++;
            }
        }
        fold->nranges = w;
    }
    return 1;
}

static int split_lines(JsonFold* fold, const char* pretty) {
    size_t n;
    int count = 1;
    size_t i;
    int k;
    char* start;
    if (!pretty) pretty = "";
    n = strlen(pretty);
    fold->full = (char*)malloc(n + 1);
    fold->line_store = (char*)malloc(n + 1);
    if (!fold->full || !fold->line_store) return 0;
    memcpy(fold->full, pretty, n + 1);
    /* Copy, dropping CR so lines split only on LF. */
    {
        size_t j = 0;
        for (i = 0; i < n; i++) {
            if (pretty[i] == '\r') continue;
            fold->line_store[j++] = pretty[i];
        }
        fold->line_store[j] = '\0';
        n = j;
    }
    if (n == 0) {
        fold->nlines = 0;
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (fold->line_store[i] == '\n') count++;
    }
    if (fold->line_store[n - 1] == '\n') count--;
    fold->lines = (char**)calloc((size_t)count, sizeof(char*));
    if (!fold->lines) return 0;
    fold->nlines = count;
    start = fold->line_store;
    k = 0;
    for (i = 0; i < n && k < count; i++) {
        if (fold->line_store[i] == '\n') {
            fold->line_store[i] = '\0';
            fold->lines[k++] = start;
            start = fold->line_store + i + 1;
        }
    }
    if (k < count) fold->lines[k++] = start;
    fold->nlines = k;
    return 1;
}

static int hidden_by_fold(const JsonFold* fold, int line) {
    int i;
    for (i = 0; i < fold->nranges; i++) {
        if (fold->ranges[i].collapsed && line > fold->ranges[i].open_line && line <= fold->ranges[i].close_line) return 1;
    }
    return 0;
}

static int range_opening(const JsonFold* fold, int line) {
    int i;
    for (i = 0; i < fold->nranges; i++) {
        if (fold->ranges[i].open_line == line) return i;
    }
    return -1;
}

static int render(JsonFold* fold) {
    Buf b;
    int i;
    int cap;
    memset(&b, 0, sizeof b);
    free(fold->display);
    free(fold->map_src);
    free(fold->map_fold);
    fold->display = NULL;
    fold->map_src = NULL;
    fold->map_fold = NULL;
    fold->nmap = 0;
    cap = fold->nlines > 0 ? fold->nlines : 1;
    fold->map_src = (int*)malloc((size_t)cap * sizeof(int));
    fold->map_fold = (int*)malloc((size_t)cap * sizeof(int));
    if (!fold->map_src || !fold->map_fold) return 0;
    for (i = 0; i < fold->nlines; i++) {
        int id;
        char summary[160];
        const char* line;
        int ind;
        const char* rest;
        size_t rn;
        if (hidden_by_fold(fold, i)) continue;
        if (fold->nmap >= cap) return 0;
        id = range_opening(fold, i);
        line = fold->lines[i];
        fold->map_src[fold->nmap] = i;
        fold->map_fold[fold->nmap] = id;
        fold->nmap++;
        if (fold->nmap > 1 && !buf_ch(&b, '\n')) return 0;
        if (id >= 0 && fold->ranges[id].collapsed) {
            ind = indent_of(line);
            rest = line + ind;
            rn = strlen(rest);
            while (rn > 0 && (rest[rn - 1] == ' ' || rest[rn - 1] == '\t' || rest[rn - 1] == ',')) rn--;
            if (rn > 0 && (rest[rn - 1] == '{' || rest[rn - 1] == '[')) rn--;
            while (rn > 0 && rest[rn - 1] == ' ') rn--;
            if (fold->ranges[id].kind == 1) snprintf(summary, sizeof summary, "数组 (%d)", fold->ranges[id].count);
            else snprintf(summary, sizeof summary, "对象 (%d)", fold->ranges[id].count);
            if (!buf_str(&b, "+ ")) return 0;
            if (!buf_add(&b, line, (size_t)ind)) return 0;
            if (rn && !buf_add(&b, rest, rn)) return 0;
            if (rn && !buf_ch(&b, ' ')) return 0;
            if (!buf_str(&b, summary)) return 0;
        } else if (id >= 0) {
            if (!buf_str(&b, "- ")) return 0;
            if (!buf_str(&b, line)) return 0;
        } else {
            if (!buf_str(&b, "  ")) return 0;
            if (!buf_str(&b, line)) return 0;
        }
    }
    if (!b.data) {
        b.data = (char*)calloc(1, 1);
        if (!b.data) return 0;
    }
    fold->display = b.data;
    return 1;
}

int json_fold_set(JsonFold* fold, const char* pretty) {
    if (!fold) return 0;
    fold_reset(fold);
    if (!split_lines(fold, pretty)) return 0;
    if (!build_ranges(fold)) return 0;
    if (!render(fold)) return 0;
    return 1;
}

const char* json_fold_full(const JsonFold* fold) {
    if (!fold || !fold->full) return "";
    return fold->full;
}

const char* json_fold_display(const JsonFold* fold) {
    if (!fold || !fold->display) return "";
    return fold->display;
}

int json_fold_display_lines(const JsonFold* fold) {
    if (!fold) return 0;
    return fold->nmap;
}

static int innermost(const JsonFold* fold, int src) {
    int i;
    int best = -1;
    int best_span = 0x7fffffff;
    for (i = 0; i < fold->nranges; i++) {
        int span;
        if (src < fold->ranges[i].open_line || src > fold->ranges[i].close_line) continue;
        span = fold->ranges[i].close_line - fold->ranges[i].open_line;
        if (span < best_span) {
            best = i;
            best_span = span;
        }
    }
    return best;
}

int json_fold_toggle(JsonFold* fold, int disp_line, int* kind, int* count, int* collapsed) {
    int id;
    int src;
    if (!fold || disp_line < 0 || disp_line >= fold->nmap) return 0;
    id = fold->map_fold[disp_line];
    src = fold->map_src[disp_line];
    if (id < 0) id = innermost(fold, src);
    if (id < 0) return 0;
    fold->ranges[id].collapsed = !fold->ranges[id].collapsed;
    if (kind) *kind = fold->ranges[id].kind;
    if (count) *count = fold->ranges[id].count;
    if (collapsed) *collapsed = fold->ranges[id].collapsed;
    if (!render(fold)) return 0;
    return 1;
}
