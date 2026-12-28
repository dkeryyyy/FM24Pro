#ifndef FM24_FILES_H
#define FM24_FILES_H
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <io.h>
#include <direct.h>
/* Bound all UTF-8 buffers consistently, including suffixed names. */
#undef PATH_MAX
#define PATH_MAX 4096
static inline bool fm_wide(const char *s, wchar_t out[PATH_MAX]) {
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, PATH_MAX)) return true;
    errno = EINVAL;
    return false;
}
static inline void fm_errno(DWORD error) {
    errno = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? ENOENT : EIO;
}
static inline FILE *fm_stream(HANDLE h, int mode, const char *access) {
    int fd = _open_osfhandle((intptr_t)h, mode | _O_BINARY | _O_NOINHERIT);
    if (fd < 0) { CloseHandle(h); return NULL; }
    FILE *f = _fdopen(fd, access);
    if (!f) _close(fd);
    return f;
}
static inline FILE *fm_open(const char *s, const char *mode) {
    wchar_t w[PATH_MAX];
    if (!fm_wide(s, w)) return NULL;
    if (!strcmp(mode, "rb")) {
        HANDLE h = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) { fm_errno(GetLastError()); return NULL; }
        return fm_stream(h, _O_RDONLY, mode);
    }
    wchar_t m[8];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, mode, -1, m, 8)) return NULL;
    return _wfopen(w, m);
}
static inline int fm_unlink(const char *s) {
    wchar_t w[PATH_MAX]; return fm_wide(s,w) && DeleteFileW(w) ? 0 : -1;
}
static inline int fm_rmdir(const char *s) {
    wchar_t w[PATH_MAX]; return fm_wide(s,w) && RemoveDirectoryW(w) ? 0 : -1;
}
static inline bool fm_exists(const char *s) {
    wchar_t w[PATH_MAX]; return fm_wide(s,w) && GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES;
}
static inline bool fm_unique(char *dst, const char *prefix) {
    static volatile LONG serial;
    int n = snprintf(dst, PATH_MAX, "%s.%lu.%lu", prefix, (unsigned long)GetCurrentProcessId(),
                     (unsigned long)InterlockedIncrement(&serial));
    return n > 0 && n < PATH_MAX;
}
static inline char *fm_testdir(char *out) {
    wchar_t w[PATH_MAX];
    for (int i=0; i<128; ++i) {
        if (!fm_unique(out, "./fm24-test") || !fm_wide(out,w)) break;
        if (CreateDirectoryW(w,NULL)) return out;
        if (GetLastError()!=ERROR_ALREADY_EXISTS) break;
    }
    return NULL;
}
static inline FILE *fm_stage(const char *path, char pending[PATH_MAX]) {
    wchar_t w[PATH_MAX];
    for (int i=0; i<128; ++i) {
        if (!fm_unique(pending,path) || !fm_wide(pending,w)) break;
        HANDLE h = CreateFileW(w,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if (h != INVALID_HANDLE_VALUE) {
            FILE *out = fm_stream(h,_O_WRONLY,"wb");
            if (!out) DeleteFileW(w);
            return out;
        }
        if (GetLastError()!=ERROR_FILE_EXISTS) break;
    }
    return NULL;
}
static inline bool fm_flush(FILE *f) {
    return !fflush(f) && FlushFileBuffers((HANDLE)_get_osfhandle(_fileno(f)));
}
static inline bool fm_move(const char *tmp, const char *path, bool replace) {
    wchar_t a[PATH_MAX], b[PATH_MAX];
    return fm_wide(tmp,a) && fm_wide(path,b) &&
        MoveFileExW(a,b,MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0));
}
#else
#include <unistd.h>
#define fm_open fopen
#define fm_unlink unlink
#define fm_rmdir rmdir
static inline bool fm_exists(const char *s) { return access(s,F_OK)==0; }
static inline char *fm_testdir(char *out) {
    strcpy(out,"./fm24-test.XXXXXX");
    return mkdtemp(out);
}
static inline FILE *fm_stage(const char *path, char pending[PATH_MAX]) {
    int n = snprintf(pending,PATH_MAX,"%s.XXXXXX",path);
    if (n < 0 || n >= PATH_MAX) return NULL;
    int fd = mkstemp(pending);
    if (fd < 0) return NULL;
    FILE *f = fdopen(fd,"wb");
    if (!f) { close(fd); unlink(pending); }
    return f;
}
static inline bool fm_flush(FILE *f) { return !fflush(f) && !fsync(fileno(f)); }
static inline bool fm_move(const char *tmp, const char *path, bool replace) {
    if (replace) return !rename(tmp,path);
    if (link(tmp,path)) return false;
    unlink(tmp);
    return true;
}
#endif
#ifdef FM24_TEST_FAULTS
static bool fm_fail_before_move;
#endif
static inline bool fm_finish(FILE *out, bool ok, const char *tmp, const char *path, bool replace,
                             bool (*apply)(void *), void *ctx) {
    ok = ok && !ferror(out) && fm_flush(out);
    ok = fclose(out)==0 && ok;
#ifdef FM24_TEST_FAULTS
    if (fm_fail_before_move) ok = false;
#endif
    if (ok && (!apply || apply(ctx)) && fm_move(tmp,path,replace)) return true;
    fm_unlink(tmp);
    return false;
}
#endif
