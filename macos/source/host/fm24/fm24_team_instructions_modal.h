/* FM24 24.4.2 ARM64. Included after the career TI bindings. */
#ifndef FMPRO_FM24_TEAM_INSTRUCTIONS_MODAL_H
#define FMPRO_FM24_TEAM_INSTRUCTIONS_MODAL_H

enum {
    TI_MODAL_CLASS = 0x51820d8,
    TI_MODAL_EVENT = 0x2ce16a4,
    TI_CLICK = FOURCC('c','l','i','c'),
    TI_POSSESSION = FOURCC('p','o','S','E'),
    TI_DEFENDING = FOURCC('o','p','S','E'),
};

typedef struct { float x, y; } TiPoint;
typedef struct { float x, y, width, height; } TiBounds;
typedef void (*TiTransformPoint)(void *, void *, TiPoint *);
typedef void *(*TiMouseReceiver)(void *, const uintptr_t *, bool);
typedef const void *(*TiPointType)(void);
typedef bool (*TiRecordBool)(const void *, uint32_t);

static bool ti_contains_click(void *screen, void *widget, TiPoint point) {
    if (!widget || NATIVE(WidgetHidden, 0x2ec1ec4)(widget, true)) {
        return false;
    }
    // Same ancestor transforms and inclusive last pixel as FM's release test
    // at 0x2d89e24. Always start with a fresh copy of the screen position.
    NATIVE(TiTransformPoint, 0x2d8a070)(screen, widget, &point);
    TiBounds bounds;
    memcpy(&bounds, (const unsigned char *)widget + 0x60, sizeof bounds);
    return point.x >= bounds.x && point.x <= bounds.x + bounds.width - 1 &&
           point.y >= bounds.y && point.y <= bounds.y + bounds.height - 1;
}

static uint32_t ti_clicked_phase(void *sheet, const Fm24CompareEvent *event) {
    const unsigned char *modal = sheet;
    const unsigned char *overview = ti_overview;
    if (!overview || !ti_panel || !event || event->storage[4] != (uintptr_t)sheet ||
        !modal[0x171] || (modal[0x7c] & 0x20) || NATIVE(WidgetHidden, 0x2ec1ec4)(sheet, true)) {
        return 0;
    }

    // At 0x91fd68 the overview retains the popup, whose direct parent is
    // its MODAL_SHEET. Never cache the sheet across close, layout or reload.
    void *popup = *(void *const *)(overview + 0x188);
    if (!popup || widget_parent(popup) != sheet ||
        find_descendant(popup, FOURCC('i','n','C','O')) != ti_panel ||
        NATIVE(WidgetHidden, 0x2ec1ec4)(ti_panel, true)) {
        return 0;
    }
    unsigned char *screen = *(void *const *)(modal + 0x48);
    // Ask for the current top hit's mouse receiver just as 0x2d8a200 does.
    // A menu, another modal or a stale release must not reach the sidebar.
    const uintptr_t wants_mouse[] = {fm_image + 0x51a18e0, 0x400};
    if (!screen || NATIVE(TiMouseReceiver, 0x2ec5890)(*(void *const *)(screen + 0x208), wants_mouse, true) != sheet ||
        NATIVE(TiRecordBool, 0x4318da8)(event, FOURCC('s','f','m','d'))) {
        return 0;
    }
    const Value *position = record_property(event, FOURCC('p','o','s','n'));
    if (!position || position->storage[0] != (uintptr_t)NATIVE(TiPointType, 0x2b9d278)() ||
        !position->storage[1]) {
        return 0;
    }
    TiPoint point;
    memcpy(&point, (const void *)(uintptr_t)position->storage[1], sizeof point);

    const bool ip = overview[0x16c], oop = overview[0x16e];
    void *host = *(void *const *)(overview + 0x170);
    if (ip == oop || overview[0x16d] || !host || host != find_descendant(ti_overview, FOURCC('c','o','n','G')) ||
        ti_contains_click(screen, host, point)) {
        return 0;
    }
    void *sidebar = find_descendant(ti_overview, TI_SIDEBAR);
    void *viewport = find_descendant(sidebar, FOURCC('T','I','N','S'));
    // The whole other card includes its action button. Clip to the scrolling
    // viewport so that a scrolled-off card cannot intercept a header click.
    const uint32_t target = ip ? TI_DEFENDING : TI_POSSESSION;
    const uint32_t card = ip ? FOURCC('o','u','P','C') : FOURCC('i','n','p','C');
    if (!ti_contains_click(screen, viewport, point) ||
        !ti_contains_click(screen, find_descendant(viewport, card), point)) {
        return 0;
    }
    Fm24TiContext owner, panel;
    if (!ti_overview_context(ti_overview, &owner) || !ti_panel_context(ti_panel, &panel) ||
        owner.tactic != panel.tactic || owner.slot != panel.slot) {
        return 0;
    }
    return target;
}

static _Thread_local void *ti_switching_panel;

static bool ti_refresh_existing_draft(void *panel, uint32_t key, const Value *value) {
    // teIn re-sends tact even for the same owner (0x91ff24). The setter at
    // 0x167b7c discards all undo entries before comparing owners. For this
    // synchronous switch only, run its two refreshes on the existing draft.
    if (!ti_switching_panel || panel != ti_switching_panel || panel != ti_panel ||
        key != TACTIC_PROPERTY || !value || !value->storage[1] ||
        value->storage[1] != *(const uintptr_t *)((const unsigned char *)panel + TI_TACTIC_OFFSET) ||
        !ti_current_draft(panel)) {
        return false;
    }
    NATIVE(WidgetRefresh, 0x168310)(panel);
    NATIVE(WidgetRefresh, 0x16935c)(panel);
    return true;
}

static bool ti_modal_event(void *sheet, uint32_t id, Fm24CompareEvent *event) {
    // Only the completed mouse click carries the cutout. Done, blank space,
    // Esc, touch, and all other sheets retain the stock dismissal lifecycle.
    const uint32_t phase = id == TI_CLICK && ti_hooks_ready && !ti_updating && !ti_switching_panel ?
        ti_clicked_phase(sheet, event) : 0;
    if (!phase) {
        return NATIVE(WidgetEvent, TI_MODAL_EVENT)(sheet, id, event);
    }

    // Send teIn to the overview, never replay a mouse event. Its existing
    // popup is reused at 0x91fe14 and the native handler updates both cards.
    Fm24CompareEvent change;
    Value index;
    NATIVE(Fm24CompareEventInit, 0x2b6e5f8)(&change, TI_PHASE_EVENT, 0);
    NATIVE(Fm24ComparePropertyUInt, 0x431fcc8)(&index, phase);
    NATIVE(Fm24CompareEventSet, 0x4317874)(&change, FOURCC('i','n','d','x'), &index);
    destroy_value(&index);
    ti_switching_panel = ti_panel;
    NATIVE(Fm24CompareEventSend, 0x2b70b74)(ti_overview, &change);
    ti_switching_panel = NULL;
    NATIVE(Fm24CompareEventDestroy, 0x4317348)(&change);
    return true;
}

#endif
