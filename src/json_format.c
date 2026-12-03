#include "json_format.h"
#include "utf8_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JSON_MAX_DEPTH 64
#define JSON_MAX_INPUT (16u * 1024u * 1024u)
#define JSON_MAX_OUTPUT (48u * 1024u * 1024u)

typedef struct Buf {
    char* data;
    size_t len;
    size_t cap;
} Buf;

typedef struct Parser {
    const unsigned char* s;
    size_t n;
    size_t i;
    int line;
    int col;
    int failed;
    int err_line;
    int err_col;
    char err[256];
} Parser;

static int buf_append(Buf* b, const char* s, size_t n) {
    if (b->len + n + 1 > JSON_MAX_OUTPUT) return 0;
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        while (cap < b->len + n + 1) {
            if (cap > JSON_MAX_OUTPUT / 2) {
                cap = JSON_MAX_OUTPUT;
                break;
            }
            cap *= 2;
        }
        if (cap < b->len + n + 1) return 0;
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

static int buf_puts(Buf* b, const char* s) {
    return buf_append(b, s, strlen(s));
}

static int buf_putc(Buf* b, char c) {
    return buf_append(b, &c, 1);
}

static int buf_indent(Buf* b, int depth) {
    int i;
    for (i = 0; i < depth; i++) {
        if (!buf_puts(b, "  ")) return 0;
    }
    return 1;
}

static int peek(const Parser* p) {
    if (p->i >= p->n) return -1;
    return p->s[p->i];
}

static int nextc(Parser* p) {
    unsigned char c;
    if (p->i >= p->n) return -1;
    c = p->s[p->i++];
    if (c == '\n') {
        p->line++;
        p->col = 1;
    } else if (c == '\r') {
        if (p->i < p->n && p->s[p->i] == '\n') p->i++;
        p->line++;
        p->col = 1;
    } else {
        p->col++;
    }
    return c;
}

static int fail(Parser* p, const char* msg) {
    if (!p->failed) {
        p->failed = 1;
        p->err_line = p->line;
        p->err_col = p->col;
        snprintf(p->err, sizeof p->err, "JSON 无效（第 %d 行，第 %d 列）：%s", p->line, p->col, msg);
    }
    return 0;
}

static void copy_error(JsonResult* r, const Parser* p) {
    snprintf(r->error, sizeof r->error, "%s", p->err[0] ? p->err : "JSON 无效");
    r->err_line = p->err_line;
    r->err_col = p->err_col;
}

static int fail_oom(Parser* p) {
    if (!p->failed) {
        p->failed = 1;
        snprintf(p->err, sizeof p->err, "内存不足或结果过大");
    }
    return 0;
}

static void skip_ws(Parser* p) {
    for (;;) {
        int c = peek(p);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') nextc(p);
        else break;
    }
}

static int is_hex(int c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int parse_string(Parser* p, Buf* b) {
    size_t start;
    if (peek(p) != '"') return fail(p, "期望字符串");
    start = p->i;
    nextc(p);
    while (p->i < p->n) {
        unsigned char c = p->s[p->i];
        if (c == '"') {
            nextc(p);
            if (!buf_append(b, (const char*)p->s + start, p->i - start)) return fail_oom(p);
            return 1;
        }
        if (c == '\\') {
            int e;
            if (p->i + 1 >= p->n) return fail(p, "字符串未结束");
            e = p->s[p->i + 1];
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
                nextc(p);
                nextc(p);
                continue;
            }
            if (e == 'u') {
                int k;
                nextc(p); /* backslash */
                nextc(p); /* u */
                for (k = 0; k < 4; k++) {
                    if (!is_hex(peek(p))) return fail(p, "Unicode 转义必须是四位十六进制");
                    nextc(p);
                }
                continue;
            }
            nextc(p); /* sit on the bad escape so the column matches it */
            return fail(p, "非法转义");
        }
        if (c < 0x20) return fail(p, "字符串中有未转义的控制字符");
        if (c < 0x80) {
            nextc(p);
            continue;
        }
        {
            int w = utf8_seq_len(p->s + p->i, p->n - p->i);
            int k;
            if (w < 0) return fail(p, "字符串不是有效的 UTF-8");
            for (k = 0; k < w; k++) {
                p->i++;
                if (k == 0) p->col++;
            }
        }
    }
    return fail(p, "字符串未结束");
}

static int parse_number(Parser* p, Buf* b) {
    size_t start = p->i;
    int c = peek(p);
    if (c == '-') {
        nextc(p);
        c = peek(p);
    }
    if (c < '0' || c > '9') return fail(p, "非法数字");
    if (c == '0') {
        nextc(p);
        if (peek(p) >= '0' && peek(p) <= '9') return fail(p, "数字不能有前导零");
    } else {
        while (peek(p) >= '0' && peek(p) <= '9') nextc(p);
    }
    if (peek(p) == '.') {
        nextc(p);
        if (peek(p) < '0' || peek(p) > '9') return fail(p, "小数点后需要数字");
        while (peek(p) >= '0' && peek(p) <= '9') nextc(p);
    }
    c = peek(p);
    if (c == 'e' || c == 'E') {
        nextc(p);
        c = peek(p);
        if (c == '+' || c == '-') nextc(p);
        if (peek(p) < '0' || peek(p) > '9') return fail(p, "指数部分不完整");
        while (peek(p) >= '0' && peek(p) <= '9') nextc(p);
    }
    if (!buf_append(b, (const char*)p->s + start, p->i - start)) return fail_oom(p);
    return 1;
}

static int parse_literal(Parser* p, Buf* b, const char* lit) {
    size_t n = strlen(lit);
    size_t k;
    int c;
    for (k = 0; k < n; k++) {
        if (peek(p) != (unsigned char)lit[k]) return fail(p, "非法的值");
        nextc(p);
    }
    c = peek(p);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
        return fail(p, "非法的值");
    }
    if (!buf_puts(b, lit)) return fail_oom(p);
    return 1;
}

