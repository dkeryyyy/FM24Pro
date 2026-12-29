#ifndef FMPRO_FM24_PHASE_ENGINE_H
#define FMPRO_FM24_PHASE_ENGINE_H

#include "fm24_phase_calibration.h"
#include "fm24_phase_attack.h"
#include "fm24_phase_defence.h"
#include "fm24_phase_allocation.h"
#include "fm24_phase_lanes.h"
#include "fm24_phase_coordination.h"
#include "fm24_phase_expressive.h"
#include "fm24_tactics_roles.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PE_XI=11 };
typedef struct {
    uint32_t uid[PE_XI], position[PE_XI], career, team;
} PeBoard;

typedef struct {
    uint64_t c_role, b_role, bits;
    uint32_t c, b, role_id, duty_id;
    uint32_t personal, direct, press, mentality, risk;
    uint32_t mark_position;
    uint8_t mark_player;
} PeWork;

typedef struct {
    PeWork work;
    unsigned char d[16];
    uint64_t pi, manual, source_role; /* filtered FM24, explicit FM27, single source bit */
    uint32_t target;
    PeRole role; /* NULL key means keep this phase's native identity and PI */
} PeSnapshot;
typedef struct PeRevision {
    struct PeRevision *previous;
    PeBoard board;
    Fm24TacticsRoleStore roles;
    uint32_t from;
    bool wait_xi, match_board;
} PeRevision;

/* One serial offline timeline, using only caller-provided value tokens. */
typedef struct { uint32_t uid,player,ip; uint64_t word,pi; } PeSlot;
typedef struct {
    const PeRevision *revision;
    PeBoard board;
    Fm24TacticsRoleStore roles;
    bool match_board,board_changed,ready,bound,pending;
    const Fm27PositionRole *ai_roles[PE_XI];
    uint32_t ai_manager_uid;
    unsigned right[PE_XI];
    uint32_t oop[PE_XI];
    PeSlot slots[PE_XI];
    struct { bool valid; PeSlot slots[PE_XI]; PeWork states[2][PE_XI]; uint32_t special[2][PE_XI]; } full;
    PeWork states[2][PE_XI]; uint32_t special[2][PE_XI];
    unsigned returns;
} PeState;
static PeState pe;
static uint32_t pe_db_team;
static pthread_mutex_t pe_lock = PTHREAD_MUTEX_INITIALIZER;
static bool pe_position(uint32_t mask, int slot) {
    if (!slot) return mask == 1;
    const uint32_t base = mask & 0x1fffc;
    return base && !(base & (base - 1)) && !(mask & ~0x71fffcu) &&
           (mask & 0x300000) != 0x300000;
}

static bool pe_valid_xi(const uint32_t uid[PE_XI], bool match) {
    unsigned vacancies = 0;
    for (int i = 0; i < PE_XI; ++i) {
        if (uid[i] == UINT32_MAX || (!uid[i] && (!match || !i || ++vacancies > 4))) return false;
        for (int j = 0; j < i; ++j)
            if (uid[i] && uid[j] == uid[i]) return false;
    }
    return true;
}

static bool pe_validate_board(const PeBoard *board, bool match) {
    if (!board || !pe_valid_xi(board->uid, match)) return false;
    for (int i = 0; i < PE_XI; ++i) {
        if (!pe_position(board->position[i], i)) return false;
        for (int j = 0; j < i; ++j)
            if (board->position[j] == board->position[i]) return false;
    }
    return true;
}

