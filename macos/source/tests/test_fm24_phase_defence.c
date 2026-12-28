#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include "../host/fm24/fm24_phase_engine.h"

static void pure_rules(void) {
    /* Every position including high wide forwards, plus non-canonical masks. */
    static const uint32_t positions[] = {
        1, 4, 8, 0x10, 0x100010, 0x200010, 0x20, 0x40, 0x80, 0x100080, 0x200080,
        0x100, 0x200, 0x400, 0x100400, 0x200400, 0x800, 0x1000, 0x2000, 0x102000,
        0x202000, 0x4000, 0x104000, 0x204000, 0x8000, 0x10000,
        0, 0x300, 0x1800, 0x1b00, 0x400080, UINT32_MAX
    };
    unsigned accepted = 0;
    for (unsigned bit = 0; bit < 64; bit++) {
        uint64_t role = UINT64_C(1) << bit;
        for (size_t i = 0; i < sizeof(positions) / sizeof(*positions); i++) {
            uint32_t pos = positions[i];
            for (size_t j = 0; j < sizeof(positions) / sizeof(*positions); j++) {
                uint32_t work = positions[j];
                for (int zone = 0; zone <= 1; zone++) {
                    for (int pair = 0; pair <= 1; pair++) {
                        bool dm = bit == 16 && i == 8 && pair;
                        bool wide = (bit == 36 && (i == 11 || i == 12))
                                 || (bit == 39 && (i == 16 || i == 17));
                        bool hit = pe_defence_line(role, pos, work, zone, pair);
                        assert(hit == (zone && i == j && (dm || wide)));
                        assert(!pe_defence_line(role | 1, pos, work, zone, pair));
                        accepted += hit;
                        for (uint32_t n = 0; n <= 20; n += 10) {
                            uint32_t expected = n;
                            if (i == j) {
                                if (bit == 32 && i >= 18 && i <= 20) expected = 10;
                                if (bit == 33 && (i == 19 || i == 20)) expected = 10;
                                if ((bit == 40 || bit == 41) && (i == 16 || i == 17)) expected = 12;
                                if (bit == 44 && !n && i >= 21 && i <= 23) expected = 8;
                                if (bit == 45 && !n && (i == 22 || i == 23)) expected = zone ? 13 : 8;
                            }
                            assert(pe_defence_blend(role, pos, work, 0.0005f, zone, n) == expected);
                            assert(pe_defence_blend(role, pos, work, -14, zone, n) == expected);
                            assert(pe_defence_blend(role, pos, work, 0.00051f, zone, n) == n);
                            assert(pe_defence_blend(role, pos, work, NAN, zone, n) == n);
                            assert(pe_defence_blend(role, pos, work, -INFINITY, zone, n) == n);
                            assert(pe_defence_blend(role | 1, pos, work, 0, zone, n) == n);
                        }
                    }
                }
            }
        }
    }
    assert(accepted == 9);
    assert(!pe_defence_line(0, 0x80, 0x80, true, true));

}

static _Alignas(16) unsigned char actor[PE_ACTOR_SIZE], team[64], opp[64], match[0xe500],
    field[64], history[64], ball[0x1080], left[64], right[64];
static bool zone;
static unsigned queries;

static bool third(PePtr b, PePtr t) {
    assert(b == ball && t == opp);
    queries++;
    return zone;
}

static void put_ptr(PePtr p, size_t i, PePtr v) { memcpy(p + i, &v, sizeof v); }
static void put_word(PePtr p, size_t i, uint32_t v) { memcpy(p + i, &v, sizeof v); }

