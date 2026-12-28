#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "../host/fm24/fm24_progression.h"

#include <assert.h>

#if defined(__APPLE__)
#include "../host/fm24/fm24_ai_tactics.h"
#include "../host/fm24/fm24_progression_patch_arm64.h"

#include <stddef.h>
#include <sys/mman.h>

/* Stand in for the FM24 objects and calls around the real progression hooks. */
typedef void *(*PersonPlayer)(void *);

typedef struct {
    const uintptr_t *vtable;
    uint32_t index, uid;
    unsigned char *club, *team;
    _Alignas(void *) unsigned char player[0x300];
} ProgressionFixturePerson;

typedef struct {
    const uintptr_t *person_vtable;
    unsigned char *owner;
    const ptrdiff_t *manager_vtable;
} ProgressionFixtureManager;

static uintptr_t fm_image;
static unsigned char fixture_game[0xa4];
static ProgressionFixtureManager fixture_managers[3];
static Fm24TrainingSnapshot fixture_snapshot = FM24_TRAINING_SNAPSHOT_INIT;
static size_t fixture_updates, fixture_assignments, fixture_prepares, fixture_selections;

static uintptr_t fixture_native_address(uint32_t offset);

#define NATIVE(type, offset) ((type)fixture_native_address(offset))
#define METHOD(type, object, offset) ((type)(*(const uintptr_t *const *)(object))[(offset) / 8])

static const unsigned char *native_game(void) {
    return fixture_game;
}

static uint32_t native_game_generation(const unsigned char *game) {
    uint32_t generation = 0;
    if (game) {
        memcpy(&generation, game + 0xa0, sizeof generation);
    }
    return generation;
}

static uint32_t native_person_uid(const unsigned char *person) {
    uint32_t uid;
    memcpy(&uid, person + 0xc, sizeof uid);
    return uid;
}

static bool human_team(const void *team) {
    return (((const unsigned char *)team)[0x2e] & 1) != 0;
}

static const int8_t *overview_live_positions(const void *player) {
    (void)player;
    return NULL;
}

static Fm24TrainingSelection training_progression_selection(const unsigned char *game,
        const void *database, Fm24TrainingPlayer key) {
    ++fixture_selections;
    return fm24_training_snapshot_get_scoped(&fixture_snapshot, key,
        (Fm24TrainingSnapshotScope){game, database, native_game_generation(game)});
}

static inline void training_progression_prepare(const unsigned char *game, const void *database,
                                                uint32_t generation, uint32_t career) {
    assert(game == fixture_game && database == &fm_image && generation == 13 && career == 7);
    ++fixture_prepares;
}

#include "../host/fm24/fm24_progression_native.h"

#undef METHOD
#undef NATIVE

static void fixture_update(void *manager, unsigned char *player, uint64_t flags,
                           void *argument, unsigned final_flag) {
    (void)manager;
    (void)flags;
    (void)argument;
    (void)final_flag;
    ++fixture_updates;
    ++player[0x200 + FM24_PROGRESSION_FIRST_ATTRIBUTE];
}

static void fixture_batch(void *manager, uint64_t count, void *players, uint64_t one, uint64_t two) {
    ProgressionFixturePerson *persons = players;
    assert(fixture_prepares == (progression_mode == FM24_PROGRESSION_HYBRID ? 1U : 0U));
    for (size_t i = 0; i < count; ++i) {
        progression_update(manager, persons[i].player, one, NULL, (unsigned)two);
    }
}

static void fixture_assign(void *manager, void *group) {
    (void)manager;
    (void)group;
    ++fixture_assignments;
}

static bool fixture_rehab(int focus, void *player, unsigned a, unsigned b, void *extra) {
    (void)focus;
    (void)player;
    (void)a;
    (void)b;
    (void)extra;
    return false;
}

static void *fixture_team_manager(const void *team) {
    uint32_t id;
    memcpy(&id, (const unsigned char *)team + 8, sizeof id);
    assert(id == 504);
    return &fixture_managers[0].manager_vtable;
}

static unsigned fixture_human_holiday(const void *owner) {
    /* Keep the simulated predicate separate from the byte read by the stock flag writer. */
    return ((const unsigned char *)owner)[0x425];
}

static uintptr_t fixture_native_address(uint32_t offset) {
    switch (offset) {
    case FM24_PROGRESSION_PLAYER: return (uintptr_t)fixture_update;
    case FM24_PROGRESSION_AI_ASSIGN: return (uintptr_t)fixture_assign;
    case 0x1fc1c48: return (uintptr_t)fixture_rehab;
    case 0x3a6868c: return (uintptr_t)fixture_team_manager;
    case 0x367f9fc: return (uintptr_t)fixture_human_holiday;
    default: assert(false); return 0;
    }
}

