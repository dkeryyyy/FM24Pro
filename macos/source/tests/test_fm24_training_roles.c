#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "../host/fm24/fm24_training_roles.h"

#include <assert.h>
#include <sys/wait.h>

static Fm24TrainingRole at(Fm24TrainingPlayer player, Fm27RolePhase phase,
                           uint32_t position, unsigned index) {
    const Fm27RolePosition *slot;
    const Fm27RoleMenu *menu = fm24_training_menu(phase, position, &slot);
    assert(menu && index < menu->count);
    const Fm27Role *role = &fm27_roles[slot->candidates[menu->rows[index]].role_index];
    return (Fm24TrainingRole){player, phase, position, role->training_role_index,
                             role->role_id, role->role_mask};
}

static void test_catalog(void) {
    const unsigned counts[FM27_PHASE_COUNT][FM27_BASE_POSITION_COUNT] = {
        {3, 5, 4, 5, 4, 4, 3, 4, 5, 4, 5, 5, 5, 6},
        {3, 3, 3, 3, 3, 3, 4, 3, 3, 3, 4, 3, 4, 3},
    };
    for (Fm27RolePhase phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
        unsigned bases = 0;
        for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
            const Fm27RolePosition *position = &fm27_role_positions[phase][i];
            const Fm27RolePosition *slot;
            const Fm27RoleMenu *menu = fm24_training_menu(phase, position->position_mask, &slot);
            if (!menu) {
                assert(strcmp(position->key, fm27_base_positions[position->base_index]) != 0);
                continue;
            }
            assert(slot == position && menu->count == counts[phase][position->base_index]);
            ++bases;
            for (unsigned row = 0; row < menu->count; ++row) {
                Fm24TrainingRole choice = at((Fm24TrainingPlayer){14, 2, 3}, phase,
                                             position->position_mask, row);
                assert(fm24_training_valid(&choice));
                assert(fm24_training_role(&choice)->phase == phase);
                ++choice.training_index;
                assert(!fm24_training_valid(&choice));
            }
        }
        assert(bases == FM27_BASE_POSITION_COUNT);
    }
    bool seen[sizeof fm27_roles / sizeof *fm27_roles] = {0};
    size_t unique = 0;
    for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
        const Fm27RolePosition *slot = &fm27_role_positions[FM27_OUT_OF_POSSESSION][i];
        for (size_t j = 0; j < slot->candidate_count; ++j) {
            const uint8_t index = slot->candidates[j].role_index;
            const Fm27Role *role = &fm27_roles[index];
            const Fm24TrainingRole row = {{14, 2, 3}, FM27_OUT_OF_POSSESSION, slot->position_mask,
                                          role->training_role_index, role->role_id, role->role_mask};
            assert(fm24_training_role(&row) == role);
            if (!seen[index]) {
                seen[index] = true;
                ++unique;
            }
        }
    }
    assert(unique == 39);
}

static void test_out_of_possession_goalkeeper(void) {
    const Fm27RolePosition *position = fm27_role_position(FM27_OUT_OF_POSSESSION, 1);
    assert(position && position->base_index == 0 && strcmp(position->key, "GK") == 0);
    assert(position->candidate_count == 3 && position->two_centre_backs.count == 3);
    const Fm27RolePosition *slot;
    assert(fm24_training_menu(FM27_OUT_OF_POSSESSION, 1, &slot) == &position->two_centre_backs);
    assert(slot == position);
}

static void test_menu_roles(void) {
    Fm24TrainingMenuRole roles[sizeof fm27_roles / sizeof *fm27_roles];
    const Fm27RolePosition *striker = fm27_role_position(FM27_OUT_OF_POSSESSION, 0x004000);
    assert(striker && strcmp(striker->key, "ST") == 0);
    const size_t count = fm24_training_oop_menu_roles(striker->base_index, roles);
    assert(count == 8);
    unsigned central = 0, split = 0, wide = 0;
    for (size_t i = 0; i < count; ++i) {
        const Fm24TrainingMenuRole *entry = &roles[i];
        const Fm27Role *role = entry->role;
        const Fm24TrainingRole selection = {
            {14, 2, 3}, FM27_OUT_OF_POSSESSION, entry->position,
            role->training_role_index, role->role_id, role->role_mask,
        };
        assert(fm24_training_role(&selection) == role);
        central += entry->position == 0x004000;
        split += entry->position == 0x104000;
        wide += entry->position == 0x010000;
        for (size_t prior = 0; prior < i; ++prior) {
            assert(roles[prior].role != role);
        }
    }
    assert(central == 3 && split == 1 && wide == 4);

    const Fm24TrainingMenuRole unsorted[] = {
        {roles[0].role, roles[0].position, 71, {11, 12}},
        {roles[3].role, roles[3].position, 98, {14, 17}},
        {roles[4].role, roles[4].position, 71, {12, 14}},
        {roles[5].role, roles[5].position, 50, {2, 2}},
    };
    memcpy(roles, unsorted, sizeof unsorted);
    fm24_training_sort_menu_roles(roles, sizeof unsorted / sizeof *unsorted);
    const size_t expected[] = {1, 0, 2, 3};
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        const Fm24TrainingMenuRole *entry = &unsorted[expected[i]];
        assert(roles[i].role == entry->role && roles[i].position == entry->position);
        assert(roles[i].score == entry->score && roles[i].stars.lower == entry->stars.lower &&
               roles[i].stars.upper == entry->stars.upper);
    }
}

