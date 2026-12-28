#ifndef FMPRO_FM24_PROGRESSION_H
#define FMPRO_FM24_PROGRESSION_H

#include "fm24_training_roles.h"

#include <stdatomic.h>

enum {
    FM24_PROGRESSION_FIRST_ATTRIBUTE = FM27_TRAINING_INTERNAL_FIRST_ATTRIBUTE,
    FM24_PROGRESSION_ATTRIBUTE_COUNT = 54,
    FM24_PROGRESSION_LAST_ATTRIBUTE = FM24_PROGRESSION_FIRST_ATTRIBUTE + FM24_PROGRESSION_ATTRIBUTE_COUNT - 1,
    FM24_PROGRESSION_POSITION_BITS = 15,
    FM24_PROGRESSION_ROLE_BITS = 64,
    FM24_PROGRESSION_NO_IP = FM24_PROGRESSION_ROLE_BITS,
    FM24_PROGRESSION_NO_OOP = FM27_OOP_TRAINING_COUNT,
    FM24_PROGRESSION_STOCK_FOCUS_COUNT = 27,
    FM24_PROGRESSION_AI_CAPACITY = 65536,
    FM24_PROGRESSION_AI_PROBES = 32,
    FM24_PROGRESSION_AI_RETENTION_DAYS = 15,
};

#define FM24_PROGRESSION_ATTRIBUTE_MASK ((UINT64_C(1) << FM24_PROGRESSION_ATTRIBUTE_COUNT) - 1)

/* FM24 0x48314a4, cross-checked against fmpro/fm27_role_catalog.json. */
static const uint8_t fm24_progression_display_attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT] = {
    27, 28, 29, 46, 26, 30, 36, 47, 48, 31, 34, 15, 16, 17, 18, 19,
    45, 20, 22, 23, 50, 24, 38, 37, 42, 60, 32, 58, 25, 33, 66, 41,
    55, 21, 35, 43, 44, 67, 68, 49, 61, 57, 53, 52, 51, 54, 65,
};

typedef enum {
    FM24_PROGRESSION_NONE,
    FM24_PROGRESSION_FOCUS,
    FM24_PROGRESSION_IP,
    FM24_PROGRESSION_OOP,
} Fm24ProgressionTarget;

typedef struct {
    uint64_t focus_mask, ip_mask, oop_mask;
    uint64_t ip_role_id, oop_role_id;
    int focus_id, oop_training_index;
    unsigned union_n;
    double union_multiplier, focus_scale;
    bool is_rehab;
} Fm24ProgressionPlan;

typedef struct {
    uint64_t ip_role_id;
    int oop_training_index, focus_id;
    uint32_t assigned_day;
} Fm24ProgressionAssignment;

typedef struct {
    uint32_t position, day;
    uint64_t stock_role_mask, synced_oop_role_id;
    int stock_focus_id;
    bool goalkeeper;
    uint8_t rehab_mask;
    int8_t positions[FM_POSITION_COUNT];
    uint8_t attributes[FM24_PROGRESSION_ATTRIBUTE_COUNT];
} Fm24ProgressionAiInput;

typedef struct {
    uint8_t ip_bit, oop_row;
} Fm24ProgressionRoleMap;

typedef struct {
    uint64_t ip_targets[FM24_PROGRESSION_ROLE_BITS];
    Fm24ProgressionRoleMap roles[FM24_PROGRESSION_POSITION_BITS][FM24_PROGRESSION_ROLE_BITS + 1];
    const Fm27RolePosition *positions[FM27_PHASE_COUNT][FM24_PROGRESSION_POSITION_BITS];
    const Fm27Role *oop_roles[FM27_OOP_TRAINING_COUNT];
    uint64_t oop_candidates[FM24_PROGRESSION_POSITION_BITS];
    double focus_scales[2][FM27_TRAINING_FOCUS_COUNT];
} Fm24ProgressionTables;

_Static_assert(sizeof(Fm24ProgressionTables) <= 32 * 1024, "background progression table budget");

static inline unsigned fm24_progression_count(uint64_t mask) {
    return (unsigned)__builtin_popcountll(mask);
}

static inline unsigned fm24_progression_role_bit(uint64_t role_id) {
    return role_id ? (unsigned)__builtin_ctzll(role_id) : FM24_PROGRESSION_NO_IP;
}

static inline uint64_t fm24_progression_attribute_bit(unsigned attribute) {
    const unsigned index = attribute - FM24_PROGRESSION_FIRST_ATTRIBUTE;
    return index < FM24_PROGRESSION_ATTRIBUTE_COUNT ? UINT64_C(1) << index : 0;
}

