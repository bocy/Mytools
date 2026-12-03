#ifndef XGJ_JSON_FOLD_H
#define XGJ_JSON_FOLD_H

/* Fold model for pretty-printed JSON from json_format.
   A container that spans more than one line can be collapsed.
   Collapsed arrays render as "数组 (N)"; objects as "对象 (N)". */

typedef struct JsonFold JsonFold;

JsonFold* json_fold_new(void);
void json_fold_free(JsonFold* fold);

/* Replace the document. All containers start expanded. Returns 0 on OOM. */
int json_fold_set(JsonFold* fold, const char* pretty);

const char* json_fold_full(const JsonFold* fold);
const char* json_fold_display(const JsonFold* fold);
int json_fold_display_lines(const JsonFold* fold);

/* Toggle the container on this display line, or the innermost container
   that contains it. Returns 1 if a container changed. kind: 0 object, 1 array. */
int json_fold_toggle(JsonFold* fold, int disp_line, int* kind, int* count, int* collapsed);

#endif
