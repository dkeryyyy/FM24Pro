/* FM24 24.4.2 arm64. Included after the career and solver adapters. */
#ifndef FMPRO_FM24_PHASE_INMATCH_NATIVE_H
#define FMPRO_FM24_PHASE_INMATCH_NATIVE_H

#include "fm24_phase_inmatch.h"

static Fm24MatchDraft im;
static void *im_model; /* retained native copy, including non-POD formation data */
static uint32_t im_left[IM_XI];
static ImPairs im_pairs;
static struct { uint32_t uid; int number; } career_shirts[IM_XI];
static void *im_controller;
static void *im_action_panel; /* identity only; never dereferenced after dispatch */
static bool im_restoring;
static unsigned im_disabled;
static bool im_retry, im_restore_pending;
static unsigned im_kit_skipped, im_kit_checked;
static bool im_waiting_native, im_publish_pending;
static uint32_t im_hidden[IM_XI];

/* The dressing room destroys the match controller too. Retain the accepted
 * model, never the panel, until the next tactics page of this match. */
static struct {
    void *model;
    Fm24MatchSnapshot snapshot;
    const void *game, *team;
    uint32_t generation, date, hidden[IM_XI];
    bool publish_pending;
} im_break;

static void im_release(void *model) {
    if (model) METHOD(TacticReference, model, 0x40)(model);
}

static void *im_clone(const void *model) {
    unsigned char *copy = NATIVE(GameAllocate, 0x495999c)(0x4b10);
    if (!copy) return NULL;
    NATIVE(TacticCopyConstruct, 0x2690e8)(copy, model);
    METHOD(TacticReference, copy, 0x38)(copy);
    copy[0x356] = 0;
    return copy;
}

static bool im_forget_break(void) {
    void *model = im_break.model;
    bool retained = model != NULL;
    fm24_tactics_role_dispose(&im_break.snapshot.roles);
    memset(&im_break, 0, sizeof im_break);
    im_release(model);
    return retained;
}

static void inmatch_clear(void) {
    /* Do not leave either working store eligible for a deferred career save. */
    const bool updating = atomic_exchange(&updating_right, true);
    right_save_dirty = right_save_has_state = false;
    right_editable = false;
    right_game = NULL;
    right_save = (Fm24PhaseSave){0};
    tactics_roles_pitches[0] = tactics_roles_pitches[1] = NULL;
    tactics_roles_game = NULL;
    tactics_roles_pending = tactics_roles_can_write = false;
    fm24_tactics_role_dispose(&tactics_roles);
    fm24_tactics_role_dispose(&im.committed.roles);
    im = (Fm24MatchDraft){0};
    im_action_panel = NULL;
    im_disabled = im_kit_skipped = im_kit_checked = 0;
    im_publish_pending = im_waiting_native = im_retry = im_restore_pending = false;
    memset(im_left, 0, sizeof im_left);
    im_pairs = (ImPairs){0};
    memset(im_hidden, 0, sizeof im_hidden);
    void *old = right_tactic;
    void *baseline = im_model;
    right_tactic = im_model = NULL;
    inmatch_active = false;
    im_release(old);
    im_release(baseline);
    updating_right = updating;
}

static bool im_same_break(void) {
    return im_break.model && im_break.team == right_team && im_break.game == right_game &&
           im_break.generation == right_generation &&
           im_break.date == phase_u32((void *)fm_image, 0x528cc28);
}

/* The last solver call may belong to a different presentation copy.
 * Compare scalar identities under the lock, never follow a cached actor. */
static bool im_fielded(const uint32_t xi[IM_XI]) {
    if (!pe_original || pe_scope || !right_team || !right_game || !xi[0]) return false;
    uint32_t career = phase_u32(right_game, 0x90);
    bool exact = false;
    pthread_mutex_lock(&pe_lock);
    for (int n = 0; !exact && n < PE_STREAMS && pe_db_team == right_team; ++n) {
        const PeState *state = &pe_streams[n].sides[PE_HUMAN];
        if (pe_read_only(&pe_streams[n]) || !state->ready || !state->bound || !state->match ||
            pe_streams[n].published != state->match ||
            state->board.career != career || state->board.team != right_team_id) continue;
        int i = 0;
        while (i < IM_XI && xi[i] != UINT32_MAX && xi[i] == state->slots[i].uid &&
               !!xi[i] == !!state->slots[i].player) ++i;
        exact = i == IM_XI;
    }
    pthread_mutex_unlock(&pe_lock);
    return exact;
}

/* The match roster can retain a person after FM removes his pitch
 * card. Compare formation slots only on the stock pitch, then project
 * absences by UID: the detached pitch need not have the same order. */
static void im_scan_pitch(void *pitch, const void *source) {
    if (!pitch || !match_owner(source)) return;
    if (im_same_break()) memcpy(im_hidden, im_break.hidden, sizeof im_hidden);
    void *cards = METHOD(PitchCards, pitch, 0x208)(pitch, 0);
    if (!cards) return;
    unsigned present = 0, visible = 0;
    size_t count = NATIVE(WidgetChildCount, 0x2c06d3c)(cards);
    for (size_t i = 0; i < count; ++i) {
        void *card = NATIVE(WidgetChildAt, 0x2c0885c)(cards, i);
        if (!overview_class(card, LEFT_CARD_VTABLE) || phase_ptr(card, 0x1b0) != source) continue;
        int slot = card_slot(card);
        if (!native_slot(slot)) continue;
        present |= 1u << slot;
        if (!NATIVE(WidgetHidden, 0x2ec1ec4)(card, false)) visible |= 1u << slot;
    }
    if (!(visible & 1) || __builtin_popcount(visible) < 7) return;
    /* During a rebuild a card may simply not exist yet. Treat a missing
     * child as a vacancy only if a complete simulation copy agrees with
     * every other displayed person. Never dereference any saved actor. */
    bool confirmed = false;
    if (present != (1u << IM_XI) - 1 && pe_original && !pe_scope) {
        uint32_t shown[IM_XI] = {0};
        for (int i = 0; i < IM_XI; ++i)
            if (visible & (1u << i)) shown[i] = native_player_uid(source, i);
        confirmed = im_fielded(shown);
    }
    for (int i = 1; i < IM_XI; ++i) {
        if (visible & (1u << i)) im_hidden[i] = 0;
        else if (confirmed || (present & (1u << i))) im_hidden[i] = native_player_uid(source, i);
    }
}

static uint32_t im_uid(const void *model, int slot) {
    if (!native_slot(slot)) return 0;
    uint32_t uid = native_player_uid(model, slot);
    if (uid == UINT32_MAX || (match_owner(model) && uid == im_hidden[slot])) return 0;
    return uid;
}

