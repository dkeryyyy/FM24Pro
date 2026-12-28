/* FM24 24.4.2 arm64 TACTICS_POSITION_INSTRUCTIONS_DIALOG. */

enum {
    TACTICS_PI_DIALOG_VTABLE = 0x4f2eb00,
    TACTICS_PI_CONTEXT_OFFSET = 0x2c0,
    TACTICS_PI_POSITION_OFFSET = 0x2d0,
    TACTICS_PI_PLAYERS_OFFSET = 0x2d8,
    TACTICS_PI_ROLE_BOX = FOURCC('f','m','M','B'),
    TACTICS_PI_STOCK_ROLE_BOX = FOURCC('f','m','M','L'),
    TACTICS_PI_MENTALITY_BOX = FOURCC('f','m','M','e'),
    TACTICS_PI_ROLE_POPUP = FOURCC('f','m','M','R'),
    TACTICS_PI_ROLE_EVENT = FOURCC('f','m','M','S'),
    TACTICS_PI_DESCRIPTION = FOURCC('r','o','l','D'),
    TACTICS_PI_WIDTH = FOURCC('w','i','d','t'),
    TACTICS_PI_CONFIRM = FOURCC('o','k',' ',' '),
    TACTICS_PI_CANCEL = FOURCC('c','a','n','c'),
};

typedef bool (*TacticsPiOpenDialog)(void *, Fm24CompareEvent *);
typedef int32_t (*TacticsPiSlotIndex)(const void *, int32_t, bool);
typedef int32_t (*TacticsPiCardIndex)(void *, int32_t);
typedef void (*TacticsPiDraw)(void *, void *);

typedef struct {
    TacticsRoleSource source;
    void *popover;
    bool personal;
} TacticsPiOrigin;

typedef struct TacticsPiDialog {
    struct TacticsPiDialog *next;
    void *dialog;
    TacticsPiOrigin origin;
    const void *game;
    uint32_t generation;
    Fm24PiDraft draft;
    TrainingMenuItem *menu_root;
    Fm27StarRange stars[FM27_ROLE_MENU_MAX];
    Fm24PiSelection undo[32];
    size_t undo_count;
    const char *error;
    bool rendering;
    bool closing;
} TacticsPiDialog;

static TacticsPiDialog *tactics_pi_dialogs;
static _Thread_local const TacticsPiOrigin *tactics_pi_pending;
static bool tactics_pi_hooks_ready;

#include "fm24_player_instructions_controls.h"

static TacticsPiDialog *tactics_pi_binding(void *dialog) {
    for (TacticsPiDialog *binding = tactics_pi_dialogs; binding; binding = binding->next) {
        if (binding->dialog == dialog) {
            return binding;
        }
    }
    return NULL;
}

static bool tactics_pi_source(void *owner, int32_t index, bool translated_index, TacticsRoleSource *source) {
    if (!owner || !tactics_roles_current()) {
        return false;
    }
    for (size_t i = 0; i < 2; ++i) {
        void *pitch = tactics_roles_pitches[i];
        const uint32_t id = i ? NATIVE_RIGHT_PITCH : LEFT_PITCH;
        TacticsRolePitch state;
        if (!pitch || pitch_tactic(pitch) != owner ||
            !tactics_role_pitch_state(pitch, id, tactics_roles_primary_index, &state)) {
            continue;
        }
        void *cards = METHOD(PitchCards, pitch, 0x208)(pitch, 0);
        if (!cards) {
            return false;
        }
        const bool match = translated_index && METHOD(TacticPredicate, owner, 0x80)(owner);
        const size_t count = NATIVE(WidgetChildCount, 0x2c06d3c)(cards);
        for (size_t j = 0; j < count; ++j) {
            void *card = NATIVE(WidgetChildAt, 0x2c0885c)(cards, j);
            if (!overview_class(card, LEFT_CARD_VTABLE)) {
                continue;
            }
            const int32_t slot = card_slot(card);
            if (!native_slot(slot)) {
                continue;
            }
            // The pitch card passes +0x1d2 as TsIx. The native dialog opener
            // translates it via 0x20c7640 before storing the position.
            const int32_t native_index = translated_index ? NATIVE(TacticsPiSlotIndex, 0x20c7640)(
                (const unsigned char *)owner + 0x360, roster_index(owner, slot), match) : slot;
            if (native_index == index) {
                tactics_role_card_source(card, id, &state, source);
                return source->menu.count != 0;
            }
        }
    }
    return false;
}

