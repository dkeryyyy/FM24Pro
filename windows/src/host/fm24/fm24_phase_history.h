#ifndef FMPRO_FM24_PHASE_HISTORY_H
#define FMPRO_FM24_PHASE_HISTORY_H

/* Shared by the Epic solver and the serial value adapter. pe_lock protects
 * both ownership and borrowing. Callers clear all stream views before
 * archive/disposal. No game objects or native addresses in these keys. */
typedef struct {
    uint32_t career, team, opening;
} PeFixture;

typedef struct PeAiRevision {
    struct PeAiRevision *previous;
    uint32_t from, manager, team, position[PE_XI];
    unsigned right[PE_XI];
    const Fm27PositionRole *roles[PE_XI];
} PeAiRevision;

typedef struct PeHistory {
    PeFixture key;
    PeRevision *latest;
    PeAiRevision *opponent;
    uint64_t used;
#ifdef FM24_EPIC_ENGINE
    bool opening, registered; /* full first XI and live match UI confirmation */
#endif
} PeHistory;

enum { PE_HISTORY = 32 };
static PeHistory pe_live, pe_history[PE_HISTORY];
#define pe_latest (pe_live.latest)
static uint32_t pe_frontier;

static uint64_t pe_sequence;

static void pe_free_revisions(PeRevision *r) {
    while (r) {
        PeRevision *prior = r->previous;
        fm24_tactics_role_dispose(&r->roles);
        free(r);
        r = prior;
    }
}

static void pe_free_history(PeHistory *h) {
    pe_free_revisions(h->latest);
    while (h->opponent) {
        PeAiRevision *r = h->opponent;
        h->opponent = r->previous;
        free(r);
    }
    *h = (PeHistory){0};
}

static PeHistory *pe_find_history(const PeFixture *key) {
    if (!key->career || !key->team || !key->opening) return NULL;
    for (int i = 0; i < PE_HISTORY; ++i)
        if (pe_history[i].latest && !memcmp(&pe_history[i].key, key, sizeof *key))
            return &pe_history[i];
    return NULL;
}

#ifdef FM24_EPIC_ENGINE
#include "fm24_phase_replay.h"
#endif

static void pe_archive(void) {
    if (pe_find_history(&pe_live.key)) {
        pe_free_history(&pe_live);
        return;
    }
    /* Never freeze an unfielded draft or a future local edit. */
    while (pe_latest && (pe_latest->wait_xi || pe_latest->from > pe_frontier)) {
        PeRevision *unused = pe_latest;
        pe_latest = unused->previous;
        unused->previous = NULL;
        pe_free_revisions(unused);
    }
    if (!pe_latest || !pe_live.key.career || !pe_live.key.team || !pe_live.key.opening || !pe_frontier) {
        pe_free_history(&pe_live);
        return;
    }
    PeHistory *dest = pe_history;
    for (int i = 1; i < PE_HISTORY; ++i)
        if (pe_history[i].used < dest->used) dest = &pe_history[i];
#ifdef FM24_EPIC_ENGINE
    pe_queue_history(&pe_live);
#endif
    pe_free_history(dest);
    *dest = pe_live;
    dest->used = ++pe_sequence;
    pe_live = (PeHistory){0};
}

static void pe_clear_histories(void) {
    pe_frontier = 0;
    pe_free_history(&pe_live);
    for (int i = 0; i < PE_HISTORY; ++i) pe_free_history(&pe_history[i]);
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

static const PeRevision *pe_revision_at(const PeRevision *r, uint32_t tick) {
    while (r->previous && (r->wait_xi || tick < r->from)) r = r->previous;
    return r;
}

static bool pe_fielded(const PeRevision *r, const PeSlot slots[PE_XI]) {
    uint32_t active[PE_XI];
    for (int i = 0; i < PE_XI; ++i) active[i] = slots[i].uid;
    return active[0] == r->board.uid[0] && pe_same_xi(r->board.uid, active);
}

#endif
