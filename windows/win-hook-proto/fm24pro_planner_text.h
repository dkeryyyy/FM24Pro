#ifndef FM24PRO_PLANNER_TEXT_H
#define FM24PRO_PLANNER_TEXT_H
/* Pure Squad Planner caption / state / refresh decisions,
 * transcribed from Mac fm24_planner_native.h:86-400 and
 * fm24_tactics_roles_native.h:1083-1089.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FM24PRO_FOURCC(a, b, c, d) \
    (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | \
     ((uint32_t)(c) << 8) | (uint32_t)(d))

enum {
    FM24PRO_PLANNER_TITL = FM24PRO_FOURCC('T', 'i', 't', 'L'),
    FM24PRO_PLANNER_BIRE = FM24PRO_FOURCC('b', 'i', 'r', 'E'),
    FM24PRO_PLANNER_BIRP = FM24PRO_FOURCC('b', 'i', 'r', 'P'),
    FM24PRO_PLANNER_LNKB = FM24PRO_FOURCC('l', 'n', 'k', 'B'),
    FM24PRO_PLANNER_PLTB = FM24PRO_FOURCC('p', 'l', 't', 'b'),
    FM24PRO_PLANNER_FMSN = FM24PRO_FOURCC('f', 'm', 'S', 'N'),
    FM24PRO_PLANNER_AFMR = FM24PRO_FOURCC('a', 'f', 'm', 'r'),
    FM24PRO_PLANNER_STAT = FM24PRO_FOURCC('s', 't', 'a', 't'),
    FM24PRO_PLANNER_STID = FM24PRO_FOURCC('s', 't', 'I', 'D'),
    FM24PRO_PLANNER_VIEW = FM24PRO_FOURCC('v', 'i', 'e', 'w'),
    FM24PRO_PLANNER_TCCN = FM24PRO_FOURCC('t', 'c', 'C', 'n'),
    FM24PRO_PLANNER_KILL = FM24PRO_FOURCC('k', 'i', 'l', 'l'),
    FM24PRO_PLANNER_FIRST_KEY = -15,
    FM24PRO_PLANNER_LAST_KEY = 12  /* exclusive upper bound, as Mac i<12 */
};

/* tactics_role_position_name (Mac tactics_roles_native.h:1083).
 * base_index is FM27_BASE_POSITION_COUNT == 14; index 0 is the
 * goalkeeper, so `have_position` distinguishes a real GK slot
 * from an unknown mask. Unknown / out-of-range yields "". */
static const char *const fm24pro_planner_position_names[] = {
    "门将", "后卫(左)", "后卫(中)", "后卫(右)", "翼卫(左)", "翼卫(右)", "后腰",
    "中场(左)", "中场(中)", "中场(右)", "前腰(左)", "前腰(中)", "前腰(右)", "前锋"
};
#define FM24PRO_PLANNER_POSITION_COUNT \
    (sizeof fm24pro_planner_position_names / sizeof *fm24pro_planner_position_names)

static inline const char *fm24pro_planner_position_name(
        bool have_position, unsigned base_index) {
    if (!have_position || base_index >= FM24PRO_PLANNER_POSITION_COUNT)
        return "";
    return fm24pro_planner_position_names[base_index];
}

/* planner_caption (Mac planner_native.h:86-94). Side comes from
 * the raw mask bits, independent of the position lookup; the
 * separator appears only when a role name is available, so no
 * trailing " - " is left for a role-less slot. `role_chinese`
 * NULL/"" means no role. The caller writes the same text to
 * both `text` and `hint`. Returns false on truncation. */
static inline bool fm24pro_planner_caption(bool have_position,
        unsigned base_index, uint32_t mask, const char *role_chinese,
        char *out, size_t cap) {
    const char *side = mask & 0x100000 ? "偏左" : mask & 0x200000 ? "偏右" : "";
    const char *name = fm24pro_planner_position_name(have_position, base_index);
    const bool has_role = role_chinese && *role_chinese;
    if (!out || !cap) return false;
    int n = snprintf(out, cap, "%s%s%s%s", name, side,
                     has_role ? " - " : "", has_role ? role_chinese : "");
    return n >= 0 && (size_t)n < cap;
}

static inline bool fm24pro_planner_title_key_in_range(int key) {
    return key >= FM24PRO_PLANNER_FIRST_KEY && key < FM24PRO_PLANNER_LAST_KEY;
}

/* planner_full_titles (Mac :96-108). `all` is the page's
 * PLANNER_ALL (0x223d) flag: the full view iterates all 27 keys,
 * the current-formation view only slots present in the pitch.
 * A zero mask never produces a caption. */
static inline bool fm24pro_planner_full_title_visible(bool all,
        bool in_current_formation, uint32_t mask) {
    return mask && (all || in_current_formation);
}

/* planner_property `stat` sanitization (Mac :317-337). Only
 * stID and view are touched on a copy; season, Ppos, dspf and
 * slct are preserved because the caller copies the record and
 * only rewrites these two fields. view is 1 only when it was
 * already 1. */
typedef struct { uint32_t st_id, view; } Fm24ProPlannerStatFields;
static inline Fm24ProPlannerStatFields fm24pro_planner_sanitize_stat(
        Fm24ProPlannerStatFields in) {
    Fm24ProPlannerStatFields out = {0, in.view == 1 ? 1 : 0};
    return out;
}

/* planner_refresh / planner_event (Mac :339-385). Mode > 1 is
 * reset to 0; the detached slot is always forced to 0 before
 * the native refresh so a 0xff session slot cannot import TPTI.
 * tcCn is swallowed, kill never re-syncs, and nested (drawing)
 * refreshes never re-enter. */
static inline uint32_t fm24pro_planner_sanitize_mode(uint32_t mode) {
    return mode > 1 ? 0 : mode;
}
static inline uint32_t fm24pro_planner_sanitize_slot(uint32_t slot) {
    (void)slot;
    return 0;
}
static inline bool fm24pro_planner_event_swallow(uint32_t id) {
    return id == FM24PRO_PLANNER_TCCN;
}
static inline bool fm24pro_planner_event_needs_sync(bool handled,
        bool drawing, uint32_t id) {
    return handled && !drawing && id != FM24PRO_PLANNER_KILL;
}
static inline bool fm24pro_planner_event_mode_refresh(bool handled,
        bool drawing, uint32_t id, uint32_t mode) {
    return fm24pro_planner_event_needs_sync(handled, drawing, id) && mode > 1;
}
static inline bool fm24pro_planner_sync_needed(bool drawing, bool page_ok,
        bool view_ok) {
    return !drawing && page_ok && view_ok;
}
static inline bool fm24pro_planner_property_is_stat(uint32_t key) {
    return key == FM24PRO_PLANNER_STAT;
}
static inline bool fm24pro_planner_property_is_afmr(uint32_t key) {
    return key == FM24PRO_PLANNER_AFMR;
}

/* Star discount idempotence (Mac :176-180, :215-219). A fresh
 * native value is written only when the rating succeeded and
 * the adjusted interval actually differs; writing the same
 * interval again must never re-discount. */
static inline bool fm24pro_planner_stars_write_needed(bool rating_ok,
        uint8_t from_low, uint8_t from_high,
        uint8_t to_low, uint8_t to_high) {
    return rating_ok && (from_low != to_low || from_high != to_high);
}

#endif