static void test_highlights(void) {
    const Fm27Role ip = {.hiPc_count = 2, .hiPa_count = 5, .hiPc = {2, 7},
                         .hiPa = {3, 5, 6, 26, 29}};
    const Fm24TrainingRole row = at((Fm24TrainingPlayer){7, 8, 21}, FM27_OUT_OF_POSSESSION, 1, 0);
    const Fm27Role *oop = fm24_training_role(&row);
    assert(oop && strcmp(oop->key, "OPGoalkeeper") == 0);
    const uint64_t oop_targets = UINT64_C(0x4424000080);
    const uint64_t focus = fm27_training_focuses[29].gk_display_targets;
    assert(focus == UINT64_C(0x10404000040));
    const Fm24TrainingHighlights merged = fm24_training_highlights(&ip, oop, focus);
    assert(merged.key == (oop_targets | focus | (1 << 2) | (1 << 7)));
    assert(merged.preferable == ((1 << 3) | (1 << 5)));
    const Fm24TrainingHighlights focus_only = fm24_training_highlights(NULL, NULL, focus);
    assert(focus_only.key == focus && !focus_only.preferable);
    const Fm24TrainingHighlights one_phase = fm24_training_highlights(NULL, oop, 0);
    assert(one_phase.key == oop_targets && !one_phase.preferable);
    Fm27Role mismatched = *oop;
    ++mismatched.training_role_index;
    assert(!fm24_training_highlights(NULL, &mismatched, 0).key);
    assert(fm24_training_similarity(merged, merged) > fm24_training_similarity(merged, one_phase));
    assert(fm24_training_similarity(merged, (Fm24TrainingHighlights){0}) == 0);
}

static bool refuse_action(void *context) {
    bool *called = context;
    *called = true;
    return false;
}

static void test_sidecar(void) {
    char temp[] = "./fm24-training-test-XXXXXX";
    assert(mkdtemp(temp));
    char save[PATH_MAX], path[PATH_MAX], lock[PATH_MAX];
    assert(snprintf(save, sizeof save, "%s/test.fm", temp) > 0);
    assert(fm24_training_path(save, path));
    assert(snprintf(lock, sizeof lock, "%s.lock", path) > 0);

    const Fm24TrainingPlayer player = {7, 0, 100}, other = {7, 0, 101};
    const Fm24TrainingPlayer other_team = {7, 1, 100}, other_career = {8, 0, 100};
    Fm24TrainingRole ip = at(player, FM27_IN_POSSESSION, 4, 0);
    Fm24TrainingRole oop = at(player, FM27_OUT_OF_POSSESSION, 16, 1);
    Fm24TrainingRole second = at(other, FM27_IN_POSSESSION, 1024, 2);
    Fm24TrainingRole third = at(other_team, FM27_IN_POSSESSION, 1, 0);

    const pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        _exit(fm24_training_update(path, player, &ip) &&
              fm24_training_update(path, other, &second) ? 0 : 1);
    }
    assert(fm24_training_update(path, player, &oop));
    assert(fm24_training_update(path, other_team, &third));
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);

    Fm24TrainingRoles book = {0};
    assert(fm24_training_read(path, &book) && book.count == 4);
    assert(!fm24_training_lookup(&book, other_career, FM27_IN_POSSESSION));
    assert(fm24_training_lookup(&book, player, FM27_OUT_OF_POSSESSION)->role_mask == oop.role_mask);
    assert(fm24_training_lookup(&book, other_team, FM27_IN_POSSESSION)->position == 1);
    assert(fm24_training_lookup(&book, other, FM27_IN_POSSESSION)->position == 1024);

    ip = at(player, FM27_IN_POSSESSION, 8, 1);
    assert(fm24_training_update(path, player, &ip));
    assert(fm24_training_read(path, &book) && book.count == 4);
    assert(fm24_training_lookup(&book, player, FM27_IN_POSSESSION)->position == 8);

    bool rejected = false;
    assert(!fm24_training_update_action(path, player, NULL, refuse_action, &rejected) && rejected);
    assert(fm24_training_read(path, &book) && book.count == 4);
    assert(fm24_training_lookup(&book, player, FM27_OUT_OF_POSSESSION)->position == 16);

    assert(fm24_training_update(path, player, NULL));
    assert(fm24_training_read(path, &book) && book.count == 2);
    assert(!fm24_training_lookup(&book, player, FM27_IN_POSSESSION));
    assert(!fm24_training_lookup(&book, player, FM27_OUT_OF_POSSESSION));

    FILE *file = fopen(path, "ab");
    assert(file && fputc(0, file) == 0 && fclose(file) == 0);
    assert(!fm24_training_read(path, &book) && book.count == 2);
    assert(!fm24_training_update(path, player, &oop));
    assert(!fm24_training_read(path, &book));
    assert(unlink(path) == 0 && unlink(lock) == 0 && rmdir(temp) == 0);
    assert(fm24_training_read(path, &book) && !book.count);
    free(book.rows);
}