static bool tactics_pi_live_source(const TacticsPiDialog *binding, TacticsRoleSource *source) {
    const TacticsRoleSource *initial = &binding->origin.source;
    return binding->game == right_game && binding->generation == right_generation &&
        tactics_pi_source(initial->owner, (int32_t)initial->key.slot - 1, false, source) &&
        source->player == initial->player && fm24_tactics_role_same_key(&source->key, &initial->key) &&
        tactics_role_same_menu(&source->menu, &initial->menu);
}

static bool tactics_pi_menu(void *popup, TacticsPiDialog *binding) {
    if (!overview_class(popup, TRAINING_GENERIC_POPUP_VTABLE)) {
        return false;
    }
    TrainingMenuItem *root = training_root(popup);
    if (!root) {
        return false;
    }
    const Fm24PiDraft *draft = &binding->draft;
    const uint32_t token = (uint32_t)draft->current.role->role_index + 1;
    const TrainingMenuChildren *children = training_children(root);
    const size_t count = children->begin ? (size_t)(children->end - children->begin) : 0;
    const bool rebuild = root != binding->menu_root || !count || count != draft->menu.count ||
        training_unsigned(&(*children->begin)->properties, TRAINING_CHOICE) != 1;
    if (rebuild) {
        TrainingMenuItem *items[FM27_ROLE_MENU_MAX];
        size_t i = 0;
        while (i < draft->menu.count) {
            const Fm27PositionRole *candidate = draft->menu.rows[i];
            const Fm27Role *role = &fm27_roles[candidate->role_index];
            items[i] = training_make_leaf(role->name.chinese, TACTICS_PI_ROLE_EVENT,
                                          (uint32_t)i + 1, 0, false);
            if (!items[i]) {
                break;
            }
            training_record_string(&items[i]->properties, PI_HINT, role->overview_hint_chinese);
            ++i;
        }
        training_replace_children(root, items, i, i == draft->menu.count);
        if (i != draft->menu.count) {
            return false;
        }
        binding->menu_root = root;
    }
    if (rebuild || training_unsigned(&root->properties, TRAINING_CAPTION) != token) {
        for (size_t i = 0; i < draft->menu.count; ++i) {
            TrainingMenuItem *item = children->begin[i];
            const bool selected = draft->menu.rows[i] == draft->current.role;
            const Fm27StarRange stars = binding->stars[i];
            if (stars.upper) {
                training_role_stars(&item->properties, stars, selected);
            } else {
                training_record_checked(item, selected);
            }
        }
        // Keep the menu items alive while the native popup completes selection.
        const Fm27Role *selected = &fm27_roles[draft->current.role->role_index];
        overview_set_text(popup, ROLE_TEXT, selected->name.chinese);
        overview_set_text(popup, PI_HINT, selected->overview_hint_chinese);
        training_record_integer(&root->properties, TRAINING_CAPTION, token);
    }
    return true;
}

static void tactics_pi_size(const TacticsPiDialog *binding) {
    // The native dialog forwards widt to its content panel, which the modal
    // frame fits and centres during layout.
    const Fm24PiLayout layout = fm24_pi_layout(&binding->draft);
    Value value;
    NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, layout.width);
    METHOD(WidgetProperty, binding->dialog, 0x80)(binding->dialog, TACTICS_PI_WIDTH, &value);
    destroy_value(&value);
}

