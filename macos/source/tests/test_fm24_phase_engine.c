#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "../host/fm24/fm24_phase_engine.h"
#include "../host/fm24/fm24_phase_inmatch.h"
#include <assert.h>

static _Alignas(16) unsigned char actors[14][PE_ACTOR_SIZE], saved[sizeof actors];
static _Alignas(16) unsigned char people[14][16], team[0x580], manager[0x2340], match[0xe5c0], db[16];
static const uint32_t ip[] = {1,4,0x200010,0x100010,8,0x200400,128,0x100400,2048,16384,4096};
static const uint32_t oop[] = {1,4,0x200010,8,0x100010,0x200080,0x100080,0x102000,256,0x202000,512};
static PeBoard right;
static int calls, nesting;
static bool expect_swap;
static float ref[2] = {3, 5}, out[2];

static void ptr(PePtr p, int at, PePtr value) { memcpy(p + at, &value, sizeof value); }
static void word(PePtr p, int at, uint32_t value) { memcpy(p + at, &value, sizeof value); }

static void native(PePtr p, const void *r, void *o, uint32_t phase, uint32_t sel) {
    ++calls;
    assert(r == ref && o == out && sel == 17);
    for (int i = 0; i < 14; ++i) {
        PePtr a = actors[i];
        int s = a[0x6c4];
        PePtr before = saved + sizeof actors[0] * i;
        uint32_t c = pe_word(before, PE_C), b = pe_word(before, PE_B);
        if (expect_swap && s > 0 && s < 11 && a[0xab8] == 1 && !(c & 1) && (ip[s] != oop[s] || (pe.ready && pe.states[!!phase][s].role.key)))
            c = b = (phase) ? ip[s] : oop[s];
        assert(pe_word(a, PE_C) == c && pe_word(a, PE_B) == b);
    }
    if (!nesting && expect_swap && !phase) {
        nesting = 1;
        pe_solve(p, r, o, 1, sel, 0);
        nesting = 0;
        assert(pe_scope && !pe_scope->parent && pe_word(actors[9], PE_B) == oop[9]);
    }
    out[0] = 19;
    out[1] = -12;
}

static void run(PePtr p, uint32_t phase, bool swap) {
    memcpy(saved, actors, sizeof actors);
    expect_swap = swap;
    calls = 0;
    out[0] = 0;
    pe_solve(p, ref, out, phase, 17, 0);
    assert(calls == 1 + (swap && !phase) && !pe_scope);
    assert(out[0] == 19 && out[1] == -12);
    assert(!memcmp(saved, actors, sizeof actors));
}

/* F(1 << n), replayed from 0x46d6a20 independently of the map. */
static const uint8_t ids[] = {
    1,3,2,4,5,6,7,8,0,11,12,13,14,0,16,18,20,24,25,26,27,47,50,51,17,48,49,
    9,19,28,29,30,31,32,52,33,35,37,36,38,39,40,34,41,42,43,44,21,22,10,23,45,46
};

static void maps(void) {
    int count[2] = {0}, outlets = 0;
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
        const Fm27Role *src = fm27_roles+i;
        PeRole r = pe_role(src->key, 0x400);
        assert(r.key && r.role_id && r.duty_id);
        assert(r.role_bit < sizeof ids && (PE_BIT(r.role_bit) & PE_ROLE_BITS));
        assert(r.duty_bit < sizeof ids && (PE_BIT(r.duty_bit) & PE_DUTY_BITS));
        assert(ids[r.role_bit] == r.role_id && ids[r.duty_bit] == r.duty_id);
        assert(!(r.extra_pi_mask & ~(PE_BIT(36)-2)));
        assert(!!(r.flags & FM24_PHASE_FLAG_OUTLET) == !!strstr(src->key, "Outlet"));
        if (r.flags & FM24_PHASE_FLAG_OUTLET) {
            assert(src->phase == FM27_OUT_OF_POSSESSION);
            ++outlets;
        }
        ++count[src->phase];
    }
    assert(count[0] == 40 && count[1] == 39 && outlets == 7);
    assert(!pe_role("unknown", 1).key);
    assert(pe_role("OPLineKeeper", 1).role_bit == 0);
    assert(pe_role("OPAttackingMidfielder", 0x202000).role_id == 11);
    assert(pe_role("ChannelMidfielder", 0x202000).role_bit == 9);
    assert(pe_role("ChannelMidfielder", 0x100400).role_bit == 5);
    assert(pe_role("ChannelForward", 0x4000).role_bit == 11);
    assert(pe_role("ChannelForward", 0x4000).extra_pi_mask & PE_BIT(27));
    assert(pe_role("OverlappingCentreBack", 16).role_bit == 51);
    assert(pe_role("MidfieldPlaymaker", 0x400).role_id == 24);
    PeRole libero = pe_role("AdvancedCentreBack", 0x100010);
    assert(libero.role_bit == 14 && libero.duty_bit == 22);
    assert(libero.role_id == 16 && libero.duty_id == 50);
    const int base[] = {0,2,2,3,3,3,3,4};
    for (int i = 1; i <= 7; ++i) {
        assert(pe_outlet_press(i, 0) == base[i]);
        assert(pe_outlet_press(i, PE_BIT(29)) == base[i]+5);
        assert(pe_outlet_press(i, PE_BIT(30)) == 1);
    }
    assert(!pe_translate_pi(PE_BIT(41)-PE_BIT(36), 0));
    assert(pe_translate_pi(PE_BIT(41), PE_BIT(23)) == PE_BIT(22));
    assert(pe_translate_pi(PE_BIT(42), 0) == PE_BIT(23));
    assert(pe_translate_pi(PE_BIT(30), PE_BIT(29)) == PE_BIT(30));
}

static int generated, converted;
static bool allowed(uint32_t k, const void *position, uint64_t role, const void *version, uint32_t *status) {
    assert(pe_word(position, 0) && (role & PE_ROLE_BITS) && version == match+0x692);
    *status = 0;
    return k != 24;
}
static uint32_t decode(uint64_t bit) {
    assert(bit && !(bit & (bit-1)));
    return ids[__builtin_ctzll(bit)];
}
static void generate(PePtr a) {
    assert(a == pe_tmp.manager + PE_TACTIC);
    ++generated;
    for (int i = 0; i < PE_XI; ++i) {
        PePtr slot = a + 0x30 + 0x48*i;
        PePtr entry = pe_ptr(slot, 16);
        assert(entry == (PePtr)pe_tmp.entry[i]);
        assert(pe_ptr(slot, 24) == entry+24 && pe_ptr(slot, 32) == entry+24);
        assert(pe_u64(entry, 0) == (pe_u64(slot, 0) & PE_ROLE_BITS));
        assert(!pe_ptr(slot, 48));
        PePtr d = a + 0x350 + 16*i;
        memcpy(d, slot, 8);
        for (int j = 8; j < 16; ++j) d[j] = j + !!(pe_word(slot, 8) & 0x2000);
    }
}
static void convert(PePtr p) {
    ++converted;
    assert(pe_ptr(p, 0x1c8) == pe_tmp.match && pe_ptr(p, 0x1e0) == pe_tmp.manager);
    assert(!pe_ptr(pe_tmp.match, 0xd2b0));
    pe_tmp.match[0xe3c0]++;
    PePtr d = pe_tmp.manager + PE_D + 16*p[0x6c4];
    assert(pe_u64(p, 0x17d0) == pe_u64(d, 0));
    word(p, 0x14a8, d[8]+2);
    word(p, 0x1504, d[9]);
    word(p, 0x14fc, d[10]);
    word(p, 0x14f4, d[11]);
    word(p, 0x1508, d[12]);
}

