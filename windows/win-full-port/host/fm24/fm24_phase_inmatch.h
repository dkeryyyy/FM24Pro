#ifndef FMPRO_FM24_PHASE_INMATCH_H
#define FMPRO_FM24_PHASE_INMATCH_H

#include "fm24_tactics_roles.h"

enum { IM_XI = 11 };
typedef struct {
    uint32_t departed, incoming;
    int right;
} ImPair;

/* Indexed by the stock formation slot. Empty slots keep their own
 * outgoing identity and OOP destination until the replacement arrives. */
typedef struct { ImPair slot[IM_XI]; } ImPairs;

typedef struct {
    uint32_t uid[IM_XI], position[IM_XI], left[IM_XI];
    ImPairs pairs;
    Fm24TacticsRoleStore roles;
} Fm24MatchSnapshot;

typedef struct {
    Fm24MatchSnapshot committed;
    bool dirty, cancelling, applying, continued, await_close;
} Fm24MatchDraft;

static inline bool im_copy_roles(Fm24TacticsRoleStore *dest, const Fm24TacticsRoleStore *src) {
    return fm24_tactics_role_copy(dest, src);
}

/* The live native model and the role editor own the working copy. Only
 * initial binding, applied XI changes and successful Apply replace the baseline. */
static inline bool im_capture(Fm24MatchDraft *draft, const Fm24MatchSnapshot *live) {
    Fm24MatchSnapshot next = *live;
    next.roles = (Fm24TacticsRoleStore){0};
    if (!im_copy_roles(&next.roles, &live->roles)) return false;
    fm24_tactics_role_dispose(&draft->committed.roles);
    *draft = (Fm24MatchDraft){.committed = next};
    return true;
}

static inline void im_edit(Fm24MatchDraft *draft) {
    draft->dirty = true;
    draft->cancelling = draft->await_close = false;
}

static inline void im_cancel(Fm24MatchDraft *draft) {
    draft->cancelling = true;
    draft->applying = draft->continued = draft->await_close = false;
}

static inline void im_apply(Fm24MatchDraft *draft) {
    draft->applying = true;
    draft->cancelling = draft->continued = draft->await_close = false;
}

static inline bool im_finish_apply(Fm24MatchDraft *draft, bool handled) {
    bool accepted = draft->applying && draft->continued && handled;
    draft->await_close = draft->applying && handled && !accepted;
    draft->applying = draft->continued = false;
    return accepted;
}

typedef enum { IM_KEEP, IM_DISCARD, IM_COMMIT } ImCloseAction;

/* Only the outer panel that received the request may finish it. A tab's
 * kill, a confirmation popup or mcan never call this transition. */
static inline ImCloseAction im_close(Fm24MatchDraft *draft, bool kill) {
    if (kill && draft->applying) draft->continued = true;
    if (kill && draft->await_close) return IM_COMMIT;
    if (draft->cancelling && (!kill || draft->continued)) return IM_DISCARD;
    return IM_KEEP;
}

static inline bool im_rollback(Fm24MatchDraft *draft, Fm24TacticsRoleStore *roles, bool undo) {
    if (!undo && !draft->cancelling) return false;
    if (!im_copy_roles(roles, &draft->committed.roles)) return false;
    draft->dirty = draft->cancelling = draft->applying = draft->continued = draft->await_close = false;
    return true;
}

static inline int im_index(const uint32_t xi[IM_XI], uint32_t uid) {
    if (uid && uid != UINT32_MAX)
        for (int i = 0; i < IM_XI; ++i) if (xi[i] == uid) return i;
    return -1;
}

static inline bool im_external_change(const Fm24MatchDraft *draft, bool native_dirty) {
    return !native_dirty && !draft->dirty && !draft->applying && !draft->await_close &&
           !draft->cancelling;
}

/* Personal overrides are keyed by phase, slot AND position. The two
 * pitches can have different permutations. Never copy a slot default,
 * overwrite the incoming player's own PI, or inherit on a position swap. */
static inline bool im_inherit_slot(Fm24TacticsRoleStore *roles, Fm24TacticsRoleRecord key,
                                   const uint32_t before[IM_XI], const uint32_t after[IM_XI]) {
    if (!key.slot || key.slot > IM_XI) return false;
    uint32_t old = before[key.slot - 1], next = after[key.slot - 1];
    if (!old || !next || old == UINT32_MAX || next == UINT32_MAX ||
        im_index(after, old) >= 0 || im_index(before, next) >= 0) return false;
    key.uid = old;
    const Fm24TacticsRoleRecord *row = fm24_tactics_role_lookup(roles, key);
    if (!row) return false;
    Fm24TacticsRoleRecord copy = *row;
    copy.uid = next;
    return !fm24_tactics_role_lookup(roles, copy) && fm24_tactics_role_put(roles, copy);
}

/* Match surviving players first. If B moved into A's slot and a new
 * player took B's slot in the same notification, follow B back to A.
 * Each displacement chain ends at its own vacancy, independent of order. */
static inline int im_route(const uint32_t from[IM_XI], const uint32_t to[IM_XI], int i) {
    if (!i) return 0;
    int exact = im_index(to, from[i]);
    if (exact >= 0) return exact;
    for (int n = 1; n < IM_XI; ++n) {
        int moved = im_index(from, to[i]);
        if (moved < 0) return i;
        if (!moved) return -1;
        i = moved;
    }
    return -1;
}

static inline bool im_lineup(const uint32_t before[IM_XI], const uint32_t left[IM_XI],
                             const uint32_t right[IM_XI], uint32_t out[IM_XI], ImPairs *pairs) {
    if (!left[0] || left[0] == UINT32_MAX || im_index(left, before[0]) > 0 ||
        im_index(before, left[0]) > 0 || im_index(right, left[0]) > 0) return false;
    /* Project the previous left XI through the saved permutation, then
     * reconcile any independent right-pitch drag since the last callback. */
    const uint32_t *prior = before[0] ? before : left;
    uint32_t projected[IM_XI] = {0};
    bool known = pairs->slot[0].incoming != 0;
    unsigned used = 0;
    for (int i = 0; i < IM_XI; ++i) {
        int j = known ? pairs->slot[i].right : i;
        if ((unsigned)j >= IM_XI || (used & (1u << j)) || (!i != !j)) return false;
        projected[j] = prior[i];
        used |= 1u << j;
    }
    ImPairs next = {0};
    used = 0;
    for (int i = 0; i < IM_XI; ++i) {
        int k = im_route(left, prior, i);
        if (k < 0 || (!i != !k) || left[i] == UINT32_MAX) return false;
        int j = im_route(projected, right, known ? pairs->slot[k].right : k);
        if ((unsigned)j >= IM_XI || (!i != !j) || (used & (1u << j))) return false;
        uint32_t old = prior[k] ? prior[k] : pairs->slot[k].departed;
        next.slot[i] = (ImPair){old == left[i] ? 0 : old, left[i], j};
        used |= 1u << j;
        out[j] = left[i];
    }
    *pairs = next;
    return true;
}
#endif
