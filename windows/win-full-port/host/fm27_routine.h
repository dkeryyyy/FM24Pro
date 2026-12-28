#pragma once
#include <stdint.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#pragma once

typedef struct {
    uint8_t n, v[26];
} RoutineRow;
typedef struct {
    uint8_t frequency, strategy, swing, flags;
    RoutineRow priority, groups[8], backups[8];
} RoutineState;
static unsigned routine_mask(const RoutineRow *row) {
    unsigned mask = 0;
    for (unsigned i = 0; i < row->n; i++) {
        if (row->v[i] >= 8)
            return 0;
        mask |= 1u << row->v[i];
    }
    return mask;
}
static int routine_valid(const RoutineState *s, const RoutineState *base, unsigned type) {
     
    static const uint16_t allowed[] = {0x0fda, 0xf024, 0x105a, 0x8020, 0x0bf0, 0xc40c, 0xf400, 0x0bf0};
    unsigned mask = routine_mask(&s->priority), total = 0, expected = 0;
    if (s->priority.n != base->priority.n || mask != routine_mask(&base->priority) ||
        __builtin_popcount(mask) != s->priority.n || s->frequency > 2)
        return 0;
    if (s->swing != base->swing && (base->swing == 255 || s->swing > 1))
        return 0;
    if (s->strategy != base->strategy &&
        (base->strategy == 255 || (s->strategy > 2 && !(type == 5 && s->strategy == 3) &&
                                   !(type == 7 && (s->strategy == 5 || s->strategy == 6)) &&
                                   !(type == 8 && (s->strategy == 3 || s->strategy == 5)))))
        return 0;
    for (unsigned g = 0; g < 8; g++) {
        total += s->groups[g].n;
        expected += base->groups[g].n;
        if (s->groups[g].n && !(mask & (1u << g)))
            return 0;
        if (s->backups[g].n != s->groups[g].n)
            return 0;
        for (unsigned i = 0; i < s->groups[g].n; i++) {
            unsigned task = s->groups[g].v[i];
            if (task > 15 || !(allowed[g] & (1u << task)) || s->backups[g].v[i] > 15)
                return 0;
        }
    }
    return total == expected;
}
static int routine_decode(const char *text, uint8_t *out, size_t cap) {
    size_t chars = strlen(text);
    if (chars % 2 || chars / 2 > cap)
        return -1;
    for (size_t i = 0; i < chars; i++) {
        int c = (unsigned char)text[i];
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0)
            return -1;
        if (i % 2)
            out[i / 2] |= d;
        else
            out[i / 2] = (uint8_t)(d << 4);
    }
    return (int)(chars / 2);
}
static int routine_same_row(const RoutineRow *a, const RoutineRow *b) {
    return a->n == b->n && !memcmp(a->v, b->v, a->n);
}
static int routine_same(const RoutineState *a, const RoutineState *b) {
    if (memcmp(a, b, 4) || !routine_same_row(&a->priority, &b->priority))
        return 0;
    for (unsigned g = 0; g < 8; g++)
        if (!routine_same_row(&a->groups[g], &b->groups[g]) ||
            !routine_same_row(&a->backups[g], &b->backups[g]))
            return 0;
    return 1;
}
static int routine_patch(RoutineState *s, unsigned op, unsigned group, const uint8_t *v, unsigned n) {
    if (op <= 4) {
        if (n != 1 || group)
            return 0;
        switch (op) {
        case 1:
            s->frequency = *v;
            return 1;
        case 2:
            s->strategy = *v;
            return 1;
        case 3:
            s->swing = *v;
            return 1;
        case 4:
            s->flags = *v;
            return 1;
        default:
            return 0;
        }
    }
    if (op > 7 || (op == 5 && group) || n > (op == 5 ? 8 : 10))
        return 0;
    RoutineRow *row = op == 5 ? &s->priority : op == 6 ? &s->groups[group] : &s->backups[group];
    row->n = (uint8_t)n;
    memcpy(row->v, v, n);
    if (op == 6) {
        RoutineRow *backup = &s->backups[group];
        if (n > backup->n)
            memset(backup->v + backup->n, 0, n - backup->n);
        backup->n = (uint8_t)n;
    }
    return 1;
}
#include <stdio.h>
static void routine_json_row_checked(char *out, size_t n, const RoutineRow *row) {
    size_t p = (size_t)snprintf(out, n, "[");
    for (unsigned i = 0; i < row->n; i++)
        p += (size_t)snprintf(out + p, n - p, "%s%u", i ? "," : "", row->v[i]);
    snprintf(out + p, n - p, "]");
}
/* 26 x 3 digits + 25 commas + brackets + NUL. */
static int routine_row_text(char *out,size_t n,const RoutineRow *row){
    if(!out||!row||row->n>26||n<4u*row->n+3u)return 0;
    routine_json_row_checked(out,n,row);
    return 1;
}