static inline const Fm27OopTraining *fm24_progression_oop(int training_index) {
    const unsigned row = (unsigned)training_index - (unsigned)FM27_OOP_TRAINING_FIRST_INDEX;
    return row < FM27_OOP_TRAINING_COUNT ? &fm27_oop_training[row] : NULL;
}

static inline uint64_t fm24_progression_focus_mask(int focus_id, bool goalkeeper) {
    if ((unsigned)focus_id >= FM27_TRAINING_FOCUS_COUNT) {
        return 0;
    }
    const Fm27TrainingFocus *focus = &fm27_training_focuses[focus_id];
    return goalkeeper ? focus->gk_internal_targets : focus->internal_targets;
}

static inline bool fm24_progression_focus_eligible(int focus_id, bool goalkeeper) {
    const unsigned type = goalkeeper ? FM27_TRAINING_GK : FM27_TRAINING_OUTFIELD;
    return (unsigned)focus_id < FM27_TRAINING_FOCUS_COUNT &&
        (fm27_training_focuses[focus_id].eligibility & type);
}

static inline void fm24_progression_finish_plan(Fm24ProgressionPlan *plan, bool goalkeeper) {
    plan->focus_mask &= FM24_PROGRESSION_ATTRIBUTE_MASK;
    plan->ip_mask &= FM24_PROGRESSION_ATTRIBUTE_MASK;
    plan->oop_mask &= FM24_PROGRESSION_ATTRIBUTE_MASK;
    plan->union_n = fm24_progression_count(plan->focus_mask | plan->ip_mask | plan->oop_mask);
    plan->union_multiplier = plan->union_n ? 1.0 + 1.0 / (double)plan->union_n : 1.0;
    const unsigned focus_n = fm24_progression_count(plan->focus_mask);
    plan->is_rehab = (unsigned)plan->focus_id < 5;
    const unsigned reference = plan->is_rehab
        ? fm24_progression_count(fm24_progression_focus_mask(4, goalkeeper)) : 3;
    plan->focus_scale = focus_n ? sqrt((double)reference / focus_n) : 1.0;
}

static inline Fm24ProgressionTarget fm24_progression_target(const Fm24ProgressionPlan *plan,
                                                             unsigned attribute) {
    const uint64_t bit = fm24_progression_attribute_bit(attribute);
    if (plan->focus_mask & bit) {
        return FM24_PROGRESSION_FOCUS;
    }
    if (plan->ip_mask & bit) {
        return FM24_PROGRESSION_IP;
    }
    return (plan->oop_mask & bit) ? FM24_PROGRESSION_OOP : FM24_PROGRESSION_NONE;
}

static inline void fm24_progression_scale(double scale, double *multiplier, int *bonus) {
    *multiplier = fma(*multiplier - 1.0, scale, 1.0);
    *bonus = (int)round(*bonus * scale);
}

/* FM27 uses single-precision operands at the native gain assembly site. */
static inline void fm24_progression_scale_native(float scale, float *multiplier, int *bonus) {
    *multiplier = fmaf(*multiplier - 1.0f, scale, 1.0f);
    *bonus = (int)roundf(*bonus * scale);
}

static inline double fm24_progression_oop_scale(unsigned coefficient) {
    return fmin(2.0, 0.75 + (double)coefficient / 16.0);
}

static inline uint64_t fm24_progression_ip_targets(const Fm27Role *role) {
    uint64_t targets = 0;
    for (unsigned i = 0; i < role->hiPc_count; ++i) {
        targets |= fm24_progression_attribute_bit(fm24_progression_display_attributes[role->hiPc[i]]);
    }
    for (unsigned i = 0; i < role->hiPa_count; ++i) {
        targets |= fm24_progression_attribute_bit(fm24_progression_display_attributes[role->hiPa[i]]);
    }
    return targets;
}

/* Stock training's subtype 0 and role mask without duty override, evaluated
 * by FM24 ARM64 0x4830580 for each role in compact table 0x4afc348. */
