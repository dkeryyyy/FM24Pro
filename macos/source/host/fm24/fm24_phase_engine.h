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
#include "fm24_prematch_briefing_native.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_vm.h>
#endif

/* FM24 24.4.2 arm64. Solver phase (0 OOP, 1 IP) is the inverse of
 * FMPRROL1 phase. Live edits are scoped under pe_lock. */
enum { PE_XI = 11, PE_ROSTER = 26, PE_C = 0x16f8, PE_B = 0x1740,
       PE_TACTIC = 0x1420, PE_SLOT = 0x1450, PE_D = 0x1770, PE_ACTOR_SIZE = 0x1868 };
enum { PE_HUMAN, PE_AI, PE_SIDES };
enum { PE_SOLVE, PE_DECIDE, PE_TARGET, PE_PRESS, PE_PASS, PE_ADVANCE, PE_BRIDGE, PE_SITES };
typedef unsigned char *PePtr;
typedef void (*PeSolver)(PePtr, const void *, void *, uint32_t, uint32_t);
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

typedef struct {
    PePtr player;
    uint32_t uid, ip;
    uint64_t word, pi;
} PeSlot;

typedef struct {
    PePtr playmaker, halfback, dlp, left_iwb, right_iwb;
} PeSpecial;

typedef struct {
    PeSpecial roles;
    uint32_t tick;
    uint8_t count;
} PeManagerCache;

typedef struct {
    unsigned char instructions[16], mode[2], version[4], rules[4];
} PeInputs;

/* Instant Result runs another copy from kickoff. Each change owns only
 * scalar tactics and its role rows, never actors or UI objects. All
 * accesses, including the first native tick of a substitution, use pe_lock. */
typedef struct PeRevision {
    struct PeRevision *previous;
    PeBoard board;
    Fm24TacticsRoleStore roles;
    uint32_t from;
    bool wait_xi, match_board;
} PeRevision;
/* Stable across the live, presentation and report copies. No borrowed FM
 * addresses in a history. The role catalogue itself is static. */
typedef struct {
    uint32_t career, team, day, home, away, seed;
    uint32_t detached_xi[PE_XI];
} PeFixture;

typedef struct PeAiRevision {
    struct PeAiRevision *previous;
    uint32_t from, manager, position[PE_XI];
    unsigned right[PE_XI];
    const Fm27PositionRole *roles[PE_XI];
} PeAiRevision;

typedef struct {
    PeFixture key;
    PeRevision *latest;
    PeAiRevision *opponent;
    uint64_t used;
    bool opening, registered; /* disk eligibility only, never used to choose a projection */
} PeHistory;

enum { PE_HISTORY = 32 };
static PeHistory pe_live, pe_history[PE_HISTORY];
#define pe_latest (pe_live.latest)
static uint32_t pe_frontier;

typedef struct {
    const PeRevision *revision;
    PeBoard board;
    Fm24TacticsRoleStore roles; /* immutable rows shared by this publication, never borrowed from widgets */
    PePtr match, team, opponent, manager, verified[PE_ROSTER];
    uint32_t tick, oop[PE_XI];
    unsigned right[PE_XI];
    /* AI selections are immutable catalogue entries keyed by OOP slot,
     * independent of the current occupant and of the player's role store. */
    const Fm27PositionRole *ai_roles[PE_XI];
    const PeAiRevision *ai_revision;
    uint32_t ai_manager_uid, ai_checked_tick;
    PePtr ai_db;
    bool bound, pending, match_board;
    PeSlot slots[PE_XI];
    PeInputs team_inputs;
    PeSpecial special[2];
    /* An injury can briefly remove a player without changing the tactic.
     * Keep one complete XI, never dereference its saved player addresses. */
    struct {
        bool valid;
        PeSlot slots[PE_XI];
        PeSnapshot states[2][PE_XI];
        PeSpecial special[2];
    } full;
    PeLanes lanes[2];
    bool lanes_ready;
    uint64_t lane_checked, lane_changes;
    uint64_t returns, allocations;
    PeAllocation plan;
    uint32_t plan_tick;
    unsigned char plan_direction;
    bool plan_valid, has_allocation;
    PeShapeClock shape;
    uint64_t held_shape, cover_stops, keeper_scales, bpg_scales;
    bool board_changed, match_changed, rewound;
    uint64_t match_builds, manager_builds, slot_builds, header_builds, board_builds;
    uint64_t rewinds, rewind_builds, manager_checked;
    PeSnapshot states[2][PE_XI];
    bool ready;
    uint64_t calls[2], swapped, checked, errors, builds, sites[PE_SITES], nested, pi_hits, magnets;
    uint64_t samples[PE_XI][2], keeper_checked, behavior_pi, behavior_line, behavior_outlet, channels, wings;
} PeState;

typedef struct PeScope {
    struct PeScope *parent, *root;
    unsigned side;
    PePtr team;
    PePtr solver; /* primary OOP solve only */
    PePtr moving; /* player whose native position lookup has not returned */
    PeWork before[PE_XI];
    int phase;
    unsigned changed;
    bool manager_saved, keeper;
    PeManagerCache cache;
    PeLanes lanes;
    bool lanes_saved;
    PePtr press_actor;
} PeScope;

typedef struct {
    void (*generate)(PePtr);
    void (*convert)(PePtr);
    bool (*allowed)(uint32_t, const void *, uint64_t, const void *, uint32_t *);
    uint32_t (*decode)(uint64_t);
} PeNative;

static PeNative pe_native;
/* FM alternates a look-ahead simulation and presentation copies, even
 * between two calls on the same tick. Each live match owns BOTH sides.
 * Only live caller data and the DB key are read before acquiring pe_lock.
 * Cached native addresses are identities, never dereferenced on eviction. */
enum { PE_STREAMS = 4 };
typedef struct {
    PeState sides[PE_SIDES];
    _Atomic(PePtr) published;
    uint64_t used;
    PePtr payload;
    PeFixture key;
    uint32_t today;
    PeHistory *replay;
    /* Uncached reports still run the regular solver with the career
     * publication. They cannot consume or confirm another fixture's edits. */
    bool baseline;
    /* A live restart can field an XI behind the speculative frontier.
     * This observation belongs to this stream until live confirmation. */
    PeRevision observed;
    bool restart;
} PeStream;
static PeStream pe_streams[PE_STREAMS], *pe_active = pe_streams;
static uint64_t pe_sequence;
static bool pe_read_only(const PeStream *stream) {
    return stream->replay || stream->baseline;
}
static _Atomic(PePtr) pe_db_team;
#define pe_side (pe_active->sides)
#define pe_human_match (pe_active->published)
static pthread_mutex_t pe_lock = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local PeScope *pe_scope;
/* Unscoped board and in-match adapters always refer to the human. During
 * a swap every decision callback follows the same thread's owning scope.
 * Collection and building run before the swap and pass their side explicitly. */
#define pe (pe_side[pe_scope ? pe_scope->side : PE_HUMAN])

static uintptr_t pe_original;
static FILE *pe_log;
static bool pe_enabled;
static uint32_t pe_sample_uid;

static inline PePtr pe_ptr(const void *base, size_t off) {
    PePtr p;
    memcpy(&p, (const unsigned char *)base + off, sizeof p);
    return p;
}

static inline uint32_t pe_word(const void *base, size_t off) {
    uint32_t v;
    memcpy(&v, (const unsigned char *)base + off, sizeof v);
    return v;
}

static inline bool pe_address(PePtr p) {
    return (uintptr_t)p >= 0x10000 && !((uintptr_t)p & 7) &&
           (uintptr_t)p < UINTPTR_MAX - 0x2000;
}

/* Only on a new roster pointer. Avoid per-solve VM queries. */
static bool pe_writable_actor(PePtr p) {
    if (!pe_address(p)) return false;
#ifdef __APPLE__
    for (uintptr_t pos = (uintptr_t)p; pos < (uintptr_t)p + PE_ACTOR_SIZE;) {
        mach_vm_address_t addr = pos;
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t n = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t obj = MACH_PORT_NULL;
        kern_return_t kr = mach_vm_region(mach_task_self(), &addr, &size, VM_REGION_BASIC_INFO_64,
                                         (vm_region_info_t)&info, &n, &obj);
        if (obj) mach_port_deallocate(mach_task_self(), obj);
        if (kr != KERN_SUCCESS || addr > pos || addr + size <= pos ||
            (info.protection & (VM_PROT_READ | VM_PROT_WRITE)) !=
            (VM_PROT_READ | VM_PROT_WRITE)) return false;
        pos = addr + size;
    }
    return true;
#else
    return true;
#endif
}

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

static inline uint64_t pe_u64(const void *base, size_t off) {
    uint64_t v;
    memcpy(&v, (const unsigned char *)base + off, sizeof v);
    return v;
}

static PeWork pe_read(PePtr p) {
    return (PeWork){
        pe_u64(p, PE_C-8), pe_u64(p, PE_B-8), pe_u64(p, 0x17d0),
        pe_word(p, PE_C), pe_word(p, PE_B), pe_word(p, 0x17c8), pe_word(p, 0x17cc),
        pe_word(p, 0x14a8), pe_word(p, 0x14f4), pe_word(p, 0x14fc),
        pe_word(p, 0x1504), pe_word(p, 0x1508), pe_word(p, 0x6e8), p[0x6f8]
    };
}

static void pe_write(PePtr p, const PeWork *v) {
    memcpy(p + PE_C-8, &v->c_role, 8);
    memcpy(p + PE_B-8, &v->b_role, 8);
    memcpy(p + PE_C, &v->c, 4);
    memcpy(p + PE_B, &v->b, 4);
    memcpy(p + 0x17c8, &v->role_id, 4);
    memcpy(p + 0x17cc, &v->duty_id, 4);
    memcpy(p + 0x17d0, &v->bits, 8);
    memcpy(p + 0x14a8, &v->personal, 4);
    memcpy(p + 0x14f4, &v->direct, 4);
    memcpy(p + 0x14fc, &v->press, 4);
    memcpy(p + 0x1504, &v->mentality, 4);
    memcpy(p + 0x1508, &v->risk, 4);
    /* Only an explicit, resolved 34/35 target can change these references.
     * Never follow, initialize or unlink a marking relationship. */
    if (pe_word(p, 0x6e8) != v->mark_position) memcpy(p + 0x6e8, &v->mark_position, 4);
    if (p[0x6f8] != v->mark_player) p[0x6f8] = v->mark_player;
}