static void *fixture_active_team(void *person) {
    return ((ProgressionFixturePerson *)person)->team;
}

static void *fixture_club(void *person) {
    return ((ProgressionFixturePerson *)person)->club;
}

static void *fixture_player(void *person) {
    return ((ProgressionFixturePerson *)person)->player;
}

static void *fixture_no_training(void *person) {
    (void)person;
    return NULL;
}

static void fixture_bind_person(ProgressionFixturePerson *person) {
    static const uintptr_t person_vtable[0x780 / 8 + 1] = {
        [0x298 / 8] = (uintptr_t)fixture_active_team,
        [0x2a8 / 8] = (uintptr_t)fixture_club,
        [0x720 / 8] = (uintptr_t)fixture_player,
        [0x780 / 8] = (uintptr_t)fixture_no_training,
    };
    static const ptrdiff_t player_vtable[] = {-(ptrdiff_t)offsetof(ProgressionFixturePerson, player), 0, 0, 0};
    const ptrdiff_t *player_address_point = player_vtable + 3;
    person->vtable = person_vtable;
    memcpy(person->player, &player_address_point, sizeof player_address_point);
}

static void *fixture_owner(void *person) {
    return ((ProgressionFixtureManager *)person)->owner;
}

static void *fixture_bind_manager(ProgressionFixtureManager *manager, unsigned char *owner) {
    static const uintptr_t person_vtable[0x6b8 / 8 + 1] = {[0x6b8 / 8] = (uintptr_t)fixture_owner};
    static const ptrdiff_t manager_vtable[5] = {
        [0] = -(ptrdiff_t)offsetof(ProgressionFixtureManager, manager_vtable),
    };
    *manager = (ProgressionFixtureManager){person_vtable, owner, manager_vtable + 4};
    return &manager->manager_vtable;
}

/* The ARM64 assembly shims are linked in the dylib only. */
void fm24_progression_arm_union_shim(void) { assert(false); }
void fm24_progression_arm_observe_union_shim(void) { assert(false); }
void fm24_progression_arm_focus_rep_shim(void) { assert(false); }
void fm24_progression_arm_gain_shim(void) { assert(false); }
void fm24_progression_arm_rehab_target_shim(void) { assert(false); }
void fm24_progression_arm_rehab_shim(void) { assert(false); }

#endif

static Fm24ProgressionTables tables;
static Fm24ProgressionAiCache cache;

static void close_to(double actual, double expected) {
    assert(fabs(actual - expected) < 1e-12);
}

static void test_overlap_precedence(void) {
    const uint64_t crossing = fm24_progression_attribute_bit(15);
    const uint64_t dribbling = fm24_progression_attribute_bit(16);
    const uint64_t finishing = fm24_progression_attribute_bit(17);
    const uint64_t heading = fm24_progression_attribute_bit(18);
    Fm24ProgressionPlan plan = {
        .focus_mask = crossing | dribbling,
        .ip_mask = dribbling | finishing,
        .oop_mask = dribbling | finishing | heading,
        .focus_id = 24,
    };
    fm24_progression_finish_plan(&plan, false);
    assert(plan.union_n == 4);
    close_to(plan.union_multiplier, 1.25);
    assert(fm24_progression_target(&plan, 15) == FM24_PROGRESSION_FOCUS);
    assert(fm24_progression_target(&plan, 16) == FM24_PROGRESSION_FOCUS);
    assert(fm24_progression_target(&plan, 17) == FM24_PROGRESSION_IP);
    assert(fm24_progression_target(&plan, 18) == FM24_PROGRESSION_OOP);
    assert(fm24_progression_target(&plan, 19) == FM24_PROGRESSION_NONE);
    assert(fm24_progression_target(&plan, 14) == FM24_PROGRESSION_NONE);
    assert(fm24_progression_target(&plan, 69) == FM24_PROGRESSION_NONE);
    assert(fm24_progression_attribute_bit(68) == UINT64_C(1) << 53);

    plan = (Fm24ProgressionPlan){.focus_id = -1};
    fm24_progression_finish_plan(&plan, false);
    assert(!plan.union_n && !plan.is_rehab);
    assert(plan.union_multiplier == 1.0 && plan.focus_scale == 1.0);

    const Fm24ProgressionAssignment gk = {UINT64_C(1), -31, 29, 0};
    plan = fm24_progression_assignment_plan(&tables, gk, true);
    assert(plan.oop_mask == UINT64_C(0x20000100160000));
    assert(plan.focus_mask == UINT64_C(0x00400000320000));
    assert(plan.focus_mask & plan.oop_mask);
    assert(plan.union_n == fm24_progression_count(plan.focus_mask) +
        fm24_progression_count(plan.ip_mask & ~plan.focus_mask) +
        fm24_progression_count(plan.oop_mask & ~(plan.ip_mask | plan.focus_mask)));
    close_to(plan.union_multiplier, 1.0 + 1.0 / plan.union_n);

    const Fm24ProgressionAssignment defender = {UINT64_C(1) << 1, -28, 19, 0};
    plan = fm24_progression_assignment_plan(&tables, defender, false);
    assert(plan.oop_role_id == UINT64_C(8));
    assert(plan.oop_mask == UINT64_C(0x00205000020220));
    assert(plan.focus_mask == UINT64_C(0x20000000140000));
    assert(!fm24_progression_assignment_plan(&tables, defender, true).oop_mask);
    assert(!fm24_progression_assignment_plan(&tables, gk, false).oop_mask);
}

