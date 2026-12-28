/* Phase-owned visibility for the FM24 24.4.2 native Player Instructions dialog. */

enum {
    PI_OUTFIELD = FOURCC('o','u','t','f'),
    PI_KEEPER = FOURCC('g','o','a','l'),
    PI_OPPOSITION = FOURCC('f','m','I','O'),
    PI_OPPOSITION_DIVIDER = FOURCC('f','m','O','D'),
    PI_IN_POSSESSION = FOURCC('f','m','I','P'),
    PI_TEAM_BALL = FOURCC('f','m','I','T'),
    PI_PLAYER_BALL = FOURCC('f','m','I','B'),
    PI_KEEPER_OPPOSITION = FOURCC('f','m','G','O'),
    PI_KEEPER_BALL = FOURCC('f','m','G','I'),
    PI_POSITIONING_GROUP = FOURCC('f','m','P','G'),
    PI_POSITIONING_ROW = FOURCC('f','m','P','W'),
    PI_POSITIONING_CHART = FOURCC('p','s','p','i'),
    PI_POSITIONING_BACKGROUND = FOURCC('p','s','b','k'),
    PI_MOVE_CHANNELS = FOURCC('m','v','c','h'),
    PI_MOVEMENT_CHART = FOURCC('m','v','p','i'),
    PI_CHART_FRAME = FOURCC('i','m','c','n'),
    PI_FORWARD_OPTION = 22,
    PI_WIDE_OPTION = 25,
    PI_NARROW_OPTION = 26,
    PI_CHANNELS_OPTION = 27,
};

typedef void *(*TacticsPiWidgetCast)(void *, const void *, const void *, ptrdiff_t);

static void tactics_pi_set_tree_hidden(void *widget, bool hidden);

static void tactics_pi_set_children_hidden(void *widget, bool hidden) {
    // WIDGET leaves do not have CONTAINER's child vector. Cast before
    // traversing native children, including anonymous pictures and overlays.
    void *container = NATIVE(TacticsPiWidgetCast, 0x4959a80)(widget,
        (const void *)(fm_image + 0x51a15c0), (const void *)(fm_image + 0x5175b70), 0);
    if (!container) {
        return;
    }
    const size_t count = NATIVE(WidgetChildCount, 0x2c06d3c)(container);
    for (size_t i = 0; i < count; ++i) {
        tactics_pi_set_tree_hidden(NATIVE(WidgetChildAt, 0x2c0885c)(container, i), hidden);
    }
}

static void tactics_pi_set_tree_hidden(void *widget, bool hidden) {
    if (!widget) {
        return;
    }
    tactics_role_hide(widget, hidden);
    tactics_pi_set_children_hidden(widget, hidden);
}

static bool tactics_pi_widget_visible(void *dialog, void *widget) {
    for (; widget != dialog; widget = widget_parent(widget)) {
        if (!widget || NATIVE(WidgetHidden, 0x2ec1ec4)(widget, false)) {
            return false;
        }
    }
    return true;
}

static void tactics_pi_render_positioning(void *outfield, const Fm24PiDraft *draft) {
    void *column = find_descendant(outfield, PI_TEAM_BALL);
    void *group = find_descendant(column, PI_POSITIONING_GROUP);
    void *row = find_descendant(group, PI_POSITIONING_ROW);
    const bool wheel = fm24_pi_state(draft, PI_FORWARD_OPTION) != FM24_PI_UNAVAILABLE ||
        fm24_pi_state(draft, PI_WIDE_OPTION) != FM24_PI_UNAVAILABLE ||
        fm24_pi_state(draft, PI_NARROW_OPTION) != FM24_PI_UNAVAILABLE;
    const bool channels = fm24_pi_state(draft, PI_CHANNELS_OPTION) != FM24_PI_UNAVAILABLE;
    // The stock refresh can hide pspi using FM24's rules. Restore the native
    // picture, chart and labels using the active FM27 position and role.
    tactics_pi_set_tree_hidden(row, !wheel);
    tactics_role_hide(find_descendant(group, PI_MOVE_CHANNELS), !channels);
    // Hide the autosize rows themselves so their former height and gap go away.
    tactics_role_hide(group, !wheel && !channels);
}

static void tactics_pi_render_phase(void *dialog, const Fm24PiDraft *draft, bool keeper) {
    const bool in_possession = draft->phase == FM27_IN_POSSESSION;
    void *outfield = find_descendant(dialog, PI_OUTFIELD);
    void *goal = find_descendant(dialog, PI_KEEPER);
    // Position and phase are fixed for a bound modal.
    if (keeper) {
        tactics_pi_set_tree_hidden(outfield, true);
        tactics_role_hide(goal, false);
        const uint32_t active = in_possession ? PI_KEEPER_BALL : PI_KEEPER_OPPOSITION;
        const uint32_t inactive = in_possession ? PI_KEEPER_OPPOSITION : PI_KEEPER_BALL;
        tactics_pi_set_tree_hidden(find_descendant(goal, inactive), true);
        tactics_role_hide(find_descendant(goal, active), false);
        return;
    }
    tactics_pi_set_tree_hidden(goal, true);
    tactics_role_hide(outfield, false);
    tactics_role_hide(find_descendant(outfield, PI_OPPOSITION_DIVIDER), true);
    const uint32_t active = in_possession ? PI_IN_POSSESSION : PI_OPPOSITION;
    const uint32_t inactive = in_possession ? PI_OPPOSITION : PI_IN_POSSESSION;
    tactics_pi_set_tree_hidden(find_descendant(outfield, inactive), true);
    tactics_role_hide(find_descendant(outfield, active), false);
    if (in_possession) {
        tactics_pi_render_positioning(outfield, draft);
        void *column = find_descendant(outfield, PI_PLAYER_BALL);
        void *frame = find_descendant(column, PI_CHART_FRAME);
        void *chart = find_descendant(frame, PI_MOVEMENT_CHART);
        const bool hidden = !tactics_pi_widget_visible(dialog, chart);
        tactics_role_hide(find_descendant(frame, FOURCC('m','v','b','k')), hidden);
        if (chart) {
            tactics_pi_set_children_hidden(chart, hidden);
        }
    }
}
