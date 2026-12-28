#ifndef FMPRO_FM24_OVERVIEW_ROLES_H
#define FMPRO_FM24_OVERVIEW_ROLES_H

#include "fm27_role_catalog_data.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

enum {
    FM24_RATING_MAX = 20,
    FM27_HALF_STARS_MAX = 10,
    FM27_CLUB_STAR_BASELINE_CAP = 35000,
    FM27_RAW_ATTRIBUTE_MAX = 100,
};

/* Both builds store positional familiarity in this order. */
typedef enum {
    FM_POSITION_GK, FM_POSITION_SW, FM_POSITION_DL, FM_POSITION_DC, FM_POSITION_DR,
    FM_POSITION_DM, FM_POSITION_ML, FM_POSITION_MC, FM_POSITION_MR,
    FM_POSITION_AML, FM_POSITION_AMC, FM_POSITION_AMR, FM_POSITION_ST,
    FM_POSITION_WBL, FM_POSITION_WBR, FM_POSITION_COUNT,
} FmPositionIndex;

static const uint32_t fm_position_masks[FM_POSITION_COUNT] = {
    1, 0, 8, 16, 4, 128, 512, 1024, 256, 4096, 8192, 2048, 16384, 64, 32,
};

static inline int fm27_role_wide_familiarity(uint32_t mask, int left, int right, int centre) {
    if (mask & 0x111248) {
        return left;
    }
    return mask & 0x208924 ? right : centre;
}

static inline unsigned fm27_role_effective_familiarity(const Fm27Role *role, uint32_t mask,
        const int8_t positions[FM_POSITION_COUNT], unsigned familiarity) {
    if (familiarity < 12 || !positions) {
        return familiarity;
    }
    const uint64_t id = role->role_id;
    const int dl = positions[FM_POSITION_DL], dr = positions[FM_POSITION_DR];
    const int fullback = fm27_role_wide_familiarity(mask, dl, dr, dl > dr ? dl : dr);
    int alternate = 0;
     
    if (role->phase == FM27_IN_POSSESSION) {
        switch (id) {
        case UINT64_C(1) << 51:
        case UINT64_C(1) << 54:
            alternate = fullback;
            break;
        case UINT64_C(1) << 52:
            alternate = positions[FM_POSITION_DC];
            break;
        case UINT64_C(1) << 27:
        case UINT64_C(1) << 43:
        case UINT64_C(1) << 49:
            alternate = positions[FM_POSITION_AMC];
            break;
        case UINT64_C(1) << 40: { /* False Nine also allows a lower AMC rating. */
            const int amc = positions[FM_POSITION_AMC];
            const int adjusted = amc < 15 ? amc / 2 : amc;
            return adjusted ? (unsigned)(((int)familiarity + adjusted) / 2) : familiarity;
        }
        case UINT64_C(1) << 14:
            alternate = positions[FM_POSITION_DM];
            break;
        }
    } else {
        switch (id) {
        case UINT64_C(1) << 6:
        case UINT64_C(1) << 7:
        case UINT64_C(1) << 8:
            alternate = fullback;
            break;
        case UINT64_C(1) << 10:
        case UINT64_C(1) << 19:
        case UINT64_C(1) << 36:
            alternate = fm27_role_wide_familiarity(mask,
                positions[FM_POSITION_WBL], positions[FM_POSITION_WBR], 0);
            break;
        case UINT64_C(1) << 13:
        case UINT64_C(1) << 29:
        case UINT64_C(1) << 39:
            alternate = fm27_role_wide_familiarity(mask,
                positions[FM_POSITION_ML], positions[FM_POSITION_MR], 0);
            break;
        case UINT64_C(1) << 16:
            alternate = positions[FM_POSITION_DC];
            break;
        case UINT64_C(1) << 17:
        case UINT64_C(1) << 31:
            alternate = positions[FM_POSITION_MC];
            break;
        case UINT64_C(1) << 27:
        case UINT64_C(1) << 40:
        case UINT64_C(1) << 43:
            alternate = positions[FM_POSITION_AMC];
            break;
        case UINT64_C(1) << 33:
        case UINT64_C(1) << 45:
            alternate = fm27_role_wide_familiarity(mask,
                positions[FM_POSITION_AML], positions[FM_POSITION_AMR], 0);
            break;
        }
    }
    return alternate > (int)familiarity ? (familiarity + (unsigned)alternate) / 2 : familiarity;
}