static void choose(Fm24TacticsRoleStore *store, const char *key, uint32_t uid, uint64_t pi) {
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
        const Fm27Role *r = fm27_roles+i;
        if (strcmp(key, r->key)) continue;
        bool op = r->phase == FM27_OUT_OF_POSSESSION;
        Fm24TacticsRoleRecord row = {.uid = uid, .slot = op ? 3 : 10, .phase = r->phase,
            .position = op ? oop[9] : ip[9], .instructions = pi,
            .role_id = r->role_id, .role_mask = r->role_mask};
        assert(fm24_tactics_role_put(store, row));
        return;
    }
    assert(false);
}

static void inner(PePtr p, const void *r, void *o, uint32_t phase, uint32_t sel) {
    assert(p == actors[9] && r == ref && o == out && phase && !sel);
    assert(pe_scope->parent && pe_scope->phase == 1 && !pe_scope->parent->phase);
    PeWork v = pe_read(p);
    assert(v.b == ip[9] && v.c == v.b && v.b_role == 0x800800 && v.c_role == v.b_role);
    assert(v.role_id == 13 && v.duty_id == 51 && v.bits == v.b_role);
    assert(v.personal == 10 && v.mentality == 9 && v.press == 10 && v.direct == 11 && v.risk == 12);
    assert(!memcmp(actors[0], saved, sizeof actors[0]));
    if (actors[5][0xab8] != 1)
        assert(!memcmp(actors[5], saved + sizeof actors[0]*5, sizeof actors[0]));
}

static void full(void) {
    pe_native = (PeNative){generate, convert, allowed, decode};
    pe_original = (uintptr_t)inner;
    Fm24TacticsRoleStore store = {0};
    choose(&store, "CentreForward", 0, PE_BIT(41));
    choose(&store, "OPAttackingMidfielder", 0, 0);
    choose(&store, "OPSplittingOutletAttackingMidfielder", 109, PE_BIT(29));
    pe_publish(db, &right, &store);
    fm24_tactics_role_dispose(&store);
    PePtr p = actors[9];
    PeScope ctx;
    unsigned char m0[sizeof manager];
    memcpy(m0, manager, sizeof manager);
    memcpy(saved, actors, sizeof actors);
    assert(pe_enter(&ctx, p, PE_DECIDE, -1));
    assert(!ctx.phase && pe.ready && pe.builds == 1 && generated == 2 && converted == 22);
    assert(pe.states[1][9].pi == PE_BIT(22) && pe.states[0][9].d[15] == 16);
    PeWork v = pe_read(p);
    assert(v.b == oop[9] && v.c == v.b && v.b_role == 0x800200 && v.c_role == v.b_role);
    assert(v.role_id == 11 && v.duty_id == 51 && v.bits == v.b_role);
    assert(v.personal == 11 && v.mentality == 10 && v.press == 8 && v.direct == 12 && v.risk == 13);
    assert(!memcmp(actors[0], saved, sizeof actors[0]));
    pe_solve(p, ref, out, 1, 0, 0);
    /* Change only the projected shape for a primary nested solve.
     * Manual instructions and non-primary calls retain their phase. */
    uint64_t ip_manual = pe.states[1][9].manual, oop_manual = pe.states[0][9].manual;
    assert(ip_manual && oop_manual);
    pe.shape = (PeShapeClock){pe.tick,p[0x1ec],true,true};
    PeScope movement;
    assert(pe_enter_at(&movement,p,PE_SOLVE,0,true) && !movement.phase);
    pe_leave(&movement);
    pe.states[0][9].manual = pe.states[1][9].manual = 0;
    uint8_t mark = p[0x6f8];
    p[0x6f8] = 0xff;
    assert(pe_enter_at(&movement,p,PE_SOLVE,0,false) && !movement.phase);
    pe_leave(&movement);
    assert(pe_enter_at(&movement,p,PE_SOLVE,0,true) && movement.phase);
    assert(pe_word(p,PE_C)==ip[9] && movement.parent==&ctx);
    pe_leave(&movement);
    assert(pe_word(p,PE_C)==oop[9] && p[0x6f8]==0xff);
    p[0x6f8] = mark;
    pe.states[0][9].manual = oop_manual;
    pe.states[1][9].manual = ip_manual;
    pe.shape.valid = false;
    PeWork after = pe_read(p);
    assert(pe_equal(&v, &after));
    pe_leave(&ctx);
    assert(!memcmp(saved, actors, sizeof actors) && !memcmp(manager, m0, sizeof manager));
    assert(!match[0xe3c0] && !pe_scope && !pe.errors);
    for (int i = 0; i < 64; ++i) {
        word(match, 0x9d8, 200+i);
        assert(pe_enter(&ctx, p, PE_PRESS, -1));
        pe_leave(&ctx);
    }
    assert(generated == 2);
    manager[0x1439] = 7;
    assert(pe_enter(&ctx, p, PE_TARGET, -1) && pe_word(p, 0x14fc) == 9);
    pe_leave(&ctx);
    assert(generated == 4);
    actors[5][0xab8] = 8; /* dismissal, no replacement */
    memcpy(saved, actors, sizeof actors);
    assert(pe_enter(&ctx, p, PE_PRESS, -1));
    assert(!pe.slots[5].player);
    pe_solve(p, ref, out, 1, 0, 0);
    pe_leave(&ctx);
    assert(!memcmp(saved, actors, sizeof actors));
    p[0xab8] = 8;
    actors[11][0x6c4] = 9;
    memcpy(saved, actors, sizeof actors);
    assert(pe_enter(&ctx, actors[11], PE_DECIDE, -1));
    assert(pe_word(actors[11], 0x17cc) == 50 && pe_u64(actors[11], PE_B-8) == 0x400200);
    assert(!memcmp(actors[9], saved+9*sizeof actors[0], sizeof actors[0]));
    pe_leave(&ctx);
    assert(generated == 8 && !memcmp(saved, actors, sizeof actors));
    ptr(match, 0xcdf8, team);
    assert(pe_enter(&ctx, actors[11], PE_DECIDE, -1) && ctx.phase);
    pe_leave(&ctx);
    ptr(match, 0xcdf8, NULL);
    actors[11][0x6c4] = 11;
    actors[5][0xab8] = p[0xab8] = 1;
    memcpy(saved, actors, sizeof actors);
    pe_publish(db, &right, NULL);
    assert(pe_enter(&ctx, p, PE_PRESS, -1));
    assert(pe_word(p, PE_B) == oop[9] && pe_u64(p, PE_B-8) == 0x400200);
    assert(!strcmp(pe.states[0][9].role.key, "OPAttackingMidfielder"));
    assert(!pe.roles.count && !pe.states[0][9].manual && !pe.states[0][9].target);
    for (int ph=0; ph<2; ++ph) for (int i=0; i<PE_XI; ++i) {
        uint32_t pos = ph ? ip[i] : oop[i];
        Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(
            ph ? FM24_ROLE_LEFT_PITCH : FM24_ROLE_RIGHT_PITCH, pos, 2, ph ? 1 : 2);
        assert(menu.count && pe.states[ph][i].role.key);
        assert(!strcmp(pe.states[ph][i].role.key, fm27_roles[menu.rows[0]->role_index].key));
    }
    pe_leave(&ctx);
    assert(!memcmp(saved, actors, sizeof actors));
    /* A valid FM24 slot with no FM27 menu must still keep its own PI. */
    const uint32_t unknown = ip[9] | 0x400000;
    assert(pe_position(unknown,9) && !fm27_role_position(FM27_IN_POSSESSION,unknown));
    word(manager, PE_SLOT+9*0x48+8, unknown);
    /* Native fallback must also work inside a selected outer phase,
     * including independent B/C words and an existing keyed vector. */
    uint64_t entries[] = {PE_BIT(1), PE_BIT(2), 0, PE_BIT(5), PE_BIT(27), 0};
    PePtr slot = manager + PE_SLOT + 9*0x48;
    ptr(slot, 0x10, (PePtr)entries);
    ptr(slot, 0x18, (PePtr)(entries+6));
    ptr(slot, 0x20, (PePtr)(entries+6));
    choose(&store, "OPAttackingMidfielder", 0, PE_BIT(34));
    store.rows[0].marking_target = 7;
    pe_publish(db, &right, &store);
    fm24_tactics_role_dispose(&store);
    memcpy(saved, actors, sizeof actors);
    assert(pe_enter(&ctx, p, PE_DECIDE, 0) && p[0x6f8] == 6);
    PeScope nested, same;
    assert(pe_enter(&same, p, PE_PRESS, 0) && !same.changed);
    assert(pe_enter(&nested, p, PE_PASS, 1));
    assert(!pe.states[1][9].role.key && pe.states[1][9].pi == PE_BIT(27));
    assert(pe_word(p, 0x14fc) == 77 && p[0x6f8] == 0 && pe_word(p, PE_B) == unknown);
    assert(pe_u64(p, PE_C-8) == 0x400020 && pe_u64(p, PE_B-8) == 0x900000);
    pe_leave(&nested);
    assert(p[0x6f8] == 6 && pe_word(p, PE_C) == oop[9]);
    pe_leave(&same);
    pe_leave(&ctx);
    assert(!memcmp(saved, actors, sizeof actors) && entries[4] == PE_BIT(27));
    memset(slot+0x10, 0, 24);
    word(slot, 8, ip[9]);
    pe_publish(NULL, NULL, NULL);
    pe_original = (uintptr_t)native;
}

