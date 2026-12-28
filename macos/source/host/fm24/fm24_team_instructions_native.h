/* FM24 24.4.2 ARM64 career tactics bindings. Included after the native widget helpers. */
#ifndef FMPRO_FM24_TEAM_INSTRUCTIONS_NATIVE_H
#define FMPRO_FM24_TEAM_INSTRUCTIONS_NATIVE_H

#include "fm24_team_instructions.h"

enum {
    TI_CAREER_MARKER = FOURCC('t', 'i', 'C', 'r'),
    TI_IP_SUMMARY = FOURCC('t', 'i', 'I', 'S'),
    TI_OOP_SUMMARY = FOURCC('t', 'i', 'O', 'S'),
    TI_SIDEBAR = FOURCC('T', 'e', 'i', 'n'),
    TI_LEGACY = FOURCC('t', 'i', 'L', 'g'),
    TI_PHASE_EVENT = FOURCC('t', 'e', 'I', 'n'),
    TI_PANEL_CLASS = 0x4f2f5c0,
    TI_TACTIC_OFFSET = 0x160,
    TI_DRAFTS_OFFSET = 0x170,
    TI_DRAFT_INDEX_OFFSET = 0x188,
    TI_STYLE_MENU_EVENT = FOURCC('s', 'D', 'p', 'r'),
    TI_CUSTOM_STYLE_EVENT = FOURCC('S', 'e', 'P', 'r'),
};

typedef struct {
    void *tactic;
    const unsigned char *instructions;
    uint32_t slot;
} Fm24TiContext;

typedef void *(*TiCreateWidget)(void *, void *);

static void *ti_overview;
static void *ti_panel;
static struct {
    void *widget;
    char text[FM24_TI_SUMMARY_CAPACITY];
} ti_summary[2];
static _Thread_local bool ti_career_factory;
static bool ti_hooks_ready;
static bool ti_updating;

static bool ti_active_context(void *owner, Fm24TiContext *result) {
    if (!owner || owner == right_tactic) return false;
    /* Both classes use CLIENT_TACTIC's +360 subobject. Only the career
     * owner uses the base is_match predicate. TI drafts remain FM-owned. */
    if (match_owner(owner) ? !inmatch_ready :
        (*(const uintptr_t *)owner != fm_image + TACTIC_VTABLE ||
         NATIVE(TacticPredicate, 0x266890)(owner))) {
        return false;
    }
    const unsigned char *tactic = owner;
    const void *team = *(const void *const *)(tactic + 0x4a88);
    const unsigned char *game = native_game();
    const void *database = *(const void *const *)(fm_image + 0x5302518);
    const uint32_t slot = tactic[0x1380];
    if (!team || !human_team(team) || !game || !database || slot >= TACTIC_COUNT) {
        return false;
    }
    const unsigned char *instructions = native_formation(owner);
    if (!instructions) {
        return false;
    }
    *result = (Fm24TiContext){.tactic = owner, .instructions = instructions, .slot = slot};
    return true;
}

static bool ti_overview_context(void *overview, Fm24TiContext *result) {
    if (!overview || !find_descendant(overview, TI_IP_SUMMARY)) {
        return false;
    }
    // The overview passes this owner to inCO's native `tact` property.
    void *owner = *(void *const *)((const unsigned char *)overview + TI_TACTIC_OFFSET);
    return ti_active_context(owner, result);
}

static Fm24TiBits ti_read_words(const unsigned char *instructions) {
    Fm24TiBits bits;
    memcpy(&bits, instructions, sizeof bits);
    return bits;
}

static void ti_hide_legacy(void *container) {
    void *legacy = find_descendant(container, TI_LEGACY);
    if (!legacy) {
        return;
    }
    // The stock controllers still change the individual widgets' visibility.
    // The career XML keeps all compatibility targets inside this hidden branch.
    set_slot_hidden(legacy, true);
    const uint32_t ids[] = {
        FOURCC('t','r','S','E'), FOURCC('t','r','A','C'), FOURCC('t','r','A','b'),
        FOURCC('t','i','n','P'), FOURCC('t','i','n','O'), FOURCC('t','i','n','T'),
    };
    for (size_t i = 0; i < sizeof ids / sizeof *ids; ++i) {
        void *widget = find_descendant(legacy, ids[i]);
        if (widget) {
            set_slot_hidden(widget, true);
        }
    }
}

