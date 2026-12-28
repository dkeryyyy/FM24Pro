/* FM24 24.4.2 arm64 native bindings. Included by fm24_phase_drag.c after its
 * native helpers and the player overview widget helpers. */
#include "fm24_tactics_roles.h"

enum {
    TACTICS_ROLE_PANEL_VTABLE = 0x4ff9dc8,
    TACTICS_ROLE_PANEL_PROPERTIES_VTABLE = 0x4ffa008,
    TACTICS_ROLE_BUTTON_VTABLE = 0x50a1440,
    TACTICS_ROLE_FULL_BUTTON_VTABLE = 0x50a0960,
    TACTICS_ROLE_MODE_VTABLE = 0x50a0c30,
    TACTICS_ROLE_TABLE_VTABLE = 0x518d750,
    TACTICS_COMPARE_VTABLE = 0x4fdb1c8, /* PLAYER_ATTRIBUTES_COMPARISON_PANEL */
    TACTICS_COMPARE_REFRESH = 0x76aa2c,
    TACTICS_COMPARE_ID = FOURCC('c','o','m','P'),
    TACTICS_COMPARE_TABLES = 0x1b0,
    TACTICS_COMPARE_DIRTY = 0x440,
    TACTICS_COMPARE_COMPACT = 0x4a8,
    TACTICS_ROLE_ANIMATION_VTABLE = 0x5172ed8,
    ROLE_SKIN = FOURCC('f','m','R','v'),
    ROLE_BUTTON = FOURCC('r','o','d','u'),
    ROLE_SOURCE = FOURCC('e','v','t','g'),
    ROLE_TABLE = FOURCC('r','l','t','b'),
    ROLE_SUMMARY_BOX = FOURCC('f','m','P','B'),
    ROLE_SUMMARY = FOURCC('f','m','P','S'),
    ROLE_WIDTH = FOURCC('w','i','d','t'),
    ROLE_CHOOSE = FOURCC('f','m','R','S'),
    ROLE_RESET = FOURCC('f','m','P','D'),
    ROLE_MODE = FOURCC('p','o','T','O'),
    ROLE_MODE_WIDGET = FOURCC('p','I','T','G'),
    ROLE_INSTRUCTIONS = FOURCC('s','h','P','I'),
    ROLE_TEXT = FOURCC('t','e','x','t'),
    ROLE_FILE = FOURCC('f','i','l','e'),
    ROLE_ROW_BUTTON = FOURCC('f','m','R','B'),
    ROLE_ROW_HIGHLIGHT = FOURCC('f','m','R','H'),
    ROLE_ROW_STARS = FOURCC('f','m','S','R'),
    ROLE_ROW_TEXT = FOURCC('f','m','R','T'),
    ROLE_DESCRIPTION_BOX = FOURCC('c','l','B','X'),
    ROLE_ANIMATION_TITLE = FOURCC('f','m','R','N'),
    ROLE_ANIMATION = FOURCC('r','P','A','N'),
    ROLE_ANIMATION_FILE = FOURCC('a','n','m','F'),
    ROLE_ANIMATION_MODE = FOURCC('A','P','r','m'),
    ROLE_ANIMATION_AUTOPLAY = FOURCC('A','P','l','y'),
    ROLE_ANIMATION_PLAY = FOURCC('E','p','l','y'),
    ROLE_ANIMATION_STOP = FOURCC('E','s','t','p'),
};

static const uint32_t role_trait_boxes[] = {FOURCC('f','R','B','0'), FOURCC('f','R','B','1')};
static const uint32_t role_trait_icons[] = {FOURCC('f','R','I','0'), FOURCC('f','R','I','1')};
static const uint32_t role_trait_labels[] = {FOURCC('f','R','T','0'), FOURCC('f','R','T','1')};

typedef struct {
    void *owner;
    const void *team;
    uint32_t career;
    uint32_t team_id;
    unsigned tactic;
    unsigned centre_backs;
    unsigned dms;
    uint32_t positions[FM24_ROLE_STARTERS];
} TacticsRolePitch;

typedef struct {
    void *owner;
    void *card;
    const void *team;
    uint32_t pitch;
    Fm24TacticsRoleRecord key;
    uint32_t player;
    Fm24TacticsRoleMenu menu;
} TacticsRoleSource;

typedef struct {
    void *table;
    void *phase;
    void *description;
    void *description_box;
    void *animation_title;
    void *animation;
    void *mode;
    void *tabs[2];
    void *summary;
    void *instructions;
    void *reset;
    void *native_duties;
    void *familiarity_label;
    void *familiarity_icon;
    void *native_instructions;
    void *native_summary_box;
    void *summary_box;
} TacticsRoleWidgets;

typedef struct {
    Fm24TacticsRoleMenu menu;
    const Fm27PositionRole *selection;
    Fm27StarRange stars[FM27_ROLE_MENU_MAX];
    uint64_t instructions;
    uint32_t pitch;
    bool stars_ready;
    bool personal;
    bool has_player;
    bool has_override;
    bool editable;
    bool failed_save;
} TacticsRoleView;

typedef struct TacticsRoleBinding {
    void *panel;
    void *button;
    TacticsRoleSource source;
    TacticsRoleWidgets widgets;
    TacticsRoleView view;
    void *row_cells[FM27_ROLE_MENU_MAX];
    void *row_buttons[FM27_ROLE_MENU_MAX];
    void *row_highlights[FM27_ROLE_MENU_MAX];
    void *row_stars[FM27_ROLE_MENU_MAX];
    void *row_text[FM27_ROLE_MENU_MAX];
    size_t visible_rows;
    int selected_row;
    bool widgets_ready;
    bool rendered;
    bool building;
    bool native_ready;
    bool personal;
    bool rendering;
    bool failed_save;
    struct TacticsRoleBinding *next;
} TacticsRoleBinding;

typedef bool (*RoleValueBool)(const Value *);
typedef const char *(*RoleStringChars)(const void *);
typedef void (*RoleLayout)(void *, bool, bool, bool);
typedef void (*RolePitchLayout)(void *, bool);
typedef void (*RolePitchCardGeometry)(void *, const uint32_t *, size_t, float *, float *);
typedef void *(*RoleTableCell)(void *, int32_t, int32_t, const void *, const Fm24CompareRecord *);
typedef void *(*RoleTableCellAt)(void *, size_t, int32_t);
typedef Value *(*RoleValueColor)(Value *, const void *);
typedef void (*RoleFamiliarityColor)(int32_t, Value *, uint8_t *, bool);
typedef int32_t (*RoleSlotFamiliarity)(const void *, int32_t, uint32_t);
typedef bool (*RoleAnimationHasAsset)(const void *);

static TacticsRoleBinding *tactics_role_bindings;
static Fm24TacticsRoleStore tactics_roles;
static Fm24PhaseSave tactics_roles_save;
static const void *tactics_roles_game;
static const void *tactics_roles_database;
static uint32_t tactics_roles_generation;
static uint64_t tactics_roles_save_revision;
static uint64_t tactics_roles_layout_save_revision;
static uint64_t tactics_match_layout_revision;
static void *tactics_roles_pitches[2];
static const void *tactics_roles_pitch_owners[2];
static unsigned tactics_roles_primary_index;
static bool tactics_role_hooks_ready;
static bool tactics_role_refreshing_cards;
static bool tactics_roles_can_write;
static bool tactics_roles_pending;
static bool tactics_role_debug;

#define TACTICS_ROLE_TRACE(...) do { \
    if (tactics_role_debug) { \
        fprintf(stderr, "[FMPro tactics roles] " __VA_ARGS__); \
    } \
} while (0)

static bool tactics_roles_current(void) {
    return right_editable && right_game && native_game() == right_game &&
        native_game_generation(right_game) == right_generation;
}

static bool tactics_roles_same_career(void) {
    return tactics_roles_game == right_game && tactics_roles_database == right_database &&
        tactics_roles_generation == right_generation;
}

static void tactics_roles_sync_save(const Fm24PhaseSave *current) {
    if (inmatch_active) return;
    const bool new_career = !tactics_roles_same_career() ||
        (current && tactics_roles_save.path[0] && tactics_roles_save.career != current->career);
    if (new_career) {
        tactics_roles_game = right_game;
        tactics_roles_database = right_database;
        tactics_roles_generation = right_generation;
        tactics_roles_pending = false;
        fm24_tactics_role_dispose(&tactics_roles);
        tactics_roles_save = current ? *current : (Fm24PhaseSave){0};
        tactics_roles_can_write = !current || fm24_tactics_roles_load(current->path, &tactics_roles);
        ++right_role_revision;
    } else if (current && strcmp(current->path, tactics_roles_save.path) != 0) {
        Fm24TacticsRoleStore destination = {0};
        if (!fm24_tactics_roles_load(current->path, &destination)) {
            return;
        }
        bool merged = true;
        for (size_t i = 0; i < tactics_roles.count && merged; ++i) {
            const Fm24TacticsRoleRecord *row = &tactics_roles.rows[i];
            if (row->career == current->career) {
                merged = fm24_tactics_role_put(&destination, *row);
            }
        }
        if (merged && (!tactics_roles.count || fm24_tactics_roles_save(current->path, &destination))) {
            destination.history = tactics_roles.history;
            destination.history_count = tactics_roles.history_count;
            tactics_roles.history = NULL;
            fm24_tactics_role_dispose(&tactics_roles);
            tactics_roles = destination;
            tactics_roles_save = *current;
            tactics_roles_can_write = true;
            tactics_roles_pending = false;
            ++right_role_revision;
        } else {
            fm24_tactics_role_dispose(&destination);
        }
    } else if (current && tactics_roles_pending && tactics_roles_can_write &&
               fm24_tactics_roles_save(current->path, &tactics_roles)) {
        tactics_roles_pending = false;
    }
}

static void tactics_roles_update_save(void) {
    if (!inmatch_active && tactics_role_hooks_ready && tactics_roles_current()) {
        const uint64_t revision = atomic_load_explicit(&local_save_revision, memory_order_relaxed);
        if (tactics_roles_same_career() && tactics_roles_save_revision == revision) {
            return;
        }
        Fm24PhaseSave current = {0};
        const bool on_disk = active_save(&current);
        tactics_roles_sync_save(on_disk ? &current : NULL);
        tactics_roles_save_revision = revision;
    }
}