static inline bool pe_valid_board(const PeBoard *board) {
    return pe_validate_board(board, false);
}
static inline void pe_keep_reserved(PeWork *wanted, const PeWork *before) {
    const uint64_t reserved = UINT64_C(15) << 50;
    wanted->bits = (wanted->bits & ~reserved) | (before->bits & reserved);
}
static void pe_use_revision(PeState *state, const PeRevision *r) {
    if (state->revision == r) return;
    if (!r || memcmp(state->board.uid, r->board.uid, sizeof state->board.uid)) {
        state->oop[0] = 0;
    } else if (state->oop[0]) {
        for (int i = 0; i < PE_XI; ++i)
            state->oop[i] = r->board.position[state->right[i]];
    }
    state->revision = r;
    state->board = r ? r->board : (PeBoard){0};
    state->roles = r ? r->roles : (Fm24TacticsRoleStore){0};
    state->match_board = r && r->match_board;
    state->board_changed = true;
    state->ready = false;
}

#include "../../../src/host/fm24/fm24_phase_history.h"

static void pe_dispose_histories(void) {
    pthread_mutex_lock(&pe_lock);
    pe = (PeState){0};
    pe_db_team = 0;
    pe_clear_histories();
    pthread_mutex_unlock(&pe_lock);
}

static bool publish_values(uint32_t db,const PeBoard *board,const Fm24TacticsRoleStore *roles,bool match_board){
    if (roles && (roles->count > SIZE_MAX / sizeof *roles->rows || (roles->count && !roles->rows))) return false;
    pthread_mutex_lock(&pe_lock);
    bool valid = db && board && pe_validate_board(board, match_board);
    if (match_board && (!valid || (pe_db_team && db != pe_db_team))) {
        pthread_mutex_unlock(&pe_lock);
        return false;
    }
    if (!valid) db = 0;
    size_t count = db && roles ? roles->count : 0;
    size_t bytes = count * sizeof(Fm24TacticsRoleRecord);
    PeRevision *old = pe_latest;
    if (db && db == pe_db_team && old && !memcmp(&old->board, board, sizeof *board) &&
        count == old->roles.count && (!count || !memcmp(old->roles.rows, roles->rows, bytes)) &&
        (match_board || (!old->match_board && !pe_live.key.career))) {
        /* A career re-publication after play must close the old fixture
         * even when the user kept the original XI throughout. */
        pthread_mutex_unlock(&pe_lock);
        return true;
    }
    PeRevision *next = db ? calloc(1, sizeof *next) : NULL;
    if (db) {
        if (!next || (count && !(next->roles.rows = malloc(bytes)))) {
            free(next);
            pthread_mutex_unlock(&pe_lock);
            return false;
        }
        if (count) memcpy(next->roles.rows, roles->rows, bytes);
        next->roles.count = count;
        next->board = *board;
        next->match_board = match_board;
    }
    bool reset = !db || db != pe_db_team ||
                 (!match_board && old && (old->match_board || pe_live.key.career));
    if (reset) {
        pe = (PeState){0};
        pe_archive();
        old = NULL;
    }
    if (match_board && old && !reset && pe_frontier) {
        /* An accepted roster only takes effect when FM fields it. A
         * purely local OOP edit cannot rewrite already simulated play. */
        next->previous = old;
        next->from = pe_frontier == UINT32_MAX ? UINT32_MAX : pe_frontier + 1;
        /* Several edits may be confirmed before the next dead ball.
         * A draft which has never reached the pitch has no history. */
        if (old->wait_xi) {
            next->previous = old->previous;
            old->previous = NULL;
        }
        next->wait_xi = !pe_same_xi(next->previous->board.uid, board->uid);
    }

    if (!next || !next->previous) pe_use_revision(&pe,next);
    if (old && old->wait_xi && pe.revision==old && next && next->previous)
        pe_use_revision(&pe,next->previous);
    if (!next || next->previous != old) pe_free_revisions(old);
    if (reset || !match_board) pe_frontier = 0;
    pe_latest = next;
    pe_db_team = db;
    pthread_mutex_unlock(&pe_lock);
    return true;
}
/* The value-only adapter receives a stable, nonzero fixture token from
 * its caller. A lookup borrows role rows until the next publication. */