static const uint64_t fm24_progression_stock_ip_targets[FM24_PROGRESSION_ROLE_BITS] = {
    [0] = UINT64_C(0x204000003ff800), [1] = UINT64_C(0x10000000000200),
    [2] = UINT64_C(0x000060201602a0), [3] = UINT64_C(0x20442430040200),
    [4] = UINT64_C(0x302030305602a0), [5] = UINT64_C(0x10002000860000),
    [6] = UINT64_C(0x10000030860080), [7] = UINT64_C(0x00446420c000c3),
    [9] = UINT64_C(0x10400004c604d2), [10] = UINT64_C(0x10041014c604c4),
    [11] = UINT64_C(0x10446420c600c6), [12] = UINT64_C(0x204000007bf800),
    [14] = UINT64_C(0x3008f010d602a8), [15] = UINT64_C(0x10040010d60480),
    [16] = UINT64_C(0x10247430d602d6), [17] = UINT64_C(0x10400014c604c2),
    [18] = UINT64_C(0x002c9000460008), [19] = UINT64_C(0x10000400c6004c),
    [20] = UINT64_C(0x1044f430c2004a), [24] = UINT64_C(0x10000000d00680),
    [27] = UINT64_C(0x10446424c000d6), [28] = UINT64_C(0x20687030020220),
    [29] = UINT64_C(0x00000000100200), [30] = UINT64_C(0x20202430c40262),
    [31] = UINT64_C(0x206c6030460000), [32] = UINT64_C(0x10440404c604c6),
    [33] = UINT64_C(0x30001010160220), [35] = UINT64_C(0x3028b0305602a0),
    [36] = UINT64_C(0x20281010120228), [37] = UINT64_C(0x10400014c604c2),
    [38] = UINT64_C(0x00446434d602e3), [39] = UINT64_C(0x10040014c604d2),
    [40] = UINT64_C(0x10440414c604c6), [41] = UINT64_C(0x30446420c600c6),
    [42] = UINT64_C(0x000cb020420009), [43] = UINT64_C(0x10400010c40480),
    [44] = UINT64_C(0x204020300402a0), [45] = UINT64_C(0x30042420c60044),
    [46] = UINT64_C(0x30446430d604d2), [47] = UINT64_C(0x10042420c606d2),
    [48] = UINT64_C(0x30002030d606c0), [49] = UINT64_C(0x10446420c404d3),
    [50] = UINT64_C(0x300474205602f4), [51] = UINT64_C(0x30689000c602a8),
    [52] = UINT64_C(0x3068d020d602aa),
};

static inline unsigned fm24_progression_position_bit(uint32_t position, bool goalkeeper) {
    const uint32_t outfield = position & UINT32_C(0x7ffe);
    return goalkeeper ? 0 : outfield ? (unsigned)__builtin_ctz(outfield) : 10;
}

static inline unsigned fm24_progression_stock_role_bit(uint64_t role_mask) {
    /* FM24 compact role table at 0x4afc348 and duty bits at 0x4afc4c0. */
    return fm24_progression_role_bit(role_mask & ~UINT64_C(0x406e00000));
}

static inline unsigned fm24_progression_target_similarity(uint64_t source, uint64_t candidate) {
    const unsigned overlap = fm24_progression_count(source & candidate);
    const unsigned count = fm24_progression_count(candidate);
    return count ? 1000U * overlap * overlap / count : 0;
}

static inline const Fm27Role *fm24_progression_map_ip(const Fm24ProgressionTables *tables,
        const Fm27RolePosition *position, unsigned role_bit, uint64_t stock_targets) {
    const Fm27RoleMenu *menu = &position->two_centre_backs;
    const Fm27Role *best = &fm27_roles[position->candidates[menu->rows[0]].role_index];
    unsigned best_score = 0;
    for (unsigned i = 0; i < menu->count; ++i) {
        const Fm27Role *role = &fm27_roles[position->candidates[menu->rows[i]].role_index];
        const unsigned bit = fm24_progression_role_bit(role->role_id);
        if (bit == role_bit) {
            return role;
        }
        const unsigned score = fm24_progression_target_similarity(stock_targets, tables->ip_targets[bit]);
        if (score > best_score) {
            best = role;
            best_score = score;
        }
    }
    return best;
}

static inline uint8_t fm24_progression_map_oop(const Fm27RolePosition *position, uint64_t ip_targets,
                                               unsigned ip_bit) {
    if (position->position_mask == 1) {
        /* Goalkeeper, Sweeper Keeper, and Line Keeper match the three IP variants. */
        return ip_bit == 12 ? 1 : ip_bit == 53 ? 2 : 0;
    }
    const Fm27RoleMenu *menu = &position->two_centre_backs;
    const Fm27Role *best = &fm27_roles[position->candidates[menu->rows[0]].role_index];
    unsigned best_score = 0;
    for (unsigned i = 0; i < menu->count; ++i) {
        const Fm27Role *role = &fm27_roles[position->candidates[menu->rows[i]].role_index];
        const Fm27OopTraining *training = fm24_progression_oop(role->training_role_index);
        const unsigned score = training ? fm24_progression_target_similarity(ip_targets, training->internal_targets) : 0;
        if (score > best_score) {
            best = role;
            best_score = score;
        }
    }
    return (uint8_t)(best->training_role_index - FM27_OOP_TRAINING_FIRST_INDEX);
}