static bool tactics_role_owner_state(void *owner, uint32_t id, unsigned tactic,
                                     TacticsRolePitch *state) {
    if (!owner || tactic >= FM24_ROLE_TACTICS ||
        (id == NATIVE_RIGHT_PITCH && owner != right_tactic)) {
        return false;
    }
    const unsigned char *formation = native_formation(owner);
    const void *team;
    memcpy(&team, (const unsigned char *)owner + 0x4a88, sizeof team);
    if (!formation || !team) {
        return false;
    }
    *state = (TacticsRolePitch){.owner = owner, .team = team, .tactic = tactic};
    const unsigned char *game = native_game();
    if (game) {
        memcpy(&state->career, game + 0x90, sizeof state->career);
    }
    memcpy(&state->team_id, (const unsigned char *)team + 8, sizeof state->team_id);
    for (size_t i = 0; i < FM24_ROLE_STARTERS; ++i) {
        memcpy(&state->positions[i], formation + 0x38 + 0x48 * i, sizeof state->positions[i]);
        const uint32_t base = state->positions[i] & 0xfffff;
        state->centre_backs += base == 0x10;
        state->dms += base == 0x80;
    }
    return true;
}

static bool tactics_role_pitch_state(void *pitch, uint32_t id, unsigned tactic,
                                     TacticsRolePitch *state) {
    return tactics_role_owner_state(pitch_tactic(pitch), id, tactic, state);
}

static void tactics_role_slot_source(TacticsRoleSource *source, uint32_t id,
                                     const TacticsRolePitch *state, int32_t slot) {
    const uint32_t position = state->positions[slot];
    source->owner = state->owner;
    source->team = state->team;
    source->key = (Fm24TacticsRoleRecord){
        .career = state->career, .team = state->team_id, .tactic = state->tactic,
        .phase = id == NATIVE_RIGHT_PITCH, .slot = (uint32_t)slot + 1, .position = position,
    };
    source->player = native_player_uid(state->owner, slot);
    source->menu = fm24_tactics_role_menu(id, position, state->centre_backs, state->dms);
}

static void tactics_role_card_source(void *card, uint32_t id, const TacticsRolePitch *state,
                                     TacticsRoleSource *source) {
    *source = (TacticsRoleSource){.pitch = id, .card = card};
    void *owner;
    memcpy(&owner, (const unsigned char *)card + 0x1b0, sizeof owner);
    const int32_t slot = card_slot(card);
    if (owner == state->owner && native_slot(slot)) {
        tactics_role_slot_source(source, id, state, slot);
    }
}

static bool roster_role_origin(void *button, TacticsRoleSource *source);
static void roster_sync_pitch(void *pitch);
static void comparison_prepare(void *panel);

static bool tactics_role_origin(void *button, TacticsRoleSource *source) {
    if (overview_class(button, TACTICS_ROLE_FULL_BUTTON_VTABLE))
        return roster_role_origin(button, source);
    if (!overview_class(button, TACTICS_ROLE_BUTTON_VTABLE) || widget_id(button) != ROLE_BUTTON) {
        TACTICS_ROLE_TRACE("origin fallback=%s button=%p\n",
            button ? "other_button" : "no_button", button);
        return false;
    }
    void *card = NULL, *pitch = NULL;
    uint32_t id = 0;
    for (void *node = widget_parent(button); node; node = widget_parent(node)) {
        if (!card && overview_class(node, LEFT_CARD_VTABLE)) {
            card = node;
        }
        if (card && native_tactics_pitch(node)) {
            id = widget_id(node);
            pitch = node;
            break;
        }
    }
    void *overview = pitch ? overview_for(pitch) : NULL;
    if (!overview || (id != LEFT_PITCH && id != NATIVE_RIGHT_PITCH) ||
        ((pitch != tactics_roles_pitches[0] && pitch != tactics_roles_pitches[1]) &&
         !find_descendant(overview, ROLE_SKIN))) {
        TACTICS_ROLE_TRACE("origin fallback=outside_phase_pitch button=%p card=%p pitch=%p id=%08x overview=%p\n",
                           button, card, pitch, id, overview);
        return false;
    }

    *source = (TacticsRoleSource){.pitch = id, .card = card};
    void *left = id == LEFT_PITCH ? pitch : live_left_pitch(overview);
    const unsigned char *primary = left ? pitch_tactic(left) : NULL;
    TacticsRolePitch state;
    if (primary && tactics_role_pitch_state(pitch, id, primary[0x1380], &state)) {
        tactics_role_card_source(card, id, &state, source);
    }
    if (!source->menu.count) {
        TACTICS_ROLE_TRACE("origin fallback=no_role_menu button=%p pitch=%08x slot=%u position=%08x\n",
                           button, id, source->key.slot, source->key.position);
        return false;
    }
    return true;
}

static bool tactics_role_editable(const TacticsRoleSource *source) {
    return source->team && source->team == right_team && source->menu.count &&
        tactics_roles_can_write && tactics_roles_same_career() && tactics_roles_current();
}

static const Fm27PositionRole *tactics_role_saved(const TacticsRoleSource *source, uint32_t uid,
                                                  uint64_t *instructions) {
    if (!right_editable && right_tactic && source->owner == right_tactic &&
        source->pitch == NATIVE_RIGHT_PITCH) {
        *instructions = 0;
        const unsigned slot = source->key.slot - 1u;
        return source->menu.count && slot < FM24_AI_STARTERS ? ai_right_roles[slot] : NULL;
    }
    Fm24TacticsRoleRecord key = source->key;
    key.uid = uid;
    return fm24_tactics_role_effective(&tactics_roles, &source->menu, key, instructions);
}

static void *tactics_card_pitch(void *card) {
    void *pitch = widget_parent(card);
    while (pitch && !native_tactics_pitch(pitch)) {
        pitch = widget_parent(pitch);
    }
    return pitch;
}

static const Fm27Role *tactics_compare_target(void *overview, void *card) {
    if (!tactics_role_hooks_ready || !overview_class(card, LEFT_CARD_VTABLE) ||
        !native_slot(card_slot(card)) || !tactics_roles_current() || !tactics_roles_same_career()) {
        return NULL;
    }
    void *pitch = tactics_card_pitch(card);
    if (!pitch || overview_for(pitch) != overview ||
        (pitch != tactics_roles_pitches[0] && pitch != tactics_roles_pitches[1])) {
        return NULL;
    }
    const bool right = pitch == tactics_roles_pitches[1];
    const uint32_t id = right ? NATIVE_RIGHT_PITCH : LEFT_PITCH;
    const unsigned char *owner = pitch_tactic(pitch);
    TacticsRolePitch state;
    if (!owner || !tactics_role_pitch_state(pitch, id,
                                            right ? tactics_roles_primary_index : owner[0x1380], &state) ||
        state.team != right_team || !person_index(native_starter(state.owner, card_slot(card)))) {
        return NULL;
    }
    // Use the same exact position, formation exclusions and incumbent UID as rodu.
    TacticsRoleSource source;
    tactics_role_card_source(card, id, &state, &source);
    uint64_t instructions;
    const Fm27PositionRole *selection = tactics_role_saved(&source, source.player, &instructions);
    return selection ? &fm27_roles[selection->role_index] : NULL;
}

typedef Value *(*CompareMoveValue)(Value *, Value *);
typedef bool (*CompareRowProperty)(const OverviewTableRow *, uint32_t, Value *);
typedef void *(*CompareResourceName)(void *, const char *);

static void tactics_compare_filter(unsigned char *panel, const Fm27Role *role,
                                   const uint8_t *required, size_t count) {
    const uint8_t *preferred = role ? role->hiPa : NULL;
    const size_t preferred_count = role ? role->hiPa_count : 0;
    Value *highlights = (Value *)(panel + NATIVE_HIGHLIGHT_VALUE_OFFSET);
    const void *current = property_record(highlights);
    if (overview_highlight_list_matches(current, NATIVE_HIGHLIGHT_REQUIRED,
                                        required, count) &&
        overview_highlight_list_matches(current, NATIVE_HIGHLIGHT_PREFERRED,
                                        preferred, preferred_count)) {
        return;
    }
    // 0x769d78 calls 0x770098 directly. Replace its owned Value exactly as at
    // 0x7701e4. Calling the hiat setter here would recursively refresh comP.
    Value value;
    overview_make_highlights(&value, required, count,
                             preferred, preferred_count);
    NATIVE(CompareMoveValue, 0x4320728)(highlights, &value);
    destroy_value(&value);
    panel[TACTICS_COMPARE_DIRTY] = 1;
}

static void tactics_compare_labels(void *panel, const char *name) {
    // 0x76b640 reads each player's CcoR independently of tarf. Both labels
    // use alternate text in the tactics skin. Keep the tooltip in sync too.
    const uint32_t ids[] = {FOURCC('t','R','0','1'), FOURCC('t','R','0','2')};
    for (size_t i = 0; i < sizeof ids / sizeof *ids; ++i) {
        void *label = find_descendant(panel, ids[i]);
        if (overview_class(label, ROLE_LABEL_VTABLE)) {
            overview_set_text(label, ROLE_TEXT, name);
            overview_set_text(label, FOURCC('a','t','x','t'), name);
            overview_set_text(label, FOURCC('h','i','n','t'), name);
        }
    }
}

typedef struct {
    uint8_t keeper;
    Fm24CompareList attributes, changes;
} ComparePlayer;
_Static_assert(offsetof(ComparePlayer, attributes) == 8 && sizeof(ComparePlayer) == 0x38,
               "FM24 comparison player view");
typedef bool (*CompareReadPlayer)(void *, int32_t, ComparePlayer *);
typedef void (*CompareClearRows)(void *, bool);
typedef void (*CompareBuildRows)(void *, void *, const ComparePlayer *, const uint8_t *, int, void *);
typedef void (*CompareFillRows)(void *, void *, const ComparePlayer *, const ComparePlayer *,
                                uint64_t, uint64_t);

