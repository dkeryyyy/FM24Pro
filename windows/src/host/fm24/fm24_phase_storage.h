#pragma once
#include "fm24_phase_lineup.h"
#include "fm24_files.h"
typedef struct {
    char path[PATH_MAX];
    uint32_t career;
    uint32_t team, slot;
} Fm24PhaseSave;

typedef struct {
    uint32_t career, team, slot;
    uint32_t players[FM24_PHASE_STARTERS], position[FM24_PHASE_STARTERS];
} Fm24PhaseSlotHeader;

_Static_assert(sizeof(Fm24PhaseSlotHeader) == 100, "FM24OOP2 slot header layout");

static bool fm24_phase_slot_path(const Fm24PhaseSave *save, char path[PATH_MAX]) {
    int n = snprintf(path, PATH_MAX, "%s.fmpro-oop.%u.%u.%u", save->path,
                     save->career, save->team, save->slot);
    return save->path[0] && n > 0 && n < PATH_MAX && save->slot < 3;
}

static bool fm24_phase_slot_header(FILE *file, const Fm24PhaseSave *save, Fm24PhaseSlotHeader *row) {
    char magic[8];
    return fread(magic, 8, 1, file) == 1 && !memcmp(magic, "FM24OOP2", 8) &&
        fread(row, sizeof *row, 1, file) == 1 && row->career == save->career &&
        row->team == save->team && row->slot == save->slot;
}

static bool fm24_phase_copy_archive(FILE *from, FILE *to) {
    unsigned char buffer[4096];
    size_t count;
    size_t total = 0;
    while ((count = fread(buffer, 1, sizeof buffer, from)) != 0) {
        total += count;
        if (total > 1024 * 1024 || fwrite(buffer, 1, count, to) != count) {
            return false;
        }
    }
    return total > 0 && !ferror(from);
}

/* Continue can reach an autosave before either pitch has been opened.
 * Carry the original native archive to a new filename, without replacing
 * an existing pitch or re-encoding it on the save notification thread. */
static bool fm24_phase_carry_board(const Fm24PhaseSave *from, const char *save_path) {
    Fm24PhaseSave to = *from;
    char source[PATH_MAX], dest[PATH_MAX], tmp[PATH_MAX];
    if (strlen(save_path) >= sizeof to.path) return false;
    strcpy(to.path,save_path);
    if (!fm24_phase_slot_path(from,source) || !fm24_phase_slot_path(&to,dest)) return false;
    if (!strcmp(source,dest) || fm_exists(dest)) return true;
    FILE *input = fm_open(source,"rb");
    if (!input) return false;
    Fm24PhaseSlotHeader row;
    bool valid = fm24_phase_slot_header(input,from,&row) && fgetc(input)!=EOF && !fseek(input,0,SEEK_SET);
    FILE *output = valid ? fm_stage(dest,tmp) : NULL;
    bool ok = output && fm24_phase_copy_archive(input,output);
    ok = fclose(input)==0 && ok;
    return output && fm_finish(output,ok,tmp,dest,false,NULL,NULL);
}

static bool fm24_phase_pack(FILE *package, const Fm24PhaseSlotHeader *header, FILE *encoded) {
    return fwrite("FM24OOP2",8,1,package)==1 && fwrite(header,sizeof *header,1,package)==1 &&
           fm24_phase_copy_archive(encoded,package);
}