static void test_focus_and_rehab(void) {
    static const struct {
        int focus;
        bool goalkeeper;
        unsigned n;
        double scale;
        int bonus;
    } focuses[] = {
        {8, false, 1, 1.7320508075688772, 10},
        {5, false, 2, 1.2247448713915890, 7},
        {19, false, 3, 1.0, 6},
        {29, true, 4, 0.8660254037844386, 5},
        {32, true, 6, 0.7071067811865476, 4},
        {16, false, 6, 0.7071067811865476, 4},
    };
    for (size_t i = 0; i < sizeof focuses / sizeof *focuses; ++i) {
        const Fm24ProgressionAssignment selected = {0, FM24_TRAINING_OOP_UNSET, focuses[i].focus, 0};
        const Fm24ProgressionPlan plan = fm24_progression_assignment_plan(&tables, selected, focuses[i].goalkeeper);
        assert(plan.union_n == focuses[i].n && !plan.is_rehab);
        close_to(plan.focus_scale, focuses[i].scale);
        double multiplier = 2.0;
        int bonus = 6;
        fm24_progression_scale(plan.focus_scale, &multiplier, &bonus);
        close_to(multiplier, 1.0 + focuses[i].scale);
        assert(bonus == focuses[i].bonus);
        float native_multiplier = 2.0f;
        bonus = 6;
        const float native_scale = sqrtf(3.0f / (float)focuses[i].n);
        assert((float)plan.focus_scale == native_scale);
        fm24_progression_scale_native((float)plan.focus_scale, &native_multiplier, &bonus);
        assert(native_multiplier == 1.0f + native_scale && bonus == focuses[i].bonus);
    }
    static const unsigned rehab_count[2][5] = {{2, 2, 2, 2, 8}, {2, 2, 3, 2, 9}};
    static const double rehab_scale[2][5] = {
        {2.0, 2.0, 2.0, 2.0, 1.0},
        {2.1213203435596424, 2.1213203435596424, 1.7320508075688772, 2.1213203435596424, 1.0},
    };
    for (unsigned gk = 0; gk < 2; ++gk) {
        for (int focus = 0; focus < 5; ++focus) {
            const Fm24ProgressionAssignment assignment = {0, FM24_TRAINING_OOP_UNSET, focus, 0};
            const Fm24ProgressionPlan plan = fm24_progression_assignment_plan(&tables, assignment, gk);
            assert(plan.is_rehab && plan.union_n == rehab_count[gk][focus]);
            close_to(plan.focus_scale, rehab_scale[gk][focus]);
            assert((float)plan.focus_scale == sqrtf((float)rehab_count[gk][4] / rehab_count[gk][focus]));
        }
    }
    assert(fm24_progression_focus_mask(2, true) ==
           (fm24_progression_focus_mask(2, false) | fm24_progression_attribute_bit(27)));
    assert(fm24_progression_focus_mask(11, true) ==
           (fm24_progression_focus_mask(11, false) | fm24_progression_attribute_bit(27)));
    assert(fm24_progression_target(&(Fm24ProgressionPlan){.focus_mask = fm24_progression_focus_mask(3, false)}, 65)
           == FM24_PROGRESSION_FOCUS);
    double multiplier = 3.0;
    int bonus = -3;
    fm24_progression_scale(0.5, &multiplier, &bonus);
    assert(multiplier == 2.0 && bonus == -2);
    multiplier = 2.0;
    bonus = 3;
    fm24_progression_scale(0.5, &multiplier, &bonus);
    assert(multiplier == 1.5 && bonus == 2);
    float native_multiplier = 2.0f;
    bonus = -3;
    fm24_progression_scale_native(0.5f, &native_multiplier, &bonus);
    assert(native_multiplier == 1.5f && bonus == -2);
    assert(fm24_progression_oop_scale(0) == 0.75);
    assert(fm24_progression_oop_scale(12) == 1.5);
    assert(fm24_progression_oop_scale(255) == 2.0);
}

