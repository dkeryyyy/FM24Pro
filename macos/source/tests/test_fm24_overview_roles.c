#include "../host/fm24/fm24_overview_roles.h"

#include <assert.h>

static void check_highlights(const Fm27Role *role) {
    assert(role->name.chinese[0] && role->description.chinese[0]);
    assert(role->role_id && (role->role_id & (role->role_id - 1)) == 0);
    assert(role->role_mask == (role->role_id | role->internal_duty_mask));
    assert(role->hiPc_count && role->hiPa_count);
    assert(role->hiPc_count <= sizeof role->hiPc && role->hiPa_count <= sizeof role->hiPa);
    assert(role->inverse_count <= sizeof role->inverse);
    bool used[FM24_OVERVIEW_ATTRIBUTE_COUNT] = {false};
    const uint8_t *const indices[] = {role->hiPc, role->hiPa, role->inverse};
    const size_t counts[] = {role->hiPc_count, role->hiPa_count, role->inverse_count};
    for (size_t group = 0; group < sizeof counts / sizeof *counts; ++group) {
        for (size_t index = 0; index < counts[group]; ++index) {
            const uint8_t row = indices[group][index];
            assert(row < FM24_OVERVIEW_ATTRIBUTE_COUNT && !used[row]);
            used[row] = true;
        }
    }
}

static void check_every_position(void) {
    static const uint32_t masks[] = {
        1, 8, 16, 4, 64, 32, 128, 512, 1024, 256, 4096, 8192, 2048, 16384,
    };
    static const uint8_t expected[FM27_PHASE_COUNT][FM27_BASE_POSITION_COUNT] = {
        {3, 5, 4, 5, 4, 4, 3, 4, 5, 4, 5, 5, 5, 6},
        {3, 3, 3, 3, 3, 3, 4, 3, 3, 3, 4, 3, 4, 3},
    };
    unsigned role_counts[FM27_PHASE_COUNT] = {0};
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
        check_highlights(&fm27_roles[i]);
        ++role_counts[fm27_roles[i].phase];
    }
    assert(role_counts[FM27_IN_POSSESSION] == 40 && role_counts[FM27_OUT_OF_POSSESSION] == 39);
    for (Fm27RolePhase phase = FM27_IN_POSSESSION; phase < FM27_PHASE_COUNT; ++phase) {
        for (size_t i = 0; i < FM27_BASE_POSITION_COUNT; ++i) {
            const Fm27RolePosition *position = fm24_overview_role_position(phase, masks[i]);
            assert(position && position->base_index == i);
            assert(strcmp(position->key, fm27_base_positions[i]) == 0);
            assert(position->two_centre_backs.count == expected[phase][i]);
            for (size_t row = 0; row < expected[phase][i]; ++row) {
                const Fm27Role *role = fm24_overview_role_at(position, row);
                assert(role && role->phase == phase);
            }
            assert(fm24_overview_role_at(position, expected[phase][i]) == NULL);
        }
        for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
            const Fm27RolePosition *exact = &fm27_role_positions[phase][i];
            const Fm27RolePosition *base = fm24_overview_role_position(phase, exact->position_mask);
            assert(fm27_role_position(phase, exact->position_mask) == exact);
            assert(base && base->base_index == exact->base_index);
            assert(strcmp(base->key, fm27_base_positions[exact->base_index]) == 0);
        }
    }
    assert(fm24_overview_role_position(FM27_PHASE_COUNT, 1) == NULL);
    assert(fm24_overview_role_position(FM27_IN_POSSESSION, 0) == NULL);
    assert(fm24_overview_role_position(FM27_IN_POSSESSION, UINT32_MAX) == NULL);
    assert(fm24_overview_role_at(NULL, 0) == NULL);
}