static void test_sidecar_cache(void) {
    char temp[] = "./fm24-training-cache-XXXXXX";
    assert(mkdtemp(temp));
    char path[PATH_MAX], lock[PATH_MAX];
    assert(snprintf(path, sizeof path, "%s/training", temp) > 0);
    assert(snprintf(lock, sizeof lock, "%s.lock", path) > 0);
    const Fm24TrainingPlayer player = {7, 0, 100};
    Fm24TrainingRole choice = at(player, FM27_IN_POSSESSION, 4, 0);
    Fm24TrainingReadCache cache = {0};

    assert(fm24_training_refresh_cache(path, &cache));
    assert(cache.checked && cache.valid && !cache.exists && !cache.data.count);
    assert(fm24_training_update(path, player, &choice));
    assert(fm24_training_refresh_cache(path, &cache));
    assert(cache.valid && cache.exists && cache.data.count == 1);
    const Fm24TrainingRole *unchanged = cache.data.rows;
    assert(!fm24_training_refresh_cache(path, &cache));
    assert(cache.valid && cache.data.rows == unchanged);

    choice = at(player, FM27_IN_POSSESSION, 8, 1);
    assert(fm24_training_update(path, player, &choice));
    assert(fm24_training_refresh_cache(path, &cache));
    assert(cache.valid && cache.data.count == 1 && cache.data.rows[0].position == choice.position);
    FILE *file = fopen(path, "ab");
    assert(file && fputc(0, file) == 0 && fclose(file) == 0);
    assert(fm24_training_refresh_cache(path, &cache));
    assert(!cache.valid);
    assert(unlink(path) == 0 && unlink(lock) == 0 && rmdir(temp) == 0);
    assert(fm24_training_refresh_cache(path, &cache));
    assert(cache.valid && !cache.exists && !cache.data.rows);
    fm24_training_reset_cache(&cache);
    assert(!cache.checked);
}

typedef struct {
    Fm24TrainingSnapshot *snapshot;
    Fm24TrainingRole ip, oop;
} SnapshotCheck;

static void *read_snapshot(void *opaque) {
    const SnapshotCheck *check = opaque;
    for (unsigned i = 0; i < 5000; ++i) {
        const Fm24TrainingSelection row = fm24_training_snapshot_get(check->snapshot, check->ip.player);
        assert(row.oop_role_id == check->oop.role_id && row.oop_training_index == check->oop.training_index);
        if (row.ip_role_id) {
            assert(row.ip_role_id == check->ip.role_id && row.ip_position == check->ip.position);
            assert(row.focus_explicit && row.fm27_focus_id == -1);
        } else {
            assert(!row.ip_position && row.focus_explicit && row.fm27_focus_id == 32);
        }
    }
    return NULL;
}