static void active_guards(void) {
    static PeScope scope;
    pe_scope = &scope;
    scope.solver = actor;
    pe.ready = pe_enabled = true;
    pe.match = match;
    pe.team = team;
    pe.slots[1].player = actor;
    pe.slots[2].player = left;
    pe.slots[3].player = right;
    pe.oop[2] = 0x100010;
    pe.oop[3] = 0x200010;
    actor[0x6c4] = 1;
    actor[0x6f8] = 255;
    put_ptr(actor, 0x1d8, opp);
    put_ptr(match, 0xcdf8, opp);
    put_ptr(match, 0xce58, field);
    put_ptr(match, 0xd2a8, ball);
    put_ptr(ball, 0xd10, match);
    put_ptr(ball, 0x1038, history);
    PeSnapshot *v = &pe.states[0][1];
    static const struct {
        unsigned bit;
        uint32_t pos, native, target;
    } cases[] = {
        {16, 0x80, 0, 1}, {36, 0x100, 0, 1}, {39, 0x1000, 0, 1},
        {32, 0x2000, 14, 10}, {33, 0x102000, 14, 10}, {40, 0x800, 11, 12},
        {41, 0x1000, 11, 12}, {44, 0x4000, 0, 8}, {45, 0x204000, 0, 13}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        uint32_t pos = cases[i].pos, n = cases[i].native, target = cases[i].target;
        bool line = i < 3;
        v->role.key = "test";
        v->source_role = PE_BIT(cases[i].bit);
        put_word(actor, PE_C, pos);
        for (int dir = 0; dir <= 1; dir++) {
            float anchor = dir ? -20 : 20;
            actor[0x1ec] = (unsigned char)dir;
            put_ptr(match, 0xce10, dir ? team : opp);
            zone = true;
#define QUERY() (line ? (unsigned)pe_line_decision(actor, pos, third) : \
                        pe_outlet_decision(actor, pos, anchor, n, third))
            assert(QUERY() == target);
            for (int bit = 0; bit < 64; bit++) {
                v->manual = PE_BIT(bit);
                uint32_t expected = line && !(v->manual & FM24_PI_MARK_MASK) ? target : n;
                assert(QUERY() == expected);
            }
            v->manual = 0;
            zone = false;
            assert(QUERY() == (line ? 0 : cases[i].bit == 45 ? 8 : target));
            zone = true;
            scope.keeper = true;
            assert(QUERY() == n);
            scope.keeper = false;
            scope.phase = 1;
            assert(QUERY() == n);
            scope.phase = 0;
            scope.solver = left;
            assert(QUERY() == n);
            scope.solver = actor;
            put_ptr(match, 0xcdf8, team);
            assert(QUERY() == n);
            put_ptr(match, 0xcdf8, opp);
            put_ptr(actor, 0x6d0, left);
            assert(QUERY() == n);
            put_ptr(actor, 0x6d0, NULL);
            actor[0x6f8] = 3;
            assert(QUERY() == n);
            actor[0x6f8] = 255;
            put_word(actor, 0x6e8, 8);
            assert(QUERY() == n);
            put_word(actor, 0x6e8, 0);
            if (!line) {
                actor[0x119a] = 1;
                assert(QUERY() == n);
                actor[0x119a] = 0;
                match[0xa95] = 1;
                assert(QUERY() == n);
                match[0xa95] = 0;
                match[0xa96] = 1;
                assert(QUERY() == n);
                match[0xa96] = 0;
                actor[0x1ec] = !dir;
                assert(QUERY() == n);
                actor[0x1ec] = (unsigned char)dir;
            } else if (pos == 0x80) {
                pe.oop[3] = 16;
                assert(!QUERY());
                pe.oop[3] = 0x200010;
            }
            put_word(match, 0x9d8, 480);
            put_word(ball, 0xd2c, 480);
            unsigned q = queries;
            assert(QUERY() == n && queries == q);
            put_word(ball, 0xd2c, 479);
            assert(QUERY() == target);
            put_word(match, 0x9d8, 0);
            put_word(ball, 0xd2c, 0);
#undef QUERY
        }
    }
    // Both paths of the native work-position lookup, with or without a fullback.
    v->role.key = "OPPressingWingBack";
    v->source_role = PE_BIT(13);
    for (unsigned pos = 32; pos <= 64; pos *= 2) {
        put_word(actor, PE_C, pos);
        v->work.c = pos;
        for (int dir = 0; dir <= 1; ++dir) {
            actor[0x1ec] = (unsigned char)dir;
            put_ptr(match, 0xce10, dir ? team : opp);
            float x = (dir == (pos == 64)) ? -8.0f : 8.0f;
            memcpy(ball + 0xd00, &x, sizeof x);
            zone = false;
#define WING() pe_wing_decision(actor, pos, third)
            assert(WING() == 2 && pe_wing_decision(actor, pos >> 3, third) == 2);
            assert(!pe_wing_decision(actor, 16, third));
            assert(pe_wing_factor(PE_BIT(13), pos, pos, 0, -x, dir) == 0);
            assert(pe_wing_factor(PE_BIT(13), pos, pos >> 3, 0, -x, dir) == 1);
            assert(pe_wing_factor(PE_BIT(13), pos, pos, 0, 0, dir) == (pos == 32 ? 2u : 0u));
            assert(!pe_wing_factor(PE_BIT(13), pos, pos, 0, INFINITY, dir));
            for (int b = 0; b < 64; ++b) {
                v->manual = PE_BIT(b);
                assert(!WING());
                v->manual = 0;
                assert(pe_wing_factor(PE_BIT(b), pos, pos, 0, x, dir) == (b == 13 ? 2u : 0u));
            }
            zone = true;
            assert(!WING());
            zone = false;
            put_ptr(match, 0xcdf8, team);
            assert(!WING());
            put_ptr(match, 0xcdf8, opp);
            scope.phase = 1;
            assert(!WING());
            scope.phase = 0;
            scope.keeper = true;
            assert(!WING());
            scope.keeper = false;
            put_ptr(actor, 0x6d0, left);
            assert(!WING());
            put_ptr(actor, 0x6d0, NULL);
            match[0xa96] = 1;
            assert(!WING());
            match[0xa96] = 0;
            assert(WING() == 2);
#undef WING
        }
    }
    pe_scope = NULL;
}

int main(void) {
    pure_rules();
    active_guards();
    puts("FM24 OOP line and outlet guards OK");
    return 0;
}
