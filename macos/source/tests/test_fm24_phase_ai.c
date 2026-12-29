/* Link with fm24_progression_arm64.s and -lexpat. The match, teams and
 * native solver are synthetic. No FM process, save or installed data needed. */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "../host/fm24/fm24_phase_drag.c"
#include <assert.h>

typedef struct {
    _Alignas(16) unsigned char team[0x580], db[0x88], coach[0x240], manager[2][0x2340];
    _Alignas(16) unsigned char actor[12][PE_ACTOR_SIZE], person[12][16];
} TestTeam;

static TestTeam human, rival, other, human_before, rival_before;
static _Alignas(16) unsigned char fixture[0xe5c0], unrelated[0xe5c0], fixture_before[0xe5c0];
#define ai (&pe_side[PE_AI])
#define player_side (&pe_side[PE_HUMAN])
static unsigned solves, queries, generations;
static float xy[2];
static const uint64_t reserved = UINT64_C(15) << 50;

static void put32(PePtr p, size_t off, uint32_t value) {
    memcpy(p + off, &value, sizeof value);
}

static const Fm27Formation *formation(unsigned id) {
    for (size_t i = 0; i < sizeof fm27_formations / sizeof *fm27_formations; ++i)
        if (fm27_formations[i].id == id) return fm27_formations + i;
    abort();
}

static void tactic(TestTeam *t, int manager, unsigned id) {
    PePtr g = t->manager[manager];
    pe_set_ptr(t->team, 0x140, g);
    g[0x1439] = 4;
    for (int i = 0; i < PE_XI; ++i) {
        PePtr slot = g + PE_SLOT + 0x48*i;
        put32(slot, 0, i ? 0x400020 : 0x200001);
        put32(slot, 8, formation(id)->position[i]);
    }
}

static void init_team(TestTeam *t, TestTeam *opponent, PePtr match, unsigned team_id) {
    memset(t, 0, sizeof *t);
    *(uintptr_t *)t->db = fm_image + AI_TEAM_VT;
    put32(t->db, 8, team_id);
    pe_set_ptr(t->team, 0x50, t->db);
    t->team[0x3d1] = 12;
    tactic(t, 0, 29);
    for (int i = 0; i < 12; ++i) {
        PePtr p = t->actor[i];
        pe_set_ptr(t->team, 0x180 + i*8, p);
        pe_set_ptr(p, 0x1c8, match);
        pe_set_ptr(p, 0x1d0, t->team);
        pe_set_ptr(p, 0x1d8, opponent->team);
        pe_set_ptr(p, 0x20, t->person[i]);
        put32(t->person[i], 12, team_id*100 + i);
        p[0xab8] = 1;
        p[0x6c4] = i;
        p[0x6f8] = 0xff;
        put32(p, PE_C, i ? 0x400010 : 1);
        put32(p, PE_B, i ? 0x200400 : 1);
        put32(p, PE_C-8, 0x400020);
        put32(p, PE_B-8, 0x900000);
        put32(p, 0x14fc, 77);
        put32(p, 0x17d4, 0x00280000);
        memset(p + 0x17d8, 0x75, 8);
    }
}

static void remember(void) {
    human_before = human;
    rival_before = rival;
    memcpy(fixture_before, fixture, sizeof fixture);
}

static void restored(void) {
    assert(!pe_scope && !memcmp(&human, &human_before, sizeof human));
    assert(!memcmp(&rival, &rival_before, sizeof rival));
    assert(!memcmp(fixture, fixture_before, sizeof fixture));
    assert(!player_side->errors && !ai->errors);
    assert(!pthread_mutex_trylock(&pe_lock));
    assert(!pthread_mutex_unlock(&pe_lock));
}

static uint32_t test_decode(uint64_t bit) {
    assert(bit && !(bit & (bit-1)));
    return (uint32_t)__builtin_ctzll(bit) + 1;
}

static bool test_allowed(uint32_t k, const void *pos, uint64_t role, const void *version, uint32_t *status) {
    assert(k && pos && role && (version == fixture+0x692 || version == unrelated+0x692));
    *status = 0;
    return true;
}

static void test_generate(PePtr tactic_data) {
    ++generations;
    assert(tactic_data == pe_tmp.manager + PE_TACTIC);
    for (int i = 0; i < PE_XI; ++i) {
        PePtr d = pe_tmp.manager + PE_D + 16*i;
        uint64_t bits = PE_BIT(50) | PE_BIT(52) | 9;
        memcpy(d, &bits, 8);
        memset(d+8, 11, 8);
    }
}

static void test_convert(PePtr p) {
    assert(p == pe_tmp.actor && pe_ptr(p, 0x1c8) == pe_tmp.match);
    assert(pe_ptr(p, 0x1e0) == pe_tmp.manager && !pe_ptr(pe_tmp.match, 0xd2b0));
    ++pe_tmp.match[0xe3c0];
    put32(p, 0x14fc, 12);
    put32(p, 0x1504, 9);
}

static bool native_query(PePtr p, uint32_t k) {
    assert(p && k);
    ++queries;
    return false;
}

static void check_oop(void) {
    assert(pe_scope && pe_scope->side == PE_AI && pe_scope->team == rival.team && &pe == ai);
    assert(ai->ready && ai->bound && !ai->right[0] && ai->oop[0] == 1);
    assert(ai->match == fixture && ai->team == rival.team && !pe_scope->phase);
    unsigned used = 0, centre = 0, dms = 0;
    for (int i = 0; i < PE_XI; ++i) {
        centre += !!(ai->oop[i] & PE_DC_LINE);
        dms += !!(ai->oop[i] & PE_DM_LINE);
    }
    for (int i = 0; i < PE_XI; ++i) {
        unsigned j = ai->right[i];
        assert(j < PE_XI && !(used & (1u << j)));
        used |= 1u << j;
        assert(ai->board.position[j] == ai->oop[i] && pe_position(ai->oop[i], i));
        for (int k = 0; k < i; ++k) assert(ai->oop[k] != ai->oop[i]);
        PeSnapshot *v = &ai->states[0][i];
        assert(v->role.key && strcmp(v->role.key, "native") && v->source_role);
        assert(!ai->states[1][i].role.key && ai->states[1][i].work.b == ai->slots[i].ip);
        Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_RIGHT_PITCH, ai->oop[i], centre, dms);
        bool found = false;
        for (size_t k = 0; k < menu.count; ++k) {
            const Fm27Role *r = &fm27_roles[menu.rows[k]->role_index];
            if (strcmp(r->key, v->role.key)) continue;
            assert(r->phase == FM27_OUT_OF_POSSESSION && r->role_id == v->source_role);
            found = true;
        }
        assert(found);
        PePtr p = ai->slots[i].player;
        if (!p) continue;
        if ((!i) != pe_scope->keeper) continue;
        PeWork live = pe_read(p);
        assert(live.b == ai->oop[i] && live.c == live.b);
        assert(live.b_role == v->work.b_role && live.c_role == live.b_role);
        assert(live.role_id == v->role.role_id && live.duty_id == v->role.duty_id);
        assert(live.mentality == 9 && live.press == v->work.press && live.press != 77);
        assert((live.bits & reserved) == (UINT64_C(10) << 50));
        assert((live.bits & ~reserved) == (v->work.bits & ~reserved));
        assert(pe_u64(p, 0x17d8) == UINT64_C(0x7575757575757575));
    }
    assert(!memcmp(&human, &human_before, sizeof human));
    if (!pe_scope->keeper)
        assert(!memcmp(rival.actor[0], rival_before.actor[0], PE_ACTOR_SIZE));
    else {
        assert(!memcmp(rival.actor[1], rival_before.actor[1], 11*PE_ACTOR_SIZE));
        assert(!memcmp(rival.manager, rival_before.manager, sizeof rival.manager));
    }
}

static void test_solver(PePtr p, const void *ref, void *out, uint32_t phase, uint32_t selection) {
    assert(ref == xy && out == xy && !selection);
    ++solves;
    if (pe_ptr(p, 0x1d0) == other.team) {
        assert(!pe_scope);
        return;
    }
    assert(pe_scope && pe_scope->team == pe_ptr(p, 0x1d0));
    if (pe_scope->side == PE_AI && !phase) {
        check_oop();
        if (!pe_scope->keeper) assert(pe_scope->solver == p);
    }
}

static void solve(PePtr p, unsigned phase) {
    unsigned before = solves;
    fm24_phase_engine_solve(p, xy, xy, phase, 0, fm_image + 4 + 0x46b754c);
    assert(solves == before + 1);
}

