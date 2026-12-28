#ifndef FMPRO_FM24_TRAINING_ROLES_H
#define FMPRO_FM24_TRAINING_ROLES_H

#include "fm24_overview_roles.h"
#include "fm27_training_catalog_data.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include "fm24_files.h"
#ifndef _WIN32
#include <sys/file.h>
#endif
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    uint32_t career, team, uid;
} Fm24TrainingPlayer;

/* Both versions use little-endian 40-byte rows keyed by player and selector.
 * FM24TRN2 adds selector 2, with the focus ID in training_index and zero role fields. */
typedef struct {
    Fm24TrainingPlayer player;
    uint32_t phase, position;
    int32_t training_index;
    uint64_t role_id, role_mask;
} Fm24TrainingRole;

_Static_assert(sizeof(Fm24TrainingRole) == 40 &&
               offsetof(Fm24TrainingRole, role_id) == 24, "training sidecar layout");
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "training sidecar byte order");

typedef struct {
    Fm24TrainingRole *rows;
    size_t count, capacity;
} Fm24TrainingRoles;

enum {
    FM24_TRAINING_FOCUS_SLOT = FM27_PHASE_COUNT,
    FM24_TRAINING_BOTH_PHASES = FM27_PHASE_COUNT + 1,
    FM24_TRAINING_FOCUS_NONE = -1,
    FM24_TRAINING_FOCUS_COUNT = FM27_TRAINING_FOCUS_COUNT,
    FM24_TRAINING_OOP_UNSET = 50,
    FM24_TRAINING_ROW_LIMIT = 2000000,
};
static const char fm24_training_magic[] = {'F', 'M', '2', '4', 'T', 'R', 'N', '2'};
static const char fm24_training_legacy_magic[] = {'F', 'M', '2', '4', 'T', 'R', 'N', '1'};

static inline const Fm27RoleMenu *fm24_training_menu(Fm27RolePhase phase, uint32_t position,
                                                     const Fm27RolePosition **slot) {
    *slot = fm27_role_position(phase, position);
    if (!*slot || strcmp((*slot)->key, fm27_base_positions[(*slot)->base_index]) != 0) {
        return NULL;
    }
    return &(*slot)->two_centre_backs;
}

typedef struct {
    const Fm27Role *role;
    uint32_t position;
    unsigned score;
    Fm27StarRange stars;
} Fm24TrainingMenuRole;

static inline void fm24_training_sort_menu_roles(Fm24TrainingMenuRole *rows, size_t count) {
    for (size_t i = 1; i < count; ++i) {
        const Fm24TrainingMenuRole role = rows[i];
        size_t j = i;
        while (j && rows[j - 1].score < role.score) {
            rows[j] = rows[j - 1];
            --j;
        }
        rows[j] = role;
    }
}

static inline size_t fm24_training_oop_menu_roles(unsigned base, Fm24TrainingMenuRole
        rows[sizeof fm27_roles / sizeof *fm27_roles]) {
    bool seen[sizeof fm27_roles / sizeof *fm27_roles] = {0};
    size_t count = 0;
    for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
        const Fm27RolePosition *slot = &fm27_role_positions[FM27_OUT_OF_POSSESSION][i];
        if (slot->base_index != base) {
            continue;
        }
        for (size_t j = 0; j < slot->candidate_count; ++j) {
            const size_t index = slot->candidates[j].role_index;
            if (!seen[index]) {
                rows[count++] = (Fm24TrainingMenuRole){.role = &fm27_roles[index], .position = slot->position_mask};
                seen[index] = true;
            }
        }
    }
    return count;
}