static void caches(void) {
    PeScope outer, same, inner_ctx, again;
    PePtr caller = actors[9];
    unsigned char base[sizeof manager], original[sizeof manager];
    memcpy(original, manager, sizeof manager);
    memcpy(saved, actors, sizeof actors);
    const int offsets[] = {0x2048,0x2058,0x2060,0x2070,0x2078};
    for (int i = 0; i < 5; ++i) ptr(manager, offsets[i], actors[i+5]);
    memset(manager+0x2330, 0x5a, 8);
    word(match, 0x9d8, 0);
    match[0x692] = 24;
    /* Native fallbacks: multiple playmakers (last wins), DLP/HB (first
     * wins), IWB on both sides. Override the left IWB only in IP. */
    /* Keep testing native cache selection on legal FM24 positions outside
     * the FM27 catalogue, then return to the regular XI below. */
    PeBoard fallback = right;
    for (int i = 1; i < PE_XI; ++i) {
        if (i != 4) word(manager, PE_SLOT+0x48*i+8, ip[i] | 0x400000);
        fallback.position[i] |= 0x400000;
    }
    const int role[] = {0,44,15,35,44,15,35,17,5,5,5};
    for (int i = 1; i < PE_XI; ++i) {
        uint64_t v = PE_BIT(role[i]) | PE_BIT(21);
        memcpy(manager+PE_SLOT+0x48*i, &v, 8);
    }
    Fm24TacticsRoleStore store = {0};
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i) {
        const Fm27Role *r = &fm27_roles[i];
        if (!strcmp(r->key, "InsideFullBack")) {
            Fm24TacticsRoleRecord row = {.slot=5, .position=ip[4],
                .role_id=r->role_id, .role_mask=r->role_mask};
            assert(fm24_tactics_role_put(&store, row));
        }
    }
    pe_publish(db, &fallback, &store);
    memcpy(base, manager, sizeof manager);
    assert(pe_enter(&outer, caller, PE_SOLVE, 1) && pe.ready);
    assert(pe_ptr(manager, 0x2048) == actors[7] && pe_ptr(manager, 0x2060) == actors[2]);
    assert(pe_ptr(manager, 0x2058) == actors[3] && pe_ptr(manager, 0x2078) == actors[1]);
    assert(!pe_ptr(manager, 0x2070));
    assert((int32_t)pe_word(manager, 0x2330) < 0 && !manager[0x2336]);
    assert(manager[0x2334] == 0x5a && manager[0x2335] == 0x5a);
    word(manager, 0x2330, 0);
    manager[0x2336] = 1;
    assert(pe_enter(&same, caller, PE_PASS, 1) && !same.manager_saved);
    assert(manager[0x2336] == 1);
    assert(pe_enter(&inner_ctx, caller, PE_SOLVE, 0));
    /* Right board moved slot 4 to DCL. Its side flag alone cannot
     * create an IWB. Slot 1 still qualifies on the right. */
    assert(!pe_ptr(manager, 0x2070) && pe_ptr(manager, 0x2078) == actors[1]);
    assert((int32_t)pe_word(manager, 0x2330) < 0 && !manager[0x2336]);
    word(manager, 0x2330, 0);
    manager[0x2336] = 2;
    assert(pe_enter(&again, caller, PE_PASS, 1) && !manager[0x2336]);
    pe_leave(&again);
    assert(manager[0x2336] == 2 && pe_word(manager, 0x2330) == 0);
    pe_leave(&inner_ctx);
    assert(manager[0x2336] == 1 && pe_word(manager, 0x2330) == 0);
    pe_leave(&same);
    pe_leave(&outer);
    assert(!memcmp(base, manager, sizeof manager) && !memcmp(saved, actors, sizeof actors));

    word(manager, PE_SLOT+4*0x48+8, ip[4] | 0x400000);
    memcpy(base, manager, sizeof manager);
    pe_publish(db, &fallback, NULL);
    assert(pe_enter(&outer, caller, PE_SOLVE, 1));
    assert(pe_ptr(manager, 0x2070) == actors[4] && pe.board_builds == 1);
    assert(pe_enter(&inner_ctx, caller, PE_SOLVE, 0) && !pe_ptr(manager, 0x2070));
    pe_leave(&inner_ctx);
    assert(pe_ptr(manager, 0x2070) == actors[4]);
    pe_leave(&outer);
    actors[4][0xab8] = 8;
    actors[11][0x6c4] = 4;
    assert(pe_enter(&outer, caller, PE_SOLVE, 1) && pe_ptr(manager, 0x2070) == actors[11]);
    pe_leave(&outer);
    assert(!memcmp(base, manager, sizeof manager));
    actors[11][0xab8] = actors[3][0xab8] = actors[2][0xab8] = actors[7][0xab8] = 8;
    assert(pe_enter(&outer, caller, PE_SOLVE, 1) && !pe_ptr(manager, 0x2070));
    assert(pe_ptr(manager, 0x2058) == actors[6] && pe_ptr(manager, 0x2060) == actors[5]);
    assert(pe_ptr(manager, 0x2048) == actors[6] /* HB is also in 0x488800028000 */);
    pe_leave(&outer);
    memcpy(actors, saved, sizeof actors);
    memcpy(manager, original, sizeof manager);
    assert(pe_enter(&outer, caller, PE_SOLVE, 1));
    for (int i = 0; i < 5; ++i) assert(!pe_ptr(manager, offsets[i]));
    pe_leave(&outer);
    assert(pe.match_builds == 1 && pe.slot_builds == 3);
    actors[2][0xab8] = 8;
    assert(pe_enter(&outer, caller, PE_SOLVE, 0) && !pe.slots[2].player);
    assert(!pe.lanes_ready && !outer.lanes_saved);
    pe_leave(&outer);
    actors[2][0xab8] = 1;
    assert(pe_enter(&outer, caller, PE_SOLVE, 0) && pe.slots[2].player == actors[2]);
    pe_leave(&outer);
    assert(pe.returns == 1 && pe.slot_builds == 4);
    uint64_t builds = pe.builds;
    for (int i = 0; i < 3376; ++i) {
        word(match, 0x9d8, (i & 1) ? 100 : 200);
        manager[PE_TACTIC+0x17] ^= 1;
        manager[PE_TACTIC+0x2f] ^= 1;
        assert(pe_enter(&outer, caller, PE_SOLVE, i & 1));
        pe_leave(&outer);
    }
    assert(pe.builds == builds && pe.rewinds == 1688 && !pe.rewind_builds);
    for (int i = 0; i < 3; ++i) {
        word(match, 0x9d8, 99-i);
        manager[PE_TACTIC+(int[]){0,8,0x19}[i]] ^= 1;
        assert(pe_enter(&outer, caller, PE_SOLVE, 1));
        pe_leave(&outer);
    }
    assert(pe.header_builds == 3 && pe.rewind_builds == 3 && pe.builds == builds+3);
    assert(!memcmp(saved, actors, sizeof actors));
    memcpy(manager, original, sizeof manager);
    /* Project real role records over an ordinary XI, then change the
     * UID occupying the DLP slot. Both manager references must follow. */
    const char *keys[] = {"InsideWingBack","DeepLyingPlaymaker","OPDroppingDefensiveMidfielder"};
    const int indexes[] = {1,6,5};
    for (int n = 0; n < 3; ++n) {
        int s = indexes[n];
        for (size_t j = 0; j < sizeof fm27_roles / sizeof *fm27_roles; ++j) {
            const Fm27Role *r = fm27_roles+j;
            if (strcmp(r->key, keys[n])) continue;
            Fm24TacticsRoleRecord row = {.slot=r->phase ? 12-s : s+1, .phase=r->phase,
                .position=r->phase ? oop[s] : ip[s], .role_id=r->role_id, .role_mask=r->role_mask};
            assert(fm24_tactics_role_put(&store, row));
        }
    }
    pe_publish(db, &right, &store);
    assert(pe_enter(&outer, caller, PE_SOLVE, 1));
    assert(pe_ptr(manager, 0x2048) == actors[6] && pe_ptr(manager, 0x2060) == actors[6]);
    assert(!pe_ptr(manager, 0x2058) && pe_ptr(manager, 0x2078) == actors[1]);
    assert(pe.lanes_ready && outer.lanes_saved && pe_lane_matches(manager,&pe.lanes[1]));
    assert(pe_ptr(manager,0x20b0) == actors[6] && !pe_ptr(manager,0x2088));
    assert(pe_enter(&inner_ctx, caller, PE_SOLVE, 0));
    assert(pe_ptr(manager, 0x2048) == actors[5] && pe_ptr(manager, 0x2058) == actors[5]);
    assert(!pe_ptr(manager, 0x2060) && !pe_ptr(manager, 0x2078));
    assert(inner_ctx.lanes_saved && pe_lane_matches(manager,&pe.lanes[0]));
    assert(pe_ptr(manager,0x20b8) == actors[6] && pe_ptr(manager,0x2088) == actors[7]);
    pe_leave(&inner_ctx);
    assert(pe_lane_matches(manager,&pe.lanes[1]));
    assert(pe_ptr(manager, 0x2048) == actors[6] && pe_ptr(manager, 0x2060) == actors[6]);
    pe_leave(&outer);
    actors[6][0xab8] = 8;
    actors[11][0x6c4] = 6;
    assert(pe_enter(&outer, caller, PE_SOLVE, 1));
    assert(pe_ptr(manager, 0x2048) == actors[11] && pe_ptr(manager, 0x2060) == actors[11]);
    assert(pe_ptr(manager,0x20b0)==actors[11]);
    pe_leave(&outer);
    assert(!memcmp(manager, original, sizeof manager));
    actors[5][0xab8] = 8;
    actors[12][0x6c4] = 5;
    word(match, 0x9d8, 1); /* seek across a second substitution */
    assert(pe_enter(&outer, caller, PE_SOLVE, 0));
    assert(pe_ptr(manager, 0x2058) == actors[12]);
    pe_leave(&outer);
    assert(!memcmp(manager, original, sizeof manager));
    memcpy(actors, saved, sizeof actors);
    pe_publish(NULL, NULL, NULL);
    fm24_tactics_role_dispose(&store);
}

