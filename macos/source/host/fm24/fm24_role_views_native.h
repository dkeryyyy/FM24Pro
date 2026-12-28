/* FM24 24.4.2 arm64. Scoped roster, comparison and list views.
 * No pointers to recycled table cells or comparison pages are kept. */
#include "fm24_phase_role_map.h"

enum {
    ROSTER_LIST = 0x4ffb330, ROSTER_STARS = 0x50790b0,
    ROSTER_LIST_ID = FOURCC('p','l','t','b'),
    PLAYER_COMPARISON = 0x4fdc000,
    COMPARE_ATTRIBUTES = FOURCC('a','t','t','r'),
    COMPARE_POPUP = FOURCC('f','m','C','R'),
    COMPARE_CHOOSE = FOURCC('f','m','C','S'),
    COMPARE_SELECTION = FOURCC('f','m','C','v'),
    COMPARE_CLEAR = TRAINING_ROLE_TOKENS + 1,
};
static bool roster_ready, roster_rendering, comparison_ready;

typedef struct {
    TacticsRolePitch pitch;
    int32_t starters[FM24_ROLE_STARTERS];
} RosterView;

static bool roster_view(void *list, RosterView *view) {
    if (!roster_ready || !overview_class(list, ROSTER_LIST) || widget_id(list) != ROSTER_LIST_ID ||
        !tactics_roles_pitches[0] || !tactics_roles_current() || !tactics_roles_same_career()) return false;
    void *squad = widget_parent(list);
    while (squad && widget_id(squad) != FOURCC('t','e','s','A')) squad = widget_parent(squad);
    if (!overview_class(squad, inmatch_active ? 0x4f9d348 : 0x501aa28)) return false;
    void *left = live_left_pitch(overview_for(squad));
    if (left != tactics_roles_pitches[0] || pitch_tactic(left) != tactics_roles_pitch_owners[0] ||
        !tactics_role_pitch_state(left, LEFT_PITCH, tactics_roles_primary_index, &view->pitch) ||
        view->pitch.team != right_team || match_owner(view->pitch.owner) != inmatch_active) return false;
    for (int i = 0; i < FM24_ROLE_STARTERS; ++i)
        view->starters[i] = native_starter(view->pitch.owner, i);
    return true;
}

static int roster_slot(const RosterView *view, const unsigned char *button) {
    // fe02a0/fe0300 decode objt. fe0744 writes posn only on the pitch
    // branch. fe0a70 sets the sub number instead for SuIx rows.
    if (!overview_class(button, TACTICS_ROLE_FULL_BUTTON_VTABLE) || button[0x7bc] != 0xff ||
        !phase_u32(button, 0x7b8)) return -1;
    uint32_t ref = overview_player_reference((const Value *)(button + 0x798));
    return ref ? fm24_roster_slot(view->starters, view->pitch.positions,
                                  ref & 0x7fffff, phase_u32(button, 0x7b8)) : -1;
}

static void *roster_list_for(void *button) {
    for (void *p = widget_parent(button); p; p = widget_parent(p))
        if (overview_class(p, ROSTER_LIST)) return p;
    return NULL;
}

static bool roster_role_origin(void *button, TacticsRoleSource *source) {
    // fe07d0 chooses role_duty_selector_panel and fe0908 passes this
    // full button as evtg. Resolve the live left card again on every click.
    RosterView view;
    if (!roster_ready || !roster_view(roster_list_for(button), &view)) return false;
    const int slot = roster_slot(&view, button);
    return slot >= 0 && tactics_pi_source(view.pitch.owner, slot, false, source) &&
        source->pitch == LEFT_PITCH && source->player && source->player != UINT32_MAX;
}

static void roster_text(void *button, const char *name) {
    // The full button draws the position separately (+8b8). Both the
    // normal and narrow text paths have a second line for the FM24 duty.
    const uint32_t keys[] = {ROLE_TEXT, FOURCC('a','t','x','t'),
                             FOURCC('S','T','e','x'), FOURCC('a','s','A','t')};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i)
        tactics_role_text_if_changed(button, keys[i], i < 2 ? name : "");
}

static void roster_render(const RosterView *view, void *button, unsigned char *stars) {
    const int slot = roster_slot(view, button);
    if (slot < 0) return;
    TacticsRoleSource source = {.pitch = LEFT_PITCH};
    tactics_role_slot_source(&source, LEFT_PITCH, &view->pitch, slot);
    if (!source.player || source.player == UINT32_MAX) return;
    uint64_t instructions;
    const Fm27PositionRole *choice = tactics_role_saved(&source, source.player, &instructions);
    if (!choice) return;
    roster_text(button, fm27_roles[choice->role_index].name.chinese);
    // PRPr is optional and independently rebound. Never write a rating to
    // a different person's cell, or force a hidden/unknown rating visible.
    if (!overview_class(stars, ROSTER_STARS) || NATIVE(WidgetHidden, 0x2ec1ec4)(stars, false) ||
        (stars[0x3a0] == 0xff && stars[0x3a1] == 0xff) ||
        overview_player_reference((const Value *)(stars + 0x770)) !=
            (FM24_COMPARE_PERSON_TYPE | (uint32_t)view->starters[slot])) return;
    TacticsRoleView rating = {.menu = {.count = 1, .rows = {choice}}};
    tactics_role_view_ratings(&source, &rating);
    if (rating.stars_ready && memcmp(stars + 0x3a0, &rating.stars[0], sizeof rating.stars[0]))
        overview_write_stars(stars, rating.stars[0]);
}

typedef int32_t (*RosterColumn)(void *, uint32_t, bool);
static void roster_sync(void *list) {
    RosterView view;
    if (roster_rendering || !roster_view(list, &view)) return;
    roster_rendering = true;
    // pltb is a list controller. Its typed link at +1a8 resolves the
    // inner TABLE (2d0b014). Look up columns after sorting/customisation.
    unsigned char *link = (unsigned char *)list + 0x1a8;
    if (NATIVE(WidgetLinkResolve, 0x2ec7fe8)(link, list, false)) {
        void *table = phase_ptr(link, 0);
        const RosterColumn column = NATIVE(RosterColumn, 0x2db42e4);
        int role = inmatch_active ? column(table, FOURCC('T','P','R','M'), true) : -1;
        if (role < 0) role = column(table, TACTIC_SLOT_ROLE, true);
        const int stars = column(table, FOURCC('P','R','P','r'), true);
        const int fixed = overview_fixed_rows(table);
        if (role >= 0 && fixed >= 0 && phase_ptr(table, 0x6c8)) {
            const size_t rows = NATIVE(OverviewTableRowCount, 0x2db41b4)(table);
            const GetOverviewCell cell = NATIVE(GetOverviewCell, 0x2db6f50);
            for (size_t i = (size_t)fixed; i < rows; ++i) {
                int row = (int)(i - fixed);
                roster_render(&view, cell(table, role, row), stars < 0 ? NULL : cell(table, stars, row));
            }
        }
    }
    roster_rendering = false;
}

static void roster_sync_pitch(void *pitch) {
    if (!roster_ready || !pitch || pitch != tactics_roles_pitches[0]) return;
    void *overview = overview_for(pitch);
    void *squad = find_descendant(overview, FOURCC('t','e','s','A'));
    roster_sync(find_descendant(squad, ROSTER_LIST_ID));
    // The compact match overview can contain a second tesA inside siPN.
    if (inmatch_active) {
        void *side = find_descendant(overview, FOURCC('s','i','P','N'));
        void *other = find_descendant(side, FOURCC('t','e','s','A'));
        if (other != squad) roster_sync(find_descendant(other, ROSTER_LIST_ID));
    }
}

static void roster_button_refresh(void *button) {
    NATIVE(WidgetRefresh, 0xfdbe20)(button);
    RosterView view;
    if (!roster_rendering && roster_view(roster_list_for(button), &view)) {
        roster_rendering = true;
        roster_render(&view, button, NULL);
        roster_rendering = false;
    }
}

static bool roster_refresh(void *list) {
    bool result = NATIVE(TacticPredicate, 0x2d0ad8c)(list);
    if (result) roster_sync(list);
    return result;
}

static void roster_changed(void *list, const Value *object, const Value *change) {
    NATIVE(OverviewRefresh, 0x2d0b798)(list, object, change);
    roster_sync(list);
}

static void roster_button_destroy(void *button) {
    tactics_role_button_unbind(button);
    NATIVE(WidgetRefresh, 0xfdb954)(button);
}

static void roster_button_delete(void *button) {
    tactics_role_button_unbind(button);
    NATIVE(WidgetRefresh, 0xfdb968)(button);
}

/* Comparison-only controls. A tab belongs to its widget, never to a global
 * "current player". Read the radio's published valu on native refresh. */
enum {
    COMPARE_PITCH = 0x5096928, COMPARE_POSITIONS = 0x4feba98,
    COMPARE_TEAM_STARS = 0x509bd18, COMPARE_RADIO = 0x519a600,
    COMPARE_PHASE = FOURCC('f','m','C','p'),
    COMPARE_REPORT_TABLE = FOURCC('c','a','l','L'),
};
static bool comparison_rows_ready;

static void *comparison_tabs(void *panel, char scope) {
    void *tabs = find_descendant(panel, FOURCC('f','m',scope,'T'));
    return overview_class(find_descendant(tabs, FOURCC('f','m','i','P')), COMPARE_RADIO) &&
           overview_class(find_descendant(tabs, FOURCC('f','m','o','P')), COMPARE_RADIO) ? tabs : NULL;
}

static Fm27RolePhase comparison_phase(void *tabs) {
    void *radio = find_descendant(tabs, FOURCC('f','m','o','P'));
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    const bool oop = radio && METHOD(WidgetGetProperty, radio, 0x88)(radio, DISPLAY_VALUE, &value) &&
                     NATIVE(OverviewValueBool, 0x4320834)(&value);
    destroy_value(&value);
    return oop ? FM27_OUT_OF_POSSESSION : FM27_IN_POSSESSION;
}

static bool comparison_switch(uint32_t id, char scope, Fm27RolePhase *phase) {
    if (id != FOURCC('f','m',scope,'I') && id != FOURCC('f','m',scope,'O')) return false;
    *phase = id == FOURCC('f','m',scope,'I') ? FM27_IN_POSSESSION : FM27_OUT_OF_POSSESSION;
    return true;
}

/* The generic popup owns the selection token. Never pass a catalogue
 * index to atfr, which FM24 interprets as a native role/duty bitmask. */
static bool comparison_menu(TrainingMenuItem *root, Fm27RolePhase phase) {
    static const char *const groups[FM24_COMPARE_GROUPS] = {
        "门将", "中后卫", "边后卫与翼卫", "后腰", "中场与前腰", "边路", "前锋",
    };
    TrainingMenuItem *items[1 + FM24_COMPARE_GROUPS];
    items[0] = training_make_leaf("清除高亮", COMPARE_CHOOSE, COMPARE_CLEAR, 0, false);
    if (!items[0]) return false;
    size_t count = 1;
    for (int group = 0; group < FM24_COMPARE_GROUPS; ++group) {
        TrainingMenuItem *parent = training_make_group(FOURCC('f','C','G','0') + count);
        if (!parent) goto failed;
        items[count++] = parent;
        training_record_string(&parent->properties, TRAINING_TEXT, groups[group]);
        for (size_t i = 0; i < TRAINING_ROLE_TOKENS; ++i) {
            const Fm27Role *role = &fm27_roles[i];
            if (role->phase != phase || fm24_compare_role_group(i) != group) continue;
            TrainingMenuItem *leaf = training_make_leaf(role->name.chinese, COMPARE_CHOOSE,
                                                        training_role_token(role), 0, false);
            if (!leaf) goto failed;
            training_add_item(parent, leaf);
        }
    }
    training_replace_children(root, items, count, true);
    training_record_integer(&root->properties, COMPARE_PHASE, phase + 1);
    training_record_integer(&root->properties, COMPARE_SELECTION, COMPARE_CLEAR);
    return true;
failed:
    training_replace_children(root, items, count, false);
    return false;
}

