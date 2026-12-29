#ifndef FMPRO_FM24_PHASE_REPLAY_H
#define FMPRO_FM24_PHASE_REPLAY_H

/* Epic uses its verified opening seed, not the Mac report offsets.
 * Only scalar player/role data crosses the file boundary. The separate
 * FMRW format carries the opponent club ID for an additional binding check. */
#include <stddef.h>
#include "fm24_files.h"
#ifndef _WIN32
#include <dirent.h>
#include <sys/stat.h>
#endif

enum {
    PE_FILE_VERSION = 1, PE_CATALOG_VERSION = 1, /* bump for incompatible role/PI changes */
    PE_FILE_LIMIT = 512 * 1024, PE_DIRECTORY_LIMIT = 4 * 1024 * 1024,
    PE_FILE_NAME = 52
};
typedef struct {
    uint32_t crc, magic, version, catalog, length;
    uint32_t career, team, seed, opponent, kickoff;
    uint32_t humans, opponents;
} PeFileHeader;
typedef struct {
    uint32_t from, match_board, count;
    PeBoard board;
} PeFileBoard;
typedef struct {
    uint32_t from, manager, position[PE_XI], right[PE_XI];
    uint64_t id[PE_XI], mask[PE_XI];
} PeFileAi;
_Static_assert(sizeof(PeFileHeader) == 48 && sizeof(PeFileBoard) == 108 &&
               sizeof(PeFileAi) == 272, "replay scalar layout");

