#ifndef FMPRO_FM24_PHASE_REPLAY_H
#define FMPRO_FM24_PHASE_REPLAY_H

/* Included by the native phase engine. No FM objects, C pointers, bools or
 * editor undo rows cross the file boundary. Like FMPRROL1 this is LE only. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
    PE_FILE_VERSION = 1, PE_CATALOG_VERSION = 1, /* bump for incompatible role/PI changes */
    PE_FILE_LIMIT = 512 * 1024, PE_DIRECTORY_LIMIT = 4 * 1024 * 1024,
    PE_FILE_NAME = 72
};
typedef struct {
    uint32_t crc, magic, version, catalog, length;
    uint32_t career, team, home, away, day, seed, kickoff;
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
_Static_assert(sizeof(PeFileHeader) == 56 && sizeof(PeFileBoard) == 108 &&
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
    snprintf(name, PE_FILE_NAME, "pe-%08x-%08x-%08x-%08x-%08x-%08x-%08x.fmr",
             h->career, h->team, h->home, h->away, h->day, h->seed, h->kickoff);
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

/* A same-day old report can have the same clock and XI as a live match.
 * For games without a committed in-match edit require the registered
 * session or its shared result (fm24_continue_probe.h). Read once at the
 * first binding, with bounded copies only. Never keep a native address. */
static bool pe_registered_live(PePtr match, PePtr payload) {
    PePtr registry, sessions[256];
    unsigned char ranges[0x30], info[0xdd], data[24];
    if (!payload || !phase_read_object(payload, data, sizeof data) ||
        !phase_read_object((void *)(fm_image+0x526b5e0), &registry, sizeof registry) ||
        !phase_read_object(registry, ranges, sizeof ranges)) return false;
    PePtr result = pe_ptr(data, 0x10);
    for (unsigned offset = 8; offset <= 0x20; offset += 0x18) {
        PePtr begin = pe_ptr(ranges, offset);
        uintptr_t size = (uintptr_t)pe_ptr(ranges, offset+8) - (uintptr_t)begin;
        if (!size || size > sizeof sessions || size % sizeof(PePtr) ||
            !phase_read_object(begin, sessions, size)) continue;
        for (size_t n = 0; n < size / sizeof(PePtr); ++n) {
            if (!phase_read_object(sessions[n], info, sizeof info) ||
                (uintptr_t)pe_ptr(info, 0) != fm_image + 0x4f560f8 || (info[0xdc] & 1)) continue;
            uintptr_t live = (uintptr_t)pe_ptr(info, 0x40);
            PePtr other;
            uint32_t flags;
            if (live < 0x10000 || live > UINTPTR_MAX-0xa98 ||
                !phase_read_object((void *)(live+0xa90), data, 8)) continue;
            flags = pe_word(data, 4);
            if (flags & 4) continue;
            if (live == (uintptr_t)match) return true;
            if (phase_read_object((void *)(live+0x920), &other, sizeof other) &&
                phase_read_object(other, data, sizeof data) && pe_ptr(data, 0x10) == result) return true;
        }
    }
    return false;
}

static bool pe_replay_row(const Fm24TacticsRoleRecord *row, const PeFixture *key) {
    return row->career == key->career && row->team == key->team && !row->tactic;
}

static void pe_queue_history(const PeHistory *h) {
    const PeFixture *key = &h->key;
    if (!pe_disk_ready || !h->opening || !key->day || !key->seed ||
        !h->latest || !h->opponent || pe_pending_count >= PE_HISTORY ||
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
        if ((length += sizeof(PeFileAi)) > PE_FILE_LIMIT) return;
    if (pe_pending_bytes + length > PE_DIRECTORY_LIMIT) return;
    PePending *copy = malloc(offsetof(PePending, header) + length);
    if (!copy) return;
    copy->header = (PeFileHeader){
        .magic = FOURCC('F','M','R','H'), .version = PE_FILE_VERSION, .catalog = PE_CATALOG_VERSION,
        .length = (uint32_t)length, .career = key->career, .team = key->team,
        .home = key->home, .away = key->away, .day = key->day, .seed = key->seed,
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
    if (h.magic != FOURCC('F','M','R','H') || h.version != PE_FILE_VERSION ||
        h.catalog != PE_CATALOG_VERSION || h.length != len || strcmp(name, expected) ||
        h.crc != pe_crc(bytes+4, len-4) || !h.career || !h.team || !h.seed ||
        !(h.day >> 16) || !(h.day & 511) || (h.day & 511) > 366 || (h.day & 0xfe00) ||
        !h.home || !h.away || h.home == h.away || h.away == UINT32_MAX || h.home == UINT32_MAX ||
        (h.team != h.home && h.team != h.away) || !h.humans || !h.opponents ||
        h.humans > len / sizeof(PeFileBoard) || h.opponents > len / sizeof(PeFileAi)) return false;
    out->key = (PeFixture){.career=h.career, .team=h.team, .day=h.day,
                           .home=h.home, .away=h.away, .seed=h.seed};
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
        last = row.from;
        opponent = &a->previous;
    }
    return true;
}

/* Only board loading, the main queue and shutdown take this mutex.
 * Lock order is disk -> pe_lock. File operations never borrow engine data. */
static pthread_mutex_t pe_disk_lock = PTHREAD_MUTEX_INITIALIZER;
static char pe_directory[PATH_MAX];

typedef struct {
    char name[PE_FILE_NAME];
    struct timespec modified;
    size_t length;
} PeDiskEntry;

static bool pe_owned_name(const char *name) {
    if (strncmp(name, "pe-", 3)) return false;
    const char *p = name+3;
    for (int i = 0; i < 7; ++i) {
        if (i && *p++ != '-') return false;
        if (strspn(p, "0123456789abcdef") != 8) return false;
        p += 8;
    }
    return !strcmp(p, ".fmr");
}

static bool pe_newer(const PeDiskEntry *a, const PeDiskEntry *b) {
    if (a->modified.tv_sec != b->modified.tv_sec) return a->modified.tv_sec > b->modified.tv_sec;
    if (a->modified.tv_nsec != b->modified.tv_nsec) return a->modified.tv_nsec > b->modified.tv_nsec;
    return strcmp(a->name, b->name) > 0;
}

/* Keep the newest complete files by publication time, even if games from
 * several careers share this directory. Never follow or prune symlinks. */
static size_t pe_file_list(int dir, PeDiskEntry entries[PE_HISTORY+1], bool prune) {
    int fd = openat(dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return 0;
    DIR *scan = fdopendir(fd);
    if (!scan) { close(fd); return 0; }
    size_t count = 0, total = 0;
    struct dirent *entry;
    while ((entry = readdir(scan))) {
        struct stat st;
        if (!pe_owned_name(entry->d_name) ||
            fstatat(dir, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) ||
            !S_ISREG(st.st_mode) || st.st_uid != geteuid()) continue;
        if (st.st_size < (off_t)sizeof(PeFileHeader) || st.st_size > PE_FILE_LIMIT) {
            if (prune) unlinkat(dir, entry->d_name, 0);
            continue;
        }
        PeDiskEntry file = {.modified=st.st_mtimespec, .length=(size_t)st.st_size};
        strlcpy(file.name, entry->d_name, sizeof file.name);
        size_t at = count++;
        while (at && pe_newer(&file, &entries[at-1])) {
            entries[at] = entries[at-1];
            --at;
        }
        entries[at] = file;
        total += file.length;
        while (count > PE_HISTORY || total > PE_DIRECTORY_LIMIT) {
            total -= entries[--count].length;
            if (prune) unlinkat(dir, entries[count].name, 0);
        }
    }
    closedir(scan);
    return count;
}

static bool pe_read_history(int dir, const PeDiskEntry *entry, PeHistory *out) {
    int fd = openat(dir, entry->name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st;
    bool ok = false;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size == (off_t)entry->length) {
        unsigned char *bytes = malloc(entry->length);
        if (bytes) {
            size_t pos = 0;
            while (pos < entry->length) {
                ssize_t n = read(fd, bytes+pos, entry->length-pos);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) break;
                pos += (size_t)n;
            }
            unsigned char extra;
            ok = pos == entry->length && read(fd, &extra, 1) == 0 &&
                 pe_decode_history(out, entry->name, bytes, pos);
            free(bytes);
        }
    }
    close(fd);
    return ok;
}

static void pe_write_history(int dir, PePending *copy) {
    char name[PE_FILE_NAME], temp[PE_FILE_NAME];
    pe_file_name(&copy->header, name);
    snprintf(temp, sizeof temp, ".tmp-%08x-%08x", arc4random(), arc4random());
    int fd = openat(dir, temp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return;
    size_t len = copy->header.length, pos = 0;
    const unsigned char *bytes = (const unsigned char *)copy + offsetof(PePending, header);
    copy->header.crc = pe_crc(bytes+4, len-4);
    while (pos < len) {
        ssize_t n = write(fd, bytes+pos, len-pos);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        pos += (size_t)n;
    }
    /* A cold report or second process cannot replace a live archive, even
     * if the file appeared after our initial directory scan. */
    bool complete = pos == len && !fsync(fd);
    if (close(fd) || !complete || renameatx_np(dir, temp, dir, name, RENAME_EXCL))
        unlinkat(dir, temp, 0);
}

static void pe_replay_flush(void *context) {
    (void)context;
    pthread_mutex_lock(&pe_disk_lock);
    pthread_mutex_lock(&pe_lock);
    PePending *copies = pe_pending;
    pe_pending = NULL;
    pe_pending_tail = &pe_pending;
    pe_pending_count = 0;
    pe_pending_bytes = 0;
    pthread_mutex_unlock(&pe_lock);
    if (copies) {
        int dir = -1;
        if (!mkdir(pe_directory, 0700) || errno == EEXIST)
            dir = open(pe_directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        while (copies) {
            PePending *next = copies->next;
            if (dir >= 0) pe_write_history(dir, copies);
            free(copies);
            copies = next;
        }
        if (dir >= 0) {
            PeDiskEntry entries[PE_HISTORY+1];
            pe_file_list(dir, entries, true);
            close(dir);
        }
    }
    pthread_mutex_unlock(&pe_disk_lock);
}

/* Prewarm once per process before the first career board is published.
 * The FM user directory is independent of Save As and autosave rotation. */
static void pe_replay_load(const char *directory) {
    if (!directory || directory[0] != '/' || strlen(directory) >= PATH_MAX || pe_scope) return;
    pthread_mutex_lock(&pe_disk_lock);
    if (pe_directory[0]) {
        pthread_mutex_unlock(&pe_disk_lock);
        return;
    }
    strlcpy(pe_directory, directory, sizeof pe_directory);
    PeDiskEntry entries[PE_HISTORY+1];
    int dir = open(directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    size_t count = dir < 0 ? 0 : pe_file_list(dir, entries, false);
    for (size_t n = count; n; --n) {
        PeHistory h = {0};
        const char *name = entries[n-1].name;
        /* A direct late seek has no independent kickoff XI. Reject two
         * different opening fingerprints with the same report identity. */
        bool ambiguous = false;
        for (size_t k = 0; k < count; ++k)
            if (k != n-1 && !strncmp(name, entries[k].name, strlen(name)-12)) ambiguous = true;
        if (!ambiguous && pe_read_history(dir, &entries[n-1], &h)) {
            pthread_mutex_lock(&pe_lock);
            PeHistory *slot = NULL;
            for (int i = 0; i < PE_HISTORY; ++i) {
                if (!memcmp(&pe_history[i].key, &h.key, sizeof h.key)) { slot = NULL; break; }
                if (!slot && !pe_history[i].latest) slot = &pe_history[i];
            }
            if (slot && memcmp(&pe_live.key, &h.key, sizeof h.key)) {
                h.used = ++pe_sequence;
                *slot = h;
                h = (PeHistory){0};
            }
            pthread_mutex_unlock(&pe_lock);
        }
        pe_free_history(&h);
    }
    if (dir >= 0) close(dir);
    pthread_mutex_lock(&pe_lock);
    pe_disk_ready = true;
    pthread_mutex_unlock(&pe_lock);
    pthread_mutex_unlock(&pe_disk_lock);
}
#endif
