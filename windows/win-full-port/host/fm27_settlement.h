#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static int settlement_sides(const char *team_capture){
    unsigned capture_sides = 0;
    if (team_capture && *team_capture) {
        if (!strcmp(team_capture, "side0")) capture_sides = 1;
        else if (!strcmp(team_capture, "side1")) capture_sides = 2;
        else if (!strcmp(team_capture, "both")) capture_sides = 3;
        else return -1;
    }
    return (int)capture_sides;
}
/* Opaque caller-owned example data. No acquisition of records. */
static bool settlement_emit(FILE *file,uint64_t match,uint32_t tick,uint32_t clock,
    int injury_count,const uint8_t *injuries,const uint8_t *bytes,size_t size){
    if(!file||!bytes||!size||size>UINT32_MAX||!injuries||
        injury_count < 0 || injury_count > 100 ||
        ftell(file)!=0)return false;
    int saved;
            const uint32_t fields[4] = {tick, clock, (uint32_t)injury_count, (uint32_t)size};
            saved = fwrite("FMS1", 1, 4, file) == 4 &&
                    fwrite(&match, sizeof match, 1, file) == 1 &&
                    fwrite(fields, sizeof fields, 1, file) == 1 &&
                    fwrite(injuries, 16, (size_t)injury_count, file) == (size_t)injury_count &&
                    fwrite(bytes, 1, size, file) == size;
    return saved!=0;
}