static inline void fm24_progression_tables_init(Fm24ProgressionTables *tables) {
    *tables = (Fm24ProgressionTables){0};
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
        const Fm27Role *role = &fm27_roles[i];
        if (role->phase == FM27_IN_POSSESSION) {
            const unsigned bit = fm24_progression_role_bit(role->role_id);
            tables->ip_targets[bit] = fm24_progression_ip_targets(role);
        } else {
            const unsigned row = (unsigned)role->training_role_index - (unsigned)FM27_OOP_TRAINING_FIRST_INDEX;
            tables->oop_roles[row] = role;
        }
    }
    for (unsigned phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
        for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
            const Fm27RolePosition *position = &fm27_role_positions[phase][i];
            const uint32_t mask = position->position_mask;
            if (mask && mask < (1U << FM24_PROGRESSION_POSITION_BITS) && !(mask & (mask - 1))) {
                tables->positions[phase][__builtin_ctz(mask)] = position;
            }
        }
        /* Stock also has a historic sweeper position with no current role menu. */
        tables->positions[phase][1] = tables->positions[phase][4];
    }
    for (unsigned i = 0; i < FM24_PROGRESSION_POSITION_BITS; ++i) {
        const Fm27RolePosition *ip = tables->positions[FM27_IN_POSSESSION][i];
        const Fm27RolePosition *oop = tables->positions[FM27_OUT_OF_POSSESSION][i];
        for (size_t slot = 0; slot < FM27_EXACT_POSITION_COUNT; ++slot) {
            const Fm27RolePosition *candidate = &fm27_role_positions[FM27_OUT_OF_POSSESSION][slot];
            if (candidate->base_index != oop->base_index) {
                continue;
            }
            for (unsigned j = 0; j < candidate->candidate_count; ++j) {
                const Fm27Role *role = &fm27_roles[candidate->candidates[j].role_index];
                tables->oop_candidates[i] |= UINT64_C(1) <<
                    (role->training_role_index - FM27_OOP_TRAINING_FIRST_INDEX);
            }
        }
        for (unsigned role = 0; role <= FM24_PROGRESSION_ROLE_BITS; ++role) {
            const uint64_t stock_targets = role < FM24_PROGRESSION_ROLE_BITS
                ? fm24_progression_stock_ip_targets[role] : 0;
            const unsigned ip_bit = fm24_progression_role_bit(
                fm24_progression_map_ip(tables, ip, role, stock_targets)->role_id);
            tables->roles[i][role] = (Fm24ProgressionRoleMap){
                (uint8_t)ip_bit, fm24_progression_map_oop(oop, tables->ip_targets[ip_bit], ip_bit),
            };
        }
    }
    for (unsigned gk = 0; gk < 2; ++gk) {
        for (int focus = 0; focus < FM27_TRAINING_FOCUS_COUNT; ++focus) {
            Fm24ProgressionPlan plan = {.focus_id = focus, .focus_mask = fm24_progression_focus_mask(focus, gk != 0)};
            fm24_progression_finish_plan(&plan, gk != 0);
            tables->focus_scales[gk][focus] = plan.focus_scale;
        }
    }
}

static inline int fm24_progression_stock_focus(int id, bool goalkeeper) {
    /* Legacy named counterparts, plus the two retired GK focuses. */
    static const int8_t focus[FM24_PROGRESSION_STOCK_FOCUS_COUNT] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 19, 20, 22, 23, 21,
        24, 25, 28, 29, 29, 30, 31, 32, 32,
    };
    if ((unsigned)id >= FM24_PROGRESSION_STOCK_FOCUS_COUNT ||
        !fm24_progression_focus_eligible(focus[id], goalkeeper)) {
        return FM24_TRAINING_FOCUS_NONE;
    }
    return focus[id];
}