static void *comparison_page(void *attributes) {
    if (!overview_class(attributes, TACTICS_COMPARE_VTABLE) ||
        widget_id(attributes) != COMPARE_ATTRIBUTES ||
        ((unsigned char *)attributes)[TACTICS_COMPARE_COMPACT]) return NULL;
    for (void *p = widget_parent(attributes); p; p = widget_parent(p))
        if (overview_class(p, PLAYER_COMPARISON)) return p;
    return NULL;
}

static void comparison_suppress(void *panel) {
    // The native tab/show code can reset skpa.hidn after +210. Its wrapper
    // stays hidden even between callbacks and keeps the widget link alive.
    tactics_role_hide(find_descendant(panel, FOURCC('f','m','N','A')), true);
    tactics_role_hide(find_descendant(panel, OVERVIEW_HIGHLIGHT_EVENT), true);
}

static void comparison_attributes(void *panel, uint32_t id, Fm24CompareEvent *event) {
    static bool writing;
    if (writing || !comparison_ready || !comparison_page(panel)) return;
    void *popup = find_descendant(panel, COMPARE_POPUP);
    void *tabs = comparison_tabs(panel, 'A');
    if (!tabs || !overview_class(popup, TRAINING_GENERIC_POPUP_VTABLE)) return;
    TrainingMenuItem *root = training_root(popup);
    if (!root) return;
    writing = true;
    uint32_t stored = training_unsigned(&root->properties, COMPARE_PHASE);
    Fm27RolePhase phase = stored == 2 ? FM27_OUT_OF_POSSESSION : FM27_IN_POSSESSION;
    const bool switching = comparison_switch(id, 'A', &phase);
    const bool rebuild = stored != (uint32_t)phase + 1;
    if (rebuild && !comparison_menu(root, phase)) {
        overview_sync_phase(tabs, stored == 2 ? FM27_OUT_OF_POSSESSION : FM27_IN_POSSESSION);
        writing = false;
        return;
    }
    uint32_t token = training_unsigned(&root->properties, COMPARE_SELECTION);
    const uint32_t choice = id == COMPARE_CHOOSE ? training_unsigned(event, TRAINING_CHOICE) : 0;
    const bool chosen = choice == COMPARE_CLEAR ||
        (choice && choice <= TRAINING_ROLE_TOKENS && fm27_roles[choice - 1].phase == phase);
    if (chosen) {
        token = choice;
        training_record_integer(&root->properties, COMPARE_SELECTION, choice);
    }
    const Fm27Role *role = token && token <= TRAINING_ROLE_TOKENS &&
        fm27_roles[token - 1].phase == phase ? &fm27_roles[token - 1] : NULL;
    comparison_suppress(panel);
    if (rebuild || switching || comparison_phase(tabs) != phase) overview_sync_phase(tabs, phase);
    set_slot_hidden(tabs, false);
    set_slot_hidden(popup, false);
    tactics_role_text_if_changed(popup, ROLE_TEXT, role ? role->name.chinese : "高亮显示角色的关键属性");
    if (chosen || (switching && rebuild)) {
        Value value;
        overview_make_highlights(&value, role ? role->hiPc : NULL, role ? role->hiPc_count : 0,
                                 role ? role->hiPa : NULL, role ? role->hiPa_count : 0);
        METHOD(WidgetProperty, panel, 0x80)(panel, OVERVIEW_HIGHLIGHTS, &value);
        destroy_value(&value);
    } else {
        tactics_compare_filter(panel, role, role ? role->hiPc : NULL, role ? role->hiPc_count : 0);
    }
    comparison_suppress(panel);
    writing = false;
}

static void comparison_prepare(void *panel) {
    comparison_attributes(panel, 0, NULL);
}

static void comparison_page_sync(void *page) {
    comparison_prepare(find_descendant(page, COMPARE_ATTRIBUTES));
}

static void comparison_refresh(void *page, const Value *object, const Value *change) {
    NATIVE(OverviewRefresh, 0x77c964)(page, object, change);
    comparison_page_sync(page);
}

typedef void (*ComparisonRebuild)(void *, uint32_t, uint64_t);
static void comparison_repeat(void *page) {
    // Replay the current selection exactly as 77d7f4..77d800 does.
    uint64_t role;
    memcpy(&role, (const unsigned char *)page + 0x730, sizeof role);
    NATIVE(ComparisonRebuild, 0x77c164)(page, phase_u32(page, 0x728), role);
}

// +250 selects AttC, PosC or repC and sets hidn/objL after the tab event.
typedef uintptr_t (*ComparisonShow)(void *, uint32_t);
static uintptr_t comparison_show(void *page, uint32_t show) {
    uintptr_t result = NATIVE(ComparisonShow, 0x77e850)(page, show);
    comparison_page_sync(page);
    // repC is conditional and may have been hidden during +210.
    if (comparison_rows_ready && show && phase_u32(page, 0x5a4) == FOURCC('r','e','p','C')) {
        void *report = find_descendant(page, FOURCC('r','e','p','C'));
        if (report && !NATIVE(WidgetHidden, 0x2ec1ec4)(report, false) && comparison_tabs(report, 'R'))
            comparison_repeat(page);
    }
    return result;
}

static bool comparison_event(void *widget, uint32_t id, Fm24CompareEvent *event) {
    const bool page = overview_class(widget, PLAYER_COMPARISON);
    const WidgetEvent original = NATIVE(WidgetEvent, page ? 0x77bc70 : 0x76a248);
    Fm27RolePhase phase;
    if (page && comparison_rows_ready && comparison_switch(id, 'R', &phase)) {
        void *tabs = comparison_tabs(widget, 'R');
        if (tabs) {
            if (comparison_phase(tabs) != phase) overview_sync_phase(tabs, phase);
            comparison_repeat(widget);
            return true;
        }
    }
    if (id == COMPARE_CHOOSE || comparison_switch(id, 'A', &phase)) {
        void *panel = page ? find_descendant(widget, COMPARE_ATTRIBUTES) : widget;
        if (comparison_page(panel)) {
            comparison_attributes(panel, id, event);
            return true;
        }
    }
    const bool handled = original(widget, id, event);
    if (page) comparison_page_sync(widget);
    else if (widget_id(widget) == COMPARE_ATTRIBUTES) comparison_prepare(widget);
    return handled;
}

static unsigned comparison_rank(void *panel, unsigned index, uint32_t mask, Fm27RolePhase phase,
                                Fm24OverviewRoleDisplay *display, Fm27StarRange *stars) {
    OverviewRatings ratings = {.position_rating = -1};
    if (!fm24_overview_role_position(phase, mask) ||
        !overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(panel, index)) ||
        !overview_display_ratings_at(panel, index, mask, &ratings, true)) return 0;
    *stars = ratings.report_stars;
    return fm24_compare_rank(display, phase, mask, ratings.attributes, ratings.positions,
                            ratings.position_rating, *stars);
}

static bool comparison_list(void *panel, unsigned index, uint32_t mask,
                            Fm27RolePhase phase, void *table, void *native) {
    static const uint32_t status[][4] = {
        {FOURCC('n','r','L','b'), FOURCC('a','r','b','s'), FOURCC('s','c','P','b'), FOURCC('p','o','o','l')},
        {FOURCC('n','L','b','c'), FOURCC('a','b','s','c'), FOURCC('s','P','b','c'), 0},
    };
    void *stock = find_descendant(native, index ? FOURCC('R','c','n','c') : FOURCC('R','c','o','n'));
    if (!overview_class(stock, OVERVIEW_ROLE_TABLE_VTABLE) || NATIVE(WidgetHidden, 0x2ec1ec4)(stock, false) ||
        !overview_class(table, OVERVIEW_ROLE_TABLE_VTABLE) || !phase_ptr(table, 0x6c8)) return false;
    for (size_t i = 0; i < 4 && status[index][i]; ++i) {
        void *message = find_descendant(panel, status[index][i]);
        if (!message || !NATIVE(WidgetHidden, 0x2ec1ec4)(message, false)) return false;
    }
    Fm24OverviewRoleDisplay display;
    Fm27StarRange opinion;
    unsigned reference = comparison_rank(panel, index, mask, phase, &display, &opinion);
    if (!reference) return false;
    for (int row = 0; row < OVERVIEW_ROLE_SLOTS; ++row) {
        const Fm27Role *role = fm24_overview_display_role(&display, row);
        Value hidden;
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&hidden, !role);
        NATIVE(SetTableRow, 0x2db6638)(table, row, HIDDEN, &hidden);
        destroy_value(&hidden);
        if (!role) continue;
        void *caption = NATIVE(GetOverviewCell, 0x2db6f50)(table, index, row);
        void *stars = NATIVE(GetOverviewCell, 0x2db6f50)(table, 1 - index, row);
        Fm27StarRange rating = fm24_report_stars(opinion, display.rows[row].score, reference);
        if (!caption || !overview_set_text(caption, ROLE_TEXT, role->name.chinese) ||
            !overview_set_stars(stars, true, rating)) return false;
    }
    return true;
}

// pwr1/2: PosS -> f83064 -> +1ac. pos1: PosS -> +230 (8181fc)
// writes +2e8 and invalidates PPPc for both bound objects (indices 0/1).
static void comparison_render(void *panel, uint32_t id) {
    const bool pitch = overview_class(panel, COMPARE_PITCH);
    if (pitch ? (widget_id(panel) != FOURCC('p','w','r','1') && widget_id(panel) != FOURCC('p','w','r','2'))
              : widget_id(panel) != FOURCC('p','o','s','1')) return;
    const char scope = pitch ? 'V' : 'P';
    void *tabs = comparison_tabs(panel, scope);
    if (!tabs) return;
    Fm27RolePhase phase;
    if (comparison_switch(id, scope, &phase)) {
        if (comparison_phase(tabs) != phase) overview_sync_phase(tabs, phase);
    } else phase = comparison_phase(tabs);
    const uint32_t mask = phase_u32(panel, pitch ? 0x1ac : NATIVE_POSITION_OFFSET);
    bool any = false;
    if (pitch) {
        void *native = find_descendant(panel, FOURCC('f','m','N','V'));
        void *stock = find_descendant(native, FOURCC('r','o','l','T'));
        void *best = find_descendant(panel, FOURCC('f','m','V','B'));
        Fm24OverviewRoleDisplay display;
        Fm27StarRange opinion;
        any = stock && best && !NATIVE(WidgetHidden, 0x2ec1ec4)(stock, false) &&
              comparison_rank(panel, 0, mask, phase, &display, &opinion) &&
              overview_set_text(best, ROLE_TEXT, display.rows[0].role->name.chinese);
        tactics_role_hide(best, !any);
        tactics_role_hide(native, any);
    } else {
        for (unsigned i = 0; i < 2; ++i) {
            char side = i ? 'R' : 'L';
            void *native = find_descendant(panel, FOURCC('f','m','N',side));
            void *table = find_descendant(panel, FOURCC('f','m','T',side));
            bool ready = comparison_list(panel, i, mask, phase, table, native);
            tactics_role_hide(table, !ready);
            tactics_role_hide(native, ready);
            any |= ready;
        }
    }
    set_slot_hidden(tabs, !any);
}

static void comparison_positions_refresh(void *panel, const Value *object, const Value *change) {
    NATIVE(OverviewRefresh, overview_class(panel, COMPARE_PITCH) ? 0xf83154 : 0x812544)(panel, object, change);
    comparison_render(panel, 0);
}