static void tactics_pi_render(TacticsPiDialog *binding, bool layout) {
    if (!binding || binding->rendering || binding->closing || !binding->draft.current.role) {
        return;
    }
    binding->rendering = true;
    void *dialog = binding->dialog;
    TacticsRoleSource source;
    const bool editable = tactics_pi_live_source(binding, &source) && tactics_role_editable(&source);
    void *popup = find_descendant(dialog, TACTICS_PI_ROLE_POPUP);
    const bool menu_ready = tactics_pi_menu(popup, binding);
    void *top = find_descendant(dialog, FOURCC('m','e','n','C'));
    tactics_role_hide(widget_parent(top), false);
    tactics_role_hide(find_descendant(dialog, TACTICS_PI_STOCK_ROLE_BOX), true);
    tactics_role_hide(find_descendant(dialog, TACTICS_PI_ROLE_BOX), false);
    tactics_role_hide(find_descendant(dialog, FOURCC('f','m','D','u')), true);
    tactics_role_hide(find_descendant(dialog, TACTICS_PI_MENTALITY_BOX), true);
    tactics_role_hide(find_descendant(dialog, FOURCC('p','r','e','s')), true);
    tactics_role_controls(popup, editable && menu_ready);

    const Fm27Role *role = &fm27_roles[binding->draft.current.role->role_index];
    const Fm24PiLayout mode = fm24_pi_layout(&binding->draft);
    void *description = find_descendant(dialog, TACTICS_PI_DESCRIPTION);
    const char *error = binding->error ? binding->error :
        !editable ? "当前阵容不可编辑。" : !menu_ready ? "角色菜单载入失败。" : NULL;
    if (error) {
        char message[4096];
        snprintf(message, sizeof message, "%s\n\n%s", error, role->overview_hint_chinese);
        tactics_role_set_text(description, message);
    } else {
        tactics_role_set_text(description, role->overview_hint_chinese);
    }
    // rolD is the text field already attached to the native scroll viewport.
    tactics_role_hide(widget_parent(description), false);
    tactics_role_hide(description, false);
    tactics_pi_render_controls(dialog, &binding->draft, editable && menu_ready, mode.keeper);
    tactics_role_controls(find_descendant(dialog, TACTICS_PI_CONFIRM), editable && menu_ready);
    tactics_role_controls(find_descendant(dialog, FOURCC('u','n','d','o')), editable && binding->undo_count);
    tactics_role_controls(find_descendant(dialog, FOURCC('r','e','v','t')), editable && fm24_pi_changed(&binding->draft));
    tactics_role_controls(find_descendant(dialog, FOURCC('c','l','e','a')), editable && binding->draft.current.instructions);
    if (layout) {
        NATIVE(RoleLayout, 0x2ebe270)(dialog, false, false, false);
        binding = tactics_pi_binding(dialog);
        if (binding) {
            tactics_pi_render_phase(dialog, &binding->draft, mode.keeper);
        }
    }
    if (binding) {
        binding->rendering = false;
    }
}

