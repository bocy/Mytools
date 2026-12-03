#include "base64_util.h"
#include "utf8_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char* dup_empty(void) {
    char* p = (char*)malloc(1);
    if (p) p[0] = '\0';
    return p;
}

void b64_result_free(B64Result* result) {
    if (!result) return;
    free(result->text);
    result->text = NULL;
}

static int b64_value(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

static int is_ws(int c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

B64Result b64_encode_utf8(const char* text) {
    B64Result r;
    size_t n;
    size_t i;
    size_t j;
    char* out;
    const unsigned char* s;

    memset(&r, 0, sizeof r);
    if (!text) {
        snprintf(r.error, sizeof r.error, "请输入要编码的文本");
        return r;
    }
    s = (const unsigned char*)text;
    if (s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) s += 3;
    n = strlen((const char*)s);
    if (!utf8_valid(s, n)) {
        snprintf(r.error, sizeof r.error, "输入不是有效的 UTF-8 文本");
        return r;
    }
    if (n == 0) {
        r.text = dup_empty();
        if (!r.text) {
            snprintf(r.error, sizeof r.error, "内存不足");
            return r;
        }
        r.ok = 1;
        return r;
    }
    out = (char*)malloc(((n + 2) / 3) * 4 + 1);
    if (!out) {
        snprintf(r.error, sizeof r.error, "内存不足");
        return r;
    }
    j = 0;
    i = 0;
    while (i + 3 <= n) {
        unsigned int v = ((unsigned int)s[i] << 16) | ((unsigned int)s[i + 1] << 8) | (unsigned int)s[i + 2];
        out[j++] = kB64[(v >> 18) & 63];
        out[j++] = kB64[(v >> 12) & 63];
        out[j++] = kB64[(v >> 6) & 63];
        out[j++] = kB64[v & 63];
        i += 3;
    }
    if (n - i == 1) {
        unsigned int v = (unsigned int)s[i] << 16;
        out[j++] = kB64[(v >> 18) & 63];
        out[j++] = kB64[(v >> 12) & 63];
        out[j++] = '=';
        out[j++] = '=';
    } else if (n - i == 2) {
        unsigned int v = ((unsigned int)s[i] << 16) | ((unsigned int)s[i + 1] << 8);
        out[j++] = kB64[(v >> 18) & 63];
        out[j++] = kB64[(v >> 12) & 63];
        out[j++] = kB64[(v >> 6) & 63];
        out[j++] = '=';
    }
    out[j] = '\0';
    r.ok = 1;
    r.text = out;
    return r;
}

B64Result b64_decode_utf8(const char* text) {
    B64Result r;
    const unsigned char* s;
    size_t n;
    size_t i;
    int* vals;
    size_t nd = 0;
    size_t pads = 0;
    int seen_pad = 0;
    size_t out_len;
    unsigned char* out;
    size_t o = 0;
    size_t k;

    memset(&r, 0, sizeof r);
    if (!text) {
        snprintf(r.error, sizeof r.error, "请输入 Base64");
        return r;
    }
    s = (const unsigned char*)text;
    if (s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) s += 3;
    n = strlen((const char*)s);

    vals = (int*)malloc(n * sizeof(int));
    if (!vals && n) {
        snprintf(r.error, sizeof r.error, "内存不足");
        return r;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = s[i];
        int v;
        if (is_ws(c)) continue;
        if (c == '=') {
            seen_pad = 1;
            pads++;
            if (pads > 2) {
                free(vals);
                snprintf(r.error, sizeof r.error, "Base64 无效（第 %u 个字符）：填充错误", (unsigned)(i + 1));
                return r;
            }
            continue;
        }
        if (seen_pad) {
            free(vals);
            snprintf(r.error, sizeof r.error, "Base64 无效（第 %u 个字符）：填充之后还有内容", (unsigned)(i + 1));
            return r;
        }
        v = b64_value(c);
        if (v < 0) {
            free(vals);
            snprintf(r.error, sizeof r.error, "Base64 无效（第 %u 个字符）：含有非法字符", (unsigned)(i + 1));
            return r;
        }
        vals[nd++] = v;
    }
    if (nd == 0) {
        free(vals);
        snprintf(r.error, sizeof r.error, "请输入 Base64");
        return r;
    }
    if (nd % 4 == 1) {
        free(vals);
        snprintf(r.error, sizeof r.error, "Base64 无效：长度不正确");
        return r;
    }
    if (pads) {
        size_t mod = nd % 4;
        if (pads == 1 && mod != 3) {
            free(vals);
            snprintf(r.error, sizeof r.error, "Base64 无效：填充错误");
            return r;
        }
        if (pads == 2 && mod != 2) {
            free(vals);
            snprintf(r.error, sizeof r.error, "Base64 无效：填充错误");
            return r;
        }
    }

    out_len = (nd / 4) * 3;
    if (nd % 4 == 2) out_len += 1;
    else if (nd % 4 == 3) out_len += 2;
    out = (unsigned char*)malloc(out_len + 1);
    if (!out) {
        free(vals);
        snprintf(r.error, sizeof r.error, "内存不足");
        return r;
    }
    k = 0;
    while (k + 4 <= nd) {
        unsigned int v = ((unsigned int)vals[k] << 18) | ((unsigned int)vals[k + 1] << 12) |
                         ((unsigned int)vals[k + 2] << 6) | (unsigned int)vals[k + 3];
        out[o++] = (unsigned char)((v >> 16) & 0xFF);
        out[o++] = (unsigned char)((v >> 8) & 0xFF);
        out[o++] = (unsigned char)(v & 0xFF);
        k += 4;
    }
    if (nd - k == 2) {
        unsigned int v = ((unsigned int)vals[k] << 18) | ((unsigned int)vals[k + 1] << 12);
        out[o++] = (unsigned char)((v >> 16) & 0xFF);
    } else if (nd - k == 3) {
        unsigned int v = ((unsigned int)vals[k] << 18) | ((unsigned int)vals[k + 1] << 12) |
                         ((unsigned int)vals[k + 2] << 6);
        out[o++] = (unsigned char)((v >> 16) & 0xFF);
        out[o++] = (unsigned char)((v >> 8) & 0xFF);
    }
    free(vals);
    out[o] = '\0';
    if (!utf8_valid(out, o)) {
        free(out);
        snprintf(r.error, sizeof r.error, "解码结果不是有效的 UTF-8 文本");
        return r;
    }
    r.ok = 1;
    r.text = (char*)out;
    return r;
}