static bool pe_at_tick(uint32_t fixture, uint32_t tick, const PeSlot slots[PE_XI]) {
    PeRevision *r = pe_latest;
    if (!r || !fixture) return false;
    PeFixture key = {.career=r->board.career, .team=r->board.team, .opening=fixture};
    PeHistory *history = pe_find_history(&key);
    if (history) {
        const PeRevision *saved = pe_revision_at(history->latest, tick);
        if (!pe_fielded(saved, slots)) return false;
        history->used = ++pe_sequence;
        pe_use_revision(&pe, saved);
        return true;
    }
    if (pe_live.key.career && memcmp(&key, &pe_live.key, sizeof key)) return false;
    if (tick >= pe_frontier) {
        pe_live.key = key;
        pe_frontier = tick;
        if (r->wait_xi && pe_fielded(r, slots)) {
            r->from = tick;
            r->wait_xi = false;
        }
    }
    pe_use_revision(&pe, pe_revision_at(r, tick));
    return true;
}

static bool pe_bind(const PeSlot slots[PE_XI]) {
    unsigned next[PE_XI], used = 0, missing = 0;
    for (unsigned i = 0; i < PE_XI; ++i) {
        next[i] = PE_XI;
        if (!slots[i].player) {
            if (!i) return false;
            unsigned j = 1;
            while (j < PE_XI && (pe.board.uid[j] || (used & (1u << j)))) ++j;
            if (j == PE_XI) ++missing;
            else {
                used |= 1u << j;
                next[i] = j;
            }
            continue;
        }
        uint32_t uid = slots[i].uid;
        if (!uid || uid == UINT32_MAX) return false;
        for (unsigned k = 0; k < i; ++k)
            if (slots[k].player && slots[k].uid == uid) return false;
        unsigned j = 0;
        while (j < PE_XI && pe.board.uid[j] != uid) ++j;
        if (j == PE_XI) {
            ++missing;
            continue;
        }
        if ((used & (1u << j)) || ((!i) != (!j))) return false;
        used |= 1u << j;
        next[i] = j;
    }
    /* An unrelated career XI is not evidence of pending substitutions. */
    if (missing > 1 && !pe.bound && !pe.match_board) return false;
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < PE_XI; ++i) {
            if (next[i] != PE_XI) continue;
            unsigned j = pe.bound ? pe.right[i] : i;
            if (pass) {
                j = i ? 1 : 0;
                while (j < PE_XI && (used & (1u << j))) ++j;
            }
            if (j >= PE_XI || ((!i) != (!j)) || (used & (1u << j))) continue;
            next[i] = j;
            used |= 1u << j;
        }
    }
    if (used != (1u << PE_XI) - 1 || next[0] || pe.board.position[0] != 1) return false;
    memcpy(pe.right, next, sizeof next);
    for (int i = 0; i < PE_XI; ++i) pe.oop[i] = pe.board.position[next[i]];
    pe.bound = true;
    pe.pending = missing && pe.match_board;
    return true;
}

static bool pe_bind_values(uint32_t fixture, uint32_t tick, const PeSlot slots[PE_XI]) {
    pthread_mutex_lock(&pe_lock);
    bool ok = pe_at_tick(fixture, tick, slots) && pe_bind(slots);
    pthread_mutex_unlock(&pe_lock);
    return ok;
}
static uint64_t pe_translate_pi(uint64_t manual, uint64_t hints) {
    uint64_t mask = manual & (PE_BIT(36)-2);
    if (!(mask & (PE_BIT(22)|PE_BIT(23)))) {
        if (manual & PE_BIT(41)) mask |= PE_BIT(22);
        else if (manual & PE_BIT(42)) mask |= PE_BIT(23);
    }
    for (uint64_t bits = mask; bits; bits &= bits-1)
        hints &= ~fm24_tactics_instruction_group(__builtin_ctzll(bits));
    return mask | hints;
}
static bool pe_returning_xi(PeState *state, const PeSlot slots[PE_XI], bool reset) {
    if (reset || !state->ready) {
        state->full.valid = false;
        return false;
    }
    const PeSlot *base = state->full.valid ? state->full.slots : state->slots;
    bool missing = false;
    for (int i = 0; i < PE_XI; ++i) {
        const PeSlot *a = &slots[i], *b = &base[i];
        if (!b->player || a->word != b->word || a->ip != b->ip || a->pi != b->pi ||
            (a->player && (a->player != b->player || a->uid != b->uid))) {
            state->full.valid = false;
            return false;
        }
        missing |= !a->player;
    }
    if (missing && !state->full.valid) {
        memcpy(state->full.slots, state->slots, sizeof state->slots);
        memcpy(state->full.states, state->states, sizeof state->states);
        memcpy(state->full.special, state->special, sizeof state->special);
        state->full.valid = true;
    } else if (!missing && state->full.valid) {
        memcpy(state->states, state->full.states, sizeof state->states);
        memcpy(state->special, state->full.special, sizeof state->special);
        state->full.valid = false;
        ++state->returns;
        return true;
    }
    return false;
}

