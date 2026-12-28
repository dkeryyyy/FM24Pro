#include "../host/fm24/fm24_phase_lanes.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    unsigned char g[0x2150], copy[sizeof g], players[12];
    const uint32_t central[] = {8192,1024,128,16};
    PeLanes old, new = {0};
    memset(g, 0xa5, sizeof g);
    memcpy(copy,g,sizeof g);
    pe_lane_read(&old,g);
    pe_lane_init(&new);
    assert(new.grid[0]==9 && new.grid[2]==7);
    for (int i=0; i<12; ++i) {
        uint32_t pos = central[i/3] | ((uint32_t)(i%3)<<20);
        assert(pe_lane_index(pos)==i);
        assert(pe_lane_add(&new,players+i,pos));
        assert(!pe_lane_add(&new,players+i,pos));
    }
    assert(!pe_lane_add(&new,NULL,128));
    assert(!pe_lane_add(&new,players,1));
    assert(pe_lane_index(0x400010)<0);
    assert(new.grid[2]==13 && new.grid[3]==9 && new.grid[5]==9);
    assert(new.centre[0]==3 && new.centre[1]==9 && !new.centre[2]);
    assert(new.midfield[1]==3 && new.midfield[2]==3 && new.midfield[3]==9);
    for (int i=8; i<=12; ++i)
        if (i!=10) assert(pe_lane_add(&new,players,1u<<i));
    assert(new.midfield[0]==4 && new.midfield[3]==13);
    assert(pe_lane_add(&new,players,0x104000));
    assert(pe_lane_add(&new,players,0x8000));
    assert(new.centre[2]==1);
    pe_lane_write(g,&new);
    assert(pe_lane_matches(g,&new));
    g[0x2123]++;
    assert(!pe_lane_matches(g,&new));
    pe_lane_write(g,&old);
    assert(!memcmp(copy,g,sizeof g));
    puts("FM24 manager lanes OK");
    return 0;
}