static inline const Fm27Role *fm24_training_role(const Fm24TrainingRole *row) {
    if (row->phase >= FM27_PHASE_COUNT) {
        return NULL;
    }
    const Fm27RolePosition *slot;
    const Fm27RoleMenu *menu = NULL;
    size_t count;
    if (row->phase == FM27_IN_POSSESSION) {
        menu = fm24_training_menu(FM27_IN_POSSESSION, row->position, &slot);
        count = menu ? menu->count : 0;
    } else {
        slot = fm27_role_position(FM27_OUT_OF_POSSESSION, row->position);
        count = slot ? slot->candidate_count : 0;
    }
    for (size_t i = 0; i < count; ++i) {
        const size_t index = menu ? menu->rows[i] : i;
        const Fm27Role *role = &fm27_roles[slot->candidates[index].role_index];
        if (row->role_id == role->role_id && row->role_mask == role->role_mask &&
            row->training_index == role->training_role_index) {
            return role;
        }
    }
    return NULL;
}

static inline bool fm24_training_same_player(Fm24TrainingPlayer a, Fm24TrainingPlayer b) {
    return a.career == b.career && a.team == b.team && a.uid == b.uid;
}

static inline int fm24_training_row_order(const void *left, const void *right) {
    const Fm24TrainingRole *a = left, *b = right;
    const uint32_t first[] = {a->player.career, a->player.team, a->player.uid, a->phase};
    const uint32_t second[] = {b->player.career, b->player.team, b->player.uid, b->phase};
    for (size_t i = 0; i < sizeof first / sizeof *first; ++i) {
        if (first[i] != second[i]) {
            return first[i] < second[i] ? -1 : 1;
        }
    }
    return 0;
}

static inline const Fm24TrainingRole *fm24_training_lookup_slot(const Fm24TrainingRoles *data,
                                                                Fm24TrainingPlayer player,
                                                                uint32_t slot) {
    const Fm24TrainingRole key = {.player = player, .phase = slot};
    return data->count
        ? bsearch(&key, data->rows, data->count, sizeof key, fm24_training_row_order) : NULL;
}

static inline const Fm24TrainingRole *fm24_training_lookup(const Fm24TrainingRoles *data,
                                                            Fm24TrainingPlayer player,
                                                            Fm27RolePhase phase) {
    return phase < FM27_PHASE_COUNT ? fm24_training_lookup_slot(data, player, phase) : NULL;
}

/* An absent row lets legacy saves display their native FM24 focus. A row with
 * ID -1 records that None was explicitly selected in the FM27 menu. */
static inline bool fm24_training_focus(const Fm24TrainingRoles *data, Fm24TrainingPlayer player,
                                        int *id) {
    const Fm24TrainingRole *row = fm24_training_lookup_slot(data, player, FM24_TRAINING_FOCUS_SLOT);
    if (!row) {
        return false;
    }
    *id = row->training_index;
    return true;
}

static inline bool fm24_training_valid(const Fm24TrainingRole *row) {
    if (!row->player.uid) {
        return false;
    }
    if (row->phase == FM24_TRAINING_FOCUS_SLOT) {
        return !row->position && !row->role_id && !row->role_mask &&
            row->training_index >= FM24_TRAINING_FOCUS_NONE &&
            row->training_index < FM24_TRAINING_FOCUS_COUNT;
    }
    return fm24_training_role(row) != NULL;
}

static inline bool fm24_training_append(Fm24TrainingRoles *data, Fm24TrainingRole row) {
    if (data->count == FM24_TRAINING_ROW_LIMIT) {
        return false;
    }
    if (data->count == data->capacity) {
        size_t capacity = data->capacity ? data->capacity * 2 : 16;
        if (capacity > FM24_TRAINING_ROW_LIMIT) {
            capacity = FM24_TRAINING_ROW_LIMIT;
        }
        void *rows = realloc(data->rows, capacity * sizeof row);
        if (!rows) {
            return false;
        }
        data->rows = rows;
        data->capacity = capacity;
    }
    data->rows[data->count++] = row;
    return true;
}

static inline bool fm24_training_put(Fm24TrainingRoles *data, Fm24TrainingRole row) {
    if (!fm24_training_valid(&row)) {
        return false;
    }
    const Fm24TrainingRole *old = fm24_training_lookup_slot(data, row.player, row.phase);
    if (old) {
        data->rows[old - data->rows] = row;
        return true;
    }
    if (!fm24_training_append(data, row)) {
        return false;
    }
    qsort(data->rows, data->count, sizeof row, fm24_training_row_order);
    return true;
}