#include "fm24_ai_tactics.h"
/* A resolved AI default is an input. Never infer an absent manager template. */
static const Fm27PositionRole *ai_choice(uint32_t pos,const char *key,unsigned centre,
                                         unsigned dms,const char *fallback){
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, pos, centre, dms);
    const Fm27PositionRole *choice = NULL;
    for (size_t j = 0; j < menu.count; ++j) {
        const Fm27PositionRole *entry = menu.rows[j];
        const Fm27Role *role = &fm27_roles[entry->role_index];
        if (role->phase != FM27_OUT_OF_POSSESSION) continue;
        if (key && !strcmp(role->key, key)) return entry;
        if (fallback && !strcmp(role->key, fallback)) choice = entry;
    }
    return choice;
}

static bool ai_pair(PeState *state,const PeSlot slots[PE_XI],uint32_t team_id,
                    uint32_t manager_uid,const uint32_t shape[PE_XI],
                    const Fm24AiTactics *input,const char *const fallback[PE_XI],
                    unsigned centre,unsigned dms){
    if(!state||!input||!team_id||!shape||!slots||centre>11||dms>11)return false;
    const Fm24AiTactics tactics=*input;
    PeBoard board = {.team=team_id};
    memcpy(board.position,shape,sizeof board.position);
    unsigned right[PE_XI], used = 0;
    const Fm27PositionRole *roles[PE_XI];
    for (unsigned i = 0; i < PE_XI; ++i) {
        const Fm24AiSlot *slot = &tactics.out_of_possession.slots[i];
        unsigned j = 0;
        while (j < PE_XI && board.position[j] != slot->position) ++j;
        if (j == PE_XI || !pe_position(slot->position, i) || (!i != !j) || (used & (1u << j)))
            return false;

        if(!memchr(slot->role_key,0,sizeof slot->role_key))return false;
        roles[j]=ai_choice(slot->position,slot->role_key,centre,dms,fallback?fallback[i]:NULL);
        if (!roles[j]) return false;
        right[i] = j;
        used |= 1u << j;
        board.uid[j] = slots[i].uid;
    }

    if(!pe_validate_board(&board,true))return false;
    state->board = board;
    memcpy(state->ai_roles, roles, sizeof roles);
    memcpy(state->right, right, sizeof right);
    for (int i = 0; i < PE_XI; ++i) state->oop[i] = board.position[right[i]];
    state->bound = true;
    state->ai_manager_uid = manager_uid;

    memcpy(state->slots,slots,sizeof state->slots);
    return true;
}
static void choose_values(const PeState *state,PeSnapshot *v,int i,int phase,
                          unsigned centre,unsigned dms,bool ai,uint64_t allowed_pi){
    const PeSlot *s = &state->slots[i];
    uint32_t pos = phase ? s->ip : state->oop[i];
    *v = (PeSnapshot){.pi = s->pi, .work = {
        .c = pos, .b = pos, .c_role = s->word, .b_role = s->word
    }};
    Fm24PiSelection sel = {0};

    if(ai){
        /* FM24 owns the live IP tactic. Only project the paired OOP role. */
        if (phase) return;
        sel.role = state->ai_roles[state->right[i]];
    } else {
        Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(
            phase ? FM24_ROLE_LEFT_PITCH : FM24_ROLE_RIGHT_PITCH, pos, centre, dms);
        Fm24TacticsRoleRecord key = {.career = state->board.career, .team = state->board.team,
            .phase = !phase, .slot = (phase ? (unsigned)i : state->right[i]) + 1,
            .position = pos, .uid = s->uid};
        sel = fm24_tactics_selection_override(&state->roles, &menu, key);
        /* Human players only. A vacant slot has no displayed role. */
        if (s->uid && s->uid != UINT32_MAX)
            sel = fm24_tactics_selection_default(&menu, sel);
    }
    if (!sel.role) return;
    PeRole r = pe_role(fm27_roles[sel.role->role_index].key, pos);
    if (!r.key || (r.role_bit == 0 && i)) return;
    v->role = r;
    v->manual = sel.instructions;
    v->source_role = fm27_roles[sel.role->role_index].role_id;
    uint64_t word = PE_BIT(r.role_bit) | PE_BIT(r.duty_bit);
    v->work.c_role = v->work.b_role = word;
    v->work.role_id = r.role_id;
    v->work.duty_id = r.duty_id;
    v->target = sel.marking_target;
    v->pi = 0;
    /* Locked instructions are supplied by FM24's own role rules. */
    uint64_t pi = pe_translate_pi(sel.instructions, r.extra_pi_mask);

    v->pi = pi & allowed_pi;
}
typedef struct {uint32_t playmaker,halfback,dlp,left_iwb,right_iwb;} SpecialChoice;
/* IDs supplied by the same snapshot. wide_filter is an explicit rule choice. */
static SpecialChoice select_special(const PeWork work[PE_XI],const uint32_t players[PE_XI],bool wide_filter){
    SpecialChoice r={0};
    bool wide_left = false, wide_right = false, dml = false, dmr = false;
    for (int i = 0; i < PE_XI; ++i) {
        const PeWork *w=&work[i];
        uint32_t p=players[i];
        uint64_t role = w->b_role;
        if (p) {
            if (role & UINT64_C(0x488800028000)) r.playmaker = p;
            if (!r.halfback && (role & PE_BIT(35))) r.halfback = p;
            if (!r.dlp && (role & PE_BIT(15))) r.dlp = p;
            wide_left |= w->b == 0x200 || w->b == 0x1000;
            wide_right |= w->b == 0x100 || w->b == 0x800;
            dml |= w->b == 0x100080;
            dmr |= w->b == 0x200080;
        }
        if (role & PE_BIT(44)) {
            if (w->b & 0x11248) r.left_iwb = p;
            if (w->b & 0x8924) r.right_iwb = p;
        }
    }
    if(wide_filter){
        if (dml || !wide_left) r.left_iwb = 0;
        if (dmr || !wide_right) r.right_iwb = 0;
    }
    return r;
}
static bool valid_role_duty(const PeWork *w){
        uint64_t role = w->b_role & PE_ROLE_BITS, duty = w->b_role & PE_DUTY_BITS;
        if (!role || (role & (role-1)) || !duty || (duty & (duty-1)) ||
            (role | duty) != w->b_role) return false;
    return true;
}
static PeAllocationInput phase_side_bias(PeAllocationInput input,const unsigned a[11],const unsigned b[11]){
    for(unsigned i=1;i<11;i++){
        uint32_t first=a[i],second=b[i];
        if (input.pos[i] == PE_AM_LINE) {
            if (first && second && first <= 20 && second <= 20) {
                input.side_known |= 1u << i;
                if (second < first) input.lean_left |= 1u << i;
            }
        }
    }
    return input;
}
#endif
