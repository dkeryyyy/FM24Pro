#include "../host/fm24/fm24_phase_lineup.h"

#include <assert.h>

static void test_starts_empty_and_copies_only_current_starters(void) {
    Fm24PhaseLineup lineup;
    fm24_phase_lineup_init(&lineup);
    const int32_t starters[] = {0, 17, FM24_PHASE_LINEUP_EMPTY, 93};

    assert(!fm24_phase_lineup_copy(&lineup, 17, 1, 0));
    assert(!fm24_phase_lineup_sync(&lineup, starters, sizeof(starters) / sizeof(starters[0])));
    for (int slot = 1; slot <= FM24_PHASE_LINEUP_SLOTS; ++slot) {
        assert(fm24_phase_lineup_player(&lineup, slot) == FM24_PHASE_LINEUP_EMPTY);
    }

    assert(fm24_phase_lineup_copy(&lineup, 0, 11, 0));
    assert(fm24_phase_lineup_player(&lineup, 11) == 0);
    assert(!fm24_phase_lineup_copy(&lineup, 81, 11, 0));
    assert(!fm24_phase_lineup_copy(&lineup, FM24_PHASE_LINEUP_EMPTY, 11, 0));
    assert(fm24_phase_lineup_player(&lineup, 11) == 0);
}

static void test_new_copy_replaces_and_existing_copy_swaps(void) {
    Fm24PhaseLineup lineup;
    fm24_phase_lineup_init(&lineup);
    const int32_t starters[] = {5, 17, 93};
    fm24_phase_lineup_sync(&lineup, starters, 3);

    assert(fm24_phase_lineup_copy(&lineup, 5, 1, 0));
    assert(fm24_phase_lineup_copy(&lineup, 17, 1, 0));
    assert(fm24_phase_lineup_player(&lineup, 1) == 17);
    assert(fm24_phase_lineup_copy(&lineup, 93, 2, 0));
    assert(fm24_phase_lineup_copy(&lineup, 17, 2, 0));
    assert(fm24_phase_lineup_player(&lineup, 1) == 93);
    assert(fm24_phase_lineup_player(&lineup, 2) == 17);
    assert(fm24_phase_lineup_copy(&lineup, 17, 2, 0));
    assert(fm24_phase_lineup_copy(&lineup, 17, 11, 0));
    assert(fm24_phase_lineup_player(&lineup, 2) == FM24_PHASE_LINEUP_EMPTY);
    assert(fm24_phase_lineup_player(&lineup, 11) == 17);
}

static void test_right_move_swaps_and_rejects_invalid_or_stale_drags(void) {
    Fm24PhaseLineup lineup;
    fm24_phase_lineup_init(&lineup);
    const int32_t starters[] = {5, 17};
    fm24_phase_lineup_sync(&lineup, starters, 2);
    assert(fm24_phase_lineup_copy(&lineup, 5, 1, 0));
    assert(fm24_phase_lineup_copy(&lineup, 17, 3, 0));

    assert(!fm24_phase_lineup_copy(&lineup, 5, 0, 0));
    assert(!fm24_phase_lineup_copy(&lineup, 5, FM24_PHASE_LINEUP_SLOTS + 1, 0));
    assert(!fm24_phase_lineup_move(&lineup, 0, 5, 3));
    assert(!fm24_phase_lineup_move(&lineup, 1, 5, FM24_PHASE_LINEUP_SLOTS + 1));
    assert(!fm24_phase_lineup_move(&lineup, 1, 17, 3));
    assert(!fm24_phase_lineup_move(&lineup, 2, FM24_PHASE_LINEUP_EMPTY, 1));
    assert(fm24_phase_lineup_player(&lineup, 1) == 5);
    assert(fm24_phase_lineup_player(&lineup, 3) == 17);
    assert(fm24_phase_lineup_move(&lineup, 1, 5, 3));
    assert(fm24_phase_lineup_player(&lineup, 1) == 17);
    assert(fm24_phase_lineup_player(&lineup, 3) == 5);
    assert(fm24_phase_lineup_move(&lineup, 3, 5, 11));
    assert(fm24_phase_lineup_player(&lineup, 3) == FM24_PHASE_LINEUP_EMPTY);
    assert(fm24_phase_lineup_player(&lineup, 11) == 5);
}

