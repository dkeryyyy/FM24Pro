/* Exercise production persistence boundaries without an FM executable.
 * Link with fm24_progression_arm64.s and -lexpat, as for the BPG ABI test. */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <stdint.h>
static uintptr_t test_native(uintptr_t rva);
#define NATIVE(type, offset) ((type)test_native(offset))
#include "../host/fm24/fm24_phase_drag.c"
#include <assert.h>

/* Only the FM ABI edges are synthetic. The production sync, copy/rollback,
 * role store, board publication and exact solver binding all run here. */
static bool pending_native, refuse_once, refuse_all;
static int refuse_live_nth, fail_allocation_nth;
static uint32_t people_uid[16][4];
static uintptr_t copy_vt[0x128 / 8];

static int32_t roster[IM_XI];

static int32_t xi_roster(const void *model, int32_t slot) {
    assert(match_owner(model) && native_slot(slot));
    return roster[slot];
}

static int32_t xi_at(const void *tactic, int32_t slot) {
    return ((const int32_t *)((const unsigned char *)tactic + 0x1028))[slot];
}

static const unsigned char *xi_person(const void *tactic, int32_t slot) {
    return (const unsigned char *)people_uid[xi_at(tactic, slot)];
}

static void xi_remove(void *lineup, int32_t slot, bool erase) {
    assert(!erase);
    ((int32_t *)((unsigned char *)lineup + 0x1020))[slot] = -1;
}

static void xi_place(void *model, int32_t slot, int32_t who, const void *team, bool flag, bool local) {
    assert(team == right_team && !flag && local && who >= 0 && who < 16);
    if (refuse_all || (model == right_tactic && refuse_live_nth && !--refuse_live_nth)) return;
    if (refuse_once) { refuse_once = false; return; }
    ((int32_t *)((unsigned char *)model + 0x1388))[slot] = who;
}

static void *xi_copy(void *dest, const void *src) { return memcpy(dest, src, 0x4b10); }
static void *xi_allocate(size_t bytes) {
    if (fail_allocation_nth && !--fail_allocation_nth) return NULL;
    return malloc(bytes);
}
static void xi_acquire(void *model) { assert(model); }
static void xi_notify(void *model, uint32_t id) { assert(model == right_tactic && id == TACTIC_UPDATED); }
static void *xi_shape(void *tactic) { return (unsigned char *)tactic + 0x100; }
static void xi_replace(void *tactic, const void *shape) { memcpy(xi_shape(tactic), shape, 0x488); }
static void *xi_team(void *human) { return human; }
static bool xi_equal(const void *a, const void *b) { return a && b && !pending_native; }
static bool xi_changes(const void *model, const void *a, void *b, void *c, void *d, void *e, void *f) {
    assert(model && !a && !b && !c && !d && !e && !f);
    return false;
}

static _Alignas(8) unsigned char panel[0x80], overview[0x168], pitches[2][0x618];

static _Alignas(8) unsigned char field[IM_XI][0x1d8];
static void *xi_cards(void *pitch, size_t index) {
    assert(pitch == pitches[0] && !index);
    return field;
}
static size_t xi_count(void *cards) { assert(cards == field); return IM_XI; }
static void *xi_item(void *cards, size_t i) { assert(cards == field); return field[i]; }
static bool xi_hidden(void *card, bool parent) {
    assert(!parent);
    return ((unsigned char *)card)[0x78] == 0;
}

static void *xi_find(void *parent, uint64_t key, void *arg, const uintptr_t *matcher, bool deep) {
    assert(!arg && matcher && deep);
    uint32_t id = key >> 32;
    if (parent == panel && id == FOURCC('t','a','c','c')) return overview;
    if (parent == overview && id == LEFT_PITCH) return pitches[0];
    if (parent == overview && id == NATIVE_RIGHT_PITCH) return pitches[1];
    return NULL;
}

static bool xi_event(void *widget, uint32_t id, Fm24CompareEvent *event) {
    assert(widget == panel && !event);
    assert(id == FOURCC('c','n','t','t') || id == FOURCC('h','T','M','T'));
    return true;
}

static void xi_cancel(bool dirty) {
    assert(im_panel_event(panel, FOURCC('c','n','t','t'), NULL));
    assert(im.cancelling == dirty);
    assert(im_panel_event(panel, FOURCC('h','T','M','T'), NULL));
    assert(!im.cancelling && !im.dirty);
}

static uintptr_t test_native(uintptr_t rva) {
    switch (rva) {
    case 0x2c06d3c: return (uintptr_t)xi_count;
    case 0x2c0885c: return (uintptr_t)xi_item;
    case 0x2ec1ec4: return (uintptr_t)xi_hidden;
    case 0x54a154: return (uintptr_t)xi_event;
    case 0x277958: return (uintptr_t)xi_roster;
    case 0x20c8d70: return (uintptr_t)xi_at;
    case 0x20c6d64: return (uintptr_t)xi_person;
    case 0x4453370: return (uintptr_t)xi_remove;
    case 0x20c6ef4: return (uintptr_t)xi_shape;
    case 0x20c6f1c: return (uintptr_t)xi_replace;
    case 0x442f548: return (uintptr_t)xi_equal;
    case 0x32072b0: return (uintptr_t)xi_team;
    case 0x2690e8: return (uintptr_t)xi_copy;
    case 0x495999c: return (uintptr_t)xi_allocate;
    case 0x2b7a680: return (uintptr_t)xi_notify;
    default: abort();
    }
}