static void test_catalog_targets(void) {
    for (unsigned i = 0; i < FM27_OOP_TRAINING_COUNT; ++i) {
        const Fm27OopTraining *training = &fm27_oop_training[i];
        Fm24ProgressionAssignment assignment = {0, training->training_index, -1, 0};
        const Fm24ProgressionPlan plan = fm24_progression_assignment_plan(&tables, assignment, i < 3);
        assert(plan.oop_role_id == training->role_id && plan.oop_mask == training->internal_targets);
        assert(plan.oop_training_index == training->training_index && plan.union_n);
    }
    for (int focus = 0; focus < FM27_TRAINING_FOCUS_COUNT; ++focus) {
        const Fm27TrainingFocus *row = &fm27_training_focuses[focus];
        for (unsigned gk = 0; gk < 2; ++gk) {
            const Fm24ProgressionAssignment assignment = {0, FM24_TRAINING_OOP_UNSET, focus, 0};
            const Fm24ProgressionPlan plan = fm24_progression_assignment_plan(&tables, assignment, gk);
            const unsigned flag = gk ? FM27_TRAINING_GK : FM27_TRAINING_OUTFIELD;
            if (row->eligibility & flag) {
                assert(plan.focus_id == focus);
                assert(plan.focus_mask == (gk ? row->gk_internal_targets : row->internal_targets));
                assert(plan.union_n > 0);
            } else {
                assert(plan.focus_id == -1 && !plan.focus_mask && !plan.union_n);
            }
        }
    }
    const Fm24ProgressionAssignment unset = {0, FM24_TRAINING_OOP_UNSET, -1, 0};
    Fm24ProgressionPlan plan = fm24_progression_assignment_plan(&tables, unset, true);
    assert(!plan.oop_role_id && !plan.oop_mask && !plan.union_n);

    const Fm24ProgressionPlan baseline = fm24_progression_fallback(&tables, 1, UINT64_C(1), 23, true);
    const Fm24TrainingSelection legacy = {.oop_training_index = FM24_TRAINING_OOP_UNSET};
    plan = fm24_progression_human(&tables, baseline, legacy, true);
    assert(plan.ip_role_id == baseline.ip_role_id && plan.ip_mask == baseline.ip_mask);
    assert(plan.focus_id == 30 && plan.focus_mask == baseline.focus_mask);
    assert(plan.oop_training_index == 50 && !plan.oop_mask);
    const Fm24TrainingSelection explicit = {
        .ip_role_id = UINT64_C(1) << 12, .oop_role_id = UINT64_C(1) << 2,
        .oop_training_index = -29, .fm27_focus_id = -1, .focus_explicit = true,
    };
    plan = fm24_progression_human(&tables, baseline, explicit, true);
    assert(plan.ip_role_id == explicit.ip_role_id && plan.oop_role_id == explicit.oop_role_id);
    assert(plan.oop_training_index == -29 && plan.focus_id == -1 && !plan.focus_mask);
}

static void test_fallback(void) {
    static const int focus_map[2][FM24_PROGRESSION_STOCK_FOCUS_COUNT] = {
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 19, 20, 22, 23, 21, 24, 25, 28, -1, -1, -1, -1, -1, -1},
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, -1, -1, -1, -1, -1, -1, -1, -1, 29, 29, 30, 31, 32, 32},
    };
    static const uint64_t duties[] = {0, 0x200000, 0x400000, 0x800000, 0x2000000, 0x4000000, UINT64_C(0x400000000)};
    for (unsigned pos = 0; pos < FM24_PROGRESSION_POSITION_BITS; ++pos) {
        const bool gk = pos == 0;
        const uint32_t position = 1U << pos;
        const uint32_t actual_position = pos == 1 ? 16 : position;
        const Fm27RolePosition *ip = fm27_role_position(FM27_IN_POSSESSION, actual_position);
        const Fm27RolePosition *oop = fm27_role_position(FM27_OUT_OF_POSSESSION, actual_position);
        assert(ip && oop);
        for (unsigned role = 0; role <= FM24_PROGRESSION_ROLE_BITS; ++role) {
            const uint64_t bit = role < FM24_PROGRESSION_ROLE_BITS ? UINT64_C(1) << role : 0;
            const Fm24ProgressionPlan default_plan = fm24_progression_fallback(&tables, position, bit, -1, gk);
            assert(default_plan.ip_mask && default_plan.oop_mask);
            bool ip_eligible = false, oop_eligible = false;
            for (unsigned row = 0; row < ip->two_centre_backs.count; ++row) {
                ip_eligible |= fm24_overview_role_at(ip, row)->role_id == default_plan.ip_role_id;
            }
            for (unsigned row = 0; row < oop->two_centre_backs.count; ++row) {
                oop_eligible |= fm24_overview_role_at(oop, row)->role_id == default_plan.oop_role_id;
            }
            assert(ip_eligible && oop_eligible);
            for (size_t duty = 0; duty < sizeof duties / sizeof *duties; ++duty) {
                for (int focus = -1; focus <= FM24_PROGRESSION_STOCK_FOCUS_COUNT; ++focus) {
                    const int expected = (unsigned)focus < FM24_PROGRESSION_STOCK_FOCUS_COUNT
                        ? focus_map[gk][focus] : -1;
                    const Fm24ProgressionPlan plan = fm24_progression_fallback(&tables, position, bit | duties[duty], focus, gk);
                    assert(plan.focus_id == expected);
                    assert(plan.focus_mask == fm24_progression_focus_mask(expected, gk));
                    assert(plan.ip_mask == default_plan.ip_mask && plan.oop_mask == default_plan.oop_mask);
                    assert(plan.ip_role_id == default_plan.ip_role_id && plan.oop_role_id == default_plan.oop_role_id);
                    assert(plan.union_n == fm24_progression_count(plan.ip_mask | plan.oop_mask | plan.focus_mask));
                }
            }
        }
    }
    const Fm24ProgressionPlan sweeper_keeper = fm24_progression_fallback(&tables, 1, UINT64_C(0x401000), 22, true);
    assert(sweeper_keeper.ip_role_id == 0x1000 && sweeper_keeper.oop_training_index == -30);
    assert(sweeper_keeper.focus_id == 29);
    const Fm24ProgressionPlan outfield = fm24_progression_fallback(&tables, 0, 0, -1, false);
    assert(outfield.ip_role_id && outfield.oop_role_id);
}

