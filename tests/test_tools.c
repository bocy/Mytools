#define _DEFAULT_SOURCE

#include "../src/base64_util.h"
#include "../src/json_fold.h"
#include "../src/json_format.h"
#include "../src/time_convert.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int g_fail = 0;

static void fail_msg(const char* name, const char* detail) {
    fprintf(stderr, "FAIL %s: %s\n", name, detail ? detail : "");
    g_fail++;
}

static void check(int cond, const char* name) {
    if (!cond) fail_msg(name, "assertion");
}

static void check_str(const char* got, const char* want, const char* name) {
    if (!got) got = "(null)";
    if (!want) want = "(null)";
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "FAIL %s\n  got:  [%s]\n  want: [%s]\n", name, got, want);
        g_fail++;
    }
}

static void check_json(const char* in, int pretty, const char* want, const char* name) {
    JsonResult r = json_format(in, pretty);
    if (!r.ok) fail_msg(name, r.error);
    else check_str(r.text, want, name);
    json_result_free(&r);
}

static void check_json_err(const char* in, const char* part, const char* name) {
    JsonResult r = json_format(in, 1);
    if (r.ok) fail_msg(name, "expected error");
    else if (!strstr(r.error, part)) {
        fprintf(stderr, "FAIL %s\n  error: [%s]\n  want substring: [%s]\n", name, r.error, part);
        g_fail++;
    }
    json_result_free(&r);
}

static void check_b64_enc(const char* in, const char* want, const char* name) {
    B64Result r = b64_encode_utf8(in);
    if (!r.ok) fail_msg(name, r.error);
    else check_str(r.text, want, name);
    b64_result_free(&r);
}

static void check_b64_dec(const char* in, const char* want, const char* name) {
    B64Result r = b64_decode_utf8(in);
    if (!r.ok) fail_msg(name, r.error);
    else check_str(r.text, want, name);
    b64_result_free(&r);
}

static void check_b64_dec_err(const char* in, const char* part, const char* name) {
    B64Result r = b64_decode_utf8(in);
    if (r.ok) fail_msg(name, "expected error");
    else if (!strstr(r.error, part)) {
        fprintf(stderr, "FAIL %s\n  error: [%s]\n  want substring: [%s]\n", name, r.error, part);
        g_fail++;
    }
    b64_result_free(&r);
}

static void check_time(const char* in, TimeUnitMode unit, TimeZoneMode zone, const char* utc, const char* iso,
                       const char* sec, const char* ms, const char* detected_part, const char* name) {
    TimeResult r = time_convert(in, unit, zone);
    if (!r.ok) {
        fail_msg(name, r.error);
        return;
    }
    if (utc) check_str(r.utc_s, utc, name);
    if (iso) check_str(r.iso_s, iso, name);
    if (sec) check_str(r.unix_sec, sec, name);
    if (ms) check_str(r.unix_ms, ms, name);
    if (detected_part && !strstr(r.detected, detected_part)) {
        fprintf(stderr, "FAIL %s detected\n  got: [%s]\n  want substring: [%s]\n", name, r.detected, detected_part);
        g_fail++;
    }
}

static void check_time_err(const char* in, TimeUnitMode unit, TimeZoneMode zone, const char* part, const char* name) {
    TimeResult r = time_convert(in, unit, zone);
    if (r.ok) fail_msg(name, "expected error");
    else if (!strstr(r.error, part)) {
        fprintf(stderr, "FAIL %s\n  error: [%s]\n  want substring: [%s]\n", name, r.error, part);
        g_fail++;
    }
}