static void tactics_compare_mixed_keeper(void *panel, void *table, bool keeper, bool rebuild) {
    // 0x76ab44 selects pltt/plgk using the incoming player's Pigo. When
    // crossing the keeper boundary reuse that visible, identically laid-out
    // table with the destination's index sequence. Keep objL order intact.
    ComparePlayer players[2] = {0};
    for (size_t i = 0; i < 2; ++i) {
        NATIVE(Fm24CompareListInit, 0x431d21c)(&players[i].attributes);
        NATIVE(Fm24CompareListInit, 0x431d21c)(&players[i].changes);
    }
    if (NATIVE(CompareReadPlayer, 0x76c448)(panel, 0, &players[0]) &&
        NATIVE(CompareReadPlayer, 0x76c448)(panel, 1, &players[1]) &&
        (bool)players[0].keeper != keeper) {
        // 0x76be44/94 pass the order by address. 0x76ac00/30 pass the
        // same 14/13 display indices by value in x4 and x5.
        const uint8_t *order = (const uint8_t *)(fm_image + (keeper ? 0x49990fe : 0x49990f0));
        uint64_t packed[2] = {0};
        memcpy(packed, order, keeper ? 13 : 14);
        if (rebuild) {
            NATIVE(CompareClearRows, 0x2dba590)(table, true);
            NATIVE(CompareBuildRows, keeper ? 0x7713fc : 0x770a74)(
                panel, table, &players[0], order, keeper ? 0 : 1, NULL);
        }
        NATIVE(CompareFillRows, keeper ? 0x76cd7c : 0x76c69c)(
            panel, table, &players[0], &players[1], packed[0], packed[1]);
    }
    for (size_t i = 0; i < 2; ++i) {
        NATIVE(Fm24CompareListDestroy, 0x431d2dc)(&players[i].changes);
        NATIVE(Fm24CompareListDestroy, 0x431d2dc)(&players[i].attributes);
    }
}

static void tactics_compare_tables(void *panel, uint64_t required, bool rebuild) {
    // The compact XML sets all row appearances to "none". A row can hold
    // two different priorities, so tint the name cells, never the value/delta.
    // 0x769fc8 binds pltt, plgk, plmt and plpt consecutively. Display
    // indices 0..10 occur only on keeper roles in the FM27 catalogue.
    const bool keeper = (required & 0x7ff) != 0;
    uintptr_t colours[2];
    if (rebuild) {
        NATIVE(CompareResourceName, 0x42a9720)(&colours[0], "disabled");
        NATIVE(CompareResourceName, 0x42a9720)(&colours[1], "white");
    }
    for (size_t i = 0; i < 4; ++i) {
        const bool mixed = i < 2 && i != (size_t)keeper;
        if (!rebuild && !mixed) continue;
        void *table;
        memcpy(&table, (unsigned char *)panel + TACTICS_COMPARE_TABLES + i * sizeof table, sizeof table);
        if (!overview_class(table, TACTICS_ROLE_TABLE_VTABLE) ||
            !(((const unsigned char *)table)[0x78] & 2) ||
            NATIVE(WidgetChildCount, 0x2db41c8)(table) != 6) {
            continue;
        }
        if (mixed) {
            tactics_compare_mixed_keeper(panel, table, keeper, rebuild);
        }
        if (!rebuild) continue;
        for (int32_t row = 0; row < FM24_OVERVIEW_ATTRIBUTE_COUNT; ++row) {
            const OverviewTableRow *entry = overview_native_row(table, row);
            if (!entry) break;
            // 0x2db9d94 reads the first display index at +0x68. The second
            // is the optional seID row property (0x76c908), including index 0.
            uint32_t indices[2] = {0, UINT32_MAX};
            memcpy(indices, (const unsigned char *)entry + 0x68, sizeof *indices);
            Value value;
            NATIVE(ValueDefault, 0x431f7d4)(&value);
            if (NATIVE(CompareRowProperty, 0x2de96d0)(entry, FOURCC('s','e','I','D'), &value)) {
                indices[1] = (uint32_t)NATIVE(OverviewValueByte, 0x4320848)(&value);
            }
            destroy_value(&value);
            for (size_t half = 0; half < 2; ++half) {
                const uint32_t index = indices[half];
                if (index >= FM24_OVERVIEW_ATTRIBUTE_COUNT) continue;
                void *cell = NATIVE(GetOverviewCell, 0x2db6f50)(table, half * 3, row);
                if (!cell) continue;
                NATIVE(RoleValueColor, 0x431ff04)(&value, &colours[(required >> index) & 1]);
                METHOD(WidgetProperty, cell, 0x80)(cell, FOURCC('c','o','l','r'), &value);
                destroy_value(&value);
            }
        }
    }
}

static void tactics_compare_refresh(void *panel, const Value *object, const Value *change) {
    if (widget_id(panel) == FOURCC('a','t','t','r')) {
        comparison_prepare(panel);
        NATIVE(OverviewRefresh, TACTICS_COMPARE_REFRESH)(panel, object, change);
        comparison_prepare(panel);
        return;
    }
    const DragComparison active = comparison;
    const Fm27Role *role = active.role;
    if (!role || !overview_class(panel, TACTICS_COMPARE_VTABLE) ||
        widget_id(panel) != TACTICS_COMPARE_ID ||
        !((const unsigned char *)panel)[TACTICS_COMPARE_COMPACT] ||
        overview_for(panel) != active.overview) {
        NATIVE(OverviewRefresh, TACTICS_COMPARE_REFRESH)(panel, object, change);
        return;
    }
    const Fm24TacticsCompareAttributes attributes = fm24_tactics_compare_attributes(role);
    if (attributes.count) {
        tactics_compare_filter(panel, role, attributes.visible, attributes.count);
    }
    const bool rebuild = ((const unsigned char *)panel)[TACTICS_COMPARE_DIRTY] != 0;
    // 0x76bc48 builds localized rows, then 0x76c448 obtains both live PvaR
    // lists. Leave masking, mirrored cells and signed differences to FM24.
    NATIVE(OverviewRefresh, TACTICS_COMPARE_REFRESH)(panel, object, change);
    if (attributes.count && comparison.role == role && comparison.target == active.target &&
        comparison.overview == active.overview && !(((unsigned char *)panel)[0x78] & 1)) {
        tactics_compare_labels(panel, role->name.chinese);
        // Stock leaves the dirty flag set if either player is still loading.
        if (!((const unsigned char *)panel)[TACTICS_COMPARE_DIRTY]) {
            tactics_compare_tables(panel, attributes.required, rebuild);
        }
    }
}

static const Fm27PositionRole *tactics_pitch_card_role(void *pitch, uint32_t position, size_t layer) {
    const bool right = pitch == tactics_roles_pitches[1];
    void *left = tactics_roles_pitches[0];
    if (layer || !left || (!right && pitch != left) ||
        !tactics_roles_current() || !tactics_roles_same_career()) {
        return NULL;
    }
    const unsigned char *primary = pitch_tactic(left);
    const uint32_t id = right ? NATIVE_RIGHT_PITCH : LEFT_PITCH;
    TacticsRolePitch state;
    if (!primary || !tactics_role_pitch_state(pitch, id, primary[0x1380], &state) ||
        state.team != right_team) {
        return NULL;
    }
    for (int32_t slot = 0; slot < FM24_ROLE_STARTERS; ++slot) {
        if (state.positions[slot] == position) {
            TacticsRoleSource source = {.pitch = id};
            tactics_role_slot_source(&source, id, &state, slot);
            uint64_t instructions;
            return tactics_role_saved(&source, source.player, &instructions);
        }
    }
    return NULL;
}

static void tactics_pitch_card_geometry(void *pitch, const uint32_t *position, size_t layer,
                                       float *center, float *size) {
    const RolePitchCardGeometry stock = NATIVE(RolePitchCardGeometry, 0x8cca60);
    const Fm27PositionRole *role = tactics_pitch_card_role(pitch, *position, layer);
    if (!role) {
        stock(pitch, position, layer, center, size);
        return;
    }
    // The native layout's optional FM24 role/duty pass shifts the center in
    // pitch units. Substitute FM27's role shift before the native projection
    // turns this center into a shared draw, drag and hit-test frame.
    unsigned char *legacy_role_shift = (unsigned char *)pitch + 0x625;
    const unsigned char enabled = *legacy_role_shift;
    *legacy_role_shift = 0;
    stock(pitch, position, layer, center, size);
    *legacy_role_shift = enabled;
    float pitch_length;
    memcpy(&pitch_length, (const unsigned char *)pitch + 0x1b0, sizeof pitch_length);
    if (inmatch_active && pitch == tactics_roles_pitches[1] && *position == 1 &&
        role->pitch_offset_y > 0) {
        /* Suppress the sweeper's forward offset. With the full overview
         * card the native 6/90 inset still clips the portrait under the
         * DC name. Match the other keeper's 5/90 goal-line inset. */
        if (center[1] < 0 && center[1] > -pitch_length * (40.0f / 90.0f))
            center[1] = -pitch_length * (40.0f / 90.0f);
        return;
    }
    fm24_tactics_pitch_offset(role, pitch_length, center);
}

static void tactics_role_relayout_pitch(void *pitch) {
    if (pitch && (pitch == tactics_roles_pitches[0] || pitch == tactics_roles_pitches[1])) {
        // The stock tactic update calls the same layout with animation enabled.
        METHOD(RolePitchLayout, pitch, 0x1f0)(pitch, false);
    }
}

static DialRating tactics_right_rating(void *card, int32_t index, uint32_t position) {
    void *person = NATIVE(FindPerson, 0x34c710c)(index);
    void *player = person ? METHOD(PersonPlayer, person, 0x6a8)(person) : NULL;
    if (!player) {
        return (DialRating){.grade = -1, .familiarity = -1};
    }
    const int32_t familiarity = overview_position_rating(overview_live_positions(player),
                                                         NULL, position);
    if (familiarity < 0 || familiarity > FM24_RATING_MAX) {
        return (DialRating){.grade = -1, .familiarity = -1};
    }
    const DialRating positional = {.grade = familiarity, .familiarity = familiarity};
    if (!tactics_roles_pitches[1] || !tactics_roles_current() || !tactics_roles_same_career() ||
        !tactics_roles.count || tactics_card_pitch(card) != tactics_roles_pitches[1]) {
        return positional;
    }
    TacticsRolePitch state;
    if (!tactics_role_pitch_state(tactics_roles_pitches[1], NATIVE_RIGHT_PITCH,
                                  tactics_roles_primary_index, &state)) {
        return positional;
    }
    TacticsRoleSource source;
    tactics_role_card_source(card, NATIVE_RIGHT_PITCH, &state, &source);
    source.key.uid = source.player;
    uint64_t instructions;
    const Fm27PositionRole *candidate = fm24_tactics_role_override(
        &tactics_roles, &source.menu, source.key, &instructions);
    if (!candidate) {
        return positional;
    }
    OverviewRatings ratings = {0};
    overview_live_ratings(player, position, &ratings);
    if (!ratings.live_attributes || !ratings.current_ability) {
        return positional;
    }
    const float score = fm24_tactics_oop_suitability(&fm27_roles[candidate->role_index],
        ratings.attributes, ratings.positions, position, (unsigned)familiarity,
        ratings.current_ability);
    uint8_t range[2];
    NATIVE(NativeSuitabilityRange, 0x382a288)(range, score);
    return (DialRating){.grade = range[1], .familiarity = familiarity};
}

