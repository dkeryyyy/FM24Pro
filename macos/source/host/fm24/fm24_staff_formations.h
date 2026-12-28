#ifndef FMPRO_FM24_STAFF_FORMATIONS_H
#define FMPRO_FM24_STAFF_FORMATIONS_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "fm27_staff_formations_data.h"

_Static_assert(sizeof(StaffEntry) == 16, "packed staff index");
enum { STAFF_NO_STYLE = 255, STAFF_STYLES = sizeof staff_styles / sizeof *staff_styles };

/* FM27 27C0094 / 2B6B07C, missing first-team manager style with no
 * match sample. C9C094 compares rounded coaching attributes in this
 * order. A tie keeps the first specialist. Possession competes for
 * the maximum but is excluded from the six-attribute mean. */
static inline unsigned staff_infer_style(const uint8_t coaching[7]) {
    static const uint8_t types[] = {4, 5, 6, 7, 8, 3, 9};
    static const uint8_t styles[] = {4, 2, 4, 1, 3, 8, 9, 4, 0, 4};
    unsigned sum = 0, best = 0, type = 1;
    for (int i = 0; i < 7; ++i) {
        int rating = ((int8_t)coaching[i] + 2) / 5;
        unsigned q = rating < 1 ? 1 : rating > 20 ? 20 : rating;
        if (q > best) {
            best = q;
            type = types[i];
        }
        if (i != 4) sum += q;
    }
    return styles[best * .8f < sum / 6 ? 1 : type];
}

