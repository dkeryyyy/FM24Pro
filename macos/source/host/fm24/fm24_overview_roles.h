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
    // Role bits and alternate positions read by FM27 0x4a53a04 and 0x4a53d2c.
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
    // The reference calculators 0x4a4e0c4 and 0x4a4ff20 consider every eligible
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
    // FM27 PLAYER wrappers 0xd32078 and 0xd32330 normalize suitability to CA.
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
    // The star-input builder uses 0x4a4d1e4 with neighboring positions enabled.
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
    // Native 0x4a4d2fc in single-position mode prefers the first natural position,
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
    // Mode 9 of 0x4a59c90 returns 0, 2, 4, 6, or 8 from left to right.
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
    // 0x151da9c applies the coach's overall opinion and a position-dependent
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
    // Senior bands of game_plugin 0x150a468.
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
    // FM27 0x151d2a4 uses youth codes 1–10. Senior codes 11–20 use gold art.
    if (context->youth_eligible && fm27_star_percent(score, context->baseline) < 40) {
        static const uint8_t youth_thresholds[] = {10, 25, 40, 55, 65, 73, 80, 90, 105};
        const uint8_t band = fm27_star_band(fm27_star_percent(score, context->youth_baseline),
                                           youth_thresholds);
        return (Fm27StarRange){band, band};
    }

    int lower = 10 + fm27_role_half_stars(score, context->baseline);
    int upper = lower;
    if (context->uncertain) {
        // FM27 0x150a9fc spreads the assessment using the person index and judging ability.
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
// (0x19abcd8–0x19abce4). Only a single, visible value is safe to rank.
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

// 77c460..77c488 merges opinions using upper * 100 + lower.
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

#ifdef FMPRO_FM24_OVERVIEW_NATIVE
/* The bindings below are for the same UUID-pinned 24.4.2 ARM64 executable as
 * the tactics hooks. Each positions tree has its own skin marker and owner. */
enum {
    PLAYER_POSITIONS_VTABLE = 0x4fec050,
    PLAYER_OVERVIEW_VTABLE = 0x4feaf38,
    PLAYER_ATTRIBUTES_VTABLE = 0x4fdb4a0,
    OVERVIEW_ROLE_TABLE_VTABLE = 0x518d750,
    OVERVIEW_HINT_VTABLE = 0x51944f0,
    OVERVIEW_STARS_VTABLE = 0x519e840,
    OVERVIEW_HIGHLIGHTS = FOURCC('h','i','a','t'),
    // FM24's 0x770098 writer and 0x76ee90 renderer use these Record keys.
    NATIVE_HIGHLIGHT_REQUIRED = FOURCC('h','i','a','R'),
    NATIVE_HIGHLIGHT_PREFERRED = FOURCC('h','i','a','P'),
    OVERVIEW_PHASE_IP = FOURCC('f','m','I','P'),
    OVERVIEW_PHASE_OOP = FOURCC('f','m','O','P'),
    OVERVIEW_ROLE_FIRST = FOURCC('f','m','r','1'),
    OVERVIEW_ROLE_SLOTS = 8,
    OVERVIEW_ROLE_TABLE = FOURCC('f','m','R','c'),
    OVERVIEW_ROLE_SELECT = FOURCC('s','d','s','t'),
    OVERVIEW_ROLE_DESELECT = FOURCC('s','l','c','d'),
    OVERVIEW_POSITION_SELECT = FOURCC('P','o','S','s'),
    REPORT_POSITION_SELECT = FOURCC('P','o','s','S'),
    OVERVIEW_HIGHLIGHT_MENU = FOURCC('h','i','g','h'),
    OVERVIEW_HIGHLIGHT_TOGGLE = FOURCC('a','t','h','i'),
    OVERVIEW_HIGHLIGHT_EVENT = FOURCC('s','k','p','a'),
    OVERVIEW_CLEAR_EVENT = FOURCC('c','l','a','t'),
    OVERVIEW_ROLE_MASK = FOURCC('a','t','f','r'),
    OVERVIEW_VALUE_ID = FOURCC('i','d',' ',' '),
    OVERVIEW_ATTRIBUTES = FOURCC('p','a','t','t'),
    NATIVE_EVENT_SOURCE = 4, /* Event source pointer at +0x20. */
    NATIVE_OVERVIEW_ATTRIBUTES_LINK = 0x1e0,
    NATIVE_POSITION_OFFSET = 0x2e8,
    NATIVE_ROLE_TITLE_LINK = 0x1b0,
    NATIVE_TABLE_SELECTED_OFFSET = 0x358,
    NATIVE_TABLE_FIXED_ROWS_OFFSET = 0x38c,
    NATIVE_HIGHLIGHT_TOGGLE_OFFSET = 0x1ac,
    NATIVE_HIGHLIGHT_VALUE_OFFSET = 0x478,
    NATIVE_PLAYER_CURRENT_ABILITY = 0x1f8,
};

typedef void (*OverviewRefresh)(void *, const Value *, const Value *);
typedef const Value *(*BoundObject)(void *, size_t);
typedef struct {
    uint32_t id;
    uint32_t padding;
    Value context;
} OverviewObjectRef;
_Static_assert(offsetof(OverviewObjectRef, context) == 8, "FM24 overview object context");
typedef void (*DecodeOverviewRef)(OverviewObjectRef *, const Value *);
typedef bool (*ValueIsList)(const Value *);
typedef const Fm24CompareList *(*ValueList)(const Value *);
typedef const Value *(*ListAt)(const Fm24CompareList *, size_t);
typedef int8_t (*OverviewValueByte)(const Value *);
typedef bool (*OverviewValueBool)(const Value *);
typedef int8_t (*PositionIndex)(uint32_t);
typedef const int8_t *(*OverviewPlayerPositions)(const void *);
typedef int8_t (*OverviewPlayerAttribute)(const void *, int8_t, bool, bool);
typedef const void *(*OverviewHuman)(void);
typedef const void *(*OverviewObjectLookup)(const void *);
typedef int32_t (*OverviewClubBenchmark)(const void *, const void *, int32_t, int32_t);
typedef int32_t (*OverviewPlayerAge)(const void *, const void *);
typedef int32_t (*OverviewScoutJudgement)(const void *, const void *, uint32_t, int8_t *, void *, void *);
typedef int32_t (*OverviewNativeAbility)(const void *, uint32_t, uint64_t, int32_t,
                                         const void *, bool, bool, void *);
typedef bool (*OverviewOpinionProperty)(const void *, uint32_t, Value *);
typedef bool (*OverviewEntityProperty)(void *, uint32_t, Value *);
typedef uint32_t (*OverviewReadAttribute)(const void *, int8_t);
typedef Value *(*ValueString)(Value *, const char *);
typedef void (*ValueAttributeIndex)(Value *, const uint8_t *);
typedef Value *(*ValueRowIndex)(Value *, size_t);
typedef Value *(*ValueMoveRecord)(Value *, Fm24CompareRecord *);
typedef bool (*OverviewSetWidgetProperty)(void *, uint32_t, const Value *);
typedef bool (*OverviewResolveWidgetLink)(void *, void *, bool);
typedef struct OverviewTableRow OverviewTableRow;
typedef void *(*GetOverviewCell)(const void *, size_t, int32_t);
typedef size_t (*OverviewTableRowCount)(const void *);
typedef bool (*SetTableRow)(void *, int, uint32_t, const Value *);
typedef void (*ClearTableSelection)(void *, bool);
typedef void (*SetTableSelection)(void *, const Value *, bool, bool, bool);
typedef void (*SelectTableRow)(void *, const OverviewTableRow *, bool, bool, bool, bool, bool);

_Static_assert((int)OVERVIEW_ROLE_SLOTS >= (int)FM27_ROLE_MENU_MAX, "Overview role capacity");

typedef enum {
    OVERVIEW_PROFILE, OVERVIEW_PTAC,
    REPORT_LIST = FOURCC('f','m','R','p'),
    REPORT_SCOUT = FOURCC('f','m','S','c'),
    REPORT_BEST = FOURCC('f','m','B','s'),
} OverviewView;

typedef struct OverviewBinding {
    void *panel;
    void *overview;
    Fm24OverviewRoles roles;
    Fm24OverviewRoles rendered;
    Fm24OverviewRoleDisplay display;
    void *rendered_table;
    OverviewView view;
    bool rendered_roles;
    bool rows_dirty;
    bool rendering;
    bool writing_highlights;
    struct OverviewBinding *next;
} OverviewBinding;

static OverviewBinding *overview_bindings;
static bool overview_debug;

#define OVERVIEW_TRACE(...) do { \
    if (overview_debug) { \
        fprintf(stderr, "[FMPro overview] " __VA_ARGS__); \
    } \
} while (0)