static void tactics_role_text_if_changed(void *button, uint32_t key, const char *text) {
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    // 0x4320ca8 checks the String Value tag. The UTF-8 view borrows from the
    // String at Value +8 until destruction.
    const bool present = METHOD(WidgetGetProperty, button, 0x88)(button, key, &value);
    const bool same = present && NATIVE(RoleValueBool, 0x4320ca8)(&value) &&
        strcmp(NATIVE(RoleStringChars, 0x42a4220)(&value.storage[1]), text) == 0;
    destroy_value(&value);
    if (!same) {
        overview_set_text(button, key, text);
    }
}

static void tactics_role_card_label(void *card, uint32_t id, const TacticsRolePitch *pitch) {
    TacticsRoleSource source;
    tactics_role_card_source(card, id, pitch, &source);
    if (source.team != right_team || !source.menu.count) {
        return;
    }
    if (!inmatch_active && inmatch_ready && source.player && source.player != UINT32_MAX)
        career_kit(card, source.player);
    void *button = find_descendant(card, ROLE_BUTTON);
    if (!overview_class(button, TACTICS_ROLE_BUTTON_VTABLE)) {
        return;
    }
    uint64_t instructions;
    const Fm27PositionRole *role = tactics_role_saved(&source, source.player, &instructions);
    const char *name = fm27_roles[role->role_index].name.chinese;
    tactics_role_text_if_changed(button, ROLE_TEXT, name ? name : "");
}

static void tactics_card_role(void *card) {
    if (!right_editable && tactics_role_hooks_ready && !tactics_role_refreshing_cards &&
        right_native_card(card)) {
        const int32_t slot = card_slot(card);
        if (!native_slot(slot) || !ai_right_roles[slot]) return;
        const char *name = fm27_roles[ai_right_roles[slot]->role_index].name.chinese;
        void *button = find_descendant(card, ROLE_BUTTON);
        if (name && overview_class(button, TACTICS_ROLE_BUTTON_VTABLE)) {
            tactics_role_refreshing_cards = true;
            tactics_role_text_if_changed(button, ROLE_TEXT, name);
            tactics_role_refreshing_cards = false;
        }
        return;
    }
    if (!tactics_role_hooks_ready || !tactics_roles_current() || !tactics_roles_same_career() ||
        tactics_role_refreshing_cards || !tactics_roles_pitches[0] ||
        !overview_class(card, LEFT_CARD_VTABLE)) {
        return;
    }
    void *pitch = tactics_card_pitch(card);
    const bool right = pitch == tactics_roles_pitches[1];
    if (!pitch || (!right && pitch != tactics_roles_pitches[0])) {
        return;
    }
    const uint32_t id = right ? NATIVE_RIGHT_PITCH : LEFT_PITCH;
    const unsigned char *owner = pitch_tactic(pitch);
    TacticsRolePitch state;
    if (owner && tactics_role_pitch_state(pitch, id,
                                          right ? tactics_roles_primary_index : owner[0x1380],
                                          &state)) {
        tactics_role_refreshing_cards = true;
        tactics_role_card_label(card, id, &state);
        tactics_role_refreshing_cards = false;
    }
}

static void tactics_roles_forget_pitch(void *pitch) {
    if (pitch != tactics_roles_pitches[0] && pitch != tactics_roles_pitches[1]) {
        return;
    }
    if (tactics_roles_pitches[1]) {
        ++right_role_revision;
    }
    tactics_roles_pitches[0] = tactics_roles_pitches[1] = NULL;
}

static void refresh_tactics_role_cards(void *left, void *right) {
    if (!tactics_role_hooks_ready || tactics_role_refreshing_cards) {
        return;
    }
    void *overview = overview_for(right);
    if (!tactics_roles_current() || !overview || !find_descendant(overview, ROLE_SKIN)) {
        if (tactics_roles_pitches[1]) {
            ++right_role_revision;
        }
        tactics_roles_pitches[0] = tactics_roles_pitches[1] = NULL;
        return;
    }
    const bool career_changed = !tactics_roles_same_career();
    tactics_roles_update_save();
    const unsigned char *primary = pitch_tactic(left);
    const void *secondary = pitch_tactic(right);
    if (!primary) {
        return;
    }
    if (tactics_roles_pitches[1] != right || tactics_roles_primary_index != primary[0x1380]) {
        ++right_role_revision;
    }
    const bool relayout = career_changed ||
        (inmatch_active && tactics_match_layout_revision != right_role_revision) ||
        tactics_roles_pitches[0] != left || tactics_roles_pitches[1] != right ||
        tactics_roles_pitch_owners[0] != primary || tactics_roles_pitch_owners[1] != secondary ||
        tactics_roles_primary_index != primary[0x1380] ||
        tactics_roles_layout_save_revision != tactics_roles_save_revision;
    tactics_roles_pitches[0] = left;
    tactics_roles_pitches[1] = right;
    tactics_roles_pitch_owners[0] = primary;
    tactics_roles_pitch_owners[1] = secondary;
    tactics_roles_primary_index = primary[0x1380];
    tactics_roles_layout_save_revision = tactics_roles_save_revision;
    tactics_match_layout_revision = right_role_revision;
    tactics_role_refreshing_cards = true;
    for (size_t side = 0; side < 2; ++side) {
        void *pitch = tactics_roles_pitches[side];
        const uint32_t id = side ? NATIVE_RIGHT_PITCH : LEFT_PITCH;
        TacticsRolePitch state;
        if (!tactics_role_pitch_state(pitch, id, tactics_roles_primary_index, &state)) {
            continue;
        }
        /* A native match layout can reset rodu for a new starter. Write
         * FM27 labels only after it has finished rebuilding the cards. */
        if (relayout) tactics_role_relayout_pitch(pitch);
        void *cards = METHOD(PitchCards, pitch, 0x208)(pitch, 0);
        if (cards) {
            const size_t count = NATIVE(WidgetChildCount, 0x2c06d3c)(cards);
            for (size_t i = 0; i < count; ++i) {
                void *card = NATIVE(WidgetChildAt, 0x2c0885c)(cards, i);
                if (overview_class(card, LEFT_CARD_VTABLE)) {
                    if (!side && relayout) bind_match_status(card);
                    tactics_role_card_label(card, id, &state);
                }
            }
        }
    }
    roster_sync_pitch(left);
    tactics_role_refreshing_cards = false;
}

static void tactics_role_controls(void *widget, bool enabled) {
    if (widget) {
        NATIVE(WidgetRefresh, enabled ? 0x2ebda4c : 0x2ebdb78)(widget);
    }
}

static void tactics_role_set_text(void *widget, const char *text) {
    if (widget) {
        overview_set_text(widget, ROLE_TEXT, text);
    }
}

static void tactics_role_hide(void *widget, bool hidden) {
    if (widget) {
        set_slot_hidden(widget, hidden);
    }
}

static const char *tactics_instruction_text(unsigned option) {
    const Fm27InstructionOption *data = &fm27_instruction_options[option];
    return data->full_context.chinese ? data->full_context.chinese : data->name.chinese;
}

static bool tactics_role_resolve_widgets(TacticsRoleBinding *binding) {
    void *panel = binding->panel;
    TacticsRoleWidgets *widgets = &binding->widgets;
    if (binding->widgets_ready) {
        return true;
    }
    if (!(widgets->summary = find_descendant(panel, ROLE_SUMMARY))) {
        TACTICS_ROLE_TRACE("resolve_widgets panel=%p id=%08x status=stock\n",
                           panel, widget_id(panel));
        return false;
    }
    widgets->table = find_descendant(panel, ROLE_TABLE);
    widgets->phase = find_descendant(panel, FOURCC('f','o','I','N'));
    widgets->description = find_descendant(panel, FOURCC('d','u','d','e'));
    widgets->description_box = find_descendant(panel, ROLE_DESCRIPTION_BOX);
    widgets->animation_title = find_descendant(panel, ROLE_ANIMATION_TITLE);
    widgets->animation = find_descendant(panel, ROLE_ANIMATION);
    widgets->mode = find_descendant(panel, ROLE_MODE_WIDGET);
    widgets->tabs[0] = find_descendant(widgets->mode, FOURCC('d','e','W','I'));
    widgets->tabs[1] = find_descendant(widgets->mode, FOURCC('p','e','W','I'));
    widgets->instructions = find_descendant(panel, ROLE_INSTRUCTIONS);
    widgets->reset = find_descendant(panel, ROLE_RESET);
    widgets->native_duties = find_descendant(panel, FOURCC('d','u','t','C'));
    widgets->familiarity_label = find_descendant(panel, FOURCC('p','n','F','N'));
    widgets->familiarity_icon = find_descendant(panel, FOURCC('p','n','I','C'));
    widgets->native_instructions = find_descendant(panel, FOURCC('I','N','d','s'));
    widgets->native_summary_box = widget_parent(find_descendant(panel, FOURCC('P','I','c','o')));
    widgets->summary_box = find_descendant(panel, ROLE_SUMMARY_BOX);
    binding->widgets_ready = overview_class(widgets->table, TACTICS_ROLE_TABLE_VTABLE) &&
        widgets->phase && widgets->description && widgets->instructions && widgets->summary_box;
    TACTICS_ROLE_TRACE("resolve_widgets panel=%p ready=%d table=%p header=%p summary=%p "
                       "instructions=%p description=%p animation=%p\n",
                       panel, binding->widgets_ready, widgets->table, widgets->phase,
                       widgets->summary, widgets->instructions, widgets->description, widgets->animation);
    return binding->widgets_ready;
}

