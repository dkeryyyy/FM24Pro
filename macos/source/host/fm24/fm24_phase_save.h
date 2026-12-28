#ifndef FM24_PHASE_SAVE_H
#define FM24_PHASE_SAVE_H

#include "fm24_phase_archive.h"
#include "fm24_phase_lineup.h"

#include <expat.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
    return n > 0 && n < PATH_MAX && save->slot < 3;
}

static bool fm24_phase_slot_header(FILE *file, const Fm24PhaseSave *save, Fm24PhaseSlotHeader *row) {
    char magic[8];
    return fread(magic, 8, 1, file) == 1 && !memcmp(magic, "FM24OOP2", 8) &&
        fread(row, sizeof *row, 1, file) == 1 && row->career == save->career &&
        row->team == save->team && row->slot == save->slot;
}

typedef struct {
    char magic[8];
    uint32_t career;
    uint32_t team;
    uint32_t players[FM24_PHASE_STARTERS];
} Fm24PhaseSaveHeader;

static const char fm24_phase_save_magic[] = "FM24OOP1";
static const char fm24_phase_recent_save_name[] = "last_saved_game.xml";

static bool fm24_phase_preferences_path(char path[PATH_MAX]) {
    const char *home = getenv("HOME");
    if (!home) {
        return false;
    }
    const int length = snprintf(path, PATH_MAX,
        "%s/Library/Application Support/Sports Interactive/Football Manager 2024/"
        "Preferences/version 1", home);
    return length >= 0 && length < PATH_MAX;
}

static void XMLCALL fm24_phase_saved_path_element(void *output, const char *element,
                                                   const char **attributes) {
    if (strcmp(element, "string") != 0) {
        return;
    }
    const char *id = NULL;
    const char *value = NULL;
    for (size_t index = 0; attributes[index]; index += 2) {
        if (strcmp(attributes[index], "id") == 0) {
            id = attributes[index + 1];
        } else if (strcmp(attributes[index], "value") == 0) {
            value = attributes[index + 1];
        }
    }
    if (id && strcmp(id, "value") == 0 && value && strlen(value) < PATH_MAX) {
        strcpy(output, value);
    }
}

static bool fm24_phase_recent_save(char path[PATH_MAX]) {
    char directory[PATH_MAX];
    if (!fm24_phase_preferences_path(directory)) {
        return false;
    }
    char preference[PATH_MAX];
    const int length = snprintf(preference, sizeof preference, "%s/%s",
                                directory, fm24_phase_recent_save_name);
    if (length < 0 || (size_t)length >= sizeof preference) {
        return false;
    }
    FILE *input = fopen(preference, "rb");
    if (!input) {
        return false;
    }
    char document[8192];
    const size_t bytes = fread(document, 1, sizeof document, input);
    const bool complete = feof(input) && !ferror(input);
    fclose(input);
    XML_Parser parser = complete ? XML_ParserCreate(NULL) : NULL;
    if (!parser) {
        return false;
    }
    path[0] = '\0';
    XML_SetUserData(parser, path);
    XML_SetStartElementHandler(parser, fm24_phase_saved_path_element);
    const bool parsed = XML_Parse(parser, document, (int)bytes, XML_TRUE) == XML_STATUS_OK;
    XML_ParserFree(parser);
    return parsed && path[0];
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
    if (strlcpy(to.path, save_path, sizeof to.path) >= sizeof to.path ||
        !fm24_phase_slot_path(from, source) || !fm24_phase_slot_path(&to, dest)) return false;
    if (!strcmp(source, dest) || access(dest, F_OK) == 0) return true;
    int n = snprintf(tmp, sizeof tmp, "%s.XXXXXX", dest);
    if (n < 0 || n >= (int)sizeof tmp) return false;
    FILE *input = fopen(source, "rb");
    if (!input) return false;
    Fm24PhaseSlotHeader row;
    bool valid = fm24_phase_slot_header(input, from, &row) && fgetc(input) != EOF;
    rewind(input);
    int fd = valid ? mkstemp(tmp) : -1;
    FILE *output = fd >= 0 ? fdopen(fd, "wb") : NULL;
    bool ok = false;
    if (output) {
        bool copied = fm24_phase_copy_archive(input, output);
        ok = fclose(output) == 0 && copied && link(tmp, dest) == 0;
    } else if (fd >= 0) {
        close(fd);
    }
    if (fd >= 0) unlink(tmp);
    fclose(input);
    return ok;
}