static uint32_t pe_crc(const void *data, size_t n) {
    const uint8_t *p = data;
    uint32_t crc = UINT32_MAX;
    while (n--) {
        crc ^= *p++;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return ~crc;
}

static void pe_file_name(const PeFileHeader *h, char name[PE_FILE_NAME]) {
    snprintf(name, PE_FILE_NAME, "ep-%08x-%08x-%08x-%08x-%08x.fmr",
             h->career, h->team, h->seed, h->opponent, h->kickoff);
}

/* Copies are taken with pe_lock held. Encoding only the active tactic
 * prevents another career's editor rows leaking into this match. */
typedef struct PePending {
    struct PePending *next;
    PeFileHeader header;
    unsigned char body[];
} PePending;
static PePending *pe_pending, **pe_pending_tail = &pe_pending;
static size_t pe_pending_bytes;
static unsigned pe_pending_count;
static bool pe_disk_ready;

static bool pe_replay_row(const Fm24TacticsRoleRecord *row, const PeFixture *key) {
    return row->career == key->career && row->team == key->team && !row->tactic;
}

static void pe_queue_history(const PeHistory *h) {
    const PeFixture *key = &h->key;
    if (!pe_disk_ready || !h->opening || !key->opening ||
        !h->latest || !h->opponent || !h->opponent->team || h->opponent->team == UINT32_MAX ||
        h->opponent->team == key->team || pe_pending_count >= PE_HISTORY ||
        (!h->registered && !h->latest->match_board)) return;
    size_t length = sizeof(PeFileHeader);
    const PeRevision *first = NULL;
    for (const PeRevision *r = h->latest; r; r = r->previous) {
        if (r->wait_xi || r->from > pe_frontier || r->board.career != key->career ||
            r->board.team != key->team || (length += sizeof(PeFileBoard)) > PE_FILE_LIMIT) return;
        first = r;
        for (size_t i = 0; i < r->roles.count; ++i)
            if (pe_replay_row(&r->roles.rows[i], key) &&
                (length += sizeof(Fm24TacticsRoleRecord)) > PE_FILE_LIMIT) return;
    }
    if (!first || first->from || !pe_valid_xi(first->board.uid, false)) return;
    for (const PeAiRevision *a = h->opponent; a; a = a->previous)
        if (a->team != h->opponent->team || (length += sizeof(PeFileAi)) > PE_FILE_LIMIT) return;
    if (pe_pending_bytes + length > PE_DIRECTORY_LIMIT) return;
    PePending *copy = malloc(offsetof(PePending, header) + length);
    if (!copy) return;
    copy->header = (PeFileHeader){
        .magic = UINT32_C(0x57524d46), .version = PE_FILE_VERSION, .catalog = PE_CATALOG_VERSION,
        .length = (uint32_t)length, .career = key->career, .team = key->team,
        .seed = key->opening, .opponent = h->opponent->team,
        .kickoff = pe_crc(first->board.uid, sizeof first->board.uid)
    };
    unsigned char *p = copy->body;
    for (const PeRevision *r = h->latest; r; r = r->previous) {
        PeFileBoard board = {.from=r->from, .match_board=r->match_board, .board=r->board};
        unsigned char *start = p;
        p += sizeof board;
        for (size_t i = 0; i < r->roles.count; ++i) {
            const Fm24TacticsRoleRecord *row = &r->roles.rows[i];
            if (!pe_replay_row(row, key)) continue;
            memcpy(p, row, sizeof *row);
            p += sizeof *row;
            ++board.count;
        }
        memcpy(start, &board, sizeof board);
        ++copy->header.humans;
    }
    for (const PeAiRevision *a = h->opponent; a; a = a->previous) {
        PeFileAi side = {.from=a->from, .manager=a->manager};
        for (int i = 0; i < PE_XI; ++i) {
            const Fm27Role *role = &fm27_roles[a->roles[i]->role_index];
            side.position[i] = a->position[i];
            side.right[i] = a->right[i];
            side.id[i] = role->role_id;
            side.mask[i] = role->role_mask;
        }
        memcpy(p, &side, sizeof side);
        p += sizeof side;
        ++copy->header.opponents;
    }
    /* Preserve archival order when multiple solver rollovers coalesce. */
    copy->next = NULL;
    *pe_pending_tail = copy;
    pe_pending_tail = &copy->next;
    pe_pending_bytes += length;
    ++pe_pending_count;
}

static bool pe_decode_ai(PeAiRevision *a, const PeFileAi *row) {
    a->from = row->from;
    a->manager = row->manager;
    unsigned used = 0;
    for (int i = 0; i < PE_XI; ++i) {
        uint32_t j = row->right[i], pos = row->position[i];
        if (j >= PE_XI || (!i != !j) || (used & (1u << j)) || !pe_position(pos, i)) return false;
        for (int k = 0; k < i; ++k) if (row->position[k] == pos) return false;
        used |= 1u << j;
        a->position[i] = pos;
        a->right[i] = j;
        const Fm27RolePosition *menu = fm27_role_position(FM27_OUT_OF_POSSESSION, pos);
        if (!menu) return false;
        for (unsigned k = 0; k < menu->candidate_count; ++k) {
            const Fm27Role *role = &fm27_roles[menu->candidates[k].role_index];
            if (role->role_id == row->id[i] && role->role_mask == row->mask[i])
                a->roles[i] = &menu->candidates[k];
        }
        if (!a->roles[i]) return false;
    }
    return true;
}

/* Decode into a private owner. The caller disposes even a partial chain.
 * Nodes are newest first, including the last change on an equal tick. */
static bool pe_decode_history(PeHistory *out, const char *name, const unsigned char *bytes, size_t len) {
    PeFileHeader h;
    if (len < sizeof h || len > PE_FILE_LIMIT) return false;
    memcpy(&h, bytes, sizeof h);
    char expected[PE_FILE_NAME];
    pe_file_name(&h, expected);
    if (h.magic != UINT32_C(0x57524d46) || h.version != PE_FILE_VERSION ||
        h.catalog != PE_CATALOG_VERSION || h.length != len || strcmp(name, expected) ||
        h.crc != pe_crc(bytes+4, len-4) || !h.career || !h.team || !h.seed ||
        !h.opponent || h.opponent == UINT32_MAX || h.team == h.opponent ||
        !h.humans || !h.opponents ||
        h.humans > len / sizeof(PeFileBoard) || h.opponents > len / sizeof(PeFileAi)) return false;
    out->key = (PeFixture){h.career, h.team, h.seed};
    const unsigned char *p = bytes + sizeof h, *end = bytes + len;
    PeRevision **link = &out->latest;
    uint32_t last = UINT32_MAX;
    for (unsigned n = 0; n < h.humans; ++n) {
        PeFileBoard b;
        if ((size_t)(end-p) < sizeof b) return false;
        memcpy(&b, p, sizeof b);
        p += sizeof b;
        if (b.from > last || b.match_board > 1 || (n+1 < h.humans && !b.match_board) ||
            b.board.career != h.career ||
            b.board.team != h.team || !pe_validate_board(&b.board, b.match_board) ||
            b.count > (size_t)(end-p) / sizeof(Fm24TacticsRoleRecord)) return false;
        if (n+1 == h.humans && (b.from || !pe_valid_xi(b.board.uid, false) ||
            h.kickoff != pe_crc(b.board.uid, sizeof b.board.uid))) return false;
        PeRevision *r = *link = calloc(1, sizeof *r);
        if (!r) return false;
        link = &r->previous;
        r->from = last = b.from;
        r->match_board = b.match_board;
        r->board = b.board;
        if (!b.count) continue;
        size_t size = b.count * sizeof *r->roles.rows;
        if (!(r->roles.rows = malloc(size))) return false;
        memcpy(r->roles.rows, p, size);
        p += size;
        r->roles.count = b.count;
        for (unsigned i = 0; i < b.count; ++i)
            if (!pe_replay_row(&r->roles.rows[i], &out->key) ||
                !fm24_tactics_role_record_valid(&r->roles.rows[i])) return false;
    }
    if ((size_t)(end-p) != h.opponents * sizeof(PeFileAi)) return false;
    PeAiRevision **opponent = &out->opponent;
    last = UINT32_MAX;
    for (unsigned n = 0; n < h.opponents; ++n) {
        PeFileAi row;
        memcpy(&row, p, sizeof row);
        p += sizeof row;
        PeAiRevision *a = *opponent = calloc(1, sizeof *a);
        if (!a || row.from > last || !pe_decode_ai(a, &row)) return false;
        a->team = h.opponent;
        last = row.from;
        opponent = &a->previous;
    }
    return true;
}

/* Only UI publication and shutdown perform I/O. Lock order: disk, then
 * engine. Never retain pointers into a borrowed revision while writing. */
static pthread_mutex_t pe_disk_lock = PTHREAD_MUTEX_INITIALIZER;
static char pe_directory[PATH_MAX];
typedef struct {
    char name[PE_FILE_NAME];
    uint64_t modified;
    size_t length;
} PeDiskEntry;

static bool pe_owned_name(const char *name) {
    if (strncmp(name, "ep-", 3)) return false;
    const char *p = name+3;
    for (int i = 0; i < 5; ++i) {
        if (i && *p++ != '-') return false;
        if (strspn(p, "0123456789abcdef") != 8) return false;
        p += 8;
    }
    return !strcmp(p, ".fmr");
}

static bool pe_path(char path[PATH_MAX], const char *leaf) {
    int n = snprintf(path, PATH_MAX, "%s/%s", pe_directory, leaf);
    return n > 0 && n < PATH_MAX;
}

static bool pe_folder(bool create) {
#ifdef _WIN32
    wchar_t path[PATH_MAX];
    if (!fm_wide(pe_directory, path)) return false;
    if (create && CreateDirectoryW(path, NULL)) return true;
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) &&
           !(a & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    struct stat st;
    if (create && !mkdir(pe_directory, 0700)) return true;
    return !lstat(pe_directory, &st) && S_ISDIR(st.st_mode) && st.st_uid == geteuid();
#endif
}

static void pe_consider_file(PeDiskEntry *entries, size_t *count, size_t *total,
                             const char *name, uint64_t length, uint64_t modified, bool prune) {
    char path[PATH_MAX];
    if (!pe_owned_name(name)) return;
    if (length < sizeof(PeFileHeader) || length > PE_FILE_LIMIT) {
        if (prune && pe_path(path, name)) fm_unlink(path);
        return;
    }
    size_t at = (*count)++;
    while (at && (modified > entries[at-1].modified ||
           (modified == entries[at-1].modified && strcmp(name, entries[at-1].name) > 0))) {
        entries[at] = entries[at-1];
        --at;
    }
    entries[at] = (PeDiskEntry){.length=(size_t)length, .modified=modified};
    memcpy(entries[at].name, name, strlen(name)+1);
    *total += (size_t)length;
    while (*count > PE_HISTORY || *total > PE_DIRECTORY_LIMIT) {
        *total -= entries[--*count].length;
        if (prune && pe_path(path, entries[*count].name)) fm_unlink(path);
    }
}

/* Enumerate only our own regular files. Keep bounded scratch space even
 * when several careers or game processes share the same user directory. */
static size_t pe_file_list(PeDiskEntry entries[PE_HISTORY+1], bool prune) {
    size_t count = 0, total = 0;
    if (!pe_folder(false)) return 0;
#ifdef _WIN32
    char path[PATH_MAX];
    wchar_t pattern[PATH_MAX];
    if (!pe_path(path, "ep-*.fmr") || !fm_wide(path, pattern)) return 0;
    WIN32_FIND_DATAW row;
    HANDLE scan = FindFirstFileW(pattern, &row);
    if (scan == INVALID_HANDLE_VALUE) return 0;
    do {
        if (row.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        char name[PE_FILE_NAME];
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, row.cFileName, -1,
                                 name, sizeof name, NULL, NULL)) continue;
        uint64_t length = ((uint64_t)row.nFileSizeHigh << 32) | row.nFileSizeLow;
        uint64_t modified;
        memcpy(&modified, &row.ftLastWriteTime, sizeof modified);
        pe_consider_file(entries, &count, &total, name, length, modified, prune);
    } while (FindNextFileW(scan, &row));
    FindClose(scan);
#else
    DIR *scan = opendir(pe_directory);
    if (!scan) return 0;
    struct dirent *entry;
    while ((entry = readdir(scan))) {
        struct stat st;
        if (!pe_owned_name(entry->d_name) ||
            fstatat(dirfd(scan), entry->d_name, &st, AT_SYMLINK_NOFOLLOW) ||
            !S_ISREG(st.st_mode) || st.st_uid != geteuid()) continue;
        uint64_t modified = (uint64_t)st.st_mtime * 1000000000u;
#ifdef __APPLE__
        modified += st.st_mtimespec.tv_nsec;
#else
        modified += st.st_mtim.tv_nsec;
#endif
        pe_consider_file(entries, &count, &total, entry->d_name, st.st_size, modified, prune);
    }
    closedir(scan);
#endif
    return count;
}