static void tactics_role_animation(TacticsRoleBinding *binding, const Fm27Role *role) {
    void *widget = binding->widgets.animation;
    if (!overview_class(widget, TACTICS_ROLE_ANIMATION_VTABLE)) {
        TACTICS_ROLE_TRACE("animation panel=%p status=missing-widget\n", binding->panel);
        return;
    }
    const char *path = role ? role->animation : NULL;
    const void *model = (const unsigned char *)widget + 0x170;
    NATIVE(Fm24CompareEventSendById, 0x2b70c88)(widget, ROLE_ANIMATION_STOP, 0);
    // The stock selector writes an extensionless graphics resource to anmF,
    // then APrm=repeat and Eply (0x8e5250–0x8e52b8).
    const bool accepted = overview_set_text(widget, ROLE_ANIMATION_FILE, path ? path : "");
    const bool loaded = path && accepted && NATIVE(RoleAnimationHasAsset, 0x2bed128)(model);
    if (loaded) {
        overview_set_text(widget, ROLE_ANIMATION_MODE, "repeat");
        Value autoplay;
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&autoplay, true);
        METHOD(WidgetProperty, widget, 0x80)(widget, ROLE_ANIMATION_AUTOPLAY, &autoplay);
        destroy_value(&autoplay);
        NATIVE(Fm24CompareEventSendById, 0x2b70c88)(widget, ROLE_ANIMATION_PLAY, 0);
    }
    TACTICS_ROLE_TRACE("animation panel=%p phase=%u role=%s path=\"%s\" accepted=%d loaded=%d\n",
                       binding->panel, binding->source.key.phase, role ? role->key : "-",
                       path ? path : "-", accepted, loaded);
}

static void tactics_role_set_traits(void *cell, const Fm27Role *role) {
    for (size_t i = 0; i < sizeof role_trait_boxes / sizeof *role_trait_boxes; ++i) {
        void *box = find_descendant(cell, role_trait_boxes[i]);
        const bool visible = i < role->trait_count;
        tactics_role_hide(box, !visible);
        if (visible) {
            const Fm27RoleTrait *trait = &role->traits[i];
            void *icon = find_descendant(box, role_trait_icons[i]);
            if (icon) {
                overview_set_text(icon, ROLE_FILE, trait->icon);
            }
            tactics_role_set_text(find_descendant(box, role_trait_labels[i]), trait->label.chinese);
        }
    }
}

static void tactics_role_table(TacticsRoleBinding *binding, const TacticsRoleView *view) {
    void *table = binding->widgets.table;
    if (!overview_class(table, TACTICS_ROLE_TABLE_VTABLE)) {
        return;
    }
    // Stock 0x8e65e4..0x8e65fc passes column/row in w1/w2, the panel
    // factory's address in x3, and the borrowed file Record in x4.
    const uintptr_t *factory = (const uintptr_t *)(fm_image + 0x526d500);
    if (*factory != fm_image + 0x4f2c730) {
        return;
    }
    Fm24CompareRecord row_template;
    bool initialized_template = false;
    Value value;
    const Fm24TacticsRoleMenu *menu = &view->menu;
    int selected_row = -1;
    bool changed_rows = false;
    size_t stars_bound = 0;
    for (size_t i = 0; i < menu->count; ++i) {
        void *cell = NATIVE(RoleTableCellAt, 0x2db6f50)(table, 1, (int32_t)i);
        void *button = cell == binding->row_cells[i] ? binding->row_buttons[i]
            : cell ? find_descendant(cell, ROLE_ROW_BUTTON) : NULL;
        if (!button) {
            if (!initialized_template) {
                NATIVE(ValueString, 0x431fe60)(&value, "tactics/fmpro role row");
                NATIVE(Fm24CompareRecordInit, 0x4316b54)(
                    &row_template, FOURCC('f','i','l','e'), &value);
                destroy_value(&value);
                initialized_template = true;
            }
            cell = NATIVE(RoleTableCell, 0x2db5ea8)(table, 1, (int32_t)i, factory, &row_template);
            button = cell ? find_descendant(cell, ROLE_ROW_BUTTON) : NULL;
        }
        const bool new_cell = !binding->rendered || cell != binding->row_cells[i] ||
            button != binding->row_buttons[i];
        if (new_cell) {
            binding->row_cells[i] = cell;
            binding->row_buttons[i] = button;
            binding->row_highlights[i] = find_descendant(cell, ROLE_ROW_HIGHLIGHT);
            binding->row_stars[i] = cell ? find_descendant(cell, ROLE_ROW_STARS) : NULL;
            binding->row_text[i] = cell ? find_descendant(cell, ROLE_ROW_TEXT) : NULL;
            NATIVE(ValueRowIndex, 0x43219d4)(&value, i);
            NATIVE(SetTableRow, 0x2db6638)(table, (int32_t)i, FOURCC('i','d',' ',' '), &value);
            destroy_value(&value);
            changed_rows = true;
        }
        if (new_cell || binding->view.menu.rows[i] != menu->rows[i]) {
            const Fm27Role *role = &fm27_roles[menu->rows[i]->role_index];
            tactics_role_set_text(binding->row_text[i], role->name.chinese);
            tactics_role_set_traits(cell, role);
        }
        if (new_cell || i >= binding->visible_rows || view->editable != binding->view.editable) {
            tactics_role_controls(binding->row_buttons[i], view->editable);
        }
        if (new_cell || view->selection != binding->view.selection ||
            binding->view.menu.rows[i] != menu->rows[i]) {
            // The row uses a standard click button. The saved FM27 selection
            // alone controls the stock purple pill behind it.
            tactics_role_hide(binding->row_highlights[i], menu->rows[i] != view->selection);
        }
        if (new_cell || view->stars_ready != binding->view.stars_ready ||
            view->stars[i].lower != binding->view.stars[i].lower ||
            view->stars[i].upper != binding->view.stars[i].upper) {
            stars_bound += overview_set_stars(binding->row_stars[i], view->stars_ready, view->stars[i]);
        } else if (binding->row_stars[i]) {
            ++stars_bound;
        }
        if (cell && menu->rows[i] == view->selection) {
            selected_row = (int)i;
        }
    }
    if (initialized_template) {
        NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&row_template);
    }
    const size_t rows = NATIVE(WidgetChildCount, 0x2db41b4)(table);
    int32_t header_rows;
    memcpy(&header_rows, (const unsigned char *)table + 0x38c, sizeof header_rows);
    const size_t data_rows = header_rows >= 0 && (size_t)header_rows <= rows
        ? rows - (size_t)header_rows : 0;
    for (size_t i = 0; i < data_rows && i <= INT32_MAX; ++i) {
        const bool hidden = i >= menu->count;
        if (!binding->rendered || hidden != (i >= binding->visible_rows) ||
            (i < menu->count && changed_rows)) {
            NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, hidden);
            NATIVE(SetTableRow, 0x2db6638)(table, (int32_t)i, HIDDEN, &value);
            destroy_value(&value);
        }
    }
    if (!binding->rendered || changed_rows || binding->selected_row != selected_row) {
        NATIVE(ClearTableSelection, 0x2db74cc)(table, false);
        if (selected_row >= 0) {
            NATIVE(ValueRowIndex, 0x43219d4)(&value, (size_t)selected_row);
            NATIVE(SetTableSelection, 0x2db971c)(table, &value, true, false, true);
            destroy_value(&value);
        }
    }
    binding->visible_rows = menu->count;
    binding->selected_row = selected_row;
    TACTICS_ROLE_TRACE("render table=%p rows=%zu native_stars=%zu ratings=%d selected_row=%d\n",
                       table, menu->count, stars_bound, view->stars_ready, selected_row);
}

static TacticsRoleBinding *tactics_role_binding(void *panel) {
    for (TacticsRoleBinding *row = tactics_role_bindings; row; row = row->next) {
        if (row->panel == panel) {
            return row;
        }
    }
    return NULL;
}

static bool tactics_role_panel(TacticsRoleBinding *binding) {
    return binding && !binding->building && tactics_role_resolve_widgets(binding);
}

static bool tactics_role_same_menu(const Fm24TacticsRoleMenu *a, const Fm24TacticsRoleMenu *b) {
    return a->position == b->position && a->count == b->count &&
        memcmp(a->rows, b->rows, a->count * sizeof *a->rows) == 0;
}

static bool tactics_role_same_view(const TacticsRoleView *a, const TacticsRoleView *b) {
    return tactics_role_same_menu(&a->menu, &b->menu) && a->selection == b->selection &&
        a->stars_ready == b->stars_ready && memcmp(a->stars, b->stars, sizeof a->stars) == 0 &&
        a->instructions == b->instructions && a->pitch == b->pitch &&
        a->personal == b->personal && a->has_player == b->has_player &&
        a->has_override == b->has_override &&
        a->editable == b->editable && a->failed_save == b->failed_save;
}

static void tactics_role_view_ratings(const TacticsRoleSource *source, TacticsRoleView *view) {
    if (!view->menu.count || !source->player) {
        return;
    }
    const uint32_t position = source->key.position;
    // Sidecars use the database UID. Live player lookups and star bands use the lineup index.
    const int32_t index = native_starter(source->owner, (int32_t)source->key.slot - 1);
    void *person = person_index(index) ? NATIVE(FindPerson, 0x34c710c)(index) : NULL;
    void *player = person ? METHOD(PersonPlayer, person, 0x6a8)(person) : NULL;
    OverviewRatings ratings = {0};
    overview_live_ratings(player, position, &ratings);
    if (!ratings.live_attributes || !overview_has_position_rating(&ratings)) {
        TACTICS_ROLE_TRACE("render stars player=0x%x index=%d position=%08x status=no-ratings\n",
                           source->player, index, position);
        return;
    }

    const Fm27RolePhase phase = (Fm27RolePhase)source->key.phase;
    const unsigned familiarity = (unsigned)ratings.position_rating;
    unsigned scores[FM27_ROLE_MENU_MAX] = {0};
    for (size_t row = 0; row < view->menu.count; ++row) {
        const Fm27Role *role = &fm27_roles[view->menu.rows[row]->role_index];
        scores[row] = fm27_role_suitability(role, ratings.attributes, position, ratings.positions,
                                            familiarity);
    }
    fm24_tactics_role_sort(&view->menu, scores);

    const void *human = overview_active_human();
    const void *team = overview_viewer_team(human);
    const void *club = team ? overview_field_pointer(team, 0x30) : NULL;
    if (!club) {
        TACTICS_ROLE_TRACE("render stars player=0x%x index=%d status=no-viewer-club\n",
                           source->player, index);
        return;
    }
    const unsigned star_familiarity = overview_star_familiarity(&ratings, position);
    const unsigned reference = fm27_role_reference(ratings.attributes, ratings.positions, phase);
    const Fm27StarContext context = overview_star_context(&ratings, human, club);
    const OverviewPrimaryStars primary = phase == FM27_OUT_OF_POSSESSION ?
        overview_primary_stars(&ratings, team) : (OverviewPrimaryStars){0};
    for (size_t row = 0; row < view->menu.count; ++row) {
        const Fm27Role *role = &fm27_roles[view->menu.rows[row]->role_index];
        const unsigned ability = fm27_role_ability(role, scores[row], familiarity, reference,
                                                   ratings.current_ability);
        const unsigned score = phase == FM27_IN_POSSESSION ?
            ability * fm27_role_familiarity_multiplier(star_familiarity, true) :
            fm27_oop_star_score(ability, primary.actual, primary.scout, primary.position,
                                position, familiarity, star_familiarity);
        view->stars[row] = fm27_role_star_range(score, (unsigned)index, &context);
    }
    view->stars_ready = true;
}