static void test_active_ai(void) {
    Fm24ProgressionAiInput input = {
        .stock_focus_id = -1, .day = 2000, .positions = {[FM_POSITION_GK] = 20}, .goalkeeper = true,
    };
    memset(input.attributes, 70, sizeof input.attributes);
    uint64_t weak = fm24_progression_focus_mask(29, true);
    while (weak) {
        input.attributes[__builtin_ctzll(weak)] = 15;
        weak &= weak - 1;
    }
    const Fm24ProgressionAssignment first = fm24_progression_select_ai(&tables, &input, NULL);
    const Fm24ProgressionPlan gk = fm24_progression_assignment_plan(&tables, first, true);
    assert(gk.ip_mask && gk.oop_mask && first.oop_training_index >= -31 && first.oop_training_index <= -29);
    assert(first.focus_id == 29 && first.assigned_day == 2000);
    memset(input.attributes, 80, sizeof input.attributes);
    weak = fm24_progression_focus_mask(30, true);
    while (weak) {
        input.attributes[__builtin_ctzll(weak)] = 12;
        weak &= weak - 1;
    }
    input.day = 2014;
    const Fm24ProgressionAssignment retained = fm24_progression_select_ai(&tables, &input, &first);
    assert(retained.focus_id == first.focus_id && retained.oop_training_index == first.oop_training_index);
    input.day = 2015;
    const Fm24ProgressionAssignment refreshed = fm24_progression_select_ai(&tables, &input, &first);
    assert(refreshed.focus_id == 30 && refreshed.assigned_day == 2015);

    input.rehab_mask = 1U << 2;
    const Fm24ProgressionAssignment rehab = fm24_progression_select_ai(&tables, &input, &refreshed);
    assert(rehab.focus_id == 2);
    input.rehab_mask = 0;
    const Fm24ProgressionAssignment recovered = fm24_progression_select_ai(&tables, &input, &rehab);
    assert(recovered.focus_id == 30);

    input = (Fm24ProgressionAiInput){
        .stock_focus_id = -1, .stock_role_mask = 0x400800, .positions = {[FM_POSITION_ST] = 20},
        .synced_oop_role_id = fm27_oop_training[31].role_id,
    };
    assert(fm24_progression_primary_position(&input) == 14);
    const Fm24ProgressionAssignment striker = fm24_progression_select_ai(&tables, &input, NULL);
    assert(striker.ip_role_id == 0x800 && striker.oop_training_index == 0);
    input.synced_oop_role_id = fm27_oop_training[0].role_id;
    assert(fm24_progression_select_ai(&tables, &input, NULL).oop_training_index >= -3);
}

