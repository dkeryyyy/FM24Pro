/* FM24 24.4.2 ARM64 progression bindings. Included after the training bindings. */
#ifndef FMPRO_FM24_PROGRESSION_NATIVE_H
#define FMPRO_FM24_PROGRESSION_NATIVE_H

#include "fm24_progression_sites.h"
#include "fm24_progression_trace.h"

typedef void (*ProgressionUpdate)(void *, unsigned char *, uint64_t, void *, unsigned);
typedef void (*ProgressionBatch)(void *, uint64_t, void *, uint64_t, uint64_t);
typedef void (*ProgressionAssign)(void *, void *);
typedef unsigned (*ProgressionHasTarget)(const void *, unsigned);
typedef bool (*ProgressionNativeRole)(const void *, uint32_t *, uint64_t *, unsigned,
                                      void *, void *, void *, void *);
typedef bool (*ProgressionRehabEligible)(int, void *, unsigned, unsigned, void *);
typedef void *(*ProgressionTeamManager)(const void *);
typedef unsigned (*ProgressionHumanHoliday)(const void *);

typedef struct {
    const unsigned char *game;
    const void *database;
    uint32_t generation, career;
} Fm24ProgressionWorld;

typedef struct {
    unsigned char *player;
    const void *person;
    Fm24ProgressionPlan plan;
    Fm24ProgressionTracePlayer *trace;
    bool active, goalkeeper, specialized_rehab;
} Fm24ProgressionNativePlayer;

typedef struct {
    Fm24ProgressionWorld world;
    uint64_t cache_generation;
    Fm24ProgressionTraceBatch *trace;
} Fm24ProgressionNativeBatch;

static Fm24ProgressionMode progression_mode;
static uintptr_t progression_original_batch;
static Fm24ProgressionTables progression_tables;
static Fm24ProgressionAiCache progression_ai_cache;
static Fm24ProgressionTrace progression_trace;
static _Atomic uint64_t progression_trace_sequence;
static _Atomic uint64_t progression_load_revision;
static _Thread_local Fm24ProgressionNativeBatch *progression_batch;
static _Thread_local Fm24ProgressionNativePlayer *progression_player;

static pthread_mutex_t progression_assignment_lock = PTHREAD_MUTEX_INITIALIZER;
static Fm24ProgressionWorld progression_writer_world;
static struct {
    _Atomic uint64_t revision;
    _Atomic uintptr_t game, database;
    _Atomic uint32_t generation, career;
} progression_cache_world;

static Fm24ProgressionWorld progression_world(void) {
    const unsigned char *game = native_game();
    Fm24ProgressionWorld world = {
        .game = game,
        .database = *(const void *const *)(fm_image + 0x5302518),
        .generation = native_game_generation(game),
    };
    if (game) {
        memcpy(&world.career, game + 0x90, sizeof world.career);
    }
    return world;
}

static bool progression_same_world(Fm24ProgressionWorld a, Fm24ProgressionWorld b) {
    return a.game == b.game && a.database == b.database &&
        a.generation == b.generation && a.career == b.career;
}

static uint64_t progression_world_cache(Fm24ProgressionWorld world) {
    const uint64_t before = atomic_load(&progression_cache_world.revision);
    if (!before || (before & 1) ||
        atomic_load(&progression_cache_world.game) != (uintptr_t)world.game ||
        atomic_load(&progression_cache_world.database) != (uintptr_t)world.database ||
        atomic_load(&progression_cache_world.generation) != world.generation ||
        atomic_load(&progression_cache_world.career) != world.career) {
        return 0;
    }
    const uint64_t generation = fm24_progression_cache_generation(&progression_ai_cache, world.career);
    return atomic_load(&progression_cache_world.revision) == before ? generation : 0;
}

static void progression_set_cache_world(Fm24ProgressionWorld world) {
    if (progression_same_world(progression_writer_world, world)) {
        return;
    }
    atomic_fetch_add(&progression_cache_world.revision, 1);
    fm24_progression_cache_reset(&progression_ai_cache, world.career);
    atomic_store(&progression_cache_world.game, (uintptr_t)world.game);
    atomic_store(&progression_cache_world.database, (uintptr_t)world.database);
    atomic_store(&progression_cache_world.generation, world.generation);
    atomic_store(&progression_cache_world.career, world.career);
    progression_writer_world = world;
    atomic_fetch_add(&progression_cache_world.revision, 1);
}