static void check_examples(void) {
    static const struct {
        uint32_t position;
        const char *keys[FM27_PHASE_COUNT];
        const char *chinese[FM27_PHASE_COUNT];
        uint8_t first_key_row[FM27_PHASE_COUNT];
        uint8_t first_preferable_row[FM27_PHASE_COUNT];
    } samples[] = {
        {1, {"Goalkeeper", "OPGoalkeeper"}, {"门将", "门将"}, {4, 4}, {5, 26}},
        {16, {"CentreBack", "OPCentreBack"}, {"中后卫", "中后卫"}, {14, 14}, {29, 29}},
        {8, {"FullBack", "OPFullBack"}, {"边后卫", "边后卫"}, {17, 17}, {11, 29}},
        {1024, {"CentralMidfielder", "OPCentralMidfielder"}, {"中前卫", "中前卫"}, {18, 21}, {33, 17}},
        {16384, {"DeepLyingForward", "OPCentreForward"}, {"拖后前锋", "中锋"}, {13, 26}, {12, 17}},
    };
    for (size_t i = 0; i < sizeof samples / sizeof *samples; ++i) {
        for (Fm27RolePhase phase = FM27_IN_POSSESSION; phase < FM27_PHASE_COUNT; ++phase) {
            const Fm27RolePosition *position = fm24_overview_role_position(phase, samples[i].position);
            const Fm27Role *role = fm24_overview_role_at(position, 0);
            assert(strcmp(role->key, samples[i].keys[phase]) == 0);
            assert(strcmp(role->name.chinese, samples[i].chinese[phase]) == 0);
            assert(role->hiPc[0] == samples[i].first_key_row[phase]);
            assert(role->hiPa[0] == samples[i].first_preferable_row[phase]);
        }
    }
    const Fm27RolePosition *wide = fm27_role_position(FM27_IN_POSSESSION, 0x100010);
    assert(wide && wide->three_centre_backs.count > wide->two_centre_backs.count);
    const Fm27RolePosition *base = fm24_overview_role_position(FM27_IN_POSSESSION, 0x100010);
    assert(base && base->position_mask == 0x10);

    const Fm27RolePosition *aml = fm24_overview_role_position(FM27_IN_POSSESSION, 0x1000);
    const Fm27Role *wide_forward = fm24_overview_role_at(aml, 3);
    assert(wide_forward && strcmp(wide_forward->name.chinese, "边前锋") == 0);
    assert(strchr(wide_forward->description.chinese, '\n'));
    assert(fm24_overview_role_at(aml, 4));
    assert(!fm24_overview_role_at(aml, 5));
}

static void check_selection_lifecycle(void) {
    Fm24OverviewRoles state = {0};
    fm24_overview_roles_bind(&state, 1, 16);
    assert(state.phase == FM27_IN_POSSESSION && state.highlight && !state.selected);
    const Fm27Role *role = fm24_overview_role_at(fm24_overview_role_position(state.phase, state.position), 0);
    fm24_overview_roles_choose(&state, role);
    assert(state.selection_explicit);
    fm24_overview_roles_bind(&state, 1, 16);
    assert(state.selected == role);
    fm24_overview_roles_choose(&state, role);
    assert(!state.selected);
    fm24_overview_roles_choose(&state, role);
    state.highlight = false;
    fm24_overview_roles_bind(&state, 1, 16);
    assert(state.selected == role && !state.highlight);
    fm24_overview_roles_phase(&state, FM27_OUT_OF_POSSESSION);
    assert(!state.selected && !state.selection_explicit && state.phase == FM27_OUT_OF_POSSESSION);
    role = fm24_overview_role_at(fm24_overview_role_position(state.phase, state.position), 0);
    fm24_overview_roles_choose(&state, role);
    assert(state.highlight && state.selected == role);
    fm24_overview_roles_bind(&state, 1, 8);
    assert(!state.selected && state.phase == FM27_OUT_OF_POSSESSION);
    role = fm24_overview_role_at(fm24_overview_role_position(state.phase, state.position), 0);
    fm24_overview_roles_choose(&state, role);
    fm24_overview_roles_bind(&state, 2, 1);
    assert(!state.selected && !state.selection_explicit && state.phase == FM27_IN_POSSESSION);
    fm24_overview_roles_bind(&state, 1, 8);
    assert(!state.selected && state.position == 8);
}