static int parse_value(Parser* p, Buf* b, int pretty, int depth);

static int next_nonws_is(Parser* p, char expect) {
    size_t i = p->i;
    int line = p->line;
    int col = p->col;
    int yes;
    skip_ws(p);
    yes = peek(p) == (unsigned char)expect;
    p->i = i;
    p->line = line;
    p->col = col;
    return yes;
}

static int parse_object(Parser* p, Buf* b, int pretty, int depth) {
    nextc(p); /* { */
    if (next_nonws_is(p, '}')) {
        skip_ws(p);
        nextc(p);
        if (!buf_puts(b, "{}")) return fail_oom(p);
        return 1;
    }
    if (pretty) {
        if (!buf_puts(b, "{\n")) return fail_oom(p);
    } else if (!buf_putc(b, '{')) {
        return fail_oom(p);
    }
    for (;;) {
        skip_ws(p);
        if (pretty && !buf_indent(b, depth + 1)) return fail_oom(p);
        if (peek(p) != '"') {
            if (peek(p) < 0) return fail(p, "对象未结束");
            return fail(p, "对象的键必须是字符串");
        }
        if (!parse_string(p, b)) return 0;
        skip_ws(p);
        if (peek(p) != ':') return fail(p, "期望冒号");
        nextc(p);
        if (pretty) {
            if (!buf_puts(b, ": ")) return fail_oom(p);
        } else if (!buf_putc(b, ':')) {
            return fail_oom(p);
        }
        skip_ws(p);
        if (!parse_value(p, b, pretty, depth + 1)) return 0;
        skip_ws(p);
        if (peek(p) == ',') {
            nextc(p);
            if (!buf_putc(b, ',')) return fail_oom(p);
            if (pretty && !buf_putc(b, '\n')) return fail_oom(p);
            skip_ws(p);
            if (peek(p) == '}') return fail(p, "不能有尾随逗号");
            continue;
        }
        if (peek(p) == '}') {
            nextc(p);
            if (pretty) {
                if (!buf_putc(b, '\n')) return fail_oom(p);
                if (!buf_indent(b, depth)) return fail_oom(p);
            }
            if (!buf_putc(b, '}')) return fail_oom(p);
            return 1;
        }
        if (peek(p) < 0) return fail(p, "对象未结束");
        return fail(p, "期望逗号或右花括号");
    }
}