static void progression_save_loaded(void) {
    if (progression_mode != FM24_PROGRESSION_HYBRID) {
        return;
    }
    pthread_mutex_lock(&progression_assignment_lock);
    atomic_fetch_add(&progression_load_revision, 1);
    progression_set_cache_world((Fm24ProgressionWorld){0});
    pthread_mutex_unlock(&progression_assignment_lock);
}

static uint32_t progression_date(void) {
    return *(const uint32_t *)(fm_image + 0x528cc28);
}

static unsigned char *progression_object_base(void *object, int slot) {
    const ptrdiff_t *vtable = *(const ptrdiff_t *const *)object;
    return (unsigned char *)object + vtable[slot];
}

static unsigned char *progression_person(void *player) {
    return progression_object_base(player, -3);
}

static const unsigned char *progression_active_team(void *person) {
    // The roster setter stores the active squad in PLAYER+0x128. PERSON+0x298
    // returns that TEAM; +0x2a8 follows TEAM+0x30 to its CLUB.
    return METHOD(PersonPlayer, person, 0x298)(person);
}

static bool progression_human_team(const unsigned char *team) {
    if (!team || human_team(team)) {
        return team != NULL;
    }
    // The stock flag writer (0x3a87d14) clears bit 0 while this squad's
    // human manager is on holiday. Resolve the same manager and holiday state.
    void *manager;
    if (team[0x28]) {
        manager = NATIVE(ProgressionTeamManager, 0x3a6868c)(team);
    } else {
        memcpy(&manager, team + 0x80, sizeof manager);
    }
    if (!manager) {
        return false;
    }
    void *person = progression_object_base(manager, -4);
    const unsigned char *owner = METHOD(PersonPlayer, person, 0x6b8)(person);
    return owner && (owner[0x424] || NATIVE(ProgressionHumanHoliday, 0x367f9fc)(owner));
}

static int progression_ca(const unsigned char *player) {
    uint16_t ca;
    memcpy(&ca, player + 0x1f8, sizeof ca);
    return ca;
}

static const int8_t *progression_raw(const unsigned char *player) {
    return (const int8_t *)player + 0x200 + FM24_PROGRESSION_FIRST_ATTRIBUTE;
}

static void progression_stock(void *person, const unsigned char *player,
                               uint32_t *position, uint64_t *role, int *focus) {
    const unsigned char *training = METHOD(PersonPlayer, person, 0x780)(person);
    const void *selection = training ? *(const void *const *)(training + 8) : NULL;
    if (selection) {
        NATIVE(ProgressionNativeRole, 0x38ad0ac)(selection, position, role, 0, NULL, NULL, NULL, NULL);
    }
    const unsigned char *record = *(const unsigned char *const *)(player + 0x168);
    *focus = record && record[6] < FM24_PROGRESSION_STOCK_FOCUS_COUNT ? record[6] : -1;
}

static bool progression_rehab_eligible(int focus, void *player) {
    return NATIVE(ProgressionRehabEligible, 0x1fc1c48)(focus, player, 0, 0, NULL);
}

static bool progression_can_focus(unsigned char *player) {
    typedef uint32_t (*ProgressionFocusStamp)(const void *, const void *);
    const void *calendar = *(const void *const *)(fm_image + 0x52728a0);
    const uint32_t no_stamp = *(const uint32_t *)(fm_image + 0x4b10294);
    const uint32_t stamp = calendar
        ? NATIVE(ProgressionFocusStamp, 0x1c64660)(calendar, player) : no_stamp;
    return !((stamp ^ no_stamp) & UINT32_C(0xffff01ff)) &&
        progression_object_base(player, -4)[0x13a] <= 0xf8;
}