static inline void fm24_training_clear(Fm24TrainingRoles *data, Fm24TrainingPlayer player,
                                       uint32_t phase) {
    size_t count = 0;
    for (size_t i = 0; i < data->count; ++i) {
        const Fm24TrainingRole row = data->rows[i];
        const bool clears_role = row.phase == phase ||
            (phase == FM24_TRAINING_BOTH_PHASES && row.phase < FM27_PHASE_COUNT);
        if (!clears_role || !fm24_training_same_player(row.player, player)) {
            data->rows[count++] = row;
        }
    }
    data->count = count;
}

static inline bool fm24_training_path(const char *save, char path[PATH_MAX]) {
    const int length = snprintf(path, PATH_MAX, "%s.fmpro-training", save);
    return length > 0 && length < PATH_MAX;
}

/* Missing files are empty; malformed files are rejected in their entirety. */
static inline bool fm24_training_read(const char *path, Fm24TrainingRoles *out) {
    FILE *stream = fm_open(path, "rb");
    if (!stream) {
        if (errno != ENOENT) {
            return false;
        }
        free(out->rows);
        *out = (Fm24TrainingRoles){0};
        return true;
    }
    char magic[sizeof fm24_training_magic];
    Fm24TrainingRoles next = {0};
    const bool has_header = fread(magic, 1, sizeof magic, stream) == sizeof magic;
    const bool legacy = has_header && memcmp(magic, fm24_training_legacy_magic, sizeof magic) == 0;
    bool ok = legacy || (has_header && memcmp(magic, fm24_training_magic, sizeof magic) == 0);
    while (ok) {
        Fm24TrainingRole row;
        const size_t bytes = fread(&row, 1, sizeof row, stream);
        if (!bytes) {
            ok = feof(stream) && !ferror(stream);
            break;
        }
        ok = bytes == sizeof row && (!legacy || row.phase < FM27_PHASE_COUNT) &&
            fm24_training_valid(&row) && fm24_training_append(&next, row);
    }
    if (ok && next.count > 1) {
        qsort(next.rows, next.count, sizeof *next.rows, fm24_training_row_order);
        for (size_t i = 1; i < next.count; ++i) {
            if (fm24_training_row_order(&next.rows[i - 1], &next.rows[i]) == 0) {
                ok = false;
                break;
            }
        }
    }
    fclose(stream);
    if (ok) {
        free(out->rows);
        *out = next;
    } else {
        free(next.rows);
    }
    return ok;
}