static void im_read_xi(const void *model, uint32_t xi[IM_XI]) {
    for (int i = 0; i < IM_XI; ++i) xi[i] = im_uid(model, i);
}

static bool im_pending_xi(void) {
    return !im_model || memcmp(im_left, im.committed.left, sizeof im_left) != 0;
}

static bool inmatch_left_changed(const void *source) {
    /* A native selection and its acceptance can arrive in separate callbacks. */
    if (im_retry || im_publish_pending || im_pending_xi()) return true;
    for (int i = 0; i < IM_XI; ++i)
        if (im_uid(source, i) != im_left[i]) return true;
    return false;
}

/* 0x257754 compares the two TACTICs. 0x54a258 also asks the match
 * owner for pending commands (including substitutions). With no output
 * flags the optional match context is unused for the returned count. */
static bool im_native_dirty(const void *source) {
    if (!match_owner(source)) return true;
    typedef bool (*Equal)(const void *, const void *);
    typedef bool (*Changes)(const void *, const void *, void *, void *, void *, void *, void *);
    const unsigned char *owner = source;
    return !NATIVE(Equal, 0x442f548)(owner + 0x2450, owner + 0x360) ||
        METHOD(Changes, source, 0x1e0)(source, NULL, NULL, NULL, NULL, NULL, NULL);
}

/* GAME_MATCH_CONTROLLER_TACTICS::changed(team). Only the synchronous
 * cntt query at 0x24e714 can see the extra draft. No native flag writes. */
static _Thread_local const void *im_prompt_owner;
typedef bool (*ImChanged)(void *, int32_t);
static bool im_prompt_matches(void *tactics, int32_t team, uintptr_t caller) {
    return im_prompt_owner && caller == fm_image + 0x24e718 && (unsigned)team < 2 &&
           phase_ptr(tactics, 8 + 8 * team) == im_prompt_owner;
}

static bool im_prompt_changed(void *tactics, int32_t team) {
    return NATIVE(ImChanged, 0x257754)(tactics, team) ||
           im_prompt_matches(tactics, team, (uintptr_t)__builtin_return_address(0));
}

/* An accepted native change can precede the DB binding. Retain it once
 * and retry publication later. A local Apply requires immediate success. */
typedef enum { IM_ACCEPT_XI, IM_REBASE_XI, IM_REPUBLISH, IM_CONFIRM } ImSnapshotAction;

static bool im_snapshot(void *tactic, const Fm24TacticsRoleStore *roles, const uint32_t left[IM_XI],
                        const ImPairs *pairs, ImSnapshotAction action) {
    if (!tactic || !roles) return false;
    bool preserve_draft = action == IM_REBASE_XI || action == IM_REPUBLISH;
    bool allow_defer = action == IM_ACCEPT_XI || action == IM_REBASE_XI;
    PePtr db = career_team(career_human());
    bool publish = db && phase_u32(db, 8) == right_team_id && tactics_roles_current();
    if (!publish && !allow_defer) return false;
    const void *formation = native_formation(tactic);
    if (!formation) return false;
    Fm24MatchSnapshot live = {.roles = *roles, .pairs = *pairs};
    memcpy(live.left, left, sizeof live.left);
    im_read_xi(tactic, live.uid);
    if (!left[0] || live.uid[0] != left[0] || !pe_same_xi(live.uid, left)) return false;
    /* A user can drag the right pitch after the last stock notification. */
    uint32_t checked[IM_XI];
    if (!im_lineup(left, left, live.uid, checked, &live.pairs) ||
        memcmp(checked, live.uid, sizeof checked)) return false;
    for (int i = 0; i < IM_XI; ++i)
        live.position[i] = phase_u32(formation, 0x38 + 0x48 * i);
    PeBoard board = {.career = phase_u32(right_game, 0x90), .team = right_team_id};
    memcpy(board.uid, live.uid, sizeof board.uid);
    memcpy(board.position, live.position, sizeof board.position);
    if (!pe_validate_board(&board, true)) return false;
    void *model = im_clone(tactic);
    if (!model) return false;
    Fm24MatchDraft next = {0};
    if (!im_capture(&next, &live)) {
        im_release(model);
        return false;
    }
    if (publish && pe_original) publish = pe_publish_board(db, &board, &next.committed.roles, true);
    if (!publish && !allow_defer) {
        fm24_tactics_role_dispose(&next.committed.roles);
        im_release(model);
        return false;
    }
    fm24_tactics_role_dispose(&im.committed.roles);
    if (preserve_draft) im.committed = next.committed;
    else im = next;
    void *old = im_model;
    im_model = model;
    im_publish_pending = pe_original && !publish;
    im_release(old);
    return true;
}

/* Compare only identity and the live, tracked pitch. No retained widget
 * pointers survive pitch destruction or a return through match history. */
static void *im_overview(void *panel) {
    void *overview = find_descendant(panel, FOURCC('t','a','c','c'));
    if (!overview_class(overview, OVERVIEW_VTABLE) ||
        !match_owner(phase_ptr(overview, TI_TACTIC_OFFSET))) return NULL;
    void *right = find_descendant(overview, NATIVE_RIGHT_PITCH);
    return native_tactics_pitch(right) && pitch_tactic(right) == right_tactic ? overview : NULL;
}

static void im_buttons(void *panel, bool enable) {
    const uint32_t keys[] = {FOURCC('c','o','n','f'), FOURCC('u','c','h','c')};
    const uint32_t disa = FOURCC('d','i','s','a');
    for (unsigned i = 0; i < 2; ++i) {
        void *button = find_descendant(panel, keys[i]);
        if (!button) continue;
        Value value;
        NATIVE(ValueDefault, 0x431f7d4)(&value);
        bool known = METHOD(WidgetGetProperty, button, 0x88)(button, disa, &value);
        bool disabled = !known || NATIVE(RoleValueBool, 0x4320834)(&value);
        destroy_value(&value);
        if (enable && disabled) im_disabled |= 1u << i;
        bool target = !enable && (im_disabled & (1u << i));
        if (known && disabled == target) continue;
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, target);
        METHOD(WidgetProperty, button, 0x80)(button, disa, &value);
        destroy_value(&value);
    }
    if (!enable) im_disabled = 0;
}

static void inmatch_edit(void) {
    if (!im_model || im_restoring || im.applying) return;
    im_edit(&im);
    for (void *p = tactics_roles_pitches[1]; p; p = widget_parent(p)) {
        if (overview_class(p, MATCH_PANEL_VTABLE)) {
            im_buttons(p, true);
            break;
        }
    }
}

static bool im_commit(void);

