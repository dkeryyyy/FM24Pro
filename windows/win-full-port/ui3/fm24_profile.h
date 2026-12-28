#ifndef FM24_PROFILE_H
#define FM24_PROFILE_H
#include "fm24_ratings.h"
#define FM24_PROFILE_API_VERSION 1u
enum { FM24_PROFILE_ROWS=4, FM24_PROFILE_MAX=6 };
typedef struct {
    uint32_t player, position_mask; /* logical player (nonzero); 0 mask = best position */
    unsigned phase;                 /* IP or OOP */
    const Fm24Ratings *ratings;     /* optional. NULL: catalog order */
    const Fm24Assessment *assessment; /* optional. NULL: hide stars */
    bool exact_known;               /* if false use direct 15-position lookup only */
    int exact_familiarity;          /* 0..20 for the selected exact position */
    bool report;                    /* separate report mode, uses published band only */
    uint8_t report_low, report_high; /* raw 1..10 or 11..20 in report mode */
} Fm24ProfileInput;
typedef struct {
    const char *key,*name_zh,*hint_title,*hint_body,*description_zh;
    uint32_t duty_mask;
    Fm24RatingResult rating;
    bool visible,selected;
} Fm24ProfileRow;
typedef struct {
    uint64_t generation;
    uint32_t player, position_mask, base_mask;
    unsigned phase;
    size_t total;
    bool explicit_choice, report;
    Fm24ProfileRow rows[FM24_PROFILE_MAX];
} Fm24Profile;
typedef enum { FM24_PROFILE_OK, FM24_PROFILE_EMPTY, FM24_PROFILE_INVALID,
               FM24_PROFILE_STALE } Fm24ProfileResult;
/* Caller owns one zero-initialized state per view. Serialize calls. Borrowed
 * inputs expire on return. Rows use immutable UTF-8 strings with program
 * lifetime. Rebuilding invalid/empty input clears all prior output. Every
 * successful edit invalidates previous events. Use a fresh state on exhaustion.
 * bind chooses desired phase explicitly, IP if the caller initializes to 0.
 * select(toggle=true) models a role button, false models table selection. */
Fm24ProfileResult fm24_profile_bind(Fm24Profile *,const Fm24ProfileInput *);
Fm24ProfileResult fm24_profile_select(Fm24Profile *,uint64_t generation,size_t row,bool toggle);
Fm24ProfileResult fm24_profile_deselect(Fm24Profile *,uint64_t generation);
/* Copies up to four rows from first, clearing all unused cells. Total stays
 * available on state. Non-overlapping caller buffers. */
size_t fm24_profile_four(const Fm24Profile *,size_t first,Fm24ProfileRow out[FM24_PROFILE_ROWS]);
#endif
