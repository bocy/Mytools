/* Mytools：JSON、时间戳、Base64。纯 Win32，无后台服务。 */

#define WINVER 0x0601
#define _WIN32_WINNT 0x0601
#define _WIN32_IE 0x0600

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>

#include "base64_util.h"
#include "icon_win.h"
#include "json_fold.h"
#include "json_format.h"
#include "time_convert.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WM_RUN (WM_APP + 1)

enum {
    ID_TAB = 100,
    ID_JSON_PRETTY = 201,
    ID_JSON_MIN = 202,
    ID_JSON_PASTE = 203,
    ID_JSON_CLEAR = 204,
    ID_JSON_COPY = 205,
    ID_JSON_SWAP = 206,
    ID_JSON_FOLD = 207,
    ID_TIME_GO = 301,
    ID_TIME_PASTE = 302,
    ID_TIME_CLEAR = 303,
    ID_TIME_NOW = 304,
    ID_TIME_COPY_NOW_SEC = 305,
    ID_TIME_COPY_NOW_MS = 306,
    ID_TIME_COPY_LOCAL = 311,
    ID_TIME_COPY_UTC = 312,
    ID_TIME_COPY_ISO = 313,
    ID_TIME_COPY_SEC = 314,
    ID_TIME_COPY_MS = 315,
    ID_B64_ENC = 401,
    ID_B64_DEC = 402,
    ID_B64_PASTE = 403,
    ID_B64_CLEAR = 404,
    ID_B64_COPY = 405,
    ID_B64_SWAP = 406
};

typedef struct App {
    HINSTANCE hinst;
    HWND main;
    HWND tab;
    HWND host; /* the only sibling that sits in the tab's page area */
    HWND panel[3];
    int page;
    HFONT fontUi;
    HFONT fontCode;
    HBRUSH brBg;
    HBRUSH brPanel;
    HBRUSH brEdit;
    int dpi;

    HWND jsonIn, jsonOut, jsonStatus, jsonLblIn, jsonLblOut;
    HWND btnJsonPretty, btnJsonMin, btnJsonPaste, btnJsonClear, btnJsonCopy, btnJsonSwap, btnJsonFold;
    JsonFold* fold;

    HWND timeNow, timeGroup, timeLblIn, timeIn, timeDetected, timeHint, timeStatus;
    HWND lblUnit, lblZone, lblLocal, lblUtc, lblIso, lblSec, lblMs;
    HWND timeAuto, timeSecRadio, timeMsRadio, timeLocalMode, timeUtcMode;
    HWND timeLocal, timeUtc, timeIso, timeUnixSec, timeUnixMs;
    HWND btnTimeGo, btnTimePaste, btnTimeClear, btnTimeNow;
    HWND btnCopyNowSec, btnCopyNowMs;
    HWND btnCopyLocal, btnCopyUtc, btnCopyIso, btnCopySec, btnCopyMs;

    HWND b64In, b64Out, b64Status, b64LblIn, b64LblOut;
    HWND btnB64Enc, btnB64Dec, btnB64Paste, btnB64Clear, btnB64Copy, btnB64Swap;

    HICON icons[16];
    int icon_px[16];
    int icon_n;
    HICON icon_small;
    HICON icon_big;
} App;

static App g;

static int Dp(int px) {
    int dpi = g.dpi > 0 ? g.dpi : 96;
    return MulDiv(px, dpi, 96);
}

static void to_wide(const char* utf8, wchar_t* buf, int n) {
    if (!utf8) utf8 = "";
    if (n <= 0) return;
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, n) <= 0) buf[0] = L'\0';
}

static void SetLabelUtf8(HWND hwnd, const char* utf8) {
    wchar_t buf[768];
    to_wide(utf8, buf, 768);
    SetWindowTextW(hwnd, buf);
}

static void SetStatusUtf8(HWND hwnd, int kind, const char* utf8) {
    SetLabelUtf8(hwnd, utf8);
    SetPropW(hwnd, L"kind", (HANDLE)(INT_PTR)(kind + 1));
    InvalidateRect(hwnd, NULL, TRUE);
}

static int utf8_cps(const char* s) {
    int n = 0;
    const unsigned char* p = (const unsigned char*)(s ? s : "");
    while (*p) {
        if ((*p & 0xC0) != 0x80) n++;
        p++;
    }
    return n;
}

static char* GetTextUtf8(HWND edit) {
    int n = GetWindowTextLengthW(edit);
    wchar_t* w;
    int bytes;
    char* u;
    if (n < 0) return NULL;
    w = (wchar_t*)malloc(((size_t)n + 1) * sizeof(wchar_t));
    if (!w) return NULL;
    GetWindowTextW(edit, w, n + 1);
    bytes = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (bytes <= 0) {
        free(w);
        return NULL;
    }
    u = (char*)malloc((size_t)bytes);
    if (!u) {
        free(w);
        return NULL;
    }
    WideCharToMultiByte(CP_UTF8, 0, w, -1, u, bytes, NULL, NULL);
    free(w);
    return u;
}

static void SetTextUtf8(HWND edit, const char* utf8) {
    size_t n, i, j, extra = 0;
    char* crlf;
    int wchars;
    wchar_t* w;
    if (!utf8) utf8 = "";
    n = strlen(utf8);
    for (i = 0; i < n; i++) {
        if (utf8[i] == '\n' && (i == 0 || utf8[i - 1] != '\r')) extra++;
    }
    crlf = (char*)malloc(n + extra + 1);
    if (!crlf) return;
    for (i = 0, j = 0; i < n; i++) {
        if (utf8[i] == '\n' && (i == 0 || utf8[i - 1] != '\r')) crlf[j++] = '\r';
        crlf[j++] = utf8[i];
    }
    crlf[j] = '\0';
    wchars = MultiByteToWideChar(CP_UTF8, 0, crlf, -1, NULL, 0);
    if (wchars <= 0) {
        free(crlf);
        return;
    }
    w = (wchar_t*)malloc((size_t)wchars * sizeof(wchar_t));
    if (!w) {
        free(crlf);
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, crlf, -1, w, wchars);
    SetWindowTextW(edit, w);
    free(w);
    free(crlf);
}

static wchar_t* ClipboardGet(void) {
    wchar_t* result = NULL;
    if (!OpenClipboard(g.main)) return NULL;
    if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        HGLOBAL h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            const wchar_t* p = (const wchar_t*)GlobalLock(h);
            if (p) {
                size_t n = wcslen(p);
                result = (wchar_t*)malloc((n + 1) * sizeof(wchar_t));
                if (result) memcpy(result, p, (n + 1) * sizeof(wchar_t));
                GlobalUnlock(h);
            }
        }
    }
    CloseClipboard();
    return result;
}

static int ClipboardSet(const wchar_t* text) {
    size_t n;
    HGLOBAL h;
    wchar_t* p;
    if (!text) return 0;
    n = wcslen(text);
    h = GlobalAlloc(GMEM_MOVEABLE, (n + 1) * sizeof(wchar_t));
    if (!h) return 0;
    p = (wchar_t*)GlobalLock(h);
    if (!p) {
        GlobalFree(h);
        return 0;
    }
    memcpy(p, text, (n + 1) * sizeof(wchar_t));
    GlobalUnlock(h);
    if (!OpenClipboard(g.main)) {
        GlobalFree(h);
        return 0;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, h)) {
        GlobalFree(h);
        CloseClipboard();
        return 0;
    }
    CloseClipboard();
    return 1;
}