#ifdef _WIN32
typedef BY_HANDLE_FILE_INFORMATION FmFileVersion;
static inline bool fm_version(const char *path, FmFileVersion *v) {
    wchar_t w[PATH_MAX];
    if (!fm_wide(path,w)) return false;
    HANDLE file=CreateFileW(w,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) { fm_errno(GetLastError()); return false; }
    bool ok=GetFileInformationByHandle(file,v) && !(v->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    CloseHandle(file);
    if (!ok) errno=EIO;
    return ok;
}
static inline bool fm24_training_same_file(const FmFileVersion *a,const FmFileVersion *b) {
    return a->dwVolumeSerialNumber==b->dwVolumeSerialNumber &&
        a->nFileIndexHigh==b->nFileIndexHigh && a->nFileIndexLow==b->nFileIndexLow &&
        a->nFileSizeHigh==b->nFileSizeHigh && a->nFileSizeLow==b->nFileSizeLow &&
        !CompareFileTime(&a->ftLastWriteTime,&b->ftLastWriteTime) &&
        !CompareFileTime(&a->ftCreationTime,&b->ftCreationTime);
}
#else
typedef struct stat FmFileVersion;
static inline bool fm_version(const char *path, FmFileVersion *v) {
    if (stat(path,v)) return false;
    if (S_ISREG(v->st_mode)) return true;
    errno=EINVAL;
    return false;
}
static inline bool fm24_training_same_file(const struct stat *a, const struct stat *b) {
#ifdef __APPLE__
    const struct timespec am = a->st_mtimespec, bm = b->st_mtimespec;
    const struct timespec ac = a->st_ctimespec, bc = b->st_ctimespec;
#else
    const struct timespec am = a->st_mtim, bm = b->st_mtim;
    const struct timespec ac = a->st_ctim, bc = b->st_ctim;
#endif
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino && a->st_size == b->st_size &&
        am.tv_sec == bm.tv_sec && am.tv_nsec == bm.tv_nsec &&
        ac.tv_sec == bc.tv_sec && ac.tv_nsec == bc.tv_nsec;
}

#endif
typedef struct {
    Fm24TrainingRoles data;
    FmFileVersion version;
    bool checked, exists, valid;
} Fm24TrainingReadCache;

static inline void fm24_training_reset_cache(Fm24TrainingReadCache *cache) {
    free(cache->data.rows);
    *cache = (Fm24TrainingReadCache){0};
}

/* Keep the snapshot for this path until its version changes, including atomic replacement. */
static inline bool fm24_training_refresh_cache(const char *path, Fm24TrainingReadCache *cache) {
    FmFileVersion version;
    const bool exists = fm_version(path,&version);
    if (!exists && errno != ENOENT) {
        const bool changed = cache->valid;
        cache->checked = false;
        cache->valid = false;
        return changed;
    }
    if (cache->checked && cache->exists == exists &&
        (!exists || fm24_training_same_file(&cache->version, &version))) {
        return false;
    }
    cache->checked = true;
    cache->exists = exists;
    if (exists) {
        cache->version = version;
        cache->valid = fm24_training_read(path, &cache->data);
    } else {
        free(cache->data.rows);
        cache->data = (Fm24TrainingRoles){0};
        cache->valid = true;
    }
    return true;
}

typedef bool (*Fm24TrainingApply)(void *);

static inline bool fm24_training_write(const char *path, const Fm24TrainingRoles *data,
                                        Fm24TrainingApply apply, void *context) {
    char pending[PATH_MAX];
    FILE *stream = fm_stage(path,pending);
    if (!stream) return false;
    bool ok = fwrite(fm24_training_magic,1,sizeof fm24_training_magic,stream)==sizeof fm24_training_magic &&
        (!data->count || fwrite(data->rows,sizeof *data->rows,data->count,stream)==data->count);
    return fm_finish(stream,ok,pending,path,true,apply,context);
}

static inline void fm24_training_unlock(int fd) {
#ifdef _WIN32
    OVERLAPPED offset = {0};
    UnlockFileEx((HANDLE)_get_osfhandle(fd),0,1,0,&offset);
    _close(fd);
#else
    close(fd);
#endif
}

static inline int fm24_training_lock(const char *path) {
    char lock_path[PATH_MAX];
    const int length = snprintf(lock_path, sizeof lock_path, "%s.lock", path);
    if (length < 0 || (size_t)length >= sizeof lock_path) {
        return -1;
    }
#ifdef _WIN32
    wchar_t w[PATH_MAX];
    if (!fm_wide(lock_path,w)) return -1;
    HANDLE file=CreateFileW(w,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                           NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) return -1;
    OVERLAPPED offset={0};
    int fd=_open_osfhandle((intptr_t)file,_O_RDWR|_O_BINARY|_O_NOINHERIT);
    if (fd<0) { CloseHandle(file); return -1; }
    if (!LockFileEx(file,LOCKFILE_EXCLUSIVE_LOCK,0,1,0,&offset)) { _close(fd); return -1; }
#else
    const int fd = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd >= 0 && flock(fd, LOCK_EX) != 0) {
        close(fd);
        return -1;
    }
#endif
    return fd;
}