static void test_json(void) {
    check_json("{\"b\":1,\"a\":[2,3]}", 1,
               "{\n"
               "  \"b\": 1,\n"
               "  \"a\": [\n"
               "    2,\n"
               "    3\n"
               "  ]\n"
               "}",
               "pretty object");
    check_json("{ \"a\" : 1 }", 0, "{\"a\":1}", "minify");
    check_json("{\"n\":9007199254740993}", 0, "{\"n\":9007199254740993}", "big int");
    check_json("[1,2,3]", 1, "[\n  1,\n  2,\n  3\n]", "array");
    check_json("{}", 1, "{}", "empty object");
    check_json("[]", 0, "[]", "empty array");
    check_json("  true  ", 1, "true", "true");
    check_json("false", 0, "false", "false");
    check_json("null", 1, "null", "null");
    check_json("\"\\u4e2d\"", 0, "\"\\u4e2d\"", "keep escape");
    check_json("{\"名\":\"工具\"}", 1, "{\n  \"名\": \"工具\"\n}", "unicode");
    check_json("\xEF\xBB\xBF{\"a\":1}", 0, "{\"a\":1}", "bom");
    check_json("{\"a\":{\"b\":[1]}}", 1,
               "{\n"
               "  \"a\": {\n"
               "    \"b\": [\n"
               "      1\n"
               "    ]\n"
               "  }\n"
               "}",
               "nested");
    check_json("\"line\\n\\t\\\"x\\\"\"", 0, "\"line\\n\\t\\\"x\\\"\"", "string escapes");
    check_json("-12.5e+1", 0, "-12.5e+1", "number literal kept");
    check_json("[1, {}, []]", 1, "[\n  1,\n  {},\n  []\n]", "empty nested");

    check_json_err("", "请输入 JSON", "empty");
    check_json_err("   ", "请输入 JSON", "whitespace");
    check_json_err("{", "对象未结束", "unclosed object");
    check_json_err("{\"a\":1,}", "尾随逗号", "trailing comma");
    check_json_err("{\"a\":1} junk", "多余内容", "trailing junk");
    check_json_err("{\"a\" 1}", "冒号", "missing colon");
    check_json_err("{a:1}", "键必须是字符串", "bare key");
    check_json_err("01", "前导零", "leading zero");
    check_json_err("'hi'", "单引号", "single quote");
    check_json_err("{\"a\":1} // c", "多余内容", "comment not allowed");
    check_json_err("\"\xFF\"", "UTF-8", "bad utf8");
    check_json_err("\"unterminated", "未结束", "unterminated string");
    check_json_err("\"\\q\"", "非法转义", "bad escape");

    {
        char deep[160];
        int i;
        for (i = 0; i < 70; i++) deep[i] = '[';
        deep[70] = '1';
        for (i = 0; i < 70; i++) deep[71 + i] = ']';
        deep[141] = '\0';
        check_json_err(deep, "嵌套层数过深", "depth");
    }
    {
        JsonResult r = json_format("{", 1);
        check(!r.ok && r.err_line == 1 && r.err_col == 2, "unclosed position");
        json_result_free(&r);
        r = json_format("{\n\"a\": }", 1);
        check(!r.ok && r.err_line == 2, "line 2 error");
        json_result_free(&r);
        r = json_format("   ", 1);
        check(!r.ok && r.err_line == 0, "blank has no position");
        json_result_free(&r);
    }
}

static int line_of(const char* text, const char* needle) {
    const char* hit = strstr(text, needle);
    int line = 0;
    const char* p;
    if (!hit) return -1;
    for (p = text; p < hit; p++) {
        if (*p == '\n') line++;
    }
    return line;
}