static inline Fm24ProgressionPlan fm24_progression_assignment_plan(const Fm24ProgressionTables *tables,
        Fm24ProgressionAssignment assignment, bool goalkeeper) {
    const unsigned ip = fm24_progression_role_bit(assignment.ip_role_id);
    const Fm27OopTraining *oop = fm24_progression_oop(assignment.oop_training_index);
    const int focus = fm24_progression_focus_eligible(assignment.focus_id, goalkeeper)
        ? assignment.focus_id : FM24_TRAINING_FOCUS_NONE;
    if (oop && (oop->training_index < -28) != goalkeeper) {
        oop = NULL;
    }
    Fm24ProgressionPlan plan = {
        .ip_role_id = assignment.ip_role_id,
        .ip_mask = ip < FM24_PROGRESSION_ROLE_BITS ? tables->ip_targets[ip] : 0,
        .oop_role_id = oop ? oop->role_id : 0,
        .oop_mask = oop ? oop->internal_targets : 0,
        .oop_training_index = oop ? oop->training_index : FM24_TRAINING_OOP_UNSET,
        .focus_id = focus,
        .focus_mask = fm24_progression_focus_mask(focus, goalkeeper),
    };
    plan.union_n = fm24_progression_count(plan.focus_mask | plan.ip_mask | plan.oop_mask);
    plan.union_multiplier = plan.union_n ? 1.0 + 1.0 / (double)plan.union_n : 1.0;
    plan.focus_scale = focus >= 0 ? tables->focus_scales[goalkeeper][focus] : 1.0;
    plan.is_rehab = (unsigned)focus < 5;
    return plan;
}

static inline Fm24ProgressionPlan fm24_progression_fallback(const Fm24ProgressionTables *tables,
        uint32_t position, uint64_t stock_role_mask, int stock_focus_id, bool goalkeeper) {
    const unsigned pos = fm24_progression_position_bit(position, goalkeeper);
    const unsigned role = fm24_progression_stock_role_bit(stock_role_mask);
    const Fm24ProgressionRoleMap mapping = tables->roles[pos][role];
    const Fm24ProgressionAssignment assignment = {
        .ip_role_id = UINT64_C(1) << mapping.ip_bit,
        .oop_training_index = fm27_oop_training[mapping.oop_row].training_index,
        .focus_id = fm24_progression_stock_focus(stock_focus_id, goalkeeper),
    };
    return fm24_progression_assignment_plan(tables, assignment, goalkeeper);
}

static inline Fm24ProgressionPlan fm24_progression_human(const Fm24ProgressionTables *tables,
        Fm24ProgressionPlan fallback, Fm24TrainingSelection selection, bool goalkeeper) {
    const Fm24ProgressionAssignment assignment = {
        .ip_role_id = selection.ip_role_id ? selection.ip_role_id : fallback.ip_role_id,
        .oop_training_index = selection.oop_training_index,
        .focus_id = selection.focus_explicit ? selection.fm27_focus_id : fallback.focus_id,
    };
    return fm24_progression_assignment_plan(tables, assignment, goalkeeper);
}

static inline unsigned fm24_progression_primary_position(const Fm24ProgressionAiInput *input) {
    if (input->goalkeeper || input->position) {
        return fm24_progression_position_bit(input->position, input->goalkeeper);
    }
    int best = 0;
    uint32_t position = 1024;
    for (unsigned i = FM_POSITION_DL; i < FM_POSITION_COUNT; ++i) {
        if (input->positions[i] > best) {
            best = input->positions[i];
            position = fm_position_masks[i];
        }
    }
    return fm24_progression_position_bit(position, false);
}

static inline unsigned fm24_progression_familiarity(const Fm24ProgressionAiInput *input,
                                                      uint32_t mask) {
    for (unsigned i = 0; i < FM_POSITION_COUNT; ++i) {
        if (fm_position_masks[i] == mask) {
            const int value = input->positions[i];
            return value > 0 && value <= FM24_RATING_MAX ? (unsigned)value : FM24_RATING_MAX;
        }
    }
    return FM24_RATING_MAX;
}

static inline const Fm27Role *fm24_progression_choose_role(const Fm27RolePosition *position,
        const Fm24ProgressionAiInput *input, const int8_t *display, uint64_t preferred) {
    const Fm27RoleMenu *menu = &position->two_centre_backs;
    const Fm27Role *best = &fm27_roles[position->candidates[menu->rows[0]].role_index];
    unsigned best_score = 0;
    const unsigned familiarity = fm24_progression_familiarity(input, position->position_mask);
    for (unsigned i = 0; i < menu->count; ++i) {
        const Fm27Role *role = &fm27_roles[position->candidates[menu->rows[i]].role_index];
        if (role->role_id == preferred) {
            return role;
        }
        const unsigned score = fm27_role_suitability(role, display, position->position_mask,
                                                     input->positions, familiarity);
        if (score > best_score) {
            best = role;
            best_score = score;
        }
    }
    return best;
}

