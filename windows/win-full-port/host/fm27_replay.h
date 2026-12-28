#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { FILE *file; uint32_t frames; bool failed; } ReplayFile;
static bool replay_begin(ReplayFile *r,FILE *file,uint64_t match){
    if(!r||!file||ftell(file)!=0)return false;
    ReplayFile fixture_replay={.file=file};
        const uint32_t footer_fields[2] = {0, 0};
        fixture_replay.failed = fwrite("FRP1", 1, 4, fixture_replay.file) != 4 ||
            fwrite(&match, sizeof match, 1, fixture_replay.file) != 1 ||
            fwrite(footer_fields, sizeof footer_fields, 1, fixture_replay.file) != 1;
    *r=fixture_replay;
    return !r->failed;
}
static bool replay_frame(ReplayFile *r,int32_t time_key,uint32_t tick,const uint8_t meta[16],
                         const uint8_t *source,size_t length){
    if(!r||!r->file||r->failed||!source||!meta||!length||length>1024*1024||r->frames==UINT32_MAX)return false;
    FILE *file=r->file; uint8_t metadata[16];memcpy(metadata,meta,sizeof metadata);
    uint32_t row[3] = { (uint32_t)time_key, tick, (uint32_t)length };
    r->failed = fwrite(row, sizeof row, 1, file) != 1 ||
        fwrite(metadata, sizeof metadata, 1, file) != 1 ||
        fwrite(source, 1, (size_t)length, file) != length;
    if(!r->failed)++r->frames;
    return !r->failed;
}
static bool replay_end(ReplayFile *r,uint32_t tick,unsigned phase){
    if(!r||!r->file||r->failed||!r->frames||phase!=5)return false;
    FILE *file=r->file;ReplayFile fixture_replay=*r;
    return
            fseek(file, 12, SEEK_SET) == 0 && fwrite(&tick, sizeof tick, 1, file) == 1 &&
            fwrite(&fixture_replay.frames, sizeof fixture_replay.frames, 1, file) == 1;
}
