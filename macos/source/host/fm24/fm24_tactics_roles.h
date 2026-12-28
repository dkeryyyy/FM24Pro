#ifndef FMPRO_FM24_TACTICS_ROLES_H
#define FMPRO_FM24_TACTICS_ROLES_H

#include "fm24_overview_roles.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

enum {
    FM24_ROLE_LEFT_PITCH = 0x70697463,  /* pitc */
    FM24_ROLE_RIGHT_PITCH = 0x666d5032, /* fmP2 */
    FM24_ROLE_POPOVER_SUMMARY_OVERHEAD = 320, /* 12 inset + 16 gap + 268 pitch + 24 summary padding */
    FM24_ROLE_TACTICS = 3,
    FM24_ROLE_STARTERS = 11,
    FM24_ROLE_OPTION_COUNT = sizeof fm27_instruction_options / sizeof *fm27_instruction_options,
    FM24_PI_MARK_PLAYER = 34,
    FM24_PI_MARK_POSITION = 35,
};

#define FM24_PI_MARK_MASK ((UINT64_C(1) << FM24_PI_MARK_PLAYER) | (UINT64_C(1) << FM24_PI_MARK_POSITION))

typedef struct {
    const Fm27RolePosition *position;
    const Fm27PositionRole *rows[FM27_ROLE_MENU_MAX];
    size_t count;
} Fm24TacticsRoleMenu;

/* The list is sortable. Its person must still occupy exactly one live shape
 * slot, even when a match substitution moved that slot to a new roster row. */
static inline int fm24_roster_slot(const int32_t starters[FM24_ROLE_STARTERS],
        const uint32_t positions[FM24_ROLE_STARTERS], int32_t person, uint32_t position) {
    if (person < 0 || !position) return -1;
    int found = -1;
    for (int slot = 0; slot < FM24_ROLE_STARTERS; ++slot) {
        if (starters[slot] != person) continue;
        if (found >= 0 || positions[slot] != position) return -1;
        found = slot;
    }
    return found;
}

/* Group by line, merging the two flanks and including three-CB candidates.
 * A multi-position role appears once, under its first applicable group. */
enum { FM24_COMPARE_GROUPS = 7 };
static inline int fm24_compare_role_group(size_t role_index) {
    static const uint8_t group[FM27_BASE_POSITION_COUNT] = {
        0, 2, 1, 2, 2, 2, 3, 5, 4, 5, 5, 4, 5, 6
    };
    if (role_index >= sizeof fm27_roles / sizeof *fm27_roles) return -1;
    const Fm27RolePhase phase = fm27_roles[role_index].phase;
    int best = FM24_COMPARE_GROUPS;
    for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
        const Fm27RolePosition *slot = &fm27_role_positions[phase][i];
        if (group[slot->base_index] >= best) continue;
        for (size_t j = 0; j < slot->candidate_count; ++j)
            if (slot->candidates[j].role_index == role_index) best = group[slot->base_index];
    }
    return best == FM24_COMPARE_GROUPS ? -1 : best;
}

static inline int32_t fm24_tactics_role_popover_width(uint32_t pitch) {
    return pitch == FM24_ROLE_RIGHT_PITCH ? 780 : 1000;
}

static inline Fm24TacticsRoleMenu fm24_tactics_role_menu(uint32_t pitch, uint32_t exact_position,
                                                       unsigned centre_backs, unsigned dms) {
    Fm24TacticsRoleMenu result = {0};
    if (pitch != FM24_ROLE_LEFT_PITCH && pitch != FM24_ROLE_RIGHT_PITCH) {
        return result;
    }
    const Fm27RolePhase phase = pitch == FM24_ROLE_LEFT_PITCH ? FM27_IN_POSSESSION
                                                            : FM27_OUT_OF_POSSESSION;
    const Fm27RolePosition *position = fm27_role_position(phase, exact_position);
    if (!position) {
        return result;
    }
    result.position = position;
    const Fm27RoleMenu *rows = centre_backs >= 3 && position->three_centre_backs.count
        ? &position->three_centre_backs : &position->two_centre_backs;
    for (size_t i = 0; i < rows->count; ++i) {
        const Fm27PositionRole *candidate = &position->candidates[rows->rows[i]];
        bool excluded = false;
        for (size_t j = 0; j < sizeof fm27_role_menu_exclusions / sizeof *fm27_role_menu_exclusions;
             ++j) {
            const Fm27RoleMenuExclusion *rule = &fm27_role_menu_exclusions[j];
            if (rule->phase == phase && rule->base_index == position->base_index &&
                rule->defensive_midfielders == dms && rule->role_index == candidate->role_index) {
                excluded = true;
                break;
            }
        }
        if (!excluded) {
            result.rows[result.count++] = candidate;
        }
    }
    return result;
}