static void test_cache(void) {
    const Fm24ProgressionAssignment assignment = {UINT64_C(1) << 53, -29, 31, UINT32_MAX};
    Fm24ProgressionAssignment found;
    assert(!fm24_progression_cache_get(&cache, 7, 83, &found));
    assert(!fm24_progression_cache_put(&cache, 7, 83, assignment));
    fm24_progression_cache_reset(&cache, 7);
    const uint64_t old = fm24_progression_cache_generation(&cache, 7);
    assert(old && fm24_progression_cache_put_generation(&cache, old, 83, assignment));
    assert(!fm24_progression_cache_get(&cache, 8, 83, &found));
    assert(!fm24_progression_cache_get(&cache, 7, 0, &found));
    assert(fm24_progression_cache_get(&cache, 7, 83, &found));
    assert(found.ip_role_id == assignment.ip_role_id && found.oop_training_index == assignment.oop_training_index &&
           found.focus_id == assignment.focus_id && found.assigned_day == assignment.assigned_day);
    const Fm24ProgressionAssignment changed = {0, 50, -1, 0};
    assert(fm24_progression_cache_put(&cache, 7, 83, changed));
    assert(fm24_progression_cache_get(&cache, 7, 83, &found));
    assert(!found.ip_role_id && found.oop_training_index == 50 && found.focus_id == -1 && !found.assigned_day);

    fm24_progression_cache_reset(&cache, 7);
    assert(!fm24_progression_cache_get(&cache, 7, 83, &found));
    assert(!fm24_progression_cache_put_generation(&cache, old, 83, assignment));
    assert(fm24_progression_cache_put(&cache, 7, 83, assignment));
    fm24_progression_cache_reset(&cache, 8);
    assert(!fm24_progression_cache_get(&cache, 7, 83, &found));
    assert(!fm24_progression_cache_get(&cache, 8, 83, &found));

    unsigned inserted = 0;
    for (uint32_t uid = 1; uid <= FM24_PROGRESSION_AI_CAPACITY * 2; ++uid) {
        Fm24ProgressionAssignment value = assignment;
        value.assigned_day = uid;
        inserted += fm24_progression_cache_put(&cache, 8, uid, value);
    }
    assert(inserted > FM24_PROGRESSION_AI_CAPACITY * 9 / 10 && inserted <= FM24_PROGRESSION_AI_CAPACITY);
    unsigned present = 0;
    for (uint32_t uid = 1; uid <= FM24_PROGRESSION_AI_CAPACITY * 2; ++uid) {
        if (fm24_progression_cache_get(&cache, 8, uid, &found)) {
            assert(found.assigned_day == uid);
            ++present;
        }
    }
    assert(present == inserted);
    fm24_progression_cache_reset(&cache, 8);
    for (uint32_t uid = 1; uid <= FM24_PROGRESSION_AI_CAPACITY * 2; ++uid) {
        assert(!fm24_progression_cache_get(&cache, 8, uid, &found));
    }
}

typedef struct {
    Fm24TrainingSnapshot *snapshot;
    Fm24TrainingSnapshotScope scope;
    Fm24TrainingPlayer player;
    _Atomic unsigned ready;
    _Atomic bool start;
} ProgressionSnapshotCheck;

static void *read_progression_snapshot(void *context) {
    ProgressionSnapshotCheck *check = context;
    atomic_fetch_add(&check->ready, 1);
    while (!atomic_load(&check->start)) {
    }
    for (unsigned i = 0; i < 40000; ++i) {
        const Fm24TrainingSelection row = fm24_training_snapshot_get_scoped(
            check->snapshot, check->player, check->scope);
        if (row.ip_role_id == 1) {
            assert(row.ip_position == 1 && row.oop_role_id == 1 && row.oop_training_index == -31);
            assert(row.focus_explicit && row.fm27_focus_id == -1);
        } else if (row.ip_role_id == 2) {
            assert(row.ip_position == 4 && row.oop_role_id == 8 && row.oop_training_index == -28);
            assert(row.focus_explicit && row.fm27_focus_id == 11);
        } else {
            assert(!row.ip_role_id && !row.ip_position && !row.oop_role_id);
            assert(row.oop_training_index == FM24_TRAINING_OOP_UNSET && !row.focus_explicit);
        }
    }
    return NULL;
}