static bool pe_read_history(const PeDiskEntry *entry, PeHistory *out) {
    char path[PATH_MAX];
    if (!pe_path(path, entry->name)) return false;
#ifdef _WIN32
    wchar_t wide[PATH_MAX];
    if (!fm_wide(path, wide)) return false;
    HANDLE h = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(h, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        CloseHandle(h);
        return false;
    }
    FILE *f = fm_stream(h, _O_RDONLY, "rb");
#else
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid()) {
        close(fd);
        return false;
    }
    FILE *f = fdopen(fd, "rb");
    if (!f) close(fd);
#endif
    if (!f) return false;
    unsigned char *data = malloc(entry->length);
    bool ok = data && fread(data, 1, entry->length, f) == entry->length &&
              fgetc(f) == EOF && !ferror(f) &&
              pe_decode_history(out, entry->name, data, entry->length);
    fclose(f);
    free(data);
    return ok;
}

static void pe_write_history(PePending *copy) {
    char name[PE_FILE_NAME], path[PATH_MAX], temp[PATH_MAX];
    pe_file_name(&copy->header, name);
    if (!pe_path(path, name)) return;
    FILE *f = fm_stage(path, temp);
    if (!f) return;
    size_t len = copy->header.length;
    const unsigned char *bytes = (const unsigned char *)copy + offsetof(PePending, header);
    copy->header.crc = pe_crc(bytes+4, len-4);
    /* Flush and publish exclusively. An existing history wins the race. */
    fm_finish(f, fwrite(bytes, 1, len, f) == len, temp, path, false, NULL, NULL);
}

