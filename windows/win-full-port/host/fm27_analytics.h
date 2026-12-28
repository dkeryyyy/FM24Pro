#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* Input rows contain business event kinds, not raw event records. */
static size_t pass_events(const uint8_t *kinds,size_t count){
    size_t kept=0;
    for(size_t i=0;i<count;i++){
        unsigned kind=kinds[i];
        if ((kind < 6 || kind > 11) && kind != 50 && kind != 247) continue;
        ++kept;
    }
    return kept;
}
typedef struct { uint16_t key; uint32_t count; const uint8_t (*rows)[15]; } ShotGroup;
typedef struct { uint8_t kind,bytes[20]; } PassRow;
static bool passes_emit(FILE *file,uint64_t match,uint32_t tick,const PassRow *input,uint32_t action_count){
    if(!file||ftell(file)!=0||(!input&&action_count))return false;
    uint32_t count = 0;
    int ok = fwrite("FMP1", 1, 4, file) == 4 && fwrite(&match, 8, 1, file) == 1 &&
             fwrite(&tick, 4, 1, file) == 1 && fwrite(&count, 4, 1, file) == 1;
    for (uint32_t i = 0; ok && i < action_count; i++) {
        uint8_t kind=input[i].kind,row[20];
        if ((kind < 6 || kind > 11) && kind != 50 && kind != 247) continue;
        memcpy(row,input[i].bytes,sizeof row);
        ok = fwrite(row, sizeof row, 1, file) == 1;
        count++;
    }
    ok = ok && fseek(file, 16, SEEK_SET) == 0 && fwrite(&count, 4, 1, file) == 1;
    return ok&&!ferror(file);
}
static bool shot_groups(FILE *file,uint8_t state,uint8_t side,uint8_t slot,uint32_t uid,
                       const ShotGroup *groups,uint32_t group_count,uint32_t *shots){
    if(!file||!groups||!shots||side>1||!uid||!group_count||group_count>UINT16_MAX)return false;
            if (state != 1 && state != 2 && state != 3 && state != 5) return false;
    uint64_t total=*shots;
    for(uint32_t i=0;i<group_count;i++)
        if(groups[i].count>UINT16_MAX||(!groups[i].rows&&groups[i].count)||
           (total+=groups[i].count)>UINT32_MAX)return false;
            fputc(side, file);
            fputc(slot, file);
            fwrite(&uid, 4, 1, file);
            fwrite(&group_count, 4, 1, file);
            for (uint32_t i = 0; i < group_count; i++) {
        uint16_t key=groups[i].key; uint32_t count=groups[i].count;
                uint16_t short_count = (uint16_t)count;
                fwrite(&key, 2, 1, file);
                fwrite(&short_count, 2, 1, file);
                *shots += count;
                for (uint32_t j = 0; j < count; j++) {
            uint8_t packed[15];
            memcpy(packed,groups[i].rows[j],sizeof packed);
                    fwrite(packed, sizeof packed, 1, file);
        }
    }
    return !ferror(file);
}
static bool analytics_begin(FILE *file,uint64_t match,uint32_t tick){
    if(!file||ftell(file)!=0)return false;
    uint32_t recorder_size=0;
    fwrite("FMA2", 1, 4, file);
    fwrite(&match, 8, 1, file);
    fwrite(&tick, 4, 1, file);
    fwrite(&recorder_size, 4, 1, file);
    const long recorder_start = ftell(file);
    return recorder_start==20&&!ferror(file);
}