static void im_inherit(Fm24TacticsRoleStore *roles, void *owner, unsigned tactic, unsigned phase,
                       const uint32_t *before, const uint32_t *after) {
    const void *formation = native_formation(owner);
    if (!formation) return;
    unsigned centre_backs = 0, dms = 0;
    for (int i = 0; i < IM_XI; ++i) {
        uint32_t base = phase_u32(formation, 0x38 + 0x48 * i) & 0xfffff;
        centre_backs += base == 0x10;
        dms += base == 0x80;
    }
    for (int i = 0; i < IM_XI; ++i) {
        if (!before[i] || !after[i] || before[i] == UINT32_MAX || after[i] == UINT32_MAX ||
            im_index(after, before[i]) >= 0 || im_index(before, after[i]) >= 0) continue;
        Fm24TacticsRoleRecord key = {
            .career = phase_u32(right_game, 0x90), .team = right_team_id,
            .tactic = tactic, .phase = phase, .slot = i + 1,
            .position = phase_u32(formation, 0x38 + 0x48 * i),
        };
        im_inherit_slot(roles, key, before, after);
        /* The UI can show the first catalogue row without a saved entry.
         * Publish that position default for the incoming player too. A
         * UID-specific default would mask subsequent position edits. */
        if (fm24_tactics_role_lookup(roles, key)) continue;
        Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(
            phase ? NATIVE_RIGHT_PITCH : LEFT_PITCH, key.position, centre_backs, dms);
        if (!menu.count) continue;
        const Fm27Role *role = &fm27_roles[menu.rows[0]->role_index];
        key.role_id = role->role_id;
        key.role_mask = role->role_mask;
        fm24_tactics_role_put(roles, key);
    }
}

/* A split replacement arrives after both widgets have already gone blank.
 * Use the outgoing identity only for inheritance, never as a live player. */
static void im_inherit_pairs(Fm24TacticsRoleStore *roles, void *source, void *target, unsigned tactic,
                             const uint32_t before[IM_XI], const uint32_t left[IM_XI],
                             const uint32_t right[IM_XI], const uint32_t next[IM_XI], const ImPairs *pairs) {
    uint32_t ip[IM_XI], oop[IM_XI];
    memcpy(ip, before, sizeof ip);
    memcpy(oop, right, sizeof oop);
    for (int i = 0; i < IM_XI; ++i) {
        ImPair pair = pairs->slot[i];
        if (!pair.departed || !pair.incoming) continue;
        if (!ip[i]) ip[i] = pair.departed;
        if (!oop[pair.right]) oop[pair.right] = pair.departed;
    }
    im_inherit(roles, source, tactic, 0, ip, left);
    im_inherit(roles, target, tactic, 1, oop, next);
}

/* Use the same native removal/placement API for rollback. The detached
 * client owns non-POD data and may already be bound to live widgets. */
static bool im_set_starters(void *target, const int32_t indices[IM_XI], const uint32_t uid[IM_XI]) {
    for (int j = 0; j < IM_XI; ++j) {
        int32_t old = native_starter(target, j);
        if (person_index(old) && old != indices[j]) remove_native_starter(target, j);
    }
    for (int j = 0; j < IM_XI; ++j)
        if (uid[j] && native_starter(target, j) != indices[j])
            METHOD(TacticPlacePlayer, target, 0x120)(target, j, indices[j], right_team, false, true);
    for (int j = 0; j < IM_XI; ++j)
        if (im_uid(target, j) != uid[j] || (uid[j] && native_starter(target, j) != indices[j]))
            return false;
    return true;
}

static ImSync im_place_xi(void *target, const void *source, const uint32_t left[IM_XI],
                          const uint32_t right[IM_XI], const uint32_t next[IM_XI],
                          int32_t previous[IM_XI]) {
    if (!target || !source || !right_team || target == source || match_owner(target)) return IM_FAILED;
    if (inmatch_active && (!next[0] || next[0] != left[0] || !pe_same_xi(left, next))) return IM_FAILED;
    int32_t original[IM_XI], wanted[IM_XI];
    for (int j = 0; j < IM_XI; ++j) {
        original[j] = native_starter(target, j);
        if (im_uid(target, j) != right[j] || !!right[j] != person_index(original[j])) return IM_FAILED;
        wanted[j] = original[j];
        if (!next[j]) {
            wanted[j] = -1;
            continue;
        }
        if (im_index(next, next[j]) != j) return IM_FAILED;
        if (right[j] != next[j]) {
            int i = im_index(left, next[j]);
            if (i < 0 || (!i != !j) || im_uid(source, i) != next[j]) return IM_FAILED;
            wanted[j] = native_starter(source, i);
            if (!person_index(wanted[j])) return IM_FAILED;
        }
    }
    if (!memcmp(right, next, sizeof(uint32_t) * IM_XI)) return IM_UNCHANGED;
    /* The native setters return void. Exercise every change first on an
     * unpublished twin so a persistent refusal cannot empty the live XI.
     * A rebase already operates on a disposable copy. */
    if (target == right_tactic) {
        void *trial = im_clone(target);
        if (!trial) return IM_FAILED;
        bool ready = im_set_starters(trial, wanted, next);
        im_release(trial);
        if (!ready) return IM_FAILED;
    }
    if (im_set_starters(target, wanted, next)) {
        if (previous) memcpy(previous, original, sizeof original);
        return IM_CHANGED;
    }
    if (!im_set_starters(target, original, right))
        fputs("[FMPro] native XI rollback refused, retry required\n", stderr);
    return IM_FAILED;
}

/* In the career editor an empty OOP slot may be intentional. Remember
 * only vacancies created by a departure, including split remove/add events.
 * Existing starters may swap on the left without moving on the right. */