static bool overview_class(const void *widget, uintptr_t type) {
    return widget && *(const uintptr_t *)widget == fm_image + type;
}

enum { PT_INFORMATION = 0x4fd67a8 };

static void *pt_information_for(void *panel) {
    if (widget_id(panel) != FOURCC('p','p','o','v') ||
        !find_descendant(panel, FOURCC('p','t','R','o'))) return NULL;
    for (void *p = widget_parent(panel); p; p = widget_parent(p)) {
        if (overview_class(p, PT_INFORMATION)) return p;
    }
    return NULL;
}

static void *player_overview_for(void *widget) {
    for (void *parent = widget_parent(widget); parent; parent = widget_parent(parent)) {
        if (overview_class(parent, PLAYER_OVERVIEW_VTABLE)) {
            return parent;
        }
    }
    return NULL;
}

static bool overview_positions_skin(void *positions) {
    return overview_class(positions, PLAYER_POSITIONS_VTABLE) &&
        widget_id(positions) == FOURCC('p','p','i','1') &&
        find_descendant(positions, FOURCC('f','m','O','v'));
}

static bool overview_is_report(const OverviewBinding *binding) {
    return binding->view == REPORT_LIST || binding->view == REPORT_SCOUT || binding->view == REPORT_BEST;
}

static void *overview_report_owner(void *panel, OverviewView *view) {
    // Match the immediate layout in the six opted-in XML files. In
    // particular, ppos alone cannot distinguish the two different layouts.
    static const struct { uint32_t id, parent; OverviewView view; } routes[] = {
        {FOURCC('p','p','o','s'), FOURCC('r','i','g','h'), REPORT_BEST},
        {FOURCC('p','p','o','s'), FOURCC('r','i','A','P'), REPORT_BEST},
        {FOURCC('p','p','o','s'), FOURCC('s','T','R','S'), REPORT_BEST},
        {FOURCC('p','P','O','S'), FOURCC('r','p','C','o'), REPORT_LIST},
        {FOURCC('p','p','o','s'), FOURCC('r','p','O','v'), REPORT_LIST},
        {FOURCC('p','p','o','S'), FOURCC('r','p','P','o'), REPORT_LIST},
        {FOURCC('P','p','o','s'), FOURCC('p','s','r','l'), REPORT_SCOUT},
    };
    if (!overview_class(panel, PLAYER_POSITIONS_VTABLE)) return NULL;
    void *parent = widget_parent(panel);
    if (!parent) return NULL;
    for (size_t i = 0; i < sizeof routes / sizeof *routes; ++i) {
        if (widget_id(panel) == routes[i].id && widget_id(parent) == routes[i].parent &&
            find_descendant(panel, routes[i].view) && find_descendant(panel, FOURCC('f','m','S','t'))) {
            *view = routes[i].view;
            return parent;
        }
    }
    return NULL;
}

static void *overview_linked_attributes(void *overview) {
    // The stock skpa receiver resolves patt through this link. Retry a
    // missing link because the selector can instantiate patt after ppi1.
    unsigned char *link = (unsigned char *)overview + NATIVE_OVERVIEW_ATTRIBUTES_LINK;
    if (!NATIVE(OverviewResolveWidgetLink, 0x2ec8140)(link, overview, true)) {
        OVERVIEW_TRACE("link: patt unresolved overview=%p\n", overview);
        return NULL;
    }
    void *attributes;
    memcpy(&attributes, link, sizeof attributes);
    if (!overview_class(attributes, PLAYER_ATTRIBUTES_VTABLE)) {
        OVERVIEW_TRACE("link: unexpected patt class overview=%p widget=%p vtable_rva=0x%llx\n",
                       overview, attributes, attributes ?
                       (unsigned long long)(*(const uintptr_t *)attributes - fm_image) : 0ULL);
        return NULL;
    }
    const uint32_t id = widget_id(attributes);
    if (id != OVERVIEW_ATTRIBUTES) {
        OVERVIEW_TRACE("link: unexpected widget id=0x%08x overview=%p widget=%p\n",
                       id, overview, attributes);
        return NULL;
    }
    OVERVIEW_TRACE("link: patt resolved overview=%p widget=%p\n", overview, attributes);
    return attributes;
}

static uint32_t overview_player_reference(const Value *object) {
    if (!object || object == (const Value *)(fm_image + 0x5304e88)) {
        return 0;
    }
    const Value *reference = record_property(property_record(object), FOURCC('d','r','e','f'));
    uint32_t id;
    if (reference && NATIVE(ValueType, 0x4320a24)(reference) == 1) {
        /* The native integer dref path copies only the ID we need. */
        id = (uint32_t)property_integer(reference);
    } else {
        OverviewObjectRef ref = {0};
        NATIVE(ValueDefault, 0x431f7d4)(&ref.context);
        NATIVE(DecodeOverviewRef, 0x35d197c)(&ref, object);
        destroy_value(&ref.context);
        id = ref.id;
    }
    return (id >> 24) == 1 && person_index((int32_t)(id & 0x7fffff)) ? id : 0;
}

/* 0x391428 returns a retained native player entity through x8. */
static __attribute__((naked, noinline)) void overview_player_entity_at(
        uintptr_t function, void *panel, void **entity, unsigned index) {
    __asm__("mov x16, x0\n"
            "mov x0, x1\n"
            "mov w1, w3\n"
            "mov x8, x2\n"
            "br x16\n");
}

static void overview_player_entity(uintptr_t function, void *panel, void **entity) {
    overview_player_entity_at(function, panel, entity, 0);
}

// An explicitly returned masked/empty value must win over any fallback.
static const Fm24CompareList *overview_display_list(void *entity, void *provider,
                                                   uint32_t key, Value *value) {
    NATIVE(ValueDefault, 0x431f7d4)(value);
    if (!entity) return NULL;
    if (!METHOD(OverviewEntityProperty, entity, 0x20)(entity, key, value) &&
        (!provider || !METHOD(OverviewEntityProperty, provider, 0x20)(provider, key, value))) return NULL;
    return NATIVE(ValueIsList, 0x4320d00)(value) ? NATIVE(ValueList, 0x43209e0)(value) : NULL;
}

static const Fm24CompareList *overview_player_list(void *entity, uint32_t key, Value *value) {
    return overview_display_list(entity, NULL, key, value);
}

static void *overview_live_player(uint32_t player) {
    void *person = player ? NATIVE(FindPerson, 0x34c710c)((int32_t)(player & 0x7fffff)) : NULL;
    return person ? METHOD(PersonPlayer, person, 0x6a8)(person) : NULL;
}

static const int8_t *overview_live_positions(const void *player) {
    // Native role scoring at 0x328b1e4 uses PositionIndex and this same position array.
    return player ? METHOD(OverviewPlayerPositions, player, 0x368)(player) : NULL;
}

static int32_t overview_position_rating(const int8_t *live, const Fm24CompareList *scores,
                                        uint32_t mask) {
    const int index = NATIVE(PositionIndex, 0x482b724)(mask);
    if (index < 0 || index >= FM_POSITION_COUNT) {
        return -1;
    }
    if (live) {
        return live[index];
    }
    if (scores && (size_t)index < (scores->storage[1] - scores->storage[0]) / sizeof(void *)) {
        return NATIVE(OverviewValueByte, 0x4320848)(NATIVE(ListAt, 0x431d518)(scores, (size_t)index));
    }
    return -1;
}

