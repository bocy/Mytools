#ifndef XGJ_BASE64_UTIL_H
#define XGJ_BASE64_UTIL_H

typedef struct B64Result {
    int ok;
    char* text; /* malloc'd when ok; caller frees */
    char error[192];
} B64Result;

/* UTF-8 text → standard Base64 with padding. */
B64Result b64_encode_utf8(const char* text);
/* Standard or URL-safe Base64 → UTF-8 text. Whitespace is ignored.
   Padding may be omitted. */
B64Result b64_decode_utf8(const char* text);
void b64_result_free(B64Result* result);

#endif