static void progression_update(void *manager, unsigned char *player, uint64_t flags,
                               void *argument, unsigned final_flag) {
    const ProgressionUpdate original = NATIVE(ProgressionUpdate, FM24_PROGRESSION_PLAYER);
    Fm24ProgressionNativeBatch *batch = progression_batch;
    if (!batch || !player) {
        original(manager, player, flags, argument, final_flag);
        return;
    }
    unsigned char *person = progression_person(player);
    const unsigned char *team = progression_active_team(person);
    const bool human = progression_human_team(team);
    const uint32_t uid = native_person_uid(person);
    uint32_t team_id = 0;
    if (team) {
        memcpy(&team_id, team + 8, sizeof team_id);
    }
    const bool active = progression_mode != FM24_PROGRESSION_OFF && batch->world.game && uid;
    Fm24ProgressionNativePlayer context = {.player = player, .person = person, .active = active};
    Fm24ProgressionSource source = FM24_PROGRESSION_BASELINE;
    Fm24ProgressionAssignment cached;
    bool has_cache = false;
    if (active) {
        const uint64_t generation = batch->cache_generation;
        const uint32_t career = batch->world.career;
        has_cache = !human && generation &&
            fm24_progression_cache_generation(&progression_ai_cache, career) == generation &&
            fm24_progression_cache_get(&progression_ai_cache, career, uid, &cached) &&
            fm24_progression_cache_generation(&progression_ai_cache, career) == generation;
        source = human ? FM24_PROGRESSION_HUMAN :
            has_cache ? FM24_PROGRESSION_AI_CACHE : FM24_PROGRESSION_AI_O1;
    }
    if (batch->trace) {
        context.trace = fm24_progression_trace_player(&progression_trace, batch->trace,
                                                      human, team_id, source);
    }
    if (!active && !context.trace) {
        original(manager, player, flags, argument, final_flag);
        return;
    }

    uint32_t position = 0;
    uint64_t role = 0;
    int focus = -1;
    if (!has_cache) {
        progression_stock(person, player, &position, &role, &focus);
    }
    if (active) {
        const int8_t *positions = overview_live_positions(player);
        context.goalkeeper = positions && positions[FM_POSITION_GK] >= 15;
        if (!position && positions) {
            position = fm27_primary_position(positions);
        }
        if (has_cache) {
            context.plan = fm24_progression_assignment_plan(&progression_tables, cached,
                                                            context.goalkeeper);
        } else {
            context.plan = fm24_progression_fallback(&progression_tables, position, role, focus,
                                                     context.goalkeeper);
        }
        if (human) {
            const Fm24TrainingPlayer key = {batch->world.career, team_id, uid};
            const Fm24TrainingSelection selection = training_progression_selection(
                batch->world.game, batch->world.database, key);
            context.plan = fm24_progression_human(&progression_tables, context.plan, selection,
                                                  context.goalkeeper);
        }
        if (context.plan.is_rehab && !progression_rehab_eligible(context.plan.focus_id, player)) {
            if (has_cache) {
                progression_stock(person, player, &position, &role, &focus);
                context.plan.focus_id = focus >= 5
                    ? fm24_progression_stock_focus(focus, context.goalkeeper) : FM24_TRAINING_FOCUS_NONE;
            }
            context.plan.focus_mask = has_cache
                ? fm24_progression_focus_mask(context.plan.focus_id, context.goalkeeper) : 0;
            fm24_progression_finish_plan(&context.plan, context.goalkeeper);
        }
    } else {
        const unsigned bit = fm24_progression_stock_role_bit(role);
        context.plan = (Fm24ProgressionPlan){
            .ip_role_id = bit < 64 ? UINT64_C(1) << bit : 0, .focus_id = focus, .focus_scale = 1.0,
        };
        if (focus == 4) {
            const int8_t *positions = overview_live_positions(player);
            context.goalkeeper = positions && positions[FM_POSITION_GK] >= 15;
        }
    }
    if (context.trace) {
        *context.trace = (Fm24ProgressionTracePlayer){
            .uid = uid, .team = team_id, .human = human, .source = source,
            .ca_before = progression_ca(player),
        };
        memcpy(context.trace->before, progression_raw(player), sizeof context.trace->before);
    }
    Fm24ProgressionNativePlayer *previous = progression_player;
    progression_player = &context;
    original(manager, player, flags, argument, final_flag);
    progression_player = previous;
    if (context.trace) {
        context.trace->plan = context.plan;
        context.trace->ca_after = progression_ca(player);
        memcpy(context.trace->after, progression_raw(player), sizeof context.trace->after);
    }
}