static uint32_t overview_best_position(const int8_t *live, const Fm24CompareList *scores) {
    uint32_t position = 0;
    int32_t best = 0;
    for (size_t slot = 0; slot < FM27_EXACT_POSITION_COUNT; ++slot) {
        const Fm27RolePosition *candidate = &fm27_role_positions[FM27_IN_POSSESSION][slot];
        if (strcmp(candidate->key, fm27_base_positions[candidate->base_index]) != 0) {
            continue;
        }
        const int32_t score = overview_position_rating(live, scores, candidate->position_mask);
        if (score > best && score <= FM24_RATING_MAX) {
            position = candidate->position_mask;
            best = score;
        }
    }
    return position;
}

static uint32_t overview_natural_position(void *panel, uint32_t player) {
    const int8_t *live = overview_live_positions(overview_live_player(player));
    const uint32_t position = live ? overview_best_position(live, NULL) : 0;
    if (position) {
        return position;
    }
    void *entity = NULL;
    overview_player_entity(fm_image + 0x391428, panel, &entity);
    Value value;
    const Fm24CompareList *scores = overview_player_list(entity, FOURCC('P','p','s','a'), &value);
    const uint32_t fallback = scores ? overview_best_position(NULL, scores) : 0;
    destroy_value(&value);
    if (entity) {
        METHOD(WidgetRefresh, entity, 0x40)(entity);
    }
    return fallback;
}

typedef struct {
    void *player;
    int8_t positions[FM_POSITION_COUNT];
    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    int32_t position_rating;
    uint16_t current_ability;
    bool live_attributes, complete_positions;
    Fm27StarRange report_stars;
} OverviewRatings;

static bool overview_has_position_rating(const OverviewRatings *ratings) {
    return ratings->position_rating >= 0 && ratings->position_rating <= FM24_RATING_MAX;
}

static const void *overview_first_report_row(const void *entity) {
    // Mirror the stock refresh at 0x815d4c and its row reader at 0x813ca4.
    // Consume only the already published PPPc for this panel/position.
    const Value *value = record_property((const unsigned char *)entity + 8, FOURCC('P','P','P','c'));
    if (!value || !NATIVE(ValueIsList, 0x4320d00)(value)) return NULL;
    const Fm24CompareList *rows = NATIVE(ValueList, 0x43209e0)(value);
    if (!rows || rows->storage[1] <= rows->storage[0]) return NULL;
    return property_record(NATIVE(ListAt, 0x431d518)(rows, 0));
}

static bool overview_report_opinion(const void *entity, Fm27StarRange *range) {
    const void *row = overview_first_report_row(entity);
    const Value *role = record_property(row, FOURCC('p','a','r','o'));
    const Value *stars = record_property(row, FOURCC('p','a','N','S'));
    if (!role || !NATIVE(ValueUInt64, 0x4320944)(role) || !stars) return false;
    typedef void (*ReadReportRange)(Fm27StarRange *, const Value *);
    *range = (Fm27StarRange){0};
    NATIVE(ReadReportRange, 0x2e9e2ac)(range, stars);
    return fm24_report_stars_known(*range);
}

static uint32_t overview_display_positions(void *entity, void *provider, uint32_t mask,
                                           OverviewRatings *ratings) {
    Value value;
    const Fm24CompareList *positions = overview_display_list(entity, provider, FOURCC('P','p','s','a'), &value);
    if (positions) {
        if (!mask) mask = overview_best_position(NULL, positions);
        const size_t count = (positions->storage[1] - positions->storage[0]) / sizeof(void *);
        ratings->complete_positions = count >= FM_POSITION_COUNT;
        for (size_t index = 0; index < count && index < FM_POSITION_COUNT; ++index) {
            const int8_t score = NATIVE(OverviewValueByte, 0x4320848)(NATIVE(ListAt, 0x431d518)(positions, index));
            if (score >= 0 && score <= FM24_RATING_MAX) ratings->positions[index] = score;
            else if (index != FM_POSITION_SW) ratings->complete_positions = false;
        }
    }
    ratings->position_rating = mask ? overview_position_rating(NULL, positions, mask) : -1;
    destroy_value(&value);
    return mask;
}

static bool overview_entity_ratings_from(void *entity, void *provider, uint32_t mask,
                                         OverviewRatings *ratings, bool report) {
    if (!overview_has_position_rating(ratings))
        overview_display_positions(entity, provider, mask, ratings);
    Value value;
    // 0x795dc8 returns the display-indexed bounds and a separate raw value.
    const Fm24CompareList *attributes = overview_display_list(entity, provider, FOURCC('P','v','a','R'), &value);
    bool available = false;
    if (attributes) {
        const struct { uint64_t padding; Fm24CompareList list; } view = {0, *attributes};
        for (int8_t index = 0; index < FM24_OVERVIEW_ATTRIBUTE_COUNT; ++index) {
            const uint32_t native = NATIVE(OverviewReadAttribute, 0x795dc8)(&view, index);
            if (report) {
                ratings->attributes[index] = fm24_report_attribute(native);
                continue;
            }
            const uint8_t low = (uint8_t)native;
            const uint8_t high = (uint8_t)(native >> 8);
            const uint8_t shown = (uint8_t)(native >> 16);
            const uint8_t rating = shown >= 1 && shown <= FM24_RATING_MAX ? shown :
                low >= 1 && low <= high && high <= FM24_RATING_MAX ? (uint8_t)((low + high + 1) / 2) : 0;
            if (rating) {
                // PvaR exposes 1–20 display values. Match the underlying scale when only it is available.
                ratings->attributes[index] = (int8_t)(rating * 5);
                available = true;
            }
        }
    }
    destroy_value(&value);
    return report ? ratings->position_rating > 0 && overview_has_position_rating(ratings) &&
                    fm24_report_attributes_known(mask, ratings->attributes) : available;
}

static bool overview_entity_ratings(void *entity, uint32_t mask, OverviewRatings *ratings, bool report) {
    return overview_entity_ratings_from(entity, NULL, mask, ratings, report);
}

static bool overview_display_ratings_at(void *widget, unsigned index, uint32_t mask,
                                        OverviewRatings *ratings, bool report) {
    void *entity = NULL;
    overview_player_entity_at(fm_image + 0x391428, widget, &entity, index);
    if (!entity) return false;
    const bool ready = (!report || overview_report_opinion(entity, &ratings->report_stars)) &&
                       overview_entity_ratings(entity, mask, ratings, report);
    METHOD(WidgetRefresh, entity, 0x40)(entity);
    return ready;
}

static bool overview_display_ratings(void *widget, uint32_t mask, OverviewRatings *ratings, bool report) {
    return overview_display_ratings_at(widget, 0, mask, ratings, report);
}

static void overview_live_ratings(void *player, uint32_t mask, OverviewRatings *ratings) {
    const int8_t *positions = overview_live_positions(player);
    ratings->player = player;
    ratings->position_rating = overview_position_rating(positions, NULL, mask);
    if (positions) {
        memcpy(ratings->positions, positions, sizeof ratings->positions);
    }
    bool available = false;
    if (player) {
        memcpy(&ratings->current_ability, (const unsigned char *)player + NATIVE_PLAYER_CURRENT_ABILITY,
               sizeof ratings->current_ability);
    }
    if (positions && (!mask || overview_has_position_rating(ratings))) {
        // The display-index getter at 0x3288848 returns the unrounded byte when x2 is false.
        const OverviewPlayerAttribute get_attribute = METHOD(OverviewPlayerAttribute, player, 0xe8);
        for (int8_t index = 0; index < FM24_OVERVIEW_ATTRIBUTE_COUNT; ++index) {
            const int8_t rating = get_attribute(player, index, false, false);
            ratings->attributes[index] = rating;
            available |= rating > 0;
        }
    }
    ratings->live_attributes = available;
}