static void test_focus_save_as_and_snapshot(void) {
    char temp[] = "./fm24-training-save-as-XXXXXX";
    assert(mkdtemp(temp));
    char source[PATH_MAX], destination[PATH_MAX], source_lock[PATH_MAX], destination_lock[PATH_MAX];
    assert(snprintf(source, sizeof source, "%s/old.fm.fmpro-training", temp) > 0);
    assert(snprintf(destination, sizeof destination, "%s/new.fm.fmpro-training", temp) > 0);
    assert(snprintf(source_lock, sizeof source_lock, "%s.lock", source) > 0);
    assert(snprintf(destination_lock, sizeof destination_lock, "%s.lock", destination) > 0);
    const Fm24TrainingPlayer player = {7, 8, 21}, retired = {7, 8, 22}, unrelated = {6, 8, 21};
    Fm24TrainingSnapshot snapshot = FM24_TRAINING_SNAPSHOT_INIT;
    const SnapshotCheck check = {&snapshot, at(player, FM27_IN_POSSESSION, 4, 1),
                                 at(player, FM27_OUT_OF_POSSESSION, 16, 2)};
    FILE *legacy = fopen(source, "wb");
    assert(legacy);
    assert(fwrite(fm24_training_legacy_magic, sizeof fm24_training_legacy_magic, 1, legacy) == 1);
    assert(fwrite(&check.ip, sizeof check.ip, 1, legacy) == 1);
    assert(fwrite(&check.oop, sizeof check.oop, 1, legacy) == 1);
    assert(fclose(legacy) == 0);

    Fm24TrainingRoles prior = {0}, next = {0}, saved = {0};
    assert(fm24_training_read(source, &prior) && prior.count == 2);
    int focus;
    assert(!fm24_training_focus(&prior, player, &focus));
    assert(!fm24_training_focus_action(source, player, 33, NULL, NULL));
    bool refused = false;
    assert(!fm24_training_focus_action(source, player, 23, refuse_action, &refused) && refused);
    assert(fm24_training_read(source, &prior) && prior.count == 2);
    assert(fm24_training_focus_action(source, player, -1, NULL, NULL));
    assert(fm24_training_read(source, &prior) && prior.count == 3);
    assert(fm24_training_focus(&prior, player, &focus) && focus == -1);
    assert(fm24_training_phase_action(source, player, FM27_IN_POSSESSION, NULL, NULL, NULL));
    assert(fm24_training_focus_action(source, player, 32, NULL, NULL));
    assert(fm24_training_read(source, &next) && next.count == 2);

    assert(fm24_training_focus_action(destination, retired, 4, NULL, NULL));
    assert(fm24_training_focus_action(destination, unrelated, 2, NULL, NULL));
    assert(fm24_training_save_as(source, destination, player.career));
    assert(fm24_training_read(destination, &saved) && saved.count == 3);
    assert(!fm24_training_lookup(&saved, player, FM27_IN_POSSESSION));
    assert(fm24_training_lookup(&saved, player, FM27_OUT_OF_POSSESSION)->role_id == check.oop.role_id);
    assert(fm24_training_focus(&saved, player, &focus) && focus == 32);
    assert(!fm24_training_focus(&saved, retired, &focus));
    assert(fm24_training_focus(&saved, unrelated, &focus) && focus == 2);
    assert(fm24_training_phase_action(destination, player, FM27_OUT_OF_POSSESSION, NULL, NULL, NULL));
    assert(fm24_training_read(destination, &saved) && saved.count == 2);
    assert(fm24_training_read(source, &saved) && saved.count == 2);
    assert(fm24_training_lookup(&saved, player, FM27_OUT_OF_POSSESSION));

    assert(fm24_training_snapshot_publish(&snapshot, &prior));
    pthread_t worker;
    assert(pthread_create(&worker, NULL, read_snapshot, (void *)&check) == 0);
    for (unsigned i = 0; i < 2000; ++i) {
        assert(fm24_training_snapshot_publish(&snapshot, i % 2 ? &prior : &next));
    }
    assert(pthread_join(worker, NULL) == 0);
    free(prior.rows);
    free(next.rows);
    free(saved.rows);
    assert(fm24_training_snapshot_get(&snapshot, player).ip_role_id == check.ip.role_id);
    assert(fm24_training_snapshot_publish(&snapshot, NULL));
    const Fm24TrainingSelection empty = fm24_training_snapshot_get(&snapshot, player);
    assert(!empty.ip_role_id && !empty.ip_position && !empty.oop_role_id &&
           empty.oop_training_index == 50 && empty.fm27_focus_id == -1 && !empty.focus_explicit);
    assert(pthread_mutex_destroy(&snapshot.lock) == 0);
    assert(unlink(source) == 0 && unlink(destination) == 0 && unlink(source_lock) == 0 &&
           unlink(destination_lock) == 0 && rmdir(temp) == 0);
}

int main(void) {
    test_catalog();
    test_out_of_possession_goalkeeper();
    test_menu_roles();
    test_highlights();
    test_sidecar();
    test_sidecar_cache();
    test_focus_save_as_and_snapshot();
    puts("FM24 training roles passed");
    return 0;
}
