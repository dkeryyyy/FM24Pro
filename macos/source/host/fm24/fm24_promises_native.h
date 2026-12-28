#ifndef FMPRO_FM24_PROMISES_NATIVE_H
#define FMPRO_FM24_PROMISES_NATIVE_H

/* FM24 24.4.2 arm64. The offer, signed promise and match counters are
 * exclusively FM's. Only the two read-only evaluators see a stack view. */
#include "fm24_progression_patch_arm64.h"

enum {
    PROMISE_POSITION_ROLE = 208,
    PROMISE_HUMAN_PERSON_VT = 0x5201510, /* db::HUMAN_NON_PLAYER + 0x580 */
    PROMISE_POSITION_LABEL = 330380,
    PROMISE_POSITION_DETAIL = 339836,
    PROMISE_POSITION_SUMMARY = 502042,
    PROMISE_POSITION_TARGET = 502070,
};

static bool promise_human(unsigned type, const void *manager) {
    /* MPmg is the PERSON subobject, also stored by 0x317e57c at +0x18.
     * Test the actual promisor, including on holiday and in hot-seat games.
     * Neither the current viewer nor the player's current club is sufficient. */
    return type == PROMISE_POSITION_ROLE && manager &&
           (uintptr_t)phase_ptr(manager, 0) == fm_image + PROMISE_HUMAN_PERSON_VT;
}

typedef const void *(*PromiseManager)(const void *);

static bool promise_owned(const unsigned char *p) {
    uint16_t type;
    memcpy(&type, p + 0x4e, sizeof type);
    return type == PROMISE_POSITION_ROLE && phase_ptr(p, 0x18) &&
           promise_human(type, NATIVE(PromiseManager, 0x317e21c)(p));
}

/* The title has already been localized into an FM string (length + UTF-8).
 * Keep the Chinese title, including its native soft breaks. Never edit a
 * shared string in place. The caller destroys the temporary in either case. */
typedef void (*PromiseStringMove)(void *, void *);
typedef void (*PromiseStringSet)(void *, const char *, int32_t);

__attribute__((visibility("hidden")))
void fm24_promise_title(void *out, void *temporary, unsigned type, const void *manager) {
    if (promise_human(type, manager)) {
        const unsigned char *s = phase_ptr(temporary, 0);
        static const char title[] = "Will play player in preferred position";
        static const char full[] = "Will play player in preferred position and role";
        if (!s || !phase_u32(s, 0) ||
            (phase_u32(s, 0) == sizeof full - 1 && !memcmp(s + 4, full, sizeof full - 1))) {
            NATIVE(PromiseStringSet, 0x42a34c0)(out, title, sizeof title - 1);
            return;
        }
    }
    NATIVE(PromiseStringMove, 0x42a3664)(out, temporary);
}

/* The text branches take different arguments, but use the same native
 * position formatter. Missing offer parameters must never become a role
 * index interpreted as a position, or an unbound position placeholder. */
__attribute__((visibility("hidden")))
unsigned fm24_promise_text(unsigned type, const void *manager, int32_t position, unsigned kind) {
    if (!promise_human(type, manager)) return 0;
    const unsigned ids[] = {PROMISE_POSITION_DETAIL, PROMISE_POSITION_SUMMARY, PROMISE_POSITION_TARGET};
    return position > 0 && kind < sizeof ids / sizeof *ids ? ids[kind] : PROMISE_POSITION_LABEL;
}

__attribute__((visibility("hidden")))
bool fm24_promise_status(unsigned type, const void *manager) {
    return promise_human(type, manager);
}

typedef struct {
    unsigned played, matched, qualified, roleless;
} PromiseHistory;

typedef void *(*PromiseRecords)(void *);
typedef void *(*PromiseTeamRecords)(void *, const void *);
typedef uint32_t (*PromiseCount)(void *);
typedef const void *(*PromiseAt)(void *, uint32_t);
typedef bool (*PromiseStrong)(void *, uint32_t, int);

static uint32_t promise_day(const void *p, size_t offset) {
    /* FM compares the year first, then the low nine bits of the day. */
    return phase_u32(p, offset) & 0xffff01ffu;
}

