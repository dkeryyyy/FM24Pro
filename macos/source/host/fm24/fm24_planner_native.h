/* Club Squad Planner only. Read the page's detached slot-zero tactic
 * (a5b090..a5b0e8). Both pitch widgets keep their native bindings. */
enum {
    PLANNER_PITCH = 0x5096c18,
    PLANNER_OWNER = 0x21d8, PLANNER_SLOT = 0x21e8, PLANNER_POSITION = 0x21ec,
    PLANNER_MODE = 0x328, PLANNER_ALL = 0x223d,
    PLANNER_STARS = FOURCC('P','X','c','S'),
};
typedef struct {
    TacticsRolePitch pitch;
    const Fm24TacticsRoleStore *roles;
} PlannerView;
typedef void *(*PlannerIcon)(void *, const uint32_t *);
typedef Fm24CompareRecord *(*PlannerCopy)(Fm24CompareRecord *, const void *);

static bool planner_ready;

static bool planner_page(void *page) {
    // The hidden native selector wrapper identifies our private sidebar.
    return planner_ready && overview_class(page, SQUAD_PLANNER) &&
        find_descendant(page, FOURCC('f','m','S','N'));
}

// A user may open the planner before visiting Tactics. Read a private
// snapshot on page refresh only. No save watcher, migration or writeback.
static Fm24TacticsRoleStore planner_snapshot;
static const unsigned char *planner_game;
static const void *planner_database;
static uint32_t planner_generation;

static void planner_load_roles(void) {
    fm24_tactics_role_dispose(&planner_snapshot);
    planner_game = NULL;
    const unsigned char *game = native_game();
    if (!game || inmatch_active || (tactics_roles_current() && tactics_roles_same_career())) return;
    char path[PATH_MAX];
    if (read_local_save_path(path) && fm24_tactics_roles_load(path, &planner_snapshot)) {
        planner_game = game;
        planner_generation = native_game_generation(game);
        planner_database = phase_ptr((void *)fm_image, 0x5302518);
    }
}

static bool planner_view(void *page, PlannerView *view) {
    unsigned char *primary = phase_ptr(page, PLANNER_OWNER);
    if (!overview_class(primary, TACTIC_VTABLE) || primary[0x1380] ||
        ((const unsigned char *)page)[PLANNER_SLOT]) return false;
    const void *team = phase_ptr(primary, 0x4a88);
    const bool current = team && !inmatch_active && team == right_team && !right_slot &&
        tactics_roles_current() && tactics_roles_same_career() &&
        phase_ptr((void *)fm_image, 0x5302518) == right_database;
    view->roles = current ? &tactics_roles : NULL;
    if (!current && planner_game && native_game() == planner_game &&
        native_game_generation(planner_game) == planner_generation &&
        phase_ptr((void *)fm_image, 0x5302518) == planner_database) view->roles = &planner_snapshot;
    if (!tactics_role_owner_state(primary, LEFT_PITCH, 0, &view->pitch)) return false;
    for (int i = 0; i < FM24_ROLE_STARTERS; ++i) {
        uint32_t mask = view->pitch.positions[i];
        if (!fm27_role_position(FM27_IN_POSSESSION, mask)) return false;
        for (int j = 0; j < i; ++j) if (view->pitch.positions[j] == mask) return false;
    }
    return true;
}

static int planner_slot(const PlannerView *view, uint32_t mask) {
    for (int i = 0; i < FM24_ROLE_STARTERS; ++i)
        if (view->pitch.positions[i] == mask) return i;
    return -1;
}

static const Fm27Role *planner_role(const PlannerView *view, uint32_t mask) {
    const int slot = planner_slot(view, mask);
    if (slot < 0) return NULL;
    TacticsRoleSource source = {.pitch = LEFT_PITCH};
    tactics_role_slot_source(&source, LEFT_PITCH, &view->pitch, slot);
    uint64_t instructions;
    source.key.uid = source.player;
    const Fm27PositionRole *choice = view->roles ?
        fm24_tactics_role_effective(view->roles, &source.menu, source.key, &instructions) :
        (source.menu.count ? source.menu.rows[0] : NULL);
    return choice ? &fm27_roles[choice->role_index] : NULL;
}

