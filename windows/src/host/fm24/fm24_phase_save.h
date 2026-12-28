#ifndef FM24_PHASE_SAVE_H
#define FM24_PHASE_SAVE_H

#include "fm24_phase_archive.h"
#include "fm24_phase_lineup.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdio.h>
#define access _access
#define close    _close
#define unlink   _unlink
#ifndef F_OK
#define F_OK 0
#endif
/* mkstemps is POSIX-only; provide a Windows replacement (template with a run
 * of 'X' followed by a fixed-length suffix, e.g. "....XXXXXX.tac", suffix 4). */
static int fm_mkstemps(char *tmpl, int suffixlen) {
    char path[PATH_MAX];
    if (!tmpl) return -1;
    strcpy(path, tmpl);
    size_t len = strlen(path);
    if (suffixlen <= 0 || (size_t)suffixlen > len) return -1;
    char *suffix = path + len - suffixlen;      /* fixed suffix, e.g. ".tac" */
    char *xs = suffix;
    while (xs > path && xs[-1] == 'X') xs--;
    int n_x = (int)(suffix - xs);
    if (n_x <= 0) return -1;
    for (int attempt = 0; attempt < 4096; attempt++) {
        char token[16];
        snprintf(token, sizeof token, "%04d%04d%04d",
                 (int)(GetCurrentProcessId() & 0xffff),
                 (int)(GetTickCount() & 0xffff), attempt & 0xffff);
        int tlen = (int)strlen(token);
        for (int i = 0; i < n_x; i++) xs[i] = token[i % tlen];
        int fd = _open(path, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY,
                       _S_IREAD | _S_IWRITE);
        if (fd >= 0) return fd;
        if (_access(path, F_OK) != 0) break;    /* a real error, not EEXIST */
    }
    return -1;
}
#define mkstemps fm_mkstemps
#else
#include <expat.h>
#include <unistd.h>
#endif
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fm24_phase_storage.h"
typedef struct {
    char magic[8];
    uint32_t career;
    uint32_t team;
    uint32_t players[FM24_PHASE_STARTERS];
} Fm24PhaseSaveHeader;

static const char fm24_phase_save_magic[] = "FM24OOP1";
static const char fm24_phase_recent_save_name[] = "last_saved_game.xml";

static bool fm24_phase_preferences_path(char path[PATH_MAX]) {
#ifdef _WIN32
    /* Legacy preferences lookup. */
    static const char *kRootSuffix[] = {
        "\\Documents\\Sports Interactive\\Football Manager 2024\\Preferences\\version 1",
        "\\OneDrive\\Documents\\Sports Interactive\\Football Manager 2024\\Preferences\\version 1",
    };
    const char *up = getenv("USERPROFILE");
    if (!up) up = "C:\\Users";
    for (size_t r = 0; r < sizeof kRootSuffix / sizeof kRootSuffix[0]; r++) {
        int length = snprintf(path, PATH_MAX, "%s%s", up, kRootSuffix[r]);
        if (length > 0 && (size_t)length < PATH_MAX &&
            GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
            return true;
    }
    /* No probe hit: return the first candidate so the caller still has a path
     * (the module is gated off until this is confirmed live). */
    return snprintf(path, PATH_MAX, "%s%s", up, kRootSuffix[0]) > 0;
#else
    const char *home = getenv("HOME");
    if (!home) {
        return false;
    }
    const int length = snprintf(path, PATH_MAX,
        "%s/Library/Application Support/Sports Interactive/Football Manager 2024/"
        "Preferences/version 1", home);
    return length >= 0 && length < PATH_MAX;
#endif
}

#ifndef _WIN32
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
#endif

#ifdef _WIN32
/* Built-in extractor for FM's flat last_saved_game.xml, which stores the
 * recent save as <string id="value" value="PATH" .../>. We scan for the
 * id="value" token and lift the value="..." attribute out of that same tag.
 * This replaces expat (not cross-compiled) for this one flat file. */
static bool fm24_phase_recent_save(char path[PATH_MAX]) {
    char directory[PATH_MAX];
    if (!fm24_phase_preferences_path(directory)) return false;
    char preference[PATH_MAX];
    if (snprintf(preference, sizeof preference, "%s/%s", directory,
                 fm24_phase_recent_save_name) < 0) return false;
    FILE *input = fopen(preference, "rb");
    if (!input) return false;
    char document[8192];
    const size_t bytes = fread(document, 1, sizeof document - 1, input);
    document[bytes] = '\0';
    fclose(input);
    path[0] = '\0';
    const char *p = document;
    while ((p = strstr(p, "id=\"value\"")) != NULL) {
        const char *tag_start = p;
        while (tag_start > document && tag_start[-1] != '<') tag_start--;
        const char *tag_end = strchr(tag_start, '>');
        const char *v = strstr(tag_start, "value=\"");
        if (tag_end && v && v < tag_end) {
            v += 7;
            const char *vend = strchr(v, '"');
            if (vend && vend <= tag_end) {
                size_t len = (size_t)(vend - v);
                if (len < PATH_MAX) { memcpy(path, v, len); path[len] = '\0'; }
            }
        }
        if (path[0]) break;
        p = tag_end ? tag_end + 1 : p + 10;
    }
    return path[0] != '\0';
}
#else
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
#endif

static bool fm24_phase_archive_file(uintptr_t image, const Fm24PhaseSave *save,
                                 void *formation, uint32_t players[FM24_PHASE_STARTERS],
                                 bool write, const uint32_t *legacy_xi) {
    char sidecar[PATH_MAX];
    char pending[PATH_MAX];
    if (!fm24_phase_slot_path(save,sidecar)) return false;
    if (legacy_xi && (write || save->slot || access(sidecar,F_OK)==0 ||
        snprintf(sidecar,sizeof sidecar,"%s.fmpro-oop",save->path)>=(int)sizeof sidecar)) return false;
    FILE *package = write ? fm_stage(sidecar,pending) : fm_open(sidecar,"rb");
    if (!package) return false;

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
                    success = fm24_phase_pack(package,&header,encoded);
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

    return write ? fm_finish(package,success,pending,sidecar,true,NULL,NULL)
                 : fclose(package)==0 && success;
}

static bool fm24_phase_save_file(uintptr_t image,const Fm24PhaseSave *save,void *formation,
                                 uint32_t players[FM24_PHASE_STARTERS],bool write) {
    return fm24_phase_archive_file(image,save,formation,players,write,NULL);
}
#endif