static int parse_array(Parser* p, Buf* b, int pretty, int depth) {
    nextc(p); /* [ */
    if (next_nonws_is(p, ']')) {
        skip_ws(p);
        nextc(p);
        if (!buf_puts(b, "[]")) return fail_oom(p);
        return 1;
    }
    if (pretty) {
        if (!buf_puts(b, "[\n")) return fail_oom(p);
    } else if (!buf_putc(b, '[')) {
        return fail_oom(p);
    }
    for (;;) {
        skip_ws(p);
        if (pretty && !buf_indent(b, depth + 1)) return fail_oom(p);
        if (!parse_value(p, b, pretty, depth + 1)) return 0;
        skip_ws(p);
        if (peek(p) == ',') {
            nextc(p);
            if (!buf_putc(b, ',')) return fail_oom(p);
            if (pretty && !buf_putc(b, '\n')) return fail_oom(p);
            skip_ws(p);
            if (peek(p) == ']') return fail(p, "不能有尾随逗号");
            continue;
        }
        if (peek(p) == ']') {
            nextc(p);
            if (pretty) {
                if (!buf_putc(b, '\n')) return fail_oom(p);
                if (!buf_indent(b, depth)) return fail_oom(p);
            }
            if (!buf_putc(b, ']')) return fail_oom(p);
            return 1;
        }
        if (peek(p) < 0) return fail(p, "数组未结束");
        return fail(p, "期望逗号或右方括号");
    }
}

static int parse_value(Parser* p, Buf* b, int pretty, int depth) {
    int c;
    if (depth > JSON_MAX_DEPTH) return fail(p, "嵌套层数过深");
    c = peek(p);
    if (c == '"') return parse_string(p, b);
    if (c == '{') return parse_object(p, b, pretty, depth);
    if (c == '[') return parse_array(p, b, pretty, depth);
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number(p, b);
    if (c == 't') return parse_literal(p, b, "true");
    if (c == 'f') return parse_literal(p, b, "false");
    if (c == 'n') return parse_literal(p, b, "null");
    if (c == '/') return fail(p, "不支持注释");
    if (c == '\'') return fail(p, "请使用双引号（JSON 不支持单引号）");
    if (c < 0) return fail(p, "期望值");
    return fail(p, "非法的值");
}

void json_result_free(JsonResult* result) {
    if (!result) return;
    free(result->text);
    result->text = NULL;
}

JsonResult json_format(const char* input, int pretty) {
    JsonResult r;
    Parser p;
    Buf b;
    const unsigned char* s;
    size_t n;

    memset(&r, 0, sizeof r);
    if (!input || input[0] == '\0') {
        snprintf(r.error, sizeof r.error, "请输入 JSON");
        return r;
    }
    s = (const unsigned char*)input;
    if (s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) s += 3;
    n = strlen((const char*)s);
    if (n == 0) {
        snprintf(r.error, sizeof r.error, "请输入 JSON");
        return r;
    }
    if (n > JSON_MAX_INPUT) {
        snprintf(r.error, sizeof r.error, "内容过长（上限 16MB）");
        return r;
    }

    memset(&p, 0, sizeof p);
    p.s = s;
    p.n = n;
    p.line = 1;
    p.col = 1;
    memset(&b, 0, sizeof b);

    skip_ws(&p);
    if (p.i >= p.n) {
        snprintf(r.error, sizeof r.error, "请输入 JSON");
        return r;
    }
    if (!parse_value(&p, &b, pretty ? 1 : 0, 0)) {
        free(b.data);
        copy_error(&r, &p);
        return r;
    }
    skip_ws(&p);
    if (p.i < p.n) {
        free(b.data);
        if (!p.failed) fail(&p, "末尾有多余内容");
        copy_error(&r, &p);
        return r;
    }
    r.ok = 1;
    r.text = b.data ? b.data : (char*)calloc(1, 1);
    if (!r.text) {
        r.ok = 0;
        snprintf(r.error, sizeof r.error, "内存不足或结果过大");
    }
    return r;
}
