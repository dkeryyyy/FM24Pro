#ifndef FMPRO_FM24_PHASE_LINEUP_H
#define FMPRO_FM24_PHASE_LINEUP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
enum { FM24_COMPARE_INVALID_PERSON_INDEX = 0x007fffff };

#include <string.h>

enum {
    FM24_PHASE_LINEUP_EMPTY = -1,
    FM24_PHASE_STARTERS = 11,
    FM24_PHASE_DEFAULT_SLOTS = 11,
    FM24_PHASE_LINEUP_SLOTS = 24,
};

typedef struct {
    int32_t right[FM24_PHASE_LINEUP_SLOTS];
    int32_t starters[FM24_PHASE_STARTERS];
    uint32_t formation;
    size_t starter_count;
} Fm24PhaseLineup;

static inline void fm24_phase_lineup_init(Fm24PhaseLineup *lineup) {
    lineup->starter_count = 0;
    lineup->formation = (UINT32_C(1) << FM24_PHASE_DEFAULT_SLOTS) - 1;
    for (size_t index = 0; index < FM24_PHASE_LINEUP_SLOTS; ++index) {
        lineup->right[index] = FM24_PHASE_LINEUP_EMPTY;
    }
    for (size_t index = 0; index < FM24_PHASE_STARTERS; ++index) {
        lineup->starters[index] = FM24_PHASE_LINEUP_EMPTY;
    }
}

static inline bool fm24_phase_lineup_valid_slot(int slot) {
    return slot >= 1 && slot <= FM24_PHASE_LINEUP_SLOTS;
}

static inline int32_t fm24_phase_lineup_player(const Fm24PhaseLineup *lineup, int slot) {
    return fm24_phase_lineup_valid_slot(slot) ? lineup->right[slot - 1] : FM24_PHASE_LINEUP_EMPTY;
}

static inline bool fm24_phase_lineup_has_position(const Fm24PhaseLineup *lineup, int slot) {
    return fm24_phase_lineup_valid_slot(slot) &&
        (lineup->formation & (UINT32_C(1) << (slot - 1)));
}

static inline int fm24_phase_lineup_position(const Fm24PhaseLineup *lineup, int32_t person) {
    if (person != FM24_PHASE_LINEUP_EMPTY) {
        for (int slot = 1; slot <= FM24_PHASE_LINEUP_SLOTS; ++slot) {
            if (lineup->right[slot - 1] == person) {
                return slot;
            }
        }
    }
    return 0;
}

static inline bool fm24_phase_lineup_is_starter(const Fm24PhaseLineup *lineup, int32_t person) {
    if (person < 0 || person >= FM24_COMPARE_INVALID_PERSON_INDEX) {
        return false;
    }
    for (size_t index = 0; index < lineup->starter_count; ++index) {
        if (lineup->starters[index] == person) {
            return true;
        }
    }
    return false;
}

/* Pass a complete snapshot of the current starters. Empty left slots can be omitted or marked -1. */
static inline bool fm24_phase_lineup_sync(Fm24PhaseLineup *lineup, const int32_t *starters,
                                        size_t count) {
    if (count > FM24_PHASE_STARTERS || (count && !starters)) {
        return false;
    }
    if (count) {
        memmove(lineup->starters, starters, count * sizeof(*starters));
    }
    lineup->starter_count = count;
    bool changed = false;
    for (size_t index = 0; index < FM24_PHASE_LINEUP_SLOTS; ++index) {
        const int32_t person = lineup->right[index];
        if (person != FM24_PHASE_LINEUP_EMPTY && !fm24_phase_lineup_is_starter(lineup, person)) {
            lineup->right[index] = FM24_PHASE_LINEUP_EMPTY;
            changed = true;
        }
    }
    return changed;
}

static inline void fm24_phase_lineup_relocate_position(Fm24PhaseLineup *lineup,
                                                       int source, int target) {
    if (!fm24_phase_lineup_has_position(lineup, target)) {
        lineup->formation &= ~(UINT32_C(1) << (source - 1));
        lineup->formation |= UINT32_C(1) << (target - 1);
    }
}

static inline bool fm24_phase_lineup_move(Fm24PhaseLineup *lineup, int source_slot,
                                        int32_t person, int target_slot) {
    if (!fm24_phase_lineup_valid_slot(target_slot) ||
        !fm24_phase_lineup_is_starter(lineup, person) ||
        fm24_phase_lineup_player(lineup, source_slot) != person) {
        return false;
    }
    fm24_phase_lineup_relocate_position(lineup, source_slot, target_slot);
    lineup->right[source_slot - 1] = lineup->right[target_slot - 1];
    lineup->right[target_slot - 1] = person;
    return true;
}

static inline bool fm24_phase_lineup_copy(Fm24PhaseLineup *lineup, int32_t person,
                                        int target_slot, int empty_position) {
    if (!fm24_phase_lineup_valid_slot(target_slot) || !fm24_phase_lineup_is_starter(lineup, person)) {
        return false;
    }
    const int source = fm24_phase_lineup_position(lineup, person);
    if (source) {
        return fm24_phase_lineup_move(lineup, source, person, target_slot);
    }
    if (!fm24_phase_lineup_has_position(lineup, target_slot)) {
        if (!fm24_phase_lineup_has_position(lineup, empty_position) ||
            fm24_phase_lineup_player(lineup, empty_position) != FM24_PHASE_LINEUP_EMPTY) {
            return false;
        }
        fm24_phase_lineup_relocate_position(lineup, empty_position, target_slot);
    }
    lineup->right[target_slot - 1] = person;
    return true;
}

/* An OOP1 package carries no tactic identifier. Only a complete unique
 * permutation of the sole active XI is eligible for migration. */
static inline bool fm24_phase_same_xi(const uint32_t *old,const uint32_t *active) {
    unsigned used=0;
    for (int i=0; i<FM24_PHASE_STARTERS; ++i) {
        if (!old[i] || old[i]==UINT32_MAX) return false;
        int j=0;
        while (j<FM24_PHASE_STARTERS && active[j]!=old[i]) ++j;
        if (j==FM24_PHASE_STARTERS || (used & (1u<<j))) return false;
        used |= 1u<<j;
    }
    return true;
}
#endif
