/* FM24 24.4.2 arm64. Resolve the current manager and formation from
 * the career, including when Training opens before the tactics page. */
typedef void *(*CareerTeamLookup)(void *, void *);

static int career_size(PhasePtr obj, int at, int max) {
    uintptr_t a = (uintptr_t)phase_ptr(obj, at), b = (uintptr_t)phase_ptr(obj, at + 8);
    return a && b >= a && (b - a) % 8 == 0 && (b - a) / 8 <= (unsigned)max ? (int)((b - a) / 8) : 0;
}

static PhasePtr career_item(PhasePtr obj, int at, int i) {
    return phase_ptr(phase_ptr(obj, at), i * 8);
}

static PhasePtr career_global(uint32_t rva) {
    return phase_ptr((void *)fm_image, rva);
}

static PhasePtr career_node(PhasePtr d, PhasePtr team) {
    PhasePtr n = phase_ptr(d, 0x50);
    for (int depth = 0; n && depth < 64; ++depth) {
        PhasePtr key = phase_ptr(n, 0x20);
        if (key == team) return n;
        n = phase_ptr(n, (uintptr_t)key < (uintptr_t)team ? 8 : 0);
    }
    return NULL;
}

static PhasePtr career_human(void) {
    PhasePtr reg = career_global(0x525d400);
    return career_size(reg, 0x18, 8) == 1 ? career_item(reg, 0x18, 0) : NULL;
}

static PhasePtr career_team(PhasePtr human) {
    return human ? NATIVE(PhaseUnary, 0x32072b0)(human) : NULL;
}

static PhasePtr career_tactics(PhasePtr human, PhasePtr team) {
    PhasePtr tm = career_global(0x5277750);
    for (int i = 0; i < career_size(tm, 0x18, 256); ++i) {
        PhasePtr map = career_item(tm, 0x18, i);
        if (phase_ptr(map, 0x80) == human) return NATIVE(CareerTeamLookup, 0x19a9e1c)(map, team);
    }
    return NULL;
}

static PhasePtr career_training_node(PhasePtr h, PhasePtr team) {
    PhasePtr m = career_global(0x5277630);
    if (!h || !team) return NULL;
    for (int i = 0; i < career_size(m, 0x18, 256); ++i) {
        PhasePtr d = career_item(m, 0x18, i);
        if (phase_ptr(d, 0x80) == h + 0x580) return career_node(d, team);
    }
    return NULL;
}

/* The manager record and the editable TACTIC each own a vector of
 * formations followed by the selected index. Leave the vector intact. */
static bool lock_primary_slot(PhasePtr slots, PhasePtr training) {
    int count = career_size(slots, 8, TACTIC_COUNT);
    if (!count || !career_item(slots, 8, 0)) return false;
    if (slots[0x20]) slots[0x20] = 0;
    if (training && training[0x79]) training[0x79] = 0;
    return true;
}

/* Keep the manager's active index and Training Overview's primary
 * index on slot zero without removing any stored formations. */
static void lock_primary_on_load(void) {
    PhasePtr human = career_human();
    PhasePtr team = career_team(human);
    PhasePtr record = team ? career_tactics(human, team) : NULL;
    if (record) lock_primary_slot(record + 0xff8, career_training_node(human, team));
}

/* Append to the probe's open fixture object on the Application thread.
 * The match roster supplies the final XI. R supplies only the active tactic
 * and its 96-bit native projection, never the training node's priority. */
static bool career_kickoff_fields(FILE *out, PhasePtr record) {
    int count = career_size(record, 0x1000, TACTIC_COUNT);
    if (!count || record[0x1018] >= count) return false;
    unsigned slot = record[0x1018];
    PhasePtr formation = career_item(record, 0x1000, slot);
    if (!formation) return false;
    Fm24TiBits bits = ti_read_words(formation);
    return fprintf(out, ",\"active_slot\":%u,\"tactic_count\":%d,\"fm24_bits\":\"0x%08x%08x%08x\"",
                   slot, count, bits.words[2], bits.words[1], bits.words[0]) > 0;
}

__attribute__((visibility("default")))
bool fmpro_kickoff_context(FILE *out, uint32_t home, uint32_t away) {
    if (!out || !phase_u32(native_game(), 0x90)) return false;
    PhasePtr human = career_human();
    PhasePtr team = career_team(human);
    uint32_t id = phase_u32(team, 8);
    return team && (id == home || id == away) &&
           career_kickoff_fields(out, career_tactics(human, team));
}

static bool career_tactic(void *owner) {
    if (!owner || owner == right_tactic || *(uintptr_t *)owner != fm_image + TACTIC_VTABLE ||
        NATIVE(TacticPredicate, 0x266890)(owner)) return false;
    PhasePtr team = phase_ptr(owner, 0x4a88);
    return team && human_team(team);
}

static bool lock_primary_owner(void *owner) {
    return career_tactic(owner) && lock_primary_slot((PhasePtr)owner + 0x1360, NULL);
}

typedef void (*SelectTactic)(void *, int, bool);
typedef bool (*SetTactic)(void *, int, const void *);
typedef void (*ClearTactic)(void *, int);
static uintptr_t select_original, set_tactic_original, clear_original;

static void select_tactic(void *owner, int slot, bool swap) {
    /* Reject before FM exchanges the assignments of two tactics. */
    if (slot && lock_primary_owner(owner)) return;
    ((SelectTactic)select_original)(owner, slot, swap);
}

