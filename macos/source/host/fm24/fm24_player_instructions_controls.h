/* FM24 24.4.2 native instruction buttons, stepped bars, and pitch sectors. */

#include "fm24_player_instructions_visibility.h"

enum {
    PI_DRIBBLING = FOURCC('f','m','D','R'),
    PI_PASSING_RISK = FOURCC('f','m','R','R'),
    PI_SHOOTING = FOURCC('f','m','S','H'),
    PI_MOVEMENT = FOURCC('f','m','F','R'),
    PI_FORWARD_RUNS = FOURCC('f','m','F','W'),
    PI_BOX_ATTACK = FOURCC('f','m','B','X'),
    PI_BOX_LATERAL = FOURCC('f','m','B','L'),
    PI_BOX_DEPTH = FOURCC('f','m','B','D'),
    PI_PITCH_BACKGROUND = FOURCC('f','m','P','X'),
    PI_FOLLOW_POSITION = FOURCC('f','m','F','H'),
    PI_HOLD = FOURCC('h','o','l','d'),
    PI_ROAM = FOURCC('r','o','a','m'),
    PI_TACKLE = FOURCC('t','k','h','d'),
    PI_EASE_OFF = FOURCC('e','s','t','k'),
    PI_MARK_PLAYER = FOURCC('m','k','s','p'),
    PI_MARK_POSITION = FOURCC('m','k','p','p'),
    PI_DISABLED = FOURCC('d','i','s','a'),
    PI_HIDE_SECTOR = FOURCC('h','i','d','e'),
    PI_BACKGROUND = FOURCC('b','a','r','c'),
    PI_HINT = FOURCC('h','i','n','t'),
    PI_ITEMS = FOURCC('i','t','m','s'),
    PI_ITEM_INSTRUCTION = FOURCC('i','t','I','D'),
    PI_MOUSE_EVENTS = FOURCC('W','M','e','v'),
    PI_NAVIGATION_FOCUS = FOURCC('N','F','t','g'),
    PI_CLICK = FOURCC('c','l','k','e'),
    PI_CLDN = FOURCC('c','l','d','n'),
    PI_PASS_OUTFIELD = FOURCC('O','s','d','r'),
    PI_PASS_KEEPER = FOURCC('G','s','d','r'),
    PI_LEFT_POSITIONS = 0x111248,
};

typedef struct {
    unsigned option;
    uint32_t scope, group, widget;
} TacticsPiButton;

static const TacticsPiButton tactics_pi_buttons[] = {
    {3, PI_PLAYER_BALL, PI_PASSING_RISK, PI_HOLD},
    {4, PI_PLAYER_BALL, PI_PASSING_RISK, PI_ROAM},
    {5, PI_PLAYER_BALL, 0, FOURCC('c','r','m','o')},
    {6, PI_PLAYER_BALL, 0, FOURCC('c','r','l','o')},
    {7, PI_PLAYER_BALL, 0, FOURCC('c','r','d','e')},
    {8, PI_PLAYER_BALL, 0, FOURCC('c','r','b','y')},
    {11, PI_PLAYER_BALL, 0, FOURCC('c','r','c','e')},
    {12, PI_PLAYER_BALL, 0, FOURCC('c','r','t','m')},
    {13, PI_PLAYER_BALL, PI_DRIBBLING, PI_HOLD},
    {14, PI_PLAYER_BALL, PI_DRIBBLING, PI_ROAM},
    {18, PI_PLAYER_BALL, PI_SHOOTING, PI_HOLD},
    {19, PI_PLAYER_BALL, PI_SHOOTING, PI_ROAM},
    {23, PI_TEAM_BALL, PI_FORWARD_RUNS, FOURCC('i','0','2','3')},
    {24, PI_TEAM_BALL, PI_MOVEMENT, PI_ROAM},
    {PI_CHANNELS_OPTION, PI_TEAM_BALL, 0, PI_MOVE_CHANNELS},
    {31, PI_OPPOSITION, 0, PI_TACKLE},
    {32, PI_OPPOSITION, 0, PI_EASE_OFF},
    {33, PI_OPPOSITION, 0, FOURCC('m','k','t','g')},
    {34, PI_OPPOSITION, 0, PI_MARK_PLAYER},
    {35, PI_OPPOSITION, 0, PI_MARK_POSITION},
    {3, PI_KEEPER_BALL, PI_PASSING_RISK, PI_HOLD},
    {4, PI_KEEPER_BALL, PI_PASSING_RISK, PI_ROAM},
    {13, PI_KEEPER_BALL, PI_DRIBBLING, PI_HOLD},
    {14, PI_KEEPER_BALL, PI_DRIBBLING, PI_ROAM},
    {31, PI_KEEPER_OPPOSITION, 0, PI_TACKLE},
    {32, PI_KEEPER_OPPOSITION, 0, PI_EASE_OFF},
};