static bool career_sync(void *source, bool initial) {
    static uint32_t departed[IM_XI];
    static int vacancy[IM_XI];
    uint32_t left[IM_XI], right[IM_XI], next[IM_XI], before[IM_XI], previous[IM_XI];
    im_read_xi(source, left);
    if (initial) {
        memset(departed, 0, sizeof departed);
        memset(career_shirts, 0, sizeof career_shirts);
        memcpy(career_left, left, sizeof left);
        return false;
    }
    if (!memcmp(career_left, left, sizeof left)) return false;
    im_read_xi(right_tactic, right);
    memcpy(next, right, sizeof next);
    memcpy(previous, right, sizeof previous);
    memcpy(before, career_left, sizeof before);
    for (int i = 0; i < IM_XI; ++i) {
        uint32_t old = career_left[i];
        if (old && im_index(left, old) < 0) {
            int j = im_index(right, old);
            if (j >= 0 || departed[i] != old) vacancy[i] = j;
            departed[i] = old;
            if (j >= 0) next[j] = 0;
        }
    }
    for (int i = 0; i < IM_XI; ++i) {
        if (!left[i] || !departed[i]) continue;
        int j = vacancy[i];
        before[i] = departed[i];
        if (j >= 0 && !next[j] && im_index(next, left[i]) < 0) {
            next[j] = left[i];
            previous[j] = departed[i];
        }
    }
    bool changed = memcmp(right, next, sizeof next) != 0;
    if (changed && im_place_xi(right_tactic, source, left, right, next, NULL) == IM_FAILED) return false;
    tactics_roles_update_save();
    if (tactics_roles_can_write && tactics_roles_same_career()) {
        size_t count = tactics_roles.count;
        im_inherit(&tactics_roles, source, right_slot, 0, before, left);
        im_inherit(&tactics_roles, right_tactic, right_slot, 1, previous, next);
        if (count != tactics_roles.count) {
            tactics_roles_pending = true;
            if (tactics_roles_save.path[0]) tactics_roles_sync_save(&tactics_roles_save);
        }
    }
    for (int i = 0; i < IM_XI; ++i)
        if (left[i]) departed[i] = 0;
    memcpy(career_left, left, sizeof left);
    ++right_role_revision;
    return changed;
}

/* An applied native XI can arrive while the right editor has unrelated
 * changes. Rebase the retained formation and PI, never those unsaved edits. */
static bool im_rebase_copy(void *source, unsigned tactic, const uint32_t accepted[IM_XI]) {
    Fm24MatchSnapshot *base = &im.committed;
    uint32_t next[IM_XI];
    ImPairs pairs = base->pairs;
    if (!im_lineup(base->left, accepted, base->uid, next, &pairs)) return false;
    void *copy = im_clone(im_model);
    if (!copy) return false;
    Fm24TacticsRoleStore roles = {0};
    bool ok = im_place_xi(copy, source, accepted, base->uid, next, NULL) != IM_FAILED &&
              im_copy_roles(&roles, &base->roles);
    if (ok) {
        im_inherit_pairs(&roles, source, copy, tactic, base->left, accepted, base->uid, next, &pairs);
        ok = im_snapshot(copy, &roles, accepted, &pairs, IM_REBASE_XI);
    }
    fm24_tactics_role_dispose(&roles);
    im_release(copy);
    return ok;
}

/* Undo may discard a queued substitute, but it cannot reverse a red card.
 * Remove only identified departures from the committed XI. Its OOP order
 * and roles can differ from both the stock pitch and the unsaved draft. */
static bool im_rebase_vacancies(void *source, unsigned tactic, const uint32_t left[IM_XI]) {
    uint32_t accepted[IM_XI];
    memcpy(accepted, im.committed.left, sizeof accepted);
    bool changed = false;
    for (int i = 1; i < IM_XI; ++i) {
        if (left[i]) continue;
        uint32_t uid = im_hidden[i];
        int slot = im_index(accepted, uid);
        if (slot <= 0 || im_index(left, uid) >= 0) continue;
        accepted[slot] = 0;
        changed = true;
    }
    return !changed || im_rebase_copy(source, tactic, accepted);
}

/* Pending instructions need not be substitutions. A new UID already
 * playing in a complete, identical XI is no longer a speculative choice.
 * Only compare copied scalar fields under the solver lock. */
static bool im_playing_xi(const uint32_t left[IM_XI]) {
    for (int i = 0; i < IM_XI; ++i)
        if (left[i] && im_index(im.committed.left, left[i]) < 0) return im_fielded(left);
    return false;
}

static bool im_copy_baseline(void *model, const Fm24MatchSnapshot *base) {
    if (!model || !right_tactic) return false;
    const void *formation = native_formation(model);
    if (!formation) return false;
    Fm24TacticsRoleStore roles = {0};
    if (!im_copy_roles(&roles, &base->roles)) return false;
    uint32_t right[IM_XI];
    im_read_xi(right_tactic, right);
    if (im_place_xi(right_tactic, model, base->uid, right, base->uid, NULL) == IM_FAILED) {
        fm24_tactics_role_dispose(&roles);
        return false;
    }
    NATIVE(FormationReplace, 0x20c6f1c)((unsigned char *)right_tactic + 0x360, formation);
    fm24_tactics_role_dispose(&tactics_roles);
    tactics_roles = roles;
    memcpy(im_left, base->left, sizeof im_left);
    im_pairs = base->pairs;
    im_waiting_native = false;
    ++right_role_revision;
    return true;
}

static bool im_resume(void) {
    if (!im_break.model) return false;
    if (!im_same_break()) {
        im_forget_break();
        return false;
    }
    if (!im_copy_baseline(im_break.model, &im_break.snapshot)) return false;
    im_model = im_break.model;
    im = (Fm24MatchDraft){.committed = im_break.snapshot};
    im_publish_pending = im_break.publish_pending;
    memset(&im_break, 0, sizeof im_break);
    tactics_roles_game = right_game;
    tactics_roles_generation = right_generation;
    tactics_roles_database = right_database;
    tactics_roles_pending = false;
    tactics_roles_can_write = true;
    if (pe_log) fputs("inmatch restored after controller change\n", pe_log);
    return true;
}

static bool im_discard_draft(void) {
    im_restore_pending = im_retry = !im_copy_baseline(im_model, &im.committed);
    if (im_restore_pending) return false;
    im = (Fm24MatchDraft){.committed = im.committed};
    return true;
}