static bool comparison_positions_event(void *panel, uint32_t id, Fm24CompareEvent *event) {
    const bool pitch = overview_class(panel, COMPARE_PITCH);
    Fm27RolePhase phase;
    if (comparison_switch(id, pitch ? 'V' : 'P', &phase)) {
        comparison_render(panel, id);
        return true;
    }
    const bool handled = NATIVE(WidgetEvent, pitch ? 0xf82f84 : 0x817030)(panel, id, event);
    if (id == REPORT_POSITION_SELECT) comparison_render(panel, 0);
    return handled;
}

/* 391428: resolve a retained display entity through the current viewer's
 * object manager. calL rows carry paPE, not a panel object index. */
static __attribute__((naked, noinline)) void comparison_entity(uintptr_t function, void *manager,
        const OverviewObjectRef *ref, void **entity) {
    __asm__("mov x16, x0\n"
            "mov x0, x1\n"
            "mov x1, x2\n"
            "mov x8, x3\n"
            "br x16\n");
}

static void *comparison_row_entity(const void *opinion) {
    void *manager = phase_ptr((const void *)fm_image, 0x525e440);
    if (!manager) return NULL;
    Value person;
    NATIVE(ValueDefault, 0x431f7d4)(&person);
    void *entity = NULL;
    if (NATIVE(OverviewOpinionProperty, 0x38577c0)(opinion, FOURCC('p','a','P','E'), &person)) {
        OverviewObjectRef ref = {0};
        NATIVE(ValueDefault, 0x431f7d4)(&ref.context);
        NATIVE(DecodeOverviewRef, 0x35d197c)(&ref, &person);
        if ((ref.id >> 24) == 1 && person_index((int32_t)(ref.id & 0x7fffff)))
            comparison_entity(NATIVE(uintptr_t, 0x227060), manager, &ref, &entity);
        destroy_value(&ref.context);
    }
    destroy_value(&person);
    return entity;
}

typedef void (*ComparisonBuildRow)(void *, void **, const void *, int32_t, bool, int32_t *);
static uintptr_t comparison_original_row, comparison_original_rebuild;

typedef struct {
    void *page;
    uint32_t mask;
    Fm27RolePhase phase;
    size_t published;
} ComparisonReport;
static _Thread_local ComparisonReport *comparison_report;

static bool role_view_caption(void *label, const Fm27Role *role) {
    const char *name = role->name.chinese;
    if (!overview_set_text(label, ROLE_TEXT, name)) return false;
    overview_set_text(label, FOURCC('a','t','x','t'), name);
    overview_set_text(label, FOURCC('h','i','n','t'), name);
    return true;
}

// CLIENT_BASE_PERSON +20 ultimately reads a property cache (74970 ->
// a7bd8 -> 2b75f08). A calL opinion and a tiny viewer do not subscribe
// to PvaR. When the cache misses, ask the same public property provider
// FM uses for the active human. Only Ppsa and the display bounds of PvaR
// enter the scorer. Never use the third byte or a raw attribute accessor.
enum {
    VIEW_PERSON = 0x4f20ed8, VIEW_PERSON_PROPERTIES = 0x51e6fd0,
    LIST_VIEWER = 0x4f799a8, LIST_POSITION = 0x50a0120, LIST_PITCH = 0x5097888,
    SEARCH_TABLE = 0x4fd7578, SCOUT_SEARCH = 0x4fd8380,
    PERSON_SEARCH = 0x4fd7270, RECRUITMENT_FOCUSES = 0x4f7a2b0,
    CLIENT_LIST_TABLE = 0x4f788f8, SQUAD_PLANNER = 0x501a020,
    SCOUT_CENTRE = 0x5003f08, SCOUT_REPORTS = 0x4fed168, PROPERTY_VIEWER = 0x5186190,
    ROLE_TEXT_WIDGET = 0x519fb48, TEAM_SQUAD = 0x5019990, TEAM_PICKED = 0x50b2d48,
};
static bool scouting_card_ready, scouting_centre_ready;

static void *role_view_provider(void *entity) {
    if (!overview_class(entity, VIEW_PERSON) || !NATIVE(OverviewHuman, 0x35c5e3c)()) return NULL;
    // +68 resolves the borrowed property interface for this exact dref.
    void *provider = METHOD(PhaseUnary, entity, 0x68)(entity);
    return overview_class(provider, VIEW_PERSON_PROPERTIES) ? provider : NULL;
}

static bool role_view_ratings(void *entity, uint32_t mask, OverviewRatings *out) {
    if (!entity) return false;
    return overview_entity_ratings_from(entity, role_view_provider(entity), mask, out, true);
}

// PpsP (Pers) -> player/player positions indicator tiny. The identical
// Pbrs ID also occurs in other templates, including a Pbrc binding.
// Match the nearest list before walking up to its owning page. The
// recruitment meeting also uses rstb, but has no vwsT around it.
static void *list_role_scope(void *viewer) {
    for (void *list = widget_parent(viewer); list; list = widget_parent(list)) {
        const bool search = overview_class(list, SEARCH_TABLE);
        if (!search && !overview_class(list, CLIENT_LIST_TABLE)) continue;
        const uint32_t id = widget_id(list);
        void *parent = widget_parent(list);
        if (!parent) return NULL;
        if (search) {
            if (id != ROSTER_LIST_ID) return NULL;
            // ssht: shortlist overview (XML viewer) -> pspa -> pltb.
            bool shortlist = false;
            for (void *page = parent; page; page = widget_parent(page)) {
                if (overview_class(page, SCOUT_SEARCH)) return page;
                if (overview_class(page, PERSON_SEARCH))
                    shortlist = widget_id(page) == FOURCC('p','s','p','a');
                if (shortlist && overview_class(page, LIST_VIEWER)) return page;
            }
            return NULL;
        }
        if (scouting_centre_ready && id == FOURCC('s','c','e','t'))
            for (void *page = parent; page; page = widget_parent(page))
                if (overview_class(page, SCOUT_CENTRE)) return page;
        // tsov and rcfc share ACTIVE_RECRUITMENT_FOCUSES_PANEL (3b1120).
        const bool scouting =
            (id == FOURCC('s','c','e','t') && widget_id(parent) == FOURCC('r','s','T','B')) ||
            (id == FOURCC('r','s','t','b') && widget_id(parent) == FOURCC('v','w','s','T'));
        if (!scouting && id != ROSTER_LIST_ID) return NULL;
        for (void *page = parent; page; page = widget_parent(page))
            if (overview_class(page, scouting ? RECRUITMENT_FOCUSES : SQUAD_PLANNER)) return page;
        return NULL;
    }
    return NULL;
}

static bool role_placeholder(const char *text) {
    return !text || !*text || !strcmp(text, "-") || !strcmp(text, "–") || !strcmp(text, "—") ||
           !strcmp(text, "?") || !strcmp(text, "未知") || !strcmp(text, "Unknown");
}

// 1059678 / fd683c return the values already bound to the two labels.
// On zero, 10592e4 leaves the previous valu cached and 1059408 writes
// only text (translation 227378). Never carry a recycled caption or hint
// over to that placeholder, even when the entity cache misses.
static uint64_t list_display_role(void *label, void *entity) {
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    const WidgetGetProperty get = METHOD(WidgetGetProperty, label, 0x88);
    uint64_t role = 0;
    bool empty = false;
    if (get(label, ROLE_TEXT, &value) && NATIVE(RoleValueBool, 0x4320ca8)(&value)) {
        const char *text = NATIVE(RoleStringChars, 0x42a4220)(&value.storage[1]);
        empty = role_placeholder(text);
        if (!empty && get(label, DISPLAY_VALUE, &value)) {
            // 10591e0..1059228 accepts both scalar and wrapped label values.
            const void *record = property_record(&value);
            const Value *bit = record ? record_property(record, FOURCC('T','P','d','t')) : &value;
            if (!bit) bit = record_property(record, FOURCC('T','P','r','l'));
            role = bit ? NATIVE(ValueUInt64, 0x4320944)(bit) : 0;
            if (entity && METHOD(OverviewEntityProperty, entity, 0x20)(entity, FOURCC('P','b','r','s'), &value)) {
                const uint64_t current = NATIVE(ValueUInt64, 0x4320944)(&value);
                if (current != role) role = 0;
                empty = !current;
            }
        }
    }
    destroy_value(&value);
    if (empty) {
        overview_set_text(label, FOURCC('a','t','x','t'), "");
        overview_set_text(label, FOURCC('h','i','n','t'), "");
    }
    return role;
}

static uint32_t list_display_positions(void *label) {
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    uint32_t mask = 0;
    if (METHOD(WidgetGetProperty, label, 0x88)(label, DISPLAY_VALUE, &value)) {
        const void *record = property_record(&value);
        if (record) {
            const Value *position = record_property(record, FOURCC('P','p','o','s'));
            if (!position) position = record_property(record, FM24_COMPARE_POSITION);
            mask = property_tag(position);
        } else mask = property_tag(&value);
    }
    destroy_value(&value);
    return mask;
}

// Input is the public role bit, never an ordinal, rating or player object.
// Preserve shared FM24/FM27 IP bits. Resolve retired roles and ambiguous
// lines from the white position label only (DL/R, DM, MC, AM, ST).
static const Fm27Role *list_public_role(uint32_t positions, uint64_t role) {
    if (role & ~(PE_ROLE_BITS | PE_DUTY_BITS)) return NULL;
    role &= PE_ROLE_BITS;
    if (!role || (role & (role - 1))) return NULL;
    unsigned bit = (unsigned)__builtin_ctzll(role);
    switch (bit) {
        case 15: case 39: bit = (positions & 128) ? 15 : 57; break;
        case 47: bit = 56; break;  // Mezzala -> Channel Midfielder
        case 17: bit = (positions & (8192 | 1024)) ? 17 : 43; break;
        case 20: bit = 11; break;  // Complete Forward
        case 28: case 33: bit = (positions & 128) ? 4 : 5; break;
        case 30: bit = 6; break;
        case 32: bit = (positions & 8192) ? 32 : (positions & 16384) ? 10 : 43; break;
        case 36: bit = 2; break;
        case 37: bit = 17; break;
        case 38: bit = (positions & (32 | 64)) ? 38 : 3; break;
        case 42: bit = 45; break;
        case 50: bit = 16; break; // Segundo Volante -> Box-to-Box Midfielder
    }
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i)
        if (fm27_roles[i].phase == FM27_IN_POSSESSION && fm27_roles[i].role_id == (UINT64_C(1) << bit))
            return &fm27_roles[i];
    return NULL;
}

static bool list_no_knowledge(void *entity) {
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    const bool none = METHOD(OverviewEntityProperty, entity, 0x20)(entity, FOURCC('P','s','K','L'), &value) &&
                      NATIVE(OverviewValueByte, 0x4320848)(&value) <= 0;
    destroy_value(&value);
    return none;
}

static const Fm27Role *display_best_role(void *entity, uint32_t positions, uint64_t native, bool require_complete) {
    const Fm27Role *fallback = list_public_role(positions, native);
    if (!fallback) return NULL;
    if (!entity || list_no_knowledge(entity)) return fallback;
    void *provider = role_view_provider(entity);
    OverviewRatings ratings = {.position_rating = -1};
    // A single visible position wins. For a multi-position label use
    // the strongest position in the same display list as the profile.
    const uint32_t single = positions && !(positions & (positions - 1)) &&
        fm24_overview_role_position(FM27_IN_POSSESSION, positions) ? positions : 0;
    const uint32_t mask = overview_display_positions(entity, provider, single, &ratings);
    if (!mask || ratings.position_rating <= 0 || !overview_has_position_rating(&ratings) ||
        (require_complete && !ratings.complete_positions) ||
        !overview_entity_ratings_from(entity, provider, mask, &ratings, true) ||
        (require_complete && memchr(ratings.attributes, 0, sizeof ratings.attributes))) return fallback;
    const Fm27RolePosition *position = fm24_overview_role_position(FM27_IN_POSSESSION, mask);
    unsigned best = 0;
    const Fm27Role *result = fallback;
    for (size_t i = 0; position && i < position->two_centre_backs.count; ++i) {
        const Fm27Role *candidate = fm24_overview_role_at(position, i);
        const unsigned score = fm27_role_suitability(candidate, ratings.attributes, mask,
                                                     ratings.positions, ratings.position_rating);
        if (score > best) {
            result = candidate;
            best = score;
        }
    }
    return result;
}