/* Serialize read/modify/rename across native and Python writers. */
static inline bool fm24_training_update_slot(const char *path, Fm24TrainingPlayer player,
                                              uint32_t slot, const Fm24TrainingRole *choice,
                                              Fm24TrainingApply apply, void *context) {
    if (!player.uid || (choice && (slot != choice->phase ||
        !fm24_training_same_player(player, choice->player) || !fm24_training_valid(choice)))) {
        return false;
    }
    const int fd = fm24_training_lock(path);
    if (fd < 0) {
        return false;
    }
    Fm24TrainingRoles data = {0};
    bool ok = fm24_training_read(path, &data);
    if (ok && choice) {
        ok = fm24_training_put(&data, *choice) && fm24_training_write(path, &data, apply, context);
    } else if (ok) {
        const size_t count = data.count;
        fm24_training_clear(&data, player, slot);
        ok = data.count != count ? fm24_training_write(path, &data, apply, context) :
            !apply || apply(context);
    }
    free(data.rows);
    fm24_training_unlock(fd);
    return ok;
}

static inline bool fm24_training_phase_action(const char *path, Fm24TrainingPlayer player,
                                               Fm27RolePhase phase, const Fm24TrainingRole *choice,
                                               Fm24TrainingApply apply, void *context) {
    return phase < FM27_PHASE_COUNT &&
        fm24_training_update_slot(path, player, phase, choice, apply, context);
}

static inline bool fm24_training_focus_action(const char *path, Fm24TrainingPlayer player,
                                               int focus_id, Fm24TrainingApply apply, void *context) {
    const Fm24TrainingRole choice = {.player = player, .phase = FM24_TRAINING_FOCUS_SLOT,
                                     .training_index = focus_id};
    return fm24_training_update_slot(path, player, choice.phase, &choice, apply, context);
}

static inline bool fm24_training_update_action(const char *path, Fm24TrainingPlayer player,
                                                const Fm24TrainingRole *choice,
                                                Fm24TrainingApply apply, void *context) {
    if (choice) {
        return fm24_training_phase_action(path, player, (Fm27RolePhase)choice->phase, choice,
                                           apply, context);
    }
    return fm24_training_update_slot(path, player, FM24_TRAINING_BOTH_PHASES, NULL, apply, context);
}

static inline bool fm24_training_update(const char *path, Fm24TrainingPlayer player,
                                         const Fm24TrainingRole *choice) {
    return fm24_training_update_action(path, player, choice, NULL, NULL);
}

/* Only copy an active career. Its source snapshot replaces that career in
 * the destination so a cleared role cannot reappear when overwriting Save As. */
static inline bool fm24_training_save_as(const char *source, const char *destination,
                                          uint32_t career) {
    if (strcmp(source, destination) == 0) {
        return true;
    }
    Fm24TrainingRoles prior = {0}, next = {0};
    if (!fm24_training_read(source, &prior)) {
        return false;
    }
    const int fd = fm24_training_lock(destination);
    bool ok = fd >= 0 && fm24_training_read(destination, &next);
    if (ok) {
        size_t count = 0;
        for (size_t i = 0; i < next.count; ++i) {
            if (next.rows[i].player.career != career) {
                next.rows[count++] = next.rows[i];
            }
        }
        bool changed = count != next.count;
        next.count = count;
        for (size_t i = 0; ok && i < prior.count; ++i) {
            if (prior.rows[i].player.career == career) {
                ok = fm24_training_append(&next, prior.rows[i]);
                changed = true;
            }
        }
        if (ok && changed) {
            if (next.count > 1) {
                qsort(next.rows, next.count, sizeof *next.rows, fm24_training_row_order);
            }
            ok = fm24_training_write(destination, &next, NULL, NULL);
        }
    }
    if (fd >= 0) {
        fm24_training_unlock(fd);
    }
    free(prior.rows);
    free(next.rows);
    return ok;
}

typedef struct {
    uint32_t ip_position;
    uint64_t ip_role_id, oop_role_id;
    int oop_training_index, fm27_focus_id;
    bool focus_explicit;
} Fm24TrainingSelection;

typedef struct {
    const void *game, *database;
    uint32_t generation;
} Fm24TrainingSnapshotScope;

