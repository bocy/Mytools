#ifndef XGJ_TIME_CONVERT_H
#define XGJ_TIME_CONVERT_H

typedef enum TimeUnitMode {
    TIME_UNIT_AUTO = 0,
    TIME_UNIT_SEC = 1,
    TIME_UNIT_MS = 2
} TimeUnitMode;

typedef enum TimeZoneMode {
    TIME_ZONE_LOCAL = 0,
    TIME_ZONE_UTC = 1
} TimeZoneMode;

typedef struct TimeResult {
    int ok;
    char error[256];
    char detected[128];
    char local_s[48];
    char utc_s[48];
    char iso_s[56];
    char unix_sec[48];
    char unix_ms[48];
} TimeResult;

/* Convert a timestamp or a date string. Numbers with 12 or more integer
   digits are treated as milliseconds in AUTO mode. A trailing ms / s / 秒
   / 毫秒 overrides the unit. Dates without a timezone use `zone`. */
TimeResult time_convert(const char* input, TimeUnitMode unit, TimeZoneMode zone);

/* Current time. local_dt / utc_dt are "YYYY-MM-DD HH:MM:SS" (no fraction).
   unix_sec and unix_ms are the exact current values. Returns 0 on failure. */
int time_now_snapshot(char* local_dt, int nlocal, char* utc_dt, int nutc,
                      char* unix_sec, int nsec, char* unix_ms, int nms);

#endif