static void check_suitability_stars(void) {
    Fm27Role role = {.hiPc_count = 1, .hiPa_count = 1, .hiPc = {0}, .hiPa = {1}};
    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT] = {100, 100, 100};
    static const unsigned expected[] = {
        40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 128, 160, 166, 170,
        190, 192, 194, 196, 198, 200,
    };
    for (unsigned familiarity = 0; familiarity < sizeof expected / sizeof *expected; ++familiarity) {
        assert(fm27_role_suitability(&role, attributes, 1, NULL, familiarity) == expected[familiarity]);
    }
    assert(fm27_role_suitability(&role, attributes, 1, NULL, 21) == 0);
    attributes[1] = 40;
    assert(fm27_role_suitability(&role, attributes, 1, NULL, 20) == 176);
    role.inverse_count = 1;
    role.inverse[0] = 2;
    assert(fm27_role_suitability(&role, attributes, 1, NULL, 20) == 153);
    attributes[2] = 0;
    assert(fm27_role_suitability(&role, attributes, 1, NULL, 20) == 179);
    role.inverse_count = 0;
    attributes[1] = 0;
    assert(fm27_role_suitability(&role, attributes, 1, NULL, 20) == 200);
    attributes[0] = 0;
    assert(fm27_role_suitability(&role, attributes, 1, NULL, 20) == 0);

    assert(fm27_role_ability(&role, 150, 20, 160, 175) == 164);
    assert(fm27_role_ability(&role, 190, 20, 160, 175) == 175);
    assert(fm27_role_ability(&role, 80, 12, 160, 175) == 101);
    assert(fm27_role_ability(&role, 80, 12, 0, 175) == 80);
    role.role_mask = UINT64_C(1) << 20;
    assert(fm27_role_ability(&role, 80, 12, 160, 175) == 50);
    role.phase = FM27_OUT_OF_POSSESSION;
    assert(fm27_role_ability(&role, 80, 12, 160, 175) == 101);

    assert(fm27_role_familiarity_multiplier(11, true) == 121);
    assert(fm27_role_familiarity_multiplier(12, true) == 220);
    assert(fm27_role_familiarity_multiplier(12, false) == 154);
    assert(fm27_role_familiarity_multiplier(18, false) == 215);
    assert(fm27_role_half_stars(0, 28000) == 1);
    assert(fm27_role_half_stars(11199, 28000) == 1);
    assert(fm27_role_half_stars(11200, 28000) == 2);
    assert(fm27_role_half_stars(35000, 32999) == 7);
    assert(fm27_role_half_stars(35000, 33000) == 8);
    assert(fm27_role_half_stars(44000, 33000) == 10);

    Fm27StarContext club = {.baseline = 35000};
    Fm27StarRange range = fm27_role_star_range(32780, 19507, &club);
    assert(range.lower == 15 && range.upper == 15);
    club.uncertain = true;
    club.judging_ability = 15;
    range = fm27_role_star_range(32780, 19507, &club);
    assert(range.lower == 12 && range.upper == 15);
    range = fm27_role_star_range(0, 19507, &club);
    assert(range.lower == 11 && range.upper == 14);
    range = fm27_role_star_range(44000, 19506, &club);
    assert(range.lower == 17 && range.upper == 20);
    club.judging_ability = 16;
    range = fm27_role_star_range(32780, 19508, &club);
    assert(range.lower == 14 && range.upper == 16);
    club.youth_eligible = true;
    club.youth_baseline = 15000;
    range = fm27_role_star_range(13500, 19507, &club);
    assert(range.lower == 9 && range.upper == 9);

    const int8_t positions[FM_POSITION_COUNT] = {
        [FM_POSITION_DL] = 20, [FM_POSITION_DM] = 20, [FM_POSITION_AMR] = 18,
        [FM_POSITION_MC] = 12, [FM_POSITION_WBL] = 11,
    };
    assert(fm27_primary_position(positions) == 8);
    assert(fm27_star_position_familiarity(positions, FM_POSITION_WBL) == 20);
    assert(fm27_star_position_familiarity(positions, FM_POSITION_MC) == 19);
    assert(fm27_star_position_familiarity(positions, FM_POSITION_MR) == 0);
    assert(fm27_star_position_familiarity(positions, FM_POSITION_ML) == 0);

    assert(fm27_oop_star_score(150, 33000, 33000, 16, 16, 20, 20) == 33000);
    assert(fm27_oop_star_score(100, 33000, 33000, 16, 16, 20, 20) == 25960);
    assert(fm27_oop_star_score(100, 33000, 33000, 16, 16, 15, 15) == 18700);
    assert(fm27_oop_star_score(100, 33000, 33000, 16, 16384, 15, 15) == 24090);
}

