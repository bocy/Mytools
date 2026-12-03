#ifndef XGJ_JSON_FORMAT_H
#define XGJ_JSON_FORMAT_H

typedef struct JsonResult {
    int ok;
    char* text; /* malloc'd when ok; caller frees */
    char error[256];
    int err_line; /* 1-based; 0 when the error has no source position */
    int err_col;
} JsonResult;

/* pretty != 0: 2-space indent. pretty == 0: compact.
   Numbers, strings and escapes are copied unchanged. */
JsonResult json_format(const char* input, int pretty);
void json_result_free(JsonResult* result);

#endif