static void start_fixture(void) {
    pe_publish(NULL, NULL, NULL);
    memset(fixture, 0, sizeof fixture);
    init_team(&human, &rival, fixture, 120);
    init_team(&rival, &human, fixture, 777);
    init_team(&other, &rival, unrelated, 778);
    PeBoard board = {.team = 120};
    for (int i = 0; i < PE_XI; ++i) {
        board.uid[i] = pe_uid(human.actor[i]);
        board.position[i] = formation(22)->position[i];
    }
    pe_publish(human.db, &board, NULL);
    pe_set_ptr(fixture, 0xcdf8, human.team);
    remember();
    PeScope outer, nested;
    assert(!pe_enter(&outer, rival.actor[5], PE_DECIDE, 0));
    assert(!ai->match && !pe_human_match);
    assert(pe_enter(&outer, human.actor[5], PE_DECIDE, 0));
    assert(!outer.side && outer.team == human.team && &pe == player_side && outer.changed);
    assert(!pe_enter(&nested, rival.actor[5], PE_DECIDE, 0));
    assert(pe_scope == &outer && !ai->bound && !memcmp(&rival, &rival_before, sizeof rival));
    pe_leave(&outer);
    restored();
    assert(pe_human_match == fixture && player_side->builds == 1);
    /* Holding the lock proves an unrelated solve takes the non-locking exit. */
    assert(!pthread_mutex_lock(&pe_lock));
    assert(!pe_enter(&outer, other.actor[5], PE_DECIDE, 0));
    solve(other.actor[5], 0);
    solve(other.actor[0], 0);
    assert(!pthread_mutex_unlock(&pe_lock));
    assert(!ai->bound && !ai->builds);
    pe_set_ptr(other.actor[5], 0x1c8, fixture);
    assert(!pe_enter(&outer, other.actor[5], PE_DECIDE, 0));
    pe_set_ptr(other.actor[5], 0x1c8, unrelated);
    assert(!ai->bound && !ai->builds);
}

/* 46b7204 can query a teammate via 45cd0fc before marking its own
 * coordinates valid. Exercise both the primary and opposite-phase sites. */
static TestTeam *moving_team;
static unsigned movement_phase, movement_calls;
static uintptr_t dependency_site;
static void position_solver(PePtr p, const void *ref, void *out, uint32_t phase, uint32_t sel) {
    unsigned n = movement_calls++;
    assert(n < 2 && p == moving_team->actor[1+n] && !sel);
    assert(phase == (movement_phase ^ n));  /* FM keeps its explicit phase */
    assert(pe_scope && (unsigned)pe_scope->phase == movement_phase);
    PeWork before[PE_XI];
    for (int i = 1; i < PE_XI; ++i) before[i] = pe_read(moving_team->actor[i]);
    if (!movement_phase && moving_team == &rival) check_oop();
    uint32_t result[4] = {0,0,0,0x12345678};
    PePtr next = moving_team->actor[n ? 1 : 2];
    pe_solve(next, ref, result, !phase, 0, n ? 0x46b754c : dependency_site);
    assert(result[3] == 0x12345678);
    assert(!memcmp(result, next+0x180, 12));
    for (int i = 1; i < PE_XI; ++i) {
        PeWork after = pe_read(moving_team->actor[i]);
        assert(pe_equal(&before[i], &after));
    }
    memcpy(out, p+0x180, 12);
}

static void *concurrent_solve(void *arg) {
    for (int n = 0; n < 256; ++n) {
        PeScope scope;
        assert(pe_enter(&scope, arg, PE_DECIDE, n & 1));
        assert(pe.match == fixture && pe.right[0] == 0 && pe.oop[0] == 1);
        assert((pe_u64(arg, 0x17d0) & reserved) == (UINT64_C(10) << 50));
        pe_leave(&scope);
        assert(!pe_scope);
    }
    return NULL;
}

/* Two queries may inspect the same actor while a third thread republishes
 * the role rows. Also run under TSan to check the pre-lock fast paths. */
static void concurrent_publication(void) {
    start_fixture();
    PeBoard board = pe.board;
    int slot = 1;
    while (slot < PE_XI && pe.slots[slot].ip == pe.oop[slot]) ++slot;
    assert(slot < PE_XI);
    pthread_t workers[2];
    for (int i = 0; i < 2; ++i)
        assert(!pthread_create(&workers[i], NULL, concurrent_solve, human.actor[slot]));
    Fm24TacticsRoleRecord row = {.team = 120};
    Fm24TacticsRoleStore roles = {.rows = &row, .count = 1};
    for (int n = 0; n < 64; ++n) {
        row.uid = board.uid[n % PE_XI];
        assert(pe_publish_board(human.db, &board, &roles, true));
    }
    for (int i = 0; i < 2; ++i) assert(!pthread_join(workers[i], NULL));
    restored();
}

static void movement_dependencies(void) {
    start_fixture();
    pe_original = (uintptr_t)position_solver;
    for (int side = 0; side < 2; ++side) {
        moving_team = side ? &rival : &human;
        for (int i = 1; i <= 2; ++i) {
            float point[3] = {i * 2.0f, -19.0f, 0.5f};
            memcpy(moving_team->actor[i]+0x180, point, sizeof point);
        }
        remember();
        for (int alt = 0; alt < 2; ++alt) {
            dependency_site = alt ? 0x46b7a50 : 0x46b754c;
            for (movement_phase = 0; movement_phase < 2; ++movement_phase) {
                PePtr p = moving_team->actor[1];
                PeScope decision;
                assert(pe_enter(&decision, p, PE_DECIDE, !movement_phase));
                uint32_t result[3] = {0};
                movement_calls = 0;
                pe_solve(p, xy, result, movement_phase, 0, alt ? 0x46b754c : 0x46b7a50);
                assert(movement_calls == 2 && !memcmp(result, p+0x180, 12));
                assert(pe_scope == &decision && decision.phase == !movement_phase);
                pe_leave(&decision);
                restored();
            }
        }
    }
    pe_original = (uintptr_t)test_solver;
}

/* FM can run the same fixture ahead on one thread while another
 * presents it. Reproduce the call order deterministically, including
 * the opponent being first after a switch. Neither clock is a seek. */
