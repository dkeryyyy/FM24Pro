#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "../host/fm24/fm24_tactics_roles.h"

#include <assert.h>

static const Fm27PositionRole *find_key(const Fm24TacticsRoleMenu *menu, const char *name) {
    for (size_t i = 0; i < menu->count; ++i) {
        if (strcmp(fm27_roles[menu->rows[i]->role_index].key, name) == 0) {
            return menu->rows[i];
        }
    }
    return NULL;
}

static void test_role_views(void) {
    int32_t people[11] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    uint32_t positions[11] = {1, 4, 0x100010, 0x200010, 8, 128, 1024, 512, 256, 8192, 16384};
    assert(fm24_roster_slot(people, positions, 0, 1) == 0);
    assert(fm24_roster_slot(people, positions, 2, 0x100010) == 2);
    assert(fm24_roster_slot(people, positions, 2, 0x200010) == -1);
    assert(fm24_roster_slot(people, positions, 11, 128) == -1);
    people[5] = 11;
    assert(fm24_roster_slot(people, positions, 5, 128) == -1);
    assert(fm24_roster_slot(people, positions, 11, 128) == 5);
    people[6] = 11;
    assert(fm24_roster_slot(people, positions, 11, 128) == -1);
    assert(fm24_roster_slot(people, positions, 11, 0) == -1);

    unsigned counts[FM27_PHASE_COUNT][FM24_COMPARE_GROUPS] = {0};
    const size_t n = sizeof fm27_roles / sizeof *fm27_roles;
    for (size_t i = 0; i < n; ++i) {
        const Fm27Role *role = &fm27_roles[i];
        int group = fm24_compare_role_group(i);
        assert(group >= 0 && group < FM24_COMPARE_GROUPS);
        ++counts[role->phase][group];
        assert(role->hiPc_count && role->hiPa_count);
    }
    assert(fm24_compare_role_group(n) == -1);
    for (unsigned phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
        unsigned total = 0;
        for (unsigned group = 0; group < FM24_COMPARE_GROUPS; ++group) {
            assert(counts[phase][group]);
            total += counts[phase][group];
        }
        assert(total == (phase ? 39u : 40u));
    }
}

static void test_phases(void) {
    unsigned animations = 0;
    for (int phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
        uint32_t pitch = phase == FM27_IN_POSSESSION ? FM24_ROLE_LEFT_PITCH : FM24_ROLE_RIGHT_PITCH;
        for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
            const Fm27RolePosition *position = &fm27_role_positions[phase][i];
            Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(pitch, position->position_mask, 3, 2);
            assert(menu.position == position && menu.count);
            for (size_t j = 0; j < menu.count; ++j) {
                const Fm27Role *role = &fm27_roles[menu.rows[j]->role_index];
                assert((int)role->phase == phase);
                const Fm24TacticsCompareAttributes rows = fm24_tactics_compare_attributes(role);
                assert(!!(rows.required & 0x7ff) == (position->base_index == 0));
            }
        }
        for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
            const Fm27Role *role = &fm27_roles[i];
            if ((int)role->phase != phase) {
                continue;
            }
            const char *prefix = phase == FM27_IN_POSSESSION ? "ui animations/role/fm27_ip_" :
                                                              "ui animations/role/fm27_oop_";
            assert(role->animation && strncmp(role->animation, prefix, strlen(prefix)) == 0);
            ++animations;
        }
    }
    assert(animations == 79);
    assert(!fm24_tactics_role_menu(0, 0x10, 3, 1).count);
    assert(!fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0xf00010, 3, 1).count);

    Fm24TacticsRoleMenu left = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x100010, 2, 1);
    Fm24TacticsRoleMenu wide_left = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x100010, 3, 1);
    Fm24TacticsRoleMenu centre = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x10, 3, 1);
    assert(!find_key(&left, "OverlappingCentreBack") && !find_key(&centre, "OverlappingCentreBack"));
    assert(find_key(&wide_left, "OverlappingCentreBack") && !find_key(&wide_left, "OPWideCentreBack"));
    Fm24TacticsRoleMenu right = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0x200010, 2, 1);
    Fm24TacticsRoleMenu wide_right = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0x200010, 3, 1);
    assert(!find_key(&right, "OPWideCentreBack") && find_key(&wide_right, "OPWideCentreBack"));

    Fm24TacticsRoleMenu single = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0x80, 2, 1);
    Fm24TacticsRoleMenu pair = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0x100080, 2, 2);
    assert(!find_key(&single, "OPPressingDefensiveMidfielder"));
    assert(find_key(&pair, "OPPressingDefensiveMidfielder"));
    assert(!find_key(&pair, "DefensiveMidfielder"));
    const Fm27Role *middle = &fm27_roles[fm24_tactics_role_menu(
        FM24_ROLE_LEFT_PITCH, 0x400, 2, 1).rows[0]->role_index];
    assert(strcmp(middle->animation, "ui animations/role/fm27_ip_centralmidfielder") == 0);
}