static void CopyHwnd(HWND edit, HWND status) {
    int n = GetWindowTextLengthW(edit);
    wchar_t* w;
    if (n <= 0) {
        SetStatusUtf8(status, 2, "没有可复制的内容。");
        return;
    }
    w = (wchar_t*)malloc(((size_t)n + 1) * sizeof(wchar_t));
    if (!w) {
        SetStatusUtf8(status, 2, "内存不足。");
        return;
    }
    GetWindowTextW(edit, w, n + 1);
    if (w[0] == L'\0') {
        free(w);
        SetStatusUtf8(status, 2, "没有可复制的内容。");
        return;
    }
    if (ClipboardSet(w)) SetStatusUtf8(status, 1, "已复制到剪贴板。");
    else SetStatusUtf8(status, 2, "复制失败。");
    free(w);
}

static void PasteHwnd(HWND edit, HWND status) {
    wchar_t* w = ClipboardGet();
    if (!w || w[0] == L'\0') {
        free(w);
        SetStatusUtf8(status, 2, "剪贴板里没有文本。");
        return;
    }
    SetWindowTextW(edit, w);
    free(w);
    SetStatusUtf8(status, 0, "已粘贴。");
}

static void SwapToInput(HWND in, HWND out, HWND status) {
    char* t = GetTextUtf8(out);
    if (!t || t[0] == '\0') {
        free(t);
        SetStatusUtf8(status, 2, "没有可放回输入框的结果。");
        return;
    }
    SetTextUtf8(in, t);
    SetWindowTextW(out, L"");
    free(t);
    SetStatusUtf8(status, 0, "已将结果放回输入框。");
}

static const char* kJsonHint =
    "Ctrl+Enter 格式化。点结果行首的 -/+，或点「折叠」，可收起对象和数组。出错会定位到输入位置。";
static const char* kB64Hint = "编码、解码都按 UTF-8。解码会忽略空白，也接受缺少的填充和 URL 安全字符。Ctrl+Enter 编码，Ctrl+Shift+Enter 解码。";
static const char* kTimeHint = "输入时间戳或日期后点击「转换」。Ctrl+Enter 同样可以转换。";

static int WcharStep(const wchar_t* w, int i, int n) {
    if (w[i] >= 0xD800 && w[i] <= 0xDBFF && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) return 2;
    return 1;
}

/* Select from the error column to the end of that line, and scroll it into view. */
static void SelectEditLineCol(HWND edit, int line, int col) {
    int n;
    int i;
    int cur_line;
    int line_start;
    int line_end;
    int start;
    int cur_col;
    wchar_t* w;
    if (!edit || line < 1) return;
    if (col < 1) col = 1;
    n = GetWindowTextLengthW(edit);
    w = (wchar_t*)malloc(((size_t)n + 1) * sizeof(wchar_t));
    if (!w) return;
    GetWindowTextW(edit, w, n + 1);
    i = 0;
    cur_line = 1;
    while (i < n && cur_line < line) {
        if (w[i] == L'\r') {
            i++;
            if (i < n && w[i] == L'\n') i++;
            cur_line++;
        } else if (w[i] == L'\n') {
            i++;
            cur_line++;
        } else {
            i += WcharStep(w, i, n);
        }
    }
    line_start = i;
    line_end = i;
    while (line_end < n && w[line_end] != L'\r' && w[line_end] != L'\n') line_end++;
    start = line_start;
    cur_col = 1;
    i = line_start;
    while (i < line_end && cur_col < col) {
        i += WcharStep(w, i, n);
        cur_col++;
    }
    if (cur_col == col && i < line_end) start = i;
    else start = line_start;
    if (start >= line_end) start = line_start;
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, (WPARAM)start, (LPARAM)line_end);
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    free(w);
}

static void CopyUtf8Text(const char* utf8, HWND status) {
    wchar_t* w;
    int n;
    char* crlf;
    size_t i, j, len, extra = 0;
    if (!utf8) utf8 = "";
    len = strlen(utf8);
    for (i = 0; i < len; i++) {
        if (utf8[i] == '\n' && (i == 0 || utf8[i - 1] != '\r')) extra++;
    }
    crlf = (char*)malloc(len + extra + 1);
    if (!crlf) {
        SetStatusUtf8(status, 2, "内存不足。");
        return;
    }
    for (i = 0, j = 0; i < len; i++) {
        if (utf8[i] == '\n' && (i == 0 || utf8[i - 1] != '\r')) crlf[j++] = '\r';
        crlf[j++] = utf8[i];
    }
    crlf[j] = '\0';
    n = MultiByteToWideChar(CP_UTF8, 0, crlf, -1, NULL, 0);
    w = n > 0 ? (wchar_t*)malloc((size_t)n * sizeof(wchar_t)) : NULL;
    if (!w) {
        free(crlf);
        SetStatusUtf8(status, 2, "内存不足。");
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, crlf, -1, w, n);
    free(crlf);
    if (w[0] == L'\0') {
        free(w);
        SetStatusUtf8(status, 2, "没有可复制的内容。");
        return;
    }
    if (ClipboardSet(w)) SetStatusUtf8(status, 1, "已复制完整 JSON（不含折叠标记）。");
    else SetStatusUtf8(status, 2, "复制失败。");
    free(w);
}

static void ShowFold(int keep_top, int caret_line) {
    const char* disp;
    int first;
    int now;
    int idx;
    if (!g.fold) return;
    disp = json_fold_display(g.fold);
    first = keep_top ? (int)SendMessageW(g.jsonOut, EM_GETFIRSTVISIBLELINE, 0, 0) : 0;
    SetTextUtf8(g.jsonOut, disp);
    if (keep_top) {
        now = (int)SendMessageW(g.jsonOut, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (first != now) SendMessageW(g.jsonOut, EM_LINESCROLL, 0, (LPARAM)(first - now));
    }
    if (caret_line >= 0) {
        idx = (int)SendMessageW(g.jsonOut, EM_LINEINDEX, (WPARAM)caret_line, 0);
        if (idx < 0) idx = 0;
        SendMessageW(g.jsonOut, EM_SETSEL, (WPARAM)idx, (LPARAM)idx);
        SendMessageW(g.jsonOut, EM_SCROLLCARET, 0, 0);
    }
}

static void ToggleFoldLine(int disp_line) {
    int kind = 0;
    int count = 0;
    int collapsed = 0;
    char st[128];
    if (!g.fold) {
        SetStatusUtf8(g.jsonStatus, 2, "请先格式化 JSON，再折叠。");
        return;
    }
    if (!json_fold_toggle(g.fold, disp_line, &kind, &count, &collapsed)) {
        SetStatusUtf8(g.jsonStatus, 0, "这一行不在对象或数组里。点带 - 或 + 的行，或点到其内部。");
        return;
    }
    ShowFold(1, disp_line);
    if (collapsed) {
        snprintf(st, sizeof st, kind ? "已折叠，数组 (%d)。再点 + 或「折叠」可展开。" : "已折叠，对象 (%d)。再点 + 或「折叠」可展开。",
                 count);
    } else {
        snprintf(st, sizeof st, "已展开。");
    }
    SetStatusUtf8(g.jsonStatus, 1, st);
}

static int LineFromEditPoint(HWND edit, int x, int y) {
    LRESULT info = SendMessageW(edit, EM_CHARFROMPOS, 0, MAKELPARAM(x, y));
    return (int)(short)HIWORD(info);
}

static int PointInFoldGutter(HWND edit, int x) {
    HDC hdc;
    HFONT old;
    SIZE sz;
    int margin;
    hdc = GetDC(edit);
    if (!hdc) return 0;
    old = (HFONT)SelectObject(hdc, (HFONT)SendMessageW(edit, WM_GETFONT, 0, 0));
    GetTextExtentPoint32W(hdc, L"- ", 2, &sz);
    SelectObject(hdc, old);
    ReleaseDC(edit, hdc);
    margin = LOWORD((DWORD)SendMessageW(edit, EM_GETMARGINS, 0, 0));
    return x <= margin + sz.cx + 2;
}

static LRESULT CALLBACK JsonOutProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)id;
    (void)data;
    if (msg == WM_LBUTTONDOWN && PointInFoldGutter(hwnd, GET_X_LPARAM(lp))) {
        ToggleFoldLine(LineFromEditPoint(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp)));
        return 0;
    }
    if (msg == WM_LBUTTONDBLCLK) {
        if (!PointInFoldGutter(hwnd, GET_X_LPARAM(lp))) {
            ToggleFoldLine(LineFromEditPoint(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp)));
        }
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static void DoJson(int pretty) {
    char* in = GetTextUtf8(g.jsonIn);
    JsonResult r;
    char st[160];
    if (!in) {
        SetStatusUtf8(g.jsonStatus, 2, "读取输入失败。");
        return;
    }
    r = json_format(in, pretty);
    free(in);
    if (!r.ok) {
        if (g.fold) json_fold_set(g.fold, "");
        SetTextUtf8(g.jsonOut, "");
        SetStatusUtf8(g.jsonStatus, 2, r.error);
        if (r.err_line > 0) SelectEditLineCol(g.jsonIn, r.err_line, r.err_col);
        json_result_free(&r);
        return;
    }
    if (pretty && g.fold && json_fold_set(g.fold, r.text)) {
        ShowFold(0, -1);
        SendMessageW(g.jsonOut, EM_SETSEL, 0, 0);
    } else {
        if (g.fold) json_fold_set(g.fold, "");
        SetTextUtf8(g.jsonOut, r.text);
        SendMessageW(g.jsonOut, EM_SETSEL, 0, 0);
    }
    snprintf(st, sizeof st, pretty ? "已格式化，%d 个字符。行首 - 可折叠，数组会显示个数。" : "已压缩，%d 个字符。",
             utf8_cps(r.text));
    SetStatusUtf8(g.jsonStatus, 1, st);
    json_result_free(&r);
}