static void progression_run_batch(void *manager, uint64_t bucket, void *players,
                                  uint64_t first_flag, uint64_t second_flag) {
    Fm24ProgressionTraceBatch trace = {0};
    Fm24ProgressionNativeBatch batch = {.world = progression_world()};
    if (progression_mode != FM24_PROGRESSION_OFF) {
        training_progression_prepare(batch.world.game, batch.world.database,
                                     batch.world.generation, batch.world.career);
    }
    if (progression_mode == FM24_PROGRESSION_HYBRID) {
        batch.cache_generation = progression_world_cache(batch.world);
    }
    if (progression_trace.file) {
        trace.date = progression_date();
        trace.id = atomic_fetch_add_explicit(&progression_trace_sequence, 1, memory_order_relaxed) + 1;
        pthread_threadid_np(NULL, &trace.thread);
        trace.records = malloc(FM24_PROGRESSION_TRACE_ROWS * sizeof *trace.records);
        trace.started = fm24_progression_now();
        batch.trace = &trace;
    }
    Fm24ProgressionNativeBatch *previous = progression_batch;
    progression_batch = &batch;
    ((ProgressionBatch)progression_original_batch)(manager, bucket, players, first_flag, second_flag);
    progression_batch = previous;
    if (batch.trace) {
        fm24_progression_trace_write_batch(&progression_trace, &trace, progression_mode, fm24_progression_now());
        free(trace.records);
    }
}

static unsigned progression_focus_target(const void *person, unsigned attribute) {
    Fm24ProgressionNativePlayer *context = progression_player;
    if (context && context->person == person && context->active) {
        return !context->plan.is_rehab &&
            (context->plan.focus_mask & fm24_progression_attribute_bit(attribute)) != 0;
    }
    const unsigned result = NATIVE(ProgressionHasTarget, 0x1fd4b9c)(person, attribute);
    if (result && context && context->trace && context->person == person) {
        context->plan.focus_mask |= fm24_progression_attribute_bit(attribute);
    }
    return result;
}

static unsigned progression_role_target(const void *person, unsigned attribute) {
    Fm24ProgressionNativePlayer *context = progression_player;
    if (context && context->person == person && context->active) {
        const Fm24ProgressionTarget kind = fm24_progression_target(&context->plan, attribute);
        return kind == FM24_PROGRESSION_IP || kind == FM24_PROGRESSION_OOP;
    }
    const unsigned result = NATIVE(ProgressionHasTarget, 0x1fd4b10)(person, attribute);
    if (result && context && context->trace && context->person == person) {
        context->plan.ip_mask |= fm24_progression_attribute_bit(attribute);
    }
    return result;
}

__attribute__((visibility("hidden"))) uint64_t fm24_progression_arm_union(void) {
    Fm24ProgressionNativePlayer *context = progression_player;
    if (!context || !context->active) {
        return UINT64_MAX;
    }
    if (context->plan.focus_mask && !context->plan.is_rehab && !progression_can_focus(context->player)) {
        context->plan.focus_mask = 0;
        fm24_progression_finish_plan(&context->plan, context->goalkeeper);
    }
    const float multiplier = (float)context->plan.union_multiplier;
    uint32_t bits;
    memcpy(&bits, &multiplier, sizeof bits);
    return (uint64_t)bits << 32 | context->plan.union_n;
}

__attribute__((visibility("hidden"))) void fm24_progression_arm_observe_union(unsigned count) {
    Fm24ProgressionNativePlayer *context = progression_player;
    if (context && context->trace) {
        context->plan.union_n = count;
    }
}

