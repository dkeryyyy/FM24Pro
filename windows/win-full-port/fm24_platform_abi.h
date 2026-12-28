#ifndef FM24_PLATFORM_ABI_H
#define FM24_PLATFORM_ABI_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#define FM24_PLATFORM_VERSION 1u
enum { FM_PORT_XI=11, FM_PORT_TEXT=1024, FM_PORT_IP=0, FM_PORT_OOP=1 };
typedef enum {
    FM_OK, FM_INVALID, FM_UNSUPPORTED, FM_MISSING, FM_TOO_SMALL, FM_BUSY,
    FM_STALE, FM_IO, FM_DENIED
} FmResult;
typedef struct {
    uint32_t uid[FM_PORT_XI], position[FM_PORT_XI], instructions[3];
} FmSide;
typedef struct {
    uint64_t version;
    uint32_t career,team,tactic; /* tactic 0..2 */
    bool match;
    FmSide side[2]; /* IP then OOP. Zero UID = vacancy; never UINT32_MAX. */
} FmSnapshot;
typedef struct {
    uint32_t parent,control; /* host-assigned nonzero logical keys */
    unsigned phase;
    bool visible;
    char text[FM_PORT_TEXT]; /* NUL-terminated UTF-8 */
} FmCaption;
typedef struct {
    uint64_t version;
    uint32_t parent,control;
    unsigned phase;
    bool visible;
} FmInput;
/*
 * C11 source contract; compile both sides with the same C ABI. No struct is a
 * disk format. Exact version and size >= v1 required; extensions append only.
 * One serialized caller per instance, no callback reentry. Context and table
 * outlive use. Borrowed inputs last to return; copy to retain. Output storage
 * belongs to the caller. All callbacks required. Errors propagate unchanged.
 * Keys are relative UTF-8 basenames without separators/dot segments, resolved
 * within a host-owned test store. read reports required length on TOO_SMALL.
 * lock is nonrecursive by key; unlock exactly once after acquisition. replace
 * publishes the entire blob or leaves the former value intact. No partial read.
 * monotonic_ms never decreases. log accepts UTF-8, no retained pointer.
 * snapshot returns a coherent copy with nonzero version, changed on every
 * context/data edit. Only use matching versions. publish must reject stale
 * versions and apply the complete caption atomically, or keep the old state.
 * Inputs name logical controls, never a native object. All calls synchronous.
 */
typedef struct {
    uint32_t version;
    size_t size;
    void *context;
    FmResult (*read)(void *,const char *,void *,size_t,size_t *);
    FmResult (*replace)(void *,const char *,const void *,size_t);
    FmResult (*lock)(void *,const char *);
    void (*unlock)(void *,const char *);
    uint64_t (*monotonic_ms)(void *);
    void (*log)(void *,FmResult,const char *);
    FmResult (*snapshot)(void *,FmSnapshot *);
    FmResult (*publish)(void *,uint64_t,const FmCaption *);
} Fm24Platform;
FmResult fm_check(const Fm24Platform *);
FmResult fm_summary(const Fm24Platform *,const FmInput *);
FmResult fm_store_caption(const Fm24Platform *,const char *,const FmCaption *);
#endif