static void test_suitability_sort(void) {
    const Fm24TacticsRoleMenu catalog = fm24_tactics_role_menu(
        FM24_ROLE_RIGHT_PITCH, 0x100080, 2, 1);
    assert(catalog.count == 4);
    assert(!find_key(&catalog, "OPPressingDefensiveMidfielder"));
    assert(find_key(&catalog, "OPWideCoverDefensiveMidfielder"));
    Fm24TacticsRoleMenu ranked = catalog;
    unsigned scores[FM27_ROLE_MENU_MAX] = {0, 7, 7, 3};
    fm24_tactics_role_sort(&ranked, scores);
    assert(ranked.count == catalog.count && ranked.position == catalog.position);
    assert(ranked.rows[0] == catalog.rows[1] && ranked.rows[1] == catalog.rows[2]);
    assert(ranked.rows[2] == catalog.rows[3] && ranked.rows[3] == catalog.rows[0]);
    assert(scores[0] == 7 && scores[1] == 7 && scores[2] == 3 && scores[3] == 0);

    ranked = catalog;
    memset(scores, 0, sizeof scores);
    fm24_tactics_role_sort(&ranked, scores);
    for (size_t i = 0; i < ranked.count; ++i) {
        assert(ranked.rows[i] == catalog.rows[i] && scores[i] == 0);
    }
}

static void test_role_popover_width_follows_the_source_pitch(void) {
    const uint32_t pitches[] = {
        FM24_ROLE_LEFT_PITCH, FM24_ROLE_RIGHT_PITCH, FM24_ROLE_LEFT_PITCH, FM24_ROLE_RIGHT_PITCH,
    };
    const int32_t expected_widths[] = {1000, 780, 1000, 780};
    const int32_t expected_summaries[] = {680, 460, 680, 460};
    for (size_t i = 0; i < sizeof pitches / sizeof *pitches; ++i) {
        const int32_t width = fm24_tactics_role_popover_width(pitches[i]);
        assert(width == expected_widths[i]);
        assert(width - FM24_ROLE_POPOVER_SUMMARY_OVERHEAD == expected_summaries[i]);
    }
}