static void DoB64(int encode) {
    char* in = GetTextUtf8(g.b64In);
    B64Result r;
    char st[128];
    const char* text;
    if (!in) {
        SetStatusUtf8(g.b64Status, 2, "读取输入失败。");
        return;
    }
    r = encode ? b64_encode_utf8(in) : b64_decode_utf8(in);
    free(in);
    if (!r.ok) {
        SetTextUtf8(g.b64Out, "");
        SetStatusUtf8(g.b64Status, 2, r.error);
        b64_result_free(&r);
        return;
    }
    text = r.text ? r.text : "";
    SetTextUtf8(g.b64Out, text);
    snprintf(st, sizeof st, encode ? "已编码，%d 个字符。" : "已解码，%d 个字符。", utf8_cps(text));
    SetStatusUtf8(g.b64Status, 1, st);
    b64_result_free(&r);
}

static void ClearTimeOut(void) {
    SetWindowTextW(g.timeLocal, L"");
    SetWindowTextW(g.timeUtc, L"");
    SetWindowTextW(g.timeIso, L"");
    SetWindowTextW(g.timeUnixSec, L"");
    SetWindowTextW(g.timeUnixMs, L"");
    SetWindowTextW(g.timeDetected, L"");
}

static void DoTime(void) {
    char* in = GetTextUtf8(g.timeIn);
    TimeUnitMode unit = TIME_UNIT_AUTO;
    TimeZoneMode zone = TIME_ZONE_LOCAL;
    TimeResult r;
    if (SendMessageW(g.timeSecRadio, BM_GETCHECK, 0, 0) == BST_CHECKED) unit = TIME_UNIT_SEC;
    else if (SendMessageW(g.timeMsRadio, BM_GETCHECK, 0, 0) == BST_CHECKED) unit = TIME_UNIT_MS;
    if (SendMessageW(g.timeUtcMode, BM_GETCHECK, 0, 0) == BST_CHECKED) zone = TIME_ZONE_UTC;
    if (!in) {
        SetStatusUtf8(g.timeStatus, 2, "读取输入失败。");
        return;
    }
    r = time_convert(in, unit, zone);
    free(in);
    if (!r.ok) {
        ClearTimeOut();
        SetStatusUtf8(g.timeStatus, 2, r.error);
        return;
    }
    SetTextUtf8(g.timeLocal, r.local_s);
    SetTextUtf8(g.timeUtc, r.utc_s);
    SetTextUtf8(g.timeIso, r.iso_s);
    SetTextUtf8(g.timeUnixSec, r.unix_sec);
    SetTextUtf8(g.timeUnixMs, r.unix_ms);
    SetLabelUtf8(g.timeDetected, r.detected);
    SetStatusUtf8(g.timeStatus, 1, "已转换。");
}

static int ReadNow(char* local, char* utc, char* sec, char* ms) {
    return time_now_snapshot(local, 64, utc, 64, sec, 48, ms, 48);
}

static void RefreshClock(void) {
    char local[64], utc[64], sec[48], ms[48], line[192];
    if (!g.timeNow) return;
    if (!ReadNow(local, utc, sec, ms)) {
        SetLabelUtf8(g.timeNow, "当前时间不可用");
        return;
    }
    snprintf(line, sizeof line, "当前时间    %s（本地）    %s（UTC）", local, utc);
    SetLabelUtf8(g.timeNow, line);
}

