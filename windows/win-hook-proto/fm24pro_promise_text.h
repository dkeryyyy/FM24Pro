#ifndef FM24PRO_PROMISE_TEXT_H
#define FM24PRO_PROMISE_TEXT_H
/* Pure promise text selection, transcribed from Mac
 * fm24_promises_native.h:17-68 (promise_human / promise_owned /
 * fm24_promise_title / fm24_promise_text / fm24_promise_status).
 *
 * Only the type-208 check lives here. The promisor vtable test
 * (Mac PROMISE_HUMAN_PERSON_VT, Windows 0x5a6a388) and the manager
 * resolver stay in fm24pro_promises.inc: the caller passes `human`
 * already computed from the actual promisor, never the viewer or
 * the current club. Signed-record fields (type at +0x4e, promisor
 * at +0x18, team at +0x28) are likewise caller-side.
 *
 * The Windows offer uses the same localization ids. Summary and
 * target use the position-only branches of the native formatters. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum {
    FM24PRO_PROMISE_ROLE_TYPE = 208,
    FM24PRO_PROMISE_TEXT_NONE = 0,
    FM24PRO_PROMISE_TEXT_LABEL = 330380,   /* generic position label */
    FM24PRO_PROMISE_TEXT_DETAIL = 339836,
    FM24PRO_PROMISE_TEXT_SUMMARY = 502042,
    FM24PRO_PROMISE_TEXT_TARGET = 502070,
    FM24PRO_PROMISE_KIND_DETAIL = 0,
    FM24PRO_PROMISE_KIND_SUMMARY = 1,
    FM24PRO_PROMISE_KIND_TARGET = 2
};

static const char fm24pro_promise_short_title[] =
    "Will play player in preferred position";
static const char fm24pro_promise_full_title[] =
    "Will play player in preferred position and role";

static inline bool fm24pro_promise_type_is_208(unsigned type) {
    return type == FM24PRO_PROMISE_ROLE_TYPE;
}

/* fm24_promise_title (Mac :41-53). The FM string object is
 * length-prefixed: uint32 length at +0, bytes at +4. The length
 * is authoritative: a non-NUL-terminated buffer is compared only
 * over exactly `length` bytes, and a longer/shorter or merely
 * similar English title is kept verbatim (Chinese titles, soft
 * breaks included). Empty, missing or exactly-the-full-English
 * titles are replaced with the short title. Callers must never
 * edit the shared string in place; they move or set a temporary. */
static inline bool fm24pro_promise_title_replace_len(bool human,
        uint32_t length, const unsigned char *bytes) {
    if (!human) return false;
    if (length == 0) return true;
    if (length != sizeof fm24pro_promise_full_title - 1) return false;
    if (!bytes) return false;
    return memcmp(bytes, fm24pro_promise_full_title,
                  sizeof fm24pro_promise_full_title - 1) == 0;
}

static inline bool fm24pro_promise_title_replace(bool human,
        const unsigned char *fm_string) {
    if (!human || !fm_string) return human;
    uint32_t length;
    memcpy(&length, fm_string, sizeof length);
    return fm24pro_promise_title_replace_len(human, length, fm_string + 4);
}

/* fm24_promise_text (Mac :59-63). kind >= 3 is not a real body
 * kind and falls back to the generic label, exactly like a
 * missing (position <= 0) position. Non-human returns 0 (no
 * decision; the native formatter runs untouched). */
static inline unsigned fm24pro_promise_text_id(bool human, int32_t position,
        unsigned kind) {
    static const unsigned ids[] = {
        FM24PRO_PROMISE_TEXT_DETAIL,
        FM24PRO_PROMISE_TEXT_SUMMARY,
        FM24PRO_PROMISE_TEXT_TARGET
    };
    if (!human) return FM24PRO_PROMISE_TEXT_NONE;
    return position > 0 && kind < sizeof ids / sizeof *ids
        ? ids[kind] : FM24PRO_PROMISE_TEXT_LABEL;
}

/* The Windows wrappers only rewrite type/role when this holds.
 * With position <= 0 the role index must never become a position
 * and no unbound position placeholder may appear. */
static inline bool fm24pro_promise_use_position(bool human, int32_t position) {
    return human && position > 0;
}

static inline void fm24pro_promise_apply_position(bool human, int32_t position,
        uint16_t *type, int *role) {
    if (fm24pro_promise_use_position(human, position) && type && role) {
        *type = 24;
        *role = position;
    }
}

/* fm24_promise_status (Mac :66-68): the status decision itself
 * is just the human test; the position rewrite above is a
 * separate, stricter condition. */
static inline bool fm24pro_promise_status_is_human(bool human) {
    return human;
}

#endif