static bool overview_role_ratings(OverviewBinding *binding, OverviewRatings *ratings) {
    const uint32_t mask = binding->roles.position;
    if (overview_is_report(binding)) {
        // Zero is a valid familiarity on the profile. Reports need an actual
        // Ppsa read and must not fall back to live attributes, CA or patt.
        *ratings = (OverviewRatings){.position_rating = -1};
        return binding->roles.player && overview_display_ratings(binding->panel, mask, ratings, true);
    }
    overview_live_ratings(overview_live_player(binding->roles.player), mask, ratings);
    bool available = ratings->live_attributes;
    if (!available) {
        available = overview_display_ratings(binding->panel, mask, ratings, false);
        if (binding->view == OVERVIEW_PROFILE && (!available || !overview_has_position_rating(ratings))) {
            void *attributes = overview_linked_attributes(binding->overview);
            if (attributes && overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(attributes, 0)) ==
                              binding->roles.player) {
                available = overview_display_ratings(attributes, mask, ratings, false) || available;
            }
        }
    }
    if (!available || !overview_has_position_rating(ratings)) {
        OVERVIEW_TRACE("scores pending player=0x%08x position=0x%08x familiarity=%d attributes=%d\n",
                       binding->roles.player, mask, ratings->position_rating, available);
        return false;
    }
    OVERVIEW_TRACE("scores player=0x%08x position=0x%08x familiarity=%d source=%s\n",
                   binding->roles.player, mask, ratings->position_rating,
                   ratings->live_attributes ? "player" : "overview entity");
    return true;
}

static unsigned overview_star_familiarity(const OverviewRatings *ratings, uint32_t mask) {
    const int32_t index = NATIVE(PositionIndex, 0x482b724)(mask);
    if (index < 0 || index >= FM_POSITION_COUNT) {
        return FM24_RATING_MAX;
    }
    return fm27_star_position_familiarity(ratings->positions, (FmPositionIndex)index);
}

static unsigned overview_primary_opinion(const OverviewRatings *ratings, const void *team,
                                         uint32_t position, unsigned actual_score) {
    if (ratings->player && team && actual_score) {
        // The same borrowed knowledge object and type-2 call used by stock role rows.
        const void *knowledge = NATIVE(PlayerKnowledge, 0x329257c)(ratings->player, team);
        if (knowledge) {
            const bool national = ((const uint8_t *)team)[0x2f] == 1;
            const int32_t score = NATIVE(OverviewNativeAbility, 0x3828ab8)(
                ratings->player, position, 0, 2, knowledge, national, true, NULL);
            if (score > 0) {
                return (unsigned)score;
            }
        }
    }
    return actual_score;
}

typedef struct {
    uint32_t position;
    unsigned actual, scout;
} OverviewPrimaryStars;

static OverviewPrimaryStars overview_primary_stars(const OverviewRatings *ratings, const void *team) {
    OverviewPrimaryStars primary = {0};
    if (ratings->current_ability) {
        primary.position = fm27_primary_position(ratings->positions);
        const unsigned familiarity = overview_star_familiarity(ratings, primary.position);
        primary.actual = ratings->current_ability * fm27_role_familiarity_multiplier(familiarity, false);
        primary.scout = overview_primary_opinion(ratings, team, primary.position, primary.actual);
    }
    return primary;
}

static const void *overview_field_pointer(const void *object, size_t offset) {
    const void *pointer;
    memcpy(&pointer, (const unsigned char *)object + offset, sizeof pointer);
    return pointer;
}

static const void *overview_active_human(void) {
    const void *human = NATIVE(OverviewHuman, 0x35c5e3c)();
    if (human) {
        return human;
    }
    // 0x1326a9c–0x1326af4 enumerates this manager registry. In single-manager
    // careers it also identifies the viewer while Hhum is still unbound.
    const void *registry = overview_field_pointer((const void *)fm_image, 0x525d400);
    if (!registry) {
        return NULL;
    }
    const void *const *humans = overview_field_pointer(registry, 0x18);
    return humans && humans + 1 == overview_field_pointer(registry, 0x20) ? humans[0] : NULL;
}

static const void *overview_viewer_team(const void *human) {
    // Resolve the active manager's club, independent of the screen's Ttea and Tcon.
    return human ? NATIVE(OverviewObjectLookup, 0x37ca8cc)((const unsigned char *)human + 0x580) : NULL;
}

static const void *overview_first_team(const void *club) {
    if (!club) {
        return NULL;
    }
    const void *const *teams = overview_field_pointer(club, 0x18);
    return teams && teams != overview_field_pointer(club, 0x20) ? teams[0] : NULL;
}

static Fm27StarContext overview_star_context(const OverviewRatings *ratings,
                                           const void *human, const void *club) {
    // FM27 0x150a8c0 uses the viewing team's club benchmark (kind 8), capped at 35000.
    // The FM24 club and staff accessors supply save data to the FM27 bands and range.
    Fm27StarContext context = {0};
    const void *player = ratings->player;
    const int32_t benchmark = NATIVE(OverviewClubBenchmark, 0x332360c)(club, player, 8, 0);
    context.baseline = benchmark < 1 ? 1u : benchmark > FM27_CLUB_STAR_BASELINE_CAP ?
        FM27_CLUB_STAR_BASELINE_CAP : (unsigned)benchmark;

    const uintptr_t *vtable = *(const uintptr_t *const *)player;
    const void *person = (const unsigned char *)player + (ptrdiff_t)vtable[-3];
    const void *first_team = overview_first_team(club);
    const int32_t age = METHOD(OverviewPlayerAge, person, 0x1a0)(person,
                                                               (const void *)(fm_image + 0x4b10294));
    if (age <= 21 && first_team &&
        (first_team == METHOD(OverviewObjectLookup, person, 0x430)(person) ||
         first_team == METHOD(OverviewObjectLookup, person, 0x298)(person))) {
        const int32_t youth = NATIVE(OverviewClubBenchmark, 0x332360c)(club, player, 3, 0);
        context.youth_baseline = youth > 0 ? (unsigned)youth : 1;
        context.youth_eligible = true;
    }

    const void *judge = first_team ? NATIVE(OverviewObjectLookup, 0x3a67e4c)(first_team) : NULL;
    if (!judge) {
        const void *affiliate = NATIVE(OverviewObjectLookup, 0x3328fc8)(club);
        const void *affiliate_team = overview_first_team(affiliate);
        if (affiliate_team) {
            judge = NATIVE(OverviewObjectLookup, 0x3a67e4c)(affiliate_team);
        }
    }
    const void *scouted_person = METHOD(OverviewObjectLookup, person, 0x6a0)(person);
    if (scouted_person) {
        vtable = *(const uintptr_t *const *)scouted_person;
        scouted_person = (const unsigned char *)scouted_person + (ptrdiff_t)vtable[-3];
        context.uncertain = NATIVE(OverviewScoutJudgement, 0x19652a4)(
            judge ? judge : human, scouted_person, 0x62, &context.judging_ability, NULL, NULL) != 2;
    }
    return context;
}

static OverviewBinding *overview_binding(const void *panel) {
    for (OverviewBinding *binding = overview_bindings; binding; binding = binding->next) {
        if (binding->panel == panel) {
            return binding;
        }
    }
    return NULL;
}

static OverviewBinding *overview_attribute_binding(void *attributes) {
    if (widget_id(attributes) == OVERVIEW_ATTRIBUTES) {
        for (OverviewBinding *binding = overview_bindings; binding; binding = binding->next) {
            if (binding->view == OVERVIEW_PROFILE && overview_linked_attributes(binding->overview) == attributes) {
                return binding;
            }
        }
    }
    return NULL;
}

static void overview_unbind(void *panel) {
    for (OverviewBinding **link = &overview_bindings; *link; link = &(*link)->next) {
        OverviewBinding *binding = *link;
        if (binding->panel == panel) {
            *link = binding->next;
            free(binding);
            return;
        }
    }
}