static void planner_caption(void *label, const PlannerView *view, uint32_t mask) {
    if (!label) return;
    const Fm27RolePosition *position = fm27_role_position(FM27_IN_POSSESSION, mask);
    const Fm27Role *role = planner_role(view, mask);
    const char *side = mask & 0x100000 ? "偏左" : mask & 0x200000 ? "偏右" : "";
    char text[160];
    snprintf(text, sizeof text, "%s%s%s%s", tactics_role_position_name(position), side,
             role ? " - " : "", role ? role->name.chinese : "");
    tactics_role_text_if_changed(label, ROLE_TEXT, text);
    tactics_role_text_if_changed(label, FOURCC('h','i','n','t'), text);
}

static void planner_full_titles(void *pitch, const PlannerView *view, bool all) {
    if (!overview_class(pitch, PLANNER_PITCH)) return;
    for (int i = -15; i < 12; ++i) {
        // The stock full view iterates exactly these 27 keys (a50698..a50748).
        uint32_t mask = NATIVE(uint32_t (*)(int), 0x48aa138)(i);
        if (!mask || (!all && planner_slot(view, mask) < 0)) continue;
        void *icon = NATIVE(PlannerIcon, 0xf84d18)(pitch, &mask);
        planner_caption(find_descendant(icon, FOURCC('l','n','k','B')), view, mask);
    }
}

static void *planner_table(void *list) {
    if (!overview_class(list, CLIENT_LIST_TABLE) || widget_id(list) != ROSTER_LIST_ID) return NULL;
    void *table = NATIVE(PhaseUnary, 0x2d10964)(list);
    return phase_ptr(table, 0x6c8) && overview_fixed_rows(table) >= 0 ? table : NULL;
}

static void *planner_entity(const unsigned char *stars) {
    if (!overview_class(stars, ROSTER_STARS)) return NULL;
    const Value *object = (const Value *)(stars + 0x770);
    void *manager = phase_ptr((const void *)fm_image, 0x525e440);
    if (!manager || !overview_player_reference(object)) return NULL;
    OverviewObjectRef ref = {0};
    NATIVE(ValueDefault, 0x431f7d4)(&ref.context);
    NATIVE(DecodeOverviewRef, 0x35d197c)(&ref, object);
    void *entity = NULL;
    comparison_entity(NATIVE(uintptr_t, 0x227060), manager, &ref, &entity);
    destroy_value(&ref.context);
    return entity;
}

// Apply a relative discount to the native, manager-filtered interval only.
// Check the exact slot role too (three-CB menus can include additional roles).
static bool planner_rating(void *entity, const Fm27Role *role, uint32_t mask,
                           Fm27StarRange opinion, Fm27StarRange *result) {
    OverviewRatings ratings = {.position_rating = -1};
    if (!role || role->phase != FM27_IN_POSSESSION || !fm24_report_stars_known(opinion) ||
        !overview_class(entity, VIEW_PERSON) ||
        list_no_knowledge(entity) || !role_view_ratings(entity, mask, &ratings)) return false;
    const uint8_t *groups[] = {role->hiPc, role->hiPa, role->inverse};
    const size_t lengths[] = {role->hiPc_count, role->hiPa_count, role->inverse_count};
    for (unsigned g = 0; g < 3; ++g)
        for (size_t n = 0; n < lengths[g]; ++n)
            if (!ratings.attributes[groups[g][n]]) return false;
    Fm24OverviewRoleDisplay display;
    if (!fm24_report_rank(&display, FM27_IN_POSSESSION, mask, ratings.attributes,
                          ratings.positions, ratings.position_rating, opinion)) return false;
    const unsigned top = display.rows[0].score;
    const unsigned score = fm27_role_suitability(role, ratings.attributes, mask,
                                                 ratings.positions, ratings.position_rating);
    *result = fm24_report_stars(opinion, score, score > top ? score : top);
    return fm24_report_stars_known(*result);
}