static const char *tactics_role_position_name(const Fm27RolePosition *position) {
    static const char *const names[FM27_BASE_POSITION_COUNT] = {
        "门将", "后卫(左)", "后卫(中)", "后卫(右)", "翼卫(左)", "翼卫(右)", "后腰",
        "中场(左)", "中场(中)", "中场(右)", "前腰(左)", "前腰(中)", "前腰(右)", "前锋",
    };
    return position ? names[position->base_index] : "";
}

static void tactics_role_header(void *heading, uint32_t pitch, const Fm27RolePosition *position) {
    const char *phase = pitch == LEFT_PITCH ? "有球" : "无球";
    const char *side = "";
    if (position) {
        const uint32_t mask = position->position_mask;
        if (mask & 0x100000) {
            side = "左";
        } else if (mask & 0x200000) {
            side = "右";
        } else if (mask == 0x10000) {
            side = "(左边路)";
        } else if (mask == 0x8000) {
            side = "(右边路)";
        }
    }
    char text[64];
    snprintf(text, sizeof text, "%s%s%s%s", phase, position ? " · " : "",
             tactics_role_position_name(position), side);
    tactics_role_set_text(heading, text);
}

static void tactics_role_familiarity(const TacticsRoleSource *source, const TacticsRoleWidgets *widgets) {
    const bool visible = source->owner && source->player && source->menu.position;
    tactics_role_hide(widgets->familiarity_label, !visible);
    tactics_role_hide(widgets->familiarity_icon, !visible);
    if (!visible) {
        return;
    }
    char label[48];
    snprintf(label, sizeof label, "%s熟悉度", tactics_role_position_name(source->menu.position));
    tactics_role_set_text(widgets->familiarity_label, label);
    if (widgets->familiarity_icon) {
        // Match the stock color lookup at 0x8e6084 using the originating pitch's tactic.
        const void *provider = (const unsigned char *)source->owner + 0x1388;
        const int32_t familiarity = NATIVE(RoleSlotFamiliarity, 0x2c54ac)(
            provider, roster_index(source->owner, (int32_t)source->key.slot - 1), source->key.position);
        Value value;
        uint8_t alpha = 0;
        NATIVE(RoleValueColor, 0x431ff04)(&value, (const void *)(fm_image + 0x5301230));
        NATIVE(RoleFamiliarityColor, 0xdab01c)(familiarity, &value, &alpha, false);
        METHOD(WidgetProperty, widgets->familiarity_icon, 0x80)(
            widgets->familiarity_icon, FOURCC('I','c','o','l'), &value);
        destroy_value(&value);
        TACTICS_ROLE_TRACE("render familiarity panel_position=0x%x player=0x%x rating=%d\n",
                           source->key.position, source->player, familiarity);
    }
}

static void tactics_role_render_instructions(TacticsRoleBinding *binding, const TacticsRoleView *view) {
    const Fm27PositionRole *selection = view->selection;
    const uint64_t locked = selection ? selection->instructions.hardcoded : 0;
    // The stock PIco builder uses the skin colours for chosen, intrinsic,
    // and empty instructions (0x8e6d44, 0x8e6f30, and 0x8e7160).
    const uint64_t active = locked | view->instructions;
    char summary[1024] = "";
    size_t length = 0;
    for (unsigned option = 1; option < FM24_ROLE_OPTION_COUNT; ++option) {
        const uint64_t bit = UINT64_C(1) << option;
        if (active & bit) {
            const bool intrinsic = (bit & locked) != 0;
            const size_t room = sizeof summary - length;
            const int used = snprintf(summary + length, room, "%s|c:%s|%s|/c|",
                                      length ? "、\u200b" : "",
                                      intrinsic ? "preselected instruction" : "selected instruction",
                                      tactics_instruction_text(option));
            if (used < 0 || (size_t)used >= room) {
                summary[length] = '\0';
                break;
            }
            length += (size_t)used;
        }
    }
    tactics_role_set_text(binding->widgets.summary,
                          view->failed_save ? "保存失败" :
                          !selection ? "" : active ? summary : "|c:disabled|无附加个人指令|/c|");
}

static void tactics_role_render(TacticsRoleBinding *binding) {
    if (binding->rendering || !binding->native_ready || !tactics_role_panel(binding)) {
        return;
    }
    binding->rendering = true;
    TacticsRoleSource source = {0};
    bool same_catalog = false;
    if (tactics_role_origin(binding->button, &source)) {
        if (!binding->source.owner || (source.owner == binding->source.owner &&
                source.player == binding->source.player &&
                fm24_tactics_role_same_key(&binding->source.key, &source.key))) {
            same_catalog = tactics_role_same_menu(&source.menu, &binding->source.menu);
            binding->source = source;
        } else {
            source.menu = (Fm24TacticsRoleMenu){0};
        }
    }
    const uint32_t uid = binding->personal ? source.player : 0;
    if (source.menu.count && source.team == right_team) {
        tactics_roles_update_save();
    }
    Fm24TacticsRoleRecord personal = source.key;
    personal.uid = source.player;
    TacticsRoleView view = {
        .menu = source.menu, .pitch = binding->source.pitch, .personal = binding->personal,
        .has_player = source.player != 0,
        .editable = tactics_role_editable(&source), .failed_save = binding->failed_save,
        .has_override = uid && fm24_tactics_role_lookup(&tactics_roles, personal),
    };
    view.selection = tactics_role_saved(&source, uid, &view.instructions);
    TacticsRoleWidgets *widgets = &binding->widgets;
    const TacticsRoleView *previous = &binding->view;
    const bool initial = !binding->rendered;
    tactics_role_hide(widgets->native_duties, true);
    tactics_role_hide(widgets->native_summary_box, true);
    // POSITION_INSTRUCTION_TOGGLE can hide itself when the stock context is
    // incomplete. Its parent must be shown as well as both radio buttons.
    tactics_role_hide(widgets->mode, false);
    if (!initial && same_catalog && previous->stars_ready) {
        view.menu = previous->menu;
        view.stars_ready = true;
        memcpy(view.stars, previous->stars, sizeof view.stars);
    } else {
        tactics_role_view_ratings(&source, &view);
    }
    if (!initial && tactics_role_same_view(&view, previous)) {
        binding->rendering = false;
        return;
    }

    if (initial || view.pitch != previous->pitch) {
        // The factory's new event reaches this render before it positions the popup.
        const int32_t width = fm24_tactics_role_popover_width(view.pitch);
        set_integer(binding->panel, ROLE_WIDTH, width);
        set_integer(widgets->summary, ROLE_WIDTH, width - FM24_ROLE_POPOVER_SUMMARY_OVERHEAD);
    }
    if (initial || view.pitch != previous->pitch || view.menu.position != previous->menu.position) {
        tactics_role_header(widgets->phase, view.pitch, view.menu.position);
        tactics_role_familiarity(&source, widgets);
    }
    if (initial || view.selection != previous->selection || view.editable != previous->editable ||
        view.stars_ready != previous->stars_ready ||
        memcmp(view.stars, previous->stars, sizeof view.stars) != 0 ||
        !tactics_role_same_menu(&view.menu, &previous->menu)) {
        tactics_role_table(binding, &view);
    }
    if (initial || view.selection != previous->selection) {
        const Fm27Role *role = view.selection ? &fm27_roles[view.selection->role_index] : NULL;
        // The shared display form adds FM24 soft-wrap breaks to the full Chinese description.
        tactics_role_set_text(widgets->description, role ? role->overview_hint_chinese : "");
        if (initial && widgets->description_box) {
            // The stock build restores a global collapsed preference before FMPro
            // binds the selected role. Open the description on entry.
            Value collapsed;
            NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&collapsed, false);
            METHOD(WidgetProperty, widgets->description_box, 0x80)(
                widgets->description_box, FOURCC('s','t','a','t'), &collapsed);
            destroy_value(&collapsed);
        }
        tactics_role_set_text(widgets->animation_title, role ? role->name.chinese : "");
        tactics_role_animation(binding, role);
    }

    if (initial) {
        tactics_role_set_text(widgets->native_instructions, "");
        tactics_role_set_text(widgets->tabs[0], "位置");
        tactics_role_set_text(widgets->tabs[1], "个人");
        tactics_role_hide(widgets->summary_box, false);
    }
    for (size_t i = 0; i < 2; ++i) {
        void *tab = widgets->tabs[i];
        if (!tab) {
            continue;
        }
        if (initial) {
            set_slot_hidden(tab, false);
        }
        if (initial || view.personal != previous->personal) {
            overview_set_radio(tab, view.personal == (i != 0));
        }
        if (initial || view.editable != previous->editable ||
            (i && view.has_player != previous->has_player)) {
            tactics_role_controls(tab, view.editable && (!i || view.has_player));
        }
    }
    if (initial || view.selection != previous->selection ||
        view.instructions != previous->instructions ||
        view.failed_save != previous->failed_save) {
        tactics_role_render_instructions(binding, &view);
    }
    tactics_role_hide(widgets->reset, !view.editable || !view.has_override);
    TACTICS_ROLE_TRACE("render panel=%p pitch=%s slot=%u position=%s player=0x%x mode=%s rows=%zu "
                       "editable=%d role=%s\n",
                       binding->panel, view.pitch == LEFT_PITCH ? "pitc" : "fmP2", source.key.slot,
                       view.menu.position ? view.menu.position->key : "-", source.player,
                       view.personal ? "personal" : "position", view.menu.count, view.editable,
                       view.selection ? fm27_roles[view.selection->role_index].key : "-");
    binding->view = view;
    binding->rendered = true;
    void *panel = binding->panel;
    NATIVE(RoleLayout, 0x2ebe270)(panel, false, false, false);
    if (tactics_role_binding(panel) == binding) {
        binding->rendering = false;
    }
}