static void test_sync_clears_departed_starters_without_adding_returns(void) {
    Fm24PhaseLineup lineup;
    fm24_phase_lineup_init(&lineup);
    const int32_t original[] = {5, 17, 93};
    fm24_phase_lineup_sync(&lineup, original, 3);
    assert(fm24_phase_lineup_copy(&lineup, 5, 1, 0));
    assert(fm24_phase_lineup_copy(&lineup, 93, 5, 0));

    const int32_t reordered[] = {93, 5, 17};
    assert(!fm24_phase_lineup_sync(&lineup, reordered, 3));
    assert(fm24_phase_lineup_player(&lineup, 1) == 5);
    assert(fm24_phase_lineup_player(&lineup, 5) == 93);

    const int32_t after_substitution[] = {17, 93, 102};
    assert(fm24_phase_lineup_sync(&lineup, after_substitution, 3));
    assert(fm24_phase_lineup_player(&lineup, 1) == FM24_PHASE_LINEUP_EMPTY);
    assert(fm24_phase_lineup_player(&lineup, 5) == 93);
    assert(!fm24_phase_lineup_is_starter(&lineup, 5));
    assert(fm24_phase_lineup_is_starter(&lineup, 102));

    assert(!fm24_phase_lineup_sync(&lineup, original, 3));
    assert(fm24_phase_lineup_player(&lineup, 1) == FM24_PHASE_LINEUP_EMPTY);
    assert(fm24_phase_lineup_player(&lineup, 5) == 93);
    assert(fm24_phase_lineup_copy(&lineup, 5, 1, 0));
    assert(fm24_phase_lineup_player(&lineup, 1) == 5);
    assert(fm24_phase_lineup_sync(&lineup, NULL, 0));
    assert(fm24_phase_lineup_player(&lineup, 1) == FM24_PHASE_LINEUP_EMPTY);
    assert(fm24_phase_lineup_player(&lineup, 5) == FM24_PHASE_LINEUP_EMPTY);
}

static void test_invalid_native_person_indices_and_snapshot_are_rejected(void) {
    Fm24PhaseLineup lineup;
    fm24_phase_lineup_init(&lineup);
    const int32_t highest = FM24_COMPARE_INVALID_PERSON_INDEX - 1;
    const int32_t starters[] = {highest, FM24_COMPARE_INVALID_PERSON_INDEX, INT32_MAX, -2};
    fm24_phase_lineup_sync(&lineup, starters, 4);

    assert(!fm24_phase_lineup_copy(&lineup, -2, 1, 0));
    assert(!fm24_phase_lineup_copy(&lineup, FM24_COMPARE_INVALID_PERSON_INDEX, 1, 0));
    assert(!fm24_phase_lineup_copy(&lineup, INT32_MAX, 1, 0));
    assert(fm24_phase_lineup_copy(&lineup, highest, 1, 0));

    assert(!fm24_phase_lineup_sync(&lineup, starters, FM24_PHASE_STARTERS + 1));
    assert(!fm24_phase_lineup_sync(&lineup, NULL, 1));
    assert(fm24_phase_lineup_is_starter(&lineup, highest));
    assert(fm24_phase_lineup_player(&lineup, 1) == highest);
}

static void test_custom_positions_replace_shape_slots_and_survive_roster_changes(void) {
    Fm24PhaseLineup lineup;
    const int32_t starters[] = {5, 17, 93};
    fm24_phase_lineup_init(&lineup);
    fm24_phase_lineup_sync(&lineup, starters, 3);
    assert(!fm24_phase_lineup_has_position(&lineup, 12));
    assert(fm24_phase_lineup_copy(&lineup, 5, 1, 0));
    assert(fm24_phase_lineup_move(&lineup, 1, 5, 12));
    assert(!fm24_phase_lineup_has_position(&lineup, 1));
    assert(fm24_phase_lineup_has_position(&lineup, 12));
    assert(!fm24_phase_lineup_copy(&lineup, 17, 24, 12));
    assert(fm24_phase_lineup_copy(&lineup, 17, 24, 2));
    assert(!fm24_phase_lineup_has_position(&lineup, 2));
    assert(fm24_phase_lineup_move(&lineup, 12, 5, 24));
    assert(fm24_phase_lineup_player(&lineup, 12) == 17);
    assert(fm24_phase_lineup_player(&lineup, 24) == 5);

    const int32_t after_substitution[] = {17, 93};
    assert(fm24_phase_lineup_sync(&lineup, after_substitution, 2));
    assert(fm24_phase_lineup_player(&lineup, 24) == FM24_PHASE_LINEUP_EMPTY);
    assert(fm24_phase_lineup_has_position(&lineup, 24));
    assert(fm24_phase_lineup_copy(&lineup, 93, 24, 0));
    size_t configured = 0;
    for (int slot = 1; slot <= FM24_PHASE_LINEUP_SLOTS; ++slot) {
        configured += fm24_phase_lineup_has_position(&lineup, slot);
    }
    assert(configured == FM24_PHASE_STARTERS);
}

int main(void) {
    uint32_t a[11]={1,2,3,4,5,6,7,8,9,10,11};
    uint32_t b[11]={1,11,3,4,5,6,7,8,9,10,2};
    assert(fm24_phase_same_xi(a,b));
    b[7]=0;
    assert(!fm24_phase_same_xi(a,b));
    b[7]=1;
    assert(!fm24_phase_same_xi(b,a));
    test_starts_empty_and_copies_only_current_starters();
    test_new_copy_replaces_and_existing_copy_swaps();
    test_right_move_swaps_and_rejects_invalid_or_stale_drags();
    test_sync_clears_departed_starters_without_adding_returns();
    test_invalid_native_person_indices_and_snapshot_are_rejected();
    test_custom_positions_replace_shape_slots_and_survive_roster_changes();
    return 0;
}