static inline unsigned fm27_role_suitability(const Fm27Role *role,
        const int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT], uint32_t mask,
        const int8_t positions[FM_POSITION_COUNT], unsigned familiarity) {
    if (familiarity > FM24_RATING_MAX) {
        return 0;
    }
    int key = 0, preferable = 0, inverse = 0;
    for (size_t index = 0; index < role->hiPc_count; ++index) {
        key += attributes[role->hiPc[index]];
    }
    for (size_t index = 0; index < role->hiPa_count; ++index) {
        preferable += attributes[role->hiPa[index]];
    }
    for (size_t index = 0; index < role->inverse_count; ++index) {
        const int reversed = FM27_RAW_ATTRIBUTE_MAX - attributes[role->inverse[index]];
        inverse += reversed > 1 ? reversed : 1;
    }
    const unsigned weights = (key > 0 ? 16 : 0) + (preferable > 0 ? 4 : 0) + (inverse > 0 ? 3 : 0);
    if (!weights) {
        return 0;
    }
    // Keep the native float32 divisions, fused operations and truncation at integer boundaries.
    const float key_mean = key > 0 ? (float)key / role->hiPc_count : 0.0f;
    const float preferable_mean = preferable > 0 ? (float)preferable / role->hiPa_count : 0.0f;
    const float inverse_mean = inverse > 0 ? (float)inverse / role->inverse_count : 0.0f;
    const float weighted = fmaf(inverse_mean, 3.0f, fmaf(key_mean, 16.0f, preferable_mean * 4.0f));
    const unsigned raw = (unsigned)(2.0f * (weighted / (float)weights));
    const unsigned position = fm27_role_effective_familiarity(role, mask, positions, familiarity);
    const unsigned gap = FM24_RATING_MAX - position;
    const unsigned penalty = position <= 11 ? 4 * gap : position <= 14 ? 5 * gap / 2 : gap;
    const unsigned suitable = raw - raw * penalty / 100;
    return suitable > 1 ? suitable : 1;
}

static inline unsigned fm27_role_reference(const int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT],
        const int8_t positions[FM_POSITION_COUNT], Fm27RolePhase phase) {
     
    // role in positions rated at least 10, including roles omitted from a two-CB menu.
    static const uint64_t eligible[FM27_PHASE_COUNT][FM_POSITION_COUNT] = {
        {0x20000000001001, 0, 0x9010000000000c, 0x48000021004002, 0x9010000000000c,
         0x400800018010, 0x20800000000c0, 0x301000000020220, 0x20800000000c0,
         0x2280008000080, 0x100020100020200, 0x2280008000080, 0x100800c0c00,
         0x80104000000008, 0x80104000000008},
        {0x7, 0, 0xe00, 0x1f8, 0xe00, 0xf8000, 0x3800000000, 0x38100000, 0x3800000000,
         0x3c000000000, 0x3c0000000, 0x3c000000000, 0x3c0000000000, 0x7000, 0x7000},
    };
    unsigned best = 0;
    for (size_t index = 0; index < FM_POSITION_COUNT; ++index) {
        if (!fm_position_masks[index] || positions[index] < 10) {
            continue;
        }
        for (size_t row = 0; row < sizeof fm27_roles / sizeof *fm27_roles; ++row) {
            const Fm27Role *role = &fm27_roles[row];
            const uint64_t id = role->role_id;
            if (role->phase != phase || !(eligible[phase][index] & id)) {
                continue;
            }
            const unsigned score = fm27_role_suitability(role, attributes, fm_position_masks[index],
                                                         positions, (unsigned)positions[index]);
            const unsigned minimum = phase == FM27_OUT_OF_POSSESSION ? 0 :
                id & UINT64_C(0x600100000000) ? 100 :
                id & UINT64_C(0x90000004000) ? 80 :
                id & UINT64_C(0x4800000000) ? 60 : 0;
            if (score > best && score >= minimum) {
                best = score;
            }
        }
    }
    return best;
}