static inline void fm24_tactics_role_sort(Fm24TacticsRoleMenu *menu,
                                         unsigned scores[FM27_ROLE_MENU_MAX]) {
    for (size_t index = 1; index < menu->count; ++index) {
        const Fm27PositionRole *candidate = menu->rows[index];
        const unsigned score = scores[index];
        size_t row = index;
        while (row && scores[row - 1] < score) {
            menu->rows[row] = menu->rows[row - 1];
            scores[row] = scores[row - 1];
            --row;
        }
        menu->rows[row] = candidate;
        scores[row] = score;
    }
}

static inline const Fm27PositionRole *fm24_tactics_role_find(const Fm24TacticsRoleMenu *menu,
                                                            uint64_t id, uint64_t mask) {
    for (size_t i = 0; i < menu->count; ++i) {
        const Fm27Role *role = &fm27_roles[menu->rows[i]->role_index];
        if (role->role_id == id && role->role_mask == mask) {
            return menu->rows[i];
        }
    }
    return NULL;
}

static inline uint64_t fm24_tactics_instruction_group(unsigned option) {
    uint64_t group = UINT64_C(1) << option;
    const int index = fm27_instruction_options[option].group_id;
    if (index >= 0) {
        const Fm27InstructionGroup *data = &fm27_instruction_groups[index];
        for (size_t i = 0; i < data->option_count; ++i) {
            group |= UINT64_C(1) << data->option_ids[i];
        }
    }
    return group;
}

static inline uint64_t fm24_tactics_instruction_choices(const Fm27RoleInstructions *rules) {
    uint64_t choices = rules->available & ~(rules->hardcoded | rules->opposed_to_default);
    for (unsigned option = 1; option < FM24_ROLE_OPTION_COUNT; ++option) {
        if (rules->hardcoded & (UINT64_C(1) << option)) {
            choices &= ~fm24_tactics_instruction_group(option);
        }
    }
    return choices;
}

static inline bool fm24_tactics_instructions_valid(const Fm27RoleInstructions *rules,
                                                  uint64_t selected) {
    if (selected & ~fm24_tactics_instruction_choices(rules)) {
        return false;
    }
    while (selected) {
        const unsigned option = (unsigned)__builtin_ctzll(selected);
        const uint64_t group = selected & fm24_tactics_instruction_group(option);
        if (group & (group - 1)) {
            return false;
        }
        selected &= ~group;
    }
    return true;
}

static inline bool fm24_tactics_instruction_toggle(const Fm27RoleInstructions *rules,
                                                   unsigned option, uint64_t *selected) {
    if (!option || option >= FM24_ROLE_OPTION_COUNT) {
        return false;
    }
    const uint64_t bit = UINT64_C(1) << option;
    if (!(fm24_tactics_instruction_choices(rules) & bit) ||
        !fm24_tactics_instructions_valid(rules, *selected)) {
        return false;
    }
    const uint64_t next = (*selected & bit) ? 0 : bit;
    *selected = (*selected & ~fm24_tactics_instruction_group(option)) | next;
    return true;
}

typedef enum {
    FM24_PI_UNAVAILABLE,
    FM24_PI_UNSELECTED,
    FM24_PI_SELECTED,
    FM24_PI_HARDCODED,
    FM24_PI_CONFLICT,
} Fm24PiState;

typedef struct {
    const Fm27PositionRole *role;
    uint64_t instructions;
    uint32_t marking_target;
} Fm24PiSelection;

typedef struct {
    Fm24TacticsRoleMenu menu;
    Fm27RolePhase phase;
    Fm24PiSelection original;
    Fm24PiSelection current;
    /* Local to this dialog. Never feed an unconfirmed edit to another role. */
    Fm24PiSelection remembered[FM27_ROLE_MENU_MAX];
} Fm24PiDraft;

enum {
    FM24_PI_COMPACT_WIDTH = 520,
    FM24_PI_WIDE_WIDTH = 840,
};

typedef struct {
    int width;
    bool keeper;
} Fm24PiLayout;

