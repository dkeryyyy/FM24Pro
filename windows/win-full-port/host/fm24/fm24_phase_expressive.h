#ifndef FMPRO_FM24_PHASE_EXPRESSIVE_H
#define FMPRO_FM24_PHASE_EXPRESSIVE_H

#include <stdint.h>




static inline unsigned pe_expressive_side(uint32_t p) {
    return (p & 0x11248) ? 0 : (p & 0x8924) ? 4 :
           (p & 0x100000) ? 1 : (p & 0x200000) ? 3 : 2;
}

static inline unsigned pe_expressive_line(uint32_t p) {
    return (p & 1) ? 0 : (p & 0x1c) ? 2 : (p & 0xe0) ? 3 :
           (p & 0x700) ? 4 : (p & 0x3800) ? 5 : 6;
}

static inline void pe_expressive(unsigned char *d, const uint32_t positions[11],
                                 const uint64_t roles[11], unsigned mentality) {
    if (mentality < 1 || mentality > 7) return;
    


    unsigned selected = 0, count = 0, strikers = 0;
    const unsigned quota = mentality <= 2 ? 2 : mentality <= 5 ? 3 : 4;
    for (int i = 0; i < 11; ++i) {
        if (roles[i] & UINT64_C(0xa00100114000)) {
            selected |= 1u << i;
            ++count;
        }
        strikers += !!(positions[i] & 0x4000);
    }
    



    static const uint8_t order[] = {11, 10, 40, 9, 7, 49, 27, 6};
    static const uint8_t sides[] = {2, 1, 3, 0, 4};
    const uint64_t eligible = UINT64_C(0x2010008000ec0);
    for (unsigned r = 0; count < quota && r < sizeof order; ++r) {
        if (order[r] == 10 && strikers <= 1) continue;
        for (unsigned s = 0; count < quota && s < sizeof sides; ++s) {
            for (int i = 0; i < 11 && count < quota; ++i) {
                if ((selected & (1u << i)) || roles[i] != (UINT64_C(1) << order[r]) ||
                    pe_expressive_side(positions[i]) != sides[s]) continue;
                selected |= 1u << i;
                ++count;
                if (!(positions[i] & 0x19b6c)) continue;
                for (int j = 0; j < 11 && count < quota; ++j) {
                    if ((selected & (1u << j)) || !(roles[j] & eligible) ||
                        !(positions[j] & 0x19b6c) ||
                        pe_expressive_line(positions[i]) != pe_expressive_line(positions[j])) continue;
                    selected |= 1u << j;
                    ++count;
                }
            }
        }
    }
    for (int i = 0; i < 11; ++i) {
        unsigned char *byte = d + 16*i + 4;
        *byte = (unsigned char)((*byte & ~0x18u) | ((selected & (1u << i)) ? 0x10 : 8));
    }
}
#endif