static ImSync inmatch_sync(void *source, bool initial) {
    if (im_restoring || im.applying) return IM_UNCHANGED;
    if (!source || !right_tactic) {
        im_retry = true;
        return IM_FAILED;
    }
    bool restored = im_restore_pending;
    if (restored && !im_discard_draft()) return IM_FAILED;
    bool resumed = !im_model && im_resume();
    if (!resumed && im_break.model) {
        /* A failed copy or placement leaves the retained baseline intact for retry. */
        im_retry = true;
        return IM_FAILED;
    }
    if (resumed) initial = false;
    uint32_t left[IM_XI], right[IM_XI], next[IM_XI];
    im_read_xi(source, left);
    if (!pe_valid_xi(left, true)) {
        im_retry = true;
        return IM_FAILED;
    }
    im_read_xi(right_tactic, right);
    ImPairs pairs = im_pairs;
    if (!im_lineup(im_left, left, right, next, &pairs)) {
        im_retry = true;
        return IM_FAILED;
    }
    bool left_changed = memcmp(im_left, left, sizeof left) != 0;
    int32_t previous[IM_XI];
    ImSync placement = im_place_xi(right_tactic, source, left, right, next, previous);
    bool changed = left_changed || placement == IM_CHANGED;
    bool placed = placement != IM_FAILED;
    /* A vacancy imposed by FM must survive Cancel/Undo even when the
     * controller still has unrelated commands (e.g. at a red card). */
    bool vacancy = false, incoming = left[0] && im_index(im.committed.left, left[0]) < 0;
    for (int i = 1; i < IM_XI; ++i) {
        vacancy |= !left[i] && im.committed.left[i];
        incoming |= left[i] && im_index(im.committed.left, left[i]) < 0;
    }
    bool pending = !im_model || memcmp(im.committed.left, left, sizeof left);
    bool waiting = im_model && pending &&
                   im_native_dirty(source) && !(incoming ? im_playing_xi(left) :
                       (vacancy && im_fielded(left)));
    if (pe_log && (initial || changed || im_retry || !placed || waiting != im_waiting_native))
        fprintf(pe_log, "inmatch_sync initial=%d changed=%d placed_ok=%d im_left_changed=%d"
                " pending=%d dirty=%d\n", initial, changed, placed, left_changed, waiting, im.dirty);
    if (pe_log && left_changed) {
        for (int i = 0; i < IM_XI; ++i) {
            if (im_left[i] == left[i]) continue;
            fprintf(pe_log, "inmatch_player slot=%d roster=%d old=%u uid=%u oop=%d placed_ok=%d\n",
                    i, roster_index(source, i), im_left[i], left[i], im_index(next, left[i]), placed);
        }
    }
    im_retry = !placed;
    if (!placed) return IM_FAILED;
    /* Keep the last accepted pairing and PI until all fallible copies
     * (including a separate, unswapped baseline for Undo) have succeeded. */
    unsigned tactic = ((const unsigned char *)source)[0x1380];
    bool loading = initial || !im_model;
    bool can_write = tactics_roles_can_write;
    Fm24TacticsRoleStore staged = {0};
    if (loading) {
        can_write = !right_save.path[0] || fm24_tactics_roles_load(right_save.path, &staged);
    } else if (changed) {
        if (!im_copy_roles(&staged, &tactics_roles)) goto rollback;
        im_inherit_pairs(&staged, source, right_tactic, tactic, im_left, left, right, next, &pairs);
    }
    if (waiting && vacancy && !im_rebase_vacancies(source, tactic, left)) goto rollback;
    if (pending && !waiting) {
        /* A queued command can become accepted without another UID change. */
        const Fm24TacticsRoleStore *roles = loading || changed ? &staged : &tactics_roles;
        bool ok = im.dirty ? im_rebase_copy(source, tactic, left) :
            im_snapshot(right_tactic, roles, left, &pairs, IM_ACCEPT_XI);
        if (!ok) goto rollback;
    } else if (im_publish_pending && !pending) {
        im_snapshot(im_model, &im.committed.roles, left, &im.committed.pairs, IM_REPUBLISH);
    }
    if (loading) {
        tactics_roles_game = right_game;
        tactics_roles_generation = right_generation;
        tactics_roles_database = right_database;
        tactics_roles_pending = false;
        tactics_roles_can_write = can_write;
    }
    if (loading || changed) {
        fm24_tactics_role_dispose(&tactics_roles);
        tactics_roles = staged;
        ++right_role_revision;
    }
    if (changed && pe_log)
        for (int i = 0; i < IM_XI; ++i)
            if (right[i] != next[i]) im_kit_checked &= ~(1u << i);
    im_waiting_native = waiting;
    memcpy(im_left, left, sizeof left);
    im_pairs = pairs;
    return changed || resumed || restored ? IM_CHANGED : IM_UNCHANGED;

rollback:
    fm24_tactics_role_dispose(&staged);
    if (placement == IM_CHANGED && !im_set_starters(right_tactic, previous, right))
        fputs("[FMPro] native XI rollback refused, retry required\n", stderr);
    im_retry = true;
    return IM_FAILED;
}

static void im_restore(void *overview, bool undo) {
    /* A clean cntt/hTMT may simply hide a reused panel. Never replay a
     * retained lineup on this path, including duplicate close events. */
    if (!im.dirty && !im_pending_xi() && !im_retry) {
        im.cancelling = im.continued = im.await_close = false;
        return;
    }
    if (!im_model || (!undo && !im.cancelling)) return;
    bool prior = atomic_exchange(&updating_right, true);
    if (!im_discard_draft()) {
        updating_right = prior;
        return;
    }
    notify_native_lineup(right_tactic);
    if (overview) {
        void *left = live_left_pitch(overview), *right = find_descendant(overview, NATIVE_RIGHT_PITCH);
        if (left && native_tactics_pitch(right)) {
            refresh_tactics_role_cards(left, right);
            refresh_right_native_cards(right, true);
            ti_refresh_summary(overview);
        }
    }
    updating_right = prior;
    fprintf(stderr, "[FMPro] match draft %s\n", undo ? "undone" : "discarded");
}

static bool im_commit(void) {
    if (im_retry || !im_snapshot(right_tactic, &tactics_roles, im_left, &im_pairs, IM_CONFIRM)) return false;
    fputs("[FMPro] match draft committed\n", stderr);
    return true;
}

static void im_kit_result(int slot, uint32_t uid, int index, const char *reason) {
    if (!pe_log) return;
    unsigned bit = 1u << slot;
    if ((im_kit_checked & bit) && !!reason == !!(im_kit_skipped & bit)) return;
    im_kit_checked |= bit;
    if (reason) im_kit_skipped |= bit;
    else im_kit_skipped &= ~bit;
    fprintf(pe_log, "inmatch_kit slot=%d uid=%u index=%d skipped=%d reason=%s\n",
            slot, uid, index, !!reason, reason ? reason : "ok");
}

typedef int32_t (*KitNumber)(void *);

static bool display_kit_number(void *kit, int number) {
    if (!kit || number <= 0 || number > 99) return false;
    set_integer(kit, FOURCC('P','s','n','u'), number);
    return true;
}

/* When the XI is incomplete the native number getter can return -1 for
 * the entire squad. Remember a shirt only for the exact same career UID.
 * A vacant position or a new player must never borrow the outgoing kit. */
static int career_number(uint32_t uid, int current) {
    int index = im_index(career_left, uid);
    if (index < 0) return 0;
    if (current > 0 && current <= 99) {
        career_shirts[index].uid = uid;
        career_shirts[index].number = current;
    }
    return career_shirts[index].uid == uid ? career_shirts[index].number : 0;
}