static inline Fm24PiLayout fm24_pi_layout(const Fm24PiDraft *draft) {
    const bool keeper = draft->menu.position && draft->menu.position->base_index == 0; /* GK */
    const bool wide = draft->phase == FM27_IN_POSSESSION && !keeper;
    return (Fm24PiLayout){.width = wide ? FM24_PI_WIDE_WIDTH : FM24_PI_COMPACT_WIDTH, .keeper = keeper};
}

static inline uint64_t fm24_pi_phase_options(Fm27RolePhase phase) {
    const uint64_t oop = (UINT64_C(1) << 36) - (UINT64_C(1) << 29);
    const uint64_t catalog = (UINT64_C(1) << FM24_ROLE_OPTION_COUNT) - 2;
    if (phase == FM27_IN_POSSESSION) {
        return catalog & ~oop;
    }
    return phase == FM27_OUT_OF_POSSESSION ? oop : 0;
}

static inline Fm24PiState fm24_pi_state(const Fm24PiDraft *draft, unsigned option) {
    if (!draft->current.role || !option || option >= FM24_ROLE_OPTION_COUNT) {
        return FM24_PI_UNAVAILABLE;
    }
    const Fm27RoleInstructions *rules = &draft->current.role->instructions;
    const uint64_t bit = UINT64_C(1) << option;
    if (!(fm24_pi_phase_options(draft->phase) & bit)) {
        return FM24_PI_UNAVAILABLE;
    }
    if (rules->hardcoded & bit) {
        return FM24_PI_HARDCODED;
    }
    if (draft->current.instructions & bit) {
        return FM24_PI_SELECTED;
    }
    const uint64_t group = fm24_tactics_instruction_group(option);
    if ((rules->opposed_to_default & bit) ||
        ((rules->available & bit) && ((rules->hardcoded | draft->current.instructions) & group))) {
        return FM24_PI_CONFLICT;
    }
    return rules->available & bit ? FM24_PI_UNSELECTED : FM24_PI_UNAVAILABLE;
}

static inline bool fm24_pi_can_edit(const Fm24PiDraft *draft, unsigned option) {
    if (!draft->current.role || !option || option >= FM24_ROLE_OPTION_COUNT) {
        return false;
    }
    const Fm27RoleInstructions *rules = &draft->current.role->instructions;
    return ((fm24_pi_phase_options(draft->phase) &
             fm24_tactics_instruction_choices(rules)) >> option) & 1;
}

static inline Fm24PiState fm24_pi_display_state(const Fm24PiDraft *draft, unsigned option) {
    const Fm24PiState state = fm24_pi_state(draft, option);
    if (state == FM24_PI_CONFLICT && !fm24_pi_can_edit(draft, option)) {
        return FM24_PI_UNAVAILABLE;
    }
    return state;
}

static inline bool fm24_pi_toggle(Fm24PiDraft *draft, unsigned option) {
    if (!fm24_pi_can_edit(draft, option) ||
        !fm24_tactics_instruction_toggle(&draft->current.role->instructions, option,
                                       &draft->current.instructions)) {
        return false;
    }
    if (option == FM24_PI_MARK_PLAYER || option == FM24_PI_MARK_POSITION) {
        draft->current.marking_target = 0;
    }
    return true;
}

static inline bool fm24_pi_mark_target_valid(uint64_t instructions, uint32_t target) {
    const uint64_t mark = instructions & FM24_PI_MARK_MASK;
    if (!target) {
        return true;  // Existing FMPRROL1 records stored bits without a target.
    }
    if (mark == (UINT64_C(1) << FM24_PI_MARK_PLAYER)) {
        return target <= 128;  // Native signed roster index + 1.
    }
    return mark == (UINT64_C(1) << FM24_PI_MARK_POSITION) &&
        fm27_role_position(FM27_OUT_OF_POSSESSION, target) != NULL;
}

static inline bool fm24_pi_set_mark_target(Fm24PiDraft *draft, unsigned option, uint32_t target) {
    if ((option != FM24_PI_MARK_PLAYER && option != FM24_PI_MARK_POSITION) ||
        !fm24_pi_can_edit(draft, option)) {
        return false;
    }
    const uint64_t bit = UINT64_C(1) << option;
    if (!fm24_pi_mark_target_valid(bit, target)) {
        return false;
    }
    if (target || (draft->current.instructions & bit)) {
        draft->current.instructions = (draft->current.instructions & ~FM24_PI_MARK_MASK) |
            (target ? bit : 0);
        draft->current.marking_target = target;
    }
    return true;
}