static void ti_render_summary(void *overview, Fm24TiBits bits) {
    char text[2][FM24_TI_SUMMARY_CAPACITY];
    fm24_ti_format_summary(bits, text);
    // The text setter drives FM's multiline autosize chain. Cache only the
    // content, never the measured height or the sibling's scroll position.
    void *sidebar = find_descendant(overview, TI_SIDEBAR);
    void *viewport = find_descendant(sidebar, FOURCC('T','I','N','S'));
    const uint32_t ids[] = {TI_IP_SUMMARY, TI_OOP_SUMMARY};
    for (size_t phase = 0; phase < 2; ++phase) {
        void *widget = find_descendant(viewport, ids[phase]);
        if (!widget) {
            ti_summary[phase].widget = NULL;
            continue;
        }
        const char *value = text[phase];
        if ((widget != ti_summary[phase].widget || strcmp(value, ti_summary[phase].text)) &&
            overview_set_text(widget, ROLE_TEXT, value)) {
            ti_summary[phase].widget = widget;
            strcpy(ti_summary[phase].text, value);
        }
    }
}

static void ti_refresh_summary(void *overview) {
    Fm24TiContext context;
    if (ti_updating || !ti_overview_context(overview, &context)) {
        return;
    }
    ti_overview = overview;
    ti_updating = true;
    ti_render_summary(overview, ti_read_words(context.instructions));
    ti_updating = false;
}

static unsigned char *ti_current_draft(void *panel) {
    const unsigned char *native = panel;
    unsigned char *const *start = *(void *const *)(native + TI_DRAFTS_OFFSET);
    unsigned char *const *end = *(void *const *)(native + TI_DRAFTS_OFFSET + 8);
    size_t index;
    memcpy(&index, native + TI_DRAFT_INDEX_OFFSET, sizeof index);
    return start && end && index < (size_t)(end - start) ? start[index] : NULL;
}

static bool ti_panel_context(void *panel, Fm24TiContext *context) {
    if (panel != ti_panel || !find_descendant(panel, TI_CAREER_MARKER)) {
        return false;
    }
    void *owner = *(void *const *)((const unsigned char *)panel + TI_TACTIC_OFFSET);
    return ti_active_context(owner, context);
}

#include "fm24_team_instructions_modal.h"

static bool ti_panel_property(void *panel, uint32_t key, const Value *value) {
    const bool handled = ti_refresh_existing_draft(panel, key, value) ||
        NATIVE(WidgetProperty, 0x167af0)(panel, key, value);
    if (panel == ti_panel) {
        ti_hide_legacy(panel);
    }
    return handled;
}

static bool ti_panel_event(void *panel, uint32_t event_id, Fm24CompareEvent *event) {
    // FM owns conflict checks, colours, the undo stack and Apply. Read back
    // the live formation after the event, never a pending panel draft.
    const bool handled = NATIVE(WidgetEvent, 0x16c1a8)(panel, event_id, event);
    if (panel == ti_panel && event_id != FOURCC('k','i','l','l')) {
        ti_hide_legacy(panel);
        switch (event_id) {
        case FOURCC('s','e','l','e'):
        case FOURCC('p','o','s','l'):  // goalkeeper's specific teammate
        case FOURCC('c','r','o','C'):
        case FOURCC('p','s','d','C'):
        case FOURCC('w','d','t','C'):
        case FOURCC('t','m','W','c'):
        case FOURCC('t','m','p','C'):
        case FOURCC('c','l','d','C'):
        case FOURCC('d','e','l','C'):
        case FOURCC('U','N','D','O'):
        case FOURCC('U','N','D','N'):
        case FOURCC('r','e','v','t'):
            ti_refresh_summary(ti_overview);
            break;
        }
    }
    return handled;
}

static void ti_panel_destroy(void *panel) {
    if (panel == ti_panel) {
        ti_panel = NULL;
    }
    NATIVE(WidgetRefresh, 0x168270)(panel);
}

static void ti_panel_delete(void *panel) {
    if (panel == ti_panel) {
        ti_panel = NULL;
    }
    NATIVE(WidgetRefresh, 0x168284)(panel);
}

static void ti_panel_release_interface(void *base, size_t offset, uintptr_t original) {
    if ((unsigned char *)base - offset == ti_panel) {
        ti_panel = NULL;
    }
    NATIVE(WidgetRefresh, original)(base);
}

static void ti_panel_destroy_at_38(void *base) { ti_panel_release_interface(base, 0x38, 0x168274); }
static void ti_panel_delete_at_38(void *base) { ti_panel_release_interface(base, 0x38, 0x1682b0); }
static void ti_panel_destroy_at_40(void *base) { ti_panel_release_interface(base, 0x40, 0x16827c); }
static void ti_panel_delete_at_40(void *base) { ti_panel_release_interface(base, 0x40, 0x1682e0); }