static void test_pitch_role_offsets(void) {
    const uint32_t aml = 0x1000;
    const Fm24TacticsRoleMenu ip = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, aml, 2, 1);
    const Fm24TacticsRoleMenu oop = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, aml, 2, 1);
    const Fm27PositionRole *winger = find_key(&ip, "Winger");
    const Fm27PositionRole *playmaker = find_key(&ip, "PlaymakingWinger");
    const Fm27PositionRole *tracker = find_key(&oop, "OPTrackingWinger");
    const Fm27PositionRole *outlet = find_key(&oop, "OPWideOutletWinger");
    assert(winger && playmaker && tracker && outlet);
    assert(winger->pitch_offset_y == 3 && playmaker->pitch_offset_y == 0);
    assert(tracker->pitch_offset_y == -2 && outlet->pitch_offset_y == 2);

    const Fm27Role *ip_role = &fm27_roles[playmaker->role_index];
    const Fm27Role *oop_role = &fm27_roles[tracker->role_index];
    const Fm24TacticsRoleRecord ip_slot = {
        .career = 21, .team = 13, .tactic = 1, .phase = FM27_IN_POSSESSION, .slot = 8,
        .position = aml, .role_id = ip_role->role_id, .role_mask = ip_role->role_mask,
    };
    const Fm24TacticsRoleRecord oop_slot = {
        .career = 21, .team = 13, .tactic = 1, .phase = FM27_OUT_OF_POSSESSION, .slot = 8,
        .position = aml, .role_id = oop_role->role_id, .role_mask = oop_role->role_mask,
    };
    const Fm27Role *winger_role = &fm27_roles[winger->role_index];
    Fm24TacticsRoleRecord personal = ip_slot;
    personal.uid = 42;
    personal.role_id = winger_role->role_id;
    personal.role_mask = winger_role->role_mask;
    Fm24TacticsRoleStore store = {0};
    assert(fm24_tactics_role_put(&store, ip_slot));
    assert(fm24_tactics_role_put(&store, oop_slot));
    assert(fm24_tactics_role_put(&store, personal));
    uint64_t instructions;
    assert(fm24_tactics_role_effective(&store, &ip, ip_slot, &instructions) == playmaker);
    assert(fm24_tactics_role_effective(&store, &ip, personal, &instructions) == winger);
    assert(fm24_tactics_role_effective(&store, &oop, oop_slot, &instructions) == tracker);
    Fm24TacticsRoleRecord other_tactic = ip_slot;
    other_tactic.tactic = 2;
    assert(fm24_tactics_role_effective(&store, &ip, other_tactic, &instructions) == ip.rows[0]);
    assert(fm24_tactics_role_remove(&store, personal));
    assert(fm24_tactics_role_effective(&store, &ip, personal, &instructions) == playmaker);
    fm24_tactics_role_dispose(&store);

    float left[3] = {-16.0f, 22.0f, 0.0f};
    fm24_tactics_pitch_offset(playmaker, 105.0f, left);
    assert(left[0] == -16.0f && left[1] == 22.0f && left[2] == 0.0f);
    fm24_tactics_pitch_offset(winger, 105.0f, left);
    assert(left[0] == -16.0f && left[1] == 25.5f && left[2] == 0.0f);
    float right[3] = {-16.0f, 22.0f, 0.0f};
    fm24_tactics_pitch_offset(tracker, 90.0f, right);
    assert(right[0] == -16.0f && right[1] == 20.0f && right[2] == 0.0f);
    fm24_tactics_pitch_offset(outlet, 90.0f, right);
    assert(right[0] == -16.0f && right[1] == 22.0f && right[2] == 0.0f);

    const Fm24TacticsRoleMenu mc = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x400, 2, 1);
    const Fm24TacticsRoleMenu amc = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x2000, 2, 1);
    const Fm27PositionRole *advanced_mc = find_key(&mc, "AdvancedPlaymaker");
    const Fm27PositionRole *advanced_amc = find_key(&amc, "AdvancedPlaymaker");
    assert(advanced_mc && advanced_amc && advanced_mc->role_index == advanced_amc->role_index);
    assert(advanced_mc->pitch_offset_y == 3 && advanced_amc->pitch_offset_y == 0);
}

static void test_drag_compare_attributes(void) {
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
        const Fm27Role *role = &fm27_roles[i];
        const Fm24TacticsCompareAttributes rows = fm24_tactics_compare_attributes(role);
        assert(rows.count == role->hiPc_count + role->hiPa_count);
        assert(!memcmp(rows.visible, role->hiPc, role->hiPc_count));
        assert(!memcmp(rows.visible + role->hiPc_count, role->hiPa, role->hiPa_count));
        assert(role->name.chinese && *role->name.chinese);
        uint64_t seen = 0;
        for (size_t j = 0; j < rows.count; ++j) {
            assert(rows.visible[j] < FM24_OVERVIEW_ATTRIBUTE_COUNT);
            const uint64_t mask = UINT64_C(1) << rows.visible[j];
            assert(!(seen & mask));
            assert(!!(rows.required & mask) == (j < role->hiPc_count));
            seen |= mask;
        }
        for (size_t j = 0; j < role->inverse_count; ++j) {
            assert(!(seen & (UINT64_C(1) << role->inverse[j])));
        }
    }
    Fm27Role boundary = {.hiPc_count = 1, .hiPc = {0}, .hiPa_count = 1, .hiPa = {46}};
    assert(fm24_tactics_compare_attributes(&boundary).count == 2);
    boundary.hiPa[0] = 0;
    assert(!fm24_tactics_compare_attributes(&boundary).count);
    boundary.hiPa[0] = UINT8_MAX;
    assert(!fm24_tactics_compare_attributes(&boundary).count);
    boundary.hiPa_count = UINT8_MAX;
    assert(!fm24_tactics_compare_attributes(&boundary).count);
    assert(!fm24_tactics_compare_attributes(NULL).count);
}