/* Keep FM24's reserved b50..53 even if the detached native generator
 * returned different high bits. Only the working word reaches a live actor. */
static inline void pe_keep_reserved(PeWork *wanted, const PeWork *before) {
    const uint64_t reserved = UINT64_C(15) << 50;
    wanted->bits = (wanted->bits & ~reserved) | (before->bits & reserved);
}

/* Ignore trailing alignment padding. */
static bool pe_equal(const PeWork *a, const PeWork *b) {
    return !memcmp(a, b, offsetof(PeWork, mark_player) + sizeof a->mark_player);
}

/* Keep legacy human record names and numeric fields. AI records always
 * begin with a different token, including samples and progress summaries. */
static inline const char *pe_prefix(const PeState *state) {
    return state == &pe_side[PE_AI] ? "side=ai " : "";
}

static void pe_summary_for(const PeState *state) {
    if (!pe_log) return;
    const char *prefix = pe_prefix(state);
    if (state == &pe_side[PE_HUMAN]) fprintf(pe_log, "side=human team=%u\n", state->board.team);
    fprintf(pe_log, "%sm28 bpg_scales=%llu\n", prefix, state->bpg_scales);
    fprintf(pe_log, "%sm27 shape=%llu cover=%llu keeper=%llu\n", prefix, state->held_shape, state->cover_stops, state->keeper_scales);
    fprintf(pe_log, "%sm26 checked=%llu changes=%llu\n", prefix, state->lane_checked, state->lane_changes);
    fprintf(pe_log, "%sm25 allocations=%llu\n", prefix, state->allocations);
    fprintf(pe_log, "%sm24 channel27=%llu wing=%llu\n", prefix, state->channels, state->wings);
    fprintf(pe_log, "%sbehavior pi=%llu line=%llu outlet=%llu\n", prefix,
            state->behavior_pi, state->behavior_line, state->behavior_outlet);
    fprintf(pe_log, "%ssummary ip=%llu oop=%llu swapped=%llu pairs=%llu errors=%llu builds=%llu"
            " nested=%llu pi=%llu magnets=%llu decide=%llu target=%llu press=%llu pass=%llu advance=%llu bridge=%llu"
            " manager_pairs=%llu match_changed=%llu manager_changed=%llu slot_changed=%llu"
            " header_changed=%llu board_changed=%llu tick_rewind=%llu rewind_builds=%llu xi_returns=%llu keeper_pairs=%llu\n", prefix,
            state->calls[1], state->calls[0], state->swapped, state->checked, state->errors, state->builds,
            state->nested, state->pi_hits, state->magnets, state->sites[PE_DECIDE], state->sites[PE_TARGET],
            state->sites[PE_PRESS], state->sites[PE_PASS], state->sites[PE_ADVANCE], state->sites[PE_BRIDGE],
            state->manager_checked, state->match_builds, state->manager_builds, state->slot_builds,
            state->header_builds, state->board_builds, state->rewinds, state->rewind_builds, state->returns, state->keeper_checked);
    fflush(pe_log);
}

static inline void pe_summary(void) {
    pe_summary_for(&pe_side[PE_HUMAN]);
    if (pe_side[PE_AI].bound) pe_summary_for(&pe_side[PE_AI]);
}