static TacticsPiDialog *tactics_pi_bind(void *dialog) {
    if (!find_descendant(dialog, TACTICS_PI_ROLE_BOX)) {
        return NULL;
    }
    const unsigned char *native = dialog;
    void *owner;
    memcpy(&owner, native + TACTICS_PI_CONTEXT_OFFSET, sizeof owner);
    TacticsPiOrigin origin = {0};
    if (tactics_pi_pending && owner == tactics_pi_pending->source.owner) {
        origin = *tactics_pi_pending;
    } else if (!tactics_pi_source(owner, (int8_t)native[TACTICS_PI_POSITION_OFFSET], true, &origin.source)) {
        return NULL;
    } else {
        const Fm24CompareList *players = (const void *)(native + TACTICS_PI_PLAYERS_OFFSET);
        if (players->storage[0] != players->storage[1]) {
            if (players->storage[1] - players->storage[0] != sizeof(uint64_t) || !origin.source.player) {
                return NULL;
            }
            typedef const Value *(*TacticsPiListAt)(const Fm24CompareList *, size_t);
            const Value *player = NATIVE(TacticsPiListAt, 0x431d518)(players, 0);
            if (property_integer(player) != native_starter(owner, (int32_t)origin.source.key.slot - 1)) {
                return NULL;
            }
            origin.personal = true;
        }
    }
    tactics_roles_update_save();
    Fm24TacticsRoleRecord key = origin.source.key;
    key.uid = origin.personal ? origin.source.player : 0;
    Fm24PiSelection choice = fm24_tactics_selection_override(&tactics_roles, &origin.source.menu, key);
    if (!choice.role) {
        choice.role = origin.source.menu.rows[0];
    }
    TacticsRoleView ratings = {.menu = origin.source.menu};
    tactics_role_view_ratings(&origin.source, &ratings);
    TacticsPiDialog *binding = malloc(sizeof *binding);
    if (!binding) {
        return NULL;
    }
    *binding = (TacticsPiDialog){
        .next = tactics_pi_dialogs, .dialog = dialog, .origin = origin,
        .game = right_game, .generation = right_generation,
        .draft = {.menu = ratings.menu, .phase = (Fm27RolePhase)key.phase,
                  .original = choice, .current = choice},
    };
    tactics_pi_dialogs = binding;
    memcpy(binding->stars, ratings.stars, sizeof ratings.stars);
    for (size_t row = 0; row < ratings.menu.count; ++row) {
        binding->draft.remembered[row] = tactics_pi_recall(&origin.source.menu, key, ratings.menu.rows[row]);
        if (ratings.menu.rows[row] == choice.role) {
            fm24_pi_choose_role(&binding->draft, row);
            binding->draft.original = binding->draft.current;
        }
    }
    TACTICS_ROLE_TRACE("PI open dialog=%p pitch=%08x slot=%u player=%u tactic=%u personal=%d roles=%zu\n",
        dialog, origin.source.pitch, key.slot, origin.source.player, key.tactic, origin.personal,
        origin.source.menu.count);
    return binding;
}

static void tactics_pi_push_undo(TacticsPiDialog *binding, Fm24PiSelection previous) {
    const size_t limit = sizeof binding->undo / sizeof *binding->undo;
    if (binding->undo_count == limit) {
        memmove(binding->undo, binding->undo + 1, (limit - 1) * sizeof *binding->undo);
        --binding->undo_count;
    }
    binding->undo[binding->undo_count++] = previous;
}

static bool tactics_pi_save(TacticsPiDialog *binding) {
    TacticsRoleSource source;
    if (!tactics_pi_live_source(binding, &source)) {
        binding->error = "原阵容已更改，请重新打开指令窗口。";
        return false;
    }
    Fm24PhaseSave current = {0};
    const Fm24PhaseSave *save = !inmatch_active && active_save(&current) ? &current : NULL;
    const uint64_t revision = atomic_load_explicit(&local_save_revision, memory_order_relaxed);
    tactics_roles_sync_save(save);
    tactics_roles_save_revision = revision;
    void *origin_popover = binding->origin.popover;
    if (!tactics_role_editable(&source) ||
        !tactics_role_write(&source, binding->origin.personal, binding->draft.current, save)) {
        binding->error = "球员指令保存失败。";
        return false;
    }
    TacticsRoleBinding *popover = tactics_role_binding(origin_popover);
    if (popover && popover->button && popover->source.owner == source.owner &&
        fm24_tactics_role_same_key(&popover->source.key, &source.key)) {
        tactics_role_render(popover);
    }
    return true;
}