static PromiseHistory promise_history(void *player, const void *team, const unsigned char *p,
                                      bool need_strength) {
    PromiseHistory h = {0};
    const uint32_t wanted = phase_u32(p, 0x44);
    if (!player || !team || !wanted) return h;
    void *all = NATIVE(PromiseRecords, 0x32889a4)(player);
    void *records = all ? NATIVE(PromiseTeamRecords, 0x387a73c)(all, team) : NULL;
    if (!records) return h;

    const uint32_t start = promise_day(p, 0x38), end = promise_day(p, 0x3c);
    uint32_t i = METHOD(PromiseCount, records, 0x30)(records);
    while (i) {
        const void *match = METHOD(PromiseAt, records, 0x40)(records, --i);
        if (!match) continue;
        const uint32_t date = promise_day(match, 0x10);
        if (date < start) break;
        if (end >= start && date > end) continue;
        const unsigned char *stats = phase_ptr(match, 8);
        const uint32_t actual = phase_u32(stats, 0);
        if (!actual) continue;
        /* +0x16 is a rating filter only for FM's secondary comparison
         * (0x1a4219c). An unrated appearance still counts at 0x1a428ec. */
        ++h.played;
        h.matched += (wanted & ~actual) == 0;
        if (need_strength) {
            h.qualified += NATIVE(PromiseStrong, 0x383c864)(player, actual, 15);
            /* -1 decodes to no role at 0x38798a4. Only reconcile the old
             * denominator here. No role participates in position matching. */
            h.roleless += stats[6] == 0xff;
        }
    }
    return h;
}

typedef int (*PromiseEvaluate)(void *, const void *, const unsigned char *);
static uintptr_t promise_original_progress, promise_original_history;

static int promise_evaluate(PromiseEvaluate native, void *player, const void *team,
                            const unsigned char *p) {
    if (!p || !promise_owned(p) || phase_ptr(p, 0x28) != team)
        return native(player, team, p);

    /* Both routines only load fields in [0x38,0x52). Deliberately omit all
     * owning pointers. If progress calls history at 0x1a40f5c this view has
     * no promisor, so the inner hook passes it through without recounting. */
    _Alignas(16) unsigned char view[0x58] = {0};
    memcpy(view + 0x38, p + 0x38, 0x52 - 0x38);
    view[0x40] = 0xff; /* native csel at 0x1a41f5c selects the position loop */
    const PromiseHistory h = promise_history(player, team, p, true);
    const unsigned saved = p[0x51];
    if (h.played && h.played <= INT8_MAX &&
        (h.played == saved || h.played - h.roleless == saved)) {
        memcpy(view + 0x48, &h.matched, sizeof h.matched);
        view[0x50] = (unsigned char)h.qualified;
        view[0x51] = (unsigned char)h.played;
    } else if (h.played && saved && saved <= INT8_MAX) {
        /* Retain the native denominator for truncated or ambiguous history.
         * With extra rows, even if every surplus row was a match, the rest
         * are proved matches. Never add overlapping counts or give credit
         * for missing rows. An all-MC history still proves every MC start. */
        const unsigned extra = h.played > saved ? h.played - saved : 0;
        const unsigned matched = h.matched > extra ? h.matched - extra : 0;
        const unsigned qualified = h.qualified > extra ? h.qualified - extra : 0;
        if (matched > phase_u32(p, 0x48)) memcpy(view + 0x48, &matched, sizeof matched);
        if (qualified > view[0x50]) view[0x50] = (unsigned char)qualified;
    }
    /* Absent history or a signed counter overflow keeps native totals.
     * The original 208 thresholds and secondary rating test always run. */
    return native(player, team, view);
}

static int promise_progress(void *player, const void *team, const unsigned char *p) {
    return promise_evaluate((PromiseEvaluate)promise_original_progress, player, team, p);
}

static int promise_review(void *player, const void *team, const unsigned char *p) {
    return promise_evaluate((PromiseEvaluate)promise_original_history, player, team, p);
}

__attribute__((visibility("hidden")))
unsigned fm24_promise_reason(void *player, const void *team, const unsigned char *p) {
    if (!promise_owned(p) || phase_ptr(p, 0x28) != team) return 0;
    const PromiseHistory h = promise_history(player, team, p, false);
    return h.played > h.matched ? 0x37 : 0x4e;
}

extern void fm24_promise_title_entry(void), fm24_promise_detail_entry(void);
extern void fm24_promise_summary_entry(void), fm24_promise_target_entry(void);
extern void fm24_promise_status_entry(void), fm24_promise_reason_entry(void);
/* Validate the entire group before the shared installer opens any page.
 * Only the two PC-independent pre-indexed STPs are copied to trampolines. */
