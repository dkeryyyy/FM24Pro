#ifndef FMPRO_FM24_PHASE_LANES_H
#define FMPRO_FM24_PHASE_LANES_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* 451732c..45174b4 stores AM, MC, DM, DC in that order. Within a
 * line the order is centre, left, right. Only nominal positions belong
 * here. A transient solver target must never reserve a second channel. */
typedef struct {
    unsigned char *player[12];
    uint8_t grid[7], central_slot[7], flank[4]; /* 444ec24, tactic+410 */
    uint8_t centre[3]; /* 1db9: DC, central midfield including DM and AM, ST */
    uint8_t midfield[4]; /* 2120: wide, DM, AM, total */
} PeLanes;

static inline int pe_lane_index(uint32_t position) {
    unsigned side = position >> 20;
    if (side > 2) return -1;
    switch (position & 0xfffff) {
        case 8192: return (int)side;
        case 1024: return (int)side + 3;
        case 128: return (int)side + 6;
        case 16: return (int)side + 9;
        default: return -1;
    }
}

static inline void pe_lane_init(PeLanes *v) {
    memset(v, 0, sizeof *v);
    memset(v->grid, 7, sizeof v->grid);
    v->grid[0] = 9;
}

/* Mirror 450dff4's on-pitch roster path. Unlike the pre-match board,
 * it counts only bit 14 as ST. No opponent fields or player ratings. */
static inline bool pe_lane_add(PeLanes *v, unsigned char *p, uint32_t position) {
    if (!p || !position || (position & 1)) return false;
    int lane = pe_lane_index(position);
    if (lane >= 0) {
        if (v->player[lane]) return false;
        v->player[lane] = p;
    }
    /* 444f108 checks the nominal central slot, including the third
     * central flag. 4837fc4 uses the resulting grid to space teammates.
     * Width instructions and native blending still run after the lookup. */
    if (((position & 0x6490) && !(position & 0x300000)) || (position & 0x400000)) {
        unsigned line = (position & 0x1c) ? 2 : (position & 0xe0) ? 3 :
                        (position & 0x700) ? 4 : (position & 0x3800) ? 5 : 6;
        v->central_slot[line] = 1;
        v->grid[line] = line == 2 ? 13 : 9;
    }
    if (position == 8) v->flank[0] = 1;
    if (position == 4) v->flank[1] = 1;
    if (position & 0x1200) v->flank[2] = 1;
    if (position & 0x0900) v->flank[3] = 1;
    if (position & 16) ++v->centre[0];
    else if (position & 0x4000) ++v->centre[2];
    else if (position & 0x2480) {
        ++v->centre[1];
        ++v->midfield[3];
        if (position & 128) ++v->midfield[1];
        if (position & 8192) ++v->midfield[2];
    } else if (position & 0x1b00) {
        ++v->midfield[0];
        ++v->midfield[3];
    }
    return true;
}

#ifdef FM24_EPIC_ENGINE
#define PE_LANE(win,mac) (win)
#else
#define PE_LANE(win,mac) (mac)
#endif
static inline void pe_lane_read(PeLanes *v, const unsigned char *g) {
    memcpy(v->player, g+PE_LANE(0x2070,0x2080), sizeof v->player);
    memcpy(v->grid, g+PE_LANE(0x1840,0x1830), sizeof v->grid);
    memcpy(v->central_slot, g+PE_LANE(0x1847,0x1837), sizeof v->central_slot);
    memcpy(v->flank, g+PE_LANE(0x184e,0x183e), sizeof v->flank);
    memcpy(v->centre, g+PE_LANE(0x1da9,0x1db9), sizeof v->centre);
    memcpy(v->midfield, g+PE_LANE(0x2110,0x2120), sizeof v->midfield);
}
static inline void pe_lane_write(unsigned char *g, const PeLanes *v) {
    memcpy(g+PE_LANE(0x2070,0x2080), v->player, sizeof v->player);
    memcpy(g+PE_LANE(0x1840,0x1830), v->grid, sizeof v->grid);
    memcpy(g+PE_LANE(0x1847,0x1837), v->central_slot, sizeof v->central_slot);
    memcpy(g+PE_LANE(0x184e,0x183e), v->flank, sizeof v->flank);
    memcpy(g+PE_LANE(0x1da9,0x1db9), v->centre, sizeof v->centre);
    memcpy(g+PE_LANE(0x2110,0x2120), v->midfield, sizeof v->midfield);
}
static inline bool pe_lane_matches(const unsigned char *g, const PeLanes *v) {
    return memcmp(g+PE_LANE(0x2070,0x2080), v->player, sizeof v->player)==0 &&
           memcmp(g+PE_LANE(0x1840,0x1830), v->grid, sizeof v->grid)==0 &&
           memcmp(g+PE_LANE(0x1847,0x1837), v->central_slot, sizeof v->central_slot)==0 &&
           memcmp(g+PE_LANE(0x184e,0x183e), v->flank, sizeof v->flank)==0 &&
           memcmp(g+PE_LANE(0x1da9,0x1db9), v->centre, sizeof v->centre)==0 &&
           memcmp(g+PE_LANE(0x2110,0x2120), v->midfield, sizeof v->midfield)==0;
}
#endif