static void test_human_snapshot(void) {
    enum { READER_COUNT = 4 };
    Fm24TrainingSnapshot snapshot = FM24_TRAINING_SNAPSHOT_INIT;
    const Fm24TrainingPlayer player = {7, 12, 200};
    const int game = 0, database = 0;
    const Fm24TrainingSnapshotScope scope = {&game, &database, 13};
    const Fm24TrainingSnapshotScope reload = {&game, &database, 14};
    Fm24TrainingRole first_rows[] = {
        {.player = player, .phase = FM27_IN_POSSESSION, .position = 1, .role_id = 1},
        {.player = player, .phase = FM27_OUT_OF_POSSESSION, .role_id = 1, .training_index = -31},
        {.player = player, .phase = FM24_TRAINING_FOCUS_SLOT, .training_index = -1},
    };
    Fm24TrainingRole second_rows[] = {
        {.player = player, .phase = FM27_IN_POSSESSION, .position = 4, .role_id = 2},
        {.player = player, .phase = FM27_OUT_OF_POSSESSION, .role_id = 8, .training_index = -28},
        {.player = player, .phase = FM24_TRAINING_FOCUS_SLOT, .training_index = 11},
    };
    const Fm24TrainingRoles first = {first_rows, 3, 3}, second = {second_rows, 3, 3};
    assert(atomic_is_lock_free(&snapshot.current) && atomic_is_lock_free(&snapshot.readers[0]));
    assert(fm24_training_snapshot_publish_scoped(&snapshot, &first, scope));
    assert(fm24_training_snapshot_get_scoped(&snapshot, player, scope).ip_role_id == 1);
    assert(!fm24_training_snapshot_get_scoped(&snapshot, player, reload).ip_role_id);

    ProgressionSnapshotCheck check = {&snapshot, scope, player, 0, false};
    pthread_t readers[READER_COUNT];
    for (unsigned i = 0; i < READER_COUNT; ++i) {
        assert(pthread_create(&readers[i], NULL, read_progression_snapshot, &check) == 0);
    }
    while (atomic_load(&check.ready) < READER_COUNT) {
    }
    atomic_store(&check.start, true);
    for (unsigned i = 0; i < 10000; ++i) {
        const Fm24TrainingRoles *version = i % 2 ? &first : &second;
        assert(fm24_training_snapshot_publish_scoped(&snapshot, version, i % 7 ? scope : reload));
    }
    for (unsigned i = 0; i < READER_COUNT; ++i) {
        assert(pthread_join(readers[i], NULL) == 0);
    }
    assert(fm24_training_snapshot_publish(&snapshot, NULL));
    assert(!snapshot.retired[0] && !snapshot.retired[1]);
    assert(pthread_mutex_destroy(&snapshot.lock) == 0);
}

#if defined(__APPLE__)
static void fixture_team(unsigned char *team, uint32_t id, bool human) {
    memcpy(team + 8, &id, sizeof id);
    team[0x2e] = human ? 1 : 0;
}