typedef uint32_t (*TacticsPiPackedColour)(void *, const Value *);
typedef void *(*TacticsPiColourType)(void);
typedef void (*TacticsPiApplyRecord)(void *, Fm24CompareRecord *);

static uint32_t tactics_pi_option_id(unsigned option) {
    return FOURCC('i','0','0' + option / 10,'0' + option % 10);
}

static void tactics_pi_record_int(Fm24CompareRecord *record, uint32_t field, int number) {
    Value value;
    NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, number);
    NATIVE(RecordSet, 0x4317874)(record, field, &value);
    destroy_value(&value);
}

static void tactics_pi_record_bool(Fm24CompareRecord *record, uint32_t field, bool flag) {
    Value value;
    NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, flag);
    NATIVE(RecordSet, 0x4317874)(record, field, &value);
    destroy_value(&value);
}

static const Value *tactics_pi_colour(void *dialog, Fm24PiState state) {
    // Native XML properties set by TACTICS_POSITION_INSTRUCTIONS_DIALOG
    // 0x1563e0 and read by its stock instruction colour chooser 0x15a508.
    static const size_t offsets[] = {
        [FM24_PI_UNAVAILABLE] = 0x370,
        [FM24_PI_UNSELECTED] = 0x340,
        [FM24_PI_SELECTED] = 0x330,
        [FM24_PI_HARDCODED] = 0x360,
        [FM24_PI_CONFLICT] = 0x350,
    };
    return (const Value *)((const unsigned char *)dialog + offsets[state]);
}

static Value tactics_pi_colour_value(void *dialog, Fm24PiState state) {
    void *type = NATIVE(TacticsPiColourType, 0x2b9bd00)();
    const uint32_t packed = NATIVE(TacticsPiPackedColour, 0x2b9becc)(
        type, tactics_pi_colour(dialog, state));
    return (Value){.storage = {(uintptr_t)type, packed}};
}

static void tactics_pi_record_colour(void *dialog, Fm24CompareRecord *record,
                                     uint32_t field, Fm24PiState state) {
    Value colour = tactics_pi_colour_value(dialog, state);
    NATIVE(RecordSet, 0x4317874)(record, field, &colour);
    destroy_value(&colour);
}

static void tactics_pi_style_colour(void *dialog, void *widget, Fm24PiState state) {
    Value colour = tactics_pi_colour_value(dialog, state);
    // The stock dialog's button painter at 0x15b09c writes rrep, which
    // BUTTON's property dispatcher at 0x2df8268 routes to its red channel.
    METHOD(WidgetProperty, widget, 0x80)(widget, FOURCC('r','r','e','p'), &colour);
    destroy_value(&colour);
}

static void tactics_pi_input(void *widget, bool interactive) {
    if (!widget) {
        return;
    }
    // Keep the native recolour visible and disable pointer and focus input
    // without applying the separate greyed-out widget appearance.
    // The dialog handler also validates edits against the current FM27 rules.
    tactics_role_controls(widget, true);
    Value value;
    NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, interactive);
    METHOD(WidgetProperty, widget, 0x80)(widget, PI_MOUSE_EVENTS, &value);
    METHOD(WidgetProperty, widget, 0x80)(widget, PI_NAVIGATION_FOCUS, &value);
    destroy_value(&value);
}

