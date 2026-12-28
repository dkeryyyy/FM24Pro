#ifndef FMPRO_FM24_PROGRESSION_TRACE_H
#define FMPRO_FM24_PROGRESSION_TRACE_H

#include "fm24_progression.h"

#include <inttypes.h>
#include <locale.h>
#include <stdio.h>
#include <time.h>
#include <xlocale.h>

typedef enum {
    FM24_PROGRESSION_OFF,
    FM24_PROGRESSION_HYBRID,
    FM24_PROGRESSION_O1,
} Fm24ProgressionMode;

typedef enum {
    FM24_PROGRESSION_BASELINE,
    FM24_PROGRESSION_HUMAN,
    FM24_PROGRESSION_AI_CACHE,
    FM24_PROGRESSION_AI_O1,
} Fm24ProgressionSource;

enum { FM24_PROGRESSION_TRACE_ROWS = 4096, FM24_PROGRESSION_TRACE_TEAMS = 128 };

typedef struct {
    uint32_t uid, team;
    bool human;
    Fm24ProgressionSource source;
    Fm24ProgressionPlan plan;
    int ca_before, ca_after;
    int8_t before[FM24_PROGRESSION_ATTRIBUTE_COUNT], after[FM24_PROGRESSION_ATTRIBUTE_COUNT];
} Fm24ProgressionTracePlayer;

typedef struct {
    uint32_t date;
    uint64_t id, started, thread;
    size_t players, human, ai_cached, ai_o1, ai_sampled, count, dropped;
    Fm24ProgressionTracePlayer *records;
} Fm24ProgressionTraceBatch;

typedef struct {
    FILE *file;
    locale_t locale;
    uint32_t teams[FM24_PROGRESSION_TRACE_TEAMS];
    size_t team_count, ai_limit;
} Fm24ProgressionTrace;

static inline const char *fm24_progression_mode_name(Fm24ProgressionMode mode) {
    switch (mode) {
    case FM24_PROGRESSION_OFF: return "off";
    case FM24_PROGRESSION_O1: return "o1";
    default: return "hybrid";
    }
}

static inline const char *fm24_progression_source_name(Fm24ProgressionSource source) {
    switch (source) {
    case FM24_PROGRESSION_HUMAN: return "human_snapshot";
    case FM24_PROGRESSION_AI_CACHE: return "ai_cached";
    case FM24_PROGRESSION_AI_O1: return "ai_o1_map";
    default: return "baseline";
    }
}

static inline const char *fm24_progression_target_name(Fm24ProgressionTarget target) {
    switch (target) {
    case FM24_PROGRESSION_FOCUS: return "focus";
    case FM24_PROGRESSION_IP: return "ip";
    case FM24_PROGRESSION_OOP: return "oop";
    default: return "none";
    }
}

static inline uint64_t fm24_progression_now(void) {
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
}