static void test_drag_compare_same_position(void) {
    const uint32_t aml = 0x1000;
    const Fm24TacticsRoleMenu menus[] = {
        fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, aml, 2, 1),
        fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, aml, 2, 1),
    };
    const Fm27Role *ip = &fm27_roles[find_key(&menus[0], "PlaymakingWinger")->role_index];
    const Fm27Role *oop = &fm27_roles[find_key(&menus[1], "OPTrackingWinger")->role_index];
    Fm24TacticsRoleStore store = {0};
    Fm24TacticsRoleRecord key = {.career = 9, .team = 22, .tactic = 0, .position = aml, .slot = 10};
    key.role_id = ip->role_id;
    key.role_mask = ip->role_mask;
    assert(fm24_tactics_role_put(&store, key));
    key.phase = FM27_OUT_OF_POSSESSION;
    key.uid = 987;
    key.role_id = oop->role_id;
    key.role_mask = oop->role_mask;
    assert(fm24_tactics_role_put(&store, key));
    const uint8_t ip_rows[] = {11,12,33,18,28,29,23,22,35,39,37,26,31,36,43,42,40};
    const uint8_t oop_rows[] = {26,29,35,36,39,43,25,17,33,21,34,42,40};
    for (unsigned i = 0; i < 1000; ++i) {
        key.phase = i % 2;
        uint64_t instructions;
        const Fm27PositionRole *selected = fm24_tactics_role_effective(
            &store, &menus[key.phase], key, &instructions);
        const Fm27Role *role = &fm27_roles[selected->role_index];
        const Fm24TacticsCompareAttributes rows = fm24_tactics_compare_attributes(role);
        if (key.phase == FM27_IN_POSSESSION) {
            assert(!strcmp(role->name.chinese, "组织型边锋"));
            assert(rows.count == sizeof ip_rows && !memcmp(rows.visible, ip_rows, sizeof ip_rows));
        } else {
            assert(!strcmp(role->name.chinese, "回追型边锋"));
            assert(rows.count == sizeof oop_rows && !memcmp(rows.visible, oop_rows, sizeof oop_rows));
        }
    }
    fm24_tactics_role_dispose(&store);
}

static uint64_t bit(unsigned option) {
    return UINT64_C(1) << option;
}

static void test_pi_layout(void) {
    const uint32_t goalkeeper = 0x1;
    const uint32_t outfield[] = {0x10, 0x80, 0x2000, 0x4000}; /* DC, DM, AMC, AMR */
    for (int phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
        const bool in_possession = phase == FM27_IN_POSSESSION;
        const uint32_t pitch = in_possession ? FM24_ROLE_LEFT_PITCH : FM24_ROLE_RIGHT_PITCH;
        Fm24PiDraft draft = {.phase = (Fm27RolePhase)phase};
        draft.menu = fm24_tactics_role_menu(pitch, goalkeeper, 2, 2);
        assert(draft.menu.count == 3);
        for (size_t row = 0; row < draft.menu.count; ++row) {
            assert(fm24_pi_choose_role(&draft, row));
            const Fm24PiLayout layout = fm24_pi_layout(&draft);
            assert(layout.keeper && layout.width == 520);
        }
        for (size_t i = 0; i < sizeof outfield / sizeof *outfield; ++i) {
            draft.menu = fm24_tactics_role_menu(pitch, outfield[i], 2, 2);
            assert(draft.menu.count);
            assert(fm24_pi_choose_role(&draft, 0));
            const Fm24PiLayout layout = fm24_pi_layout(&draft);
            assert(!layout.keeper && layout.width == (in_possession ? 840 : 520));
        }
    }
}

static void test_left_attacking_midfielder(void) {
    const Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(
        FM24_ROLE_LEFT_PITCH, 0x2000, 2, 1);
    assert(menu.count == 5);
    assert(find_key(&menu, "FreeRole"));
    assert(find_key(&menu, "ChannelMidfielder"));

    const Fm27PositionRole *am = find_key(&menu, "AttackingMidfielder");
    const Fm27PositionRole *playmaker = find_key(&menu, "AdvancedPlaymaker");
    const Fm27PositionRole *striker = find_key(&menu, "SecondStriker");
    assert(am && playmaker && striker);
    const Fm27Role *role = &fm27_roles[am->role_index];
    assert(strcmp(role->animation, "ui animations/role/fm27_ip_attackingmidfielder") == 0);
    assert(strcmp(role->name.chinese, "前腰") == 0);
    assert(strstr(role->overview_hint_chinese, "\n"));
    assert(strcmp(fm27_roles[striker->role_index].animation, "ui animations/role/fm27_ip_secondstriker") == 0);
    assert(am->instructions.hardcoded == 0);
    assert(playmaker->instructions.hardcoded == (bit(3) | bit(42)));
    assert(!(fm24_tactics_instruction_choices(&playmaker->instructions) &
             (bit(3) | bit(4) | bit(41) | bit(42))));
    uint64_t selected = 0;
    assert(!fm24_tactics_instruction_toggle(&playmaker->instructions, 3, &selected));
    assert(selected == 0);
}