static void pe_clear_opponent(void) {
    atomic_store(&pe_human_match, NULL);
    PeState *ai = &pe_side[PE_AI];
    if (ai->bound) pe_summary_for(ai);
    *ai = (PeState){0};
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

static void pe_free_revisions(PeRevision *r) {
    while (r) {
        PeRevision *prior = r->previous;
        fm24_tactics_role_dispose(&r->roles);
        free(r);
        r = prior;
    }
}

/* All owners and borrowers below are protected by pe_lock. Reset the
 * streams before transferring ownership or freeing any archived rows. */
static void pe_free_history(PeHistory *h) {
    pe_free_revisions(h->latest);
    while (h->opponent) {
        PeAiRevision *r = h->opponent;
        h->opponent = r->previous;
        free(r);
    }
    *h = (PeHistory){0};
}

#ifdef FMPRO_FM24_OVERVIEW_NATIVE
#include "fm24_phase_replay.h"
#endif

static void pe_reset_streams(void) {
    for (int n = 0; n < PE_STREAMS; ++n) {
        pe_active = &pe_streams[n];
        if (pe.match) pe_summary_for(&pe);
        pe_clear_opponent();
        pe = (PeState){0};
        pe_active->used = 0;
        pe_active->replay = NULL;
        pe_active->payload = NULL;
        pe_active->key = (PeFixture){0};
        pe_active->today = 0;
        pe_active->baseline = false;
        pe_active->observed = (PeRevision){0};
        pe_active->restart = false;
    }
    pe_active = pe_streams;
}

static void pe_archive(void) {
    pe_reset_streams();
    PeHistory *dest = pe_history;
    for (int i = 0; i < PE_HISTORY; ++i) {
        PeHistory *h = &pe_history[i];
        if (h->used < dest->used) dest = h;
        if (h->latest && !memcmp(&h->key, &pe_live.key, sizeof h->key)) {
            /* Viewing a report cannot replace its own history. */
            pe_free_history(&pe_live);
            return;
        }
    }
    /* Never freeze an unfielded draft or a future local edit. */
    while (pe_latest && (pe_latest->wait_xi || pe_latest->from > pe_frontier)) {
        PeRevision *unused = pe_latest;
        pe_latest = unused->previous;
        unused->previous = NULL;
        pe_free_revisions(unused);
    }
    if (!pe_latest || !pe_live.key.career || !pe_live.key.seed || !pe_frontier ||
        (!pe_live.key.day && !pe_latest->previous)) {
        pe_free_history(&pe_live);
        return;
    }
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    pe_queue_history(&pe_live);
#endif
    pe_free_history(dest);
    *dest = pe_live;
    dest->used = ++pe_sequence;
    pe_live = (PeHistory){0};
}

static void __attribute__((destructor)) pe_dispose_histories(void) {
    pthread_mutex_lock(&pe_lock);
    pe_log = NULL;
    /* A normal quit may bypass the UI's final board reset. */
    pe_archive();
    pe_db_team = NULL;
    pe_frontier = 0;
    pe_free_history(&pe_live);
    for (int i = 0; i < PE_HISTORY; ++i) pe_free_history(&pe_history[i]);
    pthread_mutex_unlock(&pe_lock);
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    pe_replay_flush(NULL);
    pthread_mutex_lock(&pe_disk_lock);
    pthread_mutex_lock(&pe_lock);
    pe_directory[0] = 0;
    pe_disk_ready = false;
    pthread_mutex_unlock(&pe_lock);
    pthread_mutex_unlock(&pe_disk_lock);
#endif
}

/* Compare the multiset, including multiple vacancies. A role swap is
 * local to the right pitch, whereas a substitution waits for FM. */
static bool pe_same_xi(const uint32_t a[PE_XI], const uint32_t b[PE_XI]) {
    unsigned used = 0;
    for (int i = 0; i < PE_XI; ++i) {
        int j = 0;
        while (j < PE_XI && (a[i] != b[j] || (used & (1u << j)))) ++j;
        if (j == PE_XI) return false;
        used |= 1u << j;
    }
    return true;
}

/* Only a new live publication or a live solve at the frontier can
 * confirm a provisional restart. A seek never changes the shared head. */
static void pe_confirm_restart(PeRevision *r) {
    for (int i = 0; i < PE_STREAMS; ++i) {
        PeStream *s = &pe_streams[i];
        if (s->sides[PE_HUMAN].revision != &s->observed) continue;
        if (r->wait_xi && s->observed.previous == r->previous) {
            r->from = s->observed.from;
            r->wait_xi = false;
        }
        s->sides[PE_HUMAN].revision = r;
    }
}

static bool pe_publish_board(PePtr db, const PeBoard *board, const Fm24TacticsRoleStore *roles,
                             bool match_board) {
    /* A nested native callback already owns pe_lock and borrows its revision. */
    if (pe_scope) return false;
    pthread_mutex_lock(&pe_lock);
    bool valid = db && pe_validate_board(board, match_board);
    size_t count = valid && roles ? roles->count : 0;
    if ((match_board && (!valid || (pe_db_team && db != pe_db_team))) ||
        (count && (!roles->rows || count > SIZE_MAX / sizeof *roles->rows))) {
        pthread_mutex_unlock(&pe_lock);
        return false;
    }
    if (!valid) db = NULL;
    size_t bytes = count * sizeof(Fm24TacticsRoleRecord);
    PeRevision *old = pe_latest;
    if (db && db == pe_db_team && old && !memcmp(&old->board, board, sizeof *board) &&
        count == old->roles.count && (!count || !memcmp(old->roles.rows, roles->rows, bytes)) &&
        (match_board || !old->match_board)) {
        /* Opening a panel is not a tactical change. */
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
        pe_archive();
        old = NULL;
    }
    if (match_board && old && !reset && pe_frontier) {
        if (old->wait_xi) pe_confirm_restart(old);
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
    PeStream *previous = pe_active;
    for (int n = 0; n < PE_STREAMS; ++n) {
        pe_active = &pe_streams[n];
        pe_active->restart = next && next->wait_xi && !pe_read_only(pe_active) &&
                             pe.bound && pe.tick == pe_frontier;
        if ((!pe_active->replay || pe_active->baseline) && (!next || !next->previous))
            pe_use_revision(&pe, next);
    }
    pe_active = reset ? pe_streams : previous;
    if (!next || next->previous != old) pe_free_revisions(old);
    if (reset || !match_board) pe_frontier = 0;
    pe_latest = next;
    pe_db_team = db;
    if (pe_log) fprintf(pe_log, "board valid=%d roles=%zu side=human from=%u wait_xi=%d\n",
                        !!db, count, next ? next->from : 0, next && next->wait_xi);
    pthread_mutex_unlock(&pe_lock);
    return true;
}

static const PeRevision *pe_revision_at(const PeRevision *r, uint32_t tick) {
    while (r->previous && (r->wait_xi || tick < r->from)) r = r->previous;
    return r;
}

static bool pe_fielded(const PeRevision *r, const PeSlot slots[PE_XI]) {
    uint32_t active[PE_XI];
    for (int i = 0; i < PE_XI; ++i) active[i] = slots[i].uid;
    return active[0] == r->board.uid[0] && pe_same_xi(r->board.uid, active);
}

/* Same fixture identity as fm24_snapshot_context.h. Read through the
 * current match only, never through a saved DB, team or payload pointer. */
static PeFixture pe_fixture_key(PePtr payload, PePtr caller) {
    PeFixture key = {0};
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    if (!pe_latest || !pe_latest->board.career || !pe_latest->board.team) return key;
    unsigned char header[24], result[0x50], club[16], opponent[0x58];
    uint32_t team = pe_latest->board.team;
    if (!phase_read_object(pe_db_team, club, sizeof club) || pe_word(club, 8) != team ||
        !phase_read_object(pe_ptr(caller, 0x1d8), opponent, sizeof opponent) ||
        !phase_read_object(pe_ptr(opponent, 0x50), club, sizeof club)) return key;
    uint32_t other = pe_word(club, 8);
    if (payload) {
        if (!phase_read_object(payload, header, sizeof header) ||
            !phase_read_object(pe_ptr(header, 0x10), result, sizeof result) ||
            (uintptr_t)pe_ptr(result, 0) != fm_image + 0x5222090 ||
            !phase_read_object(pe_ptr(result, 8), club, sizeof club)) return key;
        key.home = pe_word(club, 8);
        if (!phase_read_object(pe_ptr(result, 16), club, sizeof club)) return (PeFixture){0};
        key.away = pe_word(club, 8);
        key.day = pe_word(result, 0x4c) & 0xffff01ffu;
        if (!(key.day >> 16) || !(key.day & 511) || (key.day & 511) > 366 ||
            !((key.home == team && key.away == other) ||
              (key.away == team && key.home == other))) return (PeFixture){0};
    } else {
        /* For a detached copy require the same opponent, ordered kickoff
         * board and exact fielded XI. Never match a dated report this way. */
        key.home = team;
        key.away = other;
        const PeRevision *base = pe_latest;
        while (base->previous) base = base->previous;
        memcpy(key.detached_xi, base->board.uid, sizeof key.detached_xi);
    }
    if (!key.home || !key.away || key.home == key.away ||
        key.home == UINT32_MAX || key.away == UINT32_MAX) return (PeFixture){0};
    key.career = pe_latest->board.career;
    key.team = team;
#else
    (void)payload;
    (void)caller;
#endif
    return key;
}

static uint32_t pe_today(void) {
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    return fm_image ? phase_u32((void *)fm_image, 0x528cc28) & 0xffff01ffu : 0;
#else
    return 0;
#endif
}

static void pe_select_history(PePtr match, PePtr caller, uint32_t tick) {
    PeState *state = &pe_side[PE_HUMAN];
    PePtr payload = pe_ptr(match, 0x920);
    /* The opening writer stores MATCH+0x18 at report body +25. The
     * simulation's mutable RNG state lives elsewhere (report-payload.md). */
    uint32_t seed = pe_word(match, 0x18);
    uint32_t today = pe_today();
    if (state->match == match && state->team == pe_ptr(caller, 0x1d0) &&
        state->opponent == pe_ptr(caller, 0x1d8) && pe_active->payload == payload &&
        pe_active->key.seed == seed && pe_active->today == today && tick >= state->tick &&
        (pe_read_only(pe_active) || !pe_live.key.career ||
         !memcmp(&pe_active->key, &pe_live.key, sizeof pe_live.key))) return;
    PeFixture key = pe_fixture_key(payload, caller);
    key.seed = seed;
    PeHistory *hit = NULL;
    if (key.career && seed && (key.day || !pe_latest->match_board)) {
        for (int i = 0; i < PE_HISTORY; ++i) {
            if (!memcmp(&pe_history[i].key, &key, sizeof key)) {
                hit = &pe_history[i];
                break;
            }
        }
    }
    bool different = memcmp(&pe_live.key, &key, sizeof key) != 0;
    /* The calendar can identify a past report, never authorise turning
     * off the solver. On a miss use the same initial publication as a
     * clean load, even while a different match has a pending XI. */
    bool past = key.day && key.day < today;
    if (!hit && past && !different && key.career && seed) hit = &pe_live;
    bool baseline = !hit && (past || (pe_live.key.career && different));
    if (hit != pe_active->replay || baseline != pe_active->baseline ||
        memcmp(&key, &pe_active->key, sizeof key)) {
        pe_clear_opponent();
        *state = (PeState){0};
    }
    if (state->match != match || state->team != pe_ptr(caller, 0x1d0)) pe_active->restart = false;
    pe_active->payload = payload;
    pe_active->key = key;
    pe_active->today = today;
    pe_active->replay = hit;
    pe_active->baseline = baseline;
}

/* The UI can keep the same career board across fixtures. Only rotate
 * after validating the new day's fielded XI. An unbound caller or an
 * old report must never destroy another stream's pending replacement. */
static bool pe_rotate_fixture(const PeSlot slots[PE_XI]) {
    const PeFixture *key = &pe_active->key;
    if (!pe_active->baseline || pe_active->replay || !key->career || !key->seed ||
        !pe_live.key.day || key->day <= pe_live.key.day || key->day != pe_active->today) return false;
    const PeRevision *first = pe_latest;
    while (first->previous) first = first->previous;
    if (first->match_board || !pe_fielded(first, slots)) return false;
    PeRevision *base = calloc(1, sizeof *base);
    if (!base || !fm24_tactics_role_copy(&base->roles, &first->roles)) {
        free(base);
        return false;
    }
    base->board = first->board;
    PeStream *selected = pe_active;
    pe_archive();
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    /* This rollover runs inside a solver callback. Defer all file I/O. */
    if (pe_pending) dispatch_async_f(dispatch_get_main_queue(), NULL, pe_replay_flush);
#endif
    pe_active = selected;
    pe_active->used = ++pe_sequence;
    pe_latest = base;
    pe_frontier = 0;
    return true;
}

static bool pe_at_tick(PeState *state, uint32_t tick, const PeSlot slots[PE_XI]) {
    PeRevision *r = pe_latest;
    if (!r) return false;
    if (pe_active->replay) {
        const PeRevision *saved = pe_revision_at(pe_active->replay->latest, tick);
        bool fallback = !pe_fielded(saved, slots);
        if (pe_active->baseline != fallback) {
            /* Do not carry an archived permutation or AI role across a
             * mismatched XI. Retry the archive once a dead ball settles. */
            pe_clear_opponent();
            state->bound = state->ready = false;
            state->oop[0] = 0;
            state->board_changed = true;
            pe_active->baseline = fallback;
        }
        if (!fallback) {
            if (pe_active->replay != &pe_live) pe_active->replay->used = pe_active->used;
            pe_use_revision(state, saved);
            return true;
        }
    }
    if (pe_active->baseline) {
        while (r->previous) r = r->previous;
        if (r->match_board) return false;
        pe_use_revision(state, r);
        return true;
    }
    if (tick >= pe_frontier) {
        if (r->wait_xi && pe_fielded(r, slots)) {
            pe_confirm_restart(r);
            if (r->wait_xi) r->from = tick;
            r->wait_xi = false;
            if (pe_log) fprintf(pe_log, "match XI effective tick=%u\n", r->from);
        }
    } else if (r->wait_xi && pe_active->restart && !state->rewound && state->bound &&
               tick >= r->previous->from && pe_fielded(r, slots)) {
        /* A forward transition on an already running copy can predate
         * the speculative tail. Keep it local, never edit the live chain. */
        PeRevision *seen = &pe_active->observed;
        if (state->revision != seen) {
            *seen = *r;
            seen->from = tick;
            seen->wait_xi = false;
        }
        pe_use_revision(state, seen);
        return true;
    }
    pe_use_revision(state, pe_revision_at(r, tick));
    return true;
}

static inline void pe_publish(PePtr db, const PeBoard *board, const Fm24TacticsRoleStore *roles) {
    if (!pe_publish_board(db, board, roles, false)) return;
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    pe_replay_flush(NULL);
#endif
}

static uint32_t pe_uid(PePtr player) {
    PePtr person = pe_ptr(player, 0x20);
    return pe_address(person) ? pe_word(person, 0xc) : 0;
}

/* Reserve exact UID matches first. A dead ball can replace several actors
 * one at a time. Keep unmatched actors in their previous right-hand slots
 * where possible, without stealing an incoming player's exact match. */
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
    if (pe_log) fprintf(pe_log, "bound match=%p inferred=%u side=human\n", (void *)pe.match, missing);
    return true;
}

/* Keys are resolved through the exact FM27 OOP menu, including its
 * three-CB and single-DM exclusions. No FM24 compact role is a source id. */
static const Fm27PositionRole *pe_ai_role(uint32_t pos, const char *key, unsigned centre,
                                          unsigned dms, unsigned strikers) {
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, pos, centre, dms);
    const char *fallback = pe_ai_default(pos, centre, dms, strikers);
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

/* Resolve when the coach or tactic changes. Preserve the original OOP
 * slot indices across briefing_pair's reorder, with the keeper at zero.
 * A substitution changes the occupant, never this permutation or its roles. */
static bool pe_ai_bind(PeState *state, const PeSlot slots[PE_XI], uint32_t team_id,
                       uint32_t manager_uid) {
    Fm24BriefingXI xi;
    for (int i = 0; i < PE_XI; ++i) {
        xi.position[i] = briefing_live_mask(slots[i].ip);
        xi.uid[i] = slots[i].uid;
    }
    Fm24AiTactics tactics;
    BriefingChoice choice;
    if (!briefing_resolve_for_manager(manager_uid, &xi, &tactics, &choice)) return false;
    PeBoard board = {.team = team_id};
    memcpy(board.position, choice.oop->position, sizeof board.position);
    const Fm24AiCounts n = briefing_counts(&tactics.out_of_possession);
    unsigned right[PE_XI], used = 0;
    const Fm27PositionRole *roles[PE_XI];
    for (unsigned i = 0; i < PE_XI; ++i) {
        const Fm24AiSlot *slot = &tactics.out_of_possession.slots[i];
        unsigned j = 0;
        while (j < PE_XI && board.position[j] != slot->position) ++j;
        if (j == PE_XI || !pe_position(slot->position, i) || (!i != !j) || (used & (1u << j)))
            return false;
        roles[j] = pe_ai_role(slot->position, slot->role_key, n.centre, n.dms, n.strikers);
        if (!roles[j]) return false;
        right[i] = j;
        used |= 1u << j;
        board.uid[j] = slots[i].uid;
    }
    state->board = board;
    memcpy(state->ai_roles, roles, sizeof roles);
    memcpy(state->right, right, sizeof right);
    for (int i = 0; i < PE_XI; ++i) state->oop[i] = board.position[right[i]];
    state->bound = true;
    state->ai_manager_uid = manager_uid;
    if (pe_log) {
        char source[32] = "template";
        if (choice.source_uid) snprintf(source, sizeof source, "manager:%u", choice.source_uid);
        fprintf(pe_log, "side=ai bound match=%p team=%u source=%s ip=%s oop=%s\n",
            (void *)state->match, team_id, source,
            tactics.in_possession.formation, tactics.out_of_possession.formation);
    }
    return true;
}

/* Only changes in the resolved assignment matter. A new match object,
 * header rebuild or substitute with the same assignment costs no entry. */
static void pe_record_ai(const PeState *state) {
    PeAiRevision *old = pe_live.opponent;
    if (!pe_live.key.career || pe_read_only(pe_active) || state->tick < pe_frontier ||
        (old && old->from > state->tick)) return;
    if (old && old->manager == state->ai_manager_uid &&
        !memcmp(old->position, state->board.position, sizeof old->position) &&
        !memcmp(old->right, state->right, sizeof old->right) &&
        !memcmp(old->roles, state->ai_roles, sizeof old->roles)) return;
    PeAiRevision *r = malloc(sizeof *r);
    if (!r) return;
    r->previous = old;
    r->from = state->tick;
    r->manager = state->ai_manager_uid;
    memcpy(r->position, state->board.position, sizeof r->position);
    memcpy(r->right, state->right, sizeof r->right);
    memcpy(r->roles, state->ai_roles, sizeof r->roles);
    pe_live.opponent = r;
}

/* Look up the existing native PI vector without invoking the inserting
 * accessor 0x4884794 on a live slot. */
static uint64_t pe_native_pi(PePtr slot, uint64_t word) {
    PePtr begin = pe_ptr(slot, 0x10), end = pe_ptr(slot, 0x18);
    uintptr_t bytes = (uintptr_t)end - (uintptr_t)begin;
    if (!pe_address(begin) || bytes % 24 || bytes > 24 * 128) return 0;
    for (size_t off = 0; off < bytes; off += 24)
        if (pe_u64(begin, off) == (word & ~PE_DUTY_BITS)) return pe_u64(begin, off+8);
    return 0;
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

static void pe_select_for(const PeState *state, PeSnapshot *v, int i, int phase, unsigned centre, unsigned dms) {
    const PeSlot *s = &state->slots[i];
    uint32_t pos = phase ? s->ip : state->oop[i];
    *v = (PeSnapshot){.pi = s->pi, .work = {
        .c = pos, .b = pos, .c_role = s->word, .b_role = s->word
    }};
    Fm24PiSelection sel = {0};
    if (state == &pe_side[PE_AI]) {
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
    for (; pi; pi &= pi-1) {
        unsigned k = __builtin_ctzll(pi);
        uint32_t status = 0;
        if (pe_native.allowed(k, &pos, word, state->match+0x692, &status)) v->pi |= PE_BIT(k);
    }
}

static inline void pe_select(PeSnapshot *v, int i, int phase, unsigned centre, unsigned dms) {
    pe_select_for(&pe, v, i, phase, centre, dms);
}

/* Scratch space is shared only under pe_lock. Never put a full match copy
 * on the scheduler's stack. 45ced24 can update clock caches and M+e3c0
 * RNG, and can dispatch early-match reports through M+d2b0. */
typedef struct {
    _Alignas(16) unsigned char match[0xe5c0], manager[0x2340], actor[PE_ACTOR_SIZE];
    uint64_t entry[PE_XI][3];
} PeScratch;
static PeScratch pe_tmp;

static void pe_set_ptr(PePtr base, size_t offset, PePtr p) {
    memcpy(base + offset, &p, sizeof p);
}

/* 4516cb8, in ascending tactic slot order. 4516da8 replaces the
 * playmaker only on a successful lookup. HB and DLP stop at first hit.
 * 4516ee8 tests the position itself, not the DC/DM side flags. */
static PeSpecial pe_special(const PeState *state, int phase) {
    PeSpecial r = {0};
    bool wide_left = false, wide_right = false, dml = false, dmr = false;
    for (int i = 0; i < PE_XI; ++i) {
        const PeWork *w = &state->states[phase][i].work;
        PePtr p = state->slots[i].player;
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
    /* 45170d8..4517328, version bytes in major-first order. */
    if (memcmp(state->match + 0x692, (const uint8_t[]){23,6,1,4}, 4) < 0) {
        if (dml || !wide_left) r.left_iwb = NULL;
        if (dmr || !wide_right) r.right_iwb = NULL;
    }
    return r;
}

static PeManagerCache pe_read_cache(PePtr g) {
    return (PeManagerCache){{pe_ptr(g, 0x2048), pe_ptr(g, 0x2058), pe_ptr(g, 0x2060),
                             pe_ptr(g, 0x2070), pe_ptr(g, 0x2078)},
                            pe_word(g, 0x2330), g[0x2336]};
}

static void pe_write_cache(PePtr g, PeManagerCache c) {
    pe_set_ptr(g, 0x2048, c.roles.playmaker);
    pe_set_ptr(g, 0x2058, c.roles.halfback);
    pe_set_ptr(g, 0x2060, c.roles.dlp);
    pe_set_ptr(g, 0x2070, c.roles.left_iwb);
    pe_set_ptr(g, 0x2078, c.roles.right_iwb);
    memcpy(g + 0x2330, &c.tick, sizeof c.tick);
    g[0x2336] = c.count;
}

static bool pe_build_for(PeState *state, int phase) {
    PePtr g = pe_tmp.manager, m = pe_tmp.match, p = pe_tmp.actor;
    memcpy(g, state->manager, sizeof pe_tmp.manager);
    memcpy(m, state->match, sizeof pe_tmp.match);
    pe_set_ptr(m, 0xd2b0, NULL);
    const unsigned mentality = g[0x1439];
    unsigned centre = 0, dms = 0;
    for (int i = 0; i < PE_XI; ++i) {
        uint32_t pos = phase ? state->slots[i].ip : state->oop[i];
        centre += !!(pos & 16);
        dms += !!(pos & 128);
    }
    for (int i = 0; i < PE_XI; ++i) {
        PeSnapshot *v = &state->states[phase][i];
        pe_select_for(state, v, i, phase, centre, dms);
        if (state == &pe_side[PE_AI] && !phase && !v->role.key) return false;
        PeWork *w = &v->work;
        uint64_t role = w->b_role & PE_ROLE_BITS, duty = w->b_role & PE_DUTY_BITS;
        if (!role || (role & (role-1)) || !duty || (duty & (duty-1)) ||
            (role | duty) != w->b_role) return false;
        if (!v->role.key) {
            w->role_id = pe_native.decode(role);
            w->duty_id = duty == PE_BIT(34) ?
                (mentality <= 2 ? 47 : mentality >= 6 ? 51 : 50) : pe_native.decode(duty);
        }
        if (!w->role_id || !w->duty_id) return false;

        PePtr slot = g + PE_SLOT + i*0x48;
        memcpy(slot, &w->b_role, 8);
        memcpy(slot+8, &w->b, 4);
        /* Own both vector headers. One pre-keyed entry prevents insertion.
         * The second vector is unused by D generation. */
        memset(slot+0x10, 0, 0x38);
        PePtr entry = (PePtr)pe_tmp.entry[i];
        pe_tmp.entry[i][0] = role;
        pe_tmp.entry[i][1] = v->pi;
        pe_tmp.entry[i][2] = UINT64_C(0xff00000000);
        if ((v->pi & PE_BIT(34)) && v->target) entry[20] = (unsigned char)(v->target-1);
        if (v->pi & PE_BIT(35)) memcpy(entry+16, &v->target, 4);
        pe_set_ptr(slot, 0x10, entry);
        pe_set_ptr(slot, 0x18, entry+24);
        pe_set_ptr(slot, 0x20, entry+24);
    }
    state->special[phase] = pe_special(state, phase);
    pe_write_cache(g, (PeManagerCache){state->special[phase], INT32_MIN, 0});
    pe_native.generate(g + PE_TACTIC);
    unsigned char generated[PE_XI][16];
    if (pe_log) memcpy(generated, g + PE_D, sizeof generated);
    uint32_t positions[PE_XI];
    uint64_t sources[PE_XI];
    bool expressive = phase && (pe_u64(g, PE_TACTIC) & (PE_BIT(16)|PE_BIT(17))) == PE_BIT(16);
    for (int i = 0; i < PE_XI; ++i) {
        PeSnapshot *v = &state->states[phase][i];
        PePtr d = g + PE_D + 16*i;
        positions[i] = v->work.b;
        sources[i] = v->source_role;
        expressive &= sources[i] != 0;
        pe_calibrate(d, &v->role, phase, v->work.b, mentality, v->pi, v->manual, g + PE_TACTIC);
    }
    if (expressive) pe_expressive(g + PE_D, positions, sources, mentality);
    for (int i = 0; i < PE_XI; ++i) {
        PeSnapshot *v = &state->states[phase][i];
        PePtr d = g + PE_D + 16*i;
        bool outlet = !phase && (v->role.flags & FM24_PHASE_FLAG_OUTLET);
        if (pe_log) fprintf(pe_log, "%scalibration %u %d %s raw=%016llx/%016llx D=%016llx/%016llx "
            "manual=%llx ti=%016llx/%016llx\n", pe_prefix(state), state->tick, i, phase ? "ip" : "oop",
            pe_u64(generated[i], 0), pe_u64(generated[i], 8), pe_u64(d, 0), pe_u64(d, 8),
            v->manual, pe_u64(g, PE_TACTIC), pe_u64(g, PE_TACTIC+8));
        memcpy(v->d, d, sizeof v->d);
        v->work.bits = pe_u64(d, 0);
        if (!state->slots[i].player) continue;
        memcpy(p, state->slots[i].player, sizeof pe_tmp.actor);
        pe_set_ptr(p, 0x1c8, m);
        pe_set_ptr(p, 0x1e0, g);
        v->work.personal = pe_word(p, 0x14a8);
        v->work.mark_player = (v->pi & PE_BIT(34)) && v->target ? (uint8_t)(v->target-1) : 0xff;
        v->work.mark_position = v->pi & PE_BIT(35) ? v->target : 0;
        pe_write(p, &v->work);
        pe_native.convert(p);
        v->work = pe_read(p);
        /* 458aa78 can blend a personal preference after 45cee28. */
        if (outlet) v->work.press = d[10];
        if (pe_log) fprintf(pe_log, "%sstate %u %d %u %s %x %s word=%llx ids=%u/%u pi=%llx "
            "D=%016llx/%016llx values=%u,%u,%u,%u,%u source_role=%llx%s m=%u\n",
            pe_prefix(state), state->tick, i, state->slots[i].uid,
            phase ? "ip" : "oop", v->work.b, v->role.key ? v->role.key : "native",
            v->work.b_role, v->work.role_id, v->work.duty_id, v->pi, v->work.bits,
            pe_u64(d,8), v->work.personal, v->work.direct, v->work.press,
            v->work.mentality, v->work.risk, v->source_role,
            state == &pe_side[PE_HUMAN] ? " side=human" : "", mentality);
    }
    return true;
}

/* The offline calibration bridge builds the unscoped player board. */
static inline bool pe_build(int phase) {
    return pe_build_for(&pe, phase);
}

/* Reuse only on an exact return from a vacancy. Invalidate on changes
 * to player identity, tactics, board or any enclosing object. */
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

/* Only outer scopes inspect the real roster. Changes invalidate the two
 * tables together, including teammate-dependent instructions. */
static bool pe_collect_for(PeState *state, PePtr team, PePtr match, PePtr caller) {
    const bool ai = state == &pe_side[PE_AI];
    int count = (int8_t)team[0x3d1];
    PePtr g = pe_ptr(team, 0x140);
    if (count < PE_XI || count > PE_ROSTER || !pe_address(g) || !pe_address(match)) return false;
    uint32_t tick = pe_word(match, 0x9d8);
    if (!ai) pe_select_history(match, caller, tick);
    PePtr db = ai ? pe_ptr(team, 0x50) : NULL;
    uint32_t team_id = 0, manager_uid = state->ai_manager_uid;
    const PeHistory *history = NULL;
    if (ai && !pe_active->baseline) {
        history = pe_active->replay;
        if (!history && tick < pe_frontier && pe_live.key.career &&
            !memcmp(&pe_active->key, &pe_live.key, sizeof pe_live.key)) history = &pe_live;
    }
    const PeAiRevision *saved = history ? history->opponent : NULL;
    while (saved && tick < saved->from) saved = saved->previous;
    if (saved) {
        manager_uid = saved->manager;
        team_id = history->key.home == history->key.team ? history->key.away : history->key.home;
    }
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
    /* +0x140 is the match tactics controller. Only +0x50 is db::TEAM.
     * Recheck the coach once per tick or on a rebind, not for every
     * actor and nested query. Never retain a borrowed PERSON pointer. */
    else if (ai && (match != state->match || team != state->team || db != state->ai_db ||
               tick != state->ai_checked_tick || g != state->manager || !state->bound)) {
        manager_uid = native_team_manager_uid(db, &team_id);
    } else if (ai) team_id = state->board.team;
#else
    else if (db) team_id = pe_word(db, 8);
#endif
    if (team != state->team || match != state->match || (ai && team_id != state->board.team)) {
        if (!ai) pe_clear_opponent();
        state->team = team;
        state->opponent = NULL;
        state->match = match;
        memset(state->verified, 0, sizeof state->verified);
        state->oop[0] = 0;
        state->bound = state->pending = false;
        state->match_changed = true;
        state->ready = false;
    } else if (tick < state->tick) {
        /* Replay seeks aren't tactic changes. Recheck every actor and
         * compare the complete input key before reusing either phase. */
        ++state->rewinds;
        state->rewound = true;
        if (!ai) state->oop[0] = 0; /* no usable UID binding until the roster validates */
        memset(state->verified, 0, sizeof state->verified);
        if (pe_log && state->rewinds <= 16)
            fprintf(pe_log, "%srewind %u -> %u match=%p\n", pe_prefix(state), state->tick, tick, (void *)match);
    }
    /* A skipped solve is not a vacancy reset. A real turnover, a restart
     * or a change of ends is, even if no off-ball solver ran in between. */
    if (state->plan_valid && (pe_ptr(match, 0xcdf8) != pe_ptr(caller, 0x1d8) ||
        ((match[0xa95] | match[0xa96]) & 1) || caller[0x1ec] != state->plan_direction))
        state->plan_valid = false;
    state->tick = tick;
    PeSlot slots[PE_XI] = {0};
    for (int i = 0; i < PE_XI; ++i) {
        PePtr slot = g + PE_SLOT + 0x48*i;
        slots[i].ip = pe_word(slot, 8);
        if (!pe_position(slots[i].ip, i)) return false;
        for (int j = 0; j < i; ++j)
            if (slots[j].ip == slots[i].ip) return false;
        slots[i].word = pe_u64(slot, 0);
        slots[i].pi = pe_native_pi(slot, slots[i].word);
    }
    bool found = false;
    for (int i = 0; i < count; ++i) {
        PePtr p = pe_ptr(team, 0x180 + i*8);
        if (!p) continue;
        if (state->verified[i] != p) {
            if (!pe_writable_actor(p)) continue;
            state->verified[i] = p;
        }
        if (pe_ptr(p, 0x1d0) != team || pe_ptr(p, 0x1c8) != match || p[0xab8] != 1) continue;
        const int s = (int8_t)p[0x6c4];
        if (s < 0 || s >= PE_XI || !!(pe_word(p, PE_C) & 1) != (s == 0)) continue;
        if (slots[s].player) return false;
        slots[s].player = p;
        slots[s].uid = pe_uid(p);
        /* An unreadable identity on a live actor is not a dismissal. */
        if (!slots[s].uid || slots[s].uid == UINT32_MAX) return false;
        if (p == caller) found = true;
    }
    if (!found || !slots[0].player) return false;
    /* Rotation invalidates all streams and clears pe_live.key. Recollect
     * exactly once with the owned baseline and the same validated caller. */
    if (!ai && pe_rotate_fixture(slots)) return pe_collect_for(state, team, match, caller);
    if (!ai && !pe_at_tick(state, tick, slots)) return false;
    if (!ai && state->rewound && state->ready && g == state->manager) {
        /* Keep the original permutation over seeks with substitutes.
         * Rebind a complete starting XI that reuses the match address. */
        bool same = true, starters = true;
        for (int i = 0; i < PE_XI; ++i) {
            same &= slots[i].player == state->slots[i].player && slots[i].uid == state->slots[i].uid;
            int j = 0;
            while (j < PE_XI && state->board.uid[j] != slots[i].uid) ++j;
            starters &= j < PE_XI;
        }
        if (same || !starters) state->oop[0] = 1;
    }
    bool roster = memcmp(state->slots, slots, sizeof slots) != 0;
    if (!ai && (!state->oop[0] || (state->pending && roster)) && !pe_bind(slots)) return false;
    if (!ai && !pe_read_only(pe_active) && tick >= pe_frontier) {
        /* Never label or archive a fixture on a rejected first bind. */
        if (pe_active->key.career && pe_active->key.seed) {
#ifdef FMPRO_FM24_OVERVIEW_NATIVE
            if (pe_disk_ready && !pe_live.key.career && pe_active->today &&
                pe_active->today == pe_active->key.day && !pe_frontier &&
                !state->revision->previous && pe_fielded(state->revision, slots)) {
                pe_live.opening = true;
                pe_live.registered = pe_registered_live(match, pe_active->payload);
            }
#endif
            pe_live.key = pe_active->key;
        }
        pe_frontier = tick;
    }
    /* 4445ae4 reads both TI words, mode and mentality through +19,
     * and version at +458. Do not key on the tail before slot zero. */
    PeInputs inputs;
    memcpy(inputs.instructions, g + PE_TACTIC, sizeof inputs.instructions);
    memcpy(inputs.mode, g + PE_TACTIC + 0x18, sizeof inputs.mode);
    memcpy(inputs.version, match + 0x692, 4);
    memcpy(inputs.rules, g + PE_TACTIC + 0x458, 4);
    bool header = memcmp(&state->team_inputs, &inputs, sizeof inputs) != 0;
    bool manager_changed = g != state->manager || (ai && manager_uid != state->ai_manager_uid);
    bool reset = state->match_changed || state->board_changed || manager_changed || header ||
                 state->ai_revision != saved;
    if (ai && (reset || roster)) {
        bool rematch = reset;
        for (int i = 0; i < PE_XI; ++i) {
            if (slots[i].ip != state->slots[i].ip) rematch = true;
            if (!slots[i].player) continue;
            for (int j = 0; j < i; ++j)
                if (slots[j].uid == slots[i].uid) return false;
        }
        if (saved) {
            state->board.team = team_id;
            memcpy(state->board.position, saved->position, sizeof saved->position);
            memcpy(state->right, saved->right, sizeof saved->right);
            memcpy(state->ai_roles, saved->roles, sizeof saved->roles);
            for (int i = 0; i < PE_XI; ++i) {
                state->board.uid[state->right[i]] = slots[i].uid;
                state->oop[i] = saved->position[state->right[i]];
            }
            state->bound = true;
            state->ai_manager_uid = manager_uid;
        } else if (rematch) {
            if (!pe_ai_bind(state, slots, team_id, manager_uid)) return false;
            pe_record_ai(state);
        } else {
            for (int i = 0; i < PE_XI; ++i) state->board.uid[state->right[i]] = slots[i].uid;
        }
    }
    if (ai) {
        state->ai_revision = saved;
        state->ai_db = db;
        state->ai_checked_tick = tick;
    }
    if (reset || roster || state->rewound) state->plan_valid = false;
    if (reset || roster) {
        bool reused = pe_returning_xi(state, slots, reset);
        bool build = pe_enabled && pe_native.generate && !reused;
        if (build) {
            /* One primary reason per build. Rewinds are independent events. */
            const char *why;
            if (state->match_changed) { ++state->match_builds; why = "match_changed"; }
            else if (state->board_changed) { ++state->board_builds; why = "board_changed"; }
            else if (manager_changed) { ++state->manager_builds; why = "manager_changed"; }
            else if (roster && !(ai && header)) { ++state->slot_builds; why = "slot_changed"; }
            else { ++state->header_builds; why = "header_changed"; }
            if (state->rewound) ++state->rewind_builds;
            if (pe_log) {
                unsigned changed = 0;
                for (int i = 0; i < PE_XI; ++i)
                    if (memcmp(&slots[i], &state->slots[i], sizeof slots[i])) changed |= 1u << i;
                uint64_t diff = 0;
                for (size_t i = 0; i < sizeof inputs; ++i)
                    if (((unsigned char *)&inputs)[i] != ((unsigned char *)&state->team_inputs)[i])
                        diff |= PE_BIT(i);
                fprintf(pe_log, "%sbuild %u %s rewind=%d slots=%x inputs=%llx match=%p manager=%p%s\n",
                        pe_prefix(state), tick, why, state->rewound, changed, diff, (void *)match, (void *)g,
                        ai ? "" : " side=human");
            }
        }
        state->manager = g;
        memcpy(state->slots, slots, sizeof slots);
        state->team_inputs = inputs;
        state->match_changed = state->board_changed = false;
        state->ready = reused;
        if (pe_log) {
            if (reused) fprintf(pe_log, "%sxi_return %u\n", pe_prefix(state), tick);
            for (int i = 0; i < PE_XI; ++i)
                fprintf(pe_log, "%sslot %u %d %u %x %x%s\n", pe_prefix(state), tick, i,
                        slots[i].uid, slots[i].ip, state->oop[i], ai ? "" : " side=human");
        }
        if (build) {
            ++state->builds;
            state->ready = pe_build_for(state, 1) && pe_build_for(state, 0);
            if (!state->ready && pe_log) fprintf(pe_log, "%s tick=%u\n",
                ai ? "side=ai build_failed" : "native fallback", tick);
        }
        /* Rebind after substitutions, including returns to a cached XI. */
        state->lanes_ready = state->ready;
        if (state->ready) {
            for (int ph = 0; ph < 2; ++ph) {
                pe_lane_init(&state->lanes[ph]);
                for (int i = 1; i < PE_XI; ++i)
                    if (!pe_lane_add(&state->lanes[ph], state->slots[i].player,
                                     state->states[ph][i].work.b)) state->lanes_ready = false;
            }
        }
        state->has_allocation = false;
        if (state->ready) {
            for (int i = 1; i < PE_XI; ++i)
                if (state->states[0][i].source_role &
                    (PE_BIT(16) | PE_BIT(17) | PE_BIT(27) | PE_BIT(31) | PE_BIT(43)))
                    state->has_allocation = true;
        }
    }
    if (reset || roster || state->rewound) state->shape.valid = false;
    if (pe_enabled && state->ready) {
        PePtr ball = pe_ptr(match, 0xd2a8), opp = pe_ptr(caller, 0x1d8);
        PePtr owner = pe_ptr(match, 0xcdf8), dir = pe_ptr(match, 0xce10);
        if (!pe_address(opp) || (dir != team && dir != opp) ||
            !pe_address(ball) || pe_ptr(ball, 0xd10) != match ||
            ((match[0xa95] | match[0xa96]) & 1) || pe_ptr(match, 0xe368)) {
            state->shape.valid = false;
        } else if (!state->shape.valid || state->shape.tick != tick) {
            float y;
            memcpy(&y, ball + 0xd04, 4);
            pe_shape_step(&state->shape, tick, owner == team ? 1 : owner == opp ? 0 : -1,
                          pe_word(team, 0x424), inputs.mode[1], dir == team ? y : -y,
                          team[0x578], dir == team, true);
        }
    }
    state->rewound = false;
    if (!ai) {
        PePtr opponent = pe_ptr(caller, 0x1d8);
        if (pe_address(opponent)) state->opponent = opponent;
        if (atomic_load(&pe_human_match) != match) atomic_store(&pe_human_match, match);
    }
    return true;
}

static inline bool pe_collect(PePtr team, PePtr match, PePtr caller) {
    return pe_collect_for(&pe_side[PE_HUMAN], team, match, caller);
}

typedef bool (*PeThird)(PePtr ball, PePtr attacking_team);

/* Distinguish incomplete context from valid play outside our third. */
static inline int pe_own_third(PePtr p, PeThird in_third) {
    PePtr opp = pe_ptr(p, 0x1d8);
    if (!pe_address(opp) || opp == pe.team || pe_ptr(pe.match, 0xcdf8) != opp) return -1;
    PePtr ball = pe_ptr(pe.match, 0xd2a8), dir = pe_ptr(pe.match, 0xce10);
    if ((dir != pe.team && dir != opp) || !pe_address(pe_ptr(pe.match, 0xce58)) ||
        !pe_address(ball) || pe_ptr(ball, 0xd10) != pe.match ||
        !pe_address(pe_ptr(ball, 0x1038))) return -1;
    int64_t t = (int32_t)pe_word(pe.match, 0x9d8), first = (int32_t)pe_word(ball, 0xd18);
    int64_t last = (int32_t)pe_word(ball, 0xd2c);
    if (t < first) t = first;
    if (t > last) t = last;
    if (t < first || t - first >= 480) return -1;
    return in_third(ball, opp);
}

/* Resolve a team once per observed tick, not once per role. Nothing in
 * the cache owns a native pointer. A reset also discards previous exits. */
static inline bool pe_blocked(unsigned i) {
    PePtr p = pe.slots[i].player;
    const PeSnapshot *v = &pe.states[0][i];
    return !p || !v->role.key || v->manual || pe_word(p, PE_C) != pe.oop[i] ||
        pe_word(p, PE_B) != pe.oop[i] || pe_word(p, 0x6e8) || p[0x6f8] != 0xff ||
        pe_ptr(p, 0x6d0) || p[0x6c4] != i || pe_uid(p) != pe.slots[i].uid;
}

static inline bool pe_plan_team(PePtr p, PeThird third) {
    int own = pe_own_third(p, third);
    if (own < 0 || (pe_ptr(pe.match, 0xce10) == pe.team) != (p[0x1ec] == 1)) return false;
    PePtr ball = pe_ptr(pe.match, 0xd2a8);
    PeAllocationInput input = {0};
    input.own_third = own != 0;
    input.attacking_third = third(ball, pe.team);
    input.prior_departure = pe.plan_valid && pe.tick > pe.plan_tick &&
                            pe.tick - pe.plan_tick <= 5 && pe.plan.departure &&
                            pe.plan_direction == p[0x1ec];
    if (!input.own_third) {
        float y, half;
        memcpy(&y, ball + 0xd04, sizeof y);
        memcpy(&half, pe_ptr(pe.match, 0xce58) + 0x28c, sizeof half);
        if (!isfinite(y) || !isfinite(half) || half <= 0) return false;
        float depth = p[0x1ec] ? y : -y;
        if (depth > 0) {
            PePtr rival = pe_ptr(pe_ptr(p, 0x1d8), 0x140);
            bool has_dm = false;
            if (pe_address(rival)) {
                for (unsigned j = 1; j < PE_XI; ++j)
                    if (pe_word(rival, PE_SLOT + 8 + j*0x48) & PE_DM_LINE) has_dm = true;
            }
            input.uncertain_press = !has_dm;
            input.push = has_dm && depth > half * 0.5f;
        }
    }
    for (unsigned i = 1; i < PE_XI; ++i) {
        PePtr a = pe.slots[i].player;
        if (!a) return false;
        input.pos[i] = pe.oop[i];
        input.role[i] = pe.states[0][i].source_role;
        if (pe_blocked(i)) input.blocked |= 1u << i;
        if (input.pos[i] == PE_AM_LINE) {
            uint32_t first = pe_word(a, 0x1618), second = pe_word(a, 0x1614);
            if (first && second && first <= 20 && second <= 20) {
                input.side_known |= 1u << i;
                if (second < first) input.lean_left |= 1u << i;
            }
        }
    }
    pe.plan = pe_allocate(&input);
    pe.plan_tick = pe.tick;
    pe.plan_direction = p[0x1ec];
    pe.plan_valid = true;
    return true;
}

static inline uint32_t pe_work_position(PePtr p, uint32_t native, PeThird third) {
    if (!pe_scope || pe_scope->solver != p || pe_scope->phase || pe_scope->keeper ||
        !pe_enabled || !pe.ready || !p || !pe.has_allocation) return native;
    unsigned slot = p[0x6c4];
    if (!slot || slot >= PE_XI || pe.slots[slot].player != p ||
        native != pe.oop[slot] || p[0x1ec] > 1) return native;
    if (((pe.match[0xa96] | pe.match[0xa95]) & 1) ||
        pe_ptr(pe.match, 0xcdf8) != pe_ptr(p, 0x1d8)) {
        pe.plan_valid = false;
        return native;
    }
    if ((!pe.plan_valid || pe.plan_tick != pe.tick) && !pe_plan_team(p, third)) {
        pe.plan_valid = false;
        return native;
    }
    unsigned peer = pe.plan.peer[slot];
    if (!(pe.plan.changed & (1u << slot)) || pe_blocked(slot) ||
        (peer && pe_blocked(peer))) return native;
    if (pe_log) ++pe.allocations;
    return pe.plan.work[slot];
}

static inline unsigned pe_wing_decision(PePtr p, uint32_t work, PeThird in_third) {
    if (!pe_scope || pe_scope->solver != p || pe_scope->phase || pe_scope->keeper ||
        !pe.ready || !pe_enabled || !p) return 0;
    unsigned slot = p[0x6c4];
    if (!slot || slot >= PE_XI || pe.slots[slot].player != p) return 0;
    const PeSnapshot *v = &pe.states[0][slot];
    if (!v->role.key || v->source_role != PE_BIT(13) || v->manual ||
        v->work.c != pe_word(p, PE_C) || pe_word(p, 0x6e8) || p[0x6f8] != 0xff ||
        pe_ptr(p, 0x6d0) || ((pe.match[0xa96] | pe.match[0xa95]) & 1)) return 0;
    if (pe_own_third(p, in_third) != 0 ||
        (pe_ptr(pe.match, 0xce10) == pe.team) != (p[0x1ec] == 1)) return 0;
    float x;
    memcpy(&x, pe_ptr(pe.match, 0xd2a8) + 0xd00, sizeof x);
    return pe_wing_factor(v->source_role, v->work.c, work, 0, x, p[0x1ec]);
}

/* Called at the line-factor decision, never while building a profile.
 * Read only the current solver's context. No persistent position change. */
static inline bool pe_line_decision(PePtr p, uint32_t work, PeThird in_third) {
    if (!pe_scope || pe_scope->solver != p || pe_scope->phase || pe_scope->keeper ||
        !pe.ready || !pe_enabled || !p) return false;
    unsigned s = p[0x6c4];
    if (!s || s >= PE_XI || pe.slots[s].player != p) return false;
    const PeSnapshot *v = &pe.states[0][s];
    if (!v->role.key || !pe_defence_line(v->source_role, pe_word(p, PE_C), work, true, true) ||
        (v->manual & FM24_PI_MARK_MASK) || pe_word(p, 0x6e8) || p[0x6f8] != 0xff ||
        pe_ptr(p, 0x6d0)) return false;
    if (work == 0x80) {
        unsigned left = 0, right = 0;
        for (unsigned i = 1; i < PE_XI; ++i) {
            if (!pe.slots[i].player || !(pe.oop[i] & 0x10)) continue;
            if (pe.oop[i] == 0x100010) ++left;
            else if (pe.oop[i] == 0x200010) ++right;
            else return false;
        }
        if (left != 1 || right != 1) return false;
    }
    return pe_own_third(p, in_third) == 1;
}

/* Replace just the blend weight for a verified outlet. The native solver
 * keeps control of the reference point, opponents, limits and final XY. */
static inline uint32_t pe_outlet_decision(PePtr p, uint32_t work, float anchor,
                                          uint32_t native, PeThird in_third) {
    if (!pe_scope || pe_scope->solver != p || pe_scope->phase || pe_scope->keeper ||
        !pe.ready || !pe_enabled || !p || !(work & 0x7800)) return native;
    unsigned s = p[0x6c4];
    if (!s || s >= PE_XI || pe.slots[s].player != p) return native;
    const PeSnapshot *v = &pe.states[0][s];
    if (!v->role.key || !(v->source_role & (PE_BIT(32) | PE_BIT(33) | PE_BIT(40) |
                                           PE_BIT(41) | PE_BIT(44) | PE_BIT(45))) ||
        v->manual || pe_word(p, 0x6e8) || p[0x6f8] != 0xff ||
        pe_ptr(p, 0x6d0) || p[0x119a] || ((pe.match[0xa96] | pe.match[0xa95]) & 1)) return native;
    bool forward = pe_ptr(pe.match, 0xce10) == pe.team;
    if (forward != (p[0x1ec] == 1)) return native;
    int third = pe_own_third(p, in_third);
    if (third < 0) return native;
    return pe_defence_blend(v->source_role, pe_word(p, PE_C), work,
                             forward ? anchor : -anchor, third == 1, native);
}

static int pe_live_phase(PePtr p) {
    PePtr team = pe_ptr(pe.match, 0xcdf8);
    if (team == pe.team) return 1;
    if (team && team == pe_ptr(p, 0x1d8)) return 0;
    return !!p[0x1864];
}

/* Revalidate under pe_lock. Opponent pointers also disambiguate recycled
 * match addresses. A team without a DB record can still use the catalogue. */
static bool pe_is_opponent(PePtr p, PePtr team, PePtr match) {
    const PeState *human = &pe_side[PE_HUMAN];
    if (match != pe_human_match || match != human->match || team == human->team) return false;
    PePtr opponent = pe_ptr(p, 0x1d8);
    if (human->opponent && team != human->opponent) return false;
    if (opponent && opponent != human->team) return false;
    return human->opponent || opponent || !pe_side[PE_AI].bound || team == pe_side[PE_AI].team;
}

/* Select under pe_lock, including on the keeper path. A team moving to
 * another match means FM recycled its storage. Only the human side can
 * replace a binding. An opponent can never create or evict a stream. */
static bool pe_select_stream(PePtr match, PePtr team, unsigned side) {
    if (!pe_address(match)) return false;
    PeStream *slot = pe_active;
    if (slot->sides[PE_HUMAN].match != match ||
        (side == PE_HUMAN && slot->sides[PE_HUMAN].team != team)) {
        PeStream *oldest = pe_streams;
        slot = NULL;
        for (int n = 0; n < PE_STREAMS; ++n) {
            PeStream *candidate = &pe_streams[n];
            PeState *human = &candidate->sides[PE_HUMAN];
            if (candidate->used < oldest->used) oldest = candidate;
            if (human->match == match) slot = candidate;
            else if (side == PE_HUMAN && human->team == team) {
                atomic_store(&candidate->published, NULL);
                candidate->used = 0;
                oldest = candidate;
            }
        }
        if (!slot && side == PE_AI) return false;
        pe_active = slot ? slot : oldest;
    }
    pe_active->used = ++pe_sequence;
    return true;
}

/* FM may replace both teams at a dead ball and call the opposition
 * first. Instant Result runs that restart on a continuous stream. Bind
 * through a live human actor in the new copy before the first AI solve,
 * or the two runs would project different roles on the same play.
 * Never follow a cached roster address. */
static bool pe_select_opponent(PePtr p, PePtr team, PePtr match, PePtr db) {
    PePtr human = pe_ptr(p, 0x1d8);
    if (!pe_address(human) || pe_ptr(human, 0x50) != db || human == team) return false;
    if (pe_select_stream(match, team, PE_AI) && pe_is_opponent(p, team, match) &&
        pe_active->payload == pe_ptr(match, 0x920) && pe_active->key.seed == pe_word(match, 0x18) &&
        pe_active->today == pe_today() &&
        (!pe_active->replay || pe_side[PE_HUMAN].tick == pe_word(match, 0x9d8))) return true;
    PePtr direction = pe_ptr(match, 0xce10);
    if (direction != team && direction != human) return false;
    int count = (int8_t)human[0x3d1];
    if (count < PE_XI || count > PE_ROSTER) return false;
    for (int i = 0; i < count; ++i) {
        PePtr a = pe_ptr(human, 0x180 + i*8);
        if (!pe_writable_actor(a) || pe_ptr(a, 0x1c8) != match ||
            pe_ptr(a, 0x1d0) != human || pe_ptr(a, 0x1d8) != team ||
            a[0xab8] != 1 || a[0x6c4] >= PE_XI) continue;
        if (!pe_select_stream(match, human, PE_HUMAN) ||
            !pe_collect_for(&pe_side[PE_HUMAN], human, match, a) ||
            !pe_is_opponent(p, team, match)) return false;
        if (pe_log) fprintf(pe_log, "opponent first tick=%u match=%p\n",
                            pe_word(match, 0x9d8), (void *)match);
        return true;
    }
    return false;
}

/* An outer call owns pe_lock until leave. Reject unrelated fixtures before
 * locking, roster inspection, allocation or I/O. A nested opposing query
 * stays native: it must never borrow the caller's root, even in this match. */
static bool pe_acquire(PeScope *ctx, PePtr p, PePtr db, unsigned slot) {
    PePtr team = pe_ptr(p, 0x1d0), match = pe_ptr(p, 0x1c8);
    if (!pe_address(team)) return false;
    PePtr key = pe_ptr(team, 0x50);
    unsigned side = key == db ? PE_HUMAN : PE_AI;
    if (pe_scope) {
        if (pe_scope->side != side || pe_scope->team != team || pe.match != match ||
            pe.slots[slot].player != p || (pe_word(p, PE_C) & 1)) return false;
    } else {
        if (side == PE_AI) {
            if (!pe_address(match) || (key && !pe_address(key))) return false;
            /* Background fixtures can recycle all three match/team
             * addresses together. Check the live player's opposing club
             * before selecting a stream, never a cached team pointer. */
            PePtr opposing_team = pe_ptr(p, 0x1d8);
            if (!pe_address(opposing_team) || pe_ptr(opposing_team, 0x50) != db) return false;
        }
        pthread_mutex_lock(&pe_lock);
        /* PE_C and PE_B are part of a live swap, including for slot zero.
         * Read them only after the previous outer scope has restored them. */
        if (pe_db_team != db || pe_ptr(team, 0x50) != key ||
            pe_ptr(p, 0x1d0) != team || pe_ptr(p, 0x1c8) != match || p[0x6c4] != slot ||
            (slot ? (pe_word(p, PE_C) & 1) : (pe_word(p, PE_C) != 1 || pe_word(p, PE_B) != 1)) ||
            !(side == PE_AI ? pe_select_opponent(p, team, match, db)
                             : pe_select_stream(match, team, PE_HUMAN)) ||
            !pe_collect_for(&pe_side[side], team, match, p)) {
            pthread_mutex_unlock(&pe_lock);
            return false;
        }
    }
    ctx->side = side;
    ctx->team = team;
    ctx->parent = pe_scope;
    ctx->root = pe_scope ? pe_scope->root : ctx;
    return true;
}

static bool pe_enter_at(PeScope *ctx, PePtr p, int site, int phase, bool primary) {
    PePtr db = atomic_load(&pe_db_team);
    if (!db || !pe_address(p) || (pe_scope && pe_scope->keeper))
        return false;
    int s = p[0x6c4];
    if (s <= 0 || s >= PE_XI || !pe_acquire(ctx, p, db, s)) return false;
    pe_scope = ctx;
    if (phase < 0) phase = pe_live_phase(p);
    /* Only the primary movement lookup consumes the delayed shape.
     * Keep the solver's explicit action selector, manual tactics and
     * possession-based decision paths intact. */
    if (primary && pe_enabled && pe.ready && pe.shape.valid && phase != pe.shape.ip &&
        pe.shape.direction == p[0x1ec] &&
        pe.states[0][s].role.key && pe.states[1][s].role.key &&
        !pe.states[0][s].manual && !pe.states[1][s].manual &&
        !pe_ptr(p,0x6d0) && !pe_word(p,0x6e8) && p[0x6f8] == 0xff) {
        phase = pe.shape.ip;
        if (pe_log) ++pe.held_shape;
    }
    ctx->press_actor = site == PE_PRESS ? p : NULL;
    ctx->phase = phase;
    ctx->changed = 0;
    ctx->manager_saved = false;
    ctx->lanes_saved = false;
    ctx->keeper = false;
    ctx->solver = NULL;
    ctx->moving = NULL;
    if (pe_log) {
        ++pe.sites[site];
        if (site == PE_SOLVE) ++pe.calls[phase];
        if (ctx->parent && ctx->parent->phase != phase) ++pe.nested;
    }
    if (!pe_enabled || (ctx->parent && ctx->parent->phase == phase)) return true;
    if (pe.ready) {
        if (pe.lanes_ready) {
            pe_lane_read(&ctx->lanes, pe.manager);
            ctx->lanes_saved = true;
            if (!pe_lane_matches(pe.manager, &pe.lanes[phase])) {
                pe_lane_write(pe.manager, &pe.lanes[phase]);
                if (pe_log) ++pe.lane_changes;
            }
        }
        ctx->cache = pe_read_cache(pe.manager);
        ctx->manager_saved = true;
        /* 4737334 reuses count when signed tick <= cached tick. Zero
         * would be a cache hit at kickoff. Preserve +2334/+2335. */
        pe_write_cache(pe.manager, (PeManagerCache){pe.special[phase], INT32_MIN, 0});
    }
    for (int i = 1; i < PE_XI; ++i) {
        PePtr a = pe.slots[i].player;
        if (!a) continue;
        ctx->before[i] = pe_read(a);
        const PeSnapshot *v = &pe.states[phase][i];
        PeWork wanted = ctx->root->before[i];
        if (pe.ready && v->role.key) {
            wanted = v->work;
            if (!v->target || !(v->pi & FM24_PI_MARK_MASK)) {
                wanted.mark_position = ctx->root->before[i].mark_position;
                wanted.mark_player = ctx->root->before[i].mark_player;
            }
        } else if (pe.slots[i].ip != pe.oop[i] && !(phase && ctx->side == PE_AI))
            wanted.c = wanted.b = phase ? pe.slots[i].ip : pe.oop[i];
        pe_keep_reserved(&wanted, &ctx->before[i]);
        if (pe_equal(&ctx->before[i], &wanted)) continue;
        ctx->changed |= 1u << i;
        pe_write(a, &wanted);
    }
    if (ctx->changed && pe_log) ++pe.swapped;
    return true;
}

static inline bool pe_enter(PeScope *ctx, PePtr p, int site, int phase) {
    return pe_enter_at(ctx, p, site, phase, false);
}

static void pe_leave(PeScope *ctx) {
    for (unsigned bits = ctx->changed; bits; bits &= bits-1) {
        int i = __builtin_ctz(bits);
        PePtr p = pe.slots[i].player;
        pe_write(p, &ctx->before[i]);
        if (pe_log) {
            __asm__ volatile("" ::: "memory");
            PeWork restored = pe_read(p);
            ++pe.checked;
            if (!i) ++pe.keeper_checked;
            if (!pe_equal(&restored, &ctx->before[i])) ++pe.errors;
        }
    }
    if (ctx->lanes_saved) {
        pe_lane_write(pe.manager, &ctx->lanes);
        if (pe_log) {
            __asm__ volatile("" ::: "memory");
            ++pe.lane_checked;
            if (!pe_lane_matches(pe.manager, &ctx->lanes)) ++pe.errors;
        }
    }
    if (ctx->manager_saved) {
        pe_write_cache(pe.manager, ctx->cache);
        if (pe_log) {
            __asm__ volatile("" ::: "memory");
            PeManagerCache actual = pe_read_cache(pe.manager);
            ++pe.manager_checked;
            if (actual.tick != ctx->cache.tick || actual.count != ctx->cache.count ||
                memcmp(&actual.roles, &ctx->cache.roles, sizeof actual.roles)) ++pe.errors;
        }
    }
    pe_scope = ctx->parent;
    if (!pe_scope) pthread_mutex_unlock(&pe_lock);
}

/* Only requested UID gets unsampled pairs for the stratified benchmark. */
static void pe_trace(PePtr p, const void *ref, const void *out, unsigned sel, uintptr_t site) {
    int s = p[0x6c4], phase = pe_scope->phase;
    if (s >= PE_XI || !out || !ref) return;
    uint64_t n = ++pe.samples[s][phase];
    if (n <= 2) {
        PeWork live = pe_read(p);
        fprintf(pe_log, "%slive %u %d %u %s pos=%x role=%llx bits=%llx press=%u mentality=%u\n",
            pe_prefix(&pe), pe.tick, s, pe.slots[s].uid, phase ? "ip" : "oop",
            live.b, live.b_role, live.bits, live.press, live.mentality);
    }
    if (pe_sample_uid ? pe.slots[s].uid != pe_sample_uid : n > 2 && n % 256) return;
    float xy[2], r[2], actual[2];
    memcpy(xy, out, sizeof xy);
    memcpy(r, ref, sizeof r);
    memcpy(actual, p+0x180, sizeof actual);
    PePtr t = pe_ptr(pe.match, 0xcdf8);
    int side = !t ? 0 : t == pe.team ? 1 : t == pe_ptr(p, 0x1d8) ? -1 : 0;
    fprintf(pe_log, "%sxy %u %d %u %d %u %lx %x %llx %d %d %u %d %.7g %.7g %.7g %.7g %.7g %.7g\n",
        pe_prefix(&pe), pe.tick, s, pe.slots[s].uid, phase, sel, (unsigned long)site, pe_word(p, PE_B),
        pe_u64(p, PE_B-8), (int8_t)p[0x1ec], side, pe_word(pe.match, 0xa18),
        !!pe_ptr(pe.match, 0xe368), r[0], r[1], xy[0], xy[1], actual[0], actual[1]);
    if (!((pe.calls[0]+pe.calls[1]) % 8192)) pe_summary_for(&pe);
}

/* Slot zero has its own solver. Only the top-level positional solve may
 * borrow the keeper snapshot. Never project the XI, marking references,
 * manager cache or manual PI query in this window. */
static bool pe_keeper_solve(PePtr p, const void *ref, void *out, uint32_t phase,
                            uint32_t sel, uintptr_t site) {
    if (site != 0x46b754c || sel || phase > 1 || pe_scope || !pe_enabled ||
        !pe_address(p) || p[0x6c4] != 0)
        return false;
    PeScope ctx = {.phase = (int)phase, .changed = 1, .keeper = true};
    PePtr db = atomic_load(&pe_db_team);
    if (!db || !pe_acquire(&ctx, p, db, 0)) return false;
    const PeState *state = &pe_side[ctx.side];
    const PeSnapshot *v = &state->states[phase][0];
    if (!state->ready || state->slots[0].player != p || !v->role.key || v->work.b != 1 || v->work.c != 1) {
        pthread_mutex_unlock(&pe_lock);
        return false;
    }
    ctx.before[0] = pe_read(p);
    PeWork wanted = v->work;
    pe_keep_reserved(&wanted, &ctx.before[0]);
    wanted.mark_position = ctx.before[0].mark_position;
    wanted.mark_player = ctx.before[0].mark_player;
    pe_scope = &ctx;
    pe_write(p, &wanted);
    if (pe_log) {
        uint64_t n = ++pe.samples[0][phase];
        if (n <= 2 || !(n % 256)) {
            PeWork live = pe_read(p);
            fprintf(pe_log, "%skeeper %u %u %s pos=%x role=%llx ids=%u/%u bits=%llx press=%u mentality=%u\n",
                    pe_prefix(&pe), pe.tick, pe.slots[0].uid, phase ? "ip" : "oop", live.b, live.b_role,
                    live.role_id, live.duty_id, live.bits, live.press, live.mentality);
        }
    }
    ((PeSolver)pe_original)(p, ref, out, phase, sel);
    pe_leave(&ctx);
    return true;
}

static inline void pe_solve(PePtr p, const void *ref, void *out, uint32_t phase, uint32_t sel,
                            uintptr_t site) {
    PeScope ctx;
    if (pe_keeper_solve(p, ref, out, phase, sel, site)) return;
    bool primary = site == 0x46b754c && !sel && phase <= 1;
    /* 46b7204 computes a primary and sometimes an opposite-phase target.
     * Before publishing its cache at 46b8190 it may request a teammate
     * through 45cd0fc. Changing the XI during that dependency can make
     * 4731e48 select the first player again. Keep the outer projection
     * for that chain only. FM still gets its original phase and selector. */
    bool movement = pe_enabled && !sel && phase <= 1 && (primary || site == 0x46b7a50);
    PeScope *outer = NULL;
    if (movement) {
        for (PeScope *a = pe_scope; a; a = a->parent) {
            if (!a->moving) continue;
            if (a->moving == p) {
                /* These two callers take a 12-byte XYZ. A repeated player
                 * has no finished target yet. Use its current position,
                 * leaving cache validity and the parent scope to FM. */
                if (out) memmove(out, p+0x180, 12);
                if (pe_log) fprintf(pe_log, "%smovement_cycle tick=%u slot=%u\n",
                                    pe_prefix(&pe), pe.tick, p[0x6c4]);
                return;
            }
            outer = a;
        }
    }
    bool active = pe_enter_at(&ctx, p, PE_SOLVE, outer ? outer->phase : !!phase, primary && !outer);
    if (active && movement) ctx.moving = p;
    if (active && primary && !phase && !ctx.phase) ctx.solver = p;
    ((PeSolver)pe_original)(p, ref, out, phase, sel);
    if (active) {
        if (pe_log) pe_trace(p, ref, out, sel, site);
        pe_leave(&ctx);
    }
}

static inline bool pe_configure(void) {
    const char *flag = getenv("FMPRO_PHASE_ENGINE");
    const char *path = getenv("FMPRO_PHASE_ENGINE_LOG");
    const char *uid = getenv("FMPRO_PHASE_ENGINE_SAMPLE_UID");
    pe_sample_uid = uid ? (uint32_t)strtoul(uid, NULL, 10) : 0;
    pe_enabled = !flag || strcmp(flag, "0") != 0;
    if (path && *path) pe_log = fopen(path, "a");
    return pe_enabled || pe_log;
}
#endif