__attribute__((visibility("hidden"))) int fm24_progression_arm_focus_rep(unsigned attribute) {
    (void)attribute;
    /* First native attribute emitted for each focus by FM27 0x134378c. */
    static const uint8_t representative[FM27_TRAINING_FOCUS_COUNT] = {
        53, 61, 51, 52, 49, 50, 42, 23, 45, 53, 61, 51, 52, 17, 15, 37, 16,
        24, 20, 68, 21, 67, 17, 22, 15, 37, 24, 20, 18, 36, 27, 34, 30,
    };
    const Fm24ProgressionNativePlayer *context = progression_player;
    const int focus = context && context->active ? context->plan.focus_id : -1;
    return (unsigned)focus < FM27_TRAINING_FOCUS_COUNT ? representative[focus] : -1;
}

__attribute__((visibility("hidden"))) uint64_t fm24_progression_arm_gain(float native_m,
        int bonus, unsigned attribute, unsigned focus_hit, unsigned role_hit,
        unsigned intensity, const void *player) {
    const Fm24ProgressionNativePlayer *context = progression_player;
    float multiplier = native_m;
    if (context && context->active && context->player == player) {
        if (focus_hit && !context->plan.is_rehab) {
            fm24_progression_scale_native((float)context->plan.focus_scale, &multiplier, &bonus);
        } else if (role_hit && fm24_progression_target(&context->plan, attribute) == FM24_PROGRESSION_OOP &&
                   intensity <= 2) {
            /* This FM24 build has no matching transient FM27 role coefficient. */
            static const float oop_multiplier[] = {1.5f, 2.0f, 3.0f};
            static const int oop_bonus[] = {3, 6, 8};
            multiplier = oop_multiplier[intensity];
            bonus = oop_bonus[intensity];
        }
    }
    uint32_t bits;
    memcpy(&bits, &multiplier, sizeof bits);
    return (uint64_t)bits << 32 | (uint32_t)bonus;
}

__attribute__((visibility("hidden"))) int fm24_progression_arm_rehab_target(unsigned attribute,
        const void *player, int native_focus) {
    Fm24ProgressionNativePlayer *context = progression_player;
    if (!context || !context->active || context->player != player || native_focus < 0 ||
        !context->plan.is_rehab || !context->plan.focus_mask) {
        return -1;
    }
    context->specialized_rehab = true;
    return (context->plan.focus_mask & fm24_progression_attribute_bit(attribute)) != 0;
}

__attribute__((visibility("hidden"))) int fm24_progression_arm_rehab(int budget, unsigned attribute,
        const void *player, int native_focus) {
    Fm24ProgressionNativePlayer *context = progression_player;
    if (!context || context->player != player) {
        return budget;
    }
    if (!context->active && context->trace) {
        const uint64_t stock_rehab = fm24_progression_focus_mask(4, context->goalkeeper) &
                                     ~fm24_progression_attribute_bit(65);
        if ((unsigned)native_focus < 4 ||
            (context->plan.focus_id == 4 && (stock_rehab & fm24_progression_attribute_bit(attribute)))) {
            context->plan.focus_mask |= fm24_progression_attribute_bit(attribute);
        }
        return budget;
    }
    if (context->active && context->plan.is_rehab &&
        (native_focus >= 0 || !context->specialized_rehab) &&
        (context->plan.focus_mask & fm24_progression_attribute_bit(attribute))) {
        const int scaled = (int)roundf(budget * (float)context->plan.focus_scale);
        return scaled > INT8_MAX ? INT8_MAX : scaled;
    }
    return budget;
}

static uint8_t progression_rehab_mask(unsigned char *player) {
    uint8_t mask = 0;
    for (int focus = 0; focus < 5; ++focus) {
        if (progression_rehab_eligible(focus, player)) {
            mask |= (uint8_t)(1U << focus);
        }
    }
    return mask;
}

typedef struct {
    void *const *begin, *const *end;
} Fm24ProgressionNativeRange;

static size_t progression_range_count(Fm24ProgressionNativeRange range, size_t limit) {
    const uintptr_t first = (uintptr_t)range.begin, end = (uintptr_t)range.end;
    return first && end >= first && (end - first) / sizeof(void *) <= limit &&
        (end - first) % sizeof(void *) == 0 ? (end - first) / sizeof(void *) : 0;
}

