#ifndef FM24_PHASE_ARCHIVE_H
#define FM24_PHASE_ARCHIVE_H

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <crt_externs.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void (*Fm24PhaseArchivePathSet)(void **, const char *, int32_t);
typedef void (*Fm24PhaseArchivePathDestroy)(void **);
typedef bool (*Fm24PhaseArchiveIO)(void *, void *const *, void *const *);

#ifdef _WIN32
/* The stock engine's filesystem-resolve trampoline is ARM64 (returns its
 * reference through x8). The Windows x64 equivalent — exact signature, calling
 * convention, and the manager/resolve RVAs referenced below — is not yet
 * confirmed, so this is a safe placeholder that yields a NULL reference. The
 * FM24OOP2 module is gated OFF by default (FM24PRO_P2_SAVE), so this path is
 * not exercised at runtime; it exists so the module COMPILES into
 * FMProCore.dll. Confirmation plan: HARDENING.md §12. */
static void fm24_phase_archive_resolve(uintptr_t function, void *directory,
                                       const void *key, void **result) {
    (void)function; (void)directory; (void)key;
    if (result) *result = NULL;
}
#else
// FM24 returns its nontrivial filesystem reference through ARM64 x8.
static __attribute__((naked, noinline)) void fm24_phase_archive_resolve(
    uintptr_t function, void *directory, const void *key, void **result
) {
    __asm__("mov x16, x0\n"
            "mov x0, x1\n"
            "mov x1, x2\n"
            "mov x8, x3\n"
            "br x16\n");
}
#endif

static void fm24_phase_archive_release(void *filesystem) {
    if (__atomic_fetch_sub((uint32_t *)((unsigned char *)filesystem + 8), 1,
                           __ATOMIC_ACQ_REL) == 1) {
        const uintptr_t *methods = *(const uintptr_t *const *)filesystem;
        ((void (*)(void *))methods[1])(filesystem);
    }
}

static void *fm24_phase_archive_filesystem(uintptr_t image) {
    void *manager = image ? *(void **)(image + 0x525d3c0) : NULL;
    if (!manager) {
        return NULL;
    }
    void *user_filesystem = NULL;
    fm24_phase_archive_resolve(image + 0x423c920, manager,
                               (const void *)(image + 0x5303f28), &user_filesystem);
    if (!user_filesystem) {
        return NULL;
    }
    void *tactics_filesystem = NULL;
    fm24_phase_archive_resolve(image + 0x4228610, user_filesystem,
                               (const void *)(image + 0x5305198), &tactics_filesystem);
    fm24_phase_archive_release(user_filesystem);
    return tactics_filesystem;
}

static const char fm24_phase_archive_tactics[] = "/tactics";

static bool fm24_phase_archive_directory(uintptr_t image, char *out, size_t out_size) {
    if (!out || !out_size) {
        return false;
    }
    out[0] = '\0';

    void *filesystem = fm24_phase_archive_filesystem(image);
    if (filesystem) {
        const uintptr_t *methods = *(const uintptr_t *const *)filesystem;
        void *path = NULL;
        fm24_phase_archive_resolve(methods[0x28 / 8], filesystem, NULL, &path);
        if (path) {
            const char *directory = (const char *)path + sizeof(int32_t);
            size_t length = strlen(directory);
            while (length && directory[length - 1] == '/') {
                --length;
            }
            const size_t suffix_length = sizeof fm24_phase_archive_tactics - 1;
            if (directory[0] == '/' && length >= suffix_length && length < out_size &&
                memcmp(directory + length - suffix_length, fm24_phase_archive_tactics,
                       suffix_length) == 0) {
                memcpy(out, directory, length);
                out[length] = '\0';
            }
            ((Fm24PhaseArchivePathDestroy)(image + 0x42a2dd4))(&path);
        }
        fm24_phase_archive_release(filesystem);
        if (*out) {
            return true;
        }
    }

    const char option[] = "--user_data_location";
    const size_t option_length = sizeof option - 1;
    const char *location = NULL;
#ifdef _WIN32
    /* No crt_externs _NSGetArgc/_NSGetArgv on Windows. FM24 also honours
     * --user_data_location, but scanning it needs WideChar command-line
     * handling; the module is gated off pending live confirmation, so fall
     * through to the USERPROFILE default below. */
    (void)option; (void)option_length;
#else
    const int argc = *_NSGetArgc();
    char *const *argv = *_NSGetArgv();
    for (int index = 1; argv && index < argc; ++index) {
        const char *argument = argv[index];
        if (strncmp(argument, option, option_length) != 0) {
            continue;
        }
        if (argument[option_length] == '=') {
            location = argument + option_length + 1;
        } else if (argument[option_length] == '\0' && index + 1 < argc) {
            location = argv[++index];
        }
    }

    const char *suffix = fm24_phase_archive_tactics;
    if (!location || !*location) {
        location = getenv("HOME");
        suffix = "/Library/Application Support/Sports Interactive/Football Manager 2024/tactics";
    }
    if (!location || *location != '/') {
        return false;
    }
#endif

#ifdef _WIN32
    const char *wsuffix = "\\Documents\\Sports Interactive\\Football Manager 2024\\tactics";
    if (!location || !*location) {
        location = getenv("USERPROFILE");
        if (!location || !*location) location = "C:\\Users";
    }
    {
        size_t length = strlen(location);
        while (length && (location[length - 1] == '/' || location[length - 1] == '\\')) --length;
        size_t suffix_length = strlen(wsuffix);
        if (length >= out_size || suffix_length >= out_size - length) return false;
        memcpy(out, location, length);
        memcpy(out + length, wsuffix, suffix_length + 1);
        return true;
    }
#endif

#ifndef _WIN32
    size_t length = strlen(location);
    while (length && location[length - 1] == '/') {
        --length;
    }
    const size_t suffix_length = strlen(suffix);
    if (length >= out_size || suffix_length >= out_size - length) {
        return false;
    }
    memcpy(out, location, length);
    memcpy(out + length, suffix, suffix_length + 1);
    return true;
#else
    return false;   /* Windows tactics path is built and returned above. */
#endif
}

// The caller supplies a scratch file in the running game's user tactics directory.
static bool fm24_phase_archive(uintptr_t image, void *formation,
                               const char *absolute_path, bool write) {
    if (!image || !formation || !absolute_path || absolute_path[0] != '/') {
        return false;
    }
    const char *file = strrchr(absolute_path, '/');
    const size_t directory_suffix = sizeof fm24_phase_archive_tactics - 1;
    if ((size_t)(file - absolute_path) < directory_suffix ||
        memcmp(file - directory_suffix, fm24_phase_archive_tactics, directory_suffix) != 0) {
        return false;
    }
    ++file;
    const size_t length = strlen(file);
    if (length <= 4 || strcmp(file + length - 4, ".tac") != 0 || length > INT32_MAX) {
        return false;
    }

    void *tactics_filesystem = fm24_phase_archive_filesystem(image);
    if (!tactics_filesystem) {
        return false;
    }

    void *path = NULL;
    // The stock filesystem resolves this resource by name and its registered .tac type.
    ((Fm24PhaseArchivePathSet)(image + 0x42a34c0))(&path, file, (int32_t)(length - 4));
    const uintptr_t operation = write ? 0x4450220 : 0x44500cc;
    const bool success = path && ((Fm24PhaseArchiveIO)(image + operation))(
        formation, &tactics_filesystem, &path);
    ((Fm24PhaseArchivePathDestroy)(image + 0x42a2dd4))(&path);
    fm24_phase_archive_release(tactics_filesystem);
    return success;
}

#endif