static void tactics_pi_style_button(void *dialog, void *widget, const Fm24PiDraft *draft,
                                    unsigned option, bool editable, bool keep_zone) {
    if (!widget) {
        return;
    }
    const Fm24PiState state = fm24_pi_display_state(draft, option);
    const bool available = fm24_pi_can_edit(draft, option);
    tactics_role_hide(widget, !keep_zone && fm24_pi_state(draft, option) == FM24_PI_UNAVAILABLE);
    tactics_pi_input(widget, editable && available);
    tactics_pi_style_colour(dialog, widget, state);
}

static void tactics_pi_set_selected(void *widget, unsigned option, uint32_t target) {
    Value value;
    if (option == FM24_PI_MARK_PLAYER) {
        NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, target ? (int)target - 1 : -1);
    } else {
        NATIVE(Fm24ComparePropertyUInt, 0x431fcc8)(&value, target);
    }
    METHOD(WidgetProperty, widget, 0x80)(widget, FOURCC('s','l','c','t'), &value);
    destroy_value(&value);
}

static Value tactics_pi_click_event(uint32_t event_id) {
    Fm24CompareEvent click;
    NATIVE(Fm24CompareEventInit, 0x2b6e5f8)(&click, event_id, 0);
    // The event's first 24 bytes are a RECORD, as copied by stock PI 0x15a3b0.
    Fm24CompareRecord record;
    memcpy(&record, &click, sizeof record);
    Value value;
    NATIVE(Fm24ComparePropertyRecord, 0x4320270)(&value, &record);
    NATIVE(Fm24CompareEventDestroy, 0x4317348)(&click);
    return value;
}

static void tactics_pi_widget_click(void *widget, uint32_t event_id) {
    if (widget) {
        Value click = tactics_pi_click_event(event_id);
        METHOD(WidgetProperty, widget, 0x80)(widget, PI_CLICK, &click);
        destroy_value(&click);
    }
}

static void tactics_pi_style_chart(void *dialog, void *chart, const Fm24PiDraft *draft,
                                   const unsigned options[3], const uint32_t labels[3],
                                   int angle, bool spacer, bool editable) {
    // The PI modal initializes this ref-counted menu Value type before the
    // stock pie chart is populated. Use the same `itms`/`barc` input here.
    if (!tactics_pi_widget_visible(dialog, chart) || !*(const uint8_t *)(fm_image + 0x525d8c0)) {
        return;
    }
    TrainingMenuItem *menu = training_make_group(FOURCC('N','U','L','L'));
    if (!menu) {
        return;
    }
    tactics_pi_record_int(&menu->properties, FOURCC('s','t','A','N'), angle);
    bool complete = true;
    bool has_choice = false;
    for (unsigned sector = 0; sector < (spacer ? 4u : 3u); ++sector) {
        const unsigned option = sector < 3 ? options[sector] : 0;
        const Fm24PiState state = fm24_pi_display_state(draft, option);
        const char *text = option ? tactics_instruction_text(option) : "";
        const bool available = option && fm24_pi_can_edit(draft, option);
        const bool enabled = editable && available;
        const uint32_t event_id = tactics_pi_option_id(option);
        TrainingMenuItem *item = training_make_leaf(text, enabled ? event_id : 0, option, 0, false);
        if (!item) {
            complete = false;
            break;
        }
        tactics_pi_record_int(&item->properties, DISPLAY_VALUE, option == 17 ? 2 : 1);
        // Preserve actual sectors, including unavailable ones, so their
        // positions agree with the static pitch and labels after role changes.
        tactics_pi_record_bool(&item->properties, PI_HIDE_SECTOR, false);
        tactics_pi_record_bool(&item->properties, PI_DISABLED, !enabled);
        if (!option) {
            void *type = NATIVE(TacticsPiColourType, 0x2b9bd00)();
            const uint32_t neutral = *(const uint32_t *)(fm_image + 0x53010220);
            Value colour = {.storage = {(uintptr_t)type, neutral}};
            NATIVE(RecordSet, 0x4317874)(&item->properties, PI_BACKGROUND, &colour);
            destroy_value(&colour);
        } else {
            tactics_pi_record_colour(dialog, &item->properties, PI_BACKGROUND, state);
        }
        training_record_string(&item->properties, PI_HINT, text);
        // PIE_CHART dispatches clke, while an ordinary popup uses evid.
        if (enabled) {
            Value click = tactics_pi_click_event(event_id);
            NATIVE(RecordSet, 0x4317874)(&item->properties, PI_CLICK, &click);
            destroy_value(&click);
        }
        training_add_item(menu, item);
        if (option) {
            void *label = find_descendant(chart, labels[sector]);
            tactics_role_hide(label, false);
            tactics_role_set_text(label, text);
            tactics_role_controls(label, enabled);
            if (enabled) {
                tactics_pi_widget_click(label, event_id);
            }
        }
        has_choice |= enabled;
    }
    if (complete) {
        atomic_fetch_add_explicit(&menu->references, 1, memory_order_relaxed);
        Value data = {.storage = {fm_image + 0x525d8b0, (uintptr_t)menu}};
        METHOD(WidgetProperty, chart, 0x80)(chart, PI_ITEMS, &data);
        destroy_value(&data);
        tactics_pi_input(chart, has_choice);
    }
    training_release_item(menu);
}

