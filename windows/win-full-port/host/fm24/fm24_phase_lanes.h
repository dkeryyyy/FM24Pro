#ifndef FMPRO_FM24_PHASE_LANES_H
#define FMPRO_FM24_PHASE_LANES_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>




typedef struct {
    unsigned char *player[12];
    uint8_t grid[7], central_slot[7], flank[4];  
    uint8_t centre[3];  
    uint8_t midfield[4];  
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



static inline bool pe_lane_add(PeLanes *v, unsigned char *p, uint32_t position) {
    if (!p || !position || (position & 1)) return false;
    int lane = pe_lane_index(position);
    if (lane >= 0) {
        if (v->player[lane]) return false;
        v->player[lane] = p;
    }
    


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
#endif