static void test_instructions(void) {
    Fm27RoleInstructions rules = {
        .available = bit(1) | bit(2) | bit(13) | bit(14) | bit(26) | bit(27),
        .hardcoded = bit(13), .opposed_to_default = bit(26),
    };
    uint64_t selected = 0;
    assert(fm24_tactics_instruction_toggle(&rules, 1, &selected) && selected == bit(1));
    assert(fm24_tactics_instruction_toggle(&rules, 2, &selected) && selected == bit(2));
    assert(fm24_tactics_instruction_toggle(&rules, 27, &selected) && selected == (bit(2) | bit(27)));
    assert(!fm24_tactics_instruction_toggle(&rules, 13, &selected));
    assert(!fm24_tactics_instruction_toggle(&rules, 14, &selected));
    assert(!fm24_tactics_instruction_toggle(&rules, 26, &selected));
    assert(!fm24_tactics_instruction_toggle(&rules, 63, &selected));
    assert(!fm24_tactics_instructions_valid(&rules, bit(1) | bit(2)));
    assert(!fm24_tactics_instructions_valid(&rules, bit(13)));
    assert(fm24_tactics_instructions_valid(&rules, selected));
    assert(fm24_tactics_instruction_toggle(&rules, 2, &selected) && selected == bit(27));
}