static bool fm24_phase_archive_file(uintptr_t image, const Fm24PhaseSave *save,
                                 void *formation, uint32_t players[FM24_PHASE_STARTERS],
                                 bool write, const uint32_t *legacy_xi) {
    char sidecar[PATH_MAX];
    char pending[PATH_MAX];
    if (!fm24_phase_slot_path(save,sidecar)) return false;
    if (legacy_xi && (write || save->slot || access(sidecar,F_OK)==0 ||
        snprintf(sidecar,sizeof sidecar,"%s.fmpro-oop",save->path)>=(int)sizeof sidecar)) return false;
    const int pending_length = snprintf(pending, sizeof pending, "%s.XXXXXX", sidecar);
    if (pending_length < 0 || (size_t)pending_length >= sizeof pending) {
        return false;
    }
    FILE *package = NULL;
    if (write) {
        const int fd = mkstemp(pending);
        if (fd < 0) {
            return false;
        }
        package = fdopen(fd, "wb");
        if (!package) {
            close(fd);
            unlink(pending);
            return false;
        }
    } else {
        package = fopen(sidecar, "rb");
        if (!package) {
            return false;
        }
    }

    Fm24PhaseSlotHeader header = {.career = save->career, .team = save->team, .slot=save->slot};
    bool success = false;
    if (legacy_xi) {
        Fm24PhaseSaveHeader old;
        if (fread(&old,sizeof old,1,package)!=1 || memcmp(old.magic,fm24_phase_save_magic,8) ||
            old.career!=save->career || old.team!=save->team ||
            !fm24_phase_same_xi(old.players,legacy_xi)) {
            fclose(package);
            return false;
        }
        memcpy(header.players,old.players,sizeof old.players);
    }
    char directory[PATH_MAX];
    char archive[PATH_MAX];
    const int archive_length = fm24_phase_archive_directory(image, directory, sizeof directory)
        ? snprintf(archive, sizeof archive, "%s/fmpro-off-ball-XXXXXX.tac", directory) : -1;
    const int archive_fd = archive_length > 0 && (size_t)archive_length < sizeof archive
        ? mkstemps(archive, 4) : -1;
    if (archive_fd >= 0) {
        close(archive_fd);
        if (write) {
            for (int i=0;i<11;++i)
                memcpy(&header.position[i],(uint8_t *)formation+0x38+0x48*i,4);
            memcpy(header.players, players, sizeof header.players);
            if (fm24_phase_archive(image, formation, archive, true)) {
                FILE *encoded = fopen(archive, "rb");
                if (encoded) {
                    success = fwrite("FM24OOP2",8,1,package)==1 && fwrite(&header, sizeof header, 1, package) == 1 &&
                        fm24_phase_copy_archive(encoded, package);
                    fclose(encoded);
                }
            }
        } else if (legacy_xi || fm24_phase_slot_header(package,save,&header)) {
            FILE *encoded = fopen(archive, "wb");
            if (encoded) {
                const bool copied = fm24_phase_copy_archive(package, encoded);
                success = fclose(encoded) == 0 && copied &&
                    fm24_phase_archive(image, formation, archive, false);
                if (success) {
                    memcpy(players, header.players, sizeof header.players);
                } else {
                    fputs("[FMPro] Could not read stored off-ball tactic\n", stderr);
                }
            }
        }
        unlink(archive);
    }

    if (write && success) {
        success = fflush(package) == 0 && fsync(fileno(package)) == 0;
    }
    success = fclose(package) == 0 && success;
    if (write && !(success && rename(pending, sidecar) == 0)) {
        unlink(pending);
        return false;
    }
    return success;
}

static bool fm24_phase_save_file(uintptr_t image,const Fm24PhaseSave *save,void *formation,
                                 uint32_t players[FM24_PHASE_STARTERS],bool write) {
    return fm24_phase_archive_file(image,save,formation,players,write,NULL);
}
#endif