static size_t progression_cache_team(unsigned char *team, uint64_t generation,
                                     Fm24ProgressionWorld world, uint32_t day) {
    if (!team || team[0x2f] != 0 || progression_human_team(team)) {
        return 0;
    }
    Fm24ProgressionNativeRange roster;
    memcpy(&roster, team + 0x38, sizeof roster);
    const size_t count = progression_range_count(roster, FM24_PROGRESSION_AI_CAPACITY);
    size_t cached = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!roster.begin[i]) {
            continue;
        }
        void *person = progression_person(roster.begin[i]);
        unsigned char *player = METHOD(PersonPlayer, person, 0x720)(person);
        const uint32_t uid = native_person_uid(person);
        if (!player || !uid) {
            continue;
        }
        Fm24ProgressionAiInput input = {.day = day};
        progression_stock(person, player, &input.position, &input.stock_role_mask, &input.stock_focus_id);
        const int8_t *positions = overview_live_positions(player);
        if (positions) {
            memcpy(input.positions, positions, sizeof input.positions);
            input.goalkeeper = positions[FM_POSITION_GK] >= 15;
        }
        input.rehab_mask = progression_rehab_mask(player);
        const int8_t *raw = progression_raw(player);
        for (size_t attribute = 0; attribute < sizeof input.attributes; ++attribute) {
            input.attributes[attribute] = raw[attribute] > 0 ? (uint8_t)raw[attribute] : 0;
        }
        Fm24ProgressionAssignment previous;
        const bool had_previous = fm24_progression_cache_get(&progression_ai_cache, world.career, uid, &previous);
        const Fm24ProgressionAssignment assignment = fm24_progression_select_ai(
            &progression_tables, &input, had_previous ? &previous : NULL);
        cached += fm24_progression_cache_put_generation(&progression_ai_cache, generation, uid, assignment);
    }
    return cached;
}

static void progression_assign(void *manager, void *group) {
    const uint64_t start = progression_trace.file ? fm24_progression_now() : 0;
    const uint64_t revision = atomic_load(&progression_load_revision);
    const Fm24ProgressionWorld world = progression_world();
    NATIVE(ProgressionAssign, FM24_PROGRESSION_AI_ASSIGN)(manager, group);
    if (!world.game || !group) {
        return;
    }
    size_t clubs = 0, players = 0;
    const uint32_t date = progression_date();
    pthread_mutex_lock(&progression_assignment_lock);
    if (revision == atomic_load(&progression_load_revision) &&
        progression_same_world(world, progression_world())) {
        progression_set_cache_world(world);
        const uint64_t generation = fm24_progression_cache_generation(&progression_ai_cache, world.career);
        Fm24ProgressionNativeRange teams;
        memcpy(&teams, (const unsigned char *)group + 0x18, sizeof teams);
        const size_t count = progression_range_count(teams, FM24_PROGRESSION_AI_CAPACITY);
        const uint32_t day = fm24_progression_day(date);
        for (size_t i = 0; i < count; ++i) {
            const size_t updated = progression_cache_team(teams.begin[i], generation, world, day);
            players += updated;
            clubs += updated != 0;
        }
    }
    pthread_mutex_unlock(&progression_assignment_lock);
    if (progression_trace.file && (clubs > 0 || players > 0)) {
        fm24_progression_trace_write_ai(&progression_trace, progression_mode, date,
                                        clubs, players, fm24_progression_now() - start);
    }
}

extern void fm24_progression_arm_union_shim(void);
extern void fm24_progression_arm_observe_union_shim(void);
extern void fm24_progression_arm_focus_rep_shim(void);
extern void fm24_progression_arm_gain_shim(void);
extern void fm24_progression_arm_rehab_target_shim(void);
extern void fm24_progression_arm_rehab_shim(void);

