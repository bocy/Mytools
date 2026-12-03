#ifndef _WIN32
#define _POSIX_C_SOURCE 200112L
#endif

#include "time_convert.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int is_digit(int c) {
    return c >= '0' && c <= '9';
}

static int is_ascii_ws(int c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

static int is_leap(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int days_in_month(int y, int m) {
    static const int md[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && is_leap(y)) return 29;
    return md[m];
}

/* Howard Hinnant, public domain. Days since 1970-01-01, negative before. */
static int64_t days_from_civil(int y, int m, int d) {
    int era;
    unsigned yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (unsigned)(y - era * 400);
    doy = (153u * (unsigned)(m > 2 ? m - 3 : m + 9) + 2u) / 5u + (unsigned)d - 1u;
    doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, int* y_out, int* m_out, int* d_out) {
    int64_t era;
    unsigned doe, yoe, doy, mp, d, m;
    int y;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = (unsigned)(z - era * 146097);
    yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    y = (int)yoe + (int)era * 400;
    doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    mp = (5u * doy + 2u) / 153u;
    d = doy - (153u * mp + 2u) / 5u + 1u;
    m = mp < 10u ? mp + 3u : mp - 9u;
    *y_out = y + (m <= 2u);
    *m_out = (int)m;
    *d_out = (int)d;
}

static int civil_to_unix(int y, int m, int d, int h, int mi, int s, int64_t* out) {
    int64_t days = days_from_civil(y, m, d);
    *out = days * 86400 + (int64_t)h * 3600 + (int64_t)mi * 60 + s;
    return 1;
}

static void unix_to_utc_civil(int64_t sec, int* y, int* m, int* d, int* h, int* mi, int* s) {
    int64_t days = sec / 86400;
    int sod = (int)(sec % 86400);
    if (sod < 0) {
        days -= 1;
        sod += 86400;
    }
    civil_from_days(days, y, m, d);
    *h = sod / 3600;
    sod %= 3600;
    *mi = sod / 60;
    *s = sod % 60;
}

static void split_epoch_ms(int64_t epoch_ms, int64_t* sec, int* ms) {
    int64_t s = epoch_ms / 1000;
    int m = (int)(epoch_ms % 1000);
    if (m < 0) {
        s -= 1;
        m += 1000;
    }
    *sec = s;
    *ms = m;
}

#ifdef _WIN32
static int unix_to_local_civil_win(int64_t sec, int* y, int* m, int* d, int* h, int* mi, int* s);

static int systemtime_to_unix(const SYSTEMTIME* st, int64_t* out) {
    return civil_to_unix(st->wYear, st->wMonth, st->wDay, st->wHour, st->wMinute, st->wSecond, out);
}

static int unix_to_systemtime_utc(int64_t sec, SYSTEMTIME* st) {
    int y, m, d, h, mi, s;
    unix_to_utc_civil(sec, &y, &m, &d, &h, &mi, &s);
    if (y < 1601 || y > 30827) return 0;
    memset(st, 0, sizeof *st);
    st->wYear = (WORD)y;
    st->wMonth = (WORD)m;
    st->wDay = (WORD)d;
    st->wHour = (WORD)h;
    st->wMinute = (WORD)mi;
    st->wSecond = (WORD)s;
    return 1;
}

static int local_civil_to_unix(int y, int m, int d, int h, int mi, int s, int64_t* out) {
    SYSTEMTIME local, utc;
    if (y < 1601 || y > 30827) return 0;
    memset(&local, 0, sizeof local);
    local.wYear = (WORD)y;
    local.wMonth = (WORD)m;
    local.wDay = (WORD)d;
    local.wHour = (WORD)h;
    local.wMinute = (WORD)mi;
    local.wSecond = (WORD)s;
    if (!TzSpecificLocalTimeToSystemTime(NULL, &local, &utc)) return 0;
    if (!systemtime_to_unix(&utc, out)) return 0;
    {
        int y2, m2, d2, h2, mi2, s2;
        if (!unix_to_local_civil_win(*out, &y2, &m2, &d2, &h2, &mi2, &s2)) return 0;
        if (y2 != y || m2 != m || d2 != d || h2 != h || mi2 != mi || s2 != s) return 0;
    }
    return 1;
}

static int unix_to_local_civil_win(int64_t sec, int* y, int* m, int* d, int* h, int* mi, int* s) {
    SYSTEMTIME utc, local;
    if (!unix_to_systemtime_utc(sec, &utc)) return 0;
    if (!SystemTimeToTzSpecificLocalTime(NULL, &utc, &local)) return 0;
    *y = local.wYear;
    *m = local.wMonth;
    *d = local.wDay;
    *h = local.wHour;
    *mi = local.wMinute;
    *s = local.wSecond;
    return 1;
}
#else
static int tz_offset_seconds(int64_t unix_sec, int* off) {
    time_t t;
    struct tm local_tm;
    int64_t local_as_utc;
    if (unix_sec > (int64_t)INT64_MAX) return 0;
    t = (time_t)unix_sec;
    if ((int64_t)t != unix_sec) return 0;
    if (!localtime_r(&t, &local_tm)) return 0;
    local_as_utc = days_from_civil(local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday) * 86400 +
                   (int64_t)local_tm.tm_hour * 3600 + (int64_t)local_tm.tm_min * 60 + local_tm.tm_sec;
    *off = (int)(local_as_utc - unix_sec);
    return 1;
}

static int unix_to_local_civil_posix(int64_t sec, int* y, int* m, int* d, int* h, int* mi, int* s) {
    int off = 0;
    int64_t local;
    if (!tz_offset_seconds(sec, &off)) return 0;
    local = sec + off;
    unix_to_utc_civil(local, y, m, d, h, mi, s);
    return 1;
}

static int local_civil_to_unix(int y, int m, int d, int h, int mi, int s, int64_t* out) {
    int64_t as_utc;
    int off1 = 0, off2 = 0;
    int64_t epoch;
    int y2, m2, d2, h2, mi2, s2;
    if (!civil_to_unix(y, m, d, h, mi, s, &as_utc)) return 0;
    if (!tz_offset_seconds(as_utc, &off1)) return 0;
    epoch = as_utc - off1;
    if (!tz_offset_seconds(epoch, &off2)) return 0;
    if (off2 != off1) epoch = as_utc - off2;
    if (!unix_to_local_civil_posix(epoch, &y2, &m2, &d2, &h2, &mi2, &s2)) return 0;
    if (y2 != y || m2 != m || d2 != d || h2 != h || mi2 != mi || s2 != s) return 0;
    *out = epoch;
    return 1;
}
#endif

static int unix_to_local_civil(int64_t sec, int* y, int* m, int* d, int* h, int* mi, int* s) {
#ifdef _WIN32
    return unix_to_local_civil_win(sec, y, m, d, h, mi, s);
#else
    return unix_to_local_civil_posix(sec, y, m, d, h, mi, s);
#endif
}

static void format_civil(char* out, size_t n, int y, int mo, int d, int h, int mi, int s, int ms, char sep, int with_z) {
    if (ms > 0) {
        snprintf(out, n, "%04d-%02d-%02d%c%02d:%02d:%02d.%03d%s", y, mo, d, sep, h, mi, s, ms, with_z ? "Z" : "");
    } else {
        snprintf(out, n, "%04d-%02d-%02d%c%02d:%02d:%02d%s", y, mo, d, sep, h, mi, s, with_z ? "Z" : "");
    }
}

static void format_unix_strings(char* sec_out, size_t sn, char* ms_out, size_t mn, int64_t epoch_ms) {
    int neg = epoch_ms < 0;
    int64_t absms;
    int64_t s;
    int ms;
    if (epoch_ms == INT64_MIN) {
        snprintf(sec_out, sn, "-9223372036854775.808");
        snprintf(ms_out, mn, "-9223372036854775808");
        return;
    }
    absms = neg ? -epoch_ms : epoch_ms;
    s = absms / 1000;
    ms = (int)(absms % 1000);
    if (neg) {
        if (ms == 0) snprintf(sec_out, sn, "-%lld", (long long)s);
        else snprintf(sec_out, sn, "-%lld.%03d", (long long)s, ms);
        snprintf(ms_out, mn, "-%lld", (long long)absms);
    } else {
        if (ms == 0) snprintf(sec_out, sn, "%lld", (long long)s);
        else snprintf(sec_out, sn, "%lld.%03d", (long long)s, ms);
        snprintf(ms_out, mn, "%lld", (long long)absms);
    }
}

static int fill_from_epoch(TimeResult* r, int64_t epoch_ms) {
    int64_t sec;
    int ms;
    int y, mo, d, h, mi, s;
    split_epoch_ms(epoch_ms, &sec, &ms);
    unix_to_utc_civil(sec, &y, &mo, &d, &h, &mi, &s);
    format_civil(r->utc_s, sizeof r->utc_s, y, mo, d, h, mi, s, ms, ' ', 0);
    format_civil(r->iso_s, sizeof r->iso_s, y, mo, d, h, mi, s, ms, 'T', 1);
    format_unix_strings(r->unix_sec, sizeof r->unix_sec, r->unix_ms, sizeof r->unix_ms, epoch_ms);
    if (!unix_to_local_civil(sec, &y, &mo, &d, &h, &mi, &s)) {
        snprintf(r->local_s, sizeof r->local_s, "（超出本地时区范围）");
    } else {
        format_civil(r->local_s, sizeof r->local_s, y, mo, d, h, mi, s, ms, ' ', 0);
    }
    r->ok = 1;
    return 1;
}

static int64_t now_epoch_ms(void) {
#ifdef _WIN32
    FILETIME ft;
    unsigned long long t;
    GetSystemTimeAsFileTime(&ft);
    t = ((unsigned long long)ft.dwHighDateTime << 32) | (unsigned long long)ft.dwLowDateTime;
    t -= 116444736000000000ULL;
    return (int64_t)(t / 10000ULL);
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000L;
#endif
}

static char* trim_copy(const char* input, char* err, size_t errn) {
    const char* s = input;
    size_t n;
    char* buf;
    size_t begin = 0, end;
    if (!input) {
        snprintf(err, errn, "请输入时间戳或日期");
        return NULL;
    }
    while (*s) {
        if (is_ascii_ws((unsigned char)*s)) {
            s++;
            continue;
        }
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) {
            s += 3;
            continue;
        }
        if ((unsigned char)s[0] == 0xE3 && (unsigned char)s[1] == 0x80 && (unsigned char)s[2] == 0x80) {
            s += 3;
            continue;
        }
        break;
    }
    n = strlen(s);
    if (n > 4096) {
        snprintf(err, errn, "输入过长");
        return NULL;
    }
    buf = (char*)malloc(n + 1);
    if (!buf) {
        snprintf(err, errn, "内存不足");
        return NULL;
    }
    memcpy(buf, s, n + 1);
    end = strlen(buf);
    while (end > begin) {
        unsigned char c = (unsigned char)buf[end - 1];
        if (is_ascii_ws(c)) {
            end--;
            continue;
        }
        if (end >= begin + 3 && (unsigned char)buf[end - 3] == 0xE3 && (unsigned char)buf[end - 2] == 0x80 &&
            (unsigned char)buf[end - 1] == 0x80) {
            end -= 3;
            continue;
        }
        break;
    }
    buf[end] = '\0';
    if (buf[0] == '\0') {
        free(buf);
        snprintf(err, errn, "请输入时间戳或日期");
        return NULL;
    }
    /* One pair of surrounding quotes. */
    n = strlen(buf);
    if (n >= 2 && ((buf[0] == '"' && buf[n - 1] == '"') || (buf[0] == '\'' && buf[n - 1] == '\''))) {
        memmove(buf, buf + 1, n - 2);
        buf[n - 2] = '\0';
    }
    return buf;
}

static int ends_with_ci(const char* s, const char* suffix) {
    size_t n = strlen(s);
    size_t m = strlen(suffix);
    size_t i;
    if (n < m) return 0;
    for (i = 0; i < m; i++) {
        char a = s[n - m + i];
        char b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static int match_end_ci(const char* s, size_t n, const char* suffix, size_t* suffix_len) {
    size_t m = strlen(suffix);
    size_t i;
    if (n < m) return 0;
    for (i = 0; i < m; i++) {
        char a = s[n - m + i];
        char b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    *suffix_len = m;
    return 1;
}

/* Remove a unit suffix, including a space before it ("1700 ms").
   require_digit: the character before the suffix (skipping spaces) must be a digit.
   Otherwise a preceding ASCII letter blocks the match, so "items" is left alone. */
static int strip_one_suffix(char* s, const char* suffix, int require_digit) {
    size_t n = strlen(s);
    size_t m = 0;
    size_t cut;
    size_t boundary;
    if (!match_end_ci(s, n, suffix, &m)) return 0;
    cut = n - m;
    boundary = cut;
    while (boundary > 0 && is_ascii_ws((unsigned char)s[boundary - 1])) boundary--;
    if (require_digit) {
        if (boundary == 0 || !is_digit((unsigned char)s[boundary - 1])) return 0;
    } else if (boundary > 0) {
        unsigned char prev = (unsigned char)s[boundary - 1];
        if ((prev >= 'A' && prev <= 'Z') || (prev >= 'a' && prev <= 'z')) return 0;
    }
    s[boundary] = '\0';
    return 1;
}

/* Strip a unit suffix. Returns 1 if the unit was forced. */
static int strip_unit_suffix(char* s, TimeUnitMode* unit) {
    if (strip_one_suffix(s, "毫秒", 0) || strip_one_suffix(s, "ms", 0)) {
        *unit = TIME_UNIT_MS;
        return 1;
    }
    if (strip_one_suffix(s, "秒", 0) || strip_one_suffix(s, "sec", 0) || strip_one_suffix(s, "s", 1)) {
        *unit = TIME_UNIT_SEC;
        return 1;
    }
    return 0;
}

static void rtrim_inplace(char* s) {
    size_t n = strlen(s);
    while (n > 0 && is_ascii_ws((unsigned char)s[n - 1])) {
        n--;
        s[n] = '\0';
    }
}

static int parse_i64_digits(const char* s, int n, int64_t* out) {
    int i;
    int64_t v = 0;
    if (n <= 0) {
        *out = 0;
        return 1;
    }
    if (n > 18) return 0;
    for (i = 0; i < n; i++) {
        v = v * 10 + (s[i] - '0');
    }
    *out = v;
    return 1;
}

static int round_frac_digits(const char* frac, int want, int* carry) {
    int v = 0;
    int i;
    int n = (int)strlen(frac);
    *carry = 0;
    for (i = 0; i < want; i++) {
        int digit = (i < n) ? frac[i] - '0' : 0;
        v = v * 10 + digit;
    }
    if (n > want && frac[want] >= '5') {
        v++;
        if (v >= 1000 && want == 3) {
            *carry = 1;
            v = 0;
        } else if (want == 0) {
            *carry = 1;
            v = 0;
        }
    }
    return v;
}

static int magnitude_to_epoch_ms(const char* ip, int ilen, const char* frac, int as_seconds, int neg, int64_t* out) {
    int64_t mag = 0;
    int carry = 0;
    const char* p = ip;
    while (ilen > 1 && *p == '0') {
        p++;
        ilen--;
    }
    if (!parse_i64_digits(p, ilen, &mag)) return 0;
    if (as_seconds) {
        int add;
        if (mag > INT64_MAX / 1000) return 0;
        mag *= 1000;
        add = round_frac_digits(frac, 3, &carry);
        if (carry) add = 1000;
        if (mag > INT64_MAX - add) return 0;
        mag += add;
    } else {
        int dummy = 0;
        int add = 0;
        if (frac[0] != '\0') {
            /* Round to integer milliseconds. */
            if (frac[0] > '5' || (frac[0] == '5')) add = 1;
            /* half away from zero already when digit >= 5; further digits don't matter for '5' here.
               0.5 rounds away. A leading 5 is enough. */
            (void)dummy;
        }
        if (add) {
            if (mag == INT64_MAX) return 0;
            mag += 1;
        }
    }
    if (neg) {
        if (mag == INT64_MAX && 0) return 0;
        *out = -mag;
        /* INT64_MIN cannot be reached from a positive mag via negation except mag itself.
           mag fits in int64 positive, negation is safe unless mag==0. */
    } else {
        *out = mag;
    }
    return 1;
}

static int parse_timestamp_number(const char* s, TimeUnitMode unit, int64_t* epoch_ms, TimeUnitMode* used) {
    char digits[64];
    int nd = 0;
    int point = 0;
    int neg = 0;
    int exp = 0;
    int exp_neg = 0;
    const char* p = s;
    int i;
    char intbuf[64];
    char fracbuf[64];
    int ilen;
    int flen;
    int as_seconds;
    int sig_digits;

    if (*p == '+' || *p == '-') {
        neg = *p == '-';
        p++;
    }
    if (!is_digit((unsigned char)*p) && *p != '.') return 0;
    if (*p == '.' && !is_digit((unsigned char)p[1])) return 0;

    while (is_digit((unsigned char)*p)) {
        if (nd >= 40) return -1;
        digits[nd++] = *p++;
    }
    point = nd;
    if (*p == '.') {
        p++;
        if (!is_digit((unsigned char)*p)) return 0;
        while (is_digit((unsigned char)*p)) {
            if (nd >= 40) return -1;
            digits[nd++] = *p++;
        }
    }
    if (*p == 'e' || *p == 'E') {
        int expv = 0;
        p++;
        if (*p == '+' || *p == '-') {
            exp_neg = *p == '-';
            p++;
        }
        if (!is_digit((unsigned char)*p)) return 0;
        while (is_digit((unsigned char)*p)) {
            expv = expv * 10 + (*p - '0');
            if (expv > 18) return -1;
            p++;
        }
        exp = exp_neg ? -expv : expv;
    }
    if (*p != '\0') return 0;
    if (nd == 0) return 0;

    point += exp;
    if (point < 0) {
        int shift = -point;
        if (nd + shift >= 60) return -1;
        memmove(digits + shift, digits, (size_t)nd);
        for (i = 0; i < shift; i++) digits[i] = '0';
        nd += shift;
        point = 0;
    }
    if (point > nd) {
        if (point >= 60) return -1;
        while (nd < point) digits[nd++] = '0';
    }
    digits[nd] = '\0';

    ilen = point;
    flen = nd - point;
    if (ilen >= (int)sizeof intbuf || flen >= (int)sizeof fracbuf) return 0;
    memcpy(intbuf, digits, (size_t)ilen);
    intbuf[ilen] = '\0';
    memcpy(fracbuf, digits + point, (size_t)flen);
    fracbuf[flen] = '\0';

    sig_digits = ilen;
    i = 0;
    while (i < ilen - 1 && intbuf[i] == '0') {
        i++;
        sig_digits--;
    }
    if (sig_digits <= 0) sig_digits = 1;

    if (unit == TIME_UNIT_AUTO) unit = (sig_digits >= 12) ? TIME_UNIT_MS : TIME_UNIT_SEC;
    *used = unit;
    as_seconds = unit != TIME_UNIT_MS;
    if (!magnitude_to_epoch_ms(intbuf, ilen, fracbuf, as_seconds, neg, epoch_ms)) return -1;
    return 1;
}

static int consume(const char** p, const char* lit) {
    size_t n = strlen(lit);
    if (strncmp(*p, lit, n) == 0) {
        *p += n;
        return 1;
    }
    return 0;
}

static int read_fixed(const char** p, int n, int* out) {
    int i;
    int v = 0;
    for (i = 0; i < n; i++) {
        if (!is_digit((unsigned char)(*p)[i])) return 0;
        v = v * 10 + ((*p)[i] - '0');
    }
    *p += n;
    *out = v;
    return 1;
}

static int read_range(const char** p, int minn, int maxn, int* out) {
    int i;
    int v = 0;
    if (!is_digit((unsigned char)**p)) return 0;
    for (i = 0; i < maxn && is_digit((unsigned char)(*p)[i]); i++) {
        v = v * 10 + ((*p)[i] - '0');
    }
    if (i < minn) return 0;
    *p += i;
    *out = v;
    return 1;
}

static int consume_colon(const char** p) {
    if (**p == ':') {
        (*p)++;
        return 1;
    }
    /* fullwidth colon U+FF1A */
    if ((unsigned char)(*p)[0] == 0xEF && (unsigned char)(*p)[1] == 0xBC && (unsigned char)(*p)[2] == 0x9A) {
        *p += 3;
        return 1;
    }
    return 0;
}

static void skip_spaces(const char** p) {
    while (**p == ' ' || **p == '\t') (*p)++;
}

/* DATE_NOT = 0, DATE_OK = 1, DATE_BAD = -1 */
static int try_parse_date(const char* s, TimeZoneMode zone, int64_t* epoch_ms, char* detected, size_t dn, char* err, size_t errn) {
    const char* p = s;
    int year = 0, month = 0, day = 0, hour = 0, min = 0, sec = 0, ms = 0;
    int cn = 0;
    int has_tz = 0;
    int offset = 0;
    int named_utc = 0;
    size_t len = strlen(s);
    int all_digits = 1;
    size_t i;

    for (i = 0; i < len; i++) {
        if (!is_digit((unsigned char)s[i])) {
            all_digits = 0;
            break;
        }
    }

    if (all_digits) {
        if (len != 8 && len != 14) return 0;
        if (!read_fixed(&p, 4, &year) || !read_fixed(&p, 2, &month) || !read_fixed(&p, 2, &day)) return 0;
        if (len == 14) {
            if (!read_fixed(&p, 2, &hour) || !read_fixed(&p, 2, &min) || !read_fixed(&p, 2, &sec)) return 0;
        }
        if (year < 1970 || year > 2100) return 0;
        if (month < 1 || month > 12 || day < 1 || day > days_in_month(year, month)) return 0;
        if (hour > 23 || min > 59 || sec > 59) return 0;
        /* Compact digits are only a date when every field is valid. Fall through to timestamp otherwise. */
        goto ready;
    }

    if (!read_fixed(&p, 4, &year)) return 0;
    if (consume(&p, "年")) cn = 1;
    else if (consume(&p, "-") || consume(&p, "/") || consume(&p, ".")) cn = 0;
    else return 0;

    if (!read_range(&p, 1, 2, &month)) {
        snprintf(err, errn, "日期不完整");
        return -1;
    }
    if (cn) {
        if (!consume(&p, "月")) {
            snprintf(err, errn, "日期不完整");
            return -1;
        }
    } else if (!(consume(&p, "-") || consume(&p, "/") || consume(&p, "."))) {
        snprintf(err, errn, "日期不完整");
        return -1;
    }
    if (!read_range(&p, 1, 2, &day)) {
        snprintf(err, errn, "日期不完整");
        return -1;
    }
    if (cn) consume(&p, "日");

    if (month < 1 || month > 12) {
        snprintf(err, errn, "月份无效");
        return -1;
    }
    if (day < 1 || day > days_in_month(year, month)) {
        snprintf(err, errn, "日期无效");
        return -1;
    }
    if (year < 1 || year > 9999) {
        snprintf(err, errn, "年份超出范围");
        return -1;
    }

    skip_spaces(&p);
    if (consume(&p, "T") || consume(&p, "t")) {
        /* time required */
    } else if (is_digit((unsigned char)*p)) {
        /* time without separator, common after 日 */
    } else {
        goto timezone;
    }

    if (!read_range(&p, 1, 2, &hour) || !consume_colon(&p) || !read_range(&p, 1, 2, &min)) {
        snprintf(err, errn, "时间不完整");
        return -1;
    }
    if (consume_colon(&p)) {
        if (!read_range(&p, 1, 2, &sec)) {
            snprintf(err, errn, "时间不完整");
            return -1;
        }
    }
    if (*p == '.') {
        char frac[16];
        int fn = 0;
        int carry = 0;
        p++;
        if (!is_digit((unsigned char)*p)) {
            snprintf(err, errn, "小数秒不完整");
            return -1;
        }
        while (is_digit((unsigned char)*p) && fn < 12) frac[fn++] = *p++;
        while (is_digit((unsigned char)*p)) p++; /* ignore extra precision beyond stored digits, but we kept 12 */
        frac[fn] = '\0';
        ms = round_frac_digits(frac, 3, &carry);
        if (carry) {
            int64_t tmp;
            if (!civil_to_unix(year, month, day, hour, min, sec, &tmp)) {
                snprintf(err, errn, "时间无效");
                return -1;
            }
            tmp += 1;
            unix_to_utc_civil(tmp, &year, &month, &day, &hour, &min, &sec);
            ms = 0;
        }
    }
    if (hour > 23 || min > 59 || sec > 59) {
        snprintf(err, errn, "时间无效");
        return -1;
    }

timezone:
    skip_spaces(&p);
    if (*p == '\0') {
        has_tz = 0;
    } else if (*p == 'Z' || *p == 'z') {
        p++;
        has_tz = 1;
        offset = 0;
        named_utc = 1;
    } else if (ends_with_ci(p, "utc") && (strncmp(p, "UTC", 3) == 0 || strncmp(p, "utc", 3) == 0 || strncmp(p, "Utc", 3) == 0)) {
        /* matched only when the remainder is exactly utc — check length via consume */
        if ((p[0] == 'U' || p[0] == 'u') && (p[1] == 'T' || p[1] == 't') && (p[2] == 'C' || p[2] == 'c') && p[3] == '\0') {
            p += 3;
            has_tz = 1;
            offset = 0;
            named_utc = 1;
        }
    } else if ((p[0] == 'G' || p[0] == 'g') && (p[1] == 'M' || p[1] == 'm') && (p[2] == 'T' || p[2] == 't') && p[3] == '\0') {
        p += 3;
        has_tz = 1;
        offset = 0;
        named_utc = 1;
    } else if (*p == '+' || *p == '-') {
        int sign = *p == '+' ? 1 : -1;
        int oh = 0, om = 0;
        p++;
        if (!read_range(&p, 1, 2, &oh)) {
            snprintf(err, errn, "时区无效");
            return -1;
        }
        if (*p == ':') {
            p++;
            if (!read_fixed(&p, 2, &om)) {
                snprintf(err, errn, "时区无效");
                return -1;
            }
        } else if (is_digit((unsigned char)*p)) {
            if (!read_fixed(&p, 2, &om)) {
                snprintf(err, errn, "时区无效");
                return -1;
            }
        }
        if (oh > 23 || om > 59) {
            snprintf(err, errn, "时区无效");
            return -1;
        }
        offset = sign * (oh * 3600 + om * 60);
        has_tz = 1;
    } else {
        snprintf(err, errn, "无法识别末尾的内容");
        return -1;
    }
    if (*p != '\0') {
        snprintf(err, errn, "无法识别末尾的内容");
        return -1;
    }

ready:
    {
        int64_t secs = 0;
        if (has_tz) {
            if (!civil_to_unix(year, month, day, hour, min, sec, &secs)) {
                snprintf(err, errn, "时间超出范围");
                return -1;
            }
            secs -= offset;
        } else if (zone == TIME_ZONE_UTC) {
            if (!civil_to_unix(year, month, day, hour, min, sec, &secs)) {
                snprintf(err, errn, "时间超出范围");
                return -1;
            }
        } else {
            if (!local_civil_to_unix(year, month, day, hour, min, sec, &secs)) {
                snprintf(err, errn, "这个本地时间在当前时区不存在，或超出系统时区能表示的范围");
                return -1;
            }
        }
        if (secs > INT64_MAX / 1000 || secs < INT64_MIN / 1000) {
            snprintf(err, errn, "时间超出范围");
            return -1;
        }
        *epoch_ms = secs * 1000 + ms;
        if (has_tz && named_utc) snprintf(detected, dn, "识别为：日期时间（UTC）");
        else if (has_tz) {
            int aoff = offset < 0 ? -offset : offset;
            int sign = offset < 0 ? -1 : 1;
            snprintf(detected, dn, "识别为：日期时间（时区 %+03d:%02d）", sign * (aoff / 3600), (aoff / 60) % 60);
        } else if (zone == TIME_ZONE_UTC) snprintf(detected, dn, "识别为：日期时间（按 UTC）");
        else snprintf(detected, dn, "识别为：日期时间（按本地时区）");
        return 1;
    }
}

static const char* kHint =
    "无法识别。示例：1700000000、1700000000000、2024-01-02 15:04:05、2024-01-02T07:04:05Z、2024年1月2日";

TimeResult time_convert(const char* input, TimeUnitMode unit, TimeZoneMode zone) {
    TimeResult r;
    char err[256];
    char* text;
    int forced = 0;
    int64_t epoch_ms = 0;
    TimeUnitMode used = unit;
    int date_rc;

    memset(&r, 0, sizeof r);
    err[0] = '\0';
    text = trim_copy(input, err, sizeof err);
    if (!text) {
        snprintf(r.error, sizeof r.error, "%s", err[0] ? err : "请输入时间戳或日期");
        return r;
    }
    rtrim_inplace(text);
    /* Trim again after quote strip left spaces: " 123 ". trim_copy strips quotes after outer trim,
       so inner spaces remain only if quotes wrapped spaces. Trim those. */
    {
        char* t = text;
        while (is_ascii_ws((unsigned char)*t)) t++;
        if (t != text) memmove(text, t, strlen(t) + 1);
        rtrim_inplace(text);
    }
    if (text[0] == '\0') {
        free(text);
        snprintf(r.error, sizeof r.error, "请输入时间戳或日期");
        return r;
    }

    forced = strip_unit_suffix(text, &unit);
    rtrim_inplace(text);
    if (text[0] == '\0') {
        free(text);
        snprintf(r.error, sizeof r.error, "请输入时间戳或日期");
        return r;
    }

    if (!forced) {
        date_rc = try_parse_date(text, zone, &epoch_ms, r.detected, sizeof r.detected, err, sizeof err);
        if (date_rc == 1) {
            fill_from_epoch(&r, epoch_ms);
            free(text);
            return r;
        }
    } else {
        date_rc = 0;
    }

    {
        int nrc = parse_timestamp_number(text, unit, &epoch_ms, &used);
        if (nrc < 0) {
            snprintf(r.error, sizeof r.error, "数值超出范围");
            free(text);
            return r;
        }
        if (nrc == 0) {
            if (date_rc < 0) snprintf(r.error, sizeof r.error, "%s", err);
            else snprintf(r.error, sizeof r.error, "%s", kHint);
            free(text);
            return r;
        }
    }
    if (used == TIME_UNIT_MS) snprintf(r.detected, sizeof r.detected, "识别为：Unix 时间戳（毫秒）");
    else snprintf(r.detected, sizeof r.detected, "识别为：Unix 时间戳（秒）");
    fill_from_epoch(&r, epoch_ms);
    free(text);
    return r;
}

int time_now_snapshot(char* local_dt, int nlocal, char* utc_dt, int nutc, char* unix_sec, int nsec, char* unix_ms, int nms) {
    TimeResult exact;
    TimeResult clock;
    int64_t now = now_epoch_ms();
    int64_t sec;
    int ms;
    if (!local_dt || !utc_dt || !unix_sec || !unix_ms) return 0;
    memset(&exact, 0, sizeof exact);
    memset(&clock, 0, sizeof clock);
    if (!fill_from_epoch(&exact, now)) return 0;
    split_epoch_ms(now, &sec, &ms);
    if (!fill_from_epoch(&clock, sec * 1000)) return 0;
    snprintf(local_dt, (size_t)nlocal, "%s", clock.local_s);
    snprintf(utc_dt, (size_t)nutc, "%s", clock.utc_s);
    snprintf(unix_sec, (size_t)nsec, "%lld", (long long)sec);
    snprintf(unix_ms, (size_t)nms, "%s", exact.unix_ms);
    return 1;
}