static void test_pi_draft(void) {
    const Fm24TacticsRoleMenu left = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x2000, 2, 1);
    const Fm27PositionRole *attacking = find_key(&left, "AttackingMidfielder");
    const Fm27PositionRole *playmaker = find_key(&left, "AdvancedPlaymaker");
    assert(attacking && playmaker);
    const Fm24PiSelection original = {.role = attacking, .instructions = bit(13)};
    Fm24PiDraft draft = {.menu = left, .phase = FM27_IN_POSSESSION, .current = original, .original = original};

    assert(!fm24_pi_changed(&draft));
    assert(fm24_pi_state(&draft, 13) == FM24_PI_SELECTED);
    assert(fm24_pi_state(&draft, 14) == FM24_PI_CONFLICT && fm24_pi_can_edit(&draft, 14));
    assert(fm24_pi_display_state(&draft, 14) == FM24_PI_CONFLICT);
    assert(fm24_pi_toggle(&draft, 14) && draft.current.instructions == bit(14));
    assert(fm24_pi_toggle(&draft, 36));
    assert(fm24_pi_state(&draft, 37) == FM24_PI_CONFLICT && fm24_pi_can_edit(&draft, 37));
    assert(fm24_pi_toggle(&draft, 37) && draft.current.instructions == (bit(14) | bit(37)));
    for (unsigned i = 29; i <= 35; ++i) {
        assert(fm24_pi_state(&draft, i) == FM24_PI_UNAVAILABLE && !fm24_pi_toggle(&draft, i));
    }
    assert(fm24_pi_changed(&draft));
    for (size_t row = 0; row < left.count; ++row) {
        if (left.rows[row] == playmaker) {
            assert(fm24_pi_choose_role(&draft, row));
            break;
        }
    }
    assert(draft.current.role == playmaker);
    assert(!draft.current.instructions && !draft.current.marking_target);
    for (size_t row = 0; row < left.count; ++row)
        if (left.rows[row] == attacking) assert(fm24_pi_choose_role(&draft, row));
    assert(draft.current.instructions == (bit(14) | bit(37)));
    for (size_t row = 0; row < left.count; ++row)
        if (left.rows[row] == playmaker) assert(fm24_pi_choose_role(&draft, row));
    assert(fm24_pi_state(&draft, 3) == FM24_PI_HARDCODED && !fm24_pi_can_edit(&draft, 3));
    assert(fm24_pi_state(&draft, 4) == FM24_PI_CONFLICT && !fm24_pi_can_edit(&draft, 4));
    assert(fm24_pi_display_state(&draft, 3) == FM24_PI_HARDCODED);
    assert(fm24_pi_display_state(&draft, 4) == FM24_PI_UNAVAILABLE);
    assert(fm24_pi_state(&draft, 42) == FM24_PI_HARDCODED && !fm24_pi_toggle(&draft, 42));
    assert(fm24_pi_state(&draft, 41) == FM24_PI_CONFLICT && !fm24_pi_can_edit(&draft, 41));
    assert(!fm24_pi_choose_role(&draft, left.count));
    draft.current = draft.original;
    assert(!fm24_pi_changed(&draft));

    const Fm24TacticsRoleMenu right = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0x800, 2, 1);
    draft = (Fm24PiDraft){.menu = right, .phase = FM27_OUT_OF_POSSESSION, .current = {.role = right.rows[0]}};
    assert(right.count && draft.current.role);
    for (unsigned i = 1; i < FM24_ROLE_OPTION_COUNT; ++i) {
        if (i < 29 || i > 35) {
            assert(fm24_pi_state(&draft, i) == FM24_PI_UNAVAILABLE && !fm24_pi_toggle(&draft, i));
        }
    }
    assert(fm24_pi_set_mark_target(&draft, 34, 7));
    assert(draft.current.instructions == bit(34) && draft.current.marking_target == 7);
    assert(!fm24_pi_set_mark_target(&draft, 34, 129));
    assert(fm24_pi_set_mark_target(&draft, 35, 0x400));
    assert(draft.current.instructions == bit(35) && draft.current.marking_target == 0x400);
    assert(fm24_pi_set_mark_target(&draft, 34, 0));
    assert(draft.current.instructions == bit(35));
    assert(fm24_pi_set_mark_target(&draft, 35, 0));
    assert(!draft.current.instructions && !draft.current.marking_target);

    // Even a catalogue role containing cross-phase flags must not expose them
    // through a dialog opened from the opposite pitch.
    const Fm27PositionRole mixed = {.instructions = {
        .available = bit(1) | bit(29),
        .hardcoded = bit(23) | bit(31),
        .opposed_to_default = bit(22) | bit(32),
    }};
    draft.current.role = &mixed;
    assert(fm24_pi_state(&draft, 1) == FM24_PI_UNAVAILABLE && !fm24_pi_can_edit(&draft, 1));
    assert(fm24_pi_state(&draft, 22) == FM24_PI_UNAVAILABLE);
    assert(fm24_pi_state(&draft, 23) == FM24_PI_UNAVAILABLE);
    assert(fm24_pi_state(&draft, 29) == FM24_PI_UNSELECTED && fm24_pi_can_edit(&draft, 29));
    assert(fm24_pi_state(&draft, 31) == FM24_PI_HARDCODED);
    assert(fm24_pi_state(&draft, 32) == FM24_PI_CONFLICT);
    draft.phase = FM27_IN_POSSESSION;
    assert(fm24_pi_state(&draft, 29) == FM24_PI_UNAVAILABLE && !fm24_pi_can_edit(&draft, 29));
    assert(fm24_pi_state(&draft, 31) == FM24_PI_UNAVAILABLE);
    assert(fm24_pi_state(&draft, 32) == FM24_PI_UNAVAILABLE);
    assert(fm24_pi_state(&draft, 22) == FM24_PI_CONFLICT);
    assert(fm24_pi_state(&draft, 23) == FM24_PI_HARDCODED);
}

static void test_pi_box_attack_groups(void) {
    const Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x2000, 2, 1);
    const Fm27PositionRole *channel = find_key(&menu, "ChannelMidfielder");
    assert(channel);
    Fm24PiDraft draft = {.menu = menu, .phase = FM27_IN_POSSESSION, .current = {.role = channel}};
    assert(fm24_pi_display_state(&draft, 27) == FM24_PI_HARDCODED);
    assert(!fm24_pi_toggle(&draft, 27));
    assert(fm24_tactics_instruction_group(36) == (bit(41) - bit(36)));
    assert(fm24_tactics_instruction_group(41) == (bit(41) | bit(42)));
    assert(fm24_pi_toggle(&draft, 36) && fm24_pi_toggle(&draft, 41));
    assert(draft.current.instructions == (bit(36) | bit(41)));
    assert(fm24_pi_display_state(&draft, 40) == FM24_PI_CONFLICT && fm24_pi_can_edit(&draft, 40));
    assert(fm24_pi_toggle(&draft, 40) && fm24_pi_toggle(&draft, 42));
    assert(draft.current.instructions == (bit(40) | bit(42)));
    assert(fm24_pi_toggle(&draft, 40));
    assert(draft.current.instructions == bit(42));
}