static void calibration(void) {
    unsigned char ti[16] = {0};
    PeRole libero = pe_role("AdvancedCentreBack", ip[3]);
    uint64_t sentinel = UINT64_C(0xaabd600808499129); /* opaque high bits are live data */
    const unsigned char raw_risk[] = {5,5,7,10,13,15,15}, risk[] = {1,1,3,5,6,8,10};
    for (int m = 1; m <= 7; ++m) {
        unsigned char d[16] = {0};
        memcpy(d, &sentinel, 8);
        d[8] = 10; d[9] = 10; d[10] = 14; d[11] = 9; d[12] = raw_risk[m-1];
        memset(d+13, 0xa5, 3);
        pe_calibrate(d, &libero, 1, ip[3], m, 0, 0, ti);
        assert(d[8] == 5 && d[9] == 5 && d[10] == 14 && d[11] == 9 && d[12] == risk[m-1]);
        assert(d[13] == 0xa5 && d[14] == 0xa5 && d[15] == 0xa5);
        assert(!((pe_u64(d,0)^sentinel) & ~UINT64_C(0xfc70)));
        unsigned char same[16];
        memcpy(same,d,16);
        pe_calibrate(d, &libero, 0, ip[3], m, 0, 0, ti);
        pe_calibrate(d, &libero, 1, ip[3], 8, 0, 0, ti);
        pe_calibrate(d, &libero, 1, ip[3], 0, 0, 0, ti);
        assert(!memcmp(d,same,16));
    }
    unsigned char d[16] = {0};
    d[8] = 2; d[9] = 1; d[12] = 2;
    pe_calibrate(d,&libero,1,ip[3],4,0,0,ti);
    assert(d[8] == 1 && d[9] == 1 && d[12] == 1);
    PeRole nine = pe_role("FalseNine", ip[9]);
    d[8] = d[9] = d[12] = 19;
    pe_calibrate(d,&nine,1,ip[9],4,0,0,ti);
    assert(d[8] == 20 && d[9] == 20 && d[12] == 20);
    PeRole wide = pe_role("OPWideCoverDefensiveMidfielder",oop[6]);
    for (unsigned manual = 0; manual < 2; ++manual) {
        d[0] = 9; d[10] = 12;
        pe_calibrate(d,&wide,0,oop[6],4,PE_BIT(33),manual ? PE_BIT(33) : 0,ti);
        assert(d[0] == (manual ? 9 : 5) && d[10] == 10);
    }
    ti[7] = 4; /* high line of engagement */
    d[0] = 9;
    pe_calibrate(d,&wide,0,oop[6],4,PE_BIT(33),0,ti);
    assert(d[0] == 9);
    ti[7] = 0;
    /* High-word conflicts must not escape the generated TI set. */
    for (size_t j = 0; j < sizeof pe_fields / sizeof *pe_fields; ++j) {
        const PeField *f = pe_fields+j;
        if (__builtin_popcountll(f->team_hi) >= 2)
            assert(pe_instruction(f,0,f->team_hi) == 254);
    }
    /* Every generated joint TI must be selectable without collisions. */
    const PeField all = {.team_lo = UINT64_MAX};
    for (size_t i = 0; i < sizeof pe_joint_ti / sizeof *pe_joint_ti; ++i)
        assert(pe_instruction(&all,pe_joint_ti[i],0) == 256+i);
    const unsigned char pressure[] = {3,5,4,2,1};
    for (size_t i = 0; i < sizeof pe_roles / sizeof *pe_roles; ++i) {
        const PeRole *r = &pe_roles[i];
        if (!(r->flags & FM24_PHASE_FLAG_OUTLET)) continue;
        uint32_t pos = strstr(r->key,"Attacking") ? 0x102000 :
            strstr(r->key,"WideMidfielder") ? 512 : strstr(r->key,"Winger") ? 4096 : 0x104000;
        for (unsigned t = 0; t < 5; ++t) {
            memset(ti,0,sizeof ti);
            if (t) ti[(61+t)/8] = 1u << ((61+t)%8);
            for (unsigned p = 0; p < 3; ++p) {
                uint64_t pi = p ? PE_BIT(28+p) : 0;
                d[10] = 20;
                pe_calibrate(d,r,0,pos,4,pi,pi,ti);
                assert(d[10] == (p == 2 ? 1 : pressure[t] + (p == 1 ? 5 : 0)));
            }
        }
    }
    for (size_t j = 0; j < sizeof pe_changes / sizeof *pe_changes; ++j) {
        const PeChange *c = pe_changes+j;
        assert(c->team_set < sizeof pe_team_sets / sizeof *pe_team_sets);
        assert(c->field < sizeof pe_fields / sizeof *pe_fields);
        const PeField *f = pe_fields+c->field;
        if (f->offset) { assert(f->offset >= 8 && f->offset <= 12); continue; }
        assert(f->first < 50 && !(((uint64_t)f->mask << f->first) & UINT64_C(0xfffc07e7c0000000)));
        for (int m = 0; m < 7; ++m) {
            unsigned v = c->step[m];
            if (!v) continue;
            assert(__builtin_popcount(v >> 3) == 1 && __builtin_popcount(v & 7) == 1);
            assert(!(((v >> 3) | (v & 7)) & ~f->mask));
        }
    }
}