static void tactics_pi_style_slider(void *dialog, void *slider, const Fm24PiDraft *draft,
                                    unsigned low, unsigned high, bool editable) {
    if (!slider) {
        return;
    }
    const Fm24PiState low_state = fm24_pi_display_state(draft, low);
    const Fm24PiState high_state = fm24_pi_display_state(draft, high);
    tactics_role_hide(slider, fm24_pi_state(draft, low) == FM24_PI_UNAVAILABLE &&
                     fm24_pi_state(draft, high) == FM24_PI_UNAVAILABLE);
    const bool low_available = fm24_pi_can_edit(draft, low);
    const bool high_available = fm24_pi_can_edit(draft, high);
    const bool low_editable = editable && low_available;
    const bool high_editable = editable && high_available;
    const int current = (low_state == FM24_PI_SELECTED || low_state == FM24_PI_HARDCODED) ? 1
        : (high_state == FM24_PI_SELECTED || high_state == FM24_PI_HARDCODED) ? 3 : 2;
    const int minimum = low_editable || current == 1 ? 1 : high_state == FM24_PI_HARDCODED ? 3 : 2;
    const int maximum = high_editable || current == 3 ? 3 : low_state == FM24_PI_HARDCODED ? 1 : 2;
    Fm24CompareRecord levels, properties;
    NATIVE(RecordInit, 0x4316534)(&levels);
    NATIVE(RecordInit, 0x4316534)(&properties);
    // FM24's stepped bar reads sLPR[i] as {text, hint, barc, layo}.
    for (unsigned level = 1; level <= 3; ++level) {
        Fm24CompareRecord record;
        NATIVE(RecordInit, 0x4316534)(&record);
        const unsigned option = level == 1 ? low : level == 3 ? high : 0;
        const char *text = option ? fm27_instruction_options[option].name.chinese : "默认";
        training_record_string(&record, ROLE_TEXT, text);
        training_record_string(&record, PI_HINT, option ? tactics_instruction_text(option) : text);
        tactics_pi_record_int(&record, FOURCC('l','a','y','o'), 1);
        const Fm24PiState state = level == 1 ? low_state : level == 3 ? high_state : FM24_PI_UNSELECTED;
        tactics_pi_record_colour(dialog, &record, PI_BACKGROUND, state);
        Value value;
        NATIVE(Fm24ComparePropertyRecord, 0x4320270)(&value, &record);
        NATIVE(RecordSet, 0x4317874)(&levels, level, &value);
        destroy_value(&value);
        NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&record);
    }
    Value value;
    NATIVE(Fm24ComparePropertyRecord, 0x4320270)(&value, &levels);
    NATIVE(RecordSet, 0x4317874)(&properties, FOURCC('s','L','P','R'), &value);
    destroy_value(&value);
    tactics_pi_record_int(&properties, FOURCC('d','f','l','v'), 2);
    tactics_pi_record_int(&properties, FOURCC('m','i','n','v'), 1);
    tactics_pi_record_int(&properties, FOURCC('m','a','x','v'), 3);
    tactics_pi_record_int(&properties, FOURCC('m','n','A','v'), minimum);
    tactics_pi_record_int(&properties, FOURCC('m','x','A','v'), maximum);
    tactics_pi_record_int(&properties, DISPLAY_VALUE, current);
    NATIVE(TacticsPiApplyRecord, 0x4275340)((unsigned char *)slider + 0x38, &properties);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&properties);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&levels);
    tactics_pi_input(slider, low_editable || high_editable);
    const Fm24PiState active = current == 1 ? low_state : current == 3 ? high_state :
        low_available || high_available ? FM24_PI_UNSELECTED : FM24_PI_UNAVAILABLE;
    const Value *colour = tactics_pi_colour(dialog, active);
    METHOD(WidgetProperty, slider, 0x80)(slider, FOURCC('H','b','C','L'), colour);
    METHOD(WidgetProperty, slider, 0x80)(slider, FOURCC('b','a','v','c'), colour);
}