static inline const Fm27Role *fm24_progression_choose_oop(const Fm24ProgressionTables *tables,
        unsigned pos, const Fm24ProgressionAiInput *input, const int8_t *display, uint64_t preferred) {
    const Fm27RolePosition *position = tables->positions[FM27_OUT_OF_POSSESSION][pos];
    const unsigned familiarity = fm24_progression_familiarity(input, position->position_mask);
    const Fm27Role *best = fm24_overview_role_at(position, 0);
    unsigned best_score = 0;
    uint64_t candidates = tables->oop_candidates[pos];
    while (candidates) {
        const Fm27Role *role = tables->oop_roles[__builtin_ctzll(candidates)];
        if (role->role_id == preferred) {
            return role;
        }
        const unsigned score = fm27_role_suitability(role, display, position->position_mask,
                                                     input->positions, familiarity);
        if (score > best_score) {
            best = role;
            best_score = score;
        }
        candidates &= candidates - 1;
    }
    return best;
}

static inline bool fm24_progression_ai_focus_eligible(const Fm24ProgressionAiInput *input, int focus) {
    if (!fm24_progression_focus_eligible(focus, input->goalkeeper)) {
        return false;
    }
    return focus < 5 ? (input->rehab_mask & (1U << focus)) != 0 : !input->rehab_mask;
}

static inline bool fm24_progression_ai_focus_compatible(const Fm24ProgressionAiInput *input, int focus,
                                                          int stock_focus, uint64_t role_targets) {
    if (!fm24_progression_ai_focus_eligible(input, focus)) {
        return false;
    }
    const Fm27TrainingFocusCategory category = fm27_training_focuses[focus].category;
    return focus == stock_focus ||
        (category != FM27_TRAINING_SET_PIECE && category != FM27_TRAINING_OUTFIELD_FOCUS) ||
        (fm24_progression_focus_mask(focus, input->goalkeeper) & role_targets);
}

static inline unsigned fm24_progression_attribute_sum(const Fm24ProgressionAiInput *input, uint64_t mask) {
    unsigned sum = 0;
    while (mask) {
        sum += input->attributes[__builtin_ctzll(mask)];
        mask &= mask - 1;
    }
    return sum;
}

static inline int fm24_progression_choose_focus(const Fm24ProgressionAiInput *input, int previous,
        bool retain, uint64_t role_targets) {
    const int stock_focus = fm24_progression_stock_focus(input->stock_focus_id, input->goalkeeper);
    const bool previous_compatible = fm24_progression_ai_focus_compatible(input, previous, stock_focus, role_targets);
    if (previous_compatible && retain) {
        return previous;
    }
    if (stock_focus >= 0 && stock_focus < 5 && fm24_progression_ai_focus_eligible(input, stock_focus)) {
        return stock_focus;
    }
    int best = FM24_TRAINING_FOCUS_NONE;
    unsigned best_sum = 0, best_n = 1;
    for (int id = 0; id < FM27_TRAINING_FOCUS_COUNT; ++id) {
        if (!fm24_progression_ai_focus_compatible(input, id, stock_focus, role_targets)) {
            continue;
        }
        const uint64_t mask = fm24_progression_focus_mask(id, input->goalkeeper);
        const unsigned n = fm24_progression_count(mask);
        const unsigned sum = fm24_progression_attribute_sum(input, mask);
        if (best < 0 || sum * best_n < best_sum * n) {
            best = id;
            best_sum = sum;
            best_n = n;
        }
    }
    /* Keep an existing compatible focus when its average is within two raw points. */
    if (best >= 0 && previous_compatible) {
        const uint64_t mask = fm24_progression_focus_mask(previous, input->goalkeeper);
        const unsigned n = fm24_progression_count(mask);
        const unsigned sum = fm24_progression_attribute_sum(input, mask);
        if (sum * best_n <= (best_sum + 2 * best_n) * n) {
            return previous;
        }
    }
    return best;
}