static unsigned char keeper_manager[sizeof manager];
static void keeper_native(PePtr p, const void *r, void *o, uint32_t phase, uint32_t sel) {
    assert(p == actors[0] && r == ref && o == out && !sel);
    assert(pe_scope && pe_scope->keeper && !pe_scope->parent && !pe_scope->manager_saved);
    assert(pe_word(p,PE_B) == 1 && pe_word(p,PE_C) == 1);
    assert(pe_word(p,0x17c8) == (phase ? 1u : 14u));
    assert(pe_word(p,0x6e8) == 123 && p[0x6f8] == 8);
    assert(!memcmp(keeper_manager,manager,sizeof manager));
    assert(!memcmp(actors[1],saved+sizeof actors[0],sizeof actors-sizeof actors[0]));
    PeScope nested;
    assert(!pe_enter(&nested,actors[9],PE_DECIDE,0));
    assert(!pe_keeper_solve(p,r,o,phase,sel,0x46b754c));
}

static void keeper(void) {
    Fm24TacticsRoleStore store = {0};
    for (size_t j = 0; j < sizeof fm27_roles / sizeof *fm27_roles; ++j) {
        const Fm27Role *r = &fm27_roles[j];
        if (strcmp(r->key,"Goalkeeper") && strcmp(r->key,"OPSweeperKeeper")) continue;
        Fm24TacticsRoleRecord row = {.slot=1, .position=1, .phase=r->phase,
            .role_id=r->role_id, .role_mask=r->role_mask};
        assert(fm24_tactics_role_put(&store,row));
    }
    pe_native = (PeNative){generate,convert,allowed,decode};
    pe_original = (uintptr_t)keeper_native;
    pe_log = tmpfile();
    assert(pe_log);
    pe_publish(db,&right,&store);
    word(actors[0],0x6e8,123);
    actors[0][0x6f8] = 8;
    memcpy(saved,actors,sizeof actors);
    memcpy(keeper_manager,manager,sizeof manager);
    assert(!pe_keeper_solve(actors[0],ref,out,0,0,0x4731e0c));
    assert(!pe_keeper_solve(actors[0],ref,out,0,1,0x46b754c));
    for (unsigned i = 0; i < 14; ++i) {
        manager[0x1439] = keeper_manager[0x1439] = (unsigned char)(i/2+1);
        pe_solve(actors[0],ref,out,i%2,0,0x46b754c);
        assert(!pe_scope && !pe.errors && pe.keeper_checked == i+1);
        assert(!memcmp(actors,saved,sizeof actors) && !memcmp(manager,keeper_manager,sizeof manager));
    }
    assert(pe.builds == 7 && pe.header_builds == 6 && !pe.manager_checked);
    pe_publish(NULL,NULL,NULL);
    fclose(pe_log);
    pe_log = NULL;
    fm24_tactics_role_dispose(&store);
    manager[0x1439] = 4;
    pe_original = (uintptr_t)native;
}