#define PI_OPTION(option) (UINT64_C(1) << (option))
#define PI_OPTIONS(first, last) (PI_OPTION((last) + 1) - PI_OPTION(first))

static bool tactics_pi_active_column(uint32_t column, bool in_possession, bool keeper) {
    if (keeper) {
        return column == (in_possession ? PI_KEEPER_BALL : PI_KEEPER_OPPOSITION);
    }
    return in_possession ? column == PI_TEAM_BALL || column == PI_PLAYER_BALL
                         : column == PI_OPPOSITION;
}

static void tactics_pi_render_sections(void *dialog, uint64_t relevant, bool in_possession, bool keeper) {
    static const struct { uint32_t column, section; uint64_t options; } sections[] = {
        {PI_OPPOSITION, FOURCC('f','m','P','R'), PI_OPTIONS(29, 30) | PI_OPTION(33)},
        {PI_OPPOSITION, FOURCC('f','m','T','K'), PI_OPTIONS(31, 32)},
        {PI_KEEPER_OPPOSITION, FOURCC('f','m','T','K'), PI_OPTIONS(31, 32)},
        {PI_OPPOSITION, FOURCC('M','K','S','P'), PI_OPTION(34)},
        {PI_OPPOSITION, FOURCC('f','m','M','P'), PI_OPTION(35)},
        {PI_TEAM_BALL, PI_FORWARD_RUNS, PI_OPTION(23)},
        {PI_TEAM_BALL, PI_MOVEMENT, PI_OPTION(24)},
        {PI_TEAM_BALL, FOURCC('f','m','E','X'), PI_OPTIONS(20, 21) | PI_OPTION(28)},
        {PI_TEAM_BALL, PI_BOX_ATTACK, PI_OPTIONS(36, 42)},
        {PI_TEAM_BALL, PI_BOX_LATERAL, PI_OPTIONS(36, 40)},
        {PI_TEAM_BALL, PI_BOX_DEPTH, PI_OPTIONS(41, 42)},
        {PI_PLAYER_BALL, FOURCC('f','m','C','R'), PI_OPTIONS(5, 12)},
        {PI_PLAYER_BALL, FOURCC('f','m','C','F'), PI_OPTIONS(5, 8)},
        {PI_PLAYER_BALL, FOURCC('c','r','f','q'), PI_OPTIONS(5, 6)},
        {PI_PLAYER_BALL, FOURCC('c','r','f','o'), PI_OPTIONS(7, 8)},
        {PI_PLAYER_BALL, FOURCC('c','r','a','i'), PI_OPTIONS(9, 12)},
        {PI_PLAYER_BALL, FOURCC('f','m','D','I'), PI_OPTIONS(1, 2)},
        {PI_KEEPER_BALL, FOURCC('f','m','D','I'), PI_OPTIONS(1, 2)},
        {PI_PLAYER_BALL, PI_PASSING_RISK, PI_OPTIONS(3, 4)},
        {PI_KEEPER_BALL, PI_PASSING_RISK, PI_OPTIONS(3, 4)},
        {PI_PLAYER_BALL, PI_DRIBBLING, PI_OPTIONS(13, 14)},
        {PI_KEEPER_BALL, PI_DRIBBLING, PI_OPTIONS(13, 14)},
        {PI_PLAYER_BALL, PI_SHOOTING, PI_OPTIONS(18, 19)},
    };
    for (size_t i = 0; i < sizeof sections / sizeof *sections; ++i) {
        if (!tactics_pi_active_column(sections[i].column, in_possession, keeper)) {
            continue;
        }
        void *column = find_descendant(dialog, sections[i].column);
        const uint32_t section_id = sections[i].section;
        void *section = find_descendant(column, section_id);
        const bool hidden = !(relevant & sections[i].options);
        tactics_role_hide(section, hidden);
        if (section_id == PI_BOX_LATERAL || section_id == PI_BOX_DEPTH ||
            section_id == FOURCC('c','r','a','i')) {
            tactics_role_hide(find_descendant(section, PI_PITCH_BACKGROUND), hidden);
        }
    }
    if (in_possession && !keeper) {
        void *player_ball = find_descendant(dialog, PI_PLAYER_BALL);
        void *passing = find_descendant(player_ball, FOURCC('f','m','D','I'));
        tactics_role_hide(widget_parent(passing), !(relevant & PI_OPTIONS(1, 4)));
    }
}

