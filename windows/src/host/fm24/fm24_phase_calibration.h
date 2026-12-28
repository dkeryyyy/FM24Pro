#ifndef FMPRO_FM24_PHASE_CALIBRATION_H
#define FMPRO_FM24_PHASE_CALIBRATION_H

#include "fm24_phase_role_map.h"

/* One descriptor for each independently writable field. Only offsets 8..12
 * are numeric. For a flag group, mask is relative to the first bit. */
typedef struct {
    uint64_t manual, team_lo, team_hi;
    uint8_t offset, first, mask;
} PeField;

typedef struct {
    uint8_t field, pi;
    uint16_t team_set;
    int8_t step[7]; /* signed delta, or (expected one-hot << 3) | replacement */
} PeChange;

typedef struct {
    const char *key;
    uint32_t position;
    uint16_t start, count;
} PeProgram;

#include "fm24_phase_calibration_data.h"

_Static_assert((sizeof pe_team_sets[0] / sizeof(uint64_t)) * 64 >=
               256 + sizeof pe_joint_ti / sizeof *pe_joint_ti, "TI lookup capacity");

/* No single selection matches a conflict. This leaves the affected field
 * with FM24, even if a default for the same role was measured. */
static inline unsigned pe_option(uint64_t opts) {
    return !opts ? 0 : (opts & (opts-1)) ? 254 : (unsigned)__builtin_ctzll(opts);
}

static inline unsigned pe_instruction(const PeField *f, uint64_t lo, uint64_t hi) {
    lo &= f->team_lo;
    hi &= f->team_hi;
    if (hi) return lo || (hi & (hi-1)) ? 254 : 64 + pe_option(hi);
    /* The modern bilateral flags are distinct measured contexts from
     * legacy 21/22/25. Never prioritize one side silently. */
    if (lo == (PE_BIT(18)|PE_BIT(19))) return 201;
    if (lo == (PE_BIT(23)|PE_BIT(24))) return 202;
    if (lo == (PE_BIT(26)|PE_BIT(27))) return 203;
    if (f->first == 10 && lo == (PE_BIT(4)|PE_BIT(5))) return 255;
    if (lo & (lo-1)) {
        for (size_t i = 0; i < sizeof pe_joint_ti / sizeof *pe_joint_ti; ++i)
            if (pe_joint_ti[i] == lo) return 256 + (unsigned)i;
    }
    return pe_option(lo);
}

static inline void pe_calibrate(unsigned char d[16], const PeRole *role, int phase,
                                uint32_t pos, unsigned m, uint64_t effective,
                                uint64_t manual, const unsigned char team[16]) {
    if (!role->key || m < 1 || m > 7) return;
    const int expected_phase = strncmp(role->key, "OP", 2) ? 1 : 0;
    if (phase != expected_phase) return;
    /* Outlet adjustments in the generated program are relative to M2.1. */
    if (!phase && (role->flags & FM24_PHASE_FLAG_OUTLET)) d[10] = pe_outlet_press(m, effective);
    const PeProgram *prog = NULL;
    for (size_t i = 0; i < sizeof pe_programs / sizeof *pe_programs; ++i) {
        const PeProgram *p = &pe_programs[i];
        if (p->position == pos && !strcmp(p->key, role->key)) {
            prog = p;
            break;
        }
    }
    if (!prog) return;
    uint64_t lo, hi, word;
    memcpy(&lo, team, 8);
    memcpy(&hi, team+8, 8);
    memcpy(&word, d, 8);
    unsigned last = 256, pi = 0, ti = 0;
    for (unsigned i = 0; i < prog->count; ++i) {
        const PeChange *c = &pe_changes[prog->start+i];
        const PeField *f = &pe_fields[c->field];
        int change = c->step[m-1];
        if (!change) continue;
        if (last != c->field) {
            last = c->field;
            uint64_t picks = manual & f->manual;
            /* Forward runs and box depth can both be selected in FM27.
             * All 9,856 paired controls keep the 22/23 D result when
             * 41/42 is added. Preserve box depth in the source selection. */
            uint64_t runs = picks & (PE_BIT(22)|PE_BIT(23));
            uint64_t depth = picks & (PE_BIT(41)|PE_BIT(42));
            if (runs && depth && !(depth & (depth-1))) picks = runs;
            pi = picks == (PE_BIT(1)|PE_BIT(4)) ? 101 :
                 picks == (PE_BIT(2)|PE_BIT(4)) ? 102 : pe_option(picks);
            ti = pe_instruction(f, lo, hi);
        }
        if (pi != c->pi || !(pe_team_sets[c->team_set][ti/64] & PE_BIT(ti%64))) continue;
        if (f->offset) {
            int v = d[f->offset] + change;
            d[f->offset] = v < 1 ? 1 : v > 20 ? 20 : (uint8_t)v;
        } else {
            /* Preserve any other native outcome, including teammate effects.
             * Non-writable groups never appear in the descriptor list. */
            uint64_t mask = (uint64_t)f->mask << f->first;
            if (((word & mask) >> f->first) == (unsigned)change >> 3)
                word = (word & ~mask) | ((uint64_t)(change & 7) << f->first);
        }
    }
    memcpy(d, &word, 8);
}
#endif
