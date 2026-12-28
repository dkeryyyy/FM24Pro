#ifndef FMPRO_FM24_PHASE_ALLOCATION_H
#define FMPRO_FM24_PHASE_ALLOCATION_H

#include <stdbool.h>
#include <stdint.h>
#include "fm24_phase_role_map.h"

/* OOP working masks only. The nominal FM24 formation and manager registers
 * never receive these values. Slots are the bound XI, not the screen order. */
typedef struct {
    uint32_t pos[11];
    uint64_t role[11];
    uint32_t blocked, lean_left, side_known;
    bool own_third, attacking_third, push, prior_departure, uncertain_press;
} PeAllocationInput;

typedef struct {
    uint32_t work[11];
    uint32_t peer[11]; /* slots which must still be free at consumption */
    uint32_t changed;
    bool departure;
} PeAllocation;

enum { PE_LEFT = 0x100000, PE_RIGHT = 0x200000, PE_SIDE = 0x300000,
       PE_DC_LINE = 16, PE_DM_LINE = 128, PE_MC_LINE = 1024,
       PE_AM_LINE = 8192, PE_ST_LINE = 16384 };

static inline void pe_assign(PeAllocation *plan, unsigned slot, uint32_t pos, unsigned peer) {
    plan->work[slot] = pos;
    plan->peer[slot] = peer;
    plan->changed |= 1u << slot;
}

/* FM27 order: the ST reads the previous AM departure, then DM, MC and AM
 * allocate. Restrict the projection to layouts with unambiguous vacancies.
 * The full roster (including blocked players) counts toward occupancy. */
static inline PeAllocation pe_allocate(const PeAllocationInput *in) {
    PeAllocation plan = {0};
    unsigned dc = 0, dm = 0, mc = 0, am = 0, st = 0;
    unsigned left = 0, right = 0, lc = 0, rc = 0, central = 0, drop = 0;
    unsigned drops = 0, pressing = 0, high_left = 0, high_right = 0;
    for (unsigned i = 1; i < 11; ++i) {
        uint32_t p = in->pos[i];
        plan.work[i] = p;
        if (!p || (p & 1)) return (PeAllocation){0};
        dc += !!(p & PE_DC_LINE);
        dm += !!(p & PE_DM_LINE);
        mc += !!(p & PE_MC_LINE);
        am += !!(p & PE_AM_LINE);
        st += !!(p & PE_ST_LINE);
        if (p == (PE_LEFT | PE_DC_LINE)) lc = i;
        if (p == (PE_RIGHT | PE_DC_LINE)) rc = i;
        if (p == (PE_LEFT | PE_DM_LINE)) left = i;
        if (p == (PE_RIGHT | PE_DM_LINE)) right = i;
        if (p == (PE_LEFT | PE_ST_LINE)) high_left = i;
        if (p == (PE_RIGHT | PE_ST_LINE)) high_right = i;
        if (p == PE_AM_LINE) central = i;
        if (in->role[i] == PE_BIT(16)) { drop = i; ++drops; }
        if (in->role[i] == PE_BIT(17) || in->role[i] == PE_BIT(27)) ++pressing;
    }
    const bool pair = dm == 2 && left && right && !mc;
    const uint32_t busy = in->blocked;
    if (in->own_third && in->attacking_third) return plan;
    /* Without a rival DM, a pressing midfielder can claim the MC
     * lane even before the ball crosses the third. Keep the native
     * front lines if we cannot establish which lane is free. */
    if (!in->attacking_third && !(pressing && in->uncertain_press)) {
        for (unsigned i = 1; i < 11; ++i) {
            if (busy & (1u << i)) continue;
            uint32_t p = in->pos[i], side = p & PE_SIDE;
            if (in->role[i] == PE_BIT(43) && (p & ~PE_SIDE) == PE_ST_LINE) {
                if (!am && ((!side && st == 1) || (side && st == 2 && high_left && high_right))) {
                    pe_assign(&plan, i, side | PE_AM_LINE, 0);
                } else if (!side && st == 1 && am == 1 && central && pair &&
                           !(busy & (1u << central))) {
                    /* 485a894 accounts for the prior departure. 47f4e70
                     * compares the incumbent's two side attributes. */
                    uint64_t other = in->role[central];
                    if (other == PE_BIT(31) && in->prior_departure) {
                        pe_assign(&plan, i, PE_AM_LINE, central);
                    } else if ((other == PE_BIT(30) || other == PE_BIT(31)) &&
                               (in->side_known & (1u << central))) {
                        unsigned shift = (in->lean_left & (1u << central)) ? PE_LEFT : PE_RIGHT;
                        pe_assign(&plan, i, shift | PE_AM_LINE, central);
                        if (other == PE_BIT(30))
                            pe_assign(&plan, central, (PE_SIDE ^ shift) | PE_AM_LINE, i);
                    }
                }
            }
            if (in->role[i] == PE_BIT(31) && pair && (p & ~PE_SIDE) == PE_AM_LINE) {
                if (!side && am == 1) {
                    /* 514 initially contains MC. The second native lookup
                     * resolves to DM between DML and DMR, if vacant. */
                    pe_assign(&plan, i, PE_DM_LINE, 0);
                    plan.departure = true;
                } else if (side && am == 2 && !central) {
                    pe_assign(&plan, i, side | PE_MC_LINE, 0);
                }
            }
        }
    }
    /* A single withdrawing lateral DM fills the matching DC slot. Project
     * FM27's displaced central marker onto the FM24 central DC mask. */
    if (in->own_third && pair && dc == 2 && lc && rc && drops == 1 &&
        (drop == left || drop == right)) {
        unsigned partner = drop == left ? lc : rc;
        if (!(busy & ((1u << partner) | (1u << drop))) &&
            (in->role[partner] & (PE_BIT(3) | PE_BIT(4) | PE_BIT(5)))) {
            pe_assign(&plan, partner, PE_DC_LINE, drop);
            pe_assign(&plan, drop, in->pos[partner], partner);
        }
    }
    /* 4872234 has a distinct rival-without-DM path. Never reuse the
     * half-pitch test there, or force multiple pressers into one lane. */
    if (in->push && in->attacking_third && !in->uncertain_press && pressing == 1) {
        for (unsigned i = 1; i < 11; ++i) {
            if (busy & (1u << i)) continue;
            uint32_t side = in->pos[i] & PE_SIDE;
            if (side != PE_LEFT && side != PE_RIGHT) continue;
            if (in->role[i] == PE_BIT(17) && pair && am <= 1 && (!am || central) &&
                (i == left || i == right))
                pe_assign(&plan, i, side | PE_MC_LINE, 0);
            if (in->role[i] == PE_BIT(27) && mc == 2 && dm == 1 && !am &&
                in->pos[i] == (side | PE_MC_LINE))
                pe_assign(&plan, i, side | PE_AM_LINE, 0);
        }
    }
    return plan;
}
#endif