static void test_sidecar(const char *save) {
    Fm24TacticsRoleStore store = {0}, restored = {0};
    const Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, 0x400, 2, 1);
    const Fm27PositionRole *candidate = find_key(&menu, "CentralMidfielder");
    assert(candidate);
    const Fm27Role *role = &fm27_roles[candidate->role_index];
    Fm24TacticsRoleRecord defaults = {.career = 12, .team = 24, .tactic = 2, .slot = 8,
        .position = 0x400, .role_id = role->role_id, .role_mask = role->role_mask};
    Fm24TacticsRoleRecord personal = defaults;
    personal.uid = 12345;
    assert(fm24_tactics_instruction_toggle(&candidate->instructions, 1, &personal.instructions));
    Fm24TacticsRoleRecord incompatible = personal;
    incompatible.phase = FM27_OUT_OF_POSSESSION;
    assert(fm24_tactics_roles_load(save, &restored) && restored.count == 0);
    assert(!fm24_tactics_role_put(&store, incompatible));
    assert(fm24_tactics_role_put(&store, defaults));
    assert(fm24_tactics_role_put(&store, personal));
    assert(fm24_tactics_role_put(&store, personal) && store.count == 2);
    assert(fm24_tactics_roles_save(save, &store));
    assert(fm24_tactics_roles_load(save, &restored) && restored.count == 2);
    assert(fm24_tactics_role_lookup(&restored, personal)->instructions == bit(1));
    assert(fm24_tactics_role_lookup(&restored, defaults)->instructions == 0);
    assert(!fm24_tactics_role_lookup(&restored, incompatible));
    assert(fm24_tactics_role_remove(&restored, personal));
    assert(!fm24_tactics_role_remove(&restored, personal));
    assert(fm24_tactics_role_lookup(&restored, defaults));

    const Fm24TacticsRoleMenu right = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, 0x800, 2, 1);
    const Fm27Role *op = &fm27_roles[right.rows[0]->role_index];
    Fm24TacticsRoleRecord mark = {.career = 12, .team = 24, .tactic = 2, .slot = 8,
        .phase = FM27_OUT_OF_POSSESSION, .position = 0x800, .role_id = op->role_id,
        .role_mask = op->role_mask, .instructions = bit(35), .marking_target = 0x400};
    assert(fm24_tactics_role_put(&store, mark));
    assert(fm24_tactics_roles_save(save, &store));
    assert(fm24_tactics_roles_load(save, &restored) && restored.count == 3);
    Fm24TacticsRoleRecord mark_personal = mark;
    mark_personal.uid = 12345;
    Fm24PiSelection effective = fm24_tactics_selection_override(&restored, &right, mark_personal);
    assert(effective.role == right.rows[0] && effective.instructions == bit(35) &&
           effective.marking_target == 0x400);
    mark.marking_target = UINT32_MAX;
    assert(!fm24_tactics_role_put(&store, mark));

    char path[PATH_MAX];
    assert(fm24_tactics_role_path(save, path));
    FILE *file = fopen(path, "ab");
    assert(file && fputc(42, file) == 42 && fclose(file) == 0);
    assert(!fm24_tactics_roles_load(save, &restored) && restored.count == 3);
    assert(unlink(path) == 0);
    fm24_tactics_role_dispose(&store);
    fm24_tactics_role_dispose(&restored);
}