static const Fm27Role *list_best_role(void *entity, uint32_t positions, uint64_t native) {
    return display_best_role(entity, positions, native, false);
}

static void list_role_refresh(void *viewer, const Value *object, const Value *change) {
    // 2d18584 applies object_property bindings before calling +210.
    NATIVE(OverviewRefresh, 0x3e4438)(viewer, object, change);
    if (!overview_class(viewer, LIST_VIEWER)) return;
    void *page = list_role_scope(viewer);
    if (!page) return;
    void *label = find_descendant(viewer, FOURCC('P','b','r','s'));
    void *position = find_descendant(viewer, FOURCC('P','P','o','s'));
    void *pitch = find_descendant(viewer, FOURCC('p','p','i','p'));
    // In the Pbrc variant ppip is wrapped in a separate column.
    if (!overview_class(label, ROLE_LABEL_VTABLE) || !overview_class(position, LIST_POSITION) ||
        !overview_class(pitch, LIST_PITCH) || widget_parent(pitch) != widget_parent(widget_parent(label)) ||
        widget_parent(label) != widget_parent(position) || NATIVE(WidgetHidden, 0x2ec1ec4)(label, false))
        return;
    const uint32_t ref = overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(viewer, 0));
    if (!ref || ref != overview_player_reference(object)) return;
    void *entity = NULL;
    overview_player_entity(NATIVE(uintptr_t, 0x391428), viewer, &entity);
    const uint64_t native = list_display_role(label, entity);
    const Fm27Role *role = native ? display_best_role(entity, list_display_positions(position), native,
                                                     overview_class(page, SCOUT_CENTRE)) : NULL;
    if (entity) METHOD(WidgetRefresh, entity, 0x40)(entity);
    if (role) role_view_caption(label, role);
}

// team/team squad.xml. Stop at the nearest list and exclude tactics (tesA).
static void *squad_picked_list(void *button) {
    if (!overview_class(button, TEAM_PICKED)) return NULL;
    void *list = roster_list_for(button);
    void *owner = widget_parent(list);
    if (!owner || widget_id(list) != ROSTER_LIST_ID || widget_id(owner) != FOURCC('p','t','c','t')) return NULL;
    for (; owner; owner = widget_parent(owner)) {
        if (overview_class(owner, TEAM_SQUAD)) return list;
        if (widget_id(owner) == FOURCC('t','e','s','A')) break;
    }
    return NULL;
}

static void squad_open_menu(void *button, bool alternate) {
    if (!squad_picked_list(button)) NATIVE(TrainingOpenMenu, 0x2e65754)(button, alternate);
}

// PtsL is the column ID, not the generated widget's ID. Resolve the live
// cell so sorting, column moves and recycled widgets need no cached state.
static bool squad_secondary_icon(void *button, unsigned icon) {
    if (icon != 1) return false;
    void *list = squad_picked_list(button);
    if (!list) return false;
    void *table = NATIVE(PhaseUnary, 0x2d10964)(list);
    if (!phase_ptr(table, 0x6c8)) return false;
    const int col = NATIVE(RosterColumn, 0x2db42e4)(table, FOURCC('P','t','s','L'), true);
    const int fixed = overview_fixed_rows(table);
    if (col < 0 || fixed < 0) return false;
    const size_t rows = NATIVE(OverviewTableRowCount, 0x2db41b4)(table);
    const GetOverviewCell cell = NATIVE(GetOverviewCell, 0x2db6f50);
    for (size_t i = (size_t)fixed; i < rows; ++i)
        if (cell(table, col, (int32_t)(i - fixed)) == button) return true;
    return false;
}

// POPUP_BUTTON supplies icons/16px/down for index 1 (+1f0) and can
// re-enable sice on appearance changes. Suppress only its draw (+1e8)
// and width (+208). At 2e3aaa4 zero skips the entire text inset, spacing
// included, even if space is reserved for a disabled icon.
typedef void (*SquadDrawIcon)(void *, void *, unsigned);
typedef float (*SquadIconWidth)(void *, unsigned);
static void squad_draw_icon(void *button, void *context, unsigned icon) {
    if (!squad_secondary_icon(button, icon))
        NATIVE(SquadDrawIcon, 0x2e39814)(button, context, icon);
}

static float squad_icon_width(void *button, unsigned icon) {
    return squad_secondary_icon(button, icon) ? 0.0f : NATIVE(SquadIconWidth, 0x2e3be80)(button, icon);
}

// nRec -> player scout reports analysis subpanel -> riAP/ppos.
// Recruitment meetings can embed the very same inbox outside tssc.
static bool scouting_card_scope(void *panel) {
    if (!scouting_card_ready || !overview_class(panel, PLAYER_POSITIONS_VTABLE) ||
        widget_id(panel) != FOURCC('p','p','o','s')) return false;
    void *parent = widget_parent(panel);
    if (!parent || widget_id(parent) != FOURCC('r','i','A','P')) return false;
    bool report = false, card = false;
    for (void *p = widget_parent(parent); p; p = widget_parent(p)) {
        if (overview_class(p, SCOUT_REPORTS)) report = widget_id(p) == FOURCC('s','C','S','B');
        if (overview_class(p, PROPERTY_VIEWER)) card = report && widget_id(p) == FOURCC('n','R','e','c');
        if (overview_class(p, SCOUT_CENTRE)) return card;
    }
    return false;
}

static bool public_role_caption(void *label) {
    if (!label || NATIVE(WidgetHidden, 0x2ec1ec4)(label, false)) return false;
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    bool visible = METHOD(WidgetGetProperty, label, 0x88)(label, ROLE_TEXT, &value) &&
                   NATIVE(RoleValueBool, 0x4320ca8)(&value);
    if (visible) visible = !role_placeholder(NATIVE(RoleStringChars, 0x42a4220)(&value.storage[1]));
    destroy_value(&value);
    return visible;
}

static const Fm27Role *card_best_role(void *entity, uint32_t mask, const Value *bit) {
    const Fm27RolePosition *position = fm24_overview_role_position(FM27_IN_POSSESSION, mask);
    if (!position || !bit) return NULL;
    return display_best_role(entity, position->position_mask, NATIVE(ValueUInt64, 0x4320944)(bit), true);
}

static void scouting_card_render(void *panel) {
    void *label = find_descendant(panel, FOURCC('r','o','L','1'));
    void *hint = find_descendant(panel, FOURCC('h','n','t','1'));
    const uint32_t mask = phase_u32(panel, NATIVE_POSITION_OFFSET);
    if (!overview_class(label, ROLE_TEXT_WIDGET) || !overview_class(hint, OVERVIEW_HINT_VTABLE) ||
        !public_role_caption(label)) return;
    void *entity = NULL;
    overview_player_entity(NATIVE(uintptr_t, 0x391428), panel, &entity);
    if (!entity) return;
    const Value *bit = record_property(overview_first_report_row(entity), FOURCC('p','a','r','o'));
    const Fm27Role *role = card_best_role(entity, mask, bit);
    METHOD(WidgetRefresh, entity, 0x40)(entity);
    if (role && overview_set_text(label, ROLE_TEXT, role->name.chinese)) overview_set_role_hint(hint, role);
}

// f65db4 selects player/player overview popup panel. 80e3b4..80e714
// pairs Pbpc/Pbrc/Pbdc or Pbps/Pbrs/Pbds in the bound person's record.
// Never obtain an unpublished role from the fallback property provider.
static void hover_role_refresh(void *panel, const Value *object, const Value *change) {
    NATIVE(OverviewRefresh, 0x80e2e0)(panel, object, change);
    if (!overview_class(panel, PLAYER_OVERVIEW_VTABLE)) return;
    void *area = find_descendant(panel, FOURCC('P','o','R','l'));
    if (!area || widget_parent(area) != panel || NATIVE(WidgetHidden, 0x2ec1ec4)(area, false)) return;
    void *position = find_descendant(area, FOURCC('P','U','b','p'));
    void *label = find_descendant(area, FOURCC('P','U','r','l'));
    void *duty = find_descendant(area, FOURCC('P','U','d','l'));
    // sitoolkit/classes/label.xml derives both rows from TEXT.
    if (!overview_class(position, LIST_POSITION) || !overview_class(label, ROLE_TEXT_WIDGET) ||
        !overview_class(duty, ROLE_TEXT_WIDGET) || widget_parent(label) != widget_parent(duty) ||
        !public_role_caption(label)) return;
    const uint32_t ref = overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(panel, 0));
    if (!ref || ref != overview_player_reference(object)) return;
    void *entity = NULL;
    overview_player_entity(NATIVE(uintptr_t, 0x391428), panel, &entity);
    if (!entity) return;
    const void *record = (const unsigned char *)entity + 8;
    const bool coach = property_tag(record_property(record, FOURCC('P','b','p','c'))) != 0;
    const Value *bit = record_property(record, coach ? FOURCC('P','b','r','c') : FOURCC('P','b','r','s'));
    const Fm27Role *role = card_best_role(entity, list_display_positions(position), bit);
    METHOD(WidgetRefresh, entity, 0x40)(entity);
    if (role && overview_set_text(label, ROLE_TEXT, role->name.chinese))
        overview_set_text(duty, ROLE_TEXT, "有球最佳");
}

// 77c164 clears calL before building it. Decorate only the two cells FM
// just wrote at 780bf4/780ca0. Rank, person links, warnings, colours,
// selection, scrolling and all incomplete rows remain native.
static bool comparison_publish(const ComparisonReport *report, void *table,
                               const void *opinion, int32_t index) {
    if (!opinion || index < 0 || !overview_class(table, OVERVIEW_ROLE_TABLE_VTABLE) ||
        widget_id(table) != COMPARE_REPORT_TABLE || !phase_ptr(table, 0x6c8)) return false;
    void *label = NATIVE(GetOverviewCell, 0x2db6f50)(table, 2, index);
    unsigned char *stars = NATIVE(GetOverviewCell, 0x2db6f50)(table, 3, index);
    if (!overview_class(label, ROLE_LABEL_VTABLE) || !overview_class(stars, COMPARE_TEAM_STARS) ||
        NATIVE(WidgetHidden, 0x2ec1ec4)(stars, false) || NATIVE(WidgetHidden, 0x2ec1ec4)(label, false))
        return false;
    OverviewRatings ratings = {.position_rating = -1};
    memcpy(&ratings.report_stars, stars + 0x3a0, sizeof ratings.report_stars);
    if (!fm24_report_stars_known(ratings.report_stars)) return false;
    void *entity = comparison_row_entity(opinion);
    if (!entity) return false;
    const bool known = role_view_ratings(entity, report->mask, &ratings);
    METHOD(WidgetRefresh, entity, 0x40)(entity);
    if (!known) return false;
    Fm24OverviewRoleDisplay display;
    unsigned reference = fm24_compare_rank(&display, report->phase, report->mask, ratings.attributes,
                                          ratings.positions, ratings.position_rating, ratings.report_stars);
    if (!reference) return false;
    const Fm24OverviewRoleRow best = display.rows[0];
    const Fm27StarRange range = fm24_report_stars(ratings.report_stars, best.score, reference);
    if (!role_view_caption(label, best.role)) return false;
    if (memcmp(&range, &ratings.report_stars, sizeof range)) overview_write_stars(stars, range);
    return true;
}