// e7ae58 publishes objt at +770 and unwraps valu before writing +3a0.
// Process fresh native values only. A second pass over decorated stars
// would compound the discount on every click.
static bool planner_star_property(void *widget, uint32_t key, const Value *value) {
    static _Thread_local bool writing;
    const bool result = NATIVE(WidgetProperty, 0xe7ae58)(widget, key, value);
    if (!result || writing || key != DISPLAY_VALUE || !planner_ready) return result;
    void *page = list_role_scope(widget);
    if (!planner_page(page) || NATIVE(WidgetHidden, 0x2ec1ec4)(widget, false)) return result;
    void *list = widget_parent(widget);
    while (list && !overview_class(list, CLIENT_LIST_TABLE)) list = widget_parent(list);
    void *table = planner_table(list);
    if (!table) return result;
    const RosterColumn column = NATIVE(RosterColumn, 0x2db42e4);
    int col = column(table, PLANNER_STARS, true);
    if (col < 0) return result;
    const int fixed = overview_fixed_rows(table);
    const size_t rows = NATIVE(OverviewTableRowCount, 0x2db41b4)(table);
    for (size_t i = fixed; i < rows; ++i) {
        const int row = (int)i - fixed;
        if (NATIVE(GetOverviewCell, 0x2db6f50)(table, col, row) != widget) continue;
        int wide = column(table, FOURCC('P','p','s','P'), true);
        if (wide >= 0) {
            void *viewer = NATIVE(GetOverviewCell, 0x2db6f50)(table, wide, row);
            if (overview_class(viewer, LIST_VIEWER) &&
                overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(viewer, 0)) !=
                overview_player_reference((const Value *)((unsigned char *)widget + 0x770))) break;
        }
        PlannerView view;
        if (!planner_view(page, &view)) break;
        const uint32_t mask = phase_u32(page, PLANNER_POSITION);
        Fm27StarRange opinion, adjusted;
        memcpy(&opinion, (unsigned char *)widget + 0x3a0, sizeof opinion);
        if (!fm24_report_stars_known(opinion)) break;
        writing = true;
        void *entity = planner_entity(widget);
        if (planner_rating(entity, planner_role(&view, mask), mask, opinion, &adjusted) &&
            memcmp(&opinion, &adjusted, sizeof opinion)) overview_write_stars(widget, adjusted);
        if (entity) METHOD(WidgetRefresh, entity, 0x40)(entity);
        writing = false;
        break;
    }
    return result;
}

// Reports use Pbpc/Pbrc and Pcac, not the tiny viewer. Resolve every
// column again after native sorting, and never change the bound valu.
static void planner_report(void *list) {
    static _Thread_local bool writing;
    if (writing || !planner_ready || !list || widget_id(list) != ROSTER_LIST_ID) return;
    void *page = widget_parent(list);
    while (page && !overview_class(page, SQUAD_PLANNER)) page = widget_parent(page);
    if (!planner_page(page)) return;
    void *table = planner_table(list);
    if (!table) return;
    const RosterColumn column = NATIVE(RosterColumn, 0x2db42e4);
    const int role = column(table, FOURCC('P','b','r','c'), true);
    const int position = column(table, FOURCC('P','b','p','c'), true);
    const int ability = column(table, FOURCC('P','c','a','c'), true);
    if (role < 0 || position < 0 || ability < 0) return;
    writing = true;
    const int fixed = overview_fixed_rows(table);
    const size_t rows = NATIVE(OverviewTableRowCount, 0x2db41b4)(table);
    const GetOverviewCell cell = NATIVE(GetOverviewCell, 0x2db6f50);
    for (size_t i = fixed; i < rows; ++i) {
        const int row = (int)i - fixed;
        void *label = cell(table, role, row);
        void *pos = cell(table, position, row);
        if (!overview_class(label, ROLE_LABEL_VTABLE) || !overview_class(pos, LIST_POSITION) ||
            NATIVE(WidgetHidden, 0x2ec1ec4)(label, false)) continue;
        const uint64_t native = list_display_role(label, NULL);
        const uint32_t mask = list_display_positions(pos);
        if (!native || !fm24_overview_role_position(FM27_IN_POSSESSION, mask)) continue;
        void *entity = planner_entity(cell(table, ability, row));
        const Fm27Role *best = list_best_role(entity, mask, native);
        if (entity) METHOD(WidgetRefresh, entity, 0x40)(entity);
        if (best) role_view_caption(label, best);
    }
    writing = false;
}

static bool planner_list_refresh(void *list) {
    bool result = NATIVE(TacticPredicate, 0x2d0ad8c)(list);
    if (result) planner_report(list);
    return result;
}

static void planner_list_changed(void *list, const Value *object, const Value *change) {
    NATIVE(OverviewRefresh, 0x2d0b798)(list, object, change);
    planner_report(list);
}