typedef struct Fm24TrainingSnapshotVersion {
    struct Fm24TrainingSnapshotVersion *retired_next;
    Fm24TrainingSnapshotScope scope;
    Fm24TrainingRoles data;
    Fm24TrainingRole rows[];
} Fm24TrainingSnapshotVersion;

typedef struct {
    /* The low bit of the published pointer selects its reader epoch. */
    _Atomic uintptr_t current;
    _Atomic unsigned readers[2];
    pthread_mutex_t lock;
    Fm24TrainingSnapshotVersion *retired[2];
} Fm24TrainingSnapshot;

#define FM24_TRAINING_SNAPSHOT_INIT {.current = 0, .readers = {0, 0}, \
                                     .lock = PTHREAD_MUTEX_INITIALIZER}

_Static_assert(_Alignof(Fm24TrainingSnapshotVersion) >= 2, "snapshot pointer epoch bit");
_Static_assert(ATOMIC_POINTER_LOCK_FREE == 2 && ATOMIC_INT_LOCK_FREE == 2,
               "snapshot lookups require lock-free atomics");

static inline Fm24TrainingSnapshotVersion *fm24_training_snapshot_version(uintptr_t publication) {
    return (Fm24TrainingSnapshotVersion *)(publication & ~(uintptr_t)1);
}

static inline void fm24_training_snapshot_collect(Fm24TrainingSnapshot *snapshot, unsigned epoch) {
    if (atomic_load(&snapshot->readers[epoch])) {
        return;
    }
    Fm24TrainingSnapshotVersion *version = snapshot->retired[epoch];
    snapshot->retired[epoch] = NULL;
    while (version) {
        Fm24TrainingSnapshotVersion *next = version->retired_next;
        free(version);
        version = next;
    }
}

/* Publish on the UI thread when the save or sidecar version changes.
 * The reader pins and pointer publication share a sequentially consistent
 * order so retirement cannot miss a reader that loaded an older pointer. */
static inline bool fm24_training_snapshot_publish_scoped(Fm24TrainingSnapshot *snapshot,
        const Fm24TrainingRoles *data, Fm24TrainingSnapshotScope scope) {
    Fm24TrainingSnapshotVersion *next = NULL;
    if (data && data->count) {
        if (!data->rows || data->count > FM24_TRAINING_ROW_LIMIT) {
            return false;
        }
        const size_t size = data->count * sizeof *data->rows;
        next = malloc(sizeof *next + size);
        if (!next) {
            return false;
        }
        next->scope = scope;
        next->data = (Fm24TrainingRoles){next->rows, data->count, data->count};
        memcpy(next->rows, data->rows, size);
    }
    pthread_mutex_lock(&snapshot->lock);
    const uintptr_t publication = atomic_load(&snapshot->current);
    Fm24TrainingSnapshotVersion *old = fm24_training_snapshot_version(publication);
    const unsigned old_epoch = publication & 1;
    const unsigned alternate = old_epoch ^ 1;
    const unsigned epoch = atomic_load(&snapshot->readers[alternate]) ? old_epoch : alternate;
    atomic_store(&snapshot->current, (uintptr_t)next | epoch);
    if (old) {
        old->retired_next = snapshot->retired[old_epoch];
        snapshot->retired[old_epoch] = old;
    }
    fm24_training_snapshot_collect(snapshot, old_epoch);
    fm24_training_snapshot_collect(snapshot, alternate);
    pthread_mutex_unlock(&snapshot->lock);
    return true;
}

static inline bool fm24_training_snapshot_publish(Fm24TrainingSnapshot *snapshot,
                                                   const Fm24TrainingRoles *data) {
    return fm24_training_snapshot_publish_scoped(snapshot, data, (Fm24TrainingSnapshotScope){0});
}