static void career_kit(void *card, uint32_t uid) {
    if (!phase_ptr(card, 0x180)) return;
    int current = NATIVE(KitNumber, 0x905308)(card);
    int number = career_number(uid, current);
    if (current != number && number) display_kit_number(find_descendant(card, FOURCC('k','i','t','p')), number);
    if (updating_right)
        TACTICS_ROLE_TRACE("career_kit side=%d slot=%d uid=%u native=%d number=%d\n",
                           right_native_card(card), card_slot(card), uid, current, number);
}

/* 909a1c resolves the match kit (including keeper and number contrast)
 * before 90451c sets Psnu. TACTICS_KIT_PICTURE has only the base getter.
 * Replay its resolved fields through the stock setter (105bac4). */
static void im_kit_style(void *kit, const unsigned char *source) {
    enum { KIT_VTABLE = 0x50afe00 };
    if (!overview_class(source, KIT_VTABLE) || !overview_class(kit, KIT_VTABLE) || kit == source) return;
    static const uint32_t colours[] = {
        FOURCC('b','k','c','l'), FOURCC('f','c','o','l'), FOURCC('o','c','o','l'),
        FOURCC('n','m','c','l'), FOURCC('n','m','o','c'),
    };
    static const uint32_t paths[] = {
        FOURCC('p','a','t','h'), FOURCC('S','e','P','a'), FOURCC('E','f','P','a'), FOURCC('H','a','P','a'),
    };
    typedef void (*KitColour)(void *, Value *, const void *);
    typedef Value *(*KitString)(Value *, const void *);
    Value value;
    for (size_t i = 0; i < sizeof colours / sizeof *colours; ++i) {
        size_t at = 0x308 + i * 4;
        if (phase_u32(source, at) == phase_u32(kit, at)) continue;
        NATIVE(KitColour, 0x2b9be20)(NATIVE(TacticsPiColourType, 0x2b9bd00)(), &value, source + at);
        METHOD(WidgetProperty, kit, 0x80)(kit, colours[i], &value);
        destroy_value(&value);
    }
    /* 431fe08 retains the native string. The setter takes its own
     * reference via 42a35d0 before we release the temporary Value. */
    for (size_t i = 0; i < sizeof paths / sizeof *paths; ++i) {
        size_t at = 0x330 + i * 8;
        if (phase_ptr(source, at) == phase_ptr(kit, at)) continue;
        NATIVE(KitString, 0x431fe08)(&value, source + at);
        METHOD(WidgetProperty, kit, 0x80)(kit, paths[i], &value);
        destroy_value(&value);
    }
    if (source[0x31c] != ((const unsigned char *)kit)[0x31c]) {
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, source[0x31c]);
        METHOD(WidgetProperty, kit, 0x80)(kit, FOURCC('s','r','e','c'), &value);
        destroy_value(&value);
    }
}

static void inmatch_kit(void *card, int slot) {
    void *left = tactics_roles_pitches[0];
    void *owner = left ? pitch_tactic(left) : NULL;
    uint32_t uid = native_player_uid(right_tactic, slot);
    if (!match_owner(owner)) {
        im_kit_result(slot, uid, -1, "owner");
        return;
    }
    int index = im_index(im_left, uid);
    if (index < 0 || native_player_uid(owner, index) != uid) {
        im_kit_result(slot, uid, index, "uid");
        return;
    }
    void *cards = METHOD(PitchCards, left, 0x208)(left, 0);
    if (!cards) {
        im_kit_result(slot, uid, index, "cards");
        return;
    }
    size_t n = NATIVE(WidgetChildCount, 0x2c06d3c)(cards);
    for (size_t i = 0; i < n; ++i) {
        void *item = NATIVE(WidgetChildAt, 0x2c0885c)(cards, i);
        if (!overview_class(item, LEFT_CARD_VTABLE) || card_slot(item) != index ||
            phase_ptr(item, 0x1b0) != owner ||
            ((const int8_t *)item)[0x1d2] != roster_index(owner, index)) continue;
        void *kit = find_descendant(card, FOURCC('k','i','t','p'));
        im_kit_style(kit, find_descendant(item, FOURCC('k','i','t','p')));
        bool ok = display_kit_number(kit, NATIVE(KitNumber, 0x905308)(item));
        im_kit_result(slot, uid, index, ok ? NULL : "number");
        return;
    }
    im_kit_result(slot, uid, index, "card");
}

/* A reused match page can rebind just the two replacement cards, with no
 * new shown/layout event. Only follow the live pair registered by bind. */
static void inmatch_card_updated(void *card) {
    if (im_restoring || im.applying || tactics_role_refreshing_cards || !im_model) return;
    void *left = tactics_roles_pitches[0];
    if (!left || !tactics_roles_pitches[1]) return;
    int slot = card_slot(card);
    void *source = pitch_tactic(left);
    if (!native_slot(slot) || !match_owner(source)) return;
    void *owner = phase_ptr(card, 0x1b0);
    if (owner == source) {
        if (native_player_uid(source, slot) == im_left[slot] || tactics_card_pitch(card) != left) return;
    } else if (owner == right_tactic) {
        int i = im_index(im_left, native_player_uid(right_tactic, slot));
        if (i < 0 || native_player_uid(source, i) == im_left[i] ||
            tactics_card_pitch(card) != tactics_roles_pitches[1]) return;
    } else return;
    bind_native_right(overview_for(left), true);
}

/* The match pitch uses the base layout. It can call 90451c directly
 * (8d85f8), bypassing the card refresh hook and clearing mirrored numbers. */
static void im_pitch_layout(void *pitch, bool animate) {
    NATIVE(RolePitchLayout, 0x8d7e54)(pitch, animate);
    if (!inmatch_active || updating_right || refreshing_right_card || im_restoring ||
        im.applying || tactics_role_refreshing_cards) return;
    if (pitch != tactics_roles_pitches[0] && pitch != tactics_roles_pitches[1]) return;
    void *left = tactics_roles_pitches[0];
    if (!left || !match_owner(pitch_tactic(left))) return;
    if (pitch == left) im_scan_pitch(left, pitch_tactic(left));
    if (inmatch_left_changed(pitch_tactic(left))) bind_native_right(overview_for(left), true);
    else if (pitch == tactics_roles_pitches[1] && pitch_tactic(pitch) == right_tactic)
        refresh_right_native_cards(pitch, false);
}

/* objt/valu -> 0xfe02e0 dispatches +0x220 independently of the card's
 * bound refresh. Stock writes text at 0xfe2298. Do not intercept clicks. */
static void im_role_refresh(void *button) {
    NATIVE(WidgetRefresh, 0xfe1f74)(button);
    // A stock text refresh can also overwrite the read-only AI card label.
    if ((!tactics_roles_pitches[0] && (right_editable || !right_tactic)) ||
        tactics_role_refreshing_cards || widget_id(button) != ROLE_BUTTON) return;
    for (void *p = widget_parent(button); p; p = widget_parent(p)) {
        if (overview_class(p, LEFT_CARD_VTABLE)) {
            tactics_card_role(p);
            break;
        }
        if (native_tactics_pitch(p)) break;
    }
}