static void install_progression_hooks(void) {
    const char *mode = getenv("FMPRO_PROGRESSION_MODE");
    const char *disable = getenv("FMPRO_PROGRESSION_DISABLE");
    const char *trace = getenv("FMPRO_PROGRESSION_TRACE");
    progression_mode = (disable && strcmp(disable, "1") == 0) || (mode && strcmp(mode, "off") == 0)
        ? FM24_PROGRESSION_OFF : mode && strcmp(mode, "o1") == 0
        ? FM24_PROGRESSION_O1 : FM24_PROGRESSION_HYBRID;
    if (trace && *trace) {
        fm24_progression_trace_open(&progression_trace, trace);
    }
    if (progression_mode == FM24_PROGRESSION_OFF && !progression_trace.file) {
        fputs("[FMPro] FM24 progression skipped (mode=off, trace unavailable)\n", stderr);
        return;
    }
    const Fm24Arm64Hook hooks[] = {
        {FM24_PROGRESSION_BATCH_SITE, (uintptr_t)progression_run_batch, &progression_original_batch, false},
#define PROGRESSION_PLAYER_HOOK(offset, word) {{offset, word}, (uintptr_t)progression_update, NULL, true},
        FM24_PROGRESSION_PLAYER_SITES(PROGRESSION_PLAYER_HOOK)
#undef PROGRESSION_PLAYER_HOOK
#define PROGRESSION_FOCUS_HOOK(offset, word) {{offset, word}, (uintptr_t)progression_focus_target, NULL, true},
        FM24_PROGRESSION_FOCUS_SITES(PROGRESSION_FOCUS_HOOK)
#undef PROGRESSION_FOCUS_HOOK
        {FM24_PROGRESSION_IP_SITE, (uintptr_t)progression_role_target, NULL, true},
    };
    const Fm24Arm64Hook baseline_hooks[] = {
        {FM24_PROGRESSION_COUNT_FOCUS_SITE, (uintptr_t)progression_focus_target, NULL, true},
        {FM24_PROGRESSION_COUNT_IP_SITE, (uintptr_t)progression_role_target, NULL, true},
        {FM24_PROGRESSION_UNION_OBSERVE_SITE, (uintptr_t)fm24_progression_arm_observe_union_shim, NULL, true},
        {FM24_PROGRESSION_REHAB_SITE, (uintptr_t)fm24_progression_arm_rehab_shim, NULL, true},
    };
    const Fm24Arm64Hook active_hooks[] = {
        {FM24_PROGRESSION_UNION_SITE, (uintptr_t)fm24_progression_arm_union_shim, NULL, true},
        {FM24_PROGRESSION_FOCUS_REP_SITE, (uintptr_t)fm24_progression_arm_focus_rep_shim, NULL, true},
        {FM24_PROGRESSION_GAIN_SITE, (uintptr_t)fm24_progression_arm_gain_shim, NULL, true},
        {FM24_PROGRESSION_REHAB_TARGET_SITE, (uintptr_t)fm24_progression_arm_rehab_target_shim, NULL, true},
        {FM24_PROGRESSION_REHAB_SITE, (uintptr_t)fm24_progression_arm_rehab_shim, NULL, true},
    };
    Fm24Arm64Hook selected[sizeof hooks / sizeof *hooks + sizeof active_hooks / sizeof *active_hooks];
    memcpy(selected, hooks, sizeof hooks);
    size_t count = sizeof hooks / sizeof *hooks;
    if (progression_mode == FM24_PROGRESSION_OFF) {
        memcpy(selected + count, baseline_hooks, sizeof baseline_hooks);
        count += sizeof baseline_hooks / sizeof *baseline_hooks;
    } else {
        memcpy(selected + count, active_hooks, sizeof active_hooks);
        count += sizeof active_hooks / sizeof *active_hooks;
        fm24_progression_tables_init(&progression_tables);
    }
    const Fm24Arm64Slot ai = {
        FM24_PROGRESSION_AI_SLOT, FM24_PROGRESSION_AI_ASSIGN, (uintptr_t)progression_assign,
    };
    const bool needs_ai_event = progression_mode == FM24_PROGRESSION_HYBRID;
    if (fm24_arm64_install(fm_image, selected, count, &ai, needs_ai_event ? 1 : 0,
            fm24_progression_contract, sizeof fm24_progression_contract / sizeof *fm24_progression_contract)) {
        fprintf(stderr, "[FMPro] FM24 progression loaded (mode=%s)\n",
                fm24_progression_mode_name(progression_mode));
        return;
    }
    if (progression_trace.file) {
        fclose(progression_trace.file);
        progression_trace.file = NULL;
        freelocale(progression_trace.locale);
        progression_trace.locale = NULL;
    }
}

#endif