static void comparison_build_row(void *page, void **link, const void *opinion, int32_t row,
                                 bool second, int32_t *selected) {
    ((ComparisonBuildRow)comparison_original_row)(page, link, opinion, row, second, selected);
    ComparisonReport *report = comparison_report;
    if (report && report->page == page && link && comparison_publish(report, *link, opinion, row))
        ++report->published;
}

static void comparison_rebuild(void *page, uint32_t mask, uint64_t role) {
    ComparisonReport *outer = comparison_report;
    void *tabs = comparison_rows_ready && overview_class(page, PLAYER_COMPARISON) ?
        comparison_tabs(page, 'R') : NULL;
    ComparisonReport current = {.page = page, .mask = mask};
    if (tabs) current.phase = comparison_phase(tabs);
    comparison_report = tabs && fm24_overview_role_position(current.phase, mask) ? &current : NULL;
    ((ComparisonRebuild)comparison_original_rebuild)(page, mask, role);
    comparison_report = outer;
    if (tabs) {
        set_slot_hidden(tabs, current.published == 0);
        if (overview_debug) fprintf(stderr, "[FMPro] calL mask=%x phase=%u published=%zu\n", mask, current.phase, current.published);
    }
}

// Fingerprint every instruction of the new entry points, in addition
// to the individual dependency/ABI checks below. End addresses are exclusive.
static bool comparison_body(uint32_t begin, uint32_t end, uint64_t expected) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (uint32_t pc = begin; pc < end; pc += 4)
        hash = (hash ^ phase_u32((const void *)fm_image, pc)) * UINT64_C(1099511628211);
    if (hash == expected) return true;
    fprintf(stderr, "[FMPro] role view skipped: ARM64 body 0x%x..0x%x changed\n", begin, end);
    return false;
}

#include "fm24_planner_native.h"