static _Alignas(16) unsigned char ball[0x1040], other_team[8];
static bool deep;
static bool third(PePtr b, PePtr away) {
    assert(b == ball && away == other_team);
    return deep;
}

static void behavior(void) {
    PePtr p = actors[9];
    PeScope ctx = {.solver = p};
    pe = (PeState){.team = team, .match = match, .ready = true};
    pe_scope = &ctx;
    pe.slots[9].player = p;
    p[0x6c4] = 9;
    p[0x6f8] = 0xff;
    p[0x1ec] = 1;
    PeSnapshot *v = &pe.states[0][9];
    v->role.key = "OPTrackingWinger";
    v->source_role = PE_BIT(39);
    word(p, PE_C, 0x800);
    ptr(p, 0x1d8, other_team);
    ptr(match, 0xcdf8, other_team);
    ptr(match, 0xd2a8, ball);
    ptr(match, 0xce10, team);
    ptr(match, 0xce58, db);
    ptr(ball, 0xd10, match);
    ptr(ball, 0x1038, db);
    word(match, 0x9d8, 1200);
    word(ball, 0xd18, 1000);
    word(ball, 0xd2c, 1400);
    deep = true;
    assert(pe_line_decision(p, 0x800, third));
    deep = false;
    assert(!pe_line_decision(p, 0x800, third));
    deep = true;
    v->source_role = PE_BIT(16);
    v->role.key = "OPDroppingDefensiveMidfielder";
    word(p, PE_C, 0x80);
    pe.oop[2] = 0x200010;
    pe.oop[3] = 0x100010;
    pe.slots[2].player = actors[2];
    pe.slots[3].player = actors[3];
    assert(pe_line_decision(p, 0x80, third));
    pe.oop[4] = 16;
    pe.slots[4].player = actors[4];
    assert(!pe_line_decision(p, 0x80, third));
    pe.slots[3].player = pe.slots[4].player = NULL;
    assert(!pe_line_decision(p, 0x80, third));
    pe.slots[3].player = actors[3];
    v->manual = FM24_PI_MARK_MASK;
    assert(!pe_line_decision(p, 0x80, third));
    v->manual = 0;
    v->source_role = PE_BIT(41);
    v->role.key = "OPWideOutletWinger";
    word(p, PE_C, 0x800);
    assert(!pe_line_decision(p, 0x800, third));
#define WEIGHT() pe_outlet_decision(p, 0x800, -7, 11, third)
    memcpy(saved, actors, sizeof actors);
    assert(WEIGHT() == 12 && !memcmp(saved,actors,sizeof actors));
    assert(pe_outlet_decision(p, 0x800, 7, 11, third) == 11);
    v->manual = PE_BIT(30);
    assert(WEIGHT() == 11);
    v->manual = 0;
    ctx.phase = 1;
    assert(WEIGHT() == 11);
    ctx.phase = 0;
    ctx.keeper = true;
    assert(WEIGHT() == 11);
    ctx.keeper = false;
    ctx.solver = actors[3];
    assert(WEIGHT() == 11);
    ctx.solver = p;
    pe_scope = NULL;
    assert(WEIGHT() == 11);
    pe_scope = &ctx;
    ptr(match, 0xcdf8, team);
    assert(WEIGHT() == 11);
    ptr(match, 0xcdf8, other_team);
    ptr(p, 0x6d0, actors[3]);
    assert(WEIGHT() == 11);
    ptr(p, 0x6d0, NULL);
    p[0x6f8] = 1;
    assert(WEIGHT() == 11);
    p[0x6f8] = 0xff;
    word(p, 0x6e8, 8);
    assert(WEIGHT() == 11);
    word(p, 0x6e8, 0);
    p[0x119a] = 1;
    assert(WEIGHT() == 11);
    p[0x119a] = 0;
    match[0xa95] = 1;
    assert(WEIGHT() == 11);
    match[0xa95] = 0;
    word(ball, 0xd2c, 1900);
    word(match, 0x9d8, 1480);
    assert(WEIGHT() == 11);
    word(match, 0x9d8, 1479);
    assert(WEIGHT() == 12);
    ptr(match, 0xce10, other_team);
    assert(WEIGHT() == 11);
    p[0x1ec] = 0xff;
    assert(WEIGHT() == 11 && pe_outlet_decision(p, 0x800, 7, 11, third) == 12);
    v->source_role = PE_BIT(45);
    word(p, PE_C, 0x204000);
    assert(pe_outlet_decision(p,0x204000,7,0,third)==13);
    deep = false;
    assert(pe_outlet_decision(p,0x204000,7,0,third)==8);
    assert(pe_outlet_decision(p,0x204000,7,11,third)==11);
#undef WEIGHT
    pe_scope = NULL;
    memset(&pe,0,sizeof pe);
    memset(match,0,sizeof match);
    memset(actors,0,sizeof actors);
}