static const Fm24Arm64Hook promise_hooks[] = {
    {{0x1a40ec0, 0xa9be4ff4}, (uintptr_t)promise_progress, &promise_original_progress, false},
    {{0x1a41f04, 0x6db82beb}, (uintptr_t)promise_review, &promise_original_history, false},
    {{0x1a4db48, 0xb9404459}, (uintptr_t)fm24_promise_reason_entry, NULL, true},
    {{0x1a33744, 0x94a1bfc8}, (uintptr_t)fm24_promise_title_entry, NULL, true},
    {{0x1a32ce4, 0xaa1a03e0}, (uintptr_t)fm24_promise_detail_entry, NULL, true},
    {{0x1a28dd0, 0x529522a8}, (uintptr_t)fm24_promise_summary_entry, NULL, true},
    {{0x1a2a13c, 0x93401ec8}, (uintptr_t)fm24_promise_target_entry, NULL, true},
    {{0x1a2ac1c, 0x7100635f}, (uintptr_t)fm24_promise_status_entry, NULL, true},
};

static const Fm24Arm64Guard promise_guards[] = {
    /* Manager resolution, team and player history ABI */
    {0x369d190, 0xf9400008}, {0x369d194, 0xd11b2108}, {0x369d198, 0xf9400108},
    {0x369d19c, 0x8b080000}, {0x369d1a0, 0xd65f03c0},
    {0x317e21c, 0xf9400c00}, {0x317e220, 0xb4000080}, {0x317e224, 0xb9400c08}, {0x317e230, 0xd65f03c0},
    {0x32889a4, 0xf9407808}, {0x32889a8, 0xb4000068}, {0x32889ac, 0xf9402d00}, {0x32889b0, 0xd65f03c0},
    {0x387a73c, 0xa9402408}, {0x387a758, 0xf940040a}, {0x387a75c, 0xeb01015f}, {0x38798a4, 0x39801808},
    {0x383c864, 0xa9be4ff4}, {0x383c878, 0xf9425908}, {0x383c884, 0x6a13001f},
    /* Unmodified 208 progress, rating loop and expiry callers */
    {0x1a40ec4, 0xa9017bfd}, {0x1a40ecc, 0x39414448}, {0x1a40ed4, 0xbd404840}, {0x1a40ee8, 0x79409c48},
    {0x1a40efc, 0x1e2d1002}, {0x1a40f5c, 0x940003ea}, {0x1a41f08, 0x6d0123e9}, {0x1a41f34, 0x79c09c48},
    {0x1a41f48, 0x910112a8}, {0x1a41f4c, 0x398102a9}, {0x1a41f5c, 0x9a8a03fc}, {0x1a41f60, 0x394146b9},
    {0x1a41f84, 0x94611a88}, {0x1a41f94, 0x9478e1ea}, {0x1a41fa4, 0xf9401908}, {0x1a41fd0, 0xb50006dc},
    {0x1a41fd4, 0x1400005f}, {0x1a42150, 0xf94002e8}, {0x1a42154, 0xf9402108}, {0x1a42168, 0x79402408},
    {0x1a4217c, 0x79402008}, {0x1a42194, 0xf9400408}, {0x1a4219c, 0x39405909}, {0x1a421ac, 0xb9400108},
    {0x1a421b0, 0x6a2802df}, {0x1a421ec, 0x3d4142a0}, {0x1a3fba0, 0x940004c8}, {0x1a4c8f8, 0x97ffd172},
    {0x1a4d0cc, 0x97ffd38e},
    /* Breach frame and original lifecycle continuation */
    {0x1a4d520, 0x1400017f}, {0x1a4db1c, 0xa9ba6ffc}, {0x1a4db30, 0xa9057bfd}, {0x1a4db38, 0xaa0303f5},
    {0x1a4db3c, 0xaa0203f6}, {0x1a4db40, 0xaa0103f3}, {0x1a4db44, 0xaa0003f4}, {0x1a4db4c, 0x39810048},
    {0x1a4dc38, 0xf9400288}, {0x1a4dc3c, 0xf85e8108}, {0x1a4dc40, 0x8b080280}, {0x1a4dc44, 0xaa1603e1},
    {0x1a4dc48, 0xd2800003}, {0x1a4dc4c, 0xaa1503e4}, {0x1a4dc50, 0x52800005}, {0x1a4dc54, 0x97fff08c},
    /* Title, FM string assignment and move */
    {0x1a335bc, 0xd101c3ff}, {0x1a335dc, 0xaa0103f6}, {0x1a335e0, 0xaa0003f7}, {0x1a335e4, 0xaa0803f3},
    {0x1a336e4, 0x528e3f28}, {0x1a336ec, 0x11003501}, {0x1a33738, 0x94a32077}, {0x1a3373c, 0x9100a3e1},
    {0x1a33740, 0xaa1303e0}, {0x1a33748, 0x9100a3e0}, {0x42a34c0, 0xa9bc5ff8}, {0x42a3510, 0xb8004f16},
    {0x42a3664, 0xa9be4ff4},
    /* Offer manager, detail formatter and position argument */
    {0x26592c0, 0xf900ea68}, {0x7075e4, 0x9106c295}, {0x7075fc, 0xf941c281}, {0x707610, 0x944cafeb},
    {0x707624, 0xaa1503e3}, {0x707628, 0x944cacb6}, {0x1a32900, 0xd10443ff}, {0x1a32924, 0xaa0303f8},
    {0x1a3292c, 0xaa0103f6}, {0x1a32930, 0xaa0003fb}, {0x1a32934, 0xaa0803f3}, {0x1a32ce8, 0x94a3b717},
    {0x1a32d04, 0x94ba100a}, {0x1a331b0, 0x9100c3e8}, {0x1a331b4, 0xaa1503e0}, {0x1a331b8, 0x94a33958},
    {0x1a331d8, 0xb9003ff6}, {0x1a331ec, 0x979909dd}, {0x1a331f0, 0x140000dc}, {0x1a33540, 0x9100c3e8},
    {0x1a33564, 0xaa1303e8},
    /* Summary, target and status dispatch and continuations */
    {0x1a28248, 0xd10303ff}, {0x1a28270, 0xaa0503fa}, {0x1a28280, 0xaa0103f4}, {0x1a28284, 0xaa0003fc},
    {0x1a28288, 0xaa0803f3}, {0x1a28dd4, 0x72a000e8}, {0x1a28ad0, 0x910083e8}, {0x1a28ad4, 0xaa1803e0},
    {0x1a28ad8, 0x140000ab}, {0x1a28d84, 0x94a36265}, {0x1a28da4, 0xb9002ff9}, {0x1a28bd8, 0x910083e8},
    {0x1a294f4, 0xd103c3ff}, {0x1a29518, 0xaa0603f9}, {0x1a29528, 0xaa0203f4}, {0x1a29530, 0xaa0003fc},
    {0x1a29534, 0xaa0803f3}, {0x1a2a140, 0x52800029}, {0x1a2a598, 0x9100a3e8}, {0x1a2a59c, 0xaa1503e0},
    {0x1a2a5a0, 0x94a35c5e}, {0x1a2a5c0, 0xb90037f6}, {0x1a2a748, 0x9100a3e8}, {0x1a2ab00, 0xd10383ff},
    {0x1a2ab1c, 0x910343fd}, {0x1a2ab30, 0xaa0003fa}, {0x1a2ab34, 0xf90007e8}, {0x1a2ab44, 0xf81a03a6},
    {0x1a2ac20, 0x54009b01}, {0x1a2ac24, 0x71001abf}, {0x1a2bf80, 0x71001abf}, {0x1a2c058, 0xb85ac3b3},
};

static void install_promises(void) {
    const size_t hooks = sizeof promise_hooks / sizeof *promise_hooks;
    const size_t guards = sizeof promise_guards / sizeof *promise_guards;
    if (*(const uintptr_t *)(fm_image + PROMISE_HUMAN_PERSON_VT + 0x6b8) != fm_image + 0x369d190) {
        fputs("[FMPro] FM24 position promises skipped (human manager vtable changed)\n", stderr);
        return;
    }
    if (!fm24_arm64_install(fm_image, promise_hooks, hooks, NULL, 0, promise_guards, guards)) {
        fputs("[FMPro] FM24 position promises skipped (ARM64 group rejected)\n", stderr);
        return;
    }
    fprintf(stderr, "[FMPro] FM24 human position promises installed (%zu hooks, %zu words)\n",
            hooks, hooks + guards);
}

#endif