static bool set_tactic(void *owner, int slot, const void *formation) {
    /* The native setter appends a formation if slot == count. */
    if (slot && career_tactic(owner)) return false;
    return ((SetTactic)set_tactic_original)(owner, slot, formation);
}

static void clear_tactic(void *owner, int slot) {
    if (!career_tactic(owner)) {
        ((ClearTactic)clear_original)(owner, slot);
        return;
    }
    if (slot) return;
    if (career_size(owner, 0x1368, TACTIC_COUNT) <= 1) {
        ((ClearTactic)clear_original)(owner, slot);
        return;
    }
    /* Native remove (0x444047c) promotes slot 1 on multi-tactic saves.
     * Use the same empty formation as the one-slot branch (0x44404cc),
     * replacing slot zero through the regular editor update path. */
    _Alignas(16) unsigned char empty[0x488];
    const uint32_t shape = 0x218;
    NATIVE(FormationConstruct, 0xcb360)(empty, &shape, true);
    set_tactic(owner, 0, empty);
    destroy_native_formation(empty);
}

/* Same localized formation label as tactic_slot_button (0x8f5908).
 * FM returns the string reference through x8. */
static void career_shape_name(void *formation, char *out, size_t size) {
    void *name = NULL;
    fm24_phase_archive_resolve(fm_image + 0x44503d0, formation, NULL, &name);
    if (name) {
        const char *text = (const char *)name + sizeof(uint32_t);
        if (*text) strlcpy(out, text, size);
        NATIVE(Fm24PhaseArchivePathDestroy, 0x42a2dd4)(&name);
    }
}

static void career_summary(void *panel) {
    void *label = find_descendant(panel, FOURCC('f', 'm', 'P', 'h'));
    if (!label) return;
    char ip[256] = "—", oop[256] = "—", text[560];
    PhasePtr human = career_human();
    PhasePtr team = career_team(human);
    PhasePtr record = team ? career_tactics(human, team) : NULL;
    PhasePtr primary = career_size(record, 0x1000, TACTIC_COUNT) ? career_item(record, 0x1000, 0) : NULL;
    if (primary) {
        career_shape_name(primary, ip, sizeof ip);
        /* Mirror bind_native_right's initial copy until a live or saved
         * off-ball shape exists, even if Training is opened first. */
        strlcpy(oop, ip, sizeof oop);
        const unsigned char *game = native_game();
        Fm24PhaseSave save = {.career = phase_u32(game, 0x90), .team = phase_u32(team, 8)};
        if (right_tactic && right_team == team && right_editable && !right_slot &&
            game && right_game == game && right_generation == native_game_generation(game) &&
            right_database == career_global(0x5302518) && !updating_right) {
            void *formation = native_formation(right_tactic);
            if (formation) career_shape_name(formation, oop, sizeof oop);
        } else if (save.career && resolve_local_save_path(save.path)) {
            uint32_t xi[11] = {0}, players[11];
            for (int i = 0; i < 11; ++i) {
                int index = (int)phase_u32(record, 0x1020 + 4 * i);
                if (person_index(index)) xi[i] = native_person_uid(NATIVE(FindPerson, 0x34c710c)(index));
            }
            _Alignas(16) unsigned char formation[0x488];
            const uint32_t shape = 0x218;
            NATIVE(FormationConstruct, 0xcb360)(formation, &shape, true);
            pthread_mutex_lock(&right_save_lock);
            bool loaded = load_off_ball(&save, formation, players, xi);
            pthread_mutex_unlock(&right_save_lock);
            if (loaded) career_shape_name(formation, oop, sizeof oop);
            destroy_native_formation(formation);
        }
    }
    snprintf(text, sizeof text, "有球：%s    |    无球：%s", ip, oop);
    if (overview_debug) fprintf(stderr, "[FMPro] training summary %s\n", text);
    overview_set_text(label, ROLE_TEXT, text);
}

static void career_overview_refresh(void *panel) {
    NATIVE(WidgetRefresh, 0xab2914)(panel);
    career_summary(panel);
}

static bool career_overview_event(void *panel, uint32_t id, Fm24CompareEvent *event) {
    bool result = NATIVE(WidgetEvent, 0xaaf4fc)(panel, id, event);
    if (id == FOURCC('s','h','w','n') || id == FOURCC('s','h','w','p')) career_summary(panel);
    return result;
}

static void install_single_tactic(void) {
    const Fm24Arm64Hook hooks[] = {
        {{0x282ee4, 0xa9bc5ff8}, (uintptr_t)select_tactic, &select_original, false},
        {{0x28386c, 0xa9be4ff4}, (uintptr_t)set_tactic, &set_tactic_original, false},
        {{0x278de4, 0xa9bd57f6}, (uintptr_t)clear_tactic, &clear_original, false},
    };
    const Fm24Arm64Slot slots[] = {
        {0x5020d80 + 0x30, 0xaaf4fc, (uintptr_t)career_overview_event},
        {0x5020d80 + 0x210, 0xab2914, (uintptr_t)career_overview_refresh},
    };
    if (fm24_arm64_install(fm_image, hooks, sizeof hooks / sizeof *hooks, slots,
                           sizeof slots / sizeof *slots, NULL, 0))
        fputs("[FMPro] single career tactic loaded\n", stderr);
}