static _Thread_local bool planner_drawing;
static void planner_sync(void *page) {
    PlannerView view;
    if (planner_drawing || !planner_page(page) || !planner_view(page, &view)) return;
    planner_drawing = true;
    planner_caption(find_descendant(page, FOURCC('T','i','t','L')), &view, phase_u32(page, PLANNER_POSITION));
    void *bird = find_descendant(page, FOURCC('b','i','r','E'));
    if (bird && !NATIVE(WidgetHidden, 0x2ec1ec4)(bird, false))
        planner_full_titles(find_descendant(bird, FOURCC('b','i','r','P')), &view,
                            ((const unsigned char *)page)[PLANNER_ALL] != 0);
    void *list = find_descendant(page, ROSTER_LIST_ID);
    if (overview_class(list, CLIENT_LIST_TABLE)) planner_report(list);
    planner_drawing = false;
}

// stat is a caller-owned session record. Sanitize a copy before a4b79c
// and a4b880 consume it, preserving type (season), Ppos, dspf and slct.
static bool planner_property(void *page, uint32_t key, const Value *value) {
    const WidgetProperty original = NATIVE(WidgetProperty, 0xa4b648);
    const uint32_t state = FOURCC('s','t','a','t');
    if (key == FOURCC('a','f','m','r')) {
        // This property rewrites TitL outside the position event (a4b9a8).
        bool result = original(page, key, value);
        planner_sync(page);
        return result;
    }
    if ((key != state && key != TACTIC_PROPERTY) || !planner_page(page))
        return original(page, key, value);
    Value local;
    if (key == state) {
        const void *source = property_record(value);
        if (!source) return original(page, key, value);
        Fm24CompareRecord copy;
        NATIVE(PlannerCopy, 0x43167ac)(&copy, source);
        training_record_integer(&copy, FOURCC('s','t','I','D'), 0);
        const uint32_t view = FOURCC('v','i','e','w');
        if (training_unsigned(&copy, view) != 1) training_record_integer(&copy, view, 0);
        NATIVE(Fm24ComparePropertyRecord, 0x4320270)(&local, &copy);
        NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&copy);
    } else NATIVE(Fm24ComparePropertyUInt, 0x431fcc8)(&local, 0);
    bool result = original(page, key, &local);
    destroy_value(&local);
    if (key == state) planner_sync(page);
    return result;
}

static void planner_refresh(void *page, const Value *object, const Value *change) {
    const bool active = planner_page(page);
    if (active) {
        planner_load_roles();
        // Prevent a5b344 from importing TPTI when the session slot is FF.
        ((unsigned char *)page)[PLANNER_SLOT] = 0;
        if (phase_u32(page, PLANNER_MODE) > 1) memset((unsigned char *)page + PLANNER_MODE, 0, 4);
    }
    const bool nested = planner_drawing;
    if (active) planner_drawing = true;
    NATIVE(OverviewRefresh, 0xa5ae1c)(page, object, change);
    planner_drawing = nested;
    planner_sync(page);
}

static bool planner_event(void *page, uint32_t id, Fm24CompareEvent *event) {
    const WidgetEvent original = NATIVE(WidgetEvent, 0xa4d28c);
    if (!planner_page(page)) return original(page, id, event);
    if (id == FOURCC('t','c','C','n')) return true;
    const bool handled = original(page, id, event);
    if (planner_drawing || !handled || id == FOURCC('k','i','l','l')) return handled;
    if (phase_u32(page, PLANNER_MODE) > 1) {
        memset((unsigned char *)page + PLANNER_MODE, 0, 4);
        NATIVE(WidgetRefresh, 0xa5848c)(page);
    }
    planner_sync(page);
    return handled;
}