static void pe_replay_flush(bool shutdown) {
    pthread_mutex_lock(&pe_disk_lock);
    pthread_mutex_lock(&pe_lock);
    PePending *copies = pe_pending;
    pe_pending = NULL;
    pe_pending_tail = &pe_pending;
    pe_pending_count = 0;
    pe_pending_bytes = 0;
    if (shutdown) pe_disk_ready = false;
    pthread_mutex_unlock(&pe_lock);
    if (copies) {
        bool ready = pe_folder(true);
        while (copies) {
            PePending *next = copies->next;
            if (ready) pe_write_history(copies);
            free(copies);
            copies = next;
        }
        PeDiskEntry entries[PE_HISTORY+1];
        if (ready) pe_file_list(entries, true);
    }
    if (shutdown) pe_directory[0] = 0;
    pthread_mutex_unlock(&pe_disk_lock);
}

static void pe_replay_load(const char *directory) {
    if (pe_scope || !directory || !*directory || strlen(directory) >= PATH_MAX-PE_FILE_NAME-32) return;
    pthread_mutex_lock(&pe_disk_lock);
    if (pe_directory[0]) {
        pthread_mutex_unlock(&pe_disk_lock);
        return;
    }
    memcpy(pe_directory, directory, strlen(directory)+1);
    PeDiskEntry entries[PE_HISTORY+1];
    size_t count = pe_file_list(entries, false);
    for (size_t n = count; n; --n) {
        PeHistory h = {0};
        const char *name = entries[n-1].name;
        /* A late seek has no independent opening XI. Reject conflicting
         * opponent or lineup fingerprints for one career/team/seed. */
        bool ambiguous = false;
        for (size_t k = 0; k < count; ++k)
            if (k != n-1 && !strncmp(name, entries[k].name, 3+3*9)) ambiguous = true;
        if (!ambiguous && pe_read_history(&entries[n-1], &h)) {
            pthread_mutex_lock(&pe_lock);
            if (!pe_find_history(&h.key) && memcmp(&pe_live.key, &h.key, sizeof h.key)) {
                for (int i = 0; i < PE_HISTORY; ++i) {
                    if (pe_history[i].latest) continue;
                    h.used = ++pe_sequence;
                    pe_history[i] = h;
                    h = (PeHistory){0};
                    break;
                }
            }
            pthread_mutex_unlock(&pe_lock);
        }
        pe_free_history(&h);
    }
    pthread_mutex_lock(&pe_lock);
    pe_disk_ready = true;
    pthread_mutex_unlock(&pe_lock);
    pthread_mutex_unlock(&pe_disk_lock);
}
#endif