static OverviewBinding *overview_positions_binding(void *panel) {
    OverviewBinding *binding = overview_binding(panel);
    void *ptac = pt_information_for(panel);
    OverviewView view = ptac ? OVERVIEW_PTAC : OVERVIEW_PROFILE;
    void *overview = ptac ? ptac : overview_positions_skin(panel) ?
        player_overview_for(panel) : overview_report_owner(panel, &view);
    if (binding && (binding->overview != overview || binding->view != view)) {
        overview_unbind(panel);
        binding = NULL;
    }
    if (!binding && overview) {
        binding = calloc(1, sizeof *binding);
        if (binding) {
            binding->view = view;
            binding->panel = panel;
            binding->overview = overview;
            binding->next = overview_bindings;
            overview_bindings = binding;
        }
    }
    return binding;
}

static void overview_positions_destroy(void *panel) {
    overview_unbind(panel);
    NATIVE(WidgetRefresh, 0x84045c)(panel);
}

static void overview_positions_delete(void *panel) {
    overview_unbind(panel);
    NATIVE(WidgetRefresh, 0x840460)(panel);
}

static void overview_bind_player(OverviewBinding *binding) {
    unsigned char *panel = binding->panel;
    const Value *object = NATIVE(BoundObject, 0x2d16b70)(panel, 0);
    const uint32_t player = overview_player_reference(object);
    uint32_t position;
    // PoSs normally copies the selected ppip marker's position mask here.
    memcpy(&position, panel + NATIVE_POSITION_OFFSET, sizeof position);
    if (!overview_is_report(binding) && player && !fm27_role_position(FM27_IN_POSSESSION, position)) {
        const uint32_t natural = overview_natural_position(panel, player);
        if (natural && natural != position) {
            position = natural;
            if (binding->view == OVERVIEW_PROFILE) memcpy(panel + NATIVE_POSITION_OFFSET, &position, sizeof position);
        }
    }
    if (binding->view == OVERVIEW_PROFILE && player != binding->roles.player && !panel[NATIVE_HIGHLIGHT_TOGGLE_OFFSET]) {
        panel[NATIVE_HIGHLIGHT_TOGGLE_OFFSET] = true;
    }
    fm24_overview_roles_bind(&binding->roles, player, player ? position : 0);
}

static bool overview_set_text(void *widget, uint32_t key, const char *text) {
    Value value;
    NATIVE(ValueString, 0x431fe60)(&value, text);
    const bool handled = METHOD(OverviewSetWidgetProperty, widget, 0x80)(widget, key, &value);
    destroy_value(&value);
    return handled;
}

static void overview_set_role_hint(void *hint, const Fm27Role *role) {
    // The stock titl/text payload at 0x813c1c goes to the 400 px posh tooltip.
    // FM24's Chinese strings use U+200B to make soft breaks inside paragraphs.
    Fm24CompareRecord record;
    Value title, body, value;
    NATIVE(ValueString, 0x431fe60)(&title, role->name.chinese);
    NATIVE(ValueString, 0x431fe60)(&body, role->overview_hint_chinese);
    NATIVE(RecordInit, 0x4316534)(&record);
    NATIVE(RecordSet, 0x4316b50)(&record, FOURCC('t','i','t','l'), &title);
    NATIVE(RecordSet, 0x4316b50)(&record, FOURCC('t','e','x','t'), &body);
    NATIVE(ValueMoveRecord, 0x4320490)(&value, &record);
    METHOD(OverviewSetWidgetProperty, hint, 0x80)(hint, FOURCC('i','n','h','i'), &value);
    destroy_value(&value);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&record);
    destroy_value(&body);
    destroy_value(&title);
}

static void overview_set_radio(void *widget, bool selected) {
    Value value;
    NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, selected);
    METHOD(OverviewSetWidgetProperty, widget, 0x80)(widget, DISPLAY_VALUE, &value);
    destroy_value(&value);
}

static void overview_highlight_list(Fm24CompareRecord *record, uint32_t key,
                                   const uint8_t *indices, size_t count) {
    Fm24CompareList list;
    NATIVE(Fm24CompareListInit, 0x431d21c)(&list);
    Value value;
    for (size_t index = 0; index < count; ++index) {
        NATIVE(ValueAttributeIndex, 0x432186c)(&value, &indices[index]);
        NATIVE(Fm24CompareListAppend, 0x431d808)(&list, &value);
        destroy_value(&value);
    }
    NATIVE(Fm24ComparePropertyList, 0x431ff38)(&value, &list);
    NATIVE(RecordSet, 0x4316b50)(record, key, &value);
    destroy_value(&value);
    NATIVE(Fm24CompareListDestroy, 0x431d2dc)(&list);
}

static bool overview_highlight_list_matches(const void *record, uint32_t key,
                                            const uint8_t *indices, size_t count) {
    const Value *value = record_property(record, key);
    if (!value || !NATIVE(ValueIsList, 0x4320d00)(value)) {
        return false;
    }
    const Fm24CompareList *list = NATIVE(ValueList, 0x43209e0)(value);
    if (!list || list->storage[1] - list->storage[0] != count * sizeof(void *)) {
        return false;
    }
    for (size_t index = 0; index < count; ++index) {
        if (property_integer(NATIVE(ListAt, 0x431d518)(list, index)) != indices[index]) {
            return false;
        }
    }
    return true;
}

static void overview_make_highlights(Value *value, const uint8_t *required, size_t required_count,
                                     const uint8_t *preferred, size_t preferred_count) {
    Fm24CompareRecord record;
    NATIVE(RecordInit, 0x4316534)(&record);
    overview_highlight_list(&record, NATIVE_HIGHLIGHT_REQUIRED, required, required_count);
    overview_highlight_list(&record, NATIVE_HIGHLIGHT_PREFERRED, preferred, preferred_count);
    NATIVE(ValueMoveRecord, 0x4320490)(value, &record);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&record);
}

static void overview_apply_highlights(OverviewBinding *binding, void *attributes) {
    if (!attributes) {
        OVERVIEW_TRACE("hiat: no patt player=0x%08x\n", binding->roles.player);
        return;
    }
    if (binding->writing_highlights) {
        OVERVIEW_TRACE("hiat: setter refresh in progress widget=%p\n", attributes);
        return;
    }
    const OverviewSetWidgetProperty setter = METHOD(OverviewSetWidgetProperty, attributes, 0x80);
    if (setter != NATIVE(OverviewSetWidgetProperty, 0x76f9d8)) {
        OVERVIEW_TRACE("hiat: unexpected setter widget=%p rva=0x%llx\n", attributes,
                       (unsigned long long)((uintptr_t)setter - fm_image));
        return;
    }
    if (!binding->roles.player) {
        OVERVIEW_TRACE("hiat: no ppi1 player widget=%p\n", attributes);
        return;
    }
    const Value *object = NATIVE(BoundObject, 0x2d16b70)(attributes, 0);
    const uint32_t player = overview_player_reference(object);
    if (player != binding->roles.player) {
        OVERVIEW_TRACE("hiat: player mismatch widget=%p patt=0x%08x ppi1=0x%08x\n",
                       attributes, player, binding->roles.player);
        return;
    }

    const Fm27Role *role = binding->roles.highlight ? binding->roles.selected : NULL;
    const Value *native = (const Value *)((const unsigned char *)attributes + NATIVE_HIGHLIGHT_VALUE_OFFSET);
    const void *current = property_record(native);
    const uint8_t *required = role ? role->hiPc : NULL;
    const uint8_t *preferred = role ? role->hiPa : NULL;
    const size_t required_count = role ? role->hiPc_count : 0;
    const size_t preferred_count = role ? role->hiPa_count : 0;
    if (!role && !current && !NATIVE(ValueIsList, 0x4320d00)(native)) {
        OVERVIEW_TRACE("hiat: already clear player=0x%08x\n", player);
        return;
    }
    if (overview_highlight_list_matches(current, NATIVE_HIGHLIGHT_REQUIRED, required, required_count) &&
        overview_highlight_list_matches(current, NATIVE_HIGHLIGHT_PREFERRED, preferred, preferred_count)) {
        OVERVIEW_TRACE("hiat: unchanged player=0x%08x role=%s\n", player, role ? role->key : "none");
        return;
    }

    binding->writing_highlights = true;
    void *panel = binding->panel;
    Value value;
    overview_make_highlights(&value, required, required_count, preferred, preferred_count);
    // Stock skpa reaches the renderer through atfr. The hiat setter can
    // supply the same display-index lists directly and refresh the tables.
    const bool applied = setter(attributes, OVERVIEW_HIGHLIGHTS, &value);
    OVERVIEW_TRACE("hiat: setter=%d player=0x%08x role=%s hiaR=%zu hiaP=%zu\n",
                   applied, player, role ? role->key : "none", required_count, preferred_count);
    destroy_value(&value);
    if (overview_binding(panel) == binding) {
        binding->writing_highlights = false;
    }
}