static void check_display_order(void) {
    Fm24OverviewRoleDisplay display = {0};
    const Fm27RolePosition *striker = fm24_overview_role_position(FM27_IN_POSSESSION, 16384);
    const unsigned scores[FM27_ROLE_MENU_MAX] = {20000, 24000, 24000, 18000, 22000, 18000};
    const size_t expected[] = {1, 2, 4, 0, 3, 5};
    fm24_overview_sort_roles(&display, striker, scores);
    assert(display.count == sizeof expected / sizeof *expected);
    for (size_t row = 0; row < display.count; ++row) {
        const Fm27Role *role = fm24_overview_display_role(&display, row);
        assert(role == fm24_overview_role_at(striker, expected[row]));
        assert(fm24_overview_display_index(&display, role) == (int32_t)row);
        assert(display.rows[row].score == scores[expected[row]]);
    }
    assert(!fm24_overview_display_role(&display, display.count));
    assert(!fm24_overview_display_role(&display, (size_t)-1));
    assert(fm24_overview_display_index(&display, NULL) == -1);

    const Fm27Role *selected = fm24_overview_display_role(&display, 0);
    const unsigned tied[FM27_ROLE_MENU_MAX] = {0};
    fm24_overview_sort_roles(&display, striker, tied);
    assert(fm24_overview_display_index(&display, selected) == 1);
    for (size_t row = 0; row < display.count; ++row) {
        assert(fm24_overview_display_role(&display, row) == fm24_overview_role_at(striker, row));
    }

    const Fm27RolePosition *out_of_possession = fm24_overview_role_position(FM27_OUT_OF_POSSESSION, 16384);
    fm24_overview_sort_roles(&display, out_of_possession, tied);
    assert(display.count == out_of_possession->two_centre_backs.count);
    assert(fm24_overview_display_role(&display, 0)->phase == FM27_OUT_OF_POSSESSION);
    assert(fm24_overview_display_index(&display, selected) == -1);
    fm24_overview_sort_roles(&display, NULL, tied);
    assert(display.count == 0 && !fm24_overview_display_role(&display, 0));
}

static void check_haaland_suitability(void) {
    // FM24 ratings transcribed from the reported Haaland overview.
    const uint8_t shown[FM24_OVERVIEW_ATTRIBUTE_COUNT] = {
        [11] = 10, [12] = 14, [13] = 18, [14] = 15, [15] = 13, [16] = 5, [17] = 6,
        [18] = 13, [19] = 17, [20] = 13, [21] = 7, [22] = 15, [23] = 16, [24] = 7,
        [25] = 15, [26] = 19, [27] = 15, [28] = 14, [29] = 15, [30] = 20, [31] = 16,
        [32] = 13, [33] = 18, [34] = 7, [35] = 14, [36] = 13, [37] = 18, [38] = 15,
        [39] = 17, [40] = 16, [41] = 17, [42] = 19, [43] = 14, [44] = 17, [45] = 18, [46] = 19,
    };
    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    for (size_t i = 0; i < sizeof attributes; ++i) {
        attributes[i] = (int8_t)(shown[i] * 5);
    }
    const int8_t positions[FM_POSITION_COUNT] = {[FM_POSITION_ST] = 20, [FM_POSITION_AMC] = 1};
    const Fm27RolePosition *striker = fm24_overview_role_position(FM27_IN_POSSESSION, 16384);
    unsigned scores[FM27_ROLE_MENU_MAX];
    for (size_t row = 0; row < striker->two_centre_backs.count; ++row) {
        const Fm27Role *role = fm24_overview_role_at(striker, row);
        scores[row] = fm27_role_suitability(role, attributes, striker->position_mask, positions, 20);
        assert(fm27_role_suitability(role, attributes, striker->position_mask, positions, 9) < scores[row]);
    }
    Fm24OverviewRoleDisplay display = {0};
    fm24_overview_sort_roles(&display, striker, scores);
    assert(strcmp(fm24_overview_display_role(&display, 0)->key, "Poacher") == 0);
    assert(display.rows[0].score == 168);
    assert(strcmp(fm24_overview_display_role(&display, display.count - 1)->key, "FalseNine") == 0);
    assert(display.rows[display.count - 1].score == 157);
}

