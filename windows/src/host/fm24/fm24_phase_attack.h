#ifndef FMPRO_FM24_PHASE_ATTACK_H
#define FMPRO_FM24_PHASE_ATTACK_H

#include <stdbool.h>
#include <math.h>
#include "fm24_phase_role_map.h"

/* At the verified IP solver PI27 call only. FM27 checks the reference
 * lane against its temporary position, not the actor's X or the ball.
 * Require the actual solver lane to agree with this role's nominal lane.
 * A prior hold, an explicit positioning constraint or an unmeasured
 * position must retain the original answer. No D or PI vector writes. */
static inline bool pe_channel27(uint64_t source, uint64_t manual, uint64_t pi, uint64_t d,
                                uint32_t pos, uint32_t temporary, float reference,
                                unsigned direction) {
    if (source != PE_BIT(9) && source != PE_BIT(32) && source != PE_BIT(41)) return false;
    if (source == PE_BIT(41) && !(manual & PE_BIT(27))) return false;
    if (!(d & PE_BIT(49)) || (pi & (PE_BIT(23) | PE_BIT(27))) ||
        (manual & (PE_BIT(22) | PE_BIT(23))) || temporary != pos ||
        direction > 1 || !isfinite(reference) || reference == 0.0f) return false;
    bool left = direction ? reference < 0 : reference > 0;
    return pos == (left ? 0x102000u : 0x202000u);
}

/* The caller has resolved this actor in a live outfield scope. site is the
 * BL instruction's RVA, never LR. Only the two native midfield readers
 * below interpret 23 / 24 this way. Leave the PI vector, role, D and all
 * other queries alone. source is a single FM27 role bit, not the FM24 ID. */
static inline bool pe_attack_query(uintptr_t site, unsigned k, int phase, uint64_t source,
                                   uint64_t manual, uint64_t pi, uint64_t bits, uint32_t pos) {
    const bool base = k < 64 && (pi & PE_BIT(k));
    const bool bridge = (site == 0x467cc14 && k == 23) || (site == 0x467cc24 && k == 24);
    const bool solver = (site == 0x46cc098 && k == 23) || (site == 0x46cc0b8 && k == 24);
    /* FM27 47dec14 can veto movement for an AMC after the hold test.
     * FM24 lacks this check. Never force a positive PI27 from b49 here. */
    (void)bits;
    if (phase != 1 || !(bridge || solver) || !source || (source & (source-1))) return base;
    const uint32_t line = pos & ~0x300000u;
    if ((pos & 0x300000u) == 0x300000u ||
        (line != 0x80 && line != 0x400 && line != 0x2000)) return base;
    if (k == 23) {
        /* FM27 explicitly holds DM, DLP and HB. Their registered playmaker
         * and half-back identities still drive the remaining native tests. */
        if (line == 0x80 && (source & (PE_BIT(4)|PE_BIT(15)|PE_BIT(35))) &&
            !(manual & (PE_BIT(22)|PE_BIT(24)|PE_BIT(27)|PE_BIT(41)))) return true;
        /* Honour a user selection when the mapped attacking duty rejected
         * it. The native readers test hold before roam and channels. */
        if ((manual & PE_BIT(23)) && !(manual & PE_BIT(22)) &&
            (source & (PE_BIT(9)|PE_BIT(48)|PE_BIT(56)))) return true;
        /* AP's extra 23 is a mapping hint. A user's 23 is never removed. */
        if (source == PE_BIT(17) && (line == 0x400 || (bridge && line == 0x2000)) &&
            !(manual & (PE_BIT(23)|PE_BIT(42)))) return false;
    } else {
        /* BBM and FreeRole have intrinsic roaming. Do not countermand a
         * user's request to hold, even where the mapped role rejects it. */
        if (manual & PE_BIT(23)) return base;
        if (line == 0x80 && source == PE_BIT(16)) return true;
        if (bridge && line == 0x2000 && source == PE_BIT(32)) return true;
        if (line == 0x400 && source == PE_BIT(48) && (manual & PE_BIT(24))) return true;
    }
    return base;
}
#endif