static void overview_sync_highlights(OverviewBinding *binding) {
    overview_apply_highlights(binding, overview_linked_attributes(binding->overview));
}

static int32_t overview_fixed_rows(const void *table) {
    int32_t fixed;
    memcpy(&fixed, (const unsigned char *)table + NATIVE_TABLE_FIXED_ROWS_OFFSET, sizeof fixed);
    return fixed;
}

static const OverviewTableRow *overview_native_row(const void *table, int32_t row) {
    /* The table's row vector and non-header row numbering match 0x2db6f50. */
    const size_t index = (size_t)overview_fixed_rows(table) + (size_t)row;
    if (index >= NATIVE(OverviewTableRowCount, 0x2db41b4)(table)) {
        return NULL;
    }
    const unsigned char *model;
    memcpy(&model, (const unsigned char *)table + 0x6c8, sizeof model);
    const OverviewTableRow *const *rows;
    memcpy(&rows, model + 0x18, sizeof rows);
    return rows[index];
}

static void *overview_role_table(void *panel) {
    // The stock links at +0x4e8 and +0x500…0x6f8 cannot resolve the FMPro table or cells.
    void *table = find_descendant(panel, OVERVIEW_ROLE_TABLE);
    return overview_class(table, OVERVIEW_ROLE_TABLE_VTABLE) ? table : NULL;
}

static bool overview_write_stars(void *stars, Fm27StarRange range) {
    const struct {
        uint32_t reserved[5];
        Fm27StarRange range;
    } opinion = {{0}, range};
    // The native paNS serializer reads both rating bytes at +0x14.
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    bool written = false;
    if (NATIVE(OverviewOpinionProperty, 0x38577c0)(&opinion, FOURCC('p','a','N','S'), &value)) {
        written = METHOD(OverviewSetWidgetProperty, stars, 0x80)(stars, DISPLAY_VALUE, &value);
    }
    destroy_value(&value);
    return written;
}

static bool overview_set_stars(void *stars, bool ready, Fm27StarRange range) {
    if (!overview_class(stars, OVERVIEW_STARS_VTABLE)) {
        return false;
    }
    const bool written = ready && overview_write_stars(stars, range);
    set_slot_hidden(stars, !written);
    return !ready || written;
}

static bool overview_render_row(void *table, int32_t row, const Fm27Role *role,
                                bool stars_ready, Fm27StarRange stars_range) {
    Value value;
    // Match 0x814220. 'hidn' writes both the current and requested row visibility.
    // Bit 1 of the native row flags means visible, and layout skips hidden rows.
    if (role || overview_native_row(table, row)) {
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, !role);
        NATIVE(SetTableRow, 0x2db6638)(table, row, HIDDEN, &value);
        destroy_value(&value);
    }
    if (!role) {
        return true;
    }

    NATIVE(ValueRowIndex, 0x43219d4)(&value, (size_t)row);
    NATIVE(SetTableRow, 0x2db6638)(table, row, OVERVIEW_VALUE_ID, &value);
    destroy_value(&value);
    NATIVE(Fm24ComparePropertyUInt64, 0x431fd2c)(&value, role->role_id);
    NATIVE(SetTableRow, 0x2db6638)(table, row, OVERVIEW_ROLE_MASK, &value);
    destroy_value(&value);
    void *stars = NATIVE(GetOverviewCell, 0x2db6f50)(table, 0, row);
    void *hint = NATIVE(GetOverviewCell, 0x2db6f50)(table, 1, row);
    void *caption = NATIVE(GetOverviewCell, 0x2db6f50)(table, 2, row);
    const bool stars_bound = overview_set_stars(stars, stars_ready, stars_range);
    const bool hint_bound = overview_class(hint, OVERVIEW_HINT_VTABLE);
    if (hint_bound) {
        overview_set_role_hint(hint, role);
    }
    if (caption) {
        overview_set_text(caption, FOURCC('t','e','x','t'), role->name.chinese);
    }
    return stars_bound && hint_bound && caption;
}

static void overview_sync_selection(void *table, int32_t desired) {
    const OverviewTableRow *selected;
    memcpy(&selected, (const unsigned char *)table + NATIVE_TABLE_SELECTED_OFFSET, sizeof selected);
    const OverviewTableRow *row = desired < 0 ? NULL : overview_native_row(table, desired);
    if (row == selected) {
        return;
    }
    if (row) {
        // Match 0x2db9a14 without its follow-up scroll to the selection.
        NATIVE(SelectTableRow, 0x2db7fec)(table, row, false, false, true, false, false);
    } else {
        NATIVE(ClearTableSelection, 0x2db74cc)(table, false);
    }
}

static void overview_sync_phase(void *panel, Fm27RolePhase selected) {
    const uint32_t tabs[] = {FOURCC('f','m','i','P'), FOURCC('f','m','o','P')};
    for (unsigned phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
        void *button = find_descendant(panel, tabs[phase]);
        if (button) overview_set_radio(button, phase == (unsigned)selected);
    }
}

static bool overview_report_ready(OverviewBinding *binding, void *native) {
    if (binding->view == REPORT_BEST) {
        void *caption = find_descendant(native, FOURCC('r','o','L','1'));
        return caption && !NATIVE(WidgetHidden, 0x2ec1ec4)(caption, false);
    }
    void *table = find_descendant(native, FOURCC('R','c','o','n'));
    void *info = find_descendant(binding->panel, FOURCC('i','n','F','C'));
    if (!overview_class(table, OVERVIEW_ROLE_TABLE_VTABLE) ||
        NATIVE(WidgetHidden, 0x2ec1ec4)(table, false) || !info) return false;
    // Report overview leaves inFC visible even when all its messages are
    // hidden. The recommendation card initially hides the entire container.
    if (NATIVE(WidgetHidden, 0x2ec1ec4)(info, false)) return true;
    const uint32_t statuses[] = {FOURCC('n','r','L','b'), FOURCC('a','r','b','s'),
                                 FOURCC('p','o','o','l'), FOURCC('s','c','P','b')};
    for (size_t i = 0; i < sizeof statuses / sizeof *statuses; ++i) {
        void *status = find_descendant(info, statuses[i]);
        if (!status || !NATIVE(WidgetHidden, 0x2ec1ec4)(status, false)) return false;
    }
    return true;
}

