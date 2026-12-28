#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { unsigned slot,played; int first,last; bool playing; } FixtureAppearance;
typedef struct { FixtureAppearance pair[2]; unsigned last_tick; int last_clock; } AppearancePair;
static bool update_minutes(AppearancePair *sub,unsigned tick,int clock,const bool on[2]){
    if(!sub || !on || tick<sub->last_tick || tick>INT32_MAX || clock<0 || sub->last_clock<0)return false;
    int elapsed = clock - sub->last_clock;
    for (int i = 0; i < 2; i++) {
        FixtureAppearance *a = &sub->pair[i];
        if (a->playing && elapsed > 0 && (unsigned)elapsed <= tick - sub->last_tick)
            a->played += (unsigned)elapsed;
        bool playing=on[i];
        if (!a->playing && playing && a->first < 0) a->first = (int)tick;
        if (a->playing && !playing) a->last = (int)tick;
        a->playing = playing;
    }
    sub->last_tick = tick;
    sub->last_clock = clock;
    return true;
}
static int remaining_count(unsigned char regular,int reserve){
    return regular ? regular : (reserve > 0 ? reserve : 0);
}
static bool sub_batch_valid(const AppearancePair *pairs,size_t count,int remaining,
                            int windows,bool same_window,unsigned phase){
    if(!pairs||!count||count>11||windows<0)return false;
    uint32_t used = 0;
    for(size_t i=0;i<count;i++){
        const FixtureAppearance *off=pairs[i].pair,*on=off+1;
        if(off->slot>=32||on->slot>=32||off->slot==on->slot||!off->playing||on->playing)return false;
        uint32_t mask = (1u << off->slot) | (1u << on->slot);
        if(used&mask)return false;
        used |= mask;
    }
    if (windows == 0 && !same_window && (phase < 1 || phase > 3)) {
        return false;
    }
    if ((int)count > remaining) {
        return false;
    }
    return true;
}