static Fm24PiSelection tactics_role_default(const Fm24TacticsRoleMenu *menu, Fm24TacticsRoleRecord key) {
    if (key.uid) {
        key.uid = 0;
        Fm24PiSelection slot = fm24_tactics_selection_override(&tactics_roles, menu, key);
        if (slot.role) return slot;
    }
    return (Fm24PiSelection){.role = menu->count ? menu->rows[0] : NULL};
}

static size_t tactics_pi_index(const Fm24TacticsRoleStore *store, Fm24TacticsRoleRecord key,
                               const Fm27PositionRole *candidate) {
    const Fm27Role *role = &fm27_roles[candidate->role_index];
    for (size_t i = 0; i < store->history_count; ++i) {
        const Fm24TacticsRoleRecord *row = &store->history[i].row;
        if (fm24_tactics_role_same_key(row, &key) && row->role_id == role->role_id &&
            row->role_mask == role->role_mask) return i;
    }
    return store->history_count;
}

static Fm24PiSelection tactics_pi_recall(const Fm24TacticsRoleMenu *menu, Fm24TacticsRoleRecord key,
                                         const Fm27PositionRole *candidate) {
    size_t i = tactics_pi_index(&tactics_roles, key, candidate);
    if (i < tactics_roles.history_count) {
        const Fm24PiMemory *entry = &tactics_roles.history[i];
        if (!entry->inherited)
            return (Fm24PiSelection){candidate, entry->row.instructions, entry->row.marking_target};
        Fm24PiSelection slot = tactics_role_default(menu, key);
        if (slot.role == candidate) return slot;
    }
    return (Fm24PiSelection){.role = candidate};
}

/* Update the private copy only. An explicit clear must supersede remembered
 * choices, and returning to an inherited choice must remove the override. */
static bool tactics_role_update(Fm24TacticsRoleStore *next, const Fm24TacticsRoleMenu *menu,
                                Fm24TacticsRoleRecord row, const Fm27PositionRole *candidate) {
    if (!candidate) {
        for (size_t i = next->history_count; i-- > 0;)
            if (fm24_tactics_role_same_key(&next->history[i].row, &row))
                next->history[i] = next->history[--next->history_count];
        return row.uid && fm24_tactics_role_remove(next, row);
    }
    const Fm24TacticsRoleRecord *active = fm24_tactics_role_lookup(next, row);
    Fm24PiSelection base = tactics_role_default(menu, row);
    bool inherit = false;
    size_t i = tactics_pi_index(next, row, candidate);
    if (i < next->history_count) {
        inherit = next->history[i].inherited && base.role == candidate &&
            base.instructions == row.instructions && base.marking_target == row.marking_target;
        next->history[i] = next->history[--next->history_count];
    }
    /* A formation change can temporarily hide the old role from the menu.
     * Its stored catalogue identity is still valid for a future return. */
    bool remember = active ? active->instructions &&
        (active->role_id != row.role_id || active->role_mask != row.role_mask) :
        base.role && base.role != candidate;
    if (remember) {
        if (next->history_count >= SIZE_MAX / sizeof *next->history) return false;
        Fm24PiMemory *more = realloc(next->history, (next->history_count + 1) * sizeof *more);
        if (!more) return false;
        next->history = more;
        Fm24PiMemory *entry = &more[next->history_count++];
        *entry = (Fm24PiMemory){.row = active ? *active : row, .inherited = !active};
        if (!active) {
            entry->row.role_id = fm27_roles[base.role->role_index].role_id;
            entry->row.role_mask = fm27_roles[base.role->role_index].role_mask;
            entry->row.instructions = base.instructions;
            entry->row.marking_target = base.marking_target;
        }
    }
    return inherit ? fm24_tactics_role_remove(next, row) : fm24_tactics_role_put(next, row);
}

static bool tactics_role_write(const TacticsRoleSource *source, bool personal,
                               Fm24PiSelection selection, const Fm24PhaseSave *save) {
    if (!right_editable && right_tactic && source->owner == right_tactic) return false;
    if (inmatch_active) save = NULL;
    Fm24TacticsRoleRecord row = source->key;
    row.uid = personal ? source->player : 0;
    if (selection.role) {
        const Fm27Role *role = &fm27_roles[selection.role->role_index];
        row.role_id = role->role_id;
        row.role_mask = role->role_mask;
        row.instructions = selection.instructions;
        row.marking_target = selection.marking_target;
        const Fm24TacticsRoleRecord *existing = fm24_tactics_role_lookup(&tactics_roles, row);
        if (existing && existing->role_id == row.role_id && existing->role_mask == row.role_mask &&
            existing->instructions == row.instructions && existing->marking_target == row.marking_target) {
            return true;
        }
    }
    Fm24TacticsRoleStore next = {0};
    if (!fm24_tactics_role_copy(&next, &tactics_roles)) return false;
    const bool changed = tactics_role_update(&next, &source->menu, row, selection.role);
    if (!changed || (save && (strcmp(save->path, tactics_roles_save.path) != 0 ||
                              !fm24_tactics_roles_save(save->path, &next)))) {
        fm24_tactics_role_dispose(&next);
        return false;
    }
    fm24_tactics_role_dispose(&tactics_roles);
    tactics_roles = next;
    tactics_roles_pending = !save && !inmatch_active;
    if (inmatch_active) inmatch_edit();
    else engine_right_board();
    const bool right = source->pitch == NATIVE_RIGHT_PITCH;
    if (right) {
        ++right_role_revision;
    }
    void *pitch = tactics_card_pitch(source->card);
    tactics_role_relayout_pitch(pitch);
    tactics_card_role(source->card);
    if (!right) roster_sync_pitch(pitch);
    if (right && right_native_card(source->card)) {
        refresh_right_native_badges(source->card);
    }
    return true;
}

static bool tactics_role_choose(const TacticsRoleSource *source, bool personal,
                                const Fm27PositionRole *candidate, const Fm24PhaseSave *save) {
    if (!candidate || (personal && !source->player)) return false;
    Fm24TacticsRoleRecord key = source->key;
    key.uid = personal ? source->player : 0;
    uint64_t instructions;
    if (candidate == fm24_tactics_role_effective(&tactics_roles, &source->menu, key, &instructions))
        return true;
    return tactics_role_write(source, personal, tactics_pi_recall(&source->menu, key, candidate), save);
}

#include "fm24_player_instructions_native.h"

static bool tactics_role_handle_event(void *panel, uint32_t event_id, Fm24CompareEvent *event,
                                      bool gamepad_toggle) {
    TacticsRoleBinding *binding = tactics_role_binding(panel);
    if (!binding || !binding->button || !binding->native_ready) {
        return NATIVE(WidgetEvent, 0x8e78d8)(panel, event_id, event);
    }
    switch (event_id) {
    case FOURCC('e','v','s','r'): /* stock role submit */
    case FOURCC('e','s','R','D'):
    case FOURCC('d','H','v','O'):
    case FOURCC('m','s','e','x'):
    case FOURCC('t','M','O','c'):
        return true;
    case ':': /* observer bookkeeping; any refresh still goes through +0x210 */
    case FOURCC('d','p','d','l'): /* clear weak source reference */
    case FOURCC('k','i','l','l'): /* persist the description's collapsed state */
        return NATIVE(WidgetEvent, 0x8e78d8)(panel, event_id, event);
    default:
        break;
    }
    if (event_id != ROLE_MODE && event_id != ROLE_CHOOSE &&
        event_id != ROLE_INSTRUCTIONS && event_id != ROLE_RESET) {
        // Preserve base panel events, including layout and initialization, without
        // running the selector's stock duty positioning or role-preview handlers.
        return NATIVE(WidgetEvent, 0x2d1807c)(panel, event_id, event);
    }
    if (binding->rendering || !tactics_role_panel(binding)) {
        return true;
    }
    TacticsRoleSource source;
    if (!tactics_role_origin(binding->button, &source) ||
        source.owner != binding->source.owner || source.player != binding->source.player ||
        !fm24_tactics_role_same_key(&source.key, &binding->source.key)) {
        tactics_role_render(binding);
        return true;
    }
    if (!tactics_role_same_menu(&source.menu, &binding->source.menu)) {
        tactics_role_render(binding);
        return true;
    }
    if (event_id == ROLE_INSTRUCTIONS) {
        return tactics_pi_open(binding, panel, event);
    }
    if (event_id == ROLE_MODE) {
        if (gamepad_toggle) {
            binding->personal = source.player && !binding->personal;
        } else {
            const Value *mode = record_property(event, FOURCC('m','o','d','e'));
            binding->personal = source.player && mode && NATIVE(RoleValueBool, 0x4320834)(mode);
        }
    } else if (tactics_role_editable(&source)) {
        const uint64_t revision = atomic_load_explicit(&local_save_revision, memory_order_relaxed);
        Fm24PhaseSave current = {0};
        const Fm24PhaseSave *save = !inmatch_active && active_save(&current) ? &current : NULL;
        tactics_roles_sync_save(save);
        tactics_roles_save_revision = revision;
        if (!tactics_role_editable(&source)) {
            tactics_role_render(binding);
            return true;
        }
        if (event_id == ROLE_RESET) {
            const bool saved = tactics_role_write(&source, binding->personal, (Fm24PiSelection){0}, save);
            if (tactics_role_binding(panel) != binding) {
                return true;
            }
            binding->failed_save = !saved;
        } else if (event_id == ROLE_CHOOSE && event) {
            void *sender = (void *)(uintptr_t)event->storage[NATIVE_EVENT_SOURCE];
            bool matched = false;
            for (size_t i = 0; i < binding->visible_rows; ++i) {
                if (sender && sender == binding->row_buttons[i]) {
                    const Fm27PositionRole *candidate = binding->view.menu.rows[i];
                    matched = true;
                    const bool saved = tactics_role_choose(&source, binding->personal, candidate, save);
                    if (tactics_role_binding(panel) != binding) {
                        return true;
                    }
                    binding->failed_save = !saved;
                    TACTICS_ROLE_TRACE("select_role panel=%p row=%zu role=%s mode=%s saved=%d on_disk=%d\n",
                                       panel, i, fm27_roles[candidate->role_index].key,
                                       binding->personal ? "personal" : "position",
                                       !binding->failed_save, save != NULL);
                    break;
                }
            }
            if (!matched) {
                TACTICS_ROLE_TRACE("select_role panel=%p sender=%p status=unmatched\n", panel, sender);
            }
        }
    }
    tactics_role_render(binding);
    return true;
}

