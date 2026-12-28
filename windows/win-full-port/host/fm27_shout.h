#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct {unsigned selected,team_task,row[26];} ShoutResult;
/* Only currently playing, identified rows are present in active. */
static bool shout_values(unsigned group,uint64_t value,uint32_t active,
                         const uint32_t position[26],ShoutResult *out){
    if(!out||!position||active>>26)return false;
    const unsigned task = value & 0xffffffffu;
    const uint32_t requested = (uint32_t)(value >> 32);
    if (!((group <= 3 && !requested) || (group == 4 && requested)) ||
        (requested >> 26) || task < 2 || task > 64 || (task & (task - 1))) {
        return false;
    }
    ShoutResult next={0};
    static const uint32_t position_masks[] = {0, 0x7d, 0x3f80, 0x4000};
    uint32_t selected = 0;
    unsigned count=0;
    for(unsigned i=0;i<26;++i){
        if(!(active&(1u<<i)))continue;
        if(++count>11)return false;
        uint32_t bit = 1u << i;
        int target = group == 0 || (requested & bit);
        if (group >= 1 && group <= 3) {
            if(!(position[i]&0x7ffdu))return false;
            target = (position[i] & position_masks[group]) != 0;
        }
        unsigned row_task = target ? task : 1;
        if (row_task == task) {
            selected |= bit;
        }
        next.row[i]=row_task;
    }
    if (!selected || (group == 4 && requested != selected)) {
        return false;
    }
    const unsigned team_task = group == 0 ? task : 1;
    next.selected=selected;
    next.team_task=team_task;
    *out=next;
    return true;
}