static void im_refresh(void *panel, const Value *object, const Value *changed) {
    NATIVE(WidgetBoundRefresh, 0x54bed4)(panel, object, changed);
    if (!inmatch_active || im_restoring || im.applying || updating_right) return;
    void *overview = im_overview(panel);
    if (!overview) return;
    /* The match panel can finish its own card update after etup/layo.
     * The unchanged-XI fast path also reapplies labels and kit numbers. */
    bind_native_right(overview, false);
    if (im.dirty) im_buttons(panel, true);
}

static bool im_local_apply(const Fm24MatchDraft *draft, uint32_t id, const void *source,
                           bool (*native_dirty)(const void *)) {
    return id == FOURCC('a','p','t','t') && draft->dirty && !native_dirty(source);
}

static bool im_panel_event(void *panel, uint32_t id, Fm24CompareEvent *event) {
    WidgetEvent stock = NATIVE(WidgetEvent, 0x54a154);
    bool undo = id == FOURCC('u','c','h','c');
    bool apply = id == FOURCC('a','p','t','t') || id == FOURCC('c','f','t','t');
    bool cancel = id == FOURCC('c','n','t','t');
    bool closing = id == FOURCC('h','T','M','T') || id == FOURCC('k','i','l','l');
    if (!inmatch_active || !im_model || !(undo || apply || cancel || closing))
        return stock(panel, id, event);
    void *overview = closing ? NULL : im_overview(panel);
    if (closing ? panel != im_action_panel : !overview) return stock(panel, id, event);

    /* mcan is common to Cancel and Apply. It is never a discard signal.
     * Cancel can return while the native discard prompt is still open. */
    if (cancel || apply || undo) {
        void *left = live_left_pitch(overview);
        void *source = left ? pitch_tactic(left) : NULL;
        if (match_owner(source) && inmatch_left_changed(source)) bind_native_right(overview, true);
        if (apply && im_retry) return true;
    }
    if (cancel || apply) im_action_panel = panel;
    const void *prior_prompt = im_prompt_owner;
    if (cancel) {
        /* Closing an untouched page is not a request to replay im_model. */
        if (im.dirty || im_pending_xi()) im_cancel(&im);
        else im_action_panel = NULL;
        im_prompt_owner = im.dirty ? phase_ptr(overview, TI_TACTIC_OFFSET) : NULL;
    }
    if (apply) {
        /* Catch a final multi-substitution selection even if FM coalesced
         * the left pitch notifications before dispatching Apply. */
        void *left = live_left_pitch(overview);
        if (left && match_owner(pitch_tactic(left))) {
            void *source = pitch_tactic(left);
            if (im_local_apply(&im, id, source, im_native_dirty)) {
                /* 0x51000c forwards the event record itself. Passing the
                 * aptt record with a different dispatch ID would still apply. */
                im_action_panel = NULL;
                if (!im_commit()) {
                    fputs("[FMPro] match board unavailable, keeping draft\n", stderr);
                    return true;
                }
                im_buttons(panel, false);
                Fm24CompareEvent close;
                const uint32_t cntt = FOURCC('c','n','t','t');
                NATIVE(Fm24CompareEventInit, 0x2b6e5f8)(&close, cntt, 0);
                bool handled = stock(panel, cntt, &close);
                NATIVE(Fm24CompareEventDestroy, 0x4317348)(&close);
                return handled;
            }
        }
        im_apply(&im);
    }
    /* 126b9b4 can skip MTMc. A handled Apply followed by the same
     * outer panel's destruction is terminal too. A failed validation,
     * mcan, inner tab teardown or a continued edit cannot commit. */
    bool kill = id == FOURCC('k','i','l','l');
    ImCloseAction action = closing ? im_close(&im, kill) : IM_KEEP;
    if (kill) im_action_panel = NULL;
    if (action == IM_COMMIT) im_commit();
    if (action == IM_DISCARD) {
        im_action_panel = NULL;
        // The prompt can outlive the command queue. Only use a pitch
        // still tracked by its destructor hooks, never the closing panel.
        void *left = tactics_roles_pitches[0];
        void *source = left ? pitch_tactic(left) : NULL;
        if (match_owner(source) && inmatch_left_changed(source) &&
            phase_ptr(source, 0x4a88) == right_team && !updating_right) {
            updating_right = true;
            if (inmatch_sync(source, false) == IM_CHANGED) notify_native_lineup(right_tactic);
            updating_right = false;
        }
        im_restoring = true;
        im_restore(NULL, false);
        im_restoring = false;
        im_disabled = 0;
    }
    if (undo) {
        im_restoring = true;
        im_buttons(panel, false);
    }
    bool handled = stock(panel, id, event);
    if (undo) {
        if (handled && inmatch_active) im_restore(im_overview(panel), true);
        im_restoring = false;
    }
    if (cancel) {
        im_prompt_owner = prior_prompt;
        if (!handled) im.cancelling = false;
    }
    if (apply && im_finish_apply(&im, handled) && inmatch_active) {
        im_action_panel = NULL;
        im_commit();
        im_disabled = 0;
    }
    return handled;
}

static void im_leave_controller(void) {
    if (!inmatch_active) return;
    /* Half-time Return has no Apply button. Only a matching fielded
     * lineup can activate this draft in the engine. */
    if (im_model && !im_action_panel && !im.cancelling && !im.applying && !im.await_close && !im_retry &&
        (im_pending_xi() || im.dirty)) im_commit();
    if (im_model && tactics_roles_current()) {
        im_forget_break();
        im_break.model = im_model;
        im_break.snapshot = im.committed;
        im_break.game = right_game;
        im_break.generation = right_generation;
        im_break.date = phase_u32((void *)fm_image, 0x528cc28);
        im_break.team = right_team;
        memcpy(im_break.hidden, im_hidden, sizeof im_hidden);
        im_break.publish_pending = im_publish_pending;
        im_model = NULL;
        im.committed = (Fm24MatchSnapshot){0};
    }
    inmatch_clear();
}

static bool im_continue_event(void *controller, uint32_t id, Fm24CompareEvent *event) {
    if (im_break.model && im_break.date != phase_u32((void *)fm_image, 0x528cc28)) {
        engine_reset_board();
        engine_load_board();
    }
    if (id == FOURCC('M','T','M','c')) {
        im_controller = controller;
        if (im.applying || im.cancelling) im.continued = true;
    }
    if (id == FOURCC('k','i','l','l') && controller == im_controller) {
        im_controller = NULL;
        im_leave_controller();
    }
    return NATIVE(WidgetEvent, 0x4df4e0)(controller, id, event);
}