static void *ti_create_panel(void *factory, void *store) {
    void *interface = NATIVE(TiCreateWidget, 0x16da9c)(factory, store);
    if (interface && ti_career_factory) {
        // The factory returns its second interface. The unparented widget has
        // the stock filename as a property and the XML is loaded afterwards.
        void *panel = (unsigned char *)interface - 0x40;
        if (*(const uintptr_t *)panel == fm_image + TI_PANEL_CLASS &&
            overview_set_text(panel, FOURCC('f','i','l','e'), "tactics/fmpro team strategies container")) {
            ti_panel = panel;
        }
    }
    return interface;
}

static bool ti_style_event(void *popup, uint32_t id, Fm24CompareEvent *event) {
    const bool handled = NATIVE(WidgetEvent, 0x92d14c)(popup, id, event);
    if (id == TI_STYLE_MENU_EVENT || id == TI_CUSTOM_STYLE_EVENT) {
        ti_refresh_summary(ti_overview);
    }
    return handled;
}

static void ti_forget_overview(void *overview) {
    if (ti_overview == overview) {
        ti_overview = NULL;
        memset(ti_summary, 0, sizeof ti_summary);
    }
}

static void ti_overview_destroy(void *overview) {
    ti_forget_overview(overview);
    NATIVE(WidgetRefresh, 0x939d74)(overview);
}

static void ti_overview_delete(void *overview) {
    ti_forget_overview(overview);
    NATIVE(WidgetRefresh, 0x939d78)(overview);
}

static void ti_overview_destroy_at_38(void *base) {
    ti_forget_overview((unsigned char *)base - 0x38);
    NATIVE(WidgetRefresh, 0x939e50)(base);
}

static void ti_overview_delete_at_38(void *base) {
    ti_forget_overview((unsigned char *)base - 0x38);
    NATIVE(WidgetRefresh, 0x939e58)(base);
}

static bool ti_overview_enter(void *overview, uint32_t id) {
    const bool previous = ti_career_factory;
    Fm24TiContext context;
    if (ti_hooks_ready && id == TI_PHASE_EVENT && ti_overview_context(overview, &context)) {
        ti_career_factory = true;
    }
    if (id == FOURCC('k','i','l','l')) {
        ti_forget_overview(overview);
    }
    return previous;
}

static void ti_overview_leave(void *overview, uint32_t id, bool factory_scope) {
    ti_career_factory = factory_scope;
    if (!ti_hooks_ready || id == FOURCC('k','i','l','l')) {
        return;
    }
    ti_hide_legacy(find_descendant(overview, TI_SIDEBAR));
    ti_hide_legacy(ti_panel);
    switch (id) {
    case TI_PHASE_EVENT:
    case TACTIC_UPDATED:
    case FOURCC('s','h','w','n'):
    case FOURCC('s','h','w','p'):
    case FOURCC('l','a','y','o'):
    case FOURCC('t','a','u','a'):
    case FOURCC('r','F','R','M'):
        ti_refresh_summary(overview);
        break;
    default:
        break;
    }
}

static void install_team_instruction_hooks(void) {
    const CallbackHook hooks[] = {
        {TI_MODAL_CLASS + 0x30, TI_MODAL_EVENT, (uintptr_t)ti_modal_event},
        {0x4f2f888, 0x16da9c, (uintptr_t)ti_create_panel},
        {TI_PANEL_CLASS, 0x168270, (uintptr_t)ti_panel_destroy},
        {TI_PANEL_CLASS + 0x08, 0x168284, (uintptr_t)ti_panel_delete},
        {TI_PANEL_CLASS + 0x30, 0x16c1a8, (uintptr_t)ti_panel_event},
        {TI_PANEL_CLASS + 0x80, 0x167af0, (uintptr_t)ti_panel_property},
        {0x4f2f768, 0x168274, (uintptr_t)ti_panel_destroy_at_38},
        {0x4f2f770, 0x1682b0, (uintptr_t)ti_panel_delete_at_38},
        {0x4f2f7b0, 0x16827c, (uintptr_t)ti_panel_destroy_at_40},
        {0x4f2f7b8, 0x1682e0, (uintptr_t)ti_panel_delete_at_40},
        {OVERVIEW_VTABLE, 0x939d74, (uintptr_t)ti_overview_destroy},
        {OVERVIEW_VTABLE + 0x08, 0x939d78, (uintptr_t)ti_overview_delete},
        {0x4ffd078, 0x939e50, (uintptr_t)ti_overview_destroy_at_38},
        {0x4ffd080, 0x939e58, (uintptr_t)ti_overview_delete_at_38},
        {0x4ffdd80, 0x92d14c, (uintptr_t)ti_style_event},
    };
    ti_hooks_ready = install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "career team instructions");
}

#endif