static bool tactics_role_toggle_event(void *widget, uint32_t id, Fm24CompareEvent *event) {
    const bool gamepad_toggle = id == FOURCC('p','I','T','g');
    if (id == ROLE_MODE || gamepad_toggle) {
        for (void *node = widget_parent(widget); node; node = widget_parent(node)) {
            if (!overview_class(node, TACTICS_ROLE_PANEL_VTABLE)) {
                continue;
            }
            TacticsRoleBinding *binding = tactics_role_binding(node);
            if (binding && binding->button && binding->native_ready && tactics_role_panel(binding)) {
                return tactics_role_handle_event(node, ROLE_MODE, event, gamepad_toggle);
            }
            break;
        }
    }
    return NATIVE(WidgetEvent, 0xfde2b8)(widget, id, event);
}

static TacticsRoleBinding *tactics_role_bind_origin(void *panel) {
    // The stock evtg setter registers a weak widget reference at panel+0x370.
    // Read it after the setter and again on build/refresh, when the card's
    // parent chain and the skin's children are available.
    void *button;
    memcpy(&button, (const unsigned char *)panel + 0x370, sizeof button);
    TacticsRoleBinding *binding = tactics_role_binding(panel);
    if (binding && button && binding->button == button) {
        return binding;
    }
    TacticsRoleSource source;
    if (!tactics_role_origin(button, &source)) {
        if (binding) {
            binding->button = NULL;
            binding->native_ready = false;
        }
        return NULL;
    }
    if (!binding) {
        binding = calloc(1, sizeof *binding);
        if (!binding) {
            return NULL;
        }
        binding->panel = panel;
        binding->next = tactics_role_bindings;
        tactics_role_bindings = binding;
    }
    binding->button = button;
    binding->source = source;
    binding->native_ready = false;
    binding->rendered = false;
    binding->personal = false;
    binding->failed_save = false;
    TACTICS_ROLE_TRACE("origin panel=%p button=%p pitch=%s owner=%p team=%u tactic=%u slot=%u position=%08x player=%u roles=%zu read_only=%d\n",
                       panel, button, source.pitch == LEFT_PITCH ? "pitc" : "fmP2",
                       source.owner, source.key.team, source.key.tactic, source.key.slot,
                       source.key.position, source.player, source.menu.count,
                       !right_editable || source.team != right_team);
    return binding;
}

static bool tactics_role_property(void *panel, uint32_t id, const Value *value) {
    const bool handled = NATIVE(WidgetProperty, 0x8e4a54)(panel, id, value);
    if (id == ROLE_SOURCE) {
        TACTICS_ROLE_TRACE("origin property=evtg panel=%p id=%08x tag=%u handled=%d\n",
                           panel, widget_id(panel), value ? NATIVE(ValueType, 0x4320a24)(value) : 0,
                           handled);
        tactics_role_bind_origin(panel);
    }
    return handled;
}

static bool tactics_role_properties(void *properties, uint32_t id, const Value *value) {
    // The popup factory applies its property record through this subobject.
    return tactics_role_property((unsigned char *)properties - 0x38, id, value);
}

static void tactics_role_forget_widgets(TacticsRoleBinding *binding) {
    binding->widgets_ready = false;
    binding->rendered = false;
    binding->visible_rows = 0;
    binding->selected_row = -1;
    memset(binding->row_cells, 0, sizeof binding->row_cells);
    memset(binding->row_buttons, 0, sizeof binding->row_buttons);
    memset(binding->row_highlights, 0, sizeof binding->row_highlights);
    memset(binding->row_stars, 0, sizeof binding->row_stars);
    memset(binding->row_text, 0, sizeof binding->row_text);
}

static void tactics_role_build(void *panel) {
    TacticsRoleBinding *binding = tactics_role_bind_origin(panel);
    const bool owned = binding && binding->native_ready;
    const bool rebuilding = binding && binding->building;
    if (binding) {
        binding->building = true;
    }
    // The stock build resets the native role through 0x8e5084 and creates duties.
    if (!owned) {
        NATIVE(WidgetRefresh, 0x8e4db4)(panel);
    }
    binding = tactics_role_bind_origin(panel);
    if (binding) {
        binding->building = rebuilding;
        tactics_role_forget_widgets(binding);
    }
    if (binding && binding->native_ready && tactics_role_panel(binding)) {
        tactics_role_render(binding);
    }
}

static void tactics_role_refresh(void *panel, const Value *object, const Value *change) {
    TacticsRoleBinding *binding = tactics_role_bind_origin(panel);
    if (binding && (binding->building || binding->rendering)) {
        return;
    }
    if (!binding || !binding->native_ready) {
        if (binding) {
            binding->building = true;
        }
        NATIVE(OverviewRefresh, 0x8e5a10)(panel, object, change);
        binding = tactics_role_binding(panel);
        if (binding) {
            binding->building = false;
            tactics_role_forget_widgets(binding);
        }
    }
    if (binding && binding->button && tactics_role_panel(binding)) {
        if (!binding->native_ready) {
            void *owner;
            uint32_t position;
            int8_t slot;
            memcpy(&owner, (const unsigned char *)panel + 0x3d0, sizeof owner);
            memcpy(&position, (const unsigned char *)panel + 0x300, sizeof position);
            memcpy(&slot, (const unsigned char *)panel + 0x320, sizeof slot);
            binding->native_ready = true;
            TACTICS_ROLE_TRACE("origin native_context owner_match=%d position=%08x position_match=%d slot=%d\n",
                               owner == binding->source.owner, position,
                               position == binding->source.key.position, slot);
        }
        tactics_role_render(binding);
    }
}

static bool tactics_role_event(void *panel, uint32_t event_id, Fm24CompareEvent *event) {
    const bool handled = tactics_role_handle_event(panel, event_id, event, false);
    if (event_id == FOURCC('n','e','w',' ')) {
        // The factory sends new after applying the entire popup property record.
        // Stock atfr can dispatch its refresh before the later evtg property.
        TacticsRoleBinding *binding = tactics_role_bind_origin(panel);
        if (binding && !binding->native_ready) {
            tactics_role_refresh(panel, NULL, NULL);
        }
    }
    return handled;
}

static void tactics_role_unbind(void *panel) {
    for (TacticsRoleBinding **link = &tactics_role_bindings; *link; link = &(*link)->next) {
        if ((*link)->panel == panel) {
            TacticsRoleBinding *binding = *link;
            *link = binding->next;
            free(binding);
            break;
        }
    }
}

static void tactics_role_destroy(void *panel) {
    tactics_role_unbind(panel);
    NATIVE(WidgetRefresh, 0x9378bc)(panel);
}

static void tactics_role_delete(void *panel) {
    tactics_role_unbind(panel);
    NATIVE(WidgetRefresh, 0x9378c0)(panel);
}

static void tactics_role_button_unbind(void *button) {
    for (TacticsRoleBinding *binding = tactics_role_bindings; binding; binding = binding->next) {
        if (binding->button == button) {
            binding->button = NULL;
        }
    }
}

static void tactics_role_button_destroy(void *button) {
    tactics_role_button_unbind(button);
    NATIVE(WidgetRefresh, 0xfe268c)(button);
}

static void tactics_role_button_delete(void *button) {
    tactics_role_button_unbind(button);
    NATIVE(WidgetRefresh, 0xfe26b4)(button);
}

static void install_tactics_role_hooks(void) {
    const char *debug = getenv("FMPRO_TACTICS_ROLES_DEBUG");
    tactics_role_debug = debug && strcmp(debug, "1") == 0;
    const CallbackHook hooks[] = {
        {TACTICS_COMPARE_VTABLE + 0x210, TACTICS_COMPARE_REFRESH, (uintptr_t)tactics_compare_refresh},
        {TACTICS_ROLE_PANEL_VTABLE, 0x9378bc, (uintptr_t)tactics_role_destroy},
        {TACTICS_ROLE_PANEL_VTABLE + 0x08, 0x9378c0, (uintptr_t)tactics_role_delete},
        {TACTICS_ROLE_PANEL_VTABLE + 0x30, 0x8e78d8, (uintptr_t)tactics_role_event},
        {TACTICS_ROLE_PANEL_VTABLE + 0x80, 0x8e4a54, (uintptr_t)tactics_role_property},
        {TACTICS_ROLE_PANEL_PROPERTIES_VTABLE + 0x18, 0x8e4dac, (uintptr_t)tactics_role_properties},
        {TACTICS_ROLE_PANEL_VTABLE + 0x200, 0x8e4db4, (uintptr_t)tactics_role_build},
        {TACTICS_ROLE_PANEL_VTABLE + 0x210, 0x8e5a10, (uintptr_t)tactics_role_refresh},
        {TACTICS_ROLE_MODE_VTABLE + 0x30, 0xfde2b8, (uintptr_t)tactics_role_toggle_event},
        {TACTICS_ROLE_BUTTON_VTABLE, 0xfe268c, (uintptr_t)tactics_role_button_destroy},
        {TACTICS_ROLE_BUTTON_VTABLE + 0x08, 0xfe26b4, (uintptr_t)tactics_role_button_delete},
        // Both editable phase widgets use PITCH_WITH_TACTICS.
        {LEFT_PITCH_BASE_VTABLE + 0x228, 0x8cca60, (uintptr_t)tactics_pitch_card_geometry},
    };
    if (install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "tactics roles")) {
        tactics_role_hooks_ready = true;
        install_tactics_pi_hooks();
        fputs("[FMPro] FM24 tactics roles loaded\n", stderr);
    }
}