static bool tactics_pi_event(void *dialog, uint32_t id, Fm24CompareEvent *event) {
    const WidgetEvent stock = NATIVE(WidgetEvent, 0x15b434);
    if (id == FOURCC('i','n','i','t')) {
        const bool handled = stock(dialog, id, event);
        TacticsPiDialog *binding = tactics_pi_binding(dialog);
        if (!binding) {
            binding = tactics_pi_bind(dialog);
        }
        if (binding && !binding->closing) {
            tactics_pi_size(binding);
            tactics_pi_render(tactics_pi_binding(dialog), false);
        }
        return handled;
    }
    // Some openings apply the tactic and attach the XML children after the
    // first init. The native layout is the next point where both are ready.
    if (id == FOURCC('l','a','y','o')) {
        const bool handled = stock(dialog, id, event);
        TacticsPiDialog *binding = tactics_pi_binding(dialog);
        if (binding) {
            if (!binding->rendering && !binding->closing) {
                const Fm24PiLayout mode = fm24_pi_layout(&binding->draft);
                binding->rendering = true;
                tactics_pi_render_phase(dialog, &binding->draft, mode.keeper);
                binding->rendering = false;
            }
        } else {
            binding = tactics_pi_bind(dialog);
            if (binding) {
                tactics_pi_size(binding);
                tactics_pi_render(tactics_pi_binding(dialog), true);
            }
        }
        return handled;
    }
    TacticsPiDialog *binding = tactics_pi_binding(dialog);
    if (!binding) {
        void *owner;
        memcpy(&owner, (const unsigned char *)dialog + TACTICS_PI_CONTEXT_OFFSET, sizeof owner);
        if (id == TACTICS_PI_CONFIRM && right_tactic && owner == right_tactic) {
            return true;
        }
        return stock(dialog, id, event);
    }
    if (id == TACTICS_PI_CANCEL || id == FOURCC('k','i','l','l')) {
        // The native dismissal animates with the dialog still alive.
        binding->closing = true;
        return stock(dialog, id, event);
    }
    if (id == TACTICS_PI_CONFIRM) {
        if (binding->rendering || binding->closing) {
            return true;
        }
        const bool changed = fm24_pi_changed(&binding->draft);
        if (changed && !tactics_pi_save(binding)) {
            tactics_pi_render(tactics_pi_binding(dialog), true);
            return true;
        }
        TACTICS_ROLE_TRACE("PI confirm dialog=%p changed=%d\n", dialog, changed);
        if (tactics_pi_binding(dialog)) {
            // Use the base dialog's configured dismissal after saving the draft.
            NATIVE(Fm24CompareEventSendById, 0x2b70c88)(dialog, TACTICS_PI_CANCEL, 0);
        }
        return true;
    }
    if (binding->closing) {
        return stock(dialog, id, event);
    }
    TacticsRoleSource source;
    const bool editable = !binding->rendering && tactics_pi_live_source(binding, &source) &&
        tactics_role_editable(&source);
    const Fm24PiSelection previous = binding->draft.current;
    bool undo = false;
    switch (id) {
    case TACTICS_PI_ROLE_EVENT:
        if (editable && event) {
            const uint32_t token = training_unsigned(event, TRAINING_CHOICE);
            if (token) {
                fm24_pi_choose_role(&binding->draft, token - 1);
            }
        }
        break;
    case FOURCC('U','N','D','O'):
        if (editable && binding->undo_count) {
            binding->draft.current = binding->undo[--binding->undo_count];
        }
        undo = true;
        break;
    case FOURCC('r','e','v','t'):
        if (editable) {
            binding->draft.current = binding->draft.original;
        }
        break;
    case FOURCC('c','l','s','e'):
        if (editable) {
            binding->draft.current.instructions = 0;
            binding->draft.current.marking_target = 0;
        }
        break;
    default:
        if (!tactics_pi_control_event(dialog, &binding->draft, editable, id, event)) {
            return stock(dialog, id, event);
        }
        break;
    }
    const Fm24PiSelection current = binding->draft.current;
    if (!undo && (previous.role != current.role || previous.instructions != current.instructions ||
                  previous.marking_target != current.marking_target)) {
        tactics_pi_push_undo(binding, previous);
    }
    binding->error = NULL;
    tactics_pi_render(binding, true);
    return true;
}

