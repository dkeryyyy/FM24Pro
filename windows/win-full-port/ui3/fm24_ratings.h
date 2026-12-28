#ifndef FM24_RATINGS_H
#define FM24_RATINGS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum {FM24_VIEW_IP=0, FM24_VIEW_OOP=1, FM24_ATTRS=47, FM24_POSITIONS=15};
/* Value inputs supplied by the application, never inferred from a label or UID.
 * Missing attributes (0) disable full-profile ranking. -1 = unknown position.
 * Order GK SW DL DC DR DM ML MC MR AML AMC AMR ST WBL WBR. */
typedef struct {
    int8_t attributes[FM24_ATTRS]; /* catalog order, 1..100 */
    int8_t positions[FM24_POSITIONS]; /* -1 or 0..20 */
} Fm24Ratings;
/* Pass NULL when viewer/assessment is unknown. CA 1..200 and club benchmark
 * are required for stars. 0 means unavailable. Club is capped at 35000.
 * scout_primary is limited to 65535 in this API for safe arithmetic.
 * Zero uses the Mac actual-primary fallback. When uncertain the
 * stable assessment person index is REQUIRED (0 is valid), judging 1..20. */
typedef struct {
    unsigned ca, club, youth_club, scout_primary, person_index, judging;
    bool youth_eligible, uncertain, has_person_index;
} Fm24Assessment;
typedef struct {
    unsigned score;
    bool ranked, known, youth, primary_fallback;
    uint8_t lower, upper; /* half-star units 1..10. Unknown = both 0. */
    uint8_t code_low, code_high; /* original bands, youth 1..10 or senior 11..20 */
} Fm24RatingResult;
#endif