static void check_bernardo_amc_suitability(void) {
    // Ratings from the reported Bernardo Silva overview.
    const uint8_t shown[FM24_OVERVIEW_ATTRIBUTE_COUNT] = {
        [11] = 15, [12] = 17, [13] = 15, [14] = 10, [15] = 13, [16] = 2, [17] = 12,
        [18] = 17, [19] = 13, [20] = 13, [21] = 8, [22] = 18, [23] = 17, [24] = 14,
        [25] = 13, [26] = 16, [27] = 15, [28] = 17, [29] = 15, [30] = 16, [31] = 17,
        [32] = 12, [33] = 17, [34] = 13, [35] = 17, [36] = 20, [37] = 16, [38] = 15,
        [39] = 15, [40] = 19, [41] = 16, [42] = 14, [43] = 17, [44] = 9, [45] = 7, [46] = 17,
    };
    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    for (size_t i = 0; i < sizeof attributes; ++i) {
        attributes[i] = (int8_t)(shown[i] * 5);
    }
    const int8_t positions[FM_POSITION_COUNT] = {[FM_POSITION_AMC] = 20};
    const char *const expected[FM27_PHASE_COUNT][5] = {
        {"AdvancedPlaymaker", "ChannelMidfielder", "FreeRole", "AttackingMidfielder", "SecondStriker"},
        {"OPAttackingMidfielder", "OPTrackingAttackingMidfielder", "OPCentralOutletAttackingMidfielder"},
    };
    const unsigned expected_scores[FM27_PHASE_COUNT][5] = {
        {167, 167, 164, 163, 161}, {166, 158, 136},
    };
    Fm24OverviewRoleDisplay display = {0};
    for (Fm27RolePhase phase = FM27_IN_POSSESSION; phase < FM27_PHASE_COUNT; ++phase) {
        const Fm27RolePosition *amc = fm24_overview_role_position(phase, 8192);
        unsigned scores[FM27_ROLE_MENU_MAX] = {0};
        for (size_t row = 0; row < amc->two_centre_backs.count; ++row) {
            scores[row] = fm27_role_suitability(fm24_overview_role_at(amc, row), attributes,
                                                amc->position_mask, positions, 20);
        }
        fm24_overview_sort_roles(&display, amc, scores);
        assert(display.count == (phase == FM27_IN_POSSESSION ? 5 : 3));
        for (size_t row = 0; row < display.count; ++row) {
            assert(strcmp(fm24_overview_display_role(&display, row)->key, expected[phase][row]) == 0);
            assert(display.rows[row].score == expected_scores[phase][row]);
        }
        assert(!fm24_overview_display_role(&display, display.count));
    }
}