static inline unsigned fm27_role_ability(const Fm27Role *role, unsigned score,
        unsigned familiarity, unsigned reference, unsigned current_ability) {
     
    if (!score) {
        return current_ability;
    }
    if (!reference) {
        return score;
    }
    if (familiarity <= 14 && score < reference) {
        const float shortfall = 1.0f - (float)score / (float)reference;
        const unsigned divisor = 2 + (unsigned)((shortfall * 800.0f) / 100.0f);
        score += (reference - score) / divisor;
    }
    unsigned ability = current_ability;
    if (score < reference) {
        if (role->phase == FM27_OUT_OF_POSSESSION && ability < 2) {
            ability = 2;
        }
        ability = (unsigned)(((float)score / (float)reference) * (float)ability);
    }
    if (role->phase == FM27_IN_POSSESSION) {
        const uint64_t mask = role->role_mask;
        const unsigned minimum =
            mask & UINT64_C(0x100000) ? 120 :
            mask & UINT64_C(0x600100000000) ? 100 :
            mask & UINT64_C(0x9a000004000) ? 80 :
            mask & UINT64_C(0x4800000000) ? 60 : 0;
        if (ability < minimum) {
            ability /= 2;
        }
    }
    return ability;
}

static inline unsigned fm27_role_familiarity_multiplier(unsigned familiarity, bool has_ip_role) {
    if (familiarity >= 20 || (has_ip_role && familiarity >= 12)) {
        return 220;
    }
    if (familiarity >= 18) {
        return 215;
    }
    return 11 * familiarity + (familiarity >= 12 ? 22 : 0);
}

static inline unsigned fm27_star_position_familiarity(const int8_t positions[FM_POSITION_COUNT],
                                                        FmPositionIndex position) {
     
    if (positions[position] <= 0) {
        return 0;
    }
    const unsigned rating = (unsigned)positions[position];
    switch (position) {
    case FM_POSITION_WBL: return positions[FM_POSITION_DL] == 20 ? 20 : rating;
    case FM_POSITION_WBR: return positions[FM_POSITION_DR] == 20 ? 20 : rating;
    case FM_POSITION_AML: return positions[FM_POSITION_ML] == 20 ? 20 : rating;
    case FM_POSITION_AMR: return positions[FM_POSITION_MR] == 20 ? 20 : rating;
    case FM_POSITION_MC: return positions[FM_POSITION_DM] == 20 && rating < 19 ? 19 : rating;
    case FM_POSITION_ML: return positions[FM_POSITION_AML] >= 18 && positions[FM_POSITION_AML] > (int)rating ?
        (unsigned)positions[FM_POSITION_AML] : rating;
    case FM_POSITION_MR: return positions[FM_POSITION_AMR] >= 18 && positions[FM_POSITION_AMR] > (int)rating ?
        (unsigned)positions[FM_POSITION_AMR] : rating;
    default: return rating;
    }
}

static inline uint32_t fm27_primary_position(const int8_t positions[FM_POSITION_COUNT]) {
     
    // then the first outfield position above 14 in storage order.
    uint32_t accomplished = 0;
    for (size_t i = 0; i < FM_POSITION_COUNT; ++i) {
        const uint32_t mask = fm_position_masks[i];
        if (mask && positions[i] >= 20) {
            return mask;
        }
        if (mask && i != FM_POSITION_GK && positions[i] >= 15 && !accomplished) {
            accomplished = mask;
        }
    }
    return accomplished;
}

static inline int fm27_role_position_line(uint32_t position) {
    if (position & 0x1) {
        return 0;
    }
    if (position & 0x1c) {
        return 2;
    }
    if (position & 0xe0) {
        return 3;
    }
    if (position & 0x700) {
        return 4;
    }
    return (position & 0x3800) ? 5 : 6;
}

static inline int fm27_role_position_side(uint32_t position) {
     
    if (position & 0x11248) {
        return 0;
    }
    if (position & 0x08924) {
        return 8;
    }
    if (position & 0x100000) {
        return 2;
    }
    return (position & 0x200000) ? 6 : 4;
}