static void test_native_batch_trace(void) {
    enum { GAME_IMAGE_SIZE = 0x5302520, PERSON_COUNT = 5 };
    void *image = mmap(NULL, GAME_IMAGE_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    assert(image != MAP_FAILED);
    fm_image = (uintptr_t)image;
    const void *database = &fm_image;
    const uint32_t career = 7, generation = 13, date = (2023U << 16) | 224;
    memcpy(fixture_game + 0x90, &career, sizeof career);
    memcpy(fixture_game + 0xa0, &generation, sizeof generation);
    memcpy((unsigned char *)image + 0x5302518, &database, sizeof database);
    memcpy((unsigned char *)image + 0x528cc28, &date, sizeof date);

    unsigned char city_club[0x30] = {0}, rennes_club[0x30] = {0};
    _Alignas(void *) unsigned char city[0x88] = {0}, u21[0x88] = {0};
    _Alignas(void *) unsigned char loan[0x88] = {0}, rennes[0x88] = {0};
    fixture_team(city_club, 377, false);
    fixture_team(rennes_club, 504, false);
    fixture_team(city, 504, false);
    fixture_team(u21, 70654, false);
    fixture_team(loan, 554, false);
    fixture_team(rennes, 682, false);
    unsigned char city_owner[0x426] = {0}, u21_owner[0x426] = {0};
    city[0x28] = 1;
    fixture_bind_manager(&fixture_managers[0], city_owner);
    void *u21_manager = fixture_bind_manager(&fixture_managers[1], u21_owner);
    void *loan_manager = fixture_bind_manager(&fixture_managers[2], NULL);
    memcpy(u21 + 0x80, &u21_manager, sizeof u21_manager);
    memcpy(loan + 0x80, &loan_manager, sizeof loan_manager);
    ProgressionFixturePerson persons[PERSON_COUNT] = {
        {.uid = 101, .club = city_club, .team = city},
        {.uid = 102, .club = city_club, .team = u21},
        {.uid = 103, .club = city_club, .team = loan},
        {.uid = 49050736, .club = rennes_club, .team = rennes},
        {.uid = 105},
    };
    for (size_t i = 0; i < PERSON_COUNT; ++i) {
        fixture_bind_person(&persons[i]);
    }

    Fm24TrainingRole rows[] = {
        {.player = {career, 504, 101}, .phase = FM24_TRAINING_FOCUS_SLOT, .training_index = 24},
        {.player = {career, 504, 102}, .phase = FM24_TRAINING_FOCUS_SLOT, .training_index = 24},
        {.player = {career, 70654, 102}, .phase = FM24_TRAINING_FOCUS_SLOT, .training_index = 14},
    };
    const Fm24TrainingRoles roles = {rows, sizeof rows / sizeof *rows, sizeof rows / sizeof *rows};
    assert(fm24_training_snapshot_publish_scoped(&fixture_snapshot, &roles,
        (Fm24TrainingSnapshotScope){fixture_game, database, generation}));

    void *teams[] = {city, u21, rennes};
    void *roster[] = {persons[0].player, persons[1].player, persons[3].player};
    for (size_t i = 0; i < sizeof teams / sizeof *teams; ++i) {
        const Fm24ProgressionNativeRange range = {roster + i, roster + i + 1};
        memcpy((unsigned char *)teams[i] + 0x38, &range, sizeof range);
    }
    const Fm24ProgressionNativeRange team_range = {teams, teams + sizeof teams / sizeof *teams};
    unsigned char group[0x28] = {0}, empty_group[0x28] = {0};
    memcpy(group + 0x18, &team_range, sizeof team_range);
    progression_original_batch = (uintptr_t)fixture_batch;
    fm24_progression_tables_init(&progression_tables);

    const char *expected_players[] = {
        "\"person_uid\":101,\"team_id\":504,\"is_human\":true",
        "\"person_uid\":102,\"team_id\":70654,\"is_human\":true",
        "\"person_uid\":103,\"team_id\":554,\"is_human\":false",
        "\"person_uid\":49050736,\"team_id\":682,\"is_human\":false",
    };
    const struct { Fm24ProgressionMode mode; bool holiday; } cases[] = {
        {FM24_PROGRESSION_OFF, false}, {FM24_PROGRESSION_OFF, true},
        {FM24_PROGRESSION_HYBRID, false}, {FM24_PROGRESSION_HYBRID, true},
    };
    for (size_t c = 0; c < sizeof cases / sizeof *cases; ++c) {
        progression_mode = cases[c].mode;
        progression_save_loaded();
        const bool holiday = cases[c].holiday;
        city[0x2e] = u21[0x2e] = !holiday;
        city_owner[0x424] = u21_owner[0x425] = holiday;
        progression_trace = (Fm24ProgressionTrace){
            .file = tmpfile(), .locale = newlocale(LC_NUMERIC_MASK, "C", NULL),
            .teams = {554, 682}, .team_count = 2,
        };
        assert(progression_trace.file && progression_trace.locale);
        const bool hybrid = progression_mode == FM24_PROGRESSION_HYBRID;
        fixture_updates = fixture_assignments = fixture_prepares = fixture_selections = 0;
        progression_run_batch(NULL, PERSON_COUNT, persons, 0, 0);
        if (hybrid) {
            progression_assign(NULL, NULL);
            progression_assign(NULL, empty_group);
            progression_assign(NULL, group);
        }
        assert(fixture_updates == PERSON_COUNT && fixture_assignments == (hybrid ? 3U : 0U));
        assert(fixture_selections == (hybrid ? 2U : 0U));

        char line[1024];
        FILE *file = progression_trace.file;
        rewind(file);
        assert(fgets(line, sizeof line, file) && strstr(line, "\"event\":\"batch\"") &&
               strstr(line, hybrid ? "\"mode\":\"hybrid\"" : "\"mode\":\"off\"") &&
               strstr(line, "\"players_total\":5,\"human_count\":2"));
        for (size_t i = 0; i < sizeof expected_players / sizeof *expected_players; ++i) {
            assert(fgets(line, sizeof line, file) && strstr(line, expected_players[i]));
            assert(strstr(line, !hybrid ? "\"source\":\"baseline\"" : i < 2
                ? "\"source\":\"human_snapshot\"" : "\"source\":\"ai_o1_map\""));
            if (hybrid && i < 2) {
                assert(strstr(line, i == 0 ? "\"focus_id\":24," : "\"focus_id\":14,"));
            }
        }
        if (hybrid) {
            assert(fgets(line, sizeof line, file) && strstr(line, "\"event\":\"ai_assign\"") &&
                   strstr(line, "\"clubs_updated\":1,\"players_cached\":1"));
        }
        assert(!fgets(line, sizeof line, file) && feof(file));
        fclose(file);
        freelocale(progression_trace.locale);
        progression_trace = (Fm24ProgressionTrace){0};
    }

    progression_save_loaded();
    assert(fm24_training_snapshot_publish(&fixture_snapshot, NULL));
    assert(munmap(image, GAME_IMAGE_SIZE) == 0);
    (void)install_progression_hooks;
}
#endif

int main(void) {
    fm24_progression_tables_init(&tables);
    test_overlap_precedence();
    test_focus_and_rehab();
    test_catalog_targets();
    test_fallback();
    test_active_ai();
    test_cache();
    test_human_snapshot();
#if defined(__APPLE__)
    test_native_batch_trace();
#endif
    puts("fm24 progression tests passed");
    return 0;
}