static void interleaved_copies(void) {
    static TestTeam copy, opponent;
    start_fixture();
    solve(rival.actor[5], 0);
    init_team(&copy, &opponent, unrelated, 120);
    init_team(&opponent, &copy, unrelated, 777);
    pe_set_ptr(copy.team, 0x50, human.db);
    pe_set_ptr(opponent.team, 0x50, rival.db);
    pe_set_ptr(unrelated, 0xcdf8, copy.team);
    PeScope scope;
    assert(!pe_enter(&scope, opponent.actor[5], PE_DECIDE, 0));
    assert(pe_enter(&scope, copy.actor[5], PE_DECIDE, 0));
    pe_leave(&scope);
    assert(pe_enter(&scope, opponent.actor[5], PE_DECIDE, 0));
    pe_leave(&scope);
    unsigned before = generations;
    for (unsigned i = 1; i <= 128; ++i) {
        put32(fixture, 0x9d8, 360 + i);
        put32(unrelated, 0x9d8, i);
        assert(pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
        assert(pe.match == fixture && pe.team == rival.team && pe.tick == 360 + i);
        assert(!pe.rewinds && pe.builds == 1);
        pe_leave(&scope);
        assert(pe_enter(&scope, copy.actor[5], PE_DECIDE, 0));
        assert(pe.match == unrelated && pe.team == copy.team && pe.tick == i);
        assert(!pe.rewinds && pe.builds == 1);
        pe_leave(&scope);
        assert(pe_enter(&scope, human.actor[5], PE_DECIDE, 0));
        assert(pe.match == fixture && pe.team == human.team && !pe.rewinds);
        pe_leave(&scope);
        assert(pe_enter(&scope, opponent.actor[5], PE_DECIDE, 0));
        assert(pe.match == unrelated && pe.team == opponent.team && !pe.rewinds);
        pe_leave(&scope);
    }
    assert(generations == before);
    /* The holiday simulator can reuse match AND both team addresses
     * for a different fixture. An AI query must still be facing our club. */
    PeStream *active = pe_active;
    uint64_t sequence = pe_sequence;
    pe_set_ptr(human.team, 0x50, other.db);
    assert(!pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
    assert(pe_active == active && pe_sequence == sequence);
    pe_set_ptr(human.team, 0x50, human.db);
    assert(pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
    pe_leave(&scope);
    /* A substitution and a seek in the copy must not invalidate the
     * other XI or make its opponent fall through to the native solver. */
    copy.actor[5][0xab8] = 0;
    copy.actor[11][0x6c4] = 5;
    put32(unrelated, 0x9d8, 80);
    assert(pe_enter(&scope, copy.actor[11], PE_DECIDE, 0));
    assert(pe.slots[5].uid == pe_uid(copy.actor[11]) && pe.rewinds == 1);
    pe_leave(&scope);
    assert(pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
    assert(pe.builds == 1 && !pe.rewinds);
    pe_leave(&scope);
    assert(pe_enter(&scope, human.actor[5], PE_DECIDE, 0));
    assert(pe.slots[5].uid == pe_uid(human.actor[5]) && pe.builds == 1);
    pe_leave(&scope);
    /* A committed edit must reach both streams. Discard all bindings
     * together at career reset, including the inactive one. */
    PeBoard board = pe.board;
    Fm24TacticsRoleRecord row = {.team = 120, .slot = 1, .uid = board.uid[0]};
    Fm24TacticsRoleStore roles = {.rows = &row, .count = 1};
    assert(pe_publish_board(human.db, &board, &roles, true));
    row.team = 0;
    /* The delayed copy must finish the old interval first. */
    assert(pe_enter(&scope, copy.actor[11], PE_DECIDE, 0));
    assert(!pe.roles.count && !pe.match_board && !pe.board_builds);
    pe_leave(&scope);
    put32(unrelated, 0x9d8, 489);
    put32(fixture, 0x9d8, 489);
    assert(pe_enter(&scope, copy.actor[11], PE_DECIDE, 0));
    assert(pe.roles.count == 1 && pe.roles.rows[0].team == 120 && pe.match_board && pe.board_builds == 1);
    pe_leave(&scope);
    assert(pe_enter(&scope, human.actor[5], PE_DECIDE, 0));
    assert(pe.roles.count == 1 && pe.roles.rows[0].team == 120 && pe.match_board && pe.board_builds == 1);
    pe_leave(&scope);
    pe_publish(NULL, NULL, NULL);
    pe_publish(human.db, &board, NULL);
    assert(!pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
    assert(!pe_enter(&scope, opponent.actor[5], PE_DECIDE, 0));
    put32(fixture, 0x9d8, 0);
    put32(unrelated, 0x9d8, 0);
}

/* At tick 3760 the first caller after a tactical change was Crawley,
 * before a single Reading lookup in the replacement match. Instant
 * Result reached that same call on an already bound stream. */
static void opponent_first_restart(void) {
    static TestTeam copy, away;
    start_fixture();
    PeScope scope;
    put32(fixture, 0x9d8, 3760);
    remember();
    assert(pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
    assert(scope.changed && ai->ready);
    PeWork expected = pe_read(rival.actor[5]);
    pe_leave(&scope);
    restored();

    init_team(&copy, &away, unrelated, 120);
    init_team(&away, &copy, unrelated, 777);
    pe_set_ptr(copy.team, 0x50, human.db);
    pe_set_ptr(away.team, 0x50, rival.db);
    put32(unrelated, 0x9d8, 3760);
    pe_set_ptr(unrelated, 0xce10, copy.team);
    pe_set_ptr(unrelated, 0xcdf8, copy.team);
    /* A stale match/team pair must not evict a live stream. */
    for (int i = 0; i < 12; ++i) pe_set_ptr(copy.actor[i], 0x1c8, fixture);
    assert(!pe_enter(&scope, away.actor[5], PE_DECIDE, 0));
    assert(pe_human_match == fixture);
    for (int i = 0; i < 12; ++i) pe_set_ptr(copy.actor[i], 0x1c8, unrelated);

    assert(pe_enter(&scope, away.actor[5], PE_DECIDE, 0));
    PeWork actual = pe_read(away.actor[5]);
    assert(scope.side == PE_AI && scope.changed && pe_equal(&expected, &actual));
    assert(pe_human_match == unrelated && player_side->team == copy.team);
    pe_leave(&scope);
    unsigned built = generations;
    assert(pe_enter(&scope, copy.actor[1], PE_DECIDE, 1));
    pe_leave(&scope);
    assert(pe_enter(&scope, away.actor[5], PE_DECIDE, 0));
    pe_leave(&scope);
    assert(generations == built);
    assert(pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
    assert(pe_human_match == fixture && ai->builds == 1);
    pe_leave(&scope);
    restored();
    memset(unrelated, 0, sizeof unrelated);
}

/* Recorded Crawley-Reading boundaries. FM may switch copies at half time,
 * then run a fresh match from tick 4 after Instant Result. */
static void settlement_from_kickoff(void) {
    start_fixture();
    PeScope scope;
    PeBoard first = pe.board;
    PeRevision *original = pe_latest;
    Fm24TacticsRoleStore bad = {.count = 1};
    assert(!pe_publish_board(human.db, &first, &bad, true));
    bad.rows = &(Fm24TacticsRoleRecord){0};
    bad.count = SIZE_MAX;
    assert(!pe_publish_board(human.db, &first, &bad, true) && pe_latest == original);
    PeBoard short_side = first;
    for (int i = 1; i <= 4; ++i) short_side.uid[i] = 0;
    assert(pe_validate_board(&short_side, true) && !pe_valid_board(&short_side));
    short_side.uid[5] = 0;
    assert(!pe_publish_board(human.db, &short_side, NULL, true) && pe_latest == original);
    PeBoard half = first;
    for (int i = 1; i < PE_XI; ++i) half.uid[i] = 5000 + (11-i);
    Fm24TacticsRoleRecord row = {.team = 120, .slot = 2, .uid = half.uid[1]};
    Fm24TacticsRoleStore roles = {.rows = &row, .count = 1};
    put32(fixture, 0x9d8, 11547); /* speculative first-half tail */
    assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
    assert(!pe_publish_board(human.db, &half, &roles, true) && pe_latest == original);
    pe_leave(&scope);
    PeBoard pending = half;
    pending.uid[2] = 123456;
    assert(pe_publish_board(human.db, &pending, &roles, true) && pe_latest->wait_xi);
    assert(pe_publish_board(human.db, &half, &roles, true));
    assert(pe_latest->previous == original);
    row.team = 0;
    assert(pe_latest->wait_xi);
    put32(fixture, 0x9d8, 11111);
    assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
    assert(!pe.match_board && !pe.roles.count);
    pe_leave(&scope);
    for (int i = 1; i < PE_XI; ++i) put32(human.person[i], 12, 5000+i);
    put32(fixture, 0x9d8, 11188);
    assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
    assert(pe.match_board && pe.roles.count == 1 && pe.roles.rows[0].team == 120);
    assert(pe.revision->from == 11188 && !pe.pending && pe.ready);
    assert(pe_frontier == 11547 && pe_latest->wait_xi && pe_latest->from == 11548);
    for (int i = 1; i < PE_XI; ++i) assert(pe.right[i] == 11u-i);
    pe_leave(&scope);

    PeBoard ten = half;
    ten.uid[3] = 0;
    assert(!pe_valid_board(&ten) && pe_publish_board(human.db, &ten, &roles, true));
    put32(human.person[8], 12, 0);
    put32(fixture, 0x9d8, 15711);
    assert(!pe_enter(&scope, human.actor[1], PE_DECIDE, 0) && !pe_scope);
    assert(pe_latest->wait_xi && pe.board.uid[3] == 5008);
    put32(human.person[8], 12, 5008);
    human.actor[8][0xab8] = 8;
    put32(fixture, 0x9d8, 15712);
    assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
    assert(pe.ready && !pe.pending && !pe.slots[8].player && pe.right[8] == 3);
    assert(pe.revision->from == 15712);
    pe_leave(&scope);
    assert(!pe_enter(&scope, human.actor[8], PE_DECIDE, 0) && !pe_scope);

    static TestTeam replay, away;
    init_team(&replay, &away, unrelated, 120);
    init_team(&away, &replay, unrelated, 777);
    pe_set_ptr(replay.team, 0x50, human.db);
    pe_set_ptr(away.team, 0x50, rival.db);
    pe_set_ptr(unrelated, 0xcdf8, replay.team);
    const unsigned ticks[] = {4, 16, 11111, 11188, 15711, 15712, 21170, 4, 11188, 15712};
    for (size_t t = 0; t < sizeof ticks/sizeof *ticks; ++t) {
        unsigned tick = ticks[t];
        const PeBoard *expected = tick < 11188 ? &first : tick < 15712 ? &half : &ten;
        for (int i = 1; i < PE_XI; ++i)
            put32(replay.person[i], 12, tick < 11188 ? first.uid[i] : 5000u+i);
        replay.actor[8][0xab8] = tick < 15712 ? 1 : 8;
        put32(unrelated, 0x9d8, tick);
        assert(pe_enter(&scope, replay.actor[1], PE_DECIDE, 0));
        assert(!memcmp(&pe.board, expected, sizeof *expected) && pe.ready);
        assert(pe.roles.count == (tick >= 11188));
        if (pe.roles.count) assert(pe.roles.rows[0].team == (tick < 15712 ? 120u : 0u));
        for (int i = 1; i < PE_XI; ++i) {
            assert(pe.right[i] == (tick < 11188 ? (unsigned)i : 11u-i));
            assert(pe.slots[i].uid == expected->uid[pe.right[i]]);
        }
        pe_leave(&scope);
        assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
        assert(!memcmp(&pe.board, &ten, sizeof ten) && !pe.slots[8].player);
        pe_leave(&scope);
    }
    pe_publish(NULL, NULL, NULL);
    assert(!pe_latest && !pe_frontier);
    put32(unrelated, 0x9d8, 0);
}

static void isolation(void) {
    start_fixture();
    /* Use a double-pivot 4-2-2-2 to exercise the two different DM roles. */
    tactic(&rival, 0, 28);
    remember();
    PeState original = *player_side;
    PeScope outer, nested;
    assert(pe_enter(&outer, rival.actor[5], PE_DECIDE, -1));
    check_oop();
    assert(!ai->ai_manager_uid && ai->builds == 1 && ai->board.team == 777);
    assert(!memcmp(ai->board.position, formation(22)->position, sizeof ai->board.position));
    assert(!strcmp(ai->states[0][5].role.key, "OPPressingDefensiveMidfielder"));
    assert(!strcmp(ai->states[0][6].role.key, "OPScreeningDefensiveMidfielder"));
    assert(fm24_phase_query(rival.actor[5], 29, NULL, 0) && !queries && ai->pi_hits == 1);
    assert(!fm24_phase_query(human.actor[5], 29, NULL, 0) && queries == 1);
    assert(!pe_enter(&nested, human.actor[5], PE_PASS, 1));
    assert(!pe_enter(&nested, other.actor[5], PE_SOLVE, 1));
    assert(pe_scope == &outer && !memcmp(&original, player_side, sizeof original));
    assert(pe_enter(&nested, rival.actor[4], PE_PASS, 1));
    assert(nested.parent == &outer && nested.root == &outer && nested.side == PE_AI);
    assert(!memcmp(rival.actor, rival_before.actor, sizeof rival.actor));
    pe_leave(&nested);
    check_oop();
    pe_leave(&outer);
    restored();
    solve(rival.actor[7], 0);
    restored();
    solve(rival.actor[0], 0);
    restored();
    assert(ai->keeper_checked == 1 && ai->checked && ai->manager_checked && ai->nested == 1);
    assert(player_side->keeper_checked == 0 && !memcmp(&original, player_side, sizeof original));
    pe_set_ptr(fixture, 0xcdf8, rival.team);
    remember();
    assert(pe_enter(&outer, rival.actor[5], PE_DECIDE, -1) && outer.phase == 1 && !outer.changed);
    assert(pe_enter(&nested, rival.actor[6], PE_TARGET, 0));
    check_oop();
    pe_leave(&nested);
    pe_leave(&outer);
    restored();
    assert(ai->builds == 1);
    assert(pe_enter(&outer, human.actor[9], PE_DECIDE, -1) && !outer.phase);
    assert(!pe_enter(&nested, rival.actor[9], PE_PRESS, -1));
    assert(pe_scope == &outer && outer.side == PE_HUMAN);
    pe_leave(&outer);
    restored();
}

static void templates(void) {
    /* Expected by IP id, grouped by defensive shape. The FM27 defaults
     * are independent of this FM24 policy, even for same-name variants. */
    static const uint8_t expected[] = {
        [2] = 2, [6] = 2,                                      /* 5-3-2 */
        [10] = 41, [41] = 41,                                  /* 5-2-1-2 */
        [25] = 30, [30] = 30, [34] = 30, [42] = 30, [60] = 30,
        [64] = 30, [66] = 30, [69] = 30,                       /* 5-1-2-2 */
        [9] = 47, [47] = 47,                                   /* 5-2-3 */
        [65] = 63,                                             /* 5-2-2-1 */
        [11] = 38, [15] = 38, [31] = 38, [35] = 38, [38] = 38,
        [56] = 38, [57] = 38, [58] = 38, [59] = 38, [61] = 38,
        [63] = 38, [67] = 38, [68] = 38,                       /* 5-4-1 */
        [3] = 3, [5] = 3, [14] = 3, [18] = 3, [20] = 3,
        [21] = 3, [51] = 3, [52] = 3,                          /* 4-4-2 */
        [7] = 22, [22] = 22, [24] = 22, [28] = 22, [62] = 22, /* 4-2-2-2 */
        [4] = 32, [19] = 32, [23] = 32, [26] = 32, [27] = 32,
        [32] = 32, [50] = 32, [53] = 32,                       /* 4-1-4-1 */
        [8] = 8, [12] = 8, [36] = 8, [39] = 8,                 /* 4-5-1 */
        [16] = 16, [29] = 16, [33] = 16, [40] = 16,
        [54] = 16, [55] = 16,                                  /* 4-4-1-1 */
    };
    const size_t count = sizeof fm27_formations / sizeof *fm27_formations;
    assert(count == 64);
    unsigned paired = 0, skipped = 0;
    for (size_t n = 0; n < count; ++n) {
        const Fm27Formation *row = &fm27_formations[n];
        assert(row->id < sizeof expected / sizeof *expected);
        unsigned target = expected[row->id];
        Fm24BriefingXI xi = {0};
        memcpy(xi.position, row->position, sizeof xi.position);
        Fm24AiTactics view;
        tactic(&rival, 0, row->id);
        remember();
        uint64_t builds = ai->builds;
        if (!target) {
            assert(row->id == 37 || (row->id >= 43 && row->id <= 46));
            assert(!briefing_resolve(0, &xi, &view));
            assert(!briefing_resolve(1120, &xi, &view));
            PeScope scope;
            assert(!pe_enter(&scope, rival.actor[5], PE_DECIDE, 0));
            assert(ai->builds == builds);
            restored();
            ++skipped;
            continue;
        }
        assert(briefing_resolve(0, &xi, &view));
        assert(briefing_shape_score(&xi, &view.in_possession) == 0);
        solve(rival.actor[5], 0);
        assert(!ai->ai_manager_uid && ai->builds == builds + 1 && pe_valid_board(&ai->board));
        assert(!memcmp(ai->board.position, formation(target)->position, sizeof ai->board.position));
        unsigned ip_dc = 0, oop_dc = 0;
        for (int i = 0; i < PE_XI; ++i) {
            ip_dc += !!(row->position[i] & PE_DC_LINE);
            oop_dc += !!(ai->oop[i] & PE_DC_LINE);
            if (row->position[i] & PE_DC_LINE) assert(ai->oop[i] == row->position[i]);
            assert(fm24_ai_position_by_mask(ai->oop[i]));
            assert(view.out_of_possession.slots[i].position == ai->oop[i]);
            assert(ai->board.uid[ai->right[i]] == pe_uid(rival.actor[i]));
            assert(!strcmp(view.out_of_possession.slots[i].role_key,
                           fm27_roles[ai->ai_roles[ai->right[i]]->role_index].key));
        }
        assert(ip_dc == oop_dc);
        if (ip_dc == 3) assert(target != 22 && formation(target)->name[0] == '5');
        if (row->id == 26 || row->id == 36) {
            /* Both outside forwards recover wide, leaving the No. 9 up. */
            assert(ai->oop[8] == 0x100 && ai->oop[9] == 0x4000 && ai->oop[10] == 0x200);
        }
        restored();
        ++paired;
    }
    assert(paired == 59 && skipped == 5);
    printf("Verified %u templates, %u OOP roles, %u unsupported shapes skipped\n",
           paired, paired * PE_XI, skipped);
    /* Custom FM24 XI with extra position flags and one position changed. */
    tactic(&rival, 0, 64);
    PePtr g = rival.manager[0];
    put32(g, PE_SLOT+8+2*0x48, 0x400010);
    put32(g, PE_SLOT+8+4*0x48, 0x200020);
    put32(g, PE_SLOT+8+8*0x48, 0x102000);
    pe_set_ptr(rival.team, 0x50, NULL);
    remember();
    solve(rival.actor[5], 0);
    assert(ai->board.team == 0 && !ai->ai_manager_uid && ai->slots[4].ip == 0x200020);
    assert(!memcmp(ai->board.position, formation(30)->position, sizeof ai->board.position));
    restored();
    /* Never take a key from the wrong phase or an illegal single-DM menu. */
    const Fm27PositionRole *role = pe_ai_role(128, "OPPressingDefensiveMidfielder", 2, 1, 1);
    assert(role && !strcmp(fm27_roles[role->role_index].key, "OPScreeningDefensiveMidfielder"));
    role = pe_ai_role(4, "Goalkeeper", 2, 2, 1);
    assert(role && !strcmp(fm27_roles[role->role_index].key, "OPHoldingFullBack"));
}

static const char *const snapshot_roles[PE_XI] = {
    "OPLineKeeper", "OPPressingFullBack", "OPStoppingCentreBack", "OPCoveringCentreBack",
    "OPFullBack", "OPDroppingDefensiveMidfielder", "OPPressingCentralMidfielder",
    "OPScreeningCentralMidfielder", "OPWinger", "OPTrackingWinger", "OPCentralOutletCentreForward",
};

static void write_snapshot(const char *path, bool mismatch) {
    FILE *file = fopen(path, "w");
    assert(file);
    fputs("{\"contract_version\":1,\"source\":\"FM27\",\"status\":\"ok\",\"fm24_team_id\":777", file);
    for (int oop_phase = 0; oop_phase <= 1; ++oop_phase) {
        const Fm27Formation *row = formation(oop_phase ? 4 : 29);
        fprintf(file, ",\"%s\":{\"formation\":\"%s\",\"slots\":[",
                oop_phase ? "out_of_possession" : "in_possession", row->name);
        for (int j = 0; j < PE_XI; ++j) {
            /* The snapshot changes two players' assignments and stores GK last. */
            int i = oop_phase ? (j+1)%PE_XI : j;
            int from = oop_phase && i >= 9 ? 19-i : i;
            fprintf(file, "%s{\"slot\":%d,\"fm24_uid\":%u,\"fm24_index\":%d,\"position_code\":\"%s\","
                    "\"role\":\"%s\",\"duty\":\"support\"}", j ? "," : "", j+1,
                    77700u + from + (mismatch && oop_phase && i == 2 ? 100 : 0), from,
                    fm24_ai_position_by_mask(row->position[i])->name,
                    oop_phase ? snapshot_roles[i] : "CentralMidfielder");
        }
        fputs("]}", file);
    }
    fputs("}", file);
    assert(!fclose(file));
}

static void manager_changes(const char *path) {
    write_snapshot(path, false);
    start_fixture();
    /* A valid, explicitly configured team file must lose to the coach.
     * The match controller at +140 stays unrelated to the db manager. */
    pe_set_ptr(rival.db, 0x80, rival.coach);
    *(uintptr_t *)rival.coach = fm_image + AI_MANAGER_VT;
    *(uintptr_t *)(rival.coach + 0x228) = fm_image + AI_PERSON_VT;
    put32(rival.coach, 0x234, 1120);
    remember();
    Fm24BriefingXI xi = {0};
    memcpy(xi.position, formation(29)->position, sizeof xi.position);
    for (int i = 0; i < PE_XI; ++i) xi.uid[i] = pe_uid(rival.actor[i]);
    Fm24AiTactics view;
    assert(briefing_family_oop(&xi) == 16 && briefing_resolve(1120, &xi, &view));
    solve(rival.actor[9], 0);
    assert(ai->ai_manager_uid == 1120 && ai->right[0] == 0 && pe_valid_board(&ai->board));
    assert(!memcmp(ai->board.position, formation(22)->position, sizeof ai->board.position));
    for (int i = 0; i < PE_XI; ++i) {
        assert(view.out_of_possession.slots[i].position == ai->oop[i]);
        assert(ai->board.uid[ai->right[i]] == xi.uid[i]);
        assert(!strcmp(ai->states[0][i].role.key, view.out_of_possession.slots[i].role_key));
    }
    restored();
    /* Substitutes and seeks inherit their assignment. */
    write_snapshot(path, true);
    unsigned saved_right[PE_XI];
    uint32_t saved_oop[PE_XI];
    memcpy(saved_right, ai->right, sizeof saved_right);
    memcpy(saved_oop, ai->oop, sizeof saved_oop);
    rival.actor[9][0xab8] = 8;
    rival.actor[11][0x6c4] = 9;
    put32(fixture, 0x9d8, 120);
    remember();
    solve(rival.actor[11], 0);
    assert(ai->slots[9].player == rival.actor[11] && ai->board.uid[ai->right[9]] == 77711);
    assert(ai->builds == 2 && ai->slot_builds == 1 && ai->ai_manager_uid == 1120);
    assert(!memcmp(saved_right, ai->right, sizeof saved_right));
    assert(!memcmp(saved_oop, ai->oop, sizeof saved_oop));
    assert(!strcmp(ai->states[0][9].role.key, view.out_of_possession.slots[9].role_key));
    restored();
    put32(fixture, 0x9d8, 10);
    remember();
    solve(rival.actor[11], 0);
    assert(ai->builds == 2 && ai->rewinds == 1 && ai->ai_manager_uid == 1120 && ai->oop[0] == 1);
    restored();
    /* A new coach alone must invalidate both phases, even in a reused object. */
    put32(rival.coach, 0x234, 884970);
    put32(fixture, 0x9d8, 11);
    remember();
    solve(rival.actor[11], 0);
    assert(ai->ai_manager_uid == 884970 && ai->manager_builds == 1 && ai->builds == 3);
    assert(!memcmp(ai->board.position, formation(4)->position, sizeof ai->board.position));
    restored();
    put32(rival.coach, 0x234, 99999999);
    put32(fixture, 0x9d8, 12);
    remember();
    solve(rival.actor[11], 0);
    assert(ai->ai_manager_uid == 99999999 && ai->builds == 4);
    assert(!memcmp(ai->board.position, formation(16)->position, sizeof ai->board.position));
    restored();
    pe_set_ptr(rival.db, 0x80, NULL);
    tactic(&rival, 1, 64);
    remember();
    solve(rival.actor[11], 0);
    assert(!ai->ai_manager_uid && ai->manager_builds == 3 && ai->builds == 5);
    assert(!memcmp(ai->board.position, formation(30)->position, sizeof ai->board.position));
    restored();
    tactic(&rival, 1, 22);
    rival.manager[1][0x1439] = 6;
    remember();
    solve(rival.actor[11], 0);
    assert(ai->header_builds == 1 && ai->builds == 6);
    assert(!memcmp(ai->board.position, formation(22)->position, sizeof ai->board.position));
    restored();
    rival.manager[1][0x1439] = 5;
    remember();
    solve(rival.actor[11], 0);
    assert(ai->header_builds == 2 && ai->builds == 7);
    restored();
    /* The old AI is ineligible as soon as the human changes fixtures. */
    for (int i = 0; i < 12; ++i) pe_set_ptr(human.actor[i], 0x1c8, unrelated);
    PeScope outer;
    assert(pe_enter(&outer, human.actor[6], PE_DECIDE, 1));
    pe_leave(&outer);
    assert(!ai->bound && !ai->match && pe_human_match == unrelated);
    assert(!pe_enter(&outer, rival.actor[11], PE_DECIDE, 0));
    start_fixture();
    solve(rival.actor[5], 0);
    assert(!ai->ai_manager_uid && !memcmp(ai->board.position, formation(16)->position, sizeof ai->board.position));
    restored();
    assert(!unlink(path));
}

/* Cambridge v Reading. Recreate the recorded masks and squad changes
 * with synthetic identities, including different DB objects on reload. */
enum { REPORT_DAY = (2027u << 16) | 327, SUB_TICK = 21778, WINNER = 23468 };
static const unsigned goals[] = {1945, 3498, 13032, 21545, WINNER};
static const uint32_t report_ip[] = {
    1,4,0x200010,0x100010,8,128,0x200400,0x100400,2048,4096,0x102000
};
static TestTeam replay_home, replay_away;
typedef struct {
    unsigned right[PE_XI];
    uint32_t oop[PE_XI], ai_manager_uid;
    PeSnapshot states[2][PE_XI];
} GoalState;
static GoalState goal_states[5][2];

static void report_teams(TestTeam *home, TestTeam *away, PePtr m, uint32_t day) {
    static _Alignas(16) unsigned char payload[2][24], result[2][0x50];
    unsigned n = m == unrelated;
    memset(m, 0, sizeof fixture);
    init_team(home, away, m, 777);
    init_team(away, home, m, 120);
    put32(m, 0x18, 0x5dc2d65b);
    pe_set_ptr(m, 0x920, payload[n]);
    pe_set_ptr(payload[n], 16, result[n]);
    pe_set_ptr(result[n], 0, (PePtr)(fm_image + 0x5222090));
    pe_set_ptr(result[n], 8, home->db);
    pe_set_ptr(result[n], 16, away->db);
    put32(result[n], 0x4c, day);
    pe_set_ptr(m, 0xcdf8, away->team);
    pe_set_ptr(m, 0xce10, away->team);
    pe_set_ptr(home->db, 0x80, home->coach);
    *(uintptr_t *)home->coach = fm_image + AI_MANAGER_VT;
    *(uintptr_t *)(home->coach + 0x228) = fm_image + AI_PERSON_VT;
}

static void report_xi(TestTeam *away, bool late, uint32_t xi[PE_XI]) {
    static const unsigned in[] = {[9]=15, [10]=13, [8]=11, [7]=12, [4]=17};
    for (int i = 0; i < PE_XI; ++i) {
        xi[i] = 12000 + (late && in[i] ? in[i] : (unsigned)i);
        put32(away->person[i], 12, xi[i]);
        unsigned slot = late && (i == 1 || i == 4) ? 5-i : i;
        put32(away->manager[0], PE_SLOT + 0x48*i + 8, report_ip[slot]);
    }
}

static Fm24TacticsRoleRecord report_role(unsigned i, unsigned phase, uint32_t pos, uint32_t uid) {
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(phase ? FM24_ROLE_RIGHT_PITCH :
                                                       FM24_ROLE_LEFT_PITCH, pos, 2, phase ? 2 : 1);
    assert(menu.count);
    const Fm27Role *r = &fm27_roles[menu.rows[0]->role_index];
    return (Fm24TacticsRoleRecord){.career=220992, .team=120, .slot=i+1, .phase=phase,
        .position=pos, .uid=uid, .role_id=r->role_id, .role_mask=r->role_mask};
}

static void report_goal(unsigned goal, bool playback) {
    TestTeam *away = playback ? &replay_away : &human, *home = playback ? &replay_home : &rival;
    PePtr m = playback ? unrelated : fixture;
    uint32_t xi[PE_XI];
    report_xi(away, goals[goal] >= SUB_TICK, xi);
    put32(m, 0x9d8, goals[goal]);
    /* A later career coach must not rewrite the historical AI binding. */
    put32(home->coach, 0x234, playback ? 99999999 : goal < 2 ? 1120 : 884970);
    home->manager[0][0x1439] = goal < 3 ? 4 : 5;
    put32(home->person[9], 12, goal < 3 ? 77709 : 77711);
    human_before = *away;
    rival_before = *home;
    memcpy(fixture_before, m, sizeof fixture);
    for (int k = 0; k < 2; ++k) {
        int side = playback ? 1-k : k;  /* replay may enter on the AI */
        TestTeam *t = side ? home : away;
        PeScope scope;
        assert(pe_enter_at(&scope, t->actor[2], PE_SOLVE, 0, true));
        assert(pe.bound && pe.ready && pe.right[0] == 0 && pe.oop[0] == 1);
        GoalState *expected = &goal_states[goal][side];
        if (!playback) {
            memcpy(expected->right, pe.right, sizeof pe.right);
            memcpy(expected->oop, pe.oop, sizeof pe.oop);
            expected->ai_manager_uid = pe.ai_manager_uid;
            memcpy(expected->states, pe.states, sizeof pe.states);
        }
        assert(!!pe_active->replay == playback);
        assert(!memcmp(pe.right, expected->right, sizeof pe.right));
        assert(!memcmp(pe.oop, expected->oop, sizeof pe.oop));
        assert(pe.ai_manager_uid == expected->ai_manager_uid);
        for (int i = 0; i < PE_XI; ++i) {
            assert(pe.board.uid[pe.right[i]] == pe_uid(t->actor[i]));
            assert(pe.states[0][i].source_role);
            assert((pe_u64(t->actor[i],0x17d0) & reserved) == (UINT64_C(10) << 50));
            for (int ph = 0; ph < 2; ++ph) {
                PeSnapshot *v = &pe.states[ph][i], *w = &expected->states[ph][i];
                assert(v->source_role == w->source_role && v->pi == w->pi && v->manual == w->manual);
                assert(pe_equal(&v->work, &w->work));
                assert(v->target == w->target && !memcmp(v->d, w->d, sizeof v->d));
                assert(v->role.key == w->role.key);
            }
        }
        if (!side && goal == 4) {
            assert(pe.match_board && pe.revision->from == SUB_TICK);
            assert(pe.states[1][4].role.key && !strcmp(pe.states[1][4].role.key, "FullBack"));
        }
        if (playback) assert(!pe_frontier && !pe_latest->previous && !pe_latest->from);
        pe_leave(&scope);
        assert(!memcmp(away, &human_before, sizeof *away));
        assert(!memcmp(home, &rival_before, sizeof *home));
        assert(!memcmp(fixture_before, m, sizeof fixture));
    }
}

static void *report_reader(void *actor) {
    for (int n = 0; n < 128; ++n) {
        PeScope scope;
        assert(pe_enter(&scope, actor, PE_DECIDE, 0));
        assert(pe_active->replay && pe.revision->from == SUB_TICK);
        assert(pe_frontier == 500 && pe_latest->wait_xi && pe_latest->from == 501);
        assert(!memcmp(pe.oop, goal_states[4][0].oop, sizeof pe.oop));
        pe_leave(&scope);
    }
    return NULL;
}

static bool report_cached(unsigned day) {
    bool cached = false;
    pthread_mutex_lock(&pe_lock);
    for (int i = 0; i < PE_HISTORY; ++i)
        if (pe_history[i].key.day == day) {
            assert(pe_history[i].latest && !pe_history[i].latest->wait_xi);
            cached = true;
        }
    pthread_mutex_unlock(&pe_lock);
    return cached;
}

/* No in-memory history survives a restart. Compare the inputs seen by
 * the solver on a clean load and on a later calendar day. In particular
 * a cold miss cannot substitute a "native only" solve for the whole game. */
static void cold_report(void) {
    PeBoard board = {.career=220992, .team=120, .position={
        1,4,0x200010,0x100010,8,0x200080,0x202000,0x100080,256,512,0x102000}};
    uint32_t xi[PE_XI];
    for (unsigned pass = 0; pass < 2; ++pass) {
        pe_dispose_histories();
        assert(!report_cached(REPORT_DAY));
        put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+pass);
        report_teams(&rival, &human, fixture, REPORT_DAY);
        report_xi(&human, false, board.uid);
        pe_publish(human.db, &board, NULL);
        PeScope scope;
        if (pass) {
            /* With no history, five unknown players must still fail the
             * same direct-seek guard as the original career publication. */
            report_xi(&human, true, xi);
            put32(fixture, 0x9d8, WINNER);
            assert(!pe_enter(&scope, human.actor[2], PE_SOLVE, 0));
            assert(!pe_frontier && !pe_live.key.career);
        }
        const unsigned order[] = {0,1,2,3,4,2,4};
        for (size_t n = 0; n < sizeof order/sizeof *order; ++n) {
            unsigned goal = order[n];
            report_xi(&human, goal == 4, xi);
            put32(fixture, 0x9d8, goals[goal]);
            remember();
            for (int k = 0; k < 2; ++k) {
                int side = pass ? 1-k : k;
                TestTeam *t = side ? &rival : &human;
                assert(pe_enter_at(&scope, t->actor[2], PE_SOLVE, 0, true));
                assert(pe.ready && pe.bound && scope.changed && !pe_active->replay);
                GoalState *ref = &goal_states[goal][side];
                if (!pass && n < 5) {
                    memcpy(ref->right, pe.right, sizeof ref->right);
                    memcpy(ref->oop, pe.oop, sizeof ref->oop);
                    memcpy(ref->states, pe.states, sizeof ref->states);
                }
                assert(!memcmp(ref->right, pe.right, sizeof pe.right));
                assert(!memcmp(ref->oop, pe.oop, sizeof pe.oop));
                for (int ph = 0; ph < 2; ++ph) for (int i = 0; i < PE_XI; ++i) {
                    PeSnapshot *a = &ref->states[ph][i], *b = &pe.states[ph][i];
                    assert(pe_equal(&a->work, &b->work) && !memcmp(a->d, b->d, sizeof a->d));
                    assert(a->pi == b->pi && a->source_role == b->source_role &&
                           a->manual == b->manual && a->target == b->target);
                }
                if (pass) {
                    assert(pe_active->baseline && !pe_frontier && !pe_live.key.career);
                    assert(!pe_live.opponent && !pe_latest->previous && !pe_latest->wait_xi);
                    assert(!pe_latest->from && !pe.match_board);
                }
                pe_leave(&scope);
                restored();
            }
        }
        engine_reset_board();
        assert(report_cached(REPORT_DAY) == !pass);
    }
    put32((PePtr)fm_image, 0x528cc28, 0);
}

static PeBoard report_live(PeBoard *changed) {
    PeBoard first = {.career=220992, .team=120, .position={
        1,4,0x200010,0x100010,8,0x200080,0x202000,0x100080,256,512,0x102000}};
    Fm24TacticsRoleStore roles = {0};
    uint32_t starters[PE_XI], late[PE_XI];
    report_teams(&rival, &human, fixture, REPORT_DAY);
    report_xi(&human, false, starters);
    memcpy(first.uid, starters, sizeof starters);
    first.uid[2] = starters[3];
    first.uid[3] = starters[2];
    for (int i = 0; i < PE_XI; ++i)
        assert(fm24_tactics_role_put(&roles, report_role(i, 1, first.position[i], 0)));
    pe_publish(human.db, &first, &roles);
    put32(rival.coach, 0x234, 1120);
    PeScope kickoff;
    assert(pe_enter(&kickoff, human.actor[2], PE_SOLVE, 0) && !pe.tick);
    pe_leave(&kickoff);
    assert(pe_enter(&kickoff, rival.actor[2], PE_SOLVE, 0) && !pe.tick);
    pe_leave(&kickoff);
    for (unsigned i = 0; i < 4; ++i) report_goal(i, false);
    report_xi(&human, true, late);
    PeBoard last = first;
    ImPairs pairs = {0};
    assert(im_lineup(starters, late, first.uid, last.uid, &pairs));
    Fm24TacticsRoleRecord row = report_role(4, 0, report_ip[1], starters[4]);
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH, row.position, 2, 1);
    uint64_t choices = fm24_tactics_instruction_choices(&menu.rows[0]->instructions);
    assert(choices);
    row.instructions = choices & -choices;
    assert(fm24_tactics_role_put(&roles, row) && im_inherit_slot(&roles, row, starters, late));
    assert(pe_publish_board(human.db, &last, &roles, true));
    fm24_tactics_role_dispose(&roles);
    PeScope scope;
    /* Even an exact XI match behind the frontier cannot confirm a draft. */
    report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY);
    pe_set_ptr(replay_away.team, 0x50, human.db);
    report_xi(&replay_away, true, late);
    put32(unrelated, 0x9d8, goals[2]);
    assert(!pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
    assert(pe_latest->wait_xi && pe_latest->from == goals[3]+1 && pe_frontier == goals[3]);
    put32(fixture, 0x9d8, SUB_TICK);
    assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
    pe_leave(&scope);
    report_goal(4, false);
    assert(goal_states[4][0].states[1][4].manual == row.instructions);
    if (changed) *changed = last;
    else {
        assert(pe_publish_board(human.db, &first, NULL, true));
        assert(pe_latest->wait_xi && pe_latest->from == WINNER+1);
    }
    engine_reset_board();
    assert(!pe_latest && !pe_frontier);
    return first;
}

static void report_replay(void) {
    PeBoard last, first = report_live(&last);
    uint32_t starters[PE_XI], late[PE_XI];
    PeScope scope;
    Fm24TacticsRoleRecord row = report_role(4, 0, report_ip[1], 0);
    put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+1);
    for (unsigned pass = 0; pass < 2; ++pass) {
        report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY | 0x400);
        pe_publish(replay_away.db, &first, NULL);
        if (!pass) report_goal(4, true);
        else for (unsigned i = 0; i < 5; ++i) report_goal(i, true);
        report_goal(2, true);
        report_goal(4, true);
        /* At the boundary the XI may be installed one player at a time.
         * No archived AI or late board until the correct XI is present. */
        report_xi(&replay_away, false, starters);
        put32(unrelated, 0x9d8, SUB_TICK-1);
        assert(pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
        assert(!pe_active->baseline && !pe.match_board && !pe.revision->from);
        pe_leave(&scope);
        put32(unrelated, 0x9d8, SUB_TICK);
        assert(pe_enter(&scope, replay_home.actor[2], PE_DECIDE, 0));
        assert(pe_active->baseline && !pe.ai_revision && !pe_frontier);
        pe_leave(&scope);
        report_xi(&replay_away, true, late);
        assert(pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
        assert(!pe_active->baseline && pe.match_board && pe.revision->from == SUB_TICK);
        pe_leave(&scope);
        report_goal(4, true);
        engine_reset_board();
    }
    /* A different seed, career or missing seed must miss even with
     * identical XIs. A miss still projects the loaded career tactic. */
    for (int k = 0; k < 3; ++k) {
        PeBoard other_board = first;
        report_teams(&rival, &human, fixture, REPORT_DAY);
        if (k == 1) ++other_board.career;
        else put32(fixture, 0x18, k == 0 ? 12345 : 0);
        pe_publish(human.db, &other_board, NULL);
        put32(fixture, 0x9d8, goals[0]);
        assert(pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
        assert(pe_active->baseline && !pe_active->replay && !pe_frontier && !pe_live.key.career);
        assert(pe.revision == pe_latest && pe.ready && !pe.match_board && scope.changed);
        pe_leave(&scope);
        engine_reset_board();
    }
    /* The same clubs and XI on a different date are not a replay. */
    report_teams(&rival, &human, fixture, REPORT_DAY+1);
    report_xi(&human, true, late);
    pe_publish(human.db, &first, NULL);
    put32(fixture, 0x9d8, WINNER);
    assert(!pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
    engine_reset_board();
    assert(!report_cached(REPORT_DAY+1));
    /* With an active later fixture, a replay's matching XI must not
     * acknowledge the actual pending substitution (even at higher ticks). */
    put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+2);
    report_teams(&rival, &human, fixture, REPORT_DAY+2);
    report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY);
    pe_set_ptr(replay_away.team, 0x50, human.db);
    report_xi(&human, false, starters);
    report_xi(&replay_away, true, late);
    put32(unrelated, 0x9d8, WINNER);
    put32(fixture, 0x9d8, 500);
    pe_publish(human.db, &first, NULL);
    assert(pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
    pe_leave(&scope);
    assert(pe_publish_board(human.db, &last, NULL, true));
    /* First miss the LRU on a different seed. The other fixture's
     * current draft must neither be activated nor exposed to this XI. */
    put32(unrelated, 0x18, 12345);
    assert(!pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
    assert(pe_latest->wait_xi && pe_latest->from == 501 && pe_frontier == 500);
    report_xi(&replay_away, false, starters);
    put32(unrelated, 0x9d8, goals[0]);
    assert(pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
    assert(pe_active->baseline && !pe_active->replay && pe.revision == pe_latest->previous);
    assert(!pe.match_board && pe_frontier == 500 && pe_latest->wait_xi);
    pe_leave(&scope);
    put32(unrelated, 0x18, 0x5dc2d65b);
    put32(unrelated, 0x9d8, WINNER);
    report_xi(&replay_away, true, late);
    pthread_t readers[2];
    for (int i = 0; i < 2; ++i)
        assert(!pthread_create(&readers[i], NULL, report_reader, replay_away.actor[2]));
    for (int i = 0; i < 32; ++i) {
        row.uid = 30000 + i;
        Fm24TacticsRoleStore edit = {.rows=&row, .count=1};
        assert(pe_publish_board(human.db, &last, &edit, true));
    }
    for (int i = 0; i < 2; ++i) assert(!pthread_join(readers[i], NULL));
    engine_reset_board();
    assert(report_cached(REPORT_DAY+2));
    /* Fill the LRU, refresh the oldest fixture, then evict its neighbour. */
    for (int i = 3; i <= PE_HISTORY; ++i) {
        put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+i);
        report_teams(&rival, &human, fixture, REPORT_DAY+i);
        pe_publish(human.db, &first, NULL);
        put32(fixture, 0x9d8, 4);
        assert(pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
        pe_leave(&scope);
        engine_reset_board();
    }
    assert(report_cached(REPORT_DAY) && report_cached(REPORT_DAY+2));
    report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY);
    pe_publish(replay_away.db, &first, NULL);
    report_goal(4, true);
    engine_reset_board();
    put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+PE_HISTORY+1);
    report_teams(&rival, &human, fixture, REPORT_DAY+PE_HISTORY+1);
    pe_publish(human.db, &first, NULL);
    put32(fixture, 0x9d8, 4);
    assert(pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
    pe_leave(&scope);
    engine_reset_board();
    assert(report_cached(REPORT_DAY) && !report_cached(REPORT_DAY+2));
    /* Rotate without a UI reset and then play the old report on a
     * different stream while the new live fixture remains active. */
    for (int i = 2; i <= 3; ++i) {
        put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+PE_HISTORY+i);
        report_teams(&rival, &human, fixture, REPORT_DAY+PE_HISTORY+i);
        if (i == 2) pe_publish(human.db, &first, NULL);
        put32(fixture, 0x9d8, i == 2 ? 800 : 20);
        assert(pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
        assert(pe_frontier == pe.tick);
        pe_leave(&scope);
    }
    assert(report_cached(REPORT_DAY+PE_HISTORY+2));
    report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY+PE_HISTORY+2);
    pe_set_ptr(replay_away.team, 0x50, human.db);
    put32(unrelated, 0x9d8, 800);
    assert(pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
    assert(pe_active->replay && pe_frontier == 20);
    pe_leave(&scope);
    engine_reset_board();
    /* Force the original full history out, including both AI changes. */
    for (int i = 4; i < PE_HISTORY+4; ++i) {
        put32((PePtr)fm_image, 0x528cc28, REPORT_DAY-i);
        report_teams(&rival, &human, fixture, REPORT_DAY-i);
        pe_publish(human.db, &first, NULL);
        put32(fixture, 0x9d8, 8);
        assert(pe_enter(&scope, human.actor[2], PE_DECIDE, 0));
        pe_leave(&scope);
        engine_reset_board();
    }
    assert(!report_cached(REPORT_DAY));
    put32((PePtr)fm_image, 0x528cc28, 0);
}

/* Model a fresh process without retaining any engine or archive objects.
 * goal_states holds only the test oracle. Disk tests never use the game HOME. */
static void report_restart(const char *path) {
    pe_dispose_histories();
    assert(!pe_latest && !pe_frontier && !report_cached(REPORT_DAY));
    pe_replay_load(path);
}

static void report_eviction(int dir) {
    PeDiskEntry files[PE_HISTORY+1];
    /* Use sparse fixtures with a deterministic publication time. */
    for (int pass = 0; pass < 2; ++pass) {
        int expected = pass ? PE_DIRECTORY_LIMIT / PE_FILE_LIMIT : PE_HISTORY;
        for (int i = 1; i <= expected+3; ++i) {
            char name[PE_FILE_NAME];
            pe_file_name(&(PeFileHeader){.career=(uint32_t)i}, name);
            int fd = openat(dir, name, O_CREAT | O_EXCL | O_WRONLY, 0600);
            struct timespec times[2] = {{i,0}, {i,0}};
            assert(fd >= 0 && !ftruncate(fd, pass ? PE_FILE_LIMIT : 256));
            assert(!futimens(fd, times) && !close(fd));
        }
        assert(pe_file_list(dir, files, true) == (size_t)expected);
        assert(pe_file_list(dir, files, false) == (size_t)expected);
        for (int i = 1; i <= expected+3; ++i) {
            char name[PE_FILE_NAME];
            pe_file_name(&(PeFileHeader){.career=(uint32_t)i}, name);
            if (i <= 3) assert(unlinkat(dir, name, 0) && errno == ENOENT);
            else assert(!unlinkat(dir, name, 0));
        }
    }
}

static void *report_preload(void *path) {
    pe_replay_load(path);
    return NULL;
}

static void report_persistence(const char *directory) {
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/replays", directory);
    report_restart(path);
    assert(pe_crc("123456789", 9) == 0xcbf43926);
    put32((PePtr)fm_image, 0x528cc28, REPORT_DAY);
    PeBoard first = report_live(NULL);
    int dir = open(path, O_RDONLY | O_DIRECTORY);
    PeDiskEntry files[PE_HISTORY+1];
    assert(dir >= 0 && pe_file_list(dir, files, false) == 1);
    const char *name = files[0].name;
    size_t size = files[0].length;
    int fd = openat(dir, name, O_RDWR);
    unsigned char *original = malloc(size), *copy = malloc(size);
    assert(original && copy && fd >= 0 && read(fd, original, size) == (ssize_t)size);
    PeFileHeader header;
    memcpy(&header, original, sizeof header);
    assert(header.humans == 2 && header.opponents == 2 && header.length == size);
    assert(size < 8192 && header.kickoff == pe_crc(first.uid, sizeof first.uid));
    printf("Replay file %zu bytes, %u human and %u AI revisions\n", size, header.humans, header.opponents);
    put32((PePtr)fm_image, 0x528cc28, REPORT_DAY+1);
    for (int pass = 0; pass < 3; ++pass) {
        if (!pass) {
            /* An overlapping career load and UI refresh can only register
             * one immutable history, without replacing borrowed revisions. */
            pe_dispose_histories();
            pthread_t loads[3];
            for (int j = 0; j < 3; ++j)
                assert(!pthread_create(&loads[j], NULL, report_preload, path));
            for (int j = 0; j < 3; ++j) assert(!pthread_join(loads[j], NULL));
            pthread_mutex_lock(&pe_lock);
            unsigned matches = 0;
            for (int j = 0; j < PE_HISTORY; ++j) matches += pe_history[j].key.day == REPORT_DAY;
            pthread_mutex_unlock(&pe_lock);
            assert(matches == 1);
        } else report_restart(path);
        assert(report_cached(REPORT_DAY));
        report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY);
        PeBoard current = first;
        /* The current career squad is not the historical starting XI. */
        current.uid[3] += 500;
        current.uid[4] += 500;
        pe_publish(replay_away.db, &current, NULL);
        if (pass == 1) for (int i = 0; i < 5; ++i) report_goal(i, true);
        else report_goal(4, true);
        if (pass == 2) { report_goal(2, true); report_goal(4, true); }
        assert(!pe_frontier && !pe_live.key.career && !pe_live.opponent);
        engine_reset_board();
        assert(pe_file_list(dir, files, false) == 1);
        assert(pread(fd, copy, size, 0) == (ssize_t)size && !memcmp(copy, original, size));
    }
    /* Atomic no-replace also protects a file published by another process
     * after preloading. The candidate deliberately has a different body. */
    PePending *conflict = calloc(1, offsetof(PePending, header)+size);
    assert(conflict);
    conflict->header = header;
    pe_write_history(dir, conflict);
    free(conflict);
    struct stat before, after;
    assert(!fstat(fd, &before) && !fstatat(dir, name, &after, 0) && before.st_ino == after.st_ino);
    /* Include invalid decoded data with a correct checksum, not just short reads. */
    for (int test = 0; test < 8; ++test) {
        memcpy(copy, original, size);
        PeFileHeader *h = (PeFileHeader *)copy;
        size_t length = size;
        switch (test) {
            case 0: ++h->version; break;
            case 1: ++h->catalog; break;
            case 2: --length; break;
            case 3: ++h->length; break;
            case 4: copy[size-1] ^= 1; break;
            case 5: put32(copy, sizeof header + offsetof(PeFileBoard, count), UINT32_MAX); break;
            case 6: put32(copy, size-sizeof(PeFileAi)+offsetof(PeFileAi, right), PE_XI); break;
            case 7: copy[size-1] ^= 1; break;
        }
        if (test != 4) h->crc = pe_crc(copy+4, length-4);
        assert(!ftruncate(fd, 0) && pwrite(fd, copy, length, 0) == (ssize_t)length);
        report_restart(path);
        assert(!report_cached(REPORT_DAY));
        report_teams(&replay_home, &replay_away, unrelated, REPORT_DAY);
        pe_publish(replay_away.db, &first, NULL);
        uint32_t xi[PE_XI];
        report_xi(&replay_away, false, xi);
        put32(unrelated, 0x9d8, goals[0]);
        PeScope scope;
        assert(pe_enter(&scope, replay_away.actor[1], PE_SOLVE, 0) && pe_active->baseline);
        assert(!pe_frontier && !pe_live.key.career);
        pe_leave(&scope);
        report_xi(&replay_away, true, xi);
        engine_reset_board();
        pe_publish(replay_away.db, &first, NULL);
        put32(unrelated, 0x9d8, WINNER);
        assert(!pe_enter(&scope, replay_away.actor[1], PE_SOLVE, 0));
        engine_reset_board();
    }
    assert(pwrite(fd, original, size, 0) == (ssize_t)size && !close(fd));
    /* Two plausible kickoffs with the same fixture key must not be guessed. */
    PeFileHeader other = header;
    other.kickoff++;
    char alternate[PE_FILE_NAME];
    pe_file_name(&other, alternate);
    assert(!linkat(dir, name, dir, alternate, 0));
    report_restart(path);
    assert(!report_cached(REPORT_DAY));
    assert(!unlinkat(dir, alternate, 0) && !unlinkat(dir, name, 0));
    free(original);
    free(copy);
    report_eviction(dir);
    /* With no in-match change, only a registered live session can create
     * a history. A same-day cold replay has identical teams and clock. */
    for (int live = 0; live < 2; ++live) {
        report_restart(path);
        put32((PePtr)fm_image, 0x528cc28, REPORT_DAY);
        report_teams(&rival, &human, fixture, REPORT_DAY);
        uint32_t xi[PE_XI];
        report_xi(&human, false, xi);
        _Alignas(8) unsigned char registry[0x30] = {0}, session[0xe0] = {0};
        PePtr sessions[] = {session};
        pe_set_ptr((PePtr)fm_image, 0x526b5e0, live ? registry : NULL);
        pe_set_ptr(registry, 8, (PePtr)sessions);
        pe_set_ptr(registry, 16, (PePtr)(sessions+1));
        pe_set_ptr(session, 0, (PePtr)(fm_image+0x4f560f8));
        pe_set_ptr(session, 0x40, fixture);
        pe_publish(human.db, &first, NULL);
        PeScope scope;
        put32(fixture, 0x9d8, goals[0]);
        assert(pe_enter(&scope, human.actor[2], PE_SOLVE, 0));
        pe_leave(&scope);
        assert(pe_enter(&scope, rival.actor[2], PE_SOLVE, 0));
        pe_leave(&scope);
        pe_set_ptr((PePtr)fm_image, 0x526b5e0, NULL);
        engine_reset_board();
        assert(pe_file_list(dir, files, false) == (size_t)live);
        if (live) assert(!unlinkat(dir, files[0].name, 0));
    }
    assert(!close(dir) && !rmdir(path));
    pe_dispose_histories();
    put32((PePtr)fm_image, 0x528cc28, 0);
}

static void check_log(void) {
    pe_summary();
    rewind(pe_log);
    char line[1024];
    unsigned human_build = 0, ai_build = 0, human_summary = 0, ai_summary = 0, ai_slots = 0, roles = 0;
    bool guardiola = false, flick = false, fallback = false;
    while (fgets(line, sizeof line, pe_log)) {
        if (strstr(line, "side=ai bound ")) {
            guardiola |= !!strstr(line, " source=manager:1120 ip=4-2-3-1 oop=4-2-2-2");
            flick |= !!strstr(line, " source=manager:884970 ip=4-2-3-1 oop=4-1-2-2-1");
            fallback |= !!strstr(line, " source=template ip=4-2-3-1 oop=4-4-1-1");
            assert(!strstr(line, "snapshot") && !strstr(line, "manager:99999999"));
        }
        assert(!strstr(line, "build_failed") && !strstr(line, "native fallback"));
        if (!strncmp(line, "build ", 6)) {
            assert(strstr(line, "side=human"));
            ++human_build;
        } else if (!strncmp(line, "slot ", 5) || !strncmp(line, "state ", 6)) {
            assert(strstr(line, "side=human"));
        } else if (!strncmp(line, "side=ai build ", 14)) ++ai_build;
        else if (!strncmp(line, "side=ai slot ", 13)) ++ai_slots;
        else if (!strncmp(line, "side=ai state ", 14) && strstr(line, " oop ")) {
            assert(!strstr(line, " native ") && strstr(line, " source_role="));
            ++roles;
        } else if (!strncmp(line, "summary ", 8)) {
            assert(!strncmp(line, "summary ip=", 11) && strstr(line, " errors=0 ") && !strstr(line, "side=ai"));
            ++human_summary;
        } else if (!strncmp(line, "side=ai summary ", 16)) {
            assert(strstr(line, " errors=0 "));
            ++ai_summary;
        }
    }
    assert(guardiola && flick && fallback);
    assert(human_summary && ai_summary && human_build && ai_build >= 64);
    assert(roles == ai_slots && roles == PE_XI * ai_build);
    assert(generations == 2*(human_build + ai_build));
}

/* Exercise every stored pair through the actual engine binding. When
 * both IPs coincide the primary pair wins, even if the OOPs differ. */
static void all_preferences(void) {
    PeState state = {0};
    PeSlot slots[PE_XI] = {0};
    const size_t count = sizeof staff_index / sizeof *staff_index;
    for (size_t k = 0; k < count; ++k) {
        const StaffEntry *entry = &staff_index[k];
        for (int pair = 0; pair <= 2; pair += 2) {
            const Fm27Formation *ip = formation(entry->ids[pair]);
            unsigned target = entry->ids[entry->ids[0] == entry->ids[pair] ? 1 : 3];
            for (int i = 0; i < PE_XI; ++i) {
                slots[i].uid = 200 + i;
                slots[i].ip = ip->position[i];
            }
            assert(pe_ai_bind(&state, slots, 777, entry->uid));
            assert(pe_valid_board(&state.board) && state.right[0] == 0 && state.oop[0] == 1);
            assert(!memcmp(state.board.position, formation(target)->position, sizeof state.board.position));
            for (int i = 0; i < PE_XI; ++i) {
                assert(state.board.uid[state.right[i]] == slots[i].uid);
                assert(state.ai_roles[state.right[i]]);
            }
        }
    }
    printf("Verified %zu permanent managers, %zu primary/secondary bindings\n", count, 2 * count);
}

int main(void) {
    unsigned char *image = calloc(1, 0x5400000);
    assert(image);
    fm_image = (uintptr_t)image;
    *(ptrdiff_t *)(image + AI_MANAGER_VT - 32) = 0x228;
    char directory[] = "./fm24-pe-ai-test.XXXXXX", path[256];
    assert(mkdtemp(directory));
    assert(!unsetenv("FMPRO_AI_TACTICS_DIR"));
    assert(!setenv("FMPRO_ROOT", "/dev/null", 1));
    snprintf(path, sizeof path, "%s/team_777.json", directory);
    pe_enabled = true;
    pe_original = (uintptr_t)test_solver;
    pe_query_original = (uintptr_t)native_query;
    pe_native = (PeNative){test_generate, test_convert, test_allowed, test_decode};
    pe_log = tmpfile();
    assert(pe_log);
    concurrent_publication();
    movement_dependencies();
    interleaved_copies();
    opponent_first_restart();
    settlement_from_kickoff();
    isolation();
    templates();
    assert(!setenv("FMPRO_AI_TACTICS_DIR", directory, 1));
    manager_changes(path);
    pe_publish(NULL, NULL, NULL);
    assert(!pe_human_match && !ai->bound && !player_side->bound);
    check_log();
    assert(!fclose(pe_log));
    pe_log = NULL;
    cold_report();
    report_replay();
    char absolute[PATH_MAX];
    assert(realpath(directory, absolute));
    report_persistence(absolute);
    all_preferences();
    assert(!rmdir(directory));
    free(image);
    puts("FM24 phase AI tests passed");
    return 0;
}