static inline bool fm24_progression_leap(unsigned year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static inline uint32_t fm24_progression_day(uint32_t date) {
    const unsigned year = date >> 16;
    const unsigned day = date & 0x1ff;
    if (!year || !day || day > 365u + fm24_progression_leap(year)) {
        return 0;
    }
    const unsigned preceding = year - 1;
    return preceding * 365 + preceding / 4 - preceding / 100 + preceding / 400 + day;
}

static inline void fm24_progression_trace_date(FILE *file, uint32_t native_date) {
    const unsigned year = native_date >> 16;
    unsigned day = native_date & 0x1ff;
    if (!fm24_progression_day(native_date)) {
        fputs("null", file);
        return;
    }
    const unsigned days[] = {31, 28u + fm24_progression_leap(year), 31, 30, 31, 30,
                              31, 31, 30, 31, 30, 31};
    unsigned month = 0;
    while (day > days[month]) {
        day -= days[month++];
    }
    fprintf(file, "\"%04u-%02u-%02u\"", year, month + 1, day);
}

static inline bool fm24_progression_trace_uint(const char *value, const char **end,
                                                unsigned long *number) {
    char *parsed;
    errno = 0;
    *number = strtoul(value, &parsed, 10);
    *end = parsed;
    return *value >= '0' && *value <= '9' && errno != ERANGE && parsed != value;
}

static inline void fm24_progression_trace_open(Fm24ProgressionTrace *trace, const char *path) {
    trace->locale = newlocale(LC_NUMERIC_MASK, "C", NULL);
    if (!trace->locale) {
        fputs("[FMPro] FM24 progression: cannot initialize JSON number locale\n", stderr);
        return;
    }
    trace->file = fopen(path, "a");
    if (!trace->file) {
        fprintf(stderr, "[FMPro] FM24 progression: cannot open trace %s: %s\n", path, strerror(errno));
        freelocale(trace->locale);
        trace->locale = NULL;
        return;
    }
    setvbuf(trace->file, NULL, _IOFBF, 256 * 1024);
    trace->ai_limit = 40;
    const char *limit = getenv("FMPRO_PROGRESSION_TRACE_AI_LIMIT");
    const char *end;
    unsigned long number;
    if (limit && fm24_progression_trace_uint(limit, &end, &number) && !*end) {
        trace->ai_limit = number > FM24_PROGRESSION_TRACE_ROWS ? FM24_PROGRESSION_TRACE_ROWS : number;
    }
    const char *team = getenv("FMPRO_PROGRESSION_TRACE_TEAMS");
    while (team && *team && trace->team_count < FM24_PROGRESSION_TRACE_TEAMS) {
        if (!fm24_progression_trace_uint(team, &end, &number) ||
            number > UINT32_MAX || (*end && (*end != ',' || !end[1]))) {
            fputs("[FMPro] FM24 progression: expected comma-separated numeric trace team IDs\n", stderr);
            trace->team_count = 0;
            break;
        }
        trace->teams[trace->team_count++] = (uint32_t)number;
        team = *end ? end + 1 : NULL;
    }
    if (team && *team && trace->team_count == FM24_PROGRESSION_TRACE_TEAMS) {
        fputs("[FMPro] FM24 progression: trace team filter is limited to 128 IDs\n", stderr);
    }
}

static inline Fm24ProgressionTracePlayer *fm24_progression_trace_player(
        const Fm24ProgressionTrace *trace, Fm24ProgressionTraceBatch *batch,
        bool human, uint32_t team, Fm24ProgressionSource source) {
    ++batch->players;
    batch->human += human;
    batch->ai_cached += source == FM24_PROGRESSION_AI_CACHE;
    batch->ai_o1 += source == FM24_PROGRESSION_AI_O1;
    if (!human) {
        if (trace->team_count) {
            size_t i = 0;
            while (i < trace->team_count && trace->teams[i] != team) {
                ++i;
            }
            if (i == trace->team_count) {
                return NULL;
            }
        } else if (batch->ai_sampled >= trace->ai_limit) {
            return NULL;
        }
        ++batch->ai_sampled;
    }
    if (!batch->records || batch->count == FM24_PROGRESSION_TRACE_ROWS) {
        ++batch->dropped;
        return NULL;
    }
    return &batch->records[batch->count++];
}

static inline int fm24_progression_display_attribute(int raw) {
    const int value = (raw + 2) / 5;
    return value < 1 ? 1 : value > 20 ? 20 : value;
}

static inline void fm24_progression_trace_write_player(const Fm24ProgressionTrace *trace,
        const Fm24ProgressionTraceBatch *batch, const Fm24ProgressionTracePlayer *row) {
    FILE *file = trace->file;
    fputs("{\"event\":\"player\",\"game_date\":", file);
    fm24_progression_trace_date(file, batch->date);
    const Fm24ProgressionPlan *plan = &row->plan;
    fprintf_l(file, trace->locale, ",\"batch_id\":%" PRIu64 ",\"person_uid\":%" PRIu32 ",\"team_id\":%" PRIu32
            ",\"is_human\":%s,\"source\":\"%s\",\"ip_role_id\":%" PRIu64
            ",\"oop_role_id\":%" PRIu64 ",\"focus_id\":%d,\"union_n\":%u,\"focus_scale\":%.17g"
            ",\"focus_hits\":%u,\"ip_hits\":%u,\"oop_hits\":%u,\"before_ca\":%d,\"after_ca\":%d"
            ",\"changed_attributes\":[",
            batch->id, row->uid, row->team, row->human ? "true" : "false",
            fm24_progression_source_name(row->source), plan->ip_role_id, plan->oop_role_id,
            plan->focus_id, plan->union_n, plan->focus_scale,
            (unsigned)__builtin_popcountll(plan->focus_mask),
            (unsigned)__builtin_popcountll(plan->ip_mask & ~plan->focus_mask),
            (unsigned)__builtin_popcountll(plan->oop_mask & ~(plan->ip_mask | plan->focus_mask)),
            row->ca_before, row->ca_after);
    bool comma = false;
    for (unsigned i = 0; i < sizeof row->before; ++i) {
        if (row->before[i] == row->after[i]) {
            continue;
        }
        const unsigned attribute = i + FM27_TRAINING_INTERNAL_FIRST_ATTRIBUTE;
        fprintf(file, "%s{\"attribute\":%u,\"before_raw\":%d,\"before_display\":%d,"
                "\"after_raw\":%d,\"after_display\":%d,\"target_kind\":\"%s\"}",
                comma ? "," : "", attribute, row->before[i],
                fm24_progression_display_attribute(row->before[i]), row->after[i],
                fm24_progression_display_attribute(row->after[i]),
                fm24_progression_target_name(fm24_progression_target(plan, attribute)));
        comma = true;
    }
    fputs("]}\n", file);
}

static inline void fm24_progression_trace_write_batch(const Fm24ProgressionTrace *trace,
        const Fm24ProgressionTraceBatch *batch, Fm24ProgressionMode mode, uint64_t ended) {
    FILE *file = trace->file;
    flockfile(file);
    fputs("{\"event\":\"batch\",\"game_date\":", file);
    fm24_progression_trace_date(file, batch->date);
    fprintf(file, ",\"batch_id\":%" PRIu64 ",\"mode\":\"%s\",\"players_total\":%zu,"
            "\"human_count\":%zu,\"ai_cached_count\":%zu,\"ai_o1_count\":%zu,"
            "\"batch_us\":%" PRIu64 ",\"thread_id\":%" PRIu64 ",\"players_dropped\":%zu}\n",
            batch->id, fm24_progression_mode_name(mode), batch->players, batch->human,
            batch->ai_cached, batch->ai_o1, (ended - batch->started) / 1000, batch->thread,
            batch->dropped);
    for (size_t i = 0; i < batch->count; ++i) {
        fm24_progression_trace_write_player(trace, batch, &batch->records[i]);
    }
    fflush(file);
    funlockfile(file);
}

static inline void fm24_progression_trace_write_ai(const Fm24ProgressionTrace *trace,
        Fm24ProgressionMode mode, uint32_t date, size_t clubs, size_t players, uint64_t elapsed) {
    FILE *file = trace->file;
    flockfile(file);
    fputs("{\"event\":\"ai_assign\",\"game_date\":", file);
    fm24_progression_trace_date(file, date);
    fprintf(file, ",\"mode\":\"%s\",\"clubs_updated\":%zu,\"players_cached\":%zu,"
            "\"elapsed_us\":%" PRIu64 "}\n", fm24_progression_mode_name(mode),
            clubs, players, elapsed / 1000);
    fflush(file);
    funlockfile(file);
}

#endif