static inline Fm24ProgressionAssignment fm24_progression_select_ai(const Fm24ProgressionTables *tables,
        const Fm24ProgressionAiInput *input, const Fm24ProgressionAssignment *previous) {
    const unsigned pos = fm24_progression_primary_position(input);
    const unsigned stock_bit = fm24_progression_stock_role_bit(input->stock_role_mask);
    const bool retain = previous && input->day >= previous->assigned_day &&
        input->day - previous->assigned_day < FM24_PROGRESSION_AI_RETENTION_DAYS;
    int8_t display[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    for (unsigned i = 0; i < FM24_OVERVIEW_ATTRIBUTE_COUNT; ++i) {
        const unsigned attribute = fm24_progression_display_attributes[i] - FM24_PROGRESSION_FIRST_ATTRIBUTE;
        const unsigned raw = input->attributes[attribute];
        display[i] = (int8_t)(raw <= FM27_RAW_ATTRIBUTE_MAX ? raw : FM27_RAW_ATTRIBUTE_MAX);
    }
    const uint64_t preferred_ip = stock_bit != FM24_PROGRESSION_NO_IP
        ? UINT64_C(1) << tables->roles[pos][stock_bit].ip_bit : 0;
    const Fm27Role *ip = fm24_progression_choose_role(tables->positions[FM27_IN_POSSESSION][pos],
                                                    input, display, preferred_ip);
    const Fm27OopTraining *previous_oop = retain ? fm24_progression_oop(previous->oop_training_index) : NULL;
    const uint64_t preferred_oop = input->synced_oop_role_id ? input->synced_oop_role_id
        : previous_oop ? previous_oop->role_id : 0;
    const Fm27Role *oop = fm24_progression_choose_oop(tables, pos, input, display, preferred_oop);
    const Fm27OopTraining *training = fm24_progression_oop(oop->training_role_index);
    const uint64_t role_targets = tables->ip_targets[fm24_progression_role_bit(ip->role_id)] |
        (training ? training->internal_targets : 0);
    const int focus = fm24_progression_choose_focus(input,
        previous ? previous->focus_id : FM24_TRAINING_FOCUS_NONE, retain, role_targets);
    Fm24ProgressionAssignment assignment = {ip->role_id, oop->training_role_index, focus, input->day};
    if (previous && previous->ip_role_id == assignment.ip_role_id &&
        previous->oop_training_index == assignment.oop_training_index && previous->focus_id == assignment.focus_id) {
        assignment.assigned_day = previous->assigned_day;
    }
    return assignment;
}

/* An insertion marks its slot busy until the payload is published. Readers
 * either see one complete assignment or fall through to the deterministic map.
 * The generation invalidates every prior entry without clearing the table. */
typedef struct {
    _Atomic uint64_t key, assignment;
} Fm24ProgressionAiSlot;

typedef struct {
    _Atomic uint64_t state;
    Fm24ProgressionAiSlot slots[FM24_PROGRESSION_AI_CAPACITY];
} Fm24ProgressionAiCache;

#define FM24_PROGRESSION_CACHE_BUSY (UINT64_C(1) << 63)

_Static_assert(sizeof(((Fm24ProgressionAiCache *)0)->slots) <= 1024 * 1024, "active AI cache budget");
_Static_assert(ATOMIC_LLONG_LOCK_FREE == 2 && (sizeof(uint64_t) == sizeof(unsigned long long)),
               "progression cache requires lock-free 64-bit atomics");

static inline void fm24_progression_cache_reset(Fm24ProgressionAiCache *cache, uint32_t career) {
    uint64_t prior = atomic_load_explicit(&cache->state, memory_order_relaxed);
    uint64_t next;
    do {
        /* Reserve the high bit for busy keys. At exhaustion stay disabled. */
        next = prior & FM24_PROGRESSION_CACHE_BUSY ? FM24_PROGRESSION_CACHE_BUSY
            : ((prior >> 32) + 1) << 32;
        next |= career;
    } while (!atomic_compare_exchange_weak_explicit(&cache->state, &prior, next,
                                                     memory_order_acq_rel, memory_order_relaxed));
}

static inline uint64_t fm24_progression_cache_generation(const Fm24ProgressionAiCache *cache,
                                                          uint32_t career) {
    const uint64_t state = atomic_load_explicit(&cache->state, memory_order_acquire);
    return (state >> 32) && !(state & FM24_PROGRESSION_CACHE_BUSY) && (uint32_t)state == career ? state : 0;
}

static inline unsigned fm24_progression_cache_index(uint32_t uid) {
    uid = (uid ^ (uid >> 16)) * UINT32_C(0x7feb352d);
    uid = (uid ^ (uid >> 15)) * UINT32_C(0x846ca68b);
    return (uid ^ (uid >> 16)) & (FM24_PROGRESSION_AI_CAPACITY - 1);
}

static inline uint64_t fm24_progression_pack_assignment(Fm24ProgressionAssignment assignment) {
    const unsigned ip = fm24_progression_role_bit(assignment.ip_role_id);
    const unsigned oop = fm24_progression_oop(assignment.oop_training_index)
        ? (unsigned)(assignment.oop_training_index - FM27_OOP_TRAINING_FIRST_INDEX) : FM24_PROGRESSION_NO_OOP;
    const unsigned focus = (unsigned)assignment.focus_id < FM27_TRAINING_FOCUS_COUNT
        ? (unsigned)(assignment.focus_id + 1) : 0;
    return ((uint64_t)assignment.assigned_day << 32) | (focus << 13) | (oop << 7) | ip;
}

static inline Fm24ProgressionAssignment fm24_progression_unpack_assignment(uint64_t value) {
    const unsigned ip = value & 0x7f;
    const unsigned oop = (value >> 7) & 0x3f;
    return (Fm24ProgressionAssignment){
        .ip_role_id = ip < FM24_PROGRESSION_ROLE_BITS ? UINT64_C(1) << ip : 0,
        .oop_training_index = oop < FM27_OOP_TRAINING_COUNT
            ? fm27_oop_training[oop].training_index : FM24_TRAINING_OOP_UNSET,
        .focus_id = (int)((value >> 13) & 0x3f) - 1,
        .assigned_day = (uint32_t)(value >> 32),
    };
}

static inline bool fm24_progression_cache_get(const Fm24ProgressionAiCache *cache, uint32_t career,
        uint32_t uid, Fm24ProgressionAssignment *assignment) {
    const uint64_t state = fm24_progression_cache_generation(cache, career);
    if (!state || !uid) {
        return false;
    }
    const uint64_t key = (state & UINT64_C(0xffffffff00000000)) | uid;
    const unsigned first = fm24_progression_cache_index(uid);
    for (unsigned probe = 0; probe < FM24_PROGRESSION_AI_PROBES; ++probe) {
        const Fm24ProgressionAiSlot *slot = &cache->slots[(first + probe) & (FM24_PROGRESSION_AI_CAPACITY - 1)];
        const uint64_t current = atomic_load_explicit(&slot->key, memory_order_acquire);
        if ((current & ~FM24_PROGRESSION_CACHE_BUSY) >> 32 != key >> 32) {
            return false;
        }
        if (current == key) {
            const uint64_t value = atomic_load_explicit(&slot->assignment, memory_order_acquire);
            if (atomic_load_explicit(&slot->key, memory_order_acquire) == key &&
                atomic_load_explicit(&cache->state, memory_order_acquire) == state) {
                *assignment = fm24_progression_unpack_assignment(value);
                return true;
            }
            return false;
        }
    }
    return false;
}

static inline bool fm24_progression_cache_put_generation(Fm24ProgressionAiCache *cache, uint64_t state,
        uint32_t uid, Fm24ProgressionAssignment assignment) {
    if (!state || !uid || state & FM24_PROGRESSION_CACHE_BUSY) {
        return false;
    }
    const uint64_t key = (state & UINT64_C(0xffffffff00000000)) | uid;
    const uint64_t busy = key | FM24_PROGRESSION_CACHE_BUSY;
    const unsigned first = fm24_progression_cache_index(uid);
    for (unsigned probe = 0; probe < FM24_PROGRESSION_AI_PROBES; ++probe) {
        Fm24ProgressionAiSlot *slot = &cache->slots[(first + probe) & (FM24_PROGRESSION_AI_CAPACITY - 1)];
        uint64_t current = atomic_load_explicit(&slot->key, memory_order_acquire);
        const uint64_t unmarked = current & ~FM24_PROGRESSION_CACHE_BUSY;
        if (unmarked != key && unmarked >> 32 == key >> 32) {
            continue;
        }
        /* A prior-generation writer could still own this slot. Avoid probing
         * past it because readers stop at the first prior-generation key. */
        if ((current & FM24_PROGRESSION_CACHE_BUSY) ||
            atomic_load_explicit(&cache->state, memory_order_acquire) != state ||
            !atomic_compare_exchange_strong_explicit(&slot->key, &current, busy,
                                                       memory_order_acq_rel, memory_order_relaxed)) {
            return false;
        }
        atomic_store_explicit(&slot->assignment, fm24_progression_pack_assignment(assignment), memory_order_release);
        atomic_store_explicit(&slot->key, key, memory_order_release);
        return atomic_load_explicit(&cache->state, memory_order_acquire) == state;
    }
    return false;
}

static inline bool fm24_progression_cache_put(Fm24ProgressionAiCache *cache, uint32_t career,
        uint32_t uid, Fm24ProgressionAssignment assignment) {
    return fm24_progression_cache_put_generation(cache, fm24_progression_cache_generation(cache, career),
                                                  uid, assignment);
}

#endif