static inline bool fm24_pi_choose_role(Fm24PiDraft *draft, size_t row) {
    if (row >= draft->menu.count || draft->menu.count > FM27_ROLE_MENU_MAX) {
        return false;
    }
    const Fm27PositionRole *role = draft->menu.rows[row];
    const Fm27RoleInstructions *rules = &role->instructions;
    if (draft->current.role != role) {
        for (size_t i = 0; i < draft->menu.count; ++i)
            if (draft->menu.rows[i] == draft->current.role) draft->remembered[i] = draft->current;
        draft->current = draft->remembered[row].role == role ? draft->remembered[row] :
            (Fm24PiSelection){.role = role};
    }
    draft->current.instructions &= fm24_tactics_instruction_choices(rules) &
        fm24_pi_phase_options(draft->phase);
    if (!(draft->current.instructions & FM24_PI_MARK_MASK)) {
        draft->current.marking_target = 0;
    }
    return true;
}

static inline bool fm24_pi_changed(const Fm24PiDraft *draft) {
    return draft->current.role != draft->original.role ||
        draft->current.instructions != draft->original.instructions ||
        draft->current.marking_target != draft->original.marking_target;
}

/* Little-endian FMPRROL1 records. Slots are one-based, tactic indices are
 * zero-based, and UID 0 identifies a position default. Instructions contain
 * user-selected catalogue bits. Locked bits are part of the role definition.
 * The former reserved word stores the optional native marking target. */
typedef struct {
    uint32_t career, team, tactic, phase, slot, uid, position, marking_target;
    uint64_t role_id, role_mask, instructions;
} Fm24TacticsRoleRecord;

/* Inactive choices live only in the editor. FMPRROL1 and the engine
 * still see a single active row per position or player. */
typedef struct {
    Fm24TacticsRoleRecord row;
    bool inherited;
} Fm24PiMemory;

typedef struct {
    Fm24TacticsRoleRecord *rows;
    size_t count;
    Fm24PiMemory *history;
    size_t history_count;
} Fm24TacticsRoleStore;

_Static_assert(sizeof(Fm24TacticsRoleRecord) == 56, "FMPRROL1 record size");
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "FMPRROL1 byte order");

static inline bool fm24_tactics_role_same_key(const Fm24TacticsRoleRecord *a,
                                              const Fm24TacticsRoleRecord *b) {
    return a->career == b->career && a->team == b->team && a->tactic == b->tactic &&
        a->phase == b->phase && a->slot == b->slot && a->uid == b->uid && a->position == b->position;
}

static inline const Fm24TacticsRoleRecord *fm24_tactics_role_lookup(const Fm24TacticsRoleStore *store,
                                                                  Fm24TacticsRoleRecord key) {
    for (size_t i = 0; i < store->count; ++i) {
        if (fm24_tactics_role_same_key(&store->rows[i], &key)) {
            return &store->rows[i];
        }
    }
    return NULL;
}

static inline Fm24PiSelection fm24_tactics_selection_override(
        const Fm24TacticsRoleStore *store, const Fm24TacticsRoleMenu *menu, Fm24TacticsRoleRecord key) {
    if (!menu->count) {
        return (Fm24PiSelection){0};
    }
    for (;;) {
        const Fm24TacticsRoleRecord *record = fm24_tactics_role_lookup(store, key);
        const Fm27PositionRole *candidate = record
            ? fm24_tactics_role_find(menu, record->role_id, record->role_mask) : NULL;
        if (candidate && fm24_tactics_instructions_valid(&candidate->instructions,
                                                         record->instructions)) {
            return (Fm24PiSelection){candidate, record->instructions, record->marking_target};
        }
        if (!key.uid) {
            return (Fm24PiSelection){0};
        }
        key.uid = 0;
    }
}

static inline const Fm27PositionRole *fm24_tactics_role_override(
        const Fm24TacticsRoleStore *store, const Fm24TacticsRoleMenu *menu,
        Fm24TacticsRoleRecord key, uint64_t *instructions) {
    const Fm24PiSelection selection = fm24_tactics_selection_override(store, menu, key);
    *instructions = selection.instructions;
    return selection.role;
}

/* Use the card's catalogue order before the popup is sorted. Keep implicit
 * choices out of the save so a move or a formation change resolves afresh. */
