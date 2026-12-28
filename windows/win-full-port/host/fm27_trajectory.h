#pragma once
#include <stdint.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static uint32_t fixture_trajectory_next(uint32_t tick) {
    // FM24 v13's second and minute gates both use tick +1 from the boundary.
    return (tick + 3) / 4 * 4 + 1;
}
#include <stdio.h>
#include <math.h>
typedef struct {FILE *file; uint32_t frames; int failed;} TrackFile;
static int track_begin(TrackFile *capture,uint64_t match,const float half[2]){
    if(!capture||!capture->file||ftell(capture->file)!=0||!half||!isfinite(half[0])||
       !isfinite(half[1])||half[0]<=0||half[1]<=0)return 0;
    float half_size[2]={half[0],half[1]};
    uint32_t counters[2] = {0};
    capture->failed = fwrite("FTD1", 1, 4, capture->file) != 4 ||
                      fwrite(&match, 8, 1, capture->file) != 1 ||
                      fwrite(counters, sizeof counters, 1, capture->file) != 1 ||
                      fwrite(half_size, sizeof half_size, 1, capture->file) != 1;
    return !capture->failed;
}
static int track_finish(TrackFile *capture,uint32_t tick){
    if(!capture||!capture->file)return 0;
    int ok = !capture->failed && capture->frames && fseek(capture->file, 12, SEEK_SET) == 0 &&
             fwrite(&tick, 4, 1, capture->file) == 1 &&
             fwrite(&capture->frames, 4, 1, capture->file) == 1;
    return ok;
}
static int track_halftime(unsigned phase,uint32_t tick,int anchor,unsigned *rows){
    if(!rows||anchor<0||*rows>=256)return 0;
    if (phase != 1 && !*rows) return 1;
    if (phase == 7 && tick >= (uint32_t)anchor && tick - (uint32_t)anchor >= 4) return 0;
    if (++*rows < 256) return 1;
    return 0;
}