static inline unsigned fm27_oop_star_score(unsigned ability, unsigned actual_primary_score,
        unsigned scout_primary_score, uint32_t primary_mask, uint32_t mask,
        unsigned familiarity, unsigned star_familiarity) {
     
    // blend toward 80% of the primary-position score.
    const float ratio = actual_primary_score ? (float)scout_primary_score / (float)actual_primary_score : 1.0f;
    const unsigned assessed = (unsigned)(ratio * (float)ability);
    const unsigned score = assessed * fm27_role_familiarity_multiplier(star_familiarity, false);
    const unsigned primary_floor = (unsigned)((float)scout_primary_score * 0.8f);
    if (score >= primary_floor) {
        return score;
    }
    float blend = 0.9f;
    if (familiarity <= 15) {
        const int distance = fm27_role_position_line(mask) - fm27_role_position_line(primary_mask);
        if (distance <= 0) {
            return score;
        }
        int percent = 90 - 5 * distance;
        if (familiarity < 10) {
            percent += 2 * (fm27_role_position_side(primary_mask) - fm27_role_position_side(mask));
        }
        blend = (float)percent * 0.01f;
    }
    return (unsigned)fmaf((float)primary_floor, blend, (1.0f - blend) * (float)score);
}

static inline uint8_t fm27_star_band(int percent, const uint8_t thresholds[9]) {
    uint8_t stars = 1;
    while (stars < FM27_HALF_STARS_MAX && percent >= thresholds[stars - 1]) {
        ++stars;
    }
    return stars;
}

static inline int fm27_star_percent(unsigned star_score, unsigned baseline) {
    return (int)((float)star_score / (float)(baseline ? baseline : 1) * 100.0f);
}

static inline uint8_t fm27_role_half_stars(unsigned star_score, unsigned baseline) {
     
    static const uint8_t thresholds[][9] = {
        {40, 55, 70, 85, 95, 103, 110, 120, 135},
        {40, 55, 70, 85, 95, 103, 106, 115, 125},
    };
    return fm27_star_band(fm27_star_percent(star_score, baseline), thresholds[baseline >= 33000]);
}

typedef struct {
    unsigned baseline;
    unsigned youth_baseline;
    bool youth_eligible;
    bool uncertain;
    int8_t judging_ability;
} Fm27StarContext;

typedef struct {
    uint8_t lower;
    uint8_t upper;
} Fm27StarRange;

static inline Fm27StarRange fm27_role_star_range(unsigned score, unsigned person_index,
                                                const Fm27StarContext *context) {
     
    if (context->youth_eligible && fm27_star_percent(score, context->baseline) < 40) {
        static const uint8_t youth_thresholds[] = {10, 25, 40, 55, 65, 73, 80, 90, 105};
        const uint8_t band = fm27_star_band(fm27_star_percent(score, context->youth_baseline),
                                           youth_thresholds);
        return (Fm27StarRange){band, band};
    }

    int lower = 10 + fm27_role_half_stars(score, context->baseline);
    int upper = lower;
    if (context->uncertain) {
         
        const int narrow = context->judging_ability >= 16;
        switch (person_index % 3) {
        case 0: upper += narrow ? 1 : 3; break;
        case 1: lower -= narrow ? 1 : 3; break;
        case 2:
            lower -= narrow ? 1 : 2;
            upper += narrow ? 1 : 2;
            break;
        }
        if (upper > 20) {
            lower -= upper - 20;
            upper = 20;
        }
        if (lower < 11) {
            upper += 11 - lower;
            lower = 11;
        }
    }
    return (Fm27StarRange){(uint8_t)lower, (uint8_t)upper};
}

static inline const Fm27RolePosition *fm27_role_position(Fm27RolePhase phase, uint32_t mask) {
    if ((unsigned)phase >= FM27_PHASE_COUNT) {
        return NULL;
    }
    for (size_t slot = 0; slot < FM27_EXACT_POSITION_COUNT; ++slot) {
        const Fm27RolePosition *position = &fm27_role_positions[phase][slot];
        if (position->position_mask == mask) {
            return position;
        }
    }
    return NULL;
}

static inline const Fm27RolePosition *fm24_overview_role_position(Fm27RolePhase phase,
                                                                 uint32_t fm24_mask) {
    const Fm27RolePosition *position = fm27_role_position(phase, fm24_mask);
    if (!position) {
        return NULL;
    }
    const char *base = fm27_base_positions[position->base_index];
    for (size_t slot = 0; slot < FM27_EXACT_POSITION_COUNT; ++slot) {
        const Fm27RolePosition *candidate = &fm27_role_positions[phase][slot];
        if (strcmp(candidate->key, base) == 0) {
            return candidate;
        }
    }
    return NULL;
}