static void test_right_suitability(void) {
    const uint32_t amr = 0x800, aml = 0x1000;
    const Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, amr, 2, 1);
    const Fm27PositionRole *default_role = find_key(&menu, "OPWinger");
    const Fm27PositionRole *personal_role = find_key(&menu, "OPTrackingWinger");
    assert(default_role && personal_role);
    const Fm27Role *winger = &fm27_roles[default_role->role_index];
    const Fm27Role *tracking = &fm27_roles[personal_role->role_index];

    Fm24TacticsRoleStore store = {0};
    Fm24TacticsRoleRecord key = {.career = 12, .team = 24, .tactic = 1,
        .phase = FM27_OUT_OF_POSSESSION, .slot = 8, .uid = 12345, .position = amr};
    uint64_t instructions = UINT64_MAX;
    assert(!fm24_tactics_role_override(&store, &menu, key, &instructions) && !instructions);

    Fm24TacticsRoleRecord row = key;
    row.uid = 0;
    row.role_id = winger->role_id;
    row.role_mask = winger->role_mask;
    assert(fm24_tactics_role_put(&store, row));
    assert(fm24_tactics_role_override(&store, &menu, key, &instructions) == default_role);

    row = key;
    row.role_id = tracking->role_id;
    row.role_mask = tracking->role_mask;
    assert(fm24_tactics_role_put(&store, row));
    assert(fm24_tactics_role_override(&store, &menu, key, &instructions) == personal_role);
    Fm24TacticsRoleRecord changed = key;
    changed.uid++;
    assert(fm24_tactics_role_override(&store, &menu, changed, &instructions) == default_role);
    changed = key;
    changed.tactic++;
    assert(!fm24_tactics_role_override(&store, &menu, changed, &instructions));
    changed = key;
    changed.phase = FM27_IN_POSSESSION;
    const Fm24TacticsRoleMenu left = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, amr, 2, 1);
    assert(!fm24_tactics_role_override(&store, &left, changed, &instructions));
    changed = key;
    changed.position = aml;
    const Fm24TacticsRoleMenu new_position = fm24_tactics_role_menu(
        FM24_ROLE_RIGHT_PITCH, aml, 2, 1);
    assert(!fm24_tactics_role_override(&store, &new_position, changed, &instructions));
    assert(fm24_tactics_role_remove(&store, key));
    assert(fm24_tactics_role_override(&store, &menu, key, &instructions) == default_role);

    const uint32_t dcl = 0x100010;
    const Fm24TacticsRoleMenu three_backs = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, dcl, 3, 1);
    const Fm24TacticsRoleMenu two_backs = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, dcl, 2, 1);
    const Fm27PositionRole *wide_back = find_key(&three_backs, "OPWideCentreBack");
    assert(wide_back);
    const Fm27Role *wide_back_role = &fm27_roles[wide_back->role_index];
    row = key;
    row.position = dcl;
    row.role_id = wide_back_role->role_id;
    row.role_mask = wide_back_role->role_mask;
    assert(fm24_tactics_role_put(&store, row));
    assert(fm24_tactics_role_override(&store, &three_backs, row, &instructions) == wide_back);
    assert(!fm24_tactics_role_override(&store, &two_backs, row, &instructions));
    fm24_tactics_role_dispose(&store);

    int8_t attributes[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    memset(attributes, 20, sizeof attributes);
    for (size_t i = 0; i < winger->hiPc_count; ++i) {
        attributes[winger->hiPc[i]] = 95;
    }
    const int8_t positions[FM_POSITION_COUNT] = {[FM_POSITION_AMR] = 20, [FM_POSITION_AML] = 4};
    const float natural = fm24_tactics_oop_suitability(winger, attributes, positions,
                                                       amr, positions[FM_POSITION_AMR], 150);
    const float changed_role = fm24_tactics_oop_suitability(tracking, attributes, positions,
                                                            amr, positions[FM_POSITION_AMR], 150);
    const float moved = fm24_tactics_oop_suitability(winger, attributes, positions,
                                                     aml, positions[FM_POSITION_AML], 150);
    assert(natural == 1.0f && natural > changed_role && changed_role > moved && moved > 0.0f);
    assert(fm24_tactics_oop_suitability(winger, attributes, positions, amr, 20, 0) == 0.0f);
}

int main(void) {
    test_role_views();
    test_phases();
    test_role_popover_width_follows_the_source_pitch();
    test_pitch_role_offsets();
    test_drag_compare_attributes();
    test_drag_compare_same_position();
    test_suitability_sort();
    test_pi_layout();
    test_instructions();
    test_pi_draft();
    test_pi_box_attack_groups();
    test_left_attacking_midfielder();
    test_right_suitability();
    char directory[PATH_MAX];
    const char *temp = getenv("TMPDIR");
    const int length = snprintf(directory, sizeof directory, "%s/fm24-tactics-roles-XXXXXX",
                                temp && *temp ? temp : "/tmp");
    assert(length > 0 && (size_t)length < sizeof directory);
    assert(mkdtemp(directory));
    char save[PATH_MAX];
    assert(snprintf(save, sizeof save, "%s/career.fm", directory) > 0);
    test_sidecar(save);
    assert(rmdir(directory) == 0);
    return 0;
}