static inline Fm24PiSelection fm24_tactics_selection_default(
        const Fm24TacticsRoleMenu *menu, Fm24PiSelection selection) {
    if (!selection.role && menu->count)
        return (Fm24PiSelection){.role = menu->rows[0]};
    return selection;
}

static inline const Fm27PositionRole *fm24_tactics_role_effective(
        const Fm24TacticsRoleStore *store, const Fm24TacticsRoleMenu *menu,
        Fm24TacticsRoleRecord key, uint64_t *instructions) {
    Fm24PiSelection selection = fm24_tactics_selection_default(
        menu, fm24_tactics_selection_override(store, menu, key));
    *instructions = selection.instructions;
    return selection.role;
}

/* FM24's compact comparison uses hiaR as an inclusion filter, even for
 * attributes that will subsequently be styled as preferred (hiaP). */
typedef struct {
    uint8_t visible[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    size_t count;
    uint64_t required;
} Fm24TacticsCompareAttributes;
_Static_assert(FM24_OVERVIEW_ATTRIBUTE_COUNT <= 64, "Comparison attribute mask");

static inline Fm24TacticsCompareAttributes fm24_tactics_compare_attributes(const Fm27Role *role) {
    Fm24TacticsCompareAttributes result = {0};
    if (!role || role->hiPc_count > sizeof role->hiPc || role->hiPa_count > sizeof role->hiPa) {
        return result;
    }
    const uint8_t *groups[] = {role->hiPc, role->hiPa};
    const size_t counts[] = {role->hiPc_count, role->hiPa_count};
    uint64_t seen = 0;
    for (size_t group = 0; group < 2; ++group) {
        for (size_t i = 0; i < counts[group]; ++i) {
            const uint8_t index = groups[group][i];
            if (index >= FM24_OVERVIEW_ATTRIBUTE_COUNT || (seen & (UINT64_C(1) << index))) {
                return (Fm24TacticsCompareAttributes){0};
            }
            result.visible[result.count++] = index;
            seen |= UINT64_C(1) << index;
        }
        if (!group) result.required = seen;
    }
    return result;
}

static inline void fm24_tactics_pitch_offset(const Fm27PositionRole *role, float pitch_length,
                                             float center[3]) {
    // FM27 scales the role's depth units by one-sixth of the pitch length,
    // then divides by 15. FM24's pitch projection handles the screen axis.
    center[1] += role->pitch_offset_y * pitch_length /
        (FM27_PITCH_DEPTH_BANDS * FM27_PITCH_OFFSET_UNITS_PER_BAND);
}

static inline float fm24_tactics_oop_suitability(const Fm27Role *role,
        const int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT],
        const int8_t positions[FM_POSITION_COUNT], uint32_t position,
        unsigned familiarity, unsigned current_ability) {
    if (!current_ability) {
        return 0.0f;
    }
    // FM24 quantizes a ratio to current ability into the ring's display range.
    const unsigned score = fm27_role_suitability(role, attributes, position, positions, familiarity);
    const unsigned reference = fm27_role_reference(attributes, positions, FM27_OUT_OF_POSSESSION);
    const unsigned ability = fm27_role_ability(role, score, familiarity, reference, current_ability);
    return (float)ability / (float)current_ability;
}

static inline bool fm24_tactics_role_record_valid(const Fm24TacticsRoleRecord *row) {
    if (row->tactic >= FM24_ROLE_TACTICS || row->phase >= FM27_PHASE_COUNT || !row->slot ||
        row->slot > FM24_ROLE_STARTERS ||
        !fm24_pi_mark_target_valid(row->instructions, row->marking_target)) {
        return false;
    }
    const Fm27RolePosition *position = fm27_role_position((Fm27RolePhase)row->phase, row->position);
    if (position) {
        for (size_t i = 0; i < position->candidate_count; ++i) {
            const Fm27PositionRole *candidate = &position->candidates[i];
            const Fm27Role *role = &fm27_roles[candidate->role_index];
            if (role->role_id == row->role_id && role->role_mask == row->role_mask) {
                return fm24_tactics_instructions_valid(&candidate->instructions, row->instructions);
            }
        }
    }
    return false;
}

static inline void fm24_tactics_role_dispose(Fm24TacticsRoleStore *store) {
    free(store->rows);
    free(store->history);
    *store = (Fm24TacticsRoleStore){0};
}