static inline const Fm27Role *fm24_overview_role_at(const Fm27RolePosition *position, size_t row) {
    if (!position || row >= position->two_centre_backs.count) {
        return NULL;
    }
    return &fm27_roles[position->candidates[position->two_centre_backs.rows[row]].role_index];
}

// PvaR's third byte can contain the real value even for FF/FF bounds
 
static inline int8_t fm24_report_attribute(uint32_t packed) {
    const uint8_t low = (uint8_t)packed, high = (uint8_t)(packed >> 8);
    return low && low <= FM24_RATING_MAX && low == high ? (int8_t)(low * 5) : 0;
}

static inline bool fm24_report_attributes_known(uint32_t mask, const int8_t *attributes) {
    // Require both tabs before replacing the native card. A partial set must
    // never rank unknowns as zeros (or as maximums for inverse attributes).
    for (Fm27RolePhase phase = FM27_IN_POSSESSION; phase < FM27_PHASE_COUNT; ++phase) {
        const Fm27RolePosition *position = fm24_overview_role_position(phase, mask);
        if (!position || !position->two_centre_backs.count) return false;
        for (size_t row = 0; row < position->two_centre_backs.count; ++row) {
            const Fm27Role *role = fm24_overview_role_at(position, row);
            for (size_t i = 0; i < role->hiPc_count; ++i)
                if (!attributes[role->hiPc[i]]) return false;
            for (size_t i = 0; i < role->hiPa_count; ++i)
                if (!attributes[role->hiPa[i]]) return false;
            for (size_t i = 0; i < role->inverse_count; ++i)
                if (!attributes[role->inverse[i]]) return false;
        }
    }
    return true;
}

static inline bool fm24_report_stars_known(Fm27StarRange range) {
    return range.lower && range.lower <= range.upper && range.upper <= 20 &&
           (range.lower <= 10) == (range.upper <= 10);
}

// Anchor the best role to the report's own assessment. Apply the same
// relative discount to both ends, preserving uncertainty and youth artwork.
static inline Fm27StarRange fm24_report_stars(Fm27StarRange best, unsigned score, unsigned top) {
    if (!fm24_report_stars_known(best) || !score || score > top) return (Fm27StarRange){0};
    const unsigned steps = best.lower - (best.lower > 10 ? 11 : 1);
    const unsigned drop = (steps * (top - score) + top / 2) / top;
    return (Fm27StarRange){(uint8_t)(best.lower - drop), (uint8_t)(best.upper - drop)};
}

typedef struct {
    const Fm27Role *role;
    unsigned score;
} Fm24OverviewRoleRow;

typedef struct {
    Fm24OverviewRoleRow rows[FM27_ROLE_MENU_MAX];
    size_t count;
} Fm24OverviewRoleDisplay;

static inline void fm24_overview_sort_roles(Fm24OverviewRoleDisplay *display,
        const Fm27RolePosition *position, const unsigned scores[FM27_ROLE_MENU_MAX]) {
    display->count = position ? position->two_centre_backs.count : 0;
    for (size_t index = 0; index < display->count; ++index) {
        const Fm24OverviewRoleRow entry = {fm24_overview_role_at(position, index), scores[index]};
        size_t row = index;
        // Preserve the catalog order when two roles have the same raw score.
        while (row && display->rows[row - 1].score < entry.score) {
            display->rows[row] = display->rows[row - 1];
            --row;
        }
        display->rows[row] = entry;
    }
}

// All report views rank the same published inputs. Invalidate the entire
// result on knowledge loss, including a missing attribute on the other tab.
static inline bool fm24_report_rank(Fm24OverviewRoleDisplay *display, Fm27RolePhase phase,
        uint32_t mask, const int8_t *attributes, const int8_t *positions, int familiarity,
        Fm27StarRange opinion) {
    *display = (Fm24OverviewRoleDisplay){0};
    const Fm27RolePosition *position = fm24_overview_role_position(phase, mask);
    if (!position || familiarity <= 0 || familiarity > FM24_RATING_MAX ||
        !fm24_report_stars_known(opinion) || !fm24_report_attributes_known(mask, attributes)) return false;
    unsigned scores[FM27_ROLE_MENU_MAX] = {0};
    for (size_t row = 0; row < position->two_centre_backs.count; ++row)
        scores[row] = fm27_role_suitability(fm24_overview_role_at(position, row),
            attributes, mask, positions, (unsigned)familiarity);
    fm24_overview_sort_roles(display, position, scores);
    return display->count && display->rows[0].score;
}