static bool xi_allowed(uint32_t option, const void *position, uint64_t role,
                       const void *version, uint32_t *status) {
    assert(option && position && role && version == pe.match + 0x692);
    *status = 0;
    return true;
}

static int32_t *xi_reopen(void *game) {
    assert(!inmatch_active && !right_tactic && im_break.model && !im_model);
    right_game = game;
    right_tactic = calloc(1, 0x4b10);
    assert(right_tactic);
    *(uintptr_t **)right_tactic = copy_vt;
    *(void **)(pitches[1] + 0x610) = right_tactic;
    right_editable = inmatch_active = true;
    int32_t *xi = (int32_t *)((unsigned char *)right_tactic + 0x1388);
    for (int i = 0; i < IM_XI; ++i) xi[i] = -1;
    return xi;
}

static void test_external_xi(void) {
    unsigned char *image = calloc(1, 0x52a2e10), *source = calloc(1, 0x4b10);
    right_tactic = calloc(1, 0x4b10);
    assert(image && source && right_tactic);
    fm_image = (uintptr_t)image;
    uint32_t team[4] = {0, 0, 504}, game[48] = {[0x90/4] = 173729};
    void *human = team;
    void *reg[] = {NULL, NULL, NULL, &human, &human + 1};
    *(void **)(image + 0x525d400) = reg;
    *(void **)(image + 0x52a2e08) = game;
    *(uintptr_t *)source = fm_image + MATCH_TACTIC_VTABLE;
    *(uintptr_t *)(image + MATCH_TACTIC_VTABLE + 0x1e0) = (uintptr_t)xi_changes;
    *(uintptr_t *)panel = fm_image + MATCH_PANEL_VTABLE;
    *(uintptr_t *)overview = fm_image + OVERVIEW_VTABLE;
    *(uintptr_t *)(image + MATCH_PANEL_VTABLE + 0xe8) = (uintptr_t)xi_find;
    *(uintptr_t *)(image + OVERVIEW_VTABLE + 0xe8) = (uintptr_t)xi_find;
    *(uint32_t *)(overview + 0x5c) = FOURCC('t','a','c','c');
    *(void **)(overview + TI_TACTIC_OFFSET) = source;
    for (int i = 0; i < 2; ++i) {
        *(uintptr_t *)pitches[i] = fm_image + LEFT_PITCH_BASE_VTABLE;
        *(uint32_t *)(pitches[i] + 0x5c) = i ? NATIVE_RIGHT_PITCH : LEFT_PITCH;
        *(void **)(pitches[i] + 0x610) = i ? right_tactic : source;
    }
    copy_vt[0x38/8] = (uintptr_t)xi_acquire;
    copy_vt[0x40/8] = (uintptr_t)free;
    copy_vt[0x120/8] = (uintptr_t)xi_place;
    *(uintptr_t **)right_tactic = copy_vt;
    right_game = game;
    right_team = team;
    right_team_id = 504;
    right_editable = inmatch_active = true;
    pe_original = 1;
    char *log = NULL;
    size_t length = 0;
    pe_log = open_memstream(&log, &length);
    assert(pe_log);
    const uint32_t pos[] = {1,4,0x200010,8,0x100010,0x200080,0x100080,0x102000,256,0x202000,512};
    int32_t *left = (int32_t *)(source + 0x1388);
    int32_t *right = (int32_t *)((unsigned char *)right_tactic + 0x1388);
    for (int i = 0; i < IM_XI; ++i) {
        people_uid[i][3] = 100 + i;
        roster[i] = left[i] = i;
        right[i] = i ? IM_XI - i : 0;
        memcpy((unsigned char *)native_formation(right_tactic) + 0x38 + 0x48*i, pos+i, 4);
        memcpy((unsigned char *)native_formation(source) + 0x38 + 0x48*i, pos+i, 4);
    }
    /* Match the test save's implicit ML role for the incoming winger. */
    *(uint32_t *)((unsigned char *)native_formation(right_tactic) + 0x38 + 0x48) = 0x200;
    *(uint32_t *)((unsigned char *)native_formation(right_tactic) + 0x38 + 0x48*10) = 4;
    *(void **)(image + 0x525d400) = NULL;
    assert(inmatch_sync(source, true) == IM_CHANGED && im_model && im_publish_pending);
    *(void **)(image + 0x525d400) = reg;
    assert(inmatch_left_changed(source) && inmatch_sync(source, false) == IM_UNCHANGED);
    assert(pe.match_board && !im_publish_pending);
    /* Never evict the keeper for a partially constructed roster. */
    assert(native_starter(NULL, 0) == -1 && !native_player_uid(NULL, 1));
    roster[0] = 26;
    assert(inmatch_sync(source, false) == IM_FAILED && im_retry && right[0] == 0 && im_left[0] == 100);
    roster[0] = 0;
    assert(inmatch_sync(source, false) == IM_UNCHANGED && !im_retry);
    people_uid[11][3] = 83188780;
    people_uid[12][3] = 18106083;
    /* The original two roster rows keep the starters even after Apply. */
    left[15] = 11;
    left[13] = 12;
    roster[0] = 5;
    roster[5] = 0;
    assert(inmatch_sync(source, false) == IM_FAILED && im_retry && right[0] == 0 && right[6] == 5);
    roster[0] = 0;
    roster[5] = 5;
    assert(inmatch_sync(source, false) == IM_UNCHANGED && !im_retry);
    /* The left slots 5 and 10 belong to OOP slots 6 and 1. Remove
     * both, then fill 5 first. It must not take the lower numbered gap. */
    roster[5] = roster[10] = -1;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == -1 && right[1] == -1);
    assert(im_pairs.slot[5].departed == 105 && im_pairs.slot[5].right == 6);
    assert(im_pairs.slot[10].departed == 110 && im_pairs.slot[10].right == 1);
    roster[5] = 15;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 11 && right[1] == -1);
    assert(im_pairs.slot[5].departed == 105 && im_pairs.slot[5].incoming == 83188780);
    roster[10] = 13;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 11 && right[1] == 12);
    roster[5] = 5;
    roster[10] = 10;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 5 && right[1] == 10);
    /* Left drag, single change, then another single change. Follow the
     * departing player through the swap rather than his old IP index. */
    roster[5] = 10;
    roster[10] = 5;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 5 && right[1] == 10);
    roster[5] = 15;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[1] == 11 && right[6] == 5);
    roster[10] = 13;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[1] == 11 && right[6] == 12);
    roster[5] = 10;
    roster[10] = 5;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 5 && right[1] == 10);
    roster[5] = 5;
    roster[10] = 10;
    assert(inmatch_sync(source, false) == IM_CHANGED);
    /* Coalesced drag and substitution: 10 moved to 5, new player at 10. */
    roster[5] = 10;
    roster[10] = 15;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 11 && right[1] == 10);
    roster[5] = 5;
    roster[10] = 10;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 5 && right[1] == 10);
    /* A queued split is not a red card. Undo restores both vacancies,
     * including the one not filled yet, and the accepted permutation. */
    pending_native = true;
    roster[5] = roster[10] = -1;
    assert(inmatch_sync(source, false) == IM_CHANGED && im_waiting_native);
    roster[10] = 13;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[1] == 12 && right[6] == -1);
    assert(im.committed.uid[6] == 105 && pe.board.uid[1] == 110);
    roster[5] = 5;
    roster[10] = 10;
    im_restore(NULL, true);
    assert(right[6] == 5 && right[1] == 10 && !im_pending_xi() && !im_waiting_native);
    assert(!memcmp(&im_pairs, &im.committed.pairs, sizeof im_pairs));
    /* The user dragged OOP independently before replacing player 5. */
    im_edit(&im);
    right[1] = 5;
    right[6] = 10;
    roster[5] = 15;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[1] == 11 && right[6] == 10);
    roster[5] = 5;
    im_cancel(&im);
    im_restore(NULL, false);
    assert(right[6] == 5 && right[1] == 10 && !im.dirty && !im_pending_xi());
    pending_native = false;
    roster[5] = 15;
    roster[10] = 13;
    _Alignas(8) unsigned char card[0x1d8] = {0};
    *(void **)(card + 0x1b0) = source;
    card[0x1d1] = 5;
    card[0x1d2] = 15;
    TacticsRolePitch state = {.owner=source, .team=team, .positions={[5]=0x200400}};
    TacticsRoleSource origin;
    tactics_role_card_source(card, LEFT_PITCH, &state, &origin);
    assert(origin.key.slot == 6 && origin.player == 83188780 && origin.menu.count);
    assert(left[5] == 5 && left[10] == 10 && native_starter(source, 10) == 12);
    pending_native = true;
    assert(inmatch_left_changed(source) && inmatch_sync(source, false) == IM_CHANGED);
    assert(im.committed.left[5] == 105 && right[6] == 11 && right[1] == 12);
    /* Same XI, native commands now drained. This used to hit the fast path. */
    pending_native = false;
    assert(inmatch_left_changed(source) && inmatch_sync(source, false) == IM_UNCHANGED);
    assert(!inmatch_left_changed(source));
    Fm24TacticsRoleRecord winger = {.career=173729, .team=504, .slot=2, .phase=1,
                                     .position=0x200, .uid=18106083};
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(NATIVE_RIGHT_PITCH, 0x200, 2, 2);
    assert(menu.count && !fm24_tactics_role_lookup(&pe.roles, winger));
    assert(fm24_tactics_selection_override(&pe.roles, &menu, winger).role == menu.rows[0]);
    assert(!strcmp(fm27_roles[menu.rows[0]->role_index].key, "OPWideMidfielder"));
    PeSlot actors[IM_XI] = {0};
    for (int i = 0; i < IM_XI; ++i) {
        int j = i ? IM_XI - i : 0;
        uint32_t uid = people_uid[left[roster[i]]][3];
        actors[i].player = (PePtr)people_uid[left[roster[i]]];
        actors[i].uid = uid;
        assert(im.committed.left[i] == uid && im.committed.uid[j] == uid);
        assert(native_player_uid(im_model, j) == uid && pe.board.uid[j] == uid);
    }
    assert(pe_bind(actors) && !pe.pending && pe.right[5] == 6 && pe.right[10] == 1);
    /* Publish only on confirm, keeping the previous default on cancel.
     * Exercise the same pe_select as a solver build, not just the UI key. */
    pe.match = source;
    pe_human_match = source;
    pe_native.allowed = xi_allowed;
    memcpy(pe.slots, actors, sizeof actors);
    PeSnapshot selected;
    pe_select(&selected, 10, 0, 2, 2);
    assert(selected.role.key && !strcmp(selected.role.key, "OPWideMidfielder"));
    TacticsRoleSource oop = {.pitch=NATIVE_RIGHT_PITCH, .owner=right_tactic,
                             .key=winger, .player=winger.uid, .menu=menu};
    oop.key.uid = 0;
    Fm24PiSelection change = {.role=menu.rows[1]};
    assert(tactics_role_write(&oop, false, change, NULL) && im.dirty);
    xi_cancel(true);
    assert(fm24_tactics_selection_override(&tactics_roles, &menu, winger).role == menu.rows[0]);
    assert(tactics_role_write(&oop, false, change, NULL) && im.dirty);
    pe_select(&selected, 10, 0, 2, 2);
    assert(selected.role.key && !strcmp(selected.role.key, "OPWideMidfielder"));
    assert(im_commit() && !im.dirty);
    pe_select(&selected, 10, 0, 2, 2);
    assert(selected.role.key && !strcmp(selected.role.key, fm27_roles[change.role->role_index].key));
    pe_native.allowed = NULL;
    xi_cancel(false);
    xi_cancel(false);
    assert(right[6] == 11 && right[1] == 12 && !im.cancelling);
    /* Discard a real right-side swap, preserving both applied substitutes. */
    im_edit(&im);
    right[6] = 12;
    right[1] = 11;
    assert(tactics_role_write(&oop, true, (Fm24PiSelection){.role=menu.rows[0]}, NULL));
    assert(fm24_tactics_role_lookup(&tactics_roles, winger));
    refuse_once = true;
    im_restore(NULL, true);
    assert(im_restore_pending && im_retry && im.dirty && right[6] == 12 && right[1] == 11);
    assert(fm24_tactics_role_lookup(&tactics_roles, winger));
    assert(inmatch_sync(source, false) == IM_CHANGED && !im_restore_pending && !im_retry && !im.dirty);
    assert(!fm24_tactics_role_lookup(&tactics_roles, winger) && right[6] == 11 && right[1] == 12);
    im_edit(&im);
    right[6] = 12;
    right[1] = 11;
    xi_cancel(true);
    assert(right[6] == 11 && right[1] == 12);
    /* A failed placement cannot consume the notification or publish half an XI. */
    roster[5] = 5;
    roster[10] = 10;
    ImPairs saved_pairs = im_pairs;
    int32_t saved[IM_XI];
    memcpy(saved, right, sizeof saved);
    void *bound = right_tactic;
    refuse_all = true;
    assert(inmatch_sync(source, false) == IM_FAILED && im_retry && inmatch_left_changed(source));
    refuse_all = false;
    assert(!memcmp(saved, right, sizeof saved) && bound == right_tactic);
    refuse_live_nth = 2;
    assert(inmatch_sync(source, false) == IM_FAILED && im_retry && !refuse_live_nth);
    assert(!memcmp(saved, right, sizeof saved) && bound == right_tactic && !im_commit());
    assert(!memcmp(&im_pairs, &saved_pairs, sizeof saved_pairs));
    /* Preflight allocation and the later accepted-snapshot allocation. */
    Fm24TacticsRoleRecord *prior_roles = tactics_roles.rows;
    for (int n = 1; n <= 2; ++n) {
        fail_allocation_nth = n;
        assert(inmatch_sync(source, false) == IM_FAILED && im_retry && !fail_allocation_nth);
        assert(!memcmp(saved, right, sizeof saved) && bound == right_tactic);
        assert(!memcmp(&im_pairs, &saved_pairs, sizeof saved_pairs) && tactics_roles.rows == prior_roles);
    }
    assert(im_left[5] == 83188780 && pe.board.uid[1] == 18106083);
    assert(inmatch_sync(source, false) == IM_CHANGED && !inmatch_left_changed(source));
    /* An external pair during a dirty OOP edit rebases only the saved XI. */
    im_edit(&im);
    right[6] = 10;
    right[1] = 5;
    roster[5] = 15;
    roster[10] = 13;
    // Even with unrelated native commands, an exact playing XI is authoritative.
    pending_native = true;
    pe.match = source;
    pe.ready = true;
    memcpy(pe.slots, actors, sizeof actors);
    pe.slots[10].uid = 110;
    assert(!im_playing_xi(im.committed.left));
    assert(inmatch_sync(source, false) == IM_CHANGED && im.dirty && right[6] == 12 && right[1] == 11);
    assert(im.committed.left[10] == 110);
    pe.slots[10] = actors[10];
    assert(im_playing_xi(im_left));
    assert(inmatch_sync(source, false) == IM_UNCHANGED);
    pending_native = false;
    assert(native_player_uid(im_model, 6) == 83188780 && pe.board.uid[1] == 18106083);
    xi_cancel(true);
    assert(right[6] == 11 && right[1] == 12 && !im.dirty);
    /* A substituted player is sent off. FM may hide the card while
     * retaining the person in roster row 15. His OOP slot is six, not
     * five. The native pending count must not make Undo resurrect him. */
    *(uintptr_t *)(image + LEFT_PITCH_BASE_VTABLE + 0x208) = (uintptr_t)xi_cards;
    for (int i = 0; i < IM_XI; ++i) {
        *(uintptr_t *)field[i] = fm_image + LEFT_CARD_VTABLE;
        *(void **)(field[i] + 0x1b0) = source;
        field[i][0x1d1] = i;
        field[i][0x1d2] = roster[i];
        field[i][0x78] = 2;
    }
    field[5][0x78] = 0;
    pending_native = true;
    /* Undo the queued replacement on the other wing. The dismissed
     * player must already be absent from the accepted, reordered XI. */
    roster[10] = 10;
    assert(inmatch_sync(source, false) == IM_CHANGED && im_waiting_native);
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, false) == IM_CHANGED && im_waiting_native);
    assert(!im.committed.left[5] && !im.committed.uid[6] && !pe.board.uid[6]);
    assert(im.committed.left[10] == 18106083 && right[1] == 10);
    roster[10] = 13;
    im_restore(NULL, true);
    assert(right[6] == -1 && right[1] == 12 && !im_pending_xi());
    field[5][0x78] = 2;
    im_scan_pitch(pitches[0], source);
    pending_native = false;
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 11);
    field[5][0x78] = 0;
    pending_native = true;
    im_edit(&im);
    im_scan_pitch(pitches[0], source);
    assert(inmatch_left_changed(source) && inmatch_sync(source, false) == IM_CHANGED);
    assert(!im_left[5] && right[6] == -1 && left[15] == 11 && right[1] == 12);
    assert(im.dirty && !im.committed.uid[6] && !pe.board.uid[6]);
    xi_cancel(true);
    assert(right[6] == -1 && right[1] == 12 && im_left[5] == 0);
    roster[5] = -1;
    assert(native_starter(source, 5) == -1 && !native_player_uid(source, 5));
    assert(inmatch_sync(source, false) == IM_UNCHANGED && right[6] == -1);
    /* Another substitution with ten men: first queued, then fielded.
     * Unrelated commands remain pending throughout. */
    roster[10] = 10;
    pe.slots[5] = (PeSlot){0};
    pe.ready = true;
    assert(inmatch_sync(source, false) == IM_CHANGED && im_waiting_native);
    assert(!im.committed.uid[6] && im.committed.uid[1] == 18106083);
    pe.slots[10].uid = 110;
    assert(im_playing_xi(im_left));
    /* Another stream just solved, but the fielded XI is still published. */
    PeStream *fielded = pe_active;
    pe_active = &pe_streams[1];
    assert(im_playing_xi(im_left));
    fielded->published = NULL;
    assert(!im_playing_xi(im_left));
    fielded->published = source;
    pe_active = fielded;
    assert(inmatch_sync(source, false) == IM_UNCHANGED && !im_waiting_native);
    assert(!im.committed.uid[6] && im.committed.uid[1] == 110);
    assert(right[6] == -1 && right[1] == 10);
    pending_native = false;
    roster[10] = 13;
    roster[5] = 15;
    field[5][0x78] = 2;
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 11);

    /* FM can remove a widget altogether. A partial layout alone is
     * insufficient, but the matching ten-player snapshot confirms it. */
    memcpy(pe.slots, actors, sizeof actors);
    pe.ready = true;
    *(uintptr_t *)field[5] = 0;
    im_scan_pitch(pitches[0], source);
    assert(!inmatch_left_changed(source) && right[6] == 11);
    pe.slots[5] = (PeSlot){0};
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, false) == IM_CHANGED && !im_left[5] && right[6] == -1);
    assert(!im.committed.uid[6] && im.committed.uid[1] == 18106083);
    *(uintptr_t *)field[5] = fm_image + LEFT_CARD_VTABLE;
    pe.slots[5] = actors[5];
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, false) == IM_CHANGED && right[6] == 11);

    /* Return to the dressing room with pending substitutions and a
     * reordered right pitch. No aptt or cftt event is delivered. */
    pending_native = true;
    roster[5] = 5;
    roster[10] = 10;
    assert(inmatch_sync(source, false) == IM_CHANGED && im_waiting_native);
    right[1] = 5;
    right[6] = 10;
    im_edit(&im);
    im_leave_controller();
    assert(!inmatch_active && !right_tactic && im_break.model && !im_model);
    assert(pe.board.uid[1] == 105 && pe.board.uid[6] == 110);
    right = xi_reopen(game);
    pending_native = false;
    refuse_once = true;
    assert(inmatch_sync(source, true) == IM_FAILED && im_retry && im_break.model && !im_model);
    assert(inmatch_sync(source, false) == IM_CHANGED && !im_retry);
    assert(!im_break.model && im_model && !im.dirty);
    assert(right[1] == 5 && right[6] == 10 && im_left[5] == 105);
    assert(!im_pending_xi() && im.committed.uid[6] == 110);
    /* The dismissal precedes both DB availability and widget reconstruction.
     * A missing card on return must not reinsert the retained roster entry. */
    *(void **)(image + 0x525d400) = NULL;
    field[5][0x78] = 0;
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, false) == IM_CHANGED && im_publish_pending && right[1] == -1);
    im_leave_controller();
    right = xi_reopen(game);
    *(void **)(image + 0x525d400) = reg;
    *(uintptr_t *)field[5] = 0;
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, true) == IM_CHANGED && !im_publish_pending && !im_break.model);
    assert(!im_left[5] && !pe.board.uid[1] && right[1] == -1 && right[6] == 10);
    *(uintptr_t *)field[5] = fm_image + LEFT_CARD_VTABLE;
    field[5][0x78] = 2;
    im_scan_pitch(pitches[0], source);
    assert(inmatch_sync(source, false) == IM_CHANGED && right[1] == 5);
    left[5] = 5;
    left[10] = 10;
    /* Career: a separate OOP permutation and one deliberately empty
     * slot. Check single, double and a split remove/add notification. */
    *(uintptr_t *)source = fm_image + TACTIC_VTABLE;
    inmatch_active = false;
    for (int i = 1; i < IM_XI; ++i) right[i] = IM_XI - i;
    right[3] = -1;
    assert(!career_sync(source, true));
    assert(career_number(career_left[0], 31) == 31);
    assert(career_number(career_left[5], 8) == 8);
    left[5] = 11;
    refuse_once = true;
    assert(!career_sync(source, false) && right[6] == 5);
    assert(career_left_changed(source) && career_sync(source, false));
    assert(right[6] == 11 && right[3] == -1);
    assert(career_number(career_left[5], -1) == 0);
    assert(career_number(career_left[5], 27) == 27);
    left[5] = 5;
    left[10] = 12;
    assert(career_sync(source, false) && right[6] == 5 && right[1] == 12);
    left[5] = -1;
    assert(career_sync(source, false) && right[6] == -1);
    assert(career_number(career_left[0], -1) == 31);
    assert(!career_number(0, -1));
    left[5] = 11;
    assert(career_sync(source, false) && right[6] == 11 && right[3] == -1);
    left[5] = 12;
    left[10] = 11;
    assert(!career_sync(source, false) && right[6] == 11 && right[1] == 12);
    inmatch_clear();
    pe_publish(NULL, NULL, NULL);
    assert(!fclose(pe_log));
    pe_log = NULL;
    assert(length && strstr(log, "placed_ok=0") && strstr(log, "inferred=0") &&
           strstr(log, "im_left_changed=0 pending=0") && strstr(log, "im_left_changed=1 pending=1"));
    free(log);
    pe_original = fm_image = 0;
    right_team = NULL;
    free(source);
    free(image);
}