static void check_report_masking(void) {
    for (uint32_t raw = 1; raw <= 20; ++raw) {
        assert(!fm24_report_attribute((raw << 16) | 0xffff));
        assert(!fm24_report_attribute((raw << 16) | 0x100c));
        assert(!fm24_report_attribute((raw << 16) | 0x0000));
        assert(!fm24_report_attribute((raw << 16) | 0x1515));
        assert(fm24_report_attribute((raw << 16) | 0x0e0e) == 70);
    }
    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    memset(attributes, 70, sizeof attributes);
    assert(!fm24_report_attributes_known(0, attributes));
    for (size_t i = 0; i < FM_POSITION_COUNT; ++i) {
        const uint32_t mask = fm_position_masks[i];
        if (!mask) continue;
        assert(fm24_report_attributes_known(mask, attributes));
        for (Fm27RolePhase phase = FM27_IN_POSSESSION; phase < FM27_PHASE_COUNT; ++phase) {
            const Fm27RolePosition *position = fm24_overview_role_position(phase, mask);
            const Fm27StarRange opinion = {16, 18};
            Fm24OverviewRoleDisplay display;
            assert(!fm24_report_rank(&display, phase, mask, attributes, NULL, 0, opinion));
            assert(!fm24_report_rank(&display, phase, mask, attributes, NULL, 20, (Fm27StarRange){0}));
            assert(fm24_report_rank(&display, phase, mask, attributes, NULL, 16, opinion));
            assert(display.count == position->two_centre_backs.count);
            unsigned previous = display.rows[0].score;
            for (size_t j = 0; j < display.count; ++j) {
                assert(display.rows[j].role->phase == phase && display.rows[j].score <= previous);
                previous = display.rows[j].score;
                const Fm27StarRange range = fm24_report_stars(opinion, previous, display.rows[0].score);
                assert(range.lower <= opinion.lower && range.upper - range.lower == 2);
                if (!j) assert(range.lower == opinion.lower && range.upper == opinion.upper);
            }
            for (size_t row = 0; row < position->two_centre_backs.count; ++row) {
                const Fm27Role *role = fm24_overview_role_at(position, row);
                const uint8_t *groups[] = {role->hiPc, role->hiPa, role->inverse};
                const uint8_t counts[] = {role->hiPc_count, role->hiPa_count, role->inverse_count};
                for (size_t group = 0; group < 3; ++group) {
                    for (size_t n = 0; n < counts[group]; ++n) {
                        int8_t *value = &attributes[groups[group][n]];
                        *value = 0;
                        assert(!fm24_report_attributes_known(mask, attributes));
                        assert(!fm24_report_rank(&display, phase, mask, attributes, NULL, 16, opinion));
                        assert(!display.count && !display.rows[0].role);
                        *value = 70;
                    }
                }
            }
        }
    }
    assert(!fm24_report_stars_known((Fm27StarRange){255, 255}));
    assert(!fm24_report_stars_known((Fm27StarRange){0, 0}));
    assert(!fm24_report_stars_known((Fm27StarRange){10, 11}));
    assert(!fm24_report_stars_known((Fm27StarRange){16, 15}));
    for (uint8_t low = 1; low <= 18; ++low) {
        if (low == 9 || low == 10) continue;
        const Fm27StarRange best = {low, low + 2};
        assert(!fm24_report_stars(best, 0, 0).lower);
        uint8_t previous = 0;
        for (unsigned score = 1; score <= 200; ++score) {
            const Fm27StarRange range = fm24_report_stars(best, score, 200);
            assert(fm24_report_stars_known(range) && range.upper - range.lower == 2);
            assert((range.lower <= 10) == (low <= 10));
            assert(range.lower >= previous && range.upper <= best.upper);
            previous = range.lower;
        }
        assert(previous == best.lower);
    }
}

static void check_comparison_ratings(void) {
    const Fm27StarRange opinion = {18, 20};
    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    int8_t positions[FM_POSITION_COUNT];
    memset(positions, 16, sizeof positions);
    bool different = false;
    for (size_t k = 0; k < sizeof attributes; ++k) attributes[k] = (int8_t)(5 * (1 + (k * 7) % 20));
    for (size_t i = 0; i < FM_POSITION_COUNT; ++i) {
        const uint32_t mask = fm_position_masks[i];
        if (!mask) continue;
        Fm24OverviewRoleDisplay ip, oop;
        unsigned top = fm24_compare_rank(&ip, FM27_IN_POSSESSION, mask, attributes, positions, 16, opinion);
        assert(top && top == fm24_compare_rank(&oop, FM27_OUT_OF_POSSESSION, mask,
                                                attributes, positions, 16, opinion));
        assert(top >= ip.rows[0].score && top >= oop.rows[0].score);
        assert(top == ip.rows[0].score || top == oop.rows[0].score);
        const Fm27StarRange a = fm24_report_stars(opinion, ip.rows[0].score, top);
        const Fm27StarRange b = fm24_report_stars(opinion, oop.rows[0].score, top);
        assert(a.upper - a.lower == 2 && b.upper - b.lower == 2);
        if (a.lower != b.lower) {
            different = true;
            assert((fm24_compare_star_order(a) > fm24_compare_star_order(b)) ==
                   (ip.rows[0].score > oop.rows[0].score));
        }
        // Knowledge lost on either tab also invalidates the common benchmark.
        int8_t *attribute = &attributes[oop.rows[0].role->hiPc[0]];
        const int8_t saved = *attribute;
        *attribute = fm24_report_attribute(0x140f0c);
        assert(!fm24_compare_rank(&ip, FM27_IN_POSSESSION, mask, attributes, positions, 16, opinion));
        assert(!ip.count);
        *attribute = saved;
    }
    assert(different);
}

int main(void) {
    check_report_masking();
    check_comparison_ratings();
    check_every_position();
    check_examples();
    check_selection_lifecycle();
    check_suitability_stars();
    check_display_order();
    check_haaland_suitability();
    check_bernardo_amc_suitability();
    return 0;
}