static void tactics_pi_render_controls(void *dialog, const Fm24PiDraft *draft, bool editable, bool keeper) {
    const bool in_possession = draft->phase == FM27_IN_POSSESSION;
    const Fm27RoleInstructions *rules = draft->current.role ? &draft->current.role->instructions : NULL;
    const uint64_t relevant = rules ? fm24_pi_phase_options(draft->phase) &
        (rules->available | rules->hardcoded | rules->opposed_to_default) : 0;
    tactics_pi_render_phase(dialog, draft, keeper);
    tactics_pi_render_sections(dialog, relevant, in_possession, keeper);
    for (size_t i = 0; i < sizeof tactics_pi_buttons / sizeof *tactics_pi_buttons; ++i) {
        const TacticsPiButton *button = &tactics_pi_buttons[i];
        if (!tactics_pi_active_column(button->scope, in_possession, keeper)) {
            continue;
        }
        void *scope = find_descendant(dialog, button->scope);
        if (button->group) {
            scope = find_descendant(scope, button->group);
        }
        void *widget = find_descendant(scope, button->widget);
        tactics_pi_style_button(dialog, widget, draft, button->option, editable,
                               button->option == 11 || button->option == 12);
        if (widget && (button->option == FM24_PI_MARK_PLAYER || button->option == FM24_PI_MARK_POSITION)) {
            const bool selected = draft->current.instructions & PI_OPTION(button->option);
            tactics_pi_set_selected(widget, button->option, selected ? draft->current.marking_target : 0);
        } else {
            tactics_role_set_text(widget, fm27_instruction_options[button->option].name.chinese);
        }
    }
    if (keeper && in_possession) {
        void *keeper_ball = find_descendant(dialog, PI_KEEPER_BALL);
        tactics_pi_style_slider(dialog, find_descendant(keeper_ball, PI_PASS_KEEPER), draft, 1, 2, editable);
    }
    if (!keeper && !in_possession) {
        void *opposition = find_descendant(dialog, PI_OPPOSITION);
        tactics_pi_style_slider(dialog, find_descendant(opposition, PI_CLDN), draft, 30, 29, editable);
    }
    if (keeper || !in_possession) {
        return;
    }
    const bool left = draft->menu.position && (draft->menu.position->position_mask & PI_LEFT_POSITIONS);
    void *team_ball = find_descendant(dialog, PI_TEAM_BALL);
    void *player_ball = find_descendant(dialog, PI_PLAYER_BALL);
    // FM24's Hold Position control here is the neutral alternative to roaming.
    // FM27 option 23 is a Forward Runs instruction with its own widget.
    void *follow = find_descendant(find_descendant(team_ball, PI_MOVEMENT), PI_HOLD);
    if (follow) {
        const bool roam_selected = (draft->current.instructions & PI_OPTION(24)) != 0;
        const bool can_follow = roam_selected && fm24_pi_can_edit(draft, 24);
        tactics_role_hide(follow, !(relevant & PI_OPTION(24)));
        tactics_role_set_text(follow, "坚守位置");
        tactics_pi_input(follow, editable && can_follow);
        tactics_pi_style_colour(dialog, follow, can_follow ? FM24_PI_UNSELECTED : FM24_PI_UNAVAILABLE);
        tactics_pi_widget_click(follow, PI_FOLLOW_POSITION);
    }
    void *near_post = find_descendant(player_ball, left ? FOURCC('l','e','f','t') : FOURCC('r','i','g','h'));
    void *far_post = find_descendant(player_ball, left ? FOURCC('r','i','g','h') : FOURCC('l','e','f','t'));
    tactics_pi_style_button(dialog, near_post, draft, 9, editable, true);
    tactics_role_set_text(near_post, fm27_instruction_options[9].name.chinese);
    tactics_pi_style_button(dialog, far_post, draft, 10, editable, true);
    tactics_role_set_text(far_post, fm27_instruction_options[10].name.chinese);
    tactics_pi_widget_click(near_post, tactics_pi_option_id(9));
    tactics_pi_widget_click(far_post, tactics_pi_option_id(10));
    tactics_pi_style_slider(dialog, find_descendant(player_ball, PI_PASS_OUTFIELD), draft, 1, 2, editable);
    tactics_pi_style_chart(dialog, find_descendant(team_ball, PI_POSITIONING_CHART), draft,
        (unsigned[]){left ? PI_WIDE_OPTION : PI_NARROW_OPTION, PI_FORWARD_OPTION,
                     left ? PI_NARROW_OPTION : PI_WIDE_OPTION},
        (uint32_t[]){FOURCC('p','l','T','X'), FOURCC('g','f','T','X'), FOURCC('p','r','T','X')},
        -135, true, editable);
    tactics_pi_style_chart(dialog, find_descendant(player_ball, PI_MOVEMENT_CHART), draft,
        (unsigned[]){17, left ? 15 : 16, left ? 16 : 15},
        (uint32_t[]){FOURCC('h','u','T','X'), FOURCC('m','l','T','X'), FOURCC('m','r','T','X')},
        90, false, editable);

    void *extra = find_descendant(team_ball, FOURCC('f','m','E','X'));
    const unsigned extra_options[] = {20, 21, 28};
    for (size_t i = 0; i < sizeof extra_options / sizeof *extra_options; ++i) {
        const unsigned option = extra_options[i];
        tactics_pi_style_button(dialog, find_descendant(extra, tactics_pi_option_id(option)), draft,
                                option, editable, false);
    }
    void *box = find_descendant(team_ball, PI_BOX_ATTACK);
    for (unsigned option = 36; option < FM24_ROLE_OPTION_COUNT; ++option) {
        tactics_pi_style_button(dialog, find_descendant(box, tactics_pi_option_id(option)),
                                draft, option, editable, true);
    }
}