static bool overview_report_rows(OverviewBinding *binding, void *layer, void *table) {
    Fm24OverviewRoles *state = &binding->roles;
    OverviewRatings ratings;
    if (!overview_role_ratings(binding, &ratings) ||
        !fm24_report_rank(&binding->display, state->phase, state->position, ratings.attributes,
                          ratings.positions, ratings.position_rating, ratings.report_stars)) return false;
    const Fm27Role *best = fm24_overview_display_role(&binding->display, 0);
    if (!best) return false;
    if (binding->view == REPORT_BEST) {
        void *caption = find_descendant(layer, FOURCC('f','m','D','1'));
        void *hint = find_descendant(layer, FOURCC('f','m','H','1'));
        if (!caption || !overview_class(hint, OVERVIEW_HINT_VTABLE)) return false;
        overview_set_role_hint(hint, best);
        return overview_set_text(caption, FOURCC('t','e','x','t'), best->name.chinese);
    }
    if (!table) return false;
    for (int32_t row = 0; row < OVERVIEW_ROLE_SLOTS; ++row) {
        const Fm27Role *role = fm24_overview_display_role(&binding->display, (size_t)row);
        Fm27StarRange range = {0};
        if (role) range = fm24_report_stars(ratings.report_stars, binding->display.rows[row].score,
                                           binding->display.rows[0].score);
        if (!overview_render_row(table, row, role, true, range)) return false;
    }
    if (!state->selection_explicit) state->selected = best;
    overview_sync_selection(table, fm24_overview_display_index(&binding->display, state->selected));
    return true;
}

static void overview_render_report(OverviewBinding *binding) {
    void *panel = binding->panel;
    void *layer = find_descendant(panel, binding->view);
    void *native = find_descendant(panel, FOURCC('f','m','S','t'));
    void *table = overview_role_table(layer);
    binding->rendering = true;
    // Re-evaluate on every refresh, including knowledge changes for the
    // same person. Only swap wrappers, never show a native row or status.
    const bool ready = layer && native && overview_report_ready(binding, native) &&
                       overview_report_rows(binding, layer, table);
    if (ready) {
        overview_sync_phase(layer, binding->roles.phase);
    } else {
        binding->display = (Fm24OverviewRoleDisplay){0};
        binding->roles.selected = NULL;
        binding->roles.selection_explicit = false;
    }
    if (layer) set_slot_hidden(layer, !ready);
    if (native) set_slot_hidden(native, ready);
    if (overview_binding(panel) == binding) {
        binding->rendered = binding->roles;
        binding->rendered_table = ready ? table : NULL;
        binding->rendered_roles = ready;
        binding->rendering = false;
    }
}

static void overview_render_roles(OverviewBinding *binding) {
    if (binding->rendering) {
        return;
    }
    if (overview_is_report(binding)) {
        overview_render_report(binding);
        return;
    }
    void *panel = binding->panel;
    void *table = overview_role_table(panel);
    if (!table) {
        return;
    }

    const Fm24OverviewRoles previous = binding->rendered;
    const bool rebuild = !binding->rendered_roles || table != binding->rendered_table;
    const bool phase_changed = previous.phase != binding->roles.phase;
    const bool position_changed = rebuild || phase_changed || previous.position != binding->roles.position;
    const bool player_changed = previous.player != binding->roles.player;
    const bool update_rows = position_changed || player_changed || binding->rows_dirty;
    binding->rendering = true;
    if (rebuild || phase_changed) {
        overview_sync_phase(panel, binding->roles.phase);
    }

    bool retry_rows = false;
    if (update_rows) {
        const Fm27RolePosition *position = fm24_overview_role_position(binding->roles.phase,
                                                                     binding->roles.position);
        OverviewRatings ratings = {0};
        unsigned scores[FM27_ROLE_MENU_MAX] = {0};
        const bool scores_ready = position && overview_role_ratings(binding, &ratings);
        const void *human = ratings.live_attributes ? overview_active_human() : NULL;
        const void *viewer_team = overview_viewer_team(human);
        const void *viewer_club = viewer_team ? overview_field_pointer(viewer_team, 0x30) : NULL;
        const bool stars_ready = scores_ready && viewer_club;
        const unsigned familiarity = scores_ready ? (unsigned)ratings.position_rating : 0;
        const uint32_t mask = binding->roles.position;
        const bool in_possession = binding->roles.phase == FM27_IN_POSSESSION;
        unsigned star_familiarity = familiarity;
        unsigned reference = 0;
        OverviewPrimaryStars primary = {0};
        Fm27StarContext star_context = {0};
        if (scores_ready) {
            for (size_t row = 0; row < position->two_centre_backs.count; ++row) {
                scores[row] = fm27_role_suitability(fm24_overview_role_at(position, row),
                    ratings.attributes, mask, ratings.positions, familiarity);
            }
        }
        if (stars_ready) {
            star_familiarity = overview_star_familiarity(&ratings, mask);
            reference = fm27_role_reference(ratings.attributes, ratings.positions, binding->roles.phase);
            star_context = overview_star_context(&ratings, human, viewer_club);
            if (!in_possession) {
                primary = overview_primary_stars(&ratings, viewer_team);
            }
        }
        retry_rows = position && binding->roles.player && !stars_ready;
        if (retry_rows) {
            OVERVIEW_TRACE("stars pending player=0x%08x phase=%s position=0x%08x viewer_team=%p player_ptr=%p\n",
                           binding->roles.player, in_possession ? "IP" : "OOP", mask,
                           (void *)viewer_team, ratings.player);
        }
        fm24_overview_sort_roles(&binding->display, position, scores);
        if (!binding->roles.selection_explicit) {
            binding->roles.selected = fm24_overview_display_role(&binding->display, 0);
        }
        for (int32_t row = 0; row < OVERVIEW_ROLE_SLOTS; ++row) {
            const Fm27Role *role = fm24_overview_display_role(&binding->display, (size_t)row);
            Fm27StarRange range = {0};
            if (role && stars_ready) {
                const unsigned score = binding->display.rows[row].score;
                const unsigned ability = fm27_role_ability(role, score, familiarity, reference,
                                                          ratings.current_ability);
                const unsigned star_score = in_possession ?
                    ability * fm27_role_familiarity_multiplier(star_familiarity, true) :
                    fm27_oop_star_score(ability, primary.actual, primary.scout, primary.position,
                                        mask, familiarity, star_familiarity);
                range = fm27_role_star_range(star_score, binding->roles.player & 0x7fffff, &star_context);
                OVERVIEW_TRACE("stars source=%s player=0x%08x phase=%s position=0x%08x role=%s score=%u "
                               "ca=%u ability=%u star_score=%u baseline=%u half_stars=%u..%u codes=%u..%u "
                               "viewer_team=%p player_ptr=%p\n",
                               in_possession ? "fm27-ip-ca" : "fm27-oop",
                               binding->roles.player, in_possession ? "IP" : "OOP", mask, role->key, score,
                               (unsigned)ratings.current_ability, ability, star_score, star_context.baseline,
                               (unsigned)(range.lower > 10 ? range.lower - 10 : range.lower),
                               (unsigned)(range.upper > 10 ? range.upper - 10 : range.upper),
                               (unsigned)range.lower, (unsigned)range.upper, (void *)viewer_team, ratings.player);
            }
            retry_rows |= !overview_render_row(table, row, role, stars_ready, range);
        }
        set_slot_hidden(table, !position);
        if (binding->view == OVERVIEW_PROFILE && binding->display.count > 0) {
            // Resolve r+dl through the same link the stock refresh uses to hide it.
            unsigned char *link = (unsigned char *)panel + NATIVE_ROLE_TITLE_LINK;
            if (NATIVE(OverviewResolveWidgetLink, 0x2ec8140)(link, panel, false)) {
                void *title;
                memcpy(&title, link, sizeof title);
                set_slot_hidden(title, false);
            }
        }
        void *no_role = find_descendant(panel, FOURCC('n','r','L','b'));
        if (position && no_role) {
            set_slot_hidden(no_role, true);
        }
    }

    const bool selection_changed = rebuild || previous.selected != binding->roles.selected;
    if (update_rows || selection_changed) {
        const int32_t selected = fm24_overview_display_index(&binding->display,
                                                              binding->roles.selected);
        overview_sync_selection(table, selected);
    }
    if (binding->view == OVERVIEW_PROFILE &&
        (selection_changed || player_changed || previous.highlight != binding->roles.highlight)) {
        overview_sync_highlights(binding);
    }
    if (overview_binding(panel) == binding) {
        binding->rendered = binding->roles;
        binding->rendered_table = table;
        binding->rendered_roles = true;
        binding->rows_dirty = retry_rows;
        binding->rendering = false;
    }
}

