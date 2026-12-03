#ifndef XGJ_UTF8_CHECK_H
#define XGJ_UTF8_CHECK_H

#include <stddef.h>

#if defined(__GNUC__)
#define XGJ_MAYBE_UNUSED __attribute__((unused))
#else
#define XGJ_MAYBE_UNUSED
#endif

/* Byte length of one well-formed UTF-8 sequence, or -1. */
XGJ_MAYBE_UNUSED static int utf8_seq_len(const unsigned char* s, size_t n) {
    unsigned int cp;
    int need;
    int i;
    if (n == 0) return -1;
    if (s[0] <= 0x7F) return 1;
    if ((s[0] & 0xE0) == 0xC0) {
        if (s[0] < 0xC2) return -1; /* overlong */
        need = 2;
        cp = s[0] & 0x1Fu;
    } else if ((s[0] & 0xF0) == 0xE0) {
        need = 3;
        cp = s[0] & 0x0Fu;
    } else if ((s[0] & 0xF8) == 0xF0) {
        if (s[0] > 0xF4) return -1;
        need = 4;
        cp = s[0] & 0x07u;
    } else {
        return -1;
    }
    if (n < (size_t)need) return -1;
    for (i = 1; i < need; i++) {
        if ((s[i] & 0xC0) != 0x80) return -1;
        cp = (cp << 6) | (s[i] & 0x3Fu);
    }
    if (need == 3) {
        if (s[0] == 0xE0 && s[1] < 0xA0) return -1; /* overlong */
        if (s[0] == 0xED && s[1] >= 0xA0) return -1; /* surrogate */
    }
    if (need == 4) {
        if (s[0] == 0xF0 && s[1] < 0x90) return -1; /* overlong */
        if (cp > 0x10FFFFu) return -1;
    }
    return need;
}

XGJ_MAYBE_UNUSED static int utf8_valid(const unsigned char* s, size_t n) {
    size_t i = 0;
    while (i < n) {
        int w = utf8_seq_len(s + i, n - i);
        if (w < 0) return 0;
        i += (size_t)w;
    }
    return 1;
}

#endif