static void match_draft(void) {
    Fm24TacticsRoleRecord row = {.slot=4, .uid=103, .role_id=42, .instructions=128, .marking_target=8};
    Fm24MatchSnapshot live = {.roles={.rows=&row, .count=1}};
    memcpy(live.uid, right.uid, sizeof live.uid);
    memcpy(live.position, right.position, sizeof live.position);
    for (int i = 0; i < IM_XI; ++i) live.left[i] = 100 + i;
    Fm24MatchDraft d = {0};
    assert(im_capture(&d, &live));
    Fm24TacticsRoleStore editor = {0};
    assert(im_copy_roles(&editor, &live.roles));
    live.roles = editor;
    im_edit(&d);
    editor.rows[0].instructions = 512;
    editor.rows[0].role_id = 52;
    live.position[1] = 64;
    live.uid[1] = 999;
    assert(d.dirty && d.committed.uid[1] == right.uid[1]);
    assert(d.committed.position[1] == right.position[1]);
    assert(d.committed.roles.rows[0].instructions == 128);
    im_cancel(&d); /* mcan alone, then continue editing */
    assert(d.dirty && editor.rows[0].role_id == 52);
    assert(im_close(&d, true) == IM_KEEP); /* no discard acknowledgement */
    im_edit(&d);
    assert(!im_rollback(&d, &editor, false));
    im_apply(&d);
    assert(!im_finish_apply(&d, true) && d.dirty); /* no MTMc */
    assert(im_close(&d, false) == IM_KEEP && im_close(&d, true) == IM_COMMIT);
    im_edit(&d);
    assert(im_close(&d, true) == IM_KEEP);
    im_apply(&d);
    d.continued = true;
    assert(!im_finish_apply(&d, false) && d.dirty);
    im_apply(&d);
    d.continued = true;
    assert(im_finish_apply(&d, true) && im_capture(&d, &live));
    assert(!d.dirty && d.committed.position[1] == 64 && d.committed.uid[1] == 999);
    im_edit(&d);
    editor.rows[0].role_id = 62;
    assert(im_rollback(&d, &editor, true) && !d.dirty && editor.rows[0].role_id == 52);
    im_edit(&d);
    editor.rows[0].marking_target = 9;
    im_cancel(&d);
    assert(im_close(&d, false) == IM_DISCARD); /* hTMT */
    d.continued = true;
    assert(im_close(&d, true) == IM_DISCARD);
    assert(im_rollback(&d, &editor, false) && !d.dirty && editor.rows[0].marking_target == 8);
    assert(editor.rows != d.committed.roles.rows);
    fm24_tactics_role_dispose(&editor);
    fm24_tactics_role_dispose(&d.committed.roles);
}

static Fm24TacticsRoleRecord personal_role(unsigned phase, unsigned slot, uint32_t uid) {
    uint32_t pitch = phase ? FM24_ROLE_RIGHT_PITCH : FM24_ROLE_LEFT_PITCH;
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(pitch, 0x400, 2, 1);
    for (size_t i = 0; i < menu.count; ++i) {
        uint64_t pi = fm24_tactics_instruction_choices(&menu.rows[i]->instructions) & ~FM24_PI_MARK_MASK;
        if (!pi) continue;
        const Fm27Role *role = &fm27_roles[menu.rows[i]->role_index];
        return (Fm24TacticsRoleRecord){.career=21, .team=13, .phase=phase, .slot=slot,
            .uid=uid, .position=0x400, .role_id=role->role_id, .role_mask=role->role_mask,
            .instructions=pi & -pi};
    }
    abort();
}

/* Every ordered pair of outfield vacancies across ten OOP permutations.
 * The unchanged callback in the middle must not consume either vacancy. */
static void split_substitutions(void) {
    for (int shift = 0; shift < 10; ++shift)
    for (int a = 1; a < IM_XI; ++a)
    for (int b = 1; b < IM_XI; ++b) {
        if (a == b) continue;
        uint32_t before[IM_XI], left[IM_XI], right[IM_XI], out[IM_XI];
        ImPairs pairs = {0};
        for (int i = 0; i < IM_XI; ++i) {
            int j = i ? 1 + (i - 1 + shift) % 10 : 0;
            right[j] = left[i] = before[i] = 100 + i;
        }
        int ja = im_index(right, before[a]), jb = im_index(right, before[b]);
        left[a] = left[b] = 0;
        assert(im_lineup(before, left, right, out, &pairs));
        assert(!out[ja] && !out[jb]);
        memcpy(right, out, sizeof right);
        assert(im_lineup(left, left, right, out, &pairs) && !memcmp(out, right, sizeof out));
        memcpy(before, left, sizeof left);
        left[a] = 501;
        assert(im_lineup(before, left, right, out, &pairs));
        assert(out[ja] == 501 && !out[jb] && pairs.slot[a].departed == 100u + a);
        memcpy(right, out, sizeof right);
        memcpy(before, left, sizeof left);
        left[b] = 502;
        assert(im_lineup(before, left, right, out, &pairs));
        assert(out[ja] == 501 && out[jb] == 502 && pairs.slot[b].departed == 100u + b);
        assert(out[0] == 100 && pe_same_xi(out, left));
    }
}

static void double_substitution(void) {
    Fm24MatchDraft draft = {0};
    Fm24MatchSnapshot live = {0};
    for (int i = 0; i < IM_XI; ++i) live.left[i] = live.uid[i] = 100+i;
    live.uid[7] = 109;
    live.uid[9] = 107;
    Fm24TacticsRoleRecord rows[] = {personal_role(0,8,107), personal_role(0,10,109),
                                    personal_role(1,10,107), personal_role(1,8,109)};
    for (unsigned i = 0; i < 4; ++i) assert(fm24_tactics_role_put(&live.roles, rows[i]));
    assert(im_capture(&draft, &live));
    for (int pass = 0; pass < 3; ++pass) {
        /* First the applied pair, then two unconfirmed replacements,
         * once with only a native draft and once with only a right edit. */
        if (pass == 2) im_edit(&draft);
        live.left[7] = pass ? 307 : 207;
        live.left[9] = pass ? 309 : 209;
        live.pairs = draft.committed.pairs;
        assert(im_lineup(draft.committed.left, live.left, draft.committed.uid, live.uid, &live.pairs));
        assert(live.uid[7] == live.left[9] && live.uid[9] == live.left[7]);
        for (unsigned i = 0; i < 4; ++i) {
            Fm24TacticsRoleRecord key = rows[i];
            const uint32_t *before = key.phase ? draft.committed.uid : draft.committed.left;
            const uint32_t *after = key.phase ? live.uid : live.left;
            assert(im_inherit_slot(&live.roles, key, before, after));
            key.uid = after[key.slot-1];
            const Fm24TacticsRoleRecord *copy = fm24_tactics_role_lookup(&live.roles, key);
            assert(copy && !memcmp(copy, &key, sizeof key));
            assert(!im_inherit_slot(&live.roles, key, before, after));
        }
        if (im_external_change(&draft, pass == 1)) assert(im_capture(&draft, &live));
        assert(draft.committed.uid[9] == 207 && draft.committed.uid[7] == 209);
        assert(draft.committed.left[7] == 207 && draft.committed.left[9] == 209);
        assert(draft.committed.roles.count == 8);
        assert(im_rollback(&draft, &live.roles, true) && live.roles.count == 8);
    }
    assert(!im_inherit_slot(&live.roles, rows[0], draft.committed.left, draft.committed.uid));
    fm24_tactics_role_dispose(&live.roles);
    fm24_tactics_role_dispose(&draft.committed.roles);
}