static void test_fold(void) {
    JsonResult pretty = json_format("{\"items\":[1,2,3],\"obj\":{\"a\":1}}", 1);
    JsonFold* fold;
    int items;
    int obj;
    int root;
    int kind = -1, count = -1, collapsed = -1;
    const char* disp;
    check(pretty.ok, "fold source");
    if (!pretty.ok) return;
    fold = json_fold_new();
    check(fold && json_fold_set(fold, pretty.text), "fold set");
    if (!fold) {
        json_result_free(&pretty);
        return;
    }
    disp = json_fold_display(fold);
    check(strstr(disp, "- {") != NULL, "root marker");
    check(strstr(disp, "\"items\"") != NULL, "items visible");
    check_str(json_fold_full(fold), pretty.text, "full kept");
    items = line_of(disp, "\"items\"");
    check(json_fold_toggle(fold, items, &kind, &count, &collapsed), "toggle items");
    check(kind == 1 && count == 3 && collapsed == 1, "array count 3");
    disp = json_fold_display(fold);
    check(strstr(disp, "数组 (3)") != NULL, "array label");
    check(strstr(disp, "\n    2") == NULL && strstr(disp, "    2,") == NULL, "elements hidden");
    check(strstr(json_fold_full(fold), "2") != NULL, "full still has elements");
    obj = line_of(disp, "\"obj\"");
    check(json_fold_toggle(fold, obj, &kind, &count, &collapsed), "toggle obj");
    check(kind == 0 && count == 1 && collapsed == 1, "object count 1");
    check(strstr(json_fold_display(fold), "对象 (1)") != NULL, "object label");
    root = line_of(json_fold_display(fold), "- {");
    if (root < 0) root = 0;
    check(json_fold_toggle(fold, root, &kind, &count, &collapsed), "toggle root");
    check(kind == 0 && count == 2 && collapsed == 1, "root two members");
    check(strstr(json_fold_display(fold), "对象 (2)") != NULL, "root label");
    check(strstr(json_fold_display(fold), "数组 (3)") == NULL, "nested summary hidden");
    check(json_fold_toggle(fold, 0, &kind, &count, &collapsed), "expand root");
    check(collapsed == 0, "root expanded");
    check(strstr(json_fold_display(fold), "数组 (3)") != NULL, "array still collapsed");
    json_fold_free(fold);
    json_result_free(&pretty);
}

static void test_base64(void) {
    char* url;
    size_t i;
    B64Result enc, dec;

    check_b64_enc("", "", "enc empty");
    check_b64_enc("hello", "aGVsbG8=", "enc hello");
    check_b64_enc("小工具", "5bCP5bel5YW3", "enc cn");
    check_b64_enc("你好", "5L2g5aW9", "enc hi");
    check_b64_dec("aGVsbG8=", "hello", "dec hello");
    check_b64_dec("aGVsbG8", "hello", "dec no pad");
    check_b64_dec("aGVs\nbG8=", "hello", "dec newline");
    check_b64_dec("  aGVs bG8=  ", "hello", "dec spaces");
    check_b64_dec("5bCP5bel5YW3", "小工具", "dec cn");
    check_b64_dec_err("", "请输入", "dec empty");
    check_b64_dec_err("@@@@", "非法字符", "dec bad char");
    check_b64_dec_err("a", "长度不正确", "dec len");
    check_b64_dec_err("YQ=", "填充", "dec bad pad");
    check_b64_dec_err("/w==", "UTF-8", "dec binary");

    enc = b64_encode_utf8("小工具箱很好用！>>>");
    check(enc.ok, "enc sample");
    if (enc.ok) {
        url = (char*)malloc(strlen(enc.text) * 2 + 8);
        check(url != NULL, "alloc url");
        if (url) {
            size_t j = 0;
            for (i = 0; enc.text[i]; i++) {
                char c = enc.text[i];
                if (i == 4) url[j++] = '\n';
                if (c == '+') c = '-';
                if (c == '/') c = '_';
                if (c == '=') continue;
                url[j++] = c;
                if (i == 8) url[j++] = ' ';
            }
            url[j] = '\0';
            dec = b64_decode_utf8(url);
            if (!dec.ok) fail_msg("urlsafe roundtrip", dec.error);
            else check_str(dec.text, "小工具箱很好用！>>>", "urlsafe roundtrip");
            b64_result_free(&dec);
            free(url);
        }
    }
    b64_result_free(&enc);

    enc = b64_encode_utf8("hello");
    dec = b64_decode_utf8(enc.ok ? enc.text : "");
    if (!dec.ok) fail_msg("round hello", dec.error);
    else check_str(dec.text, "hello", "round hello");
    b64_result_free(&enc);
    b64_result_free(&dec);
}