static bool mock_dirty(const void *source) {
    assert(source);
    return *(const bool *)source;
}

static void test_match_events(void) {
    const bool dirty = true, clean = false;
    int home, away;
    void *tactics[] = {NULL, &home, &away};
    assert(!im_prompt_matches(tactics, 0, 0x24e718));
    im_prompt_owner = &home;
    assert(im_prompt_matches(tactics, 0, 0x24e718));
    assert(!im_prompt_matches(tactics, 1, 0x24e718));
    assert(!im_prompt_matches(tactics, -1, 0x24e718));
    assert(!im_prompt_matches(tactics, 0, 0x24e714));
    im_prompt_owner = NULL;

    Fm24MatchDraft draft = {0};
    const uint32_t apply = FOURCC('a','p','t','t');
    assert(!im_local_apply(&draft, apply, &clean, mock_dirty));
    im_edit(&draft);
    im_cancel(&draft);
    assert(im_close(&draft, true) == IM_KEEP && draft.dirty);
    assert(!im_local_apply(&draft, FOURCC('c','f','t','t'), NULL, mock_dirty));
    assert(!im_local_apply(&draft, apply, &dirty, mock_dirty));
    assert(im_local_apply(&draft, apply, &clean, mock_dirty));
    assert(im_capture(&draft, &(Fm24MatchSnapshot){0}));
    assert(!draft.dirty && !draft.cancelling && !draft.await_close);
    assert(im_close(&draft, false) == IM_KEEP && im_close(&draft, true) == IM_KEEP);
}