static void UseNow(void) {
    char local[64], utc[64], sec[48], ms[48];
    if (!ReadNow(local, utc, sec, ms)) {
        SetStatusUtf8(g.timeStatus, 2, "读取当前时间失败。");
        return;
    }
    SetTextUtf8(g.timeIn, ms);
    SendMessageW(g.timeMsRadio, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(g.timeAuto, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(g.timeSecRadio, BM_SETCHECK, BST_UNCHECKED, 0);
    DoTime();
    SetStatusUtf8(g.timeStatus, 1, "已填入当前 Unix 毫秒并转换。");
}

static void CopyNow(int as_ms) {
    char local[64], utc[64], sec[48], ms[48];
    wchar_t w[48];
    if (!ReadNow(local, utc, sec, ms)) {
        SetStatusUtf8(g.timeStatus, 2, "读取当前时间失败。");
        return;
    }
    to_wide(as_ms ? ms : sec, w, 48);
    if (ClipboardSet(w)) {
        SetStatusUtf8(g.timeStatus, 1, as_ms ? "已复制当前 Unix 毫秒。" : "已复制当前 Unix 秒。");
    } else {
        SetStatusUtf8(g.timeStatus, 2, "复制失败。");
    }
}

static void RunPrimary(int shift) {
    int sel = TabCtrl_GetCurSel(g.tab);
    if (sel < 0) sel = 0;
    if (sel == 0) DoJson(shift ? 0 : 1);
    else if (sel == 1) DoTime();
    else DoB64(shift ? 0 : 1);
}

static void HandleCommand(int id) {
    switch (id) {
    case ID_JSON_PRETTY: DoJson(1); break;
    case ID_JSON_MIN: DoJson(0); break;
    case ID_JSON_PASTE: PasteHwnd(g.jsonIn, g.jsonStatus); break;
    case ID_JSON_CLEAR:
        if (g.fold) json_fold_set(g.fold, "");
        SetWindowTextW(g.jsonIn, L"");
        SetWindowTextW(g.jsonOut, L"");
        SetStatusUtf8(g.jsonStatus, 0, kJsonHint);
        break;
    case ID_JSON_COPY: {
        const char* full = g.fold ? json_fold_full(g.fold) : "";
        if (full[0]) CopyUtf8Text(full, g.jsonStatus);
        else CopyHwnd(g.jsonOut, g.jsonStatus);
        break;
    }
    case ID_JSON_SWAP: {
        const char* full = g.fold ? json_fold_full(g.fold) : "";
        if (full[0]) {
            SetTextUtf8(g.jsonIn, full);
            if (g.fold) json_fold_set(g.fold, "");
            SetWindowTextW(g.jsonOut, L"");
            SetStatusUtf8(g.jsonStatus, 0, "已将完整 JSON 放回输入框。");
        } else {
            SwapToInput(g.jsonIn, g.jsonOut, g.jsonStatus);
        }
        break;
    }
    case ID_JSON_FOLD: {
        int line = (int)SendMessageW(g.jsonOut, EM_LINEFROMCHAR, (WPARAM)-1, 0);
        ToggleFoldLine(line);
        break;
    }
    case ID_TIME_GO: DoTime(); break;
    case ID_TIME_PASTE: PasteHwnd(g.timeIn, g.timeStatus); break;
    case ID_TIME_CLEAR:
        SetWindowTextW(g.timeIn, L"");
        ClearTimeOut();
        SetStatusUtf8(g.timeStatus, 0, kTimeHint);
        break;
    case ID_TIME_NOW: UseNow(); break;
    case ID_TIME_COPY_NOW_SEC: CopyNow(0); break;
    case ID_TIME_COPY_NOW_MS: CopyNow(1); break;
    case ID_TIME_COPY_LOCAL: CopyHwnd(g.timeLocal, g.timeStatus); break;
    case ID_TIME_COPY_UTC: CopyHwnd(g.timeUtc, g.timeStatus); break;
    case ID_TIME_COPY_ISO: CopyHwnd(g.timeIso, g.timeStatus); break;
    case ID_TIME_COPY_SEC: CopyHwnd(g.timeUnixSec, g.timeStatus); break;
    case ID_TIME_COPY_MS: CopyHwnd(g.timeUnixMs, g.timeStatus); break;
    case ID_B64_ENC: DoB64(1); break;
    case ID_B64_DEC: DoB64(0); break;
    case ID_B64_PASTE: PasteHwnd(g.b64In, g.b64Status); break;
    case ID_B64_CLEAR:
        SetWindowTextW(g.b64In, L"");
        SetWindowTextW(g.b64Out, L"");
        SetStatusUtf8(g.b64Status, 0, kB64Hint);
        break;
    case ID_B64_COPY: CopyHwnd(g.b64Out, g.b64Status); break;
    case ID_B64_SWAP: SwapToInput(g.b64In, g.b64Out, g.b64Status); break;
    default: break;
    }
}

static HWND Lbl(HWND parent, const char* utf8, DWORD extra) {
    wchar_t buf[768];
    to_wide(utf8, buf, 768);
    return CreateWindowExW(0, L"STATIC", buf, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | extra, 0, 0, 10, 10, parent,
                           NULL, g.hinst, NULL);
}

static HWND Btn(HWND parent, int id, const char* utf8) {
    wchar_t buf[64];
    to_wide(utf8, buf, 64);
    return CreateWindowExW(0, L"BUTTON", buf, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | BS_PUSHBUTTON, 0, 0, 10, 10,
                           parent, (HMENU)(INT_PTR)id, g.hinst, NULL);
}

static HWND EditBox(HWND parent, DWORD extra, int limit) {
    HWND h = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL | extra, 0, 0, 10, 10, parent,
                            NULL, g.hinst, NULL);
    if (h) SendMessageW(h, EM_SETLIMITTEXT, (WPARAM)limit, 0);
    return h;
}

static void Cue(HWND edit, const char* utf8) {
    wchar_t buf[256];
    to_wide(utf8, buf, 256);
    SendMessageW(edit, EM_SETCUEBANNER, TRUE, (LPARAM)buf);
}

static HWND Radio(HWND parent, const char* utf8, int group_start) {
    wchar_t buf[64];
    DWORD style = WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON;
    to_wide(utf8, buf, 64);
    if (group_start) style |= WS_GROUP | WS_TABSTOP;
    return CreateWindowExW(0, L"BUTTON", buf, style, 0, 0, 10, 10, parent, NULL, g.hinst, NULL);
}

static BOOL CALLBACK SetChildFont(HWND hwnd, LPARAM lp) {
    SendMessageW(hwnd, WM_SETFONT, (WPARAM)lp, TRUE);
    return TRUE;
}

static void ApplyFonts(void) {
    int i;
    HWND edits[8];
    int n;
    if (g.fontUi) {
        if (g.tab) SendMessageW(g.tab, WM_SETFONT, (WPARAM)g.fontUi, TRUE);
        for (i = 0; i < 3; i++) {
            if (g.panel[i]) EnumChildWindows(g.panel[i], SetChildFont, (LPARAM)g.fontUi);
        }
    }
    if (!g.fontCode) return;
    edits[0] = g.jsonIn;
    edits[1] = g.jsonOut;
    edits[2] = g.b64In;
    edits[3] = g.b64Out;
    edits[4] = g.timeIn;
    edits[5] = g.timeLocal;
    edits[6] = g.timeUtc;
    edits[7] = g.timeIso;
    for (n = 0; n < 8; n++) {
        if (edits[n]) SendMessageW(edits[n], WM_SETFONT, (WPARAM)g.fontCode, TRUE);
    }
    if (g.timeUnixSec) SendMessageW(g.timeUnixSec, WM_SETFONT, (WPARAM)g.fontCode, TRUE);
    if (g.timeUnixMs) SendMessageW(g.timeUnixMs, WM_SETFONT, (WPARAM)g.fontCode, TRUE);
}

static void RebuildFonts(void) {
    if (g.fontUi) DeleteObject(g.fontUi);
    if (g.fontCode) DeleteObject(g.fontCode);
    g.fontUi = CreateFontW(-MulDiv(10, g.dpi > 0 ? g.dpi : 96, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                           L"Microsoft YaHei UI");
    g.fontCode = CreateFontW(-MulDiv(11, g.dpi > 0 ? g.dpi : 96, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
    ApplyFonts();
}

static void FillTabs(void) {
    TCITEMW it;
    wchar_t t0[16], t1[16], t2[16];
    int sel = 0;
    if (!g.tab) return;
    if (TabCtrl_GetItemCount(g.tab) > 0) sel = TabCtrl_GetCurSel(g.tab);
    TabCtrl_DeleteAllItems(g.tab);
    to_wide("JSON", t0, 16);
    to_wide("时间戳", t1, 16);
    to_wide("Base64", t2, 16);
    memset(&it, 0, sizeof it);
    it.mask = TCIF_TEXT;
    it.pszText = t0;
    TabCtrl_InsertItem(g.tab, 0, &it);
    it.pszText = t1;
    TabCtrl_InsertItem(g.tab, 1, &it);
    it.pszText = t2;
    TabCtrl_InsertItem(g.tab, 2, &it);
    if (sel < 0 || sel > 2) sel = 0;
    TabCtrl_SetCurSel(g.tab, sel);
    TabCtrl_SetPadding(g.tab, Dp(16), Dp(6));
}

static void Move(HWND h, int x, int y, int w, int hgt) {
    if (h) MoveWindow(h, x, y, w, hgt, TRUE);
}

static void LayoutCode(HWND panel, HWND lblIn, HWND in, HWND lblOut, HWND out, HWND status, HWND b1, HWND b2, HWND b3, HWND b4,
                       HWND c1, HWND c2, HWND c3) {
    RECT rc;
    int W, H, m, gap, btnH, lblH, statusH, y, editH, avail, x, btnW, wide;
    GetClientRect(panel, &rc);
    W = rc.right;
    H = rc.bottom;
    if (W < 40 || H < 40) return;
    m = Dp(14);
    gap = Dp(8);
    btnH = Dp(32);
    lblH = Dp(20);
    statusH = Dp(22);
    btnW = Dp(88);
    wide = Dp(112);
    y = m;
    Move(lblIn, m, y, Dp(200), lblH);
    y += lblH + Dp(4);
    avail = H - y - (gap + btnH + gap + lblH + Dp(4)) - (btnH + gap + statusH + m);
    if (avail < Dp(160)) avail = Dp(160);
    editH = avail / 2;
    Move(in, m, y, W - 2 * m, editH);
    y += editH + gap;
    x = m;
    Move(b1, x, y, btnW, btnH);
    x += btnW + gap;
    Move(b2, x, y, btnW, btnH);
    x += btnW + gap;
    Move(b3, x, y, btnW, btnH);
    x += btnW + gap;
    Move(b4, x, y, btnW, btnH);
    y += btnH + gap;
    Move(lblOut, m, y, Dp(200), lblH);
    y += lblH + Dp(4);
    Move(out, m, y, W - 2 * m, editH);
    y += editH + gap;
    Move(c1, m, y, wide, btnH);
    Move(c2, m + wide + gap, y, Dp(120), btnH);
    if (c3) Move(c3, m + wide + gap + Dp(120) + gap, y, btnW, btnH);
    Move(status, m, H - m - statusH, W - 2 * m, statusH);
}

static void LayoutTime(void) {
    RECT rc;
    int W, H, m, gap, btnH, lblH, rowH, statusH, y, x, x0, inner, labW, copyW, editW;
    GetClientRect(g.panel[1], &rc);
    W = rc.right;
    H = rc.bottom;
    if (W < 40 || H < 40) return;
    m = Dp(14);
    gap = Dp(8);
    btnH = Dp(32);
    lblH = Dp(22);
    rowH = Dp(30);
    statusH = Dp(22);
    y = m;
    Move(g.btnCopyNowMs, W - m - Dp(136), y, Dp(136), btnH);
    Move(g.btnCopyNowSec, W - m - Dp(136) - gap - Dp(128), y, Dp(128), btnH);
    Move(g.timeNow, m, y + Dp(6), W - m - Dp(136) - gap - Dp(128) - gap - m, lblH);
    y += btnH + gap;
    Move(g.timeStatus, m, H - m - statusH, W - 2 * m, statusH);
    Move(g.timeGroup, m, y, W - 2 * m, H - y - statusH - gap - m);
    x0 = m + Dp(16);
    inner = W - 2 * m - Dp(32);
    if (inner < Dp(200)) inner = Dp(200);
    y += Dp(26);
    Move(g.timeLblIn, x0, y, inner, lblH);
    y += lblH + Dp(4);
    Move(g.timeIn, x0, y, inner, rowH);
    y += rowH + gap;
    x = x0;
    Move(g.btnTimeGo, x, y, Dp(88), btnH);
    x += Dp(88) + gap;
    Move(g.btnTimePaste, x, y, Dp(88), btnH);
    x += Dp(88) + gap;
    Move(g.btnTimeClear, x, y, Dp(88), btnH);
    x += Dp(88) + gap;
    Move(g.btnTimeNow, x, y, Dp(148), btnH);
    y += btnH + gap;
    Move(g.lblUnit, x0, y, Dp(84), lblH);
    x = x0 + Dp(84);
    Move(g.timeAuto, x, y, Dp(64), lblH);
    x += Dp(64);
    Move(g.timeSecRadio, x, y, Dp(48), lblH);
    x += Dp(48);
    Move(g.timeMsRadio, x, y, Dp(64), lblH);
    y += lblH + Dp(2);
    Move(g.lblZone, x0, y, Dp(150), lblH);
    x = x0 + Dp(150);
    Move(g.timeLocalMode, x, y, Dp(110), lblH);
    x += Dp(110);
    Move(g.timeUtcMode, x, y, Dp(72), lblH);
    y += lblH + gap;
    Move(g.timeDetected, x0, y, inner, lblH);
    y += lblH + gap;
    labW = Dp(88);
    copyW = Dp(72);
    editW = inner - labW - gap - copyW - gap;
    if (editW < Dp(80)) editW = Dp(80);
#define ROW(label, edit, btn)                          \
    do {                                               \
        Move((label), x0, y + Dp(4), labW, lblH);     \
        Move((edit), x0 + labW + gap, y, editW, rowH); \
        Move((btn), x0 + labW + gap + editW + gap, y, copyW, btnH); \
        y += rowH + gap;                               \
    } while (0)
    ROW(g.lblLocal, g.timeLocal, g.btnCopyLocal);
    ROW(g.lblUtc, g.timeUtc, g.btnCopyUtc);
    ROW(g.lblIso, g.timeIso, g.btnCopyIso);
    ROW(g.lblSec, g.timeUnixSec, g.btnCopySec);
    ROW(g.lblMs, g.timeUnixMs, g.btnCopyMs);
#undef ROW
    Move(g.timeHint, x0, y, inner, Dp(44));
}

static void PageRect(RECT* out, int* pw, int* ph) {
    RECT tr;
    int w;
    int h;
    GetClientRect(g.tab, &tr);
    TabCtrl_AdjustRect(g.tab, FALSE, &tr);
    w = tr.right - tr.left;
    h = tr.bottom - tr.top;
    if (w < 40 || h < 40) {
        GetClientRect(g.tab, &tr);
        tr.left += Dp(3);
        tr.top += Dp(30);
        tr.right -= Dp(3);
        tr.bottom -= Dp(3);
        w = tr.right - tr.left;
        h = tr.bottom - tr.top;
    }
    if (w < 40) w = 40;
    if (h < 40) h = 40;
    *out = tr;
    MapWindowPoints(g.tab, g.main, (POINT*)out, 2);
    *pw = w;
    *ph = h;
}

/* Inactive pages are hidden and parked outside the host. Moving a control
   after a hide (layout does this) was enough, on Windows, to paint that
   control again — the Base64 编码/解码 buttons — on top of the timestamp page.
   A window at (-30000, -30000) cannot draw into the page even if it stays visible. */
static void ApplyPageVisibility(int pw, int ph) {
    int sel = g.page;
    int i;
    if (sel < 0 || sel > 2) sel = 0;
    if (pw < 40) pw = 40;
    if (ph < 40) ph = 40;
    for (i = 0; i < 3; i++) {
        if (!g.panel[i] || i == sel) continue;
        ShowWindow(g.panel[i], SW_HIDE);
        SetWindowPos(g.panel[i], NULL, -30000, -30000, pw, ph,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW | SWP_NOREDRAW);
    }
    if (g.panel[sel]) {
        ShowWindow(g.panel[sel], SW_SHOW);
        SetWindowPos(g.panel[sel], HWND_TOP, 0, 0, pw, ph, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

static void LayoutAll(void) {
    RECT rc;
    RECT page;
    int m;
    int pw;
    int ph;
    int i;
    if (!g.main || !g.tab || !g.host) return;
    GetClientRect(g.main, &rc);
    m = Dp(8);
    if (rc.right < m * 2 + 40 || rc.bottom < m * 2 + 40) return;
    Move(g.tab, m, m, rc.right - 2 * m, rc.bottom - 2 * m);
    PageRect(&page, &pw, &ph);
    SetWindowPos(g.host, HWND_TOP, page.left, page.top, pw, ph, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    for (i = 0; i < 3; i++) {
        if (!g.panel[i]) continue;
        /* Size every page, but keep inactive ones outside the host while
           their controls are moved. Putting them at (0,0) first let Windows
           repaint Base64 buttons over the timestamp page. */
        if (i == g.page) {
            SetWindowPos(g.panel[i], NULL, 0, 0, pw, ph, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_SHOWWINDOW);
        } else {
            SetWindowPos(g.panel[i], NULL, -30000, -30000, pw, ph,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW | SWP_NOREDRAW);
        }
    }
    LayoutCode(g.panel[0], g.jsonLblIn, g.jsonIn, g.jsonLblOut, g.jsonOut, g.jsonStatus, g.btnJsonPretty, g.btnJsonMin,
               g.btnJsonPaste, g.btnJsonClear, g.btnJsonCopy, g.btnJsonSwap, g.btnJsonFold);
    LayoutTime();
    LayoutCode(g.panel[2], g.b64LblIn, g.b64In, g.b64LblOut, g.b64Out, g.b64Status, g.btnB64Enc, g.btnB64Dec, g.btnB64Paste,
               g.btnB64Clear, g.btnB64Copy, g.btnB64Swap, NULL);
    ApplyPageVisibility(pw, ph);
    RedrawWindow(g.host, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

static void ShowTab(int sel) {
    HWND focus = NULL;
    if (sel < 0) sel = 0;
    sel %= 3;
    g.page = sel;
    TabCtrl_SetCurSel(g.tab, sel);
    /* Move focus off the page that is about to be hidden. Hiding the
       focused control's parent makes Windows show that page again. */
    SetFocus(g.main);
    if (g.host) {
        RECT rc;
        GetClientRect(g.host, &rc);
        ApplyPageVisibility(rc.right, rc.bottom);
        RedrawWindow(g.host, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
    if (sel == 0) focus = g.jsonIn;
    else if (sel == 1) focus = g.timeIn;
    else focus = g.b64In;
    if (focus) SetFocus(focus);
}

static LRESULT CALLBACK PanelProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    wchar_t cls[32];
    int kind;
    HDC hdc;
    HWND ctrl;
    switch (msg) {
    case WM_ERASEBKGND: {
        RECT r;
        GetClientRect(hwnd, &r);
        FillRect((HDC)wp, &r, g.brPanel);
        return 1;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED) HandleCommand(LOWORD(wp));
        return 0;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        hdc = (HDC)wp;
        ctrl = (HWND)lp;
        GetClassNameW(ctrl, cls, 32);
        if (wcscmp(cls, L"Edit") == 0) {
            SetBkColor(hdc, RGB(255, 255, 255));
            SetTextColor(hdc, RGB(28, 32, 36));
            return (LRESULT)g.brEdit;
        }
        kind = (int)(INT_PTR)GetPropW(ctrl, L"kind");
        SetBkMode(hdc, TRANSPARENT);
        if (kind == 2) SetTextColor(hdc, RGB(15, 122, 72));
        else if (kind == 3) SetTextColor(hdc, RGB(176, 38, 38));
        else SetTextColor(hdc, RGB(45, 55, 62));
        return (LRESULT)g.brPanel;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int DpiOf(HWND hwnd) {
    typedef UINT(WINAPI * Fn)(HWND);
    HMODULE user = GetModuleHandleW(L"user32.dll");
    Fn fn = user ? (Fn)(void*)GetProcAddress(user, "GetDpiForWindow") : NULL;
    if (fn && hwnd) {
        UINT d = fn(hwnd);
        if (d) return (int)d;
    }
    return g.dpi > 0 ? g.dpi : 96;
}

/* Windows 10/11 taskbar slot is 24px at 96 DPI, not SM_CXICON (32).
   Handing it a 32px bitmap makes the shell scale 32→24, which is the blur. */
static int IconPx(int base, UINT dpi) {
    int px;
    if (dpi < 96) dpi = 96;
    px = MulDiv(base, (int)dpi, 96);
    if (px < 1) px = 1;
    if (px > 256) px = 256;
    return px;
}

static HICON IconCached(int px) {
    int i;
    HICON created;
    if (px < 1) px = 1;
    if (px > 256) px = 256;
    for (i = 0; i < g.icon_n; i++) {
        if (g.icon_px[i] == px && g.icons[i]) return g.icons[i];
    }
    created = icon_make(px);
    if (!created) return NULL;
    if (g.icon_n >= (int)(sizeof g.icons / sizeof g.icons[0])) {
        for (i = 0; i < g.icon_n; i++) {
            if (g.icons[i] && g.icons[i] != g.icon_small && g.icons[i] != g.icon_big) {
                DestroyIcon(g.icons[i]);
                g.icons[i] = created;
                g.icon_px[i] = px;
                return created;
            }
        }
        return created;
    }
    g.icons[g.icon_n] = created;
    g.icon_px[g.icon_n] = px;
    g.icon_n++;
    return created;
}

static void ApplyWindowIcons(HWND hwnd) {
    UINT dpi = (UINT)DpiOf(hwnd);
    HICON sm = IconCached(IconPx(16, dpi));
    HICON lg = IconCached(IconPx(24, dpi));
    if (sm) {
        g.icon_small = sm;
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)sm);
        SetClassLongPtrW(hwnd, GCLP_HICONSM, (LONG_PTR)sm);
    }
    if (lg) {
        g.icon_big = lg;
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)lg);
        SetClassLongPtrW(hwnd, GCLP_HICON, (LONG_PTR)lg);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        wchar_t cap[32];
        g.main = hwnd;
        g.dpi = DpiOf(hwnd);
        RebuildFonts();
        g.tab = CreateWindowExW(WS_EX_CONTROLPARENT, WC_TABCONTROLW, L"",
                                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_TABSTOP, 0, 0, 10, 10, hwnd,
                                (HMENU)(INT_PTR)ID_TAB, g.hinst, NULL);
        /* One opaque host covers the tab page. The three tools live inside it,
           so a Base64 button cannot sit beside the timestamp page as a sibling
           of the main window and paint over it. */
        g.host = CreateWindowExW(WS_EX_CONTROLPARENT, L"XgjPanel", L"",
                                 WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, hwnd, NULL, g.hinst,
                                 NULL);
        g.panel[0] = CreateWindowExW(WS_EX_CONTROLPARENT, L"XgjPanel", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                     0, 0, 10, 10, g.host, NULL, g.hinst, NULL);
        g.panel[1] = CreateWindowExW(WS_EX_CONTROLPARENT, L"XgjPanel", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10,
                                     10, g.host, NULL, g.hinst, NULL);
        g.panel[2] = CreateWindowExW(WS_EX_CONTROLPARENT, L"XgjPanel", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10,
                                     10, g.host, NULL, g.hinst, NULL);
        g.fold = json_fold_new();
        g.page = 0;

        g.jsonLblIn = Lbl(g.panel[0], "输入", 0);
        g.jsonIn = EditBox(g.panel[0], ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_HSCROLL, 8 * 1024 * 1024);
        g.btnJsonPretty = Btn(g.panel[0], ID_JSON_PRETTY, "格式化");
        g.btnJsonMin = Btn(g.panel[0], ID_JSON_MIN, "压缩");
        g.btnJsonPaste = Btn(g.panel[0], ID_JSON_PASTE, "粘贴");
        g.btnJsonClear = Btn(g.panel[0], ID_JSON_CLEAR, "清空");
        g.jsonLblOut = Lbl(g.panel[0], "结果", 0);
        g.jsonOut = EditBox(g.panel[0], ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL | WS_HSCROLL, 16 * 1024 * 1024);
        g.btnJsonCopy = Btn(g.panel[0], ID_JSON_COPY, "复制结果");
        g.btnJsonSwap = Btn(g.panel[0], ID_JSON_SWAP, "放回输入");
        g.btnJsonFold = Btn(g.panel[0], ID_JSON_FOLD, "折叠");
        g.jsonStatus = Lbl(g.panel[0], "", SS_ENDELLIPSIS);
        SetWindowSubclass(g.jsonOut, JsonOutProc, 1, 0);
        Cue(g.jsonIn, "在此粘贴 JSON，例如 {\"name\":\"小工具\",\"n\":1}");

        to_wide("时间戳与日期", cap, 32);
        g.timeNow = Lbl(g.panel[1], "", SS_ENDELLIPSIS);
        g.btnCopyNowSec = Btn(g.panel[1], ID_TIME_COPY_NOW_SEC, "复制当前秒");
        g.btnCopyNowMs = Btn(g.panel[1], ID_TIME_COPY_NOW_MS, "复制当前毫秒");
        g.timeGroup = CreateWindowExW(0, L"BUTTON", cap, WS_CHILD | WS_VISIBLE | BS_GROUPBOX | WS_CLIPSIBLINGS, 0, 0, 10, 10,
                                      g.panel[1], NULL, g.hinst, NULL);
        g.timeAuto = Radio(g.panel[1], "自动", 1);
        g.timeSecRadio = Radio(g.panel[1], "秒", 0);
        g.timeMsRadio = Radio(g.panel[1], "毫秒", 0);
        g.timeLocalMode = Radio(g.panel[1], "按本地时间", 1);
        g.timeUtcMode = Radio(g.panel[1], "按 UTC", 0);
        g.timeLblIn = Lbl(g.panel[1], "输入", 0);
        g.timeIn = EditBox(g.panel[1], 0, 4000);
        g.btnTimeGo = Btn(g.panel[1], ID_TIME_GO, "转换");
        g.btnTimePaste = Btn(g.panel[1], ID_TIME_PASTE, "粘贴");
        g.btnTimeClear = Btn(g.panel[1], ID_TIME_CLEAR, "清空");
        g.btnTimeNow = Btn(g.panel[1], ID_TIME_NOW, "使用当前时间");
        g.lblUnit = Lbl(g.panel[1], "数字单位", 0);
        g.lblZone = Lbl(g.panel[1], "不带时区的日期", 0);
        g.timeDetected = Lbl(g.panel[1], "", SS_ENDELLIPSIS);
        g.lblLocal = Lbl(g.panel[1], "本地时间", 0);
        g.lblUtc = Lbl(g.panel[1], "UTC", 0);
        g.lblIso = Lbl(g.panel[1], "ISO 8601", 0);
        g.lblSec = Lbl(g.panel[1], "Unix 秒", 0);
        g.lblMs = Lbl(g.panel[1], "Unix 毫秒", 0);
        g.timeLocal = EditBox(g.panel[1], ES_READONLY, 200);
        g.timeUtc = EditBox(g.panel[1], ES_READONLY, 200);
        g.timeIso = EditBox(g.panel[1], ES_READONLY, 200);
        g.timeUnixSec = EditBox(g.panel[1], ES_READONLY, 64);
        g.timeUnixMs = EditBox(g.panel[1], ES_READONLY, 64);
        g.btnCopyLocal = Btn(g.panel[1], ID_TIME_COPY_LOCAL, "复制");
        g.btnCopyUtc = Btn(g.panel[1], ID_TIME_COPY_UTC, "复制");
        g.btnCopyIso = Btn(g.panel[1], ID_TIME_COPY_ISO, "复制");
        g.btnCopySec = Btn(g.panel[1], ID_TIME_COPY_SEC, "复制");
        g.btnCopyMs = Btn(g.panel[1], ID_TIME_COPY_MS, "复制");
        g.timeHint = Lbl(g.panel[1],
                         "示例：1700000000、1700000000000、2024-01-02 15:04:05、2024-01-02T07:04:05Z、2024年1月2日 15:04:05。12 位及以上的数字按毫秒。末尾可加 ms 或 秒。",
                         0);
        g.timeStatus = Lbl(g.panel[1], "", SS_ENDELLIPSIS);
        Cue(g.timeIn, "时间戳或日期，例如 1700000000 或 2024-01-02 15:04:05");
        SendMessageW(g.timeAuto, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(g.timeLocalMode, BM_SETCHECK, BST_CHECKED, 0);

        g.b64LblIn = Lbl(g.panel[2], "输入", 0);
        g.b64In = EditBox(g.panel[2], ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_HSCROLL, 8 * 1024 * 1024);
        g.btnB64Enc = Btn(g.panel[2], ID_B64_ENC, "编码");
        g.btnB64Dec = Btn(g.panel[2], ID_B64_DEC, "解码");
        g.btnB64Paste = Btn(g.panel[2], ID_B64_PASTE, "粘贴");
        g.btnB64Clear = Btn(g.panel[2], ID_B64_CLEAR, "清空");
        g.b64LblOut = Lbl(g.panel[2], "结果", 0);
        g.b64Out = EditBox(g.panel[2], ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL | WS_HSCROLL, 16 * 1024 * 1024);
        g.btnB64Copy = Btn(g.panel[2], ID_B64_COPY, "复制结果");
        g.btnB64Swap = Btn(g.panel[2], ID_B64_SWAP, "放回输入");
        g.b64Status = Lbl(g.panel[2], "", SS_ENDELLIPSIS);
        Cue(g.b64In, "在此粘贴文本或 Base64");
        /* Keep every control inside its own page. A button parented to the
           main window would float over whichever tab is selected. */
        SetParent(g.jsonLblIn, g.panel[0]);
        SetParent(g.jsonIn, g.panel[0]);
        SetParent(g.jsonLblOut, g.panel[0]);
        SetParent(g.jsonOut, g.panel[0]);
        SetParent(g.jsonStatus, g.panel[0]);
        SetParent(g.btnJsonPretty, g.panel[0]);
        SetParent(g.btnJsonMin, g.panel[0]);
        SetParent(g.btnJsonPaste, g.panel[0]);
        SetParent(g.btnJsonClear, g.panel[0]);
        SetParent(g.btnJsonCopy, g.panel[0]);
        SetParent(g.btnJsonSwap, g.panel[0]);
        SetParent(g.btnJsonFold, g.panel[0]);
        SetParent(g.timeNow, g.panel[1]);
        SetParent(g.btnCopyNowSec, g.panel[1]);
        SetParent(g.btnCopyNowMs, g.panel[1]);
        SetParent(g.timeGroup, g.panel[1]);
        SetParent(g.timeAuto, g.panel[1]);
        SetParent(g.timeSecRadio, g.panel[1]);
        SetParent(g.timeMsRadio, g.panel[1]);
        SetParent(g.timeLocalMode, g.panel[1]);
        SetParent(g.timeUtcMode, g.panel[1]);
        SetParent(g.timeLblIn, g.panel[1]);
        SetParent(g.timeIn, g.panel[1]);
        SetParent(g.btnTimeGo, g.panel[1]);
        SetParent(g.btnTimePaste, g.panel[1]);
        SetParent(g.btnTimeClear, g.panel[1]);
        SetParent(g.btnTimeNow, g.panel[1]);
        SetParent(g.lblUnit, g.panel[1]);
        SetParent(g.lblZone, g.panel[1]);
        SetParent(g.timeDetected, g.panel[1]);
        SetParent(g.lblLocal, g.panel[1]);
        SetParent(g.lblUtc, g.panel[1]);
        SetParent(g.lblIso, g.panel[1]);
        SetParent(g.lblSec, g.panel[1]);
        SetParent(g.lblMs, g.panel[1]);
        SetParent(g.timeLocal, g.panel[1]);
        SetParent(g.timeUtc, g.panel[1]);
        SetParent(g.timeIso, g.panel[1]);
        SetParent(g.timeUnixSec, g.panel[1]);
        SetParent(g.timeUnixMs, g.panel[1]);
        SetParent(g.btnCopyLocal, g.panel[1]);
        SetParent(g.btnCopyUtc, g.panel[1]);
        SetParent(g.btnCopyIso, g.panel[1]);
        SetParent(g.btnCopySec, g.panel[1]);
        SetParent(g.btnCopyMs, g.panel[1]);
        SetParent(g.timeHint, g.panel[1]);
        SetParent(g.timeStatus, g.panel[1]);
        SetParent(g.b64LblIn, g.panel[2]);
        SetParent(g.b64In, g.panel[2]);
        SetParent(g.b64LblOut, g.panel[2]);
        SetParent(g.b64Out, g.panel[2]);
        SetParent(g.b64Status, g.panel[2]);
        SetParent(g.btnB64Enc, g.panel[2]);
        SetParent(g.btnB64Dec, g.panel[2]);
        SetParent(g.btnB64Paste, g.panel[2]);
        SetParent(g.btnB64Clear, g.panel[2]);
        SetParent(g.btnB64Copy, g.panel[2]);
        SetParent(g.btnB64Swap, g.panel[2]);
        SetWindowPos(g.timeGroup, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

        ApplyFonts();
        FillTabs();
        ApplyWindowIcons(hwnd);
        SetStatusUtf8(g.jsonStatus, 0, kJsonHint);
        SetStatusUtf8(g.b64Status, 0, kB64Hint);
        SetStatusUtf8(g.timeStatus, 0, kTimeHint);
        RefreshClock();
        LayoutAll();
        SetTimer(hwnd, 1, 1000, NULL);
        return 0;
    }
    case WM_SIZE:
        LayoutAll();
        return 0;
    case WM_DPICHANGED: {
        RECT* r = (RECT*)lp;
        g.dpi = LOWORD(wp);
        if (g.dpi <= 0) g.dpi = 96;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        RebuildFonts();
        FillTabs();
        LayoutAll();
        ApplyWindowIcons(hwnd);
        return 0;
    }
    case WM_GETICON: {
        UINT dpi = (UINT)lp;
        int base;
        HICON h;
        if (dpi < 96 || dpi > 480) dpi = (UINT)DpiOf(hwnd);
        base = (wp == ICON_SMALL || wp == ICON_SMALL2) ? 16 : 24;
        h = IconCached(IconPx(base, dpi));
        if (h) return (LRESULT)h;
        break;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mi = (MINMAXINFO*)lp;
        mi->ptMinTrackSize.x = Dp(820);
        mi->ptMinTrackSize.y = Dp(680);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) RefreshClock();
        return 0;
    case WM_NOTIFY: {
        NMHDR* nm = (NMHDR*)lp;
        if (nm->idFrom == ID_TAB && nm->code == TCN_SELCHANGE) ShowTab(TabCtrl_GetCurSel(g.tab));
        return 0;
    }
    case WM_RUN:
        RunPrimary((int)wp);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        if (g.jsonOut) RemoveWindowSubclass(g.jsonOut, JsonOutProc, 1);
        json_fold_free(g.fold);
        g.fold = NULL;
        if (g.fontUi) DeleteObject(g.fontUi);
        if (g.fontCode) DeleteObject(g.fontCode);
        g.fontUi = NULL;
        g.fontCode = NULL;
        {
            int i;
            for (i = 0; i < g.icon_n; i++) {
                if (g.icons[i]) DestroyIcon(g.icons[i]);
                g.icons[i] = NULL;
            }
            g.icon_n = 0;
            g.icon_small = NULL;
            g.icon_big = NULL;
        }
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE prev, PWSTR cmd, int show) {
    typedef BOOL(WINAPI * SetCtxFn)(void*);
    typedef UINT(WINAPI * DpiSysFn)(void);
    WNDCLASSEXW wc;
    WNDCLASSEXW wp;
    INITCOMMONCONTROLSEX icc;
    HMODULE user32;
    RECT work;
    RECT frame;
    int width, height, x, y;
    MSG msg;
    wchar_t title[32];
    (void)prev;
    (void)cmd;

    user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        SetCtxFn set_ctx = (SetCtxFn)(void*)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (set_ctx) set_ctx((void*)(INT_PTR)-4); /* PER_MONITOR_AWARE_V2 */
    }

    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_TAB_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    memset(&g, 0, sizeof g);
    g.hinst = hinst;
    g.dpi = 96;
    if (user32) {
        DpiSysFn dpi_sys = (DpiSysFn)(void*)GetProcAddress(user32, "GetDpiForSystem");
        if (dpi_sys) {
            UINT d = dpi_sys();
            if (d) g.dpi = (int)d;
        }
    }

    g.brBg = CreateSolidBrush(RGB(243, 244, 246));
    g.brPanel = CreateSolidBrush(RGB(255, 255, 255));
    g.brEdit = CreateSolidBrush(RGB(255, 255, 255));

    /* Class icons are the vector mark at this monitor's caption and taskbar sizes.
       WM_GETICON replaces them if a shell asks at another DPI. */
    g.icon_small = IconCached(IconPx(16, (UINT)g.dpi));
    g.icon_big = IconCached(IconPx(24, (UINT)g.dpi));

    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = g.brBg;
    wc.lpszClassName = L"XgjMain";
    wc.hIcon = g.icon_big;
    wc.hIconSm = g.icon_small;
    if (!RegisterClassExW(&wc)) return 1;

    memset(&wp, 0, sizeof wp);
    wp.cbSize = sizeof wp;
    wp.lpfnWndProc = PanelProc;
    wp.hInstance = hinst;
    wp.hCursor = LoadCursor(NULL, IDC_ARROW);
    wp.hbrBackground = g.brPanel;
    wp.lpszClassName = L"XgjPanel";
    if (!RegisterClassExW(&wp)) return 1;

    width = Dp(980);
    height = Dp(720);
    frame.left = 0;
    frame.top = 0;
    frame.right = width;
    frame.bottom = height;
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    width = frame.right - frame.left;
    height = frame.bottom - frame.top;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    x = work.left + ((work.right - work.left) - width) / 2;
    y = work.top + ((work.bottom - work.top) - height) / 2;
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;

    to_wide("Mytools", title, 32);
    g.main = CreateWindowExW(0, L"XgjMain", title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, width, height, NULL, NULL, hinst,
                             NULL);
    if (!g.main) return 1;
    ShowWindow(g.main, show);
    UpdateWindow(g.main);
    SetFocus(g.jsonIn);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (msg.wParam == VK_TAB) {
                int sel = TabCtrl_GetCurSel(g.tab);
                if (sel < 0) sel = 0;
                ShowTab(sel + ((GetKeyState(VK_SHIFT) & 0x8000) ? 2 : 1));
                continue;
            }
            if (msg.wParam == '1' || msg.wParam == '2' || msg.wParam == '3') {
                ShowTab((int)msg.wParam - '1');
                continue;
            }
            if (msg.wParam == 'A' && !(GetKeyState(VK_SHIFT) & 0x8000)) {
                HWND focus = GetFocus();
                if (focus) SendMessageW(focus, EM_SETSEL, 0, -1);
                continue;
            }
            if (msg.wParam == VK_RETURN) {
                RunPrimary((GetKeyState(VK_SHIFT) & 0x8000) ? 1 : 0);
                continue;
            }
        }
        if (IsDialogMessageW(g.main, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