static void pending_substitutes(void) {
    for (int count = 1; count <= 5; ++count) {
        pe_publish(NULL, NULL, NULL);
        pe_publish(db, &right, NULL);
        run(actors[9], 0, true);
        uint32_t left[PE_XI], before[PE_XI];
        for (int i = 0; i < PE_XI; ++i) before[i] = left[i] = 100+i;
        for (int i = 1; i <= count; ++i) left[i] = 200+i;
        PeBoard next = right;
        ImPairs pairs = {0};
        assert(im_lineup(before, left, right.uid, next.uid, &pairs));
        for (int i = 1; i <= count; ++i) assert(next.uid[11-i] == 200u+i);
        PePtr fixture = pe.match;
        assert(pe_publish_board(db, &next, NULL, true));
        run(actors[9], 0, true);
        assert(pe.pending && pe.match == fixture);
        /* A second team pointer or a malformed draft must not reset pe. */
        assert(!pe_publish_board(people[0], &right, NULL, true));
        PeBoard bad = next;
        bad.position[0] = 4;
        assert(!pe_publish_board(db, &bad, NULL, true));
        assert(pe_db_team == db && pe.match == fixture && !memcmp(&pe.board, &next, sizeof next));
        actors[8][0xab8] = 8; /* ten players while changes are queued */
        run(actors[9], 0, true);
        assert(!pe.slots[8].player && pe.right[8] == 3);
        for (int i = 1; i <= count; ++i) {
            word(people[i], 12, left[i]);
            run(actors[9], 0, true);
            for (unsigned j = 1; j < PE_XI; ++j) assert(pe.right[j] == 11-j);
        }
        actors[8][0xab8] = 1;
        run(actors[9], 0, true);
        assert(!pe.pending);
        for (int i = 1; i <= count; ++i) word(people[i], 12, before[i]);
    }
    /* Two distinct substitute objects arrive in the reverse order from
     * the OOP slots. Their exact UID takes precedence over the old mapping. */
    pe_publish(NULL, NULL, NULL);
    pe_publish(db, &right, NULL);
    run(actors[9], 0, true);
    PeBoard crossed = right;
    crossed.uid[10] = 112;
    crossed.uid[9] = 111;
    assert(pe_publish_board(db, &crossed, NULL, true));
    run(actors[9], 0, true);
    actors[1][0xab8] = 8;
    actors[11][0x6c4] = 1;
    assert(pe_collect(team, match, actors[9]));
    assert(pe.pending && pe.right[1] == 9 && pe.right[2] == 10);
    actors[2][0xab8] = 8;
    actors[12][0x6c4] = 2;
    assert(pe_collect(team, match, actors[9]));
    assert(!pe.pending && pe.slots[2].player == actors[12] && pe.oop[1] == oop[2]);
    actors[1][0xab8] = actors[2][0xab8] = 1;
    actors[11][0x6c4] = 11;
    actors[12][0x6c4] = 255;
    PeSlot slots[PE_XI];
    memcpy(slots, pe.slots, sizeof slots);
    slots[0].uid = slots[1].uid;
    assert(!pe_bind(slots));
    slots[0] = pe.slots[0];
    slots[0].player = NULL;
    assert(!pe_bind(slots));
    slots[0] = pe.slots[0];
    slots[2].uid = slots[1].uid;
    assert(!pe_bind(slots));
    pe_publish(NULL, NULL, NULL);
}

int main(void) {
    maps();
    unsetenv("FMPRO_PHASE_ENGINE_LOG");
    unsetenv("FMPRO_PHASE_ENGINE");
    assert(pe_configure() && pe_enabled && !pe_log);
    behavior();
    pe_original = (uintptr_t)native;
    ptr(team, 0x50, db);
    ptr(team, 0x140, manager);
    team[0x3d1] = 16;
    manager[0x1439] = 4;
    for (int i = 0; i < 14; ++i) {
        PePtr p = actors[i];
        ptr(team, 0x180 + 8 * i, p);
        ptr(p, 0x1c8, match);
        ptr(p, 0x1d0, team);
        ptr(p, 0x20, people[i]);
        word(people[i], 12, 100 + i);
        p[0xab8] = 1;
        p[0x6c4] = i == 12 ? 255 : i;
        word(p, PE_C, i ? 0x400010 : 1);
        word(p, PE_B, i ? 0x200400 : 1);
        word(p, PE_B-8, 0x900000);
        word(p, PE_C-8, 0x400020);
        word(p, 0x14fc, 77);
        memset(p+0x14b0, 0xab, 0x38);
        if (i >= 11) continue;
        word(manager, 0x1450 + i*0x48, i ? 0x400020 : 0x200001);
        word(manager, 0x1458 + i * 0x48, ip[i]);
        int j = i ? 11 - i : 0;
        right.uid[j] = 100 + i;
        right.position[j] = oop[i];
    }
    match_draft();
    split_substitutions();
    double_substitution();
    pending_substitutes();
    full();
    caches();
    calibration();
    keeper();
    ptr(team, 0x180 + 8 * 15, (PePtr)(uintptr_t)8);
    pe_publish(db, &right, NULL);
    run(NULL, 0, false);
    run(actors[0], 0, false);
    word(people[5], 12, 201);
    word(people[6], 12, 202);
    run(actors[9], 0, false);       /* ambiguous XI */
    word(people[6], 12, 106);
    word(match, 0x9d8, 500);
    run(actors[9], 0, true);        /* one unambiguous replacement */
    word(people[5], 12, 105);
    word(match, 0x9d8, 5);          /* reused match address */
    word(manager, 0x1458 + 9 * 0x48, 0);
    run(actors[9], 0, false);
    assert(!pe.oop[0]);
    word(manager, 0x1458 + 9 * 0x48, ip[9]);
    run(actors[9], 0, true);
    run(actors[9], 2, true);
    ptr(team, 0x50, people[0]);
    run(actors[9], 0, false);
    ptr(team, 0x50, db);
    run(actors[11], 0, false);
    word(actors[6], PE_C, 1);
    run(actors[6], 0, false);
    run(actors[8], 0, true);
    actors[5][0xab8] = 8;
    actors[11][0x6c4] = 5;
    actors[7][0x6c4] = 8;
    actors[8][0x6c4] = 7;
    run(actors[11], 0, true);
    ptr(actors[11], 0x1d0, NULL);
    run(actors[11], 1, false);
    ptr(actors[11], 0x1d0, team);
    setenv("FMPRO_PHASE_ENGINE", "0", 1);
    assert(!pe_configure());
    run(actors[8], 0, false);
    pe_log = tmpfile();
    assert(pe_log);
    run(actors[8], 0, false);
    assert(pe.calls[0] == 1 && !pe.swapped && !pe.errors);
    pe_enabled = true;
    run(actors[8], 0, true);
    assert(pe.swapped == 2 && !pe.errors && pe.checked > 0);
    right.uid[1] = right.uid[2];
    pe_publish(db, &right, NULL);
    run(actors[8], 0, false);
    fclose(pe_log);
    return 0;
}