static void test_role_roundtrips(const Fm24PhaseSave *save) {
    const uint32_t positions[] = {0x2000, 8, 0x800};
    const char *keys[] = {"SecondStriker", "FullBack", "OPWinger"};
    for (int n = 0; n < 3; ++n) {
        TacticsRoleSource source = {.pitch=n == 2 ? NATIVE_RIGHT_PITCH : LEFT_PITCH, .player=42,
            .key={.career=21, .team=13, .phase=n == 2, .slot=8, .position=positions[n]}};
        source.menu = fm24_tactics_role_menu(source.pitch, positions[n], 2, 1);
        const Fm27PositionRole *a = NULL, *b = source.menu.rows[1];
        for (size_t i = 0; i < source.menu.count; ++i)
            if (!strcmp(fm27_roles[source.menu.rows[i]->role_index].key, keys[n])) a = source.menu.rows[i];
        assert(a && b && a != b);
        Fm24PiSelection pi = {.role=a};
        if (!n) pi.instructions = (UINT64_C(1) << 1) | (UINT64_C(1) << 3);
        if (n == 2) {
            pi.instructions = UINT64_C(1) << FM24_PI_MARK_PLAYER;
            pi.marking_target = 7;
        }
        const bool personal = n != 1;
        Fm24TacticsRoleRecord key = source.key;
        key.uid = personal ? source.player : 0;
        assert(tactics_role_write(&source, personal, pi, save) && tactics_roles.count == 1);
        Fm24TacticsRoleRecord original = tactics_roles.rows[0];
        assert(tactics_role_choose(&source, personal, b, save));
        assert(tactics_roles.count == 1 && !tactics_roles.rows[0].instructions &&
               !tactics_roles.rows[0].marking_target);
        Fm24PiSelection other = {.role=b, .instructions=UINT64_C(1) << (n == 2 ? 30 : 2)};
        assert(tactics_role_write(&source, personal, other, save));
        Fm24TacticsRoleRecord wrong = key;
        ++wrong.uid;
        assert(!tactics_pi_recall(&source.menu, wrong, a).instructions);
        Fm24PhaseSave stale = {.path="different-save.fm"};
        assert(!tactics_role_choose(&source, personal, a, &stale));
        assert(tactics_roles.rows[0].instructions == other.instructions);
        Fm24PiSelection recalled = tactics_pi_recall(&source.menu, key, a);
        assert(recalled.instructions == pi.instructions && recalled.marking_target == pi.marking_target);
        assert(tactics_role_choose(&source, personal, a, save));
        assert(tactics_roles.count == 1 && !memcmp(tactics_roles.rows, &original, sizeof original));
        Fm24TacticsRoleStore disk = {0};
        char path[PATH_MAX];
        struct stat st;
        assert(fm24_tactics_role_path(save->path, path));
        assert(!stat(path, &st) && st.st_size == 8 + (off_t)sizeof original);
        assert(fm24_tactics_roles_load(save->path, &disk) && disk.count == 1 && !disk.history_count);
        assert(!memcmp(disk.rows, &original, sizeof original));
        fm24_tactics_role_dispose(&disk);
        /* Clearing A is intentional. The old A must not return, even after
         * restoring a saved draft containing B's inactive instructions. */
        assert(tactics_role_write(&source, personal, (Fm24PiSelection){.role=a}, save));
        Fm24MatchDraft draft = {0};
        assert(im_capture(&draft, &(Fm24MatchSnapshot){.roles=tactics_roles}));
        assert(tactics_role_choose(&source, personal, b, save));
        assert(tactics_roles.rows[0].instructions == other.instructions);
        assert(im_rollback(&draft, &tactics_roles, true));
        fm24_tactics_role_dispose(&draft.committed.roles);
        assert(tactics_role_choose(&source, personal, b, save));
        assert(tactics_roles.rows[0].instructions == other.instructions);
        assert(tactics_role_choose(&source, personal, a, save));
        assert(tactics_roles.count == 1 && !tactics_roles.rows[0].instructions);
        fm24_tactics_role_dispose(&tactics_roles);
        /* Returning to the implicit slot or inherited player default should
         * leave neither a personal row nor a spurious position default. */
        const Fm27PositionRole *first = source.menu.rows[0];
        assert(tactics_role_choose(&source, personal, first, save) && !tactics_roles.count);
        assert(tactics_role_choose(&source, personal, b, save) && tactics_roles.count == 1);
        assert(tactics_role_choose(&source, personal, first, save) && !tactics_roles.count);
        assert(fm24_tactics_roles_load(save->path, &disk) && !disk.count);
        assert(!stat(path, &st) && st.st_size == 8);
        fm24_tactics_role_dispose(&disk);
        if (!n) {
            /* A player's inherited instructions must stay on the position.
             * Changing this player's role twice must not pin a personal row. */
            assert(tactics_role_write(&source, false, pi, save));
            assert(tactics_role_choose(&source, true, b, save) && tactics_roles.count == 2);
            assert(tactics_role_choose(&source, true, a, save) && tactics_roles.count == 1);
            assert(!fm24_tactics_role_lookup(&tactics_roles, key));
            assert(tactics_roles.rows[0].instructions == pi.instructions);
            assert(tactics_role_choose(&source, true, b, save));
            assert(tactics_role_write(&source, true, other, save));
            assert(tactics_role_choose(&source, true, a, save));
            assert(tactics_role_choose(&source, true, b, save));
            assert(tactics_roles.rows[1].instructions == other.instructions);
            assert(tactics_role_write(&source, true, (Fm24PiSelection){0}, save));
            assert(tactics_roles.count == 1 && !tactics_pi_recall(&source.menu, key, b).instructions);
        }
        fm24_tactics_role_dispose(&tactics_roles);
    }
}