// The scouting centre keeps the stock single-line selector, even with
// the report skin installed. Do not bind it to the two-phase report UI.
static bool scouting_card_scope(void *panel);
static void scouting_card_render(void *panel);

static void overview_positions_refresh(void *panel, const Value *object, const Value *context) {
    if (scouting_card_scope(panel)) {
        NATIVE(OverviewRefresh, 0x8149bc)(panel, object, context);
        scouting_card_render(panel);
        return;
    }
    OverviewBinding *binding = overview_positions_binding(panel);
    const bool update = binding && !binding->rendering;
    if (update) {
        /* Let native position refresh and selection notifications finish first. */
        binding->rendering = true;
    }
    NATIVE(OverviewRefresh, 0x8149bc)(panel, object, context);
    if (update && overview_binding(panel) == binding) {
        binding->rendering = false;
        overview_bind_player(binding);
        binding->rows_dirty = true;
        overview_render_roles(binding);
    }
}

static void overview_attributes_refresh(void *attributes, const Value *object, const Value *context) {
    NATIVE(OverviewRefresh, 0x76bc48)(attributes, object, context);
    OverviewBinding *binding = overview_attribute_binding(attributes);
    if (!binding) {
        return;
    }
    if (!binding->rendering && binding->rows_dirty) {
        const uint32_t player = overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(attributes, 0));
        if (player && (!binding->roles.player || binding->roles.player == player)) {
            void *panel = binding->panel;
            overview_bind_player(binding);
            overview_render_roles(binding);
            if (overview_binding(panel) == binding) {
                overview_sync_highlights(binding);
            }
            return;
        }
    }
    overview_apply_highlights(binding, attributes);
}

static const Fm27Role *overview_selected_row(const Fm24OverviewRoleDisplay *display,
                                            const Fm24CompareEvent *event) {
    const void *selection = property_record(record_property(event, FOURCC('s','l','c','t')));
    const Value *index = record_property(selection, FOURCC('i','n','d','x'));
    return index ? fm24_overview_display_role(display, (size_t)property_integer(index)) : NULL;
}

static void overview_set_highlight_mode(OverviewBinding *binding, bool highlight) {
    unsigned char *native = (unsigned char *)binding->panel + NATIVE_HIGHLIGHT_TOGGLE_OFFSET;
    binding->roles.highlight = highlight;
    if (*native != highlight) {
        *native = highlight;
        NATIVE(WidgetRefresh, 0x8144f0)(binding->panel);
    }
}

static bool overview_positions_event(void *panel, uint32_t id, Fm24CompareEvent *event) {
    const WidgetEvent original = NATIVE(WidgetEvent, 0x8171e4);
    const bool phase = id == OVERVIEW_PHASE_IP || id == OVERVIEW_PHASE_OOP;
    const bool row = id >= OVERVIEW_ROLE_FIRST && id < OVERVIEW_ROLE_FIRST + OVERVIEW_ROLE_SLOTS;
    const bool select = id == OVERVIEW_ROLE_SELECT || id == OVERVIEW_ROLE_DESELECT;
    const bool toggle = id == OVERVIEW_HIGHLIGHT_MENU &&
        property_tag(record_property(event, OVERVIEW_VALUE_ID)) == OVERVIEW_HIGHLIGHT_TOGGLE;
    if (!phase && !row && !select && !toggle && id != OVERVIEW_POSITION_SELECT && id != REPORT_POSITION_SELECT) {
        return original(panel, id, event);
    }
    if (scouting_card_scope(panel)) {
        const bool handled = original(panel, id, event);
        if (id == REPORT_POSITION_SELECT || id == OVERVIEW_POSITION_SELECT) scouting_card_render(panel);
        return handled;
    }
    OverviewBinding *binding = overview_positions_binding(panel);
    if (!binding) {
        return original(panel, id, event);
    }
    if (binding->view != OVERVIEW_PROFILE && toggle) return original(panel, id, event);
    if (id == REPORT_POSITION_SELECT && !overview_is_report(binding)) return original(panel, id, event);
    if (binding->rendering) {
        return phase || row || select || original(panel, id, event);
    }
    const void *source = event && select ? (const void *)(uintptr_t)event->storage[NATIVE_EVENT_SOURCE] : NULL;
    if (select && (!source || source != overview_role_table(panel))) {
        return original(panel, id, event);
    }
    if (id == OVERVIEW_ROLE_DESELECT) {
        const Value *replacing = record_property(event, FOURCC('s','l','c','t'));
        if (replacing && NATIVE(OverviewValueBool, 0x4320834)(replacing)) {
            // The table sends this before the final sdst when changing rows.
            return true;
        }
    }

    if (id == OVERVIEW_POSITION_SELECT || id == REPORT_POSITION_SELECT || toggle) {
        binding->rendering = true;
        const bool handled = original(panel, id, event);
        if (overview_binding(panel) == binding) {
            binding->rendering = false;
            overview_bind_player(binding);
            if (toggle) {
                binding->roles.highlight = ((unsigned char *)panel)[NATIVE_HIGHLIGHT_TOGGLE_OFFSET] != 0;
            }
            binding->rows_dirty = true;
            overview_render_roles(binding);
        }
        return handled;
    }

    overview_bind_player(binding);
    Fm24OverviewRoles *state = &binding->roles;
    if (phase) {
        fm24_overview_roles_phase(state, id == OVERVIEW_PHASE_IP ? FM27_IN_POSSESSION : FM27_OUT_OF_POSSESSION);
    } else {
        // Row indices belong to the table that emitted the event.
        if (!binding->rendered_roles || state->player != binding->rendered.player ||
            state->position != binding->rendered.position || state->phase != binding->rendered.phase ||
            (select && source != binding->rendered_table)) {
            overview_render_roles(binding);
            return true;
        }
        if (row) {
            const Fm27Role *role = fm24_overview_display_role(&binding->display, id - OVERVIEW_ROLE_FIRST);
            if (!role) {
                return true;
            }
            fm24_overview_roles_choose(state, role);
        } else {
            // The native table has already toggled its selection for mouse/keyboard input.
            state->selected = id == OVERVIEW_ROLE_SELECT ? overview_selected_row(&binding->display, event) : NULL;
            state->selection_explicit = true;
        }
        if (binding->view == OVERVIEW_PROFILE && state->selected) {
            overview_set_highlight_mode(binding, true);
        }
    }
    if (overview_binding(panel) == binding) {
        overview_render_roles(binding);
    }
    return true;
}

static bool overview_attributes_event(void *attributes, uint32_t id, Fm24CompareEvent *event) {
    if (id == OVERVIEW_CLEAR_EVENT) {
        OverviewBinding *binding = overview_attribute_binding(attributes);
        if (binding && !binding->writing_highlights) {
            void *panel = binding->panel;
            binding->roles.selected = NULL;
            binding->roles.selection_explicit = true;
            overview_set_highlight_mode(binding, false);
            if (overview_binding(panel) == binding) {
                overview_render_roles(binding);
            }
            return true;
        }
    }
    return NATIVE(WidgetEvent, 0x76a270)(attributes, id, event);
}

static bool overview_player_event(void *overview, uint32_t id, Fm24CompareEvent *event) {
    // The ppi1 controller still posts its built-in FM24 role packets during a
    // position refresh. They must not replace the hiat supplied by this skin.
    if (id == OVERVIEW_HIGHLIGHT_EVENT && event) {
        const void *source = (const void *)(uintptr_t)event->storage[NATIVE_EVENT_SOURCE];
        const OverviewBinding *binding = source ? overview_binding(source) : NULL;
        if (binding && binding->overview == overview) {
            return true;
        }
    }
    return NATIVE(WidgetEvent, 0x80d600)(overview, id, event);
}
#undef OVERVIEW_TRACE
#endif
#endif