static inline bool fm24_tactics_role_copy(Fm24TacticsRoleStore *dest, const Fm24TacticsRoleStore *src) {
    Fm24TacticsRoleStore next = {0};
    if (src->count) {
        if (!src->rows || src->count > SIZE_MAX / sizeof *src->rows) return false;
        size_t bytes = src->count * sizeof *src->rows;
        if (!(next.rows = malloc(bytes))) return false;
        memcpy(next.rows, src->rows, bytes);
        next.count = src->count;
    }
    if (src->history_count) {
        if (!src->history || src->history_count > SIZE_MAX / sizeof *src->history ||
            !(next.history = malloc(src->history_count * sizeof *src->history))) {
            free(next.rows);
            return false;
        }
        memcpy(next.history, src->history, src->history_count * sizeof *src->history);
        next.history_count = src->history_count;
    }
    fm24_tactics_role_dispose(dest);
    *dest = next;
    return true;
}

static inline bool fm24_tactics_role_put(Fm24TacticsRoleStore *store, Fm24TacticsRoleRecord row) {
    if (!fm24_tactics_role_record_valid(&row)) {
        return false;
    }
    for (size_t i = 0; i < store->count; ++i) {
        if (fm24_tactics_role_same_key(&store->rows[i], &row)) {
            store->rows[i] = row;
            return true;
        }
    }
    Fm24TacticsRoleRecord *next = realloc(store->rows, (store->count + 1) * sizeof *next);
    if (!next) {
        return false;
    }
    store->rows = next;
    store->rows[store->count++] = row;
    return true;
}

static inline bool fm24_tactics_role_remove(Fm24TacticsRoleStore *store, Fm24TacticsRoleRecord key) {
    const Fm24TacticsRoleRecord *row = fm24_tactics_role_lookup(store, key);
    if (!row) {
        return false;
    }
    const size_t index = (size_t)(row - store->rows);
    memmove(store->rows + index, store->rows + index + 1,
            (store->count - index - 1) * sizeof *store->rows);
    --store->count;
    return true;
}

static inline bool fm24_tactics_role_path(const char *save, char path[PATH_MAX]) {
    const int length = snprintf(path, PATH_MAX, "%s.fmpro-roles", save);
    return save[0] && length > 0 && length < PATH_MAX;
}

static inline bool fm24_tactics_roles_load(const char *save, Fm24TacticsRoleStore *store) {
    char path[PATH_MAX];
    if (!fm24_tactics_role_path(save, path)) {
        return false;
    }
    FILE *input = fopen(path, "rb");
    if (!input) {
        if (errno != ENOENT) {
            return false;
        }
        fm24_tactics_role_dispose(store);
        return true;
    }
    Fm24TacticsRoleStore next = {0};
    char magic[8];
    bool valid = fread(magic, 1, sizeof magic, input) == sizeof magic &&
        memcmp(magic, "FMPRROL1", sizeof magic) == 0;
    while (valid) {
        Fm24TacticsRoleRecord row;
        const size_t bytes = fread(&row, 1, sizeof row, input);
        if (bytes == 0 && feof(input)) {
            break;
        }
        valid = bytes == sizeof row && !fm24_tactics_role_lookup(&next, row) &&
            fm24_tactics_role_put(&next, row);
    }
    if (fclose(input) != 0 || !valid) {
        fm24_tactics_role_dispose(&next);
        return false;
    }
    fm24_tactics_role_dispose(store);
    *store = next;
    return true;
}

static inline bool fm24_tactics_roles_save(const char *save, const Fm24TacticsRoleStore *store) {
    char path[PATH_MAX], pending[PATH_MAX];
    if (!fm24_tactics_role_path(save, path)) {
        return false;
    }
    const int length = snprintf(pending, sizeof pending, "%s.XXXXXX", path);
    if (length < 0 || (size_t)length >= sizeof pending) {
        return false;
    }
    const int fd = mkstemp(pending);
    if (fd < 0) {
        return false;
    }
    FILE *output = fdopen(fd, "wb");
    bool success = false;
    if (output) {
        success = fwrite("FMPRROL1", 8, 1, output) == 1;
        if (store->count) {
            success = success &&
                fwrite(store->rows, sizeof *store->rows, store->count, output) == store->count;
        }
        success = success && fflush(output) == 0 && fsync(fd) == 0;
        success = fclose(output) == 0 && success;
    } else {
        close(fd);
    }
    if (success && rename(pending, path) == 0) {
        return true;
    }
    unlink(pending);
    return false;
}

#endif