int main(void) {
    test_match_events();
    test_external_xi();
    char directory[] = "./fmpro-test-match.XXXXXXXX";
    assert(mkdtemp(directory));
    Fm24PhaseSave career = {.career=21, .team=13};
    snprintf(career.path, sizeof career.path, "%s/test.fm", directory);
    char path[PATH_MAX];
    assert(fm24_tactics_role_path(career.path, path));
    tactics_roles_save = career;
    test_role_roundtrips(&career);
    TacticsRoleSource source = {.pitch=LEFT_PITCH, .player=42,
        .key={.career=21, .team=13, .phase=0, .slot=8, .position=0x1000}};
    source.menu = fm24_tactics_role_menu(LEFT_PITCH, 0x1000, 2, 1);
    assert(source.menu.count >= 2);
    Fm24PiSelection selection = {.role=source.menu.rows[0]};
    assert(tactics_role_write(&source, false, selection, &career));
    assert(tactics_roles.count == 1 && !access(path, F_OK));
    Fm24MatchSnapshot baseline = {.roles=tactics_roles};
    assert(im_capture(&im, &baseline));

    inmatch_active = right_editable = true;
    im_model = &baseline; /* only the non-null check is reached */
    uintptr_t owner = MATCH_TACTIC_VTABLE;
    assert(match_owner(&owner));
    right_tactic = &owner;
    Fm24TiContext ti;
    assert(!ti_active_context(right_tactic, &ti));
    right_save_has_state = true;
    right_tactic_changed();
    assert(im.dirty && !right_save_dirty && !right_save_queued);
    save_right_tactic();
    tactics_roles_update_save();
    selection.role = source.menu.rows[1];
    assert(tactics_role_write(&source, true, selection, &career));
    assert(tactics_roles.count == 2 && !tactics_roles_pending);
    /* A default (uid=0) works for any substitute. A personal override
     * takes precedence, stays in RAM and disappears with the draft. */
    uint32_t old[IM_XI] = {[7] = 42}, sub[IM_XI] = {[7] = 84};
    Fm24TacticsRoleRecord incoming = source.key;
    incoming.uid = sub[7];
    assert(fm24_tactics_selection_override(&tactics_roles, &source.menu, incoming).role ==
           source.menu.rows[0]);
    assert(im_inherit_slot(&tactics_roles, incoming, old, sub));
    assert(fm24_tactics_selection_override(&tactics_roles, &source.menu, incoming).role ==
           source.menu.rows[1]);
    tactics_roles_pending = tactics_roles_can_write = true;
    tactics_roles_sync_save(&career);
    Fm24TacticsRoleStore disk = {0};
    assert(fm24_tactics_roles_load(career.path, &disk) && disk.count == 1);
    assert(!memcmp(disk.rows, im.committed.roles.rows, sizeof *disk.rows));
    assert(im_rollback(&im, &tactics_roles, true) && tactics_roles.count == 1);
    assert(!fm24_tactics_role_lookup(&tactics_roles, incoming));
    assert(fm24_tactics_selection_override(&tactics_roles, &source.menu, incoming).role ==
           source.menu.rows[0]);
    im_model = right_tactic = NULL;
    inmatch_clear();
    assert(!inmatch_active && !tactics_roles_pending && !tactics_roles.count);
    assert(fm24_tactics_roles_load(career.path, &tactics_roles));
    assert(tactics_role_write(&source, true, selection, &career));
    assert(fm24_tactics_roles_load(career.path, &disk) && disk.count == 2);
    fm24_tactics_role_dispose(&disk);
    fm24_tactics_role_dispose(&tactics_roles);
    assert(!unlink(path) && !rmdir(directory));
    return 0;
}