// Use one visible benchmark across both comparison tabs. Normalizing
// each tab against itself would always give the top role identical stars.
static inline unsigned fm24_compare_rank(Fm24OverviewRoleDisplay *display, Fm27RolePhase phase,
        uint32_t mask, const int8_t *attributes, const int8_t *positions, int familiarity,
        Fm27StarRange opinion) {
    if (!fm24_report_rank(display, phase, mask, attributes, positions, familiarity, opinion)) return 0;
    const Fm27RolePhase other = phase == FM27_IN_POSSESSION ? FM27_OUT_OF_POSSESSION : FM27_IN_POSSESSION;
    const Fm27RolePosition *position = fm24_overview_role_position(other, mask);
    unsigned reference = display->rows[0].score;
    for (size_t row = 0; row < position->two_centre_backs.count; ++row) {
        const unsigned score = fm27_role_suitability(fm24_overview_role_at(position, row),
            attributes, mask, positions, (unsigned)familiarity);
        if (score > reference) reference = score;
    }
    return reference;
}

 
static inline unsigned fm24_compare_star_order(Fm27StarRange range) {
    return 100u * range.upper + range.lower;
}

static inline const Fm27Role *fm24_overview_display_role(const Fm24OverviewRoleDisplay *display,
                                                       size_t row) {
    return row < display->count ? display->rows[row].role : NULL;
}

static inline int32_t fm24_overview_display_index(const Fm24OverviewRoleDisplay *display,
                                                  const Fm27Role *role) {
    for (size_t row = 0; row < display->count; ++row) {
        if (display->rows[row].role == role) {
            return (int32_t)row;
        }
    }
    return -1;
}

typedef struct {
    uint32_t player;
    uint32_t position;
    Fm27RolePhase phase;
    const Fm27Role *selected;
    bool highlight;
    bool selection_explicit;
} Fm24OverviewRoles;

static inline void fm24_overview_roles_bind(Fm24OverviewRoles *roles, uint32_t player,
                                            uint32_t position) {
    if (roles->player != player) {
        *roles = (Fm24OverviewRoles){.player = player, .highlight = true};
    }
    if (roles->position != position) {
        roles->position = position;
        roles->selected = NULL;
        roles->selection_explicit = false;
    }
}

static inline void fm24_overview_roles_phase(Fm24OverviewRoles *roles, Fm27RolePhase phase) {
    if (roles->phase != phase) {
        roles->phase = phase;
        roles->selected = NULL;
        roles->selection_explicit = false;
    }
}

static inline void fm24_overview_roles_choose(Fm24OverviewRoles *roles, const Fm27Role *role) {
    roles->selected = roles->selected == role ? NULL : role;
    roles->selection_explicit = true;
    if (roles->selected) {
        roles->highlight = true;
    }
}

static int value_position(uint32_t mask){
    for(int j=0;j<FM_POSITION_COUNT;++j)
        if(mask&&fm_position_masks[j]==mask)return j;
    return -1;
}
static int32_t value_rating(const int8_t *live,uint32_t mask){
    int index=value_position(mask);
    if (index < 0 || index >= FM_POSITION_COUNT) {
        return -1;
    }
    if (live) {
        return live[index];
    }
    return -1;
}
static uint32_t best_display_position(const int8_t *live){
    uint32_t position = 0;
    int32_t best = 0;
    for (size_t slot = 0; slot < FM27_EXACT_POSITION_COUNT; ++slot) {
        const Fm27RolePosition *candidate = &fm27_role_positions[FM27_IN_POSSESSION][slot];
        if (strcmp(candidate->key, fm27_base_positions[candidate->base_index]) != 0) {
            continue;
        }
        const int32_t score=value_rating(live,candidate->position_mask);
        if (score > best && score <= FM24_RATING_MAX) {
            position = candidate->position_mask;
            best = score;
        }
    }
    return position;
}
static unsigned display_familiarity(const int8_t *positions,uint32_t mask){
    int index=value_position(mask);
    if (index < 0 || index >= FM_POSITION_COUNT) {
        return FM24_RATING_MAX;
    }
    return fm27_star_position_familiarity(positions, (FmPositionIndex)index);
}
#endif