static void test_time_utc(void) {
    int y, m;
    check_time("0", TIME_UNIT_AUTO, TIME_ZONE_UTC, "1970-01-01 00:00:00", "1970-01-01T00:00:00Z", "0", "0", "秒", "epoch 0");
    check_time("1700000000", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2023-11-14 22:13:20", "2023-11-14T22:13:20Z", "1700000000",
               "1700000000000", "秒", "1700000000");
    check_time("1700000000000", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2023-11-14 22:13:20", NULL, "1700000000", "1700000000000",
               "毫秒", "ms auto");
    check_time("1700000000.25", TIME_UNIT_SEC, TIME_ZONE_UTC, "2023-11-14 22:13:20.250", "2023-11-14T22:13:20.250Z",
               "1700000000.250", "1700000000250", "秒", "fraction");
    check_time("1700000000", TIME_UNIT_MS, TIME_ZONE_UTC, "1970-01-20 16:13:20", NULL, "1700000", "1700000000", "毫秒",
               "force ms");
    check_time("1700000000ms", TIME_UNIT_AUTO, TIME_ZONE_UTC, "1970-01-20 16:13:20", NULL, NULL, "1700000000", "毫秒",
               "suffix ms");
    check_time("1700000000 s", TIME_UNIT_MS, TIME_ZONE_UTC, "2023-11-14 22:13:20", NULL, "1700000000", NULL, "秒",
               "suffix s overrides");
    check_time("-1", TIME_UNIT_SEC, TIME_ZONE_UTC, "1969-12-31 23:59:59", "1969-12-31T23:59:59Z", "-1", "-1000", "秒",
               "neg 1");
    check_time("-1.5", TIME_UNIT_SEC, TIME_ZONE_UTC, "1969-12-31 23:59:58.500", NULL, "-1.500", "-1500", NULL, "neg frac");
    check_time("1970-01-01T00:00:00Z", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "1970-01-01 00:00:00", "1970-01-01T00:00:00Z", "0",
               "0", "UTC", "iso z");
    check_time("2024-01-02T15:04:05+08:00", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2024-01-02 07:04:05", "2024-01-02T07:04:05Z",
               "1704179045", "1704179045000", "+08:00", "offset");
    check_time("2024-01-02T07:04:05Z", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", NULL, "1704179045", NULL,
               "UTC", "z date");
    check_time("2024-01-02 07:04:05 UTC", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", NULL, "1704179045", NULL,
               "UTC", "utc word");
    check_time("2024-01-02T03:04:05.006Z", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2024-01-02 03:04:05.006",
               "2024-01-02T03:04:05.006Z", "1704164645.006", "1704164645006", NULL, "ms date");
    check_time("1.7e9", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2023-11-14 22:13:20", NULL, "1700000000", NULL, "秒", "sci");
    check_time("  \"1700000000\"  ", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2023-11-14 22:13:20", NULL, "1700000000", NULL, NULL,
               "quotes");
    check_time("2024.5", TIME_UNIT_SEC, TIME_ZONE_UTC, "1970-01-01 00:33:44.500", NULL, "2024.500", "2024500", "秒",
               "four digit fraction is number");

    check_time_err("", TIME_UNIT_AUTO, TIME_ZONE_UTC, "请输入", "empty time");
    check_time_err("2024-13-01", TIME_UNIT_AUTO, TIME_ZONE_UTC, "月份无效", "bad month");
    check_time_err("2023-02-29", TIME_UNIT_AUTO, TIME_ZONE_UTC, "日期无效", "bad feb");
    check_time("2024-02-29T00:00:00Z", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2024-02-29 00:00:00", NULL, NULL, NULL, NULL,
               "leap day");
    check_time_err("not a date", TIME_UNIT_AUTO, TIME_ZONE_UTC, "无法识别", "garbage");
    check_time_err("2024-01-02T25:00:00Z", TIME_UNIT_AUTO, TIME_ZONE_UTC, "时间无效", "bad hour");

    for (y = 1; y <= 9999; y += 1) {
        for (m = 1; m <= 12; m++) {
            char in[40];
            char want[40];
            int d = 28;
            TimeResult r;
            if (m == 2) d = ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0)) ? 29 : 28;
            snprintf(in, sizeof in, "%04d-%02d-%02dT12:30:00Z", y, m, d);
            snprintf(want, sizeof want, "%04d-%02d-%02dT12:30:00Z", y, m, d);
            r = time_convert(in, TIME_UNIT_AUTO, TIME_ZONE_UTC);
            if (!r.ok || strcmp(r.iso_s, want) != 0) {
                fprintf(stderr, "FAIL calendar %s -> %s (%s)\n", in, r.ok ? r.iso_s : r.error, r.unix_sec);
                g_fail++;
                return;
            }
        }
    }
}