static bool tactics_pi_open(TacticsRoleBinding *binding, void *panel, Fm24CompareEvent *event) {
    (void)event;
    if (!tactics_pi_hooks_ready) {
        return true;
    }
    const TacticsPiOrigin origin = {.source = binding->source, .popover = panel,
                                   .personal = binding->personal && binding->source.player};
    const TacticsPiOrigin *previous = tactics_pi_pending;
    tactics_pi_pending = &origin;
    Fm24CompareEvent request;
    NATIVE(Fm24CompareEventInit, 0x2b6e5f8)(&request, ROLE_INSTRUCTIONS, 0);
    Value value;
    const int32_t slot = (int32_t)origin.source.key.slot - 1;
    const int32_t index = NATIVE(TacticsPiCardIndex, 0x277958)(origin.source.owner, slot);
    NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, index);
    NATIVE(RecordSet, 0x4317874)(&request, FOURCC('T','s','I','x'), &value);
    destroy_value(&value);
    if (origin.personal) {
        Fm24CompareList players;
        NATIVE(Fm24CompareListInit, 0x431d21c)(&players);
        NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, native_starter(origin.source.owner, slot));
        NATIVE(Fm24CompareListAppend, 0x431d808)(&players, &value);
        destroy_value(&value);
        NATIVE(Fm24ComparePropertyList, 0x431ff38)(&value, &players);
        NATIVE(RecordSet, 0x4317874)(&request, FOURCC('s','l','d','t'), &value);
        destroy_value(&value);
        NATIVE(Fm24CompareListDestroy, 0x431d2dc)(&players);
    }
    const bool handled = NATIVE(TacticsPiOpenDialog, 0x26fb2c)(origin.source.owner, &request);
    NATIVE(Fm24CompareEventDestroy, 0x4317348)(&request);
    tactics_pi_pending = previous;
    return handled;
}

static void tactics_pi_destroy_impl(void *dialog, uintptr_t destructor) {
    TacticsPiDialog *binding = tactics_pi_binding(dialog);
    if (binding) {
        binding->closing = true;
    }
    NATIVE(WidgetRefresh, destructor)(dialog);
    if (binding) {
        TacticsPiDialog **entry = &tactics_pi_dialogs;
        while (*entry != binding) {
            entry = &(*entry)->next;
        }
        *entry = binding->next;
        free(binding);
    }
}

static void tactics_pi_destroy(void *dialog) {
    tactics_pi_destroy_impl(dialog, 0x15e9cc);
}

static void tactics_pi_delete(void *dialog) {
    tactics_pi_destroy_impl(dialog, 0x15e9d0);
}

static void tactics_pi_destroy_at_38(void *base) {
    tactics_pi_destroy((unsigned char *)base - 0x38);
}

static void tactics_pi_delete_at_38(void *base) {
    tactics_pi_delete((unsigned char *)base - 0x38);
}

static void tactics_pi_destroy_at_40(void *base) {
    tactics_pi_destroy((unsigned char *)base - 0x40);
}

static void tactics_pi_delete_at_40(void *base) {
    tactics_pi_delete((unsigned char *)base - 0x40);
}

static void tactics_pi_draw(void *dialog, void *graphics) {
    // Stock calls the base widget draw, then paints FM24 instruction arrows
    // from anchor rectangles outside the widget tree's clipping and visibility.
    NATIVE(TacticsPiDraw, tactics_pi_binding(dialog) ? 0x2c0b450 : 0x156c80)(dialog, graphics);
}

static void install_tactics_pi_hooks(void) {
    const CallbackHook hooks[] = {
        {TACTICS_PI_DIALOG_VTABLE, 0x15e9cc, (uintptr_t)tactics_pi_destroy},
        {TACTICS_PI_DIALOG_VTABLE + 0x08, 0x15e9d0, (uintptr_t)tactics_pi_delete},
        {TACTICS_PI_DIALOG_VTABLE + 0x30, 0x15b434, (uintptr_t)tactics_pi_event},
        {TACTICS_PI_DIALOG_VTABLE + 0xa8, 0x156c80, (uintptr_t)tactics_pi_draw},
        {TACTICS_PI_DIALOG_VTABLE + 0x1c0, 0x15eaa8, (uintptr_t)tactics_pi_destroy_at_38},
        {TACTICS_PI_DIALOG_VTABLE + 0x1c8, 0x15eab0, (uintptr_t)tactics_pi_delete_at_38},
        {TACTICS_PI_DIALOG_VTABLE + 0x208, 0x15eae0, (uintptr_t)tactics_pi_destroy_at_40},
        {TACTICS_PI_DIALOG_VTABLE + 0x210, 0x15eae8, (uintptr_t)tactics_pi_delete_at_40},
    };
    tactics_pi_hooks_ready = install_callback_hooks(hooks, sizeof hooks / sizeof *hooks,
                                                   "native player instructions");
}