static inline unsigned staff_style(const StaffEntry *entry, const uint8_t *live, unsigned native) {
    if (entry->style < STAFF_STYLES) return entry->style;
    const uint8_t *ratings = entry->coaching;
    if (!memcmp(ratings, (uint8_t[7]){0}, 7)) ratings = live;
    if (ratings) return staff_infer_style(ratings);
    return native < STAFF_STYLES ? native : STAFF_NO_STYLE;
}
static inline const StaffEntry *staff_lookup(uint32_t uid) {
    size_t lo = 0, hi = sizeof staff_index / sizeof *staff_index;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (staff_index[mid].uid == uid) return staff_index + mid;
        if (staff_index[mid].uid < uid) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

static inline bool staff_valid(unsigned id) {
    return id < 70 && staff_shapes[id].name;
}

/* Input is FM24's formatted Nppf/Npsf result, including custom shapes.
 * Do not cast an FM24 enum to a different game's ID. */
static inline unsigned staff_map(const char *label) {
    if (!label || !*label) return 0;
    char text[192];
    size_t n = 0;
    for (const char *p = label; *p && n + 1 < sizeof text;) {
        if (!strncmp(p, "\xe2\x80\x8b", 3)) p += 3; /* Chinese line-break hints */
        else text[n++] = *p++;
    }
    text[n] = 0;
    for (int i = 2; i < 70; ++i)
        if (staff_valid(i) && !strcmp(text, staff_shapes[i].name)) return i;
    bool dm = strstr(text, "防中场") || strstr(text, "后腰") || strstr(text, "DM");
    bool two_dm = strstr(text, "2防") || strstr(text, "2DM") || strstr(text, "双后腰");
    bool wide = strstr(text, "拉边") || strstr(text, "宽") || strstr(text, "Wide");
    bool narrow = strstr(text, "窄") || strstr(text, "收缩") || strstr(text, "Narrow");
    bool wb = strstr(text, "翼卫") || strstr(text, "WB");
    bool diamond = strstr(text, "菱形") || strstr(text, "Diamond");
    text[strcspn(text, " (")] = 0;
    if (!strcmp(text, "4-2-3-1")) {
        bool am = strstr(label, "攻") || strstr(label, "AM");
        if (narrow) return !dm && am ? 18 : 40;
        return !dm && (wide || am) ? 21 : 29;
    }
    if (!strcmp(text, "4-3-3")) {
        if (two_dm) return 23;
        return narrow ? (dm ? 26 : 36) : 4;
    }
    if (!strcmp(text, "4-2-4")) return dm ? 28 : 5;
    if (!strcmp(text, "4-4-2")) return diamond ? 7 : dm ? 22 : 3;
    if (!strcmp(text, "4-1-2-1-2")) return 7;
    if (!strcmp(text, "4-1-2-3")) return wide ? 4 : 26;
    if (!strcmp(text, "4-5-1") && dm) return 32;
    if (!strcmp(text, "4-4-1-1")) return dm ? 33 : 16;
    if (!strcmp(text, "4-3-2-1")) return dm ? 27 : 12;
    if (!strcmp(text, "4-2-2-2")) return wide ? 28 : narrow ? 62 : 22;
    if (!strcmp(text, "4-1-3-2")) return narrow ? 20 : 52;
    if (!strcmp(text, "3-4-3")) return dm ? (wide ? 35 : 63) : wb ? 61 : 9;
    if (!strcmp(text, "3-4-2-1")) return dm ? 63 : wb ? 59 : 11;
    if (!strcmp(text, "3-5-2")) return wb ? 2 : 6;
    if (!strcmp(text, "5-2-3")) return dm ? (wide ? 35 : 63) : wide || wb ? 61 : 47;
    if (!strcmp(text, "5-2-2-1")) return dm ? (wide ? 35 : 63) : 59;
    if (!strcmp(text, "5-2-1-2")) return dm ? 64 : 41;
    if (!strcmp(text, "5-3-2")) return dm ? 30 : 2;
    if (!strcmp(text, "5-4-1")) return diamond ? 15 : dm ? 57 : 38;
    for (int i = 2; i < 70; ++i) {
        if (!staff_valid(i)) continue;
        const char *name = staff_shapes[i].name;
        size_t len = strcspn(name, " ");
        if (len == strlen(text) && !strncmp(text, name, len)) return i;
    }
    return 0;
}

typedef struct { uint64_t state, inc; } StaffRng;
static inline uint32_t staff_draw(StaffRng *rng) {
    uint64_t old = rng->state;
    rng->state = old * UINT64_C(0x5851f42d4c957f2d) + rng->inc;
    uint32_t x = (uint32_t)((old >> 45) ^ (old >> 27)), r = old >> 59;
    return (x >> r) | (x << ((0u - r) & 31));
}
static inline unsigned staff_percent(StaffRng *rng) {
    return (uint64_t)staff_draw(rng) * 100 >> 32;
}
static inline int staff_score(unsigned i) {
    return !staff_valid(i) || i == 37 || (i >= 43 && i <= 45) ? -1 : 8 + 2 * (staff_shapes[i].min - 1);
}
static inline unsigned staff_oop(StaffRng *rng, unsigned ip, bool flag) {
    unsigned z = staff_percent(rng), id;
    if (flag && z < 30) {
        unsigned t = staff_percent(rng), n = staff_shapes[ip].defenders;
        if ((n == 5 || n < 4) == (t % 19 == 0))
            id = t < 30 ? 22 : t < 60 ? 33 : t < 77 ? 32 : t < 87 ? 7 : t < 94 ? 27 : 4;
        else id = t < 30 ? 64 : t < 60 ? 63 : t < 77 ? 35 : 30;
    } else {
        const uint8_t *c = staff_shapes[ip].candidates;
        id = z < 30 && c[2] ? c[2] : z < 60 && c[1] ? c[1] : c[0];
    }
    return staff_score(id) > staff_score(ip) ? ip : id;
}
static inline unsigned staff_primary(unsigned p) {
    return p < 30 ? 29 : p < 60 ? 4 : p < 77 ? 28 : p < 87 ? 64 : p < 93 ? 30 : p < 97 ? 63 : 7;
}
static inline unsigned staff_secondary(unsigned p) {
    return p < 28 ? 4 : p < 50 ? 29 : p < 65 ? 3 : p < 75 ? 64 :
           p < 83 ? 30 : p < 90 ? 35 : p < 95 ? 27 : 7;
}

/* 15cb7ac without regional histograms or style/template candidates. Only
 * the primary pair is displayed. Advance even the discarded proposals
 * exactly as in the four-pair generator, before either OOP draw. */
static inline StaffEntry staff_generate(StaffRng rng, uint32_t uid, unsigned first,
                                        unsigned second, bool flag) {
    bool locked = staff_valid(first) && !flag;
    if (!staff_valid(first)) first = staff_primary(staff_percent(&rng));
    unsigned proposal = staff_secondary(staff_percent(&rng));
    if (!staff_valid(second)) second = locked ? first : proposal == 3 ? 28 : proposal;
    for (int k = 0; k < 4; ++k) staff_draw(&rng); /* attacking and defensive */
    staff_draw(&rng); /* empty template swap */
    for (int k = 0; k < 2; ++k)
        if (staff_draw(&rng) >> 31) staff_draw(&rng); /* follow(0, k+2) */
    staff_draw(&rng); /* shared source selection */
    unsigned left = staff_oop(&rng, first, flag);
    unsigned right = staff_oop(&rng, second, flag);
    return (StaffEntry){.uid = uid, .ids = {first, left, second, right}, .style = STAFF_NO_STYLE};
}
static inline StaffEntry staff_preferences(uint32_t uid, const char *primary, const char *secondary) {
    const StaffEntry *known = staff_lookup(uid);
    if (known) return *known;
    /* Fixed PCG stream, standard two-step seeding. No mutable save/date/team
     * inputs. FM24 has no confirmed equivalent of FM27's F, so default to 0. */
    StaffRng rng = {0, UINT64_C(1442695040888963407)};
    staff_draw(&rng);
    rng.state += uid;
    staff_draw(&rng);
    return staff_generate(rng, uid, staff_map(primary), staff_map(secondary), false);
}
#endif