static unsigned tactics_pi_event_option(const Fm24CompareEvent *event) {
    const Value *value = record_property(event, PI_ITEM_INSTRUCTION);
    if (!value || !NATIVE(RoleValueBool, 0x4320ca8)(value)) {
        return 0;
    }
    const char *key = NATIVE(RoleStringChars, 0x42a4220)(&value->storage[1]);
    if (!key) {
        return 0;
    }
    while (*key == ' ') {
        ++key;
    }
    for (unsigned option = 1; option < FM24_ROLE_OPTION_COUNT; ++option) {
        if (strcmp(key, fm27_instruction_options[option].key) == 0) {
            return option;
        }
    }
    return 0;
}

static bool tactics_pi_control_event(void *dialog, Fm24PiDraft *draft, bool editable,
                                     uint32_t id, Fm24CompareEvent *event) {
    (void)dialog;
    unsigned option = 0;
    switch (id) {
    case PI_FOLLOW_POSITION:
        if (editable && (draft->current.instructions & PI_OPTION(24))) {
            fm24_pi_toggle(draft, 24);
        }
        return true;
    case FOURCC('s','p','s','l'): {
        const Value *value = record_property(event, FOURCC('T','c','I','x'));
        const int32_t raw = value ? NATIVE(ValueInt, 0x43208e8)(value) : -2;
        if (editable && raw >= -1 && raw <= 127) {
            fm24_pi_set_mark_target(draft, FM24_PI_MARK_PLAYER, (uint32_t)(raw + 1));
        }
        return true;
    }
    case FOURCC('s','p','s','p'): {
        const Value *value = record_property(event, FOURCC('P','t','p','c'));
        if (editable && value) {
            fm24_pi_set_mark_target(draft, FM24_PI_MARK_POSITION, property_tag(value));
        }
        return true;
    }
    case FOURCC('c','l','d','C'):
    case FOURCC('p','s','d','C'): {
        const unsigned low = id == FOURCC('c','l','d','C') ? 30 : 1;
        const unsigned high = id == FOURCC('c','l','d','C') ? 29 : 2;
        const Value *value = record_property(event, DISPLAY_VALUE);
        const int level = value ? NATIVE(OverviewValueByte, 0x4320848)(value) : -1;
        if (editable && level >= 1 && level <= 3) {
            option = level == 1 ? low : level == 3 ? high : 0;
            const uint64_t chosen = draft->current.instructions &
                ((UINT64_C(1) << low) | (UINT64_C(1) << high));
            if (!option && chosen) {
                fm24_pi_toggle(draft, (unsigned)__builtin_ctzll(chosen));
            } else if (option && chosen != (UINT64_C(1) << option)) {
                fm24_pi_toggle(draft, option);
            }
        }
        return true;
    }
    case FOURCC('s','e','l','e'):
        option = event ? tactics_pi_event_option(event) : 0;
        break;
    case FOURCC('c','r','m','i'):
    case FOURCC('e','v','s','r'):
    case FOURCC('e','v','s','d'):
    case FOURCC('S','e','P','r'):
    case FOURCC('L','o','P','C'):
    case FOURCC('L','o','P','r'):
    case FOURCC('S','a','P','A'):
    case FOURCC('S','a','P','C'):
    case FOURCC('S','a','P','r'):
    case FOURCC('M','a','P','C'):
    case FOURCC('M','a','P','X'):
    case FOURCC('M','a','P','r'):
        return true;
    default:
        for (option = 1; option < FM24_ROLE_OPTION_COUNT; ++option) {
            if (id == tactics_pi_option_id(option)) {
                break;
            }
        }
        if (option == FM24_ROLE_OPTION_COUNT) {
            return false;
        }
        break;
    }
    if (editable && option && option != FM24_PI_MARK_PLAYER && option != FM24_PI_MARK_POSITION) {
        fm24_pi_toggle(draft, option);
    }
    return true;
}

#undef PI_OPTIONS
#undef PI_OPTION
