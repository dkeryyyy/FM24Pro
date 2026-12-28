#ifndef FMPRO_FM24_PHASE_DEFENCE_H
#define FMPRO_FM24_PHASE_DEFENCE_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/*
 * Return whether the FM24 46cff30 line-factor branch should take its
 * defender path for this single OOP calculation. Keep w21, w23 and both
 * player records intact. The caller owns possession and marking guards.
 * source is a single FM27 OOP role bit. own_third means the opponent's
 * attacking third, as evaluated by FM24 44dab44(ball, opponent).
 */
static inline bool pe_defence_line(uint64_t source, uint32_t original, uint32_t work,
                                   bool own_third, bool pair_dc) {
    if (!own_third || original != work) return false;
    /* 47e7648 -> 45c3c44 -> 47f60c0. Only a vacant central channel
     * between the two centre backs, without competing lane assignments. */
    if (source == (UINT64_C(1) << 16)) return pair_dc && original == 0x80;
    /* 47eb848 -> 47ec950. Both the original and temporary masks must be
     * wide midfield or wide AM. High forwards 0x8000/0x10000 are excluded. */
    if (source == (UINT64_C(1) << 36)) return original == 0x100 || original == 0x200;
    if (source == (UINT64_C(1) << 39)) return original == 0x800 || original == 0x1000;
    return false;
}

/* OPPressingWingBack, FM27 47eb7f8 / 47ec9e8. Only compensate the
 * longitudinal term. FM24 may keep the WB if the manager already
 * registers a fullback there (47391bc). The centre line belongs to the right lane in both directions. */
static inline unsigned pe_wing_factor(uint64_t source, uint32_t pos, uint32_t work,
                                      int third, float ball_x, unsigned direction) {
    if (source != (UINT64_C(1) << 13) || third != 0 || direction > 1 ||
        !isfinite(ball_x)) return 0;
    if (pos != 0x40 && pos != 0x20) return 0;
    if (work != pos && work != (pos >> 3)) return 0;
    bool left = direction ? ball_x < 0 : ball_x > 0;
    if (left == (pos == 0x40)) return 2;
    return work == pos ? 0 : 1;
}

/* Called only on the FM24 46d0304 coordinate blend path. FM27 compares
 * the local clamped anchor (not the ball history used by the separate
 * own_third query) to +/-0.0005. The caller checks possession, alternate
 * modes, player status and explicit instructions. Preserve all other inputs. */
static inline uint32_t pe_defence_blend(uint64_t source, uint32_t original, uint32_t work,
                                       float oriented_y, bool own_third, uint32_t native) {
    if (original != work || !isfinite(oriented_y) || oriented_y > 0.0005f) return native;
    switch (source) {
        case UINT64_C(1) << 32: /* 47f1b88. Central outlet AM. */
            if (original == 0x2000) return 10;
            /* fall through */
        case UINT64_C(1) << 33:
            if (original == 0x102000 || original == 0x202000) return 10;
            break;
        case UINT64_C(1) << 40: /* 47f1c98 -> 47f09b0. High forwards excluded. */
        case UINT64_C(1) << 41:
            if (original == 0x800 || original == 0x1000) return 12;
            break;
        case UINT64_C(1) << 44: /* 47f0d84. Native attacking ST path has weight zero. */
            if (original == 0x4000 || original == 0x104000 || original == 0x204000)
                return native == 0 ? 8 : native;
            break;
        case UINT64_C(1) << 45:
            if (!native && (original == 0x104000 || original == 0x204000))
                return own_third ? 13 : 8;
            break;
    }
    return native;
}

#endif