static void install_inmatch(void) {
    const Fm24Arm64Guard guards[] = {
        {0x277958, 0xa9bc5ff8}, {0x2779a8, 0x1506e75a}, {0x4431710, 0x52824e88},
        {0x443197c, 0x5a9f0108}, {0x906ef8, 0x39074a60}, {0x906efc, 0x39074674},
        {0x8d85c0, 0x39c74701}, {0x9053a8, 0x39c74a68},
        {0x8d3160, 0xf940f908}, {0x8d316c, 0x52800021}, {0x8d3170, 0xd63f0100},
        {0x8d7e54, 0xd10503ff}, {0x8d84fc, 0x9400000a}, {0x8d85f8, 0x9400afc9},
        {0x278ffc, 0xd101c3ff}, {0x27905c, 0x950768c5}, {0x2790a0, 0x950457f0},
        {0x438f0c0, 0xb8287ab4}, {0x44533d4, 0xb8287ac9}, {0x44533d8, 0x34000895},
        {0xfe02d8, 0xf9411108}, {0xfe02e0, 0xd63f0100}, {0xfe1f74, 0xd10203ff},
        {0xfe2290, 0x528f0e81}, {0xfe2294, 0x72ae8ca1}, {0xfe2298, 0x97fff7cf},
        {0x8cf204, 0x912fa821}, {0x8cc420, 0x9118e275}, {0x8d79b4, 0x9118e299},
        {0x8d79f8, 0x94e923f0}, {0x8d7ce8, 0x9127ac21}, {0x8d7cf4, 0x91286821},
        {0x54a1d0, 0x6b0802bf}, {0x54a23c, 0xf940f108}, {0x54a258, 0xd63f0100},
        {0x54a25c, 0x37000080}, {0x54a2e4, 0x97ff174a}, {0x5100a0, 0xd63f0100},
        {0x24e6c8, 0x540024a1}, {0x24e70c, 0xf9408908}, {0x24e714, 0xd63f0100},
        {0x24e718, 0x34004e80}, {0x24e72c, 0x94a47fb3}, {0x24e904, 0x94a8593a},
        {0x257754, 0xa9bf7bfd}, {0x257760, 0xf9400508}, {0x257764, 0x910d8101},
        {0x257768, 0x52848a09}, {0x257770, 0x95075f76}, {0x257774, 0x52000000},
        {0x442f548, 0xd100c3ff}, {0x250ce8, 0xd10203ff}, {0x250d8c, 0xd63f0100},
        {0x2a5450, 0xd10203ff}, {0x2a5804, 0xb4000174}, {0x2a58a4, 0x1a9f07e0},
        {0x2b6e5f8, 0xd10103ff}, {0x4317348, 0xd100c3ff}, {0x20c8d90, 0xa9bd57f6},
        {0x54a40c, 0x14000401}, {0x126a998, 0x94000400}, {0x126b9b4, 0x340002c8},
        {0x126b9bc, 0x5289ac61}, {0x126b9c0, 0x72a9aa81}, {0x54a42c, 0x54003c00},
        {0x54a154, 0xd10383ff}, {0x54bed4, 0xd10383ff}, {0x4df4e0, 0xd10243ff},
        {0x54a1d4, 0x540068a1}, {0x54a3dc, 0x54003a20}, {0x54a6a8, 0x54003520},
        {0x54ab8c, 0x94000221}, {0x54b4f0, 0x97f3b44f}, {0x54ad64, 0x97f49450},
        {0x54bfb0, 0x97f4134e}, {0x250e94, 0x95031a78}, {0x54c488, 0xa948a508},
        {0x54c4b4, 0xd63f0100}, {0x29e0b8, 0xa9be4ff4}, {0x2a4668, 0xa9be4ff4},
        {0x91fee8, 0xf940b260}, {0x297cc8, 0x910d82f4}, {0x297cd0, 0x9478bc89},
        {0x297f4c, 0xf96546e0}, {0x298070, 0x52827008}, {0x44402a4, 0x39408008},
        {0x8e8468, 0x528e8e08}, {0x8e846c, 0x72ad6d28}, {0x9053e8, 0x3941e913},
        {0x905308, 0xd100c3ff}, {0x905364, 0xd63f0100}, {0x904538, 0x94000374},
        {0x904704, 0x528dcea1}, {0x904708, 0x72aa0e61}, {0x90470c, 0xd63f0100},
        {0x105c180, 0xb9030a60}, {0x105c194, 0xb9030e60}, {0x105bafc, 0xb9031260},
        {0x105c0bc, 0xb9031660}, {0x105bc28, 0xb9031a60}, {0x105bd28, 0x390c7260},
        {0x105c1c0, 0x910cc274}, {0x105c338, 0x910ce274}, {0x105c270, 0x910d0274},
        {0x105c118, 0x910d2274}, {0x431fe40, 0xb82b014a}, {0x2b9be20, 0xb9400048},
    };
    const Fm24Arm64Slot slots[] = {
        {LEFT_PITCH_BASE_VTABLE + 0x1f0, 0x8d7e54, (uintptr_t)im_pitch_layout},
        {TACTICS_ROLE_BUTTON_VTABLE + 0x220, 0xfe1f74, (uintptr_t)im_role_refresh},
        {0x4f54710 + 0x110, 0x257754, (uintptr_t)im_prompt_changed},
        {MATCH_PANEL_VTABLE + 0x30, 0x54a154, (uintptr_t)im_panel_event},
        {MATCH_PANEL_VTABLE + 0x210, 0x54bed4, (uintptr_t)im_refresh},
        {MATCH_CONTINUE_VTABLE + 0x30, 0x4df4e0, (uintptr_t)im_continue_event},
    };
    const uintptr_t *vt = (const uintptr_t *)(fm_image + MATCH_TACTIC_VTABLE);
    const uintptr_t *client = (const uintptr_t *)(fm_image + TACTIC_VTABLE);
    inmatch_ready = client[0x120 / 8] == fm_image + 0x278ffc && vt[0x120 / 8] == client[0x120 / 8] &&
        vt[0x1e0 / 8] == fm_image + 0x2a5450 &&
        vt[0x80 / 8] == fm_image + 0x29e0b8 && vt[0x2d8 / 8] == fm_image + 0x2a4668 &&
        fm24_arm64_install(fm_image, NULL, 0, slots, sizeof slots / sizeof *slots,
                           guards, sizeof guards / sizeof *guards);
    if (inmatch_ready) fputs("[FMPro] match tactics drafts loaded\n", stderr);
}
#endif
