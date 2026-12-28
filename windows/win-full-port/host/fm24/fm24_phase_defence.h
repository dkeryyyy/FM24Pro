#ifndef FMPRO_FM24_PHASE_DEFENCE_H
#define FMPRO_FM24_PHASE_DEFENCE_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>








static inline bool pe_defence_line(uint64_t source, uint32_t original, uint32_t work,
                                   bool own_third, bool pair_dc) {
    if (!own_third || original != work) return false;
    

    if (source == (UINT64_C(1) << 16)) return pair_dc && original == 0x80;
    

    if (source == (UINT64_C(1) << 36)) return original == 0x100 || original == 0x200;
    if (source == (UINT64_C(1) << 39)) return original == 0x800 || original == 0x1000;
    return false;
}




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





static inline uint32_t pe_defence_blend(uint64_t source, uint32_t original, uint32_t work,
                                       float oriented_y, bool own_third, uint32_t native) {
    if (original != work || !isfinite(oriented_y) || oriented_y > 0.0005f) return native;
    switch (source) {
        case UINT64_C(1) << 32:  
            if (original == 0x2000) return 10;
            /* fall through */
        case UINT64_C(1) << 33:
            if (original == 0x102000 || original == 0x202000) return 10;
            break;
        case UINT64_C(1) << 40:  
        case UINT64_C(1) << 41:
            if (original == 0x800 || original == 0x1000) return 12;
            break;
        case UINT64_C(1) << 44:  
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
