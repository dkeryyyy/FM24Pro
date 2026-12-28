#ifndef FM24_UI_HOST_H
#define FM24_UI_HOST_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define FM24_UI_VERSION 1u
#define FCC(a,b,c,d) (((uint32_t)(uint8_t)(a)<<24)|((uint32_t)(uint8_t)(b)<<16)|((uint32_t)(uint8_t)(c)<<8)|(uint8_t)(d))
enum { UI_IP=0, UI_OOP=1, UI_CELLS=24, UI_XI=11, UI_ROWS=6, UI_ATTR=47, UI_POS=15 };
typedef uint32_t UiControl; /* non-address token, 0 invalid; child scoped to (parent, FourCC) */
typedef struct {uint32_t mask, person; bool active; char role_key[64];} UiSlot;
typedef struct {
    uint32_t person;
    char name[96]; /* NUL-terminated UTF-8. Identity never derived from text. */
    int8_t attributes[UI_ATTR]; /* FM24 display order, raw 1..100; 0 unknown */
    int8_t positions[UI_POS]; /* GK SW DL DC DR DM ML MC MR AML AMC AMR ST WBL WBR; 0..20, -1 unknown */
    unsigned ca, baseline, youth_baseline, scout; /* 1..200, 1..35000, 1..44000, 1..44000 */
    bool youth, uncertain;
    int8_t judging; /* 1..20 when uncertain */
} UiPlayer;
typedef struct {
    unsigned phase, slot, centre_backs, dms; /* 0/1, 1..24, counts 0..11 */
    uint32_t person, mask; /* 1..0x7ffffe; exact position mask, not role ID */
} UiBinding;
typedef struct {
    unsigned score, ability, star_score;
    uint8_t low, high; /* half-stars 1..10, zero pair means clear */
    bool youth;
} UiStars;
typedef enum { UI_DRAW, UI_MOVE, UI_SYNC, UI_CHOOSE } UiAction;
typedef struct {
    UiAction action;
    UiBinding binding;
    const UiSlot *board; /* UI_MOVE/SYNC: 24 slots of binding.phase */
    const char *role_key; /* UI_CHOOSE only */
} UiChange;
/*
 * One serialized owner thread per instance, no callbacks into the same instance.
 * Host, context and root outlive the instance. Control tokens live for one transaction.
 * child returns 0 on failure. A missing player is a successful all-zero record.
 * slot indices are 1..24. An active formation cell may have an empty occupant.
 * role_key must be NUL-terminated. position masks follow fm27_role_catalog_data.h.
 * UI_DRAW must not advance the generation. Data commits must advance it.
 * begin snapshots both boards and a nonzero generation. An external line-up, role
 * or context change MUST advance that generation. All setters stage data only.
 * commit checks generation and publishes all staged UI + change atomically.
 * Failure leaves the transaction open for abort, which discards all staged data.
 * Failed begin opens nothing. All other callback failures abort, never partially commit.
 * C strings are borrowed UTF-8 until callback return; copy before returning.
 * getters copy values to caller storage. 0 person is an empty slot, not an ID.
 * Coordinates are slot centres in a 10000 x 10000 pitch, top left origin,
 * upward attack, +x right, +y down. The layer does not interpret screen pixels.
 * Numeric menu row is zero-based and transient; role_key is stable within phase.
 */
typedef struct Fm24UiHostVtable {
    uint32_t version;
    size_t size;
    void *context;
    bool (*begin)(void *,uint64_t *);
    UiControl (*child)(void *,UiControl,uint32_t);
    bool (*text)(void *,UiControl,const char *);
    bool (*hint)(void *,UiControl,const char *);
    bool (*visible)(void *,UiControl,bool);
    bool (*place)(void *,UiControl,int,int);
    bool (*bind_person)(void *,UiControl,uint32_t);
    bool (*stars)(void *,UiControl,UiStars);
    bool (*menu_reset)(void *,UiControl);
    bool (*menu_add)(void *,UiControl,unsigned,const char *,const char *,const char *,bool);
    bool (*player)(void *,uint32_t,UiPlayer *);
    bool (*slot)(void *,unsigned,unsigned,UiSlot *);
    bool (*commit)(void *,uint64_t,const UiChange *);
    void (*abort)(void *);
} Fm24UiHostVtable;
#endif