static void install_role_views(void) {
    // clic -> +170 -> +220. Keep the menu guard independent of icon support.
    const Fm24Arm64Slot squad_slot = {TEAM_PICKED + 0x220, 0x2e65754, (uintptr_t)squad_open_menu};
    const Fm24Arm64Guard squad_guards[] = {
        {0x2e65754, 0xd10503ff}, {0x2e63d8c, 0xd10143ff}, {0x2e63ef0, 0xf9411108},
        {0x2e62ed4, 0xf940b908}, {0x2e62ee0, 0xd63f0100}, {0x1079ee0, 0xd101c3ff},
        {0x1078d38, 0xd10143ff}, {0xa47400, 0xd102c3ff}, {0x2ebc10c, 0xf9402800},
    };
    const bool squad_ready =
        comparison_body(0x2e65754, 0x2e660ac, UINT64_C(0x765fdc72a54fa839)) &&
        comparison_body(0x2e63d8c, 0x2e63f48, UINT64_C(0x16b4e07c28406e52)) &&
        comparison_body(0x1079ee0, 0x1079fe0, UINT64_C(0xb308d4499bc03434)) &&
        comparison_body(0x1078d38, 0x1078e78, UINT64_C(0x430dbb979af5a776)) &&
        comparison_body(0xa47400, 0xa47c20, UINT64_C(0x7ade3466ef34b0d5)) &&
        *(const uintptr_t *)(fm_image + TEAM_PICKED + 0x170) == fm_image + 0x2e63d8c &&
        *(const uintptr_t *)(fm_image + TEAM_PICKED + 0x248) == fm_image + 0x1078d38 &&
        *(const uintptr_t *)(fm_image + TEAM_SQUAD + 0x210) == fm_image + 0xa47400 &&
        fm24_arm64_install(fm_image, NULL, 0, &squad_slot, 1, squad_guards, sizeof squad_guards / sizeof *squad_guards);
    fprintf(stderr, "[FMPro] FM24 squad PtsL menu %s\n", squad_ready ? "blocked" : "skipped");

    const Fm24Arm64Slot icon_slots[] = {
        {TEAM_PICKED + 0x1e8, 0x2e39814, (uintptr_t)squad_draw_icon},
        {TEAM_PICKED + 0x208, 0x2e3be80, (uintptr_t)squad_icon_width},
    };
    const Fm24Arm64Guard icon_guards[] = {
        {0x2e39814, 0xd10183ff}, {0x2e3be80, 0xd10083ff}, {0x2e397ac, 0xa9be4ff4},
        {0x2e3a96c, 0xa9be4ff4}, {0x2dfa298, 0xd100c3ff}, {0x2e6727c, 0xd10103ff},
        {0x2e397ec, 0x52800022}, {0x2e3a99c, 0x52800022}, {0x2e3aa94, 0xf9410508},
        {0x2e3aaa4, 0x1e202008}, {0x2e3aaa8, 0x54001ded}, {0x2db6f54, 0xb9438c08},
    };
    const bool icons_ready = squad_ready &&
        comparison_body(0x2e39814, 0x2e39b08, UINT64_C(0x1a1812202b2303cb)) &&
        comparison_body(0x2e3be80, 0x2e3bf5c, UINT64_C(0x2afde56e863908af)) &&
        comparison_body(0x2e397ac, 0x2e39814, UINT64_C(0x676b01ead0f7f994)) &&
        comparison_body(0x2e3ce58, 0x2e3ce88, UINT64_C(0xe90994c2d7c023d0)) &&
        comparison_body(0x2e6727c, 0x2e6751c, UINT64_C(0x3b0699c87be121)) &&
        comparison_body(0x2dfa298, 0x2dfa378, UINT64_C(0xab4171368a40f331)) &&
        comparison_body(0x2e3a96c, 0x2e3a9f8, UINT64_C(0xa85383da394a2d6)) &&
        comparison_body(0x2e3a9f8, 0x2e3aeb8, UINT64_C(0x3ae281c1f5722c29)) &&
        comparison_body(0x2ebc10c, 0x2ebc114, UINT64_C(0x659eb5e874b638ad)) &&
        comparison_body(0x2d10964, 0x2d109a8, UINT64_C(0x87cf9a7c4fd6b4d5)) &&
        comparison_body(0x2ec7fe8, 0x2ec8140, UINT64_C(0x8d43a1c62e252719)) &&
        comparison_body(0x2db42e4, 0x2db42f8, UINT64_C(0xd5033dc16409d2b0)) &&
        comparison_body(0x2de62e0, 0x2de6374, UINT64_C(0xbb235d215ef46e3f)) &&
        comparison_body(0x2db41b4, 0x2db41c8, UINT64_C(0x42a20ee9dc25b837)) &&
        comparison_body(0x2db6f50, 0x2db6fac, UINT64_C(0x5275772d6477ab88)) &&
        comparison_body(0x2de9e0c, 0x2de9e34, UINT64_C(0xaf789a443de8521f)) &&
        *(const uintptr_t *)(fm_image + TEAM_PICKED + 0xb0) == fm_image + 0x2e397ac &&
        *(const uintptr_t *)(fm_image + TEAM_PICKED + 0x150) == fm_image + 0x2e3a96c &&
        *(const uintptr_t *)(fm_image + TEAM_PICKED + 0x160) == fm_image + 0x2dfa298 &&
        *(const uintptr_t *)(fm_image + TEAM_PICKED + 0x1f0) == fm_image + 0x2e6727c &&
        fm24_arm64_install(fm_image, NULL, 0, icon_slots, sizeof icon_slots / sizeof *icon_slots,
                           icon_guards, sizeof icon_guards / sizeof *icon_guards);
    fprintf(stderr, "[FMPro] FM24 squad PtsL arrow %s\n", icons_ready ? "hidden" : "skipped");

    const Fm24Arm64Guard roster_guards[] = {
        {0xfdb954, 0x17ffffba}, {0xfdb958, 0xd100e000}, {0xfdb968, 0xa9be4ff4},
        {0xfdb978, 0x97ffffb1}, {0xfdbe20, 0xd102c3ff}, {0xfdbe24, 0xa90667fa},
        {0xfdbe40, 0x94001130}, {0xfdbe44, 0x911e6260}, {0xfdbe50, 0x911ea274},
        {0xfdbfc4, 0xb947ba79}, {0xfdc0bc, 0x528f0e81}, {0xfdc0c0, 0x72ae8ca1},
        {0xfdc100, 0x528f0e81}, {0xfdc104, 0x72ac2e81}, {0xfdc54c, 0x528caf01},
        {0xfdc550, 0x72aa6a81}, {0xfdc590, 0x52882e81}, {0xfdc594, 0x72ac2e61},
        {0xfdbbfc, 0xd101c3ff}, {0xfdbc24, 0x91232000}, {0xfdbc2c, 0x9473a24f},
        {0xfdbaa4, 0xd10103ff}, {0xfdbac4, 0x91232000}, {0xfe02a0, 0x911e6275},
        {0xfe02d8, 0xf9411108}, {0xfe02e0, 0xd63f0100}, {0xfe0318, 0x911e6015},
        {0xfe0340, 0x9497c58f}, {0xfe0568, 0x790f7808}, {0xfe0574, 0xb907b81f},
        {0xfe0744, 0xb907ba60}, {0xfe07d0, 0x947bec3e}, {0xfe0908, 0xa900cff8},
        {0xfe091c, 0x947bf015}, {0xfe0a70, 0x391ef268}, {0x277958, 0xa9bc5ff8},
        {0x2779a8, 0x1506e75a}, {0x20c8d70, 0x7100643f}, {0x35d197c, 0xd10143ff},
        {0x2d0ad8c, 0xd0012fc2}, {0x2d0ada4, 0x14000001}, {0x2d0ade0, 0x9106a013},
        {0x2d0af58, 0xd63f0100}, {0x2d0af5c, 0xaa0003f5}, {0x2d0af60, 0x34000a00},
        {0x2d0b014, 0x9406f3f5}, {0x2d0b03c, 0xf940d680}, {0x2d0b044, 0x9402bd53},
        {0x2d0b2b4, 0xaa1503e0}, {0x2d0b798, 0xa9be4ff4}, {0x2d0b79c, 0xa9017bfd},
        {0x2d0b7dc, 0x1400000c}, {0x2d0b808, 0x14000001}, {0x2d0b8b0, 0x94001480},
        {0x2ec7fe8, 0xd100c3ff}, {0x2ec8058, 0x91260042}, {0x2ec8060, 0x946a4688},
        {0x2db42e4, 0xf9417c00}, {0x2db42ec, 0x1400c7fd}, {0x2de62f8, 0xb940016b},
        {0x2db41b4, 0xf9436408}, {0x2db6f50, 0x37f80162}, {0x2db6f54, 0xb9438c08},
        {0x2db6fa0, 0x1400cb9b}, {0x2de9e24, 0xf9401900}, {0xe7ae58, 0xd10143ff},
        {0xe7ae94, 0x911dc260}, {0xe7afac, 0x9480912e}, {0xe7aff4, 0x9480911c},
        {0x2e9f69c, 0x910e8260}, {0x2e9f6a4, 0x97f2b817}, {0x38577c0, 0xd10183ff},
        {0x3857c70, 0x91005114}, {0x3857ca8, 0x97cbd65d}, {0x8e4a54, 0xd100c3ff},
        {0x2e9f6f0, 0x394e8268}, {0x2e9f6fc, 0x394e8668}, {0x2ec1ec4, 0xa9be4ff4},
        {0x4320ca8, 0xa9bf7bfd}, {0x42a4220, 0xf9400008}, {0x2ebc10c, 0xf9402800},
        {0x8e4db4, 0xd102c3ff}, {0x8e5a10, 0xd10643ff}, {0x8e78d8, 0xd10303ff},
    };
    const Fm24Arm64Slot roster_slots[] = {
        {TACTICS_ROLE_FULL_BUTTON_VTABLE + 0x00, 0xfdb954, (uintptr_t)roster_button_destroy},
        {TACTICS_ROLE_FULL_BUTTON_VTABLE + 0x08, 0xfdb968, (uintptr_t)roster_button_delete},
        {TACTICS_ROLE_FULL_BUTTON_VTABLE + 0x220, 0xfdbe20, (uintptr_t)roster_button_refresh},
        {ROSTER_LIST + 0x198, 0x2d0ad8c, (uintptr_t)roster_refresh},
        {ROSTER_LIST + 0x1a8, 0x2d0b798, (uintptr_t)roster_changed},
    };
    roster_ready = tactics_role_hooks_ready &&
        *(const uintptr_t *)(fm_image + TACTICS_ROLE_FULL_BUTTON_VTABLE + 0x80) == fm_image + 0xfdbbfc &&
        *(const uintptr_t *)(fm_image + TACTICS_ROLE_FULL_BUTTON_VTABLE + 0x88) == fm_image + 0xfdbaa4 &&
        *(const uintptr_t *)(fm_image + ROSTER_STARS + 0x80) == fm_image + 0xe7ae58 &&
        fm24_arm64_install(fm_image, NULL, 0, roster_slots, sizeof roster_slots / sizeof *roster_slots,
            roster_guards, sizeof roster_guards / sizeof *roster_guards);
    fprintf(stderr, "[FMPro] FM24 roster roles %s\n", roster_ready ? "loaded" : "skipped");

    const Fm24Arm64Guard comparison_guards[] = {
        {0x77bc70, 0xd101c3ff}, {0x77bc74, 0xa90457f6}, {0x77bc84, 0xaa0203f4},
        {0x77bd50, 0x528c2a88}, {0x77bd54, 0x72ae6d88}, {0x77bd78, 0x911f2275},
        {0x77bfd8, 0xb9405d01}, {0x77bffc, 0xd63f0100}, {0x77c964, 0xd10283ff},
        {0x77c968, 0xa9065ff8}, {0x77c97c, 0xaa0203f4}, {0x77c980, 0xaa0103f5},
        {0x77c998, 0x97fc9d4a}, {0x76a248, 0x528aae08}, {0x76a24c, 0x72a86de8},
        {0x76a25c, 0x39110008}, {0x76a26c, 0x14000001}, {0x76a2cc, 0x54001780},
        {0x76a5bc, 0x3952a668}, {0x76aa2c, 0xd105c3ff}, {0x76aa50, 0x9400047e},
        {0x76ad68, 0x3952a278}, {0x76bbc0, 0x52800021}, {0x76bbc4, 0x94000cb3},
        {0x769d78, 0xa9be4ff4}, {0x769e3c, 0x140016e7}, {0x76fa28, 0x528c2e88},
        {0x76fa2c, 0x72ad0d28}, {0x76fa34, 0x540015a0}, {0x76fce8, 0x9111e260},
        {0x76fcf0, 0x94eec278}, {0x76fde0, 0x94969ea6}, {0x7701dc, 0x9111e260},
        {0x7701e4, 0x94eec151}, {0x76f080, 0x9111e274}, {0x76f0b0, 0x528c2a08},
        {0x76f0e0, 0x940012dd}, {0x76f0f0, 0x528c2a01}, {0x76f11c, 0x940012ce},
        {0x2cd34f0, 0xa9be4ff4}, {0x2cd3984, 0xa9be4ff4}, {0x2cd3dc4, 0xd100c3ff},
        {0x2cd6048, 0xa9bd57f6}, {0x2e65754, 0xd10503ff}, {0x2e62980, 0xd10203ff},
        {0x431fe60, 0xd10103ff}, {0x4317874, 0xa9be4ff4}, {0x4320490, 0xa9bd57f6},
        {0x4320728, 0xa9be4ff4}, {0x2e6587c, 0xf9427e68}, {0x2cd605c, 0xa943d414},
        {0x431fcc8, 0xa9be4ff4}, {0x432090c, 0xa9bf7bfd}, {0x4317cc4, 0xa9402408},
        {0x4317d70, 0xa9402408}, {0x4316534, 0xa9be4ff4}, {0x431d808, 0xa9bc5ff8},
        {0x43165f4, 0xd100c3ff}, {0x2ec1ec4, 0xa9be4ff4}, {0x2ebc10c, 0xf9402800},
        {0x77e850, 0xd10203ff}, {0x77e854, 0xa9045ff8}, {0x77e868, 0xaa0103f3},
        {0x77e86c, 0xaa0003f4}, {0x77e888, 0x52000261}, {0x77e97c, 0x72a82e89},
        {0x77e9fc, 0x72ad0d21}, {0x77ec7c, 0x72adec41}, {0x77ec9c, 0xd63f0100},
        {0x77ee9c, 0x97fc9b59}, {0x77eeb4, 0xd65f03c0}, {0x2e79f34, 0xa9bd57f6},
        {0x2e79f50, 0x97fe2886}, {0x2e79fc0, 0x72aecc28}, {0x2e79fdc, 0xb944b288},
        {0x2e04a10, 0xd10143ff}, {0x2e04b08, 0x72aecc28}, {0x2e04b14, 0xb944b288},
        {0x2e04b30, 0x94546bf2}, {0x2e04c18, 0x94546bb8}, {0x4320834, 0xaa0003e1},
        {0x431faf8, 0xa9be4ff4}, {0x431f7d4, 0xa9be4ff4}, {0x431f804, 0xa9be4ff4},
        {0x4320ca8, 0xa9bf7bfd}, {0x42a4220, 0xf9400008}, {0x2ec1ee0, 0x34000101},
        {0x2c08538, 0xd101c3ff}, {0x2ec2d98, 0xf9402808},
    };
    // The existing +210 dispatcher distinguishes attr from compact comP.
    const Fm24Arm64Slot comparison_slots[] = {
        {PLAYER_COMPARISON + 0x250, 0x77e850, (uintptr_t)comparison_show},
        {PLAYER_COMPARISON + 0x30, 0x77bc70, (uintptr_t)comparison_event},
        {PLAYER_COMPARISON + 0x210, 0x77c964, (uintptr_t)comparison_refresh},
        {TACTICS_COMPARE_VTABLE + 0x30, 0x76a248, (uintptr_t)comparison_event},
    };
    comparison_ready = tactics_role_hooks_ready &&
        comparison_body(0x77bc70, 0x77c078, UINT64_C(0x18084603cd5d47e0)) &&
        comparison_body(0x77c964, 0x77d970, UINT64_C(0x51b15529811cef10)) &&
        comparison_body(0x77e850, 0x77eeb8, UINT64_C(0x620f2b5a7429e77a)) &&
        *(const uintptr_t *)(fm_image + COMPARE_RADIO + 0x80) == fm_image + 0x2e79f34 &&
        *(const uintptr_t *)(fm_image + COMPARE_RADIO + 0x88) == fm_image + 0x2e04a10 &&
        *(const uintptr_t *)(fm_image + TACTICS_COMPARE_VTABLE + 0x80) == fm_image + 0x769d78 &&
        fm24_arm64_install(fm_image, NULL, 0, comparison_slots,
            sizeof comparison_slots / sizeof *comparison_slots,
            comparison_guards, sizeof comparison_guards / sizeof *comparison_guards);
    fprintf(stderr, "[FMPro] FM24 comparison roles %s\n", comparison_ready ? "loaded" : "skipped");

    const Fm24Arm64Guard position_guards[] = {
        {0xf82d28, 0x9124a108}, {0xf82d3c, 0x9106b008}, {0xf82d48, 0xf900011f},
        {0xf82d74, 0x528d8a88}, {0xf82d78, 0x72ae4de8}, {0xf82f84, 0xd10103ff},
        {0xf82f98, 0xaa0203f3}, {0xf82fa0, 0x528e6a68}, {0xf82fa4, 0x72aa0de8},
        {0xf82fac, 0x54000460}, {0xf83038, 0x9106b281}, {0xf8303c, 0x9106c282},
        {0xf83048, 0x94000007}, {0xf83064, 0xd10103ff}, {0xf83090, 0x94ce5338},
        {0xf830c0, 0x94775840}, {0xf830d0, 0xb9000280}, {0xf830e0, 0x97d038d2},
        {0xf830f4, 0x528a0c61}, {0xf830f8, 0x72aa0a01}, {0xf83114, 0x9476552b},
        {0xf83154, 0xb941ac01}, {0xf83158, 0x9106c002}, {0xf8315c, 0x14000001},
        {0xf83160, 0xd10203ff}, {0xf8318c, 0x97d038a7}, {0xf83364, 0x91078295},
        {0xf83384, 0x528a0c61}, {0xf83388, 0x72aa0a01}, {0xf83390, 0x94ce7594},
        {0xf833b4, 0x94ce7564}, {0xf83400, 0xd63f0100}, {0x817030, 0xd102c3ff},
        {0x817034, 0xa90857f6}, {0x8171e0, 0x14000001}, {0x8171e4, 0xd10343ff},
        {0x817480, 0x528e6a68}, {0x817484, 0x72aa0de8}, {0x817494, 0xf9411908},
        {0x8174a0, 0xd63f0100}, {0x8181fc, 0xd10103ff}, {0x818220, 0x94ebfed4},
        {0x818254, 0x949503db}, {0x818258, 0xb942ea68}, {0x818288, 0xb902ea60},
        {0x818298, 0x97ede464}, {0x8182a8, 0x97ede460}, {0x8182c4, 0x528a0c61},
        {0x8182cc, 0xd63f0100}, {0x8182e4, 0xd63f0100}, {0x812544, 0xd10283ff},
        {0x812548, 0xa90567fa}, {0x812560, 0xaa0003f3}, {0x812578, 0x52800021},
        {0x81257c, 0x97edfbab}, {0x8128e8, 0xb942ea74}, {0x8129c8, 0x72aa0e01},
        {0x812b50, 0x528a0c61}, {0x812b54, 0x72aa0a01}, {0x812b58, 0x94ec1486},
        {0x812b70, 0x9120a274}, {0x812df4, 0x940002a8}, {0x813850, 0x9400045b},
        {0x8149bc, 0xd10683ff}, {0x8149f4, 0x52800001}, {0x8149f8, 0x97edf28c},
        {0x815d50, 0x91002100}, {0x815d58, 0x72aa0a01}, {0x815f08, 0x97fff663},
        {0x813894, 0xd10503ff}, {0x8138fc, 0x72ae0c21}, {0x813ca4, 0xaa1a03e0},
        {0x813cac, 0x72ae0c21}, {0x813cbc, 0x949a297c}, {0x813ce8, 0x72aecc21},
        {0x81421c, 0x72ad0d22}, {0x814220, 0x94968906}, {0x2e9e2ac, 0xd100c3ff},
        {0x2e9e300, 0x97f2bd00}, {0x2e9e350, 0x39000660}, {0x2e9e35c, 0x39000260},
        {0x2d16b70, 0xa9562009}, {0x2d16b7c, 0x54000062}, {0x2d16b84, 0x14581a65},
        {0x74584, 0xd10183ff}, {0x6a9c4, 0x91020008},
        {0x391428, 0xd10183ff}, {0x39143c, 0xaa0803f3}, {0x391440, 0x93407c21},
        {0x391444, 0x94a615cb}, {0x391474, 0x94c90142}, {0x391484, 0x97fa56f7},
        {0x35d197c, 0xd10143ff}, {0x4320d00, 0xa9bf7bfd}, {0x43209e0, 0xaa0003e1},
        {0x4320d2c, 0xa9bf7bfd}, {0x43209f8, 0xaa0003e1}, {0x4320944, 0xaa0003e1},
        {0x4320848, 0xa9bf7bfd}, {0x431d518, 0xf9400008}, {0x482b724, 0x120a7409},
        {0x795dc8, 0xd100c3ff}, {0x795dd4, 0x529fffe8}, {0x795dec, 0xa9c0a408},
        {0x795df8, 0x54000342}, {0x795e2c, 0x94c4072e}, {0x795e64, 0x794023e0},
        {0x795e68, 0x33103d00}, {0x19abcd8, 0xaa0003f4}, {0x19abce4, 0x1400009f},
        {0x2db6638, 0xd10183ff}, {0x2db6f50, 0x37f80162}, {0x2db6f54, 0xb9438c08},
        {0x2db6f60, 0xf9436409}, {0x2db6fa0, 0x1400cb9b}, {0x2de9e24, 0xf9401900},
        {0x38577c0, 0xd10183ff}, {0x385781c, 0x540022a0}, {0x3857c70, 0x91005114},
        {0x3857ca8, 0x97cbd65d}, {0x2e9f464, 0xd10103ff}, {0x2e9f52c, 0x72aecc28},
        {0x2e9f69c, 0x910e8260}, {0x2e9f6a4, 0x97f2b817}, {0x2e9f6f0, 0x394e8268},
        {0x2e9f6fc, 0x394e8668},
    };
    const Fm24Arm64Slot position_slots[] = {
        {COMPARE_PITCH + 0x30, 0xf82f84, (uintptr_t)comparison_positions_event},
        {COMPARE_PITCH + 0x210, 0xf83154, (uintptr_t)comparison_positions_refresh},
        {COMPARE_POSITIONS + 0x30, 0x817030, (uintptr_t)comparison_positions_event},
        {COMPARE_POSITIONS + 0x210, 0x812544, (uintptr_t)comparison_positions_refresh},
    };
    const bool positions_ready = comparison_ready &&
        comparison_body(0xf82f84, 0xf83154, UINT64_C(0x760f2313e2d35752)) &&
        comparison_body(0xf83154, 0xf8347c, UINT64_C(0x0310a776b90c0250)) &&
        comparison_body(0x817030, 0x8171e4, UINT64_C(0xb72d2aa4928a9cc7)) &&
        comparison_body(0x812544, 0x813894, UINT64_C(0xa86cc0970cbda52e)) &&
        comparison_body(0x8181fc, 0x81833c, UINT64_C(0x3bd6f0d5c0dbac64)) &&
        comparison_body(0x391428, 0x3914ac, UINT64_C(0x830a454c6a62ace5)) &&
        comparison_body(0x795dc8, 0x795e78, UINT64_C(0xc0d95a6822636d6d)) &&
        *(const uintptr_t *)(fm_image + COMPARE_POSITIONS + 0x230) == fm_image + 0x8181fc &&
        fm24_arm64_install(fm_image, NULL, 0, position_slots, sizeof position_slots / sizeof *position_slots,
                           position_guards, sizeof position_guards / sizeof *position_guards);
    fprintf(stderr, "[FMPro] FM24 comparison pitches and positions %s\n", positions_ready ? "loaded" : "skipped");

    // Both views consume the same manager-filtered display properties.
    const bool display_ready = positions_ready &&
        comparison_body(0x35c5e3c, 0x35c5f6c, UINT64_C(0xb3a039ca5fac296a)) &&
        comparison_body(0x353d724, 0x353d7c0, UINT64_C(0xf42026ee433ad749)) &&
        comparison_body(0x17b69a0, 0x17c62b0, UINT64_C(0x9780145644b78330)) &&
        comparison_body(0x3841e34, 0x384dc44, UINT64_C(0x9a27fc0f921e1270)) &&
        comparison_body(0x32ab3fc, 0x32afe18, UINT64_C(0x97cd40eeeae3bd36)) &&
        comparison_body(0x32b608c, 0x32b609c, UINT64_C(0x41a4e1df982be44a)) &&
        comparison_body(0x353cea4, 0x353d724, UINT64_C(0x40a1d634b5724b88)) &&
        comparison_body(0xa6408, 0xa6410, UINT64_C(0xd726e1968383a49b)) &&
        comparison_body(0x6a9c4, 0x6a9e8, UINT64_C(0x25f1b4440a6df321)) &&
        comparison_body(0xa6b64, 0xa8054, UINT64_C(0xdd4b96cedc1f8e22)) &&
        comparison_body(0x4320d00, 0x4320d2c, UINT64_C(0x11d8bb464d98d430)) &&
        comparison_body(0x43209e0, 0x43209f8, UINT64_C(0xf102d3f40e481c9f)) &&
        comparison_body(0x4320848, 0x4320870, UINT64_C(0x7b38646f64a2a42b)) &&
        comparison_body(0x74584, 0x74b0c, UINT64_C(0xa9f587c09b6fb0e1)) &&
        comparison_body(0x2b75f08, 0x2b75f10, UINT64_C(0x65e977aa3290897d)) &&
        comparison_body(0x1be33a8, 0x1be34a4, UINT64_C(0x57f78d804867005c)) &&
        comparison_body(0x19abc44, 0x19abf8c, UINT64_C(0x3a7d17e94a56055d)) &&
        comparison_body(0x3897ae4, 0x3897c14, UINT64_C(0x0c02799a1148d84e)) &&
        comparison_body(0x2d16b70, 0x2d16b94, UINT64_C(0x05c4f17a77e8621e)) &&
        comparison_body(0x227060, 0x227104, UINT64_C(0xdf5000c783eefbff)) &&
        comparison_body(0x10590f0, 0x1059670, UINT64_C(0xe31a0d52c9cc484d)) &&
        comparison_body(0x2ec1ec4, 0x2ec1f10, UINT64_C(0x0aa9da3a46297a14)) &&
        comparison_body(0x482b724, 0x482b878, UINT64_C(0x1b4271b9f112db73)) &&
        comparison_body(0x35d197c, 0x35d1d40, UINT64_C(0x40804d2545e305b2)) &&
        comparison_body(0x431d518, 0x431d534, UINT64_C(0xc7ef114324d39400)) &&
        *(const uintptr_t *)(fm_image + VIEW_PERSON + 0x20) == fm_image + 0x74584 &&
        *(const uintptr_t *)(fm_image + VIEW_PERSON + 0x40) == fm_image + 0x6a9c4 &&
        *(const uintptr_t *)(fm_image + VIEW_PERSON + 0x68) == fm_image + 0xa6408 &&
        *(const uintptr_t *)(fm_image + VIEW_PERSON_PROPERTIES + 0x20) == fm_image + 0x32b608c &&
        *(const uintptr_t *)(fm_image + ROLE_LABEL_VTABLE + 0x80) == fm_image + 0x10590f0;
    const Fm24Arm64Slot list_slots[] = {
        {LIST_VIEWER + 0x210, 0x3e4438, (uintptr_t)list_role_refresh},
    };
    const Fm24Arm64Guard list_guards[] = {
        {0x3b1120, 0xd10103ff}, {0x3b1304, 0x72ae4e6a}, {0x3b1550, 0x72ae6c6c},
        {0x3b78c0, 0xd10743ff}, {0x73b928, 0xd101c3ff}, {0x73d3a8, 0xa9be4ff4},
        {0x3aecb0, 0xd100e000}, {0x740f04, 0xa9bd57f6},
        {0x3e4438, 0xd65f03c0}, {0x2d184fc, 0xd10103ff}, {0x2d18584, 0xd63f0100},
        {0x2d1858c, 0xf9410908}, {0x2d1859c, 0xd63f0100}, {0x1059678, 0x528d8ea8},
        {0xfd683c, 0x528d8ea8}, {0x1059690, 0x9112c001}, {0x38425d0, 0x540394a0},
        {0x3849868, 0xf9409508}, {0x32c5afc, 0xaa0003e1}, {0x16c4fcc, 0xd10103ff},
        {0xa6408, 0x91026000}, {0x32b608c, 0xf9400008}, {0x10590f0, 0xd10203ff},
    };
    const bool list_ready = display_ready &&
        comparison_body(0x3b1120, 0x3b1804, UINT64_C(0xdeb579f8e6c8a1c6)) &&
        comparison_body(0x3b78c0, 0x3b9848, UINT64_C(0xc2d17b0707234fb5)) &&
        comparison_body(0x73b928, 0x73bb20, UINT64_C(0xe7cf64dd1b4e9c51)) &&
        comparison_body(0x73d3a8, 0x73d3dc, UINT64_C(0x6bed93bbe1e522bd)) &&
        comparison_body(0x3aecb0, 0x3aecb8, UINT64_C(0xcb52b1780d825cb0)) &&
        comparison_body(0x740f04, 0x740fa4, UINT64_C(0x67eb0392c1e85ebd)) &&
        *(const uintptr_t *)(fm_image + CLIENT_LIST_TABLE + 0x210) == fm_image + 0x3aecb0 &&
        *(const uintptr_t *)(fm_image + RECRUITMENT_FOCUSES + 0x210) == fm_image + 0x3b78c0 &&
        *(const uintptr_t *)(fm_image + PERSON_SEARCH + 0x210) == fm_image + 0x73b928 &&
        *(const uintptr_t *)(fm_image + SEARCH_TABLE + 0x210) == fm_image + 0x73d3a8 &&
        *(const uintptr_t *)(fm_image + SCOUT_SEARCH + 0x30) == fm_image + 0x740f04 &&
        comparison_body(0x2d184fc, 0x2d185bc, UINT64_C(0x8e5bf7a54a4732be)) &&
        comparison_body(0x3e4438, 0x3e443c, UINT64_C(0x0a617cf82a9ee51f)) &&
        comparison_body(0x2d185c0, 0x2d186d4, UINT64_C(0x41a864a983a45b61)) &&
        comparison_body(0x2d17878, 0x2d1794c, UINT64_C(0x89ab1ecf63d0323e)) &&
        comparison_body(0x1059678, 0x10596ac, UINT64_C(0x022d84c6fe7c7c28)) &&
        comparison_body(0xfd683c, 0xfd6870, UINT64_C(0xfba194e6814f3746)) &&
        comparison_body(0x16c4fcc, 0x16c50ec, UINT64_C(0x8d46e375f4048971)) &&
        comparison_body(0x32c5afc, 0x32c5b14, UINT64_C(0xee5888e8fda15716)) &&
        comparison_body(0x32bb858, 0x32bb870, UINT64_C(0xf98f7e41cdfa24d2)) &&
        comparison_body(0x2ebc10c, 0x2ebc114, UINT64_C(0x659eb5e874b638ad)) &&
        comparison_body(0x4320944, 0x4320958, UINT64_C(0xbbfc29714a6c6136)) &&
        comparison_body(0x432090c, 0x4320930, UINT64_C(0x2e41d7b23634cb1f)) &&
        comparison_body(0x4320a24, 0x4320a38, UINT64_C(0x3d242971d50add36)) &&
        comparison_body(0x43208e8, 0x432090c, UINT64_C(0xee4226488df8431f)) &&
        comparison_body(0x43209f8, 0x4320a10, UINT64_C(0xa5ded4cee724b89f)) &&
        comparison_body(0x4317cc4, 0x4317d0c, UINT64_C(0xcb46969bed5b2e96)) &&
        comparison_body(0x4317d70, 0x4317dd0, UINT64_C(0x9656487e4cce95c1)) &&
        comparison_body(0x4320d2c, 0x4320d58, UINT64_C(0xe530af72253b5830)) &&
        comparison_body(0x2b8e374, 0x2b8e5a4, UINT64_C(0xf2b0e8c96577b6d8)) &&
        comparison_body(0x2df86fc, 0x2df9064, UINT64_C(0xa4c36e2b1552eb3c)) &&
        comparison_body(0x2e38d1c, 0x2e38f88, UINT64_C(0x141e63b9639da3ae)) &&
        comparison_body(0x4320ca8, 0x4320cd4, UINT64_C(0xd12cd418f9a31830)) &&
        comparison_body(0x42a4220, 0x42a423c, UINT64_C(0xeb154b84e63c141b)) &&
        *(const uintptr_t *)(fm_image + LIST_VIEWER + 0x1a8) == fm_image + 0x2d184fc &&
        *(const uintptr_t *)(fm_image + LIST_POSITION + 0x88) == fm_image + 0xfd683c &&
        *(const uintptr_t *)(fm_image + ROLE_LABEL_VTABLE + 0x88) == fm_image + 0x1059678 &&
        fm24_arm64_install(fm_image, NULL, 0, list_slots, sizeof list_slots / sizeof *list_slots,
                           list_guards, sizeof list_guards / sizeof *list_guards);
    fprintf(stderr, "[FMPro] FM24 scouting/planner PpsP roles %s\n", list_ready ? "loaded" : "skipped");

    // Keep these additions independent of the existing list routes.
    const Fm24Arm64Guard centre_page = {0x97d740, 0xd10643ff};
    scouting_centre_ready = list_ready && fm24_arm64_guard(fm_image, centre_page) &&
        comparison_body(0x97abbc, 0x97af80, UINT64_C(0x3af10de47f50af0b)) &&
        comparison_body(0x97d740, 0x97e3b4, UINT64_C(0x693278974e8216a9)) &&
        *(const uintptr_t *)(fm_image + SCOUT_CENTRE + 0x210) == fm_image + 0x97d740;
    const bool captions_ready = list_ready &&
        comparison_body(0x2eafca8, 0x2eb009c, UINT64_C(0xde79b4d413f0dc10)) &&
        comparison_body(0x2eaf97c, 0x2eafca0, UINT64_C(0x01fa888295843ae9));
    scouting_card_ready = scouting_centre_ready && captions_ready &&
        comparison_body(0x8149bc, 0x817030, UINT64_C(0x3bb1ba0039ae2b93)) &&
        comparison_body(0x8171e4, 0x817b4c, UINT64_C(0xdbad571d27596088)) &&
        comparison_body(0x813894, 0x81427c, UINT64_C(0xcab40565e9e3d862)) &&
        comparison_body(0x2e3e068, 0x2e3e438, UINT64_C(0xad2a6e0d37e747dd)) &&
        *(const uintptr_t *)(fm_image + PLAYER_POSITIONS_VTABLE + 0x210) == (uintptr_t)overview_positions_refresh &&
        *(const uintptr_t *)(fm_image + PLAYER_POSITIONS_VTABLE + 0x30) == (uintptr_t)overview_positions_event;
    fprintf(stderr, "[FMPro] FM24 scouting centre list %s, card %s\n",
            scouting_centre_ready ? "loaded" : "skipped", scouting_card_ready ? "loaded" : "skipped");

    const Fm24Arm64Slot hover_slot = {PLAYER_OVERVIEW_VTABLE + 0x210, 0x80e2e0, (uintptr_t)hover_role_refresh};
    const Fm24Arm64Guard hover_guards[] = {
        {0x80d2d0, 0xd100c3ff}, {0x80e2e0, 0xd10243ff}, {0x80e648, 0x94ec25ca}, {0x80e6d0, 0x94ec25a8},
    };
    const bool hover_ready = captions_ready &&
        comparison_body(0x80d2d0, 0x80d4bc, UINT64_C(0x962ba045c8d89174)) &&
        comparison_body(0x80e2e0, 0x80e734, UINT64_C(0xfa8b9afbbf2d7958)) &&
        fm24_arm64_install(fm_image, NULL, 0, &hover_slot, 1, hover_guards, sizeof hover_guards / sizeof *hover_guards);
    fprintf(stderr, "[FMPro] FM24 player hover roles %s\n", hover_ready ? "loaded" : "skipped");

    // Keep executable patching independent of the vtable-only views. The
    // displaced SUB SP instructions are PC-independent and replayed by the installer.
    const Fm24Arm64Hook row_hooks[] = {
        {{0x77c164, 0xd10743ff}, (uintptr_t)comparison_rebuild, &comparison_original_rebuild, false},
        {{0x780958, 0xd102c3ff}, (uintptr_t)comparison_build_row, &comparison_original_row, false},
    };
    const Fm24Arm64Guard row_guards[] = {
        {0x77ed28, 0xb945a688}, {0x77d7f8, 0xf9439a62},
        {0x77bcc4, 0x72acaa08}, {0x77be74, 0x72ae6d81}, {0x77beac, 0x949774c5},
        {0x77c044, 0xb9472a68}, {0x77c050, 0xb9072a61}, {0x77c058, 0xd2800002},
        {0x77c05c, 0x94000042}, {0x77d78c, 0x72acaa01}, {0x77d7f4, 0xb9472a61},
        {0x77d800, 0x97fffa59}, {0x2db41b4, 0xf9436408}, {0x77c168, 0x6d1623e9},
        {0x77c188, 0xaa0103f8}, {0x77c18c, 0xaa0003f4}, {0x77c2c8, 0x9129a293},
        {0x77c2fc, 0x9498f8a5}, {0x77c384, 0x94c7e97a}, {0x77c3d4, 0x94c7e966},
        {0x77c460, 0x910052e9}, {0x77c478, 0x0ea89c21}, {0x77c488, 0x0ea13400},
        {0x77c4d0, 0x94001122}, {0x77c524, 0x9400110d}, {0x77c5cc, 0x940010e3},
        {0x77c60c, 0x940010d3}, {0x77c68c, 0x940010b3}, {0x77c6b8, 0x940010a8},
        {0x77c874, 0x949939f3}, {0x78095c, 0xa9056ffc}, {0x780960, 0xa90667fa},
        {0x780964, 0xa9075ff8}, {0x780968, 0xa90857f6}, {0x78096c, 0xa9094ff4},
        {0x780970, 0xa90a7bfd}, {0x780974, 0x910283fd}, {0x780978, 0xaa0503f5},
        {0x78097c, 0xaa0403f7}, {0x780980, 0xaa0303f3}, {0x780984, 0xaa0203f8},
        {0x780988, 0xaa0103f4}, {0x78098c, 0xaa0003f6}, {0x780998, 0xf9400020},
        {0x780a74, 0x5289ca7b}, {0x780a78, 0x72ae0c3b}, {0x780a84, 0x1107cb61},
        {0x780a90, 0x94c35b4c}, {0x780aac, 0x94b943b4}, {0x780af4, 0x52800021},
        {0x780afc, 0x9498d4eb}, {0x780b10, 0x94b94246}, {0x780b28, 0x72aecc21},
        {0x780b2c, 0xd63f0100}, {0x780bec, 0x52800041}, {0x780bf4, 0x9498d4ad},
        {0x780c20, 0x72ac2c41}, {0x780c60, 0x72aecc21}, {0x780c64, 0xd63f0100},
        {0x780c98, 0x52800061}, {0x780ca0, 0x9498d482}, {0x780cb4, 0x5289ca61},
        {0x780cb8, 0x72ae0c21}, {0x780cbc, 0x94c35ac1}, {0x780cd4, 0x72aecc21},
        {0x780cd8, 0xd63f0100}, {0x780ce8, 0x94c35ab6}, {0x780d00, 0x72ae6e41},
        {0x780d04, 0xd63f0100}, {0x780d94, 0xb90002b3}, {0x780dd0, 0x9102c3ff},
        {0x780dd4, 0xd65f03c0}, {0x780df0, 0xd0021da3}, {0x780df4, 0x91296063},
        {0x780dfc, 0x528e8d81}, {0x780e00, 0x72ae8c61}, {0x780e64, 0xd0021da3},
        {0x780e68, 0x912a0063}, {0x780e70, 0x528e6d81}, {0x780e74, 0x72aa88a1},
        {0x3857820, 0x528a08a9}, {0x3857824, 0x72ae0c29}, {0x3857830, 0xb9400516},
        {0x385785c, 0x52a02008}, {0x3857860, 0x33005ac8}, {0x3857884, 0x97f5e6e9},
        {0x391454, 0xb0027668}, {0x391458, 0xf9422114}, {0x391478, 0x910023e1},
        {0x39147c, 0xaa1303e8}, {0x391480, 0xaa1403e0}, {0x227060, 0xd10103ff},
        {0x227074, 0xaa0803f3}, {0x22707c, 0xf900011f}, {0x227080, 0xb9400028},
        {0x2270a8, 0x94000129}, {0x2270b4, 0xf9000268}, {0x2270d4, 0x94000803},
        {0x10590f0, 0xd10203ff}, {0x1059590, 0x72ac2e81}, {0x10595c0, 0x72ae8ca1},
        {0x10595e8, 0x72ad0d21},
        {0x77c16c, 0xa9176ffc}, {0x77c170, 0xa91867fa}, {0x77c174, 0xa9195ff8},
        {0x77c178, 0xa91a57f6}, {0x77c17c, 0xa91b4ff4}, {0x77c180, 0xa91c7bfd},
        {0x77c184, 0x910703fd}, {0x77c2f4, 0xf9400260}, {0x77c2f8, 0x52800021},
        {0x77c438, 0x0f030488}, {0x77c46c, 0x2f380401}, {0x77c480, 0x0f281401},
        {0x77c864, 0xb85443a1}, {0x77c870, 0x52800022}, {0x77c87c, 0x94c7d2a8},
        {0x77c884, 0x94c7d2a6}, {0x77c8bc, 0x910743ff}, {0x77c8c0, 0xd65f03c0},
        {0x78099c, 0xf94542c3}, {0x7809b0, 0x9498d53e}, {0x780acc, 0xf940029a},
        {0x780ba8, 0x79402308}, {0x780bc4, 0xf940029a}, {0x780c30, 0x79402308},
        {0x780c70, 0xf940029a}, {0x780cdc, 0x1113c361}, {0x780d08, 0x39403308},
        {0x780d44, 0xf9400280}, {0x780d58, 0x9498d638}, {0x780d7c, 0xf9400280},
        {0x780d90, 0x9498d62a}, {0x780eec, 0x528c8ce2}, {0x780ef4, 0x94ebce6d},
        {0x3857a40, 0x528a6869}, {0x3857a44, 0x72ae0c29}, {0x3857a4c, 0x54000880},
        {0x3857b5c, 0xb9400914}, {0x2db41b8, 0xa941a508}, {0x2db41c0, 0xd343fd00},
        {0x2dba590, 0xa9bb67fa}, {0x2dba5a8, 0xaa0103f4}, {0x2dba5c0, 0xf9436668},
        {0x2dba5d0, 0xb9438e69}, {0x2dcb040, 0xa9be4ff4}, {0x2dcb054, 0xb9438e68},
        {0x2dcb05c, 0xb903da68}, {0x2db5ea8, 0xd10183ff}, {0x2db5f58, 0x97f952c4},
    };
    comparison_rows_ready = display_ready &&
        comparison_body(0x2de9e0c, 0x2de9e34, UINT64_C(0xaf789a443de8521f)) &&
        comparison_body(0x2dba590, 0x2dba8f8, UINT64_C(0xa02c4d4e962338fe)) &&
        comparison_body(0x2db6f50, 0x2db6fac, UINT64_C(0x5275772d6477ab88)) &&
        comparison_body(0x2e9f464, 0x2e9f78c, UINT64_C(0x977538c420ff36e1)) &&
        comparison_body(0x77c164, 0x77c8c4, UINT64_C(0x0c6849745db659b8)) &&
        comparison_body(0x780958, 0x780f34, UINT64_C(0xbb2a1e34453b4fae)) &&
        comparison_body(0x38577c0, 0x3857e74, UINT64_C(0xaade22da578ce547)) &&
        *(const uintptr_t *)(fm_image + COMPARE_TEAM_STARS + 0x80) == fm_image + 0x2e9f464 &&
        fm24_arm64_install(fm_image, row_hooks, sizeof row_hooks / sizeof *row_hooks, NULL, 0,
                           row_guards, sizeof row_guards / sizeof *row_guards);
    fprintf(stderr, "[FMPro] FM24 comparison report rows %s\n", comparison_rows_ready ? "loaded" : "skipped");
    install_planner(list_ready && roster_ready);
}