static void test_time_local(void) {
    TimeResult r, back;
#ifndef _WIN32
    setenv("TZ", "Asia/Shanghai", 1);
    tzset();
    check_time("0", TIME_UNIT_SEC, TIME_ZONE_LOCAL, "1970-01-01 00:00:00", NULL, "0", "0", NULL, "sh epoch");
    r = time_convert("0", TIME_UNIT_SEC, TIME_ZONE_LOCAL);
    check(r.ok, "sh local ok");
    check_str(r.local_s, "1970-01-01 08:00:00", "sh local 0");
    check_time("2024-01-02 15:04:05", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", "2024-01-02T07:04:05Z",
               "1704179045", "1704179045000", "本地", "sh local date");
    check_time("2024年1月2日 15:04:05", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", NULL, "1704179045", NULL,
               "本地", "cn date");
    check_time("2024/1/2 15:04:05", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", NULL, "1704179045", NULL, NULL,
               "slash date");
    check_time("2024.1.2 15：04：05", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", NULL, "1704179045", NULL, NULL,
               "dot and fullwidth colon");
    check_time("20240102150405", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-02 07:04:05", NULL, "1704179045", NULL, "本地",
               "compact 14");
    check_time("20240102", TIME_UNIT_AUTO, TIME_ZONE_LOCAL, "2024-01-01 16:00:00", NULL, NULL, NULL, "本地", "compact 8");
    check_time("2024-01-02 15:04:05", TIME_UNIT_AUTO, TIME_ZONE_UTC, "2024-01-02 15:04:05", NULL, NULL, NULL, "UTC",
               "same text as utc");
#endif
    r = time_convert("1700000000", TIME_UNIT_SEC, TIME_ZONE_LOCAL);
    if (!r.ok) fail_msg("local round", r.error);
    else {
        check_str(r.utc_s, "2023-11-14 22:13:20", "round utc");
        back = time_convert(r.local_s, TIME_UNIT_AUTO, TIME_ZONE_LOCAL);
        if (!back.ok) fail_msg("local round back", back.error);
        else check_str(back.unix_sec, "1700000000", "local roundtrip");
    }
    r = time_convert("1700000000.25", TIME_UNIT_SEC, TIME_ZONE_UTC);
    if (!r.ok) fail_msg("frac round", r.error);
    else {
        back = time_convert(r.local_s, TIME_UNIT_AUTO, TIME_ZONE_LOCAL);
        if (!back.ok) fail_msg("frac round back", back.error);
        else check_str(back.unix_ms, "1700000000250", "frac local roundtrip");
    }
}

static void test_now(void) {
    char local[64], utc[64], sec[48], ms[48];
    time_t t = time(NULL);
    long long got;
    check(time_now_snapshot(local, 64, utc, 64, sec, 48, ms, 48), "now");
    got = atoll(sec);
    check(llabs(got - (long long)t) <= 2, "now close to time()");
}

int main(void) {
    test_json();
    test_fold();
    test_base64();
    test_time_utc();
    test_time_local();
    test_now();
    if (g_fail) {
        fprintf(stderr, "%d failed\n", g_fail);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