static inline Fm24TrainingSelection fm24_training_snapshot_get_scoped(Fm24TrainingSnapshot *snapshot,
        Fm24TrainingPlayer player, Fm24TrainingSnapshotScope scope) {
    Fm24TrainingSelection result = {.oop_training_index = FM24_TRAINING_OOP_UNSET,
                                    .fm27_focus_id = FM24_TRAINING_FOCUS_NONE};
    uintptr_t publication = atomic_load(&snapshot->current);
    if (!fm24_training_snapshot_version(publication)) {
        return result;
    }
    unsigned epoch = publication & 1;
    atomic_fetch_add(&snapshot->readers[epoch], 1);
    publication = atomic_load(&snapshot->current);
    if ((publication & 1) != epoch) {
        /* A concurrent publication changed epochs. With both pinned, the
         * next load is safe regardless of which epoch it observes. */
        atomic_fetch_add(&snapshot->readers[epoch ^ 1], 1);
        publication = atomic_load(&snapshot->current);
        epoch = publication & 1;
        atomic_fetch_sub(&snapshot->readers[epoch ^ 1], 1);
    }
    const Fm24TrainingSnapshotVersion *version = fm24_training_snapshot_version(publication);
    if (version && version->scope.game == scope.game && version->scope.database == scope.database &&
        version->scope.generation == scope.generation) {
        const Fm24TrainingRoles *data = &version->data;
        const Fm24TrainingRole *ip = fm24_training_lookup(data, player, FM27_IN_POSSESSION);
        if (ip) {
            result.ip_position = ip->position;
            result.ip_role_id = ip->role_id;
        }
        const Fm24TrainingRole *oop = fm24_training_lookup(data, player, FM27_OUT_OF_POSSESSION);
        if (oop) {
            result.oop_role_id = oop->role_id;
            result.oop_training_index = oop->training_index;
        }
        result.focus_explicit = fm24_training_focus(data, player, &result.fm27_focus_id);
    }
    atomic_fetch_sub(&snapshot->readers[epoch], 1);
    return result;
}

static inline Fm24TrainingSelection fm24_training_snapshot_get(Fm24TrainingSnapshot *snapshot,
                                                                 Fm24TrainingPlayer player) {
    return fm24_training_snapshot_get_scoped(snapshot, player, (Fm24TrainingSnapshotScope){0});
}

typedef struct {
    uint64_t key, preferable;
} Fm24TrainingHighlights;

static inline Fm24TrainingHighlights fm24_training_highlights(
        const Fm27Role *ip, const Fm27Role *oop, uint64_t focus_targets) {
    Fm24TrainingHighlights result = {.key = focus_targets};
    if (ip) {
        for (size_t i = 0; i < ip->hiPc_count; ++i) {
            result.key |= UINT64_C(1) << ip->hiPc[i];
        }
        for (size_t i = 0; i < ip->hiPa_count; ++i) {
            result.preferable |= UINT64_C(1) << ip->hiPa[i];
        }
    }
    if (oop && oop->phase == FM27_OUT_OF_POSSESSION) {
        const unsigned row = (unsigned)oop->training_role_index - (unsigned)FM27_OOP_TRAINING_FIRST_INDEX;
        if (row < FM27_OOP_TRAINING_COUNT && fm27_oop_training[row].role_id == oop->role_id &&
            fm27_oop_training[row].training_index == oop->training_role_index) {
            result.key |= fm27_oop_training[row].display_targets;
        }
    }
    result.preferable &= ~result.key;
    return result;
}

/* Cosine similarity over the stock 100/50 weights; scaled to integer arithmetic. */
static inline uint64_t fm24_training_similarity(Fm24TrainingHighlights role,
                                                  Fm24TrainingHighlights native) {
    const uint64_t dot = 4 * __builtin_popcountll(role.key & native.key) +
        2 * __builtin_popcountll((role.key & native.preferable) | (role.preferable & native.key)) +
        __builtin_popcountll(role.preferable & native.preferable);
    const unsigned norm = 4 * __builtin_popcountll(native.key) + __builtin_popcountll(native.preferable);
    return norm ? (dot * dot * UINT64_C(1000000)) / norm : 0;
}

#endif