static void install_planner(bool dependencies) {
    const Fm24Arm64Slot slots[] = {
        {SQUAD_PLANNER + 0x30, 0xa4d28c, (uintptr_t)planner_event},
        {SQUAD_PLANNER + 0x80, 0xa4b648, (uintptr_t)planner_property},
        {SQUAD_PLANNER + 0x210, 0xa5ae1c, (uintptr_t)planner_refresh},
        {CLIENT_LIST_TABLE + 0x198, 0x2d0ad8c, (uintptr_t)planner_list_refresh},
        {CLIENT_LIST_TABLE + 0x1a8, 0x2d0b798, (uintptr_t)planner_list_changed},
        {ROSTER_STARS + 0x80, 0xe7ae58, (uintptr_t)planner_star_property},
    };
    const Fm24Arm64Guard guards[] = {
        {0xa4d28c, 0xd10443ff}, {0xa4b648, 0xd10183ff}, {0xa5ae1c, 0xd10243ff},
        {0x2d0ad8c, 0xd0012fc2}, {0x2d0b798, 0xa9be4ff4}, {0xe7ae58, 0xd10143ff},
        {0xa4b0a8, 0xd10103ff}, {0xa4cd04, 0xd102c3ff}, {0xa54444, 0xd103c3ff},
        {0xa5848c, 0xd100c3ff}, {0xa4c688, 0xd10103ff}, {0xa4fdc0, 0xd10103ff},
        {0x2d0ada8, 0xd10403ff}, {0x2d0b80c, 0xd101c3ff}, {0x2d10964, 0xa9be4ff4},
        {0x2db42e4, 0xf9417c00}, {0x2db41b4, 0xf9436408}, {0x2db6f50, 0x37f80162},
        {0x2e9f464, 0xd10103ff}, {0x38577c0, 0xd10183ff}, {0x43167ac, 0xd10143ff},
        {0x4320270, 0xd10183ff}, {0x4317874, 0xa9be4ff4}, {0x43165f4, 0xd100c3ff},
        {0xf85258, 0xa9be4ff4},
        {0x431fcc8, 0xa9be4ff4}, {0xf84d18, 0xd10143ff}, {0x48aa138, 0x11003c08},
        {0x2690e8, 0x17ffff89}, {0x268f0c, 0xa9bd57f6}, {0x278498, 0xa9bb67fa},
        {0x20c6ef4, 0x91400400}, {0x44402a4, 0x39408008}, {0x20c6d64, 0xd100c3ff},
        {0x20c8d70, 0x7100643f}, {0x27836c, 0xd100c3ff}, {0xa4b79c, 0x390002c0},
        {0xa4b880, 0xb9032a60}, {0xa4b9f0, 0x390002c0}, {0xa4da28, 0x54004860},
        {0xa4d96c, 0xb9032a60}, {0xa4e354, 0x39000340}, {0xa4e8ac, 0xb9032a60},
        {0xa4cd34, 0x52849408}, {0xa4cf50, 0x72ae8ca1}, {0xa4cf84, 0x72ad0d21},
        {0xa5b088, 0x52843d08}, {0xa5b0c0, 0xf910ee75}, {0xa5b36c, 0x39000300},
        {0xa5b3c4, 0x97e05259}, {0xa5b468, 0x39415701}, {0xa50708, 0x94f9668c},
        {0xa50748, 0x9414d174}, {0xa50b10, 0x94f7a20e}, {0xe7ae94, 0x911dc260},
        {0xe7afac, 0x9480912e}, {0x2e9f69c, 0x910e8260}, {0x2db6f54, 0xb9438c08},
        {0x2db6f60, 0xf9436409}, {0x268f38, 0x912ca108}, {0x269090, 0x94003d02},
        {0x3490054, 0xd000f388}, {0x277958, 0xa9bc5ff8}, {0x2797d4, 0xd10343ff},
        {0xa572c4, 0xd101c3ff}, {0x2de62e0, 0xa941a009}, {0x27981c, 0x7100669f},
        {0x279820, 0x54000568}, {0xa4b9a8, 0x940004d7}, {0xa57310, 0x94be5b66},
        {0xa57318, 0x94be47c9}, {0xa507cc, 0x39400368}, {0xa507e4, 0x97e09ee2},
    };
    planner_ready = dependencies &&
        comparison_body(0xa4d28c, 0xa4f390, UINT64_C(0x4dfaee8a0e23555c)) &&
        comparison_body(0xa4b648, 0xa4bc50, UINT64_C(0x360a96fadbc9f173)) &&
        comparison_body(0xa5ae1c, 0xa5b868, UINT64_C(0x710cf52c3549d6a1)) &&
        comparison_body(0x2d0ad8c, 0x2d0ada8, UINT64_C(0x4560ffabafb4fe21)) &&
        comparison_body(0x2d0b798, 0x2d0b80c, UINT64_C(0x72995b321c721f7b)) &&
        comparison_body(0xe7ae58, 0xe7b00c, UINT64_C(0x9c10f72e5482d701)) &&
        comparison_body(0xa4b0a8, 0xa4b648, UINT64_C(0x1a7b427104e0b468)) &&
        comparison_body(0xa4cd04, 0xa4d284, UINT64_C(0x156999c7888709d5)) &&
        comparison_body(0xa54444, 0xa54ac4, UINT64_C(0x6b20c6b8586fc1d3)) &&
        comparison_body(0xa5848c, 0xa585c0, UINT64_C(0x83e7121a1ea0d3b4)) &&
        comparison_body(0xa4c688, 0xa4c7e4, UINT64_C(0xf2b4e5fef193f8c1)) &&
        comparison_body(0xa4fdc0, 0xa4fe8c, UINT64_C(0x88a21adc498730c4)) &&
        comparison_body(0x2d0ada8, 0x2d0b534, UINT64_C(0xfceeafabb5fb1e76)) &&
        comparison_body(0x2d0b80c, 0x2d0ba34, UINT64_C(0x29d4f7da9690330d)) &&
        comparison_body(0x2d10964, 0x2d109a8, UINT64_C(0x87cf9a7c4fd6b4d5)) &&
        comparison_body(0x2db42e4, 0x2db42f8, UINT64_C(0xd5033dc16409d2b0)) &&
        comparison_body(0x2db41b4, 0x2db41c8, UINT64_C(0x42a20ee9dc25b837)) &&
        comparison_body(0x2db6f50, 0x2db6fac, UINT64_C(0x5275772d6477ab88)) &&
        comparison_body(0x2e9f464, 0x2e9f78c, UINT64_C(0x977538c420ff36e1)) &&
        comparison_body(0x38577c0, 0x3857fd4, UINT64_C(0xf290c535a694e745)) &&
        comparison_body(0x43167ac, 0x4316870, UINT64_C(0x71fedfd6b643947b)) &&
        comparison_body(0x4320270, 0x4320490, UINT64_C(0x302ad97a6581f766)) &&
        comparison_body(0x4317874, 0x4317908, UINT64_C(0xe8aca1c78d1f48bd)) &&
        comparison_body(0x43165f4, 0x4316628, UINT64_C(0x6c6f1ae88a7d9692)) &&
        comparison_body(0x431fcc8, 0x431fcfc, UINT64_C(0x7265d8c0ca1af748)) &&
        comparison_body(0xf85258, 0xf852a0, UINT64_C(0xc97433c9425f16f1)) &&
        comparison_body(0xf84d18, 0xf84da4, UINT64_C(0xc4e8fa9854ce29c3)) &&
        comparison_body(0x48aa138, 0x48aa160, UINT64_C(0xa22d8a5b1cb4d818)) &&
        comparison_body(0x2690e8, 0x2690ec, UINT64_C(0x6b1d446741fdf844)) &&
        comparison_body(0x268f0c, 0x2690e8, UINT64_C(0x3d82423e66f730d4)) &&
        comparison_body(0x278498, 0x2787b8, UINT64_C(0xac2d2251e52c97a0)) &&
        comparison_body(0x20c6ef4, 0x20c6efc, UINT64_C(0x12ac9d1ee8ee5d5c)) &&
        comparison_body(0x44402a4, 0x44402d0, UINT64_C(0x685a2727354eed62)) &&
        comparison_body(0x20c6d64, 0x20c6dd8, UINT64_C(0x4b78a5c3de11834d)) &&
        comparison_body(0x20c8d70, 0x20c8d8c, UINT64_C(0xa928311c7021fb3f)) &&
        comparison_body(0x27836c, 0x2783d8, UINT64_C(0x486de0ecaa3285d4)) &&
        comparison_body(0x3490054, 0x3490098, UINT64_C(0x42708308a96210ed)) &&
        comparison_body(0x277958, 0x277a44, UINT64_C(0xf929dd910b8626ac)) &&
        comparison_body(0x2797d4, 0x279d88, UINT64_C(0xc2e3547fa2c793f3)) &&
        comparison_body(0xa572c4, 0xa57428, UINT64_C(0x9328655fe3819511)) &&
        comparison_body(0x2de62e0, 0x2de6374, UINT64_C(0xbb235d215ef46e3f)) &&
        *(const uintptr_t *)(fm_image + TACTIC_VTABLE + 0x130) == fm_image + 0x2797d4 &&
        *(const uintptr_t *)(fm_image + PLANNER_PITCH + 0x210) == fm_image + 0xf85258 &&
        fm24_arm64_install(fm_image, NULL, 0, slots, sizeof slots / sizeof *slots,
                           guards, sizeof guards / sizeof *guards);
    fprintf(stderr, "[FMPro] FM24 Squad Planner IP roles %s\n", planner_ready ? "loaded" : "skipped");
}
