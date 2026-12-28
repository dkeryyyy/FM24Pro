#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include <assert.h>
#include "../host/fm24/fm24_phase_engine.h"

static PeAllocationInput fixture(void) {
    return (PeAllocationInput){
        .pos = {1,4,0x200010,0x100010,8,0x200080,0x100080,0x2000,0x800,0x4000,0x1000},
        .role = {1,PE_BIT(10),PE_BIT(4),PE_BIT(5),PE_BIT(11),PE_BIT(17),PE_BIT(16),
                 PE_BIT(31),PE_BIT(39),PE_BIT(43),PE_BIT(41)},
        .side_known = 1u<<7
    };
}

static void shapes(void) {
    for (unsigned side = 0; side < 2; ++side) {
        PeAllocationInput v = fixture();
        v.lean_left = side << 7;
        PeAllocation a = pe_allocate(&v);
        assert(a.departure && a.work[7] == 128 && a.work[9] == (side ? 0x102000 : 0x202000));
        v.prior_departure = true;
        assert(pe_allocate(&v).work[9] == PE_AM_LINE);
        v.role[7] = PE_BIT(30);
        a = pe_allocate(&v);
        assert(!a.departure && a.work[7] == (side ? 0x202000 : 0x102000));
        assert(a.work[7] != a.work[9] && a.peer[9] == 7 && a.peer[7] == 9);
        v.side_known = 0;
        assert(!pe_allocate(&v).changed);
        v.own_third = true;
        unsigned dm = side ? 6 : 5, cb = side ? 3 : 2;
        v.role[dm] = PE_BIT(16);
        v.role[11-dm] = PE_BIT(17);
        for (unsigned b = 0; b < 2048; b++) {
            v.blocked = b;
            a = pe_allocate(&v);
            unsigned pair = (1u<<dm) | (1u<<cb);
            assert(a.changed == ((b & pair) ? 0 : pair));
            if (a.changed) {
                assert(a.work[dm] == v.pos[cb] && a.work[cb] == 16);
                assert(a.peer[dm] == cb && a.peer[cb] == dm);
            }
        }
        v.blocked = 0;
        v.role[11-dm] = PE_BIT(16);
        assert(!pe_allocate(&v).changed);
        v.own_third = false;
        v.attacking_third = v.push = true;
        v.role[dm] = PE_BIT(17);
        assert(pe_allocate(&v).work[dm] == ((v.pos[dm] & PE_SIDE) | PE_MC_LINE));
        v.uncertain_press = true;
        assert(!pe_allocate(&v).changed);
        v.uncertain_press = false;
        v.role[11-dm] = PE_BIT(17);
        assert(!pe_allocate(&v).changed);
    }
    PeAllocationInput v = fixture();
    v.pos[7] = 0x100400;
    v.pos[5] = 0x200400;
    v.pos[6] = 128;
    v.role[7] = PE_BIT(27);
    v.role[5] = PE_BIT(26);
    v.push = v.attacking_third = true;
    assert(pe_allocate(&v).work[7] == 0x102000);
    v.pos[8] = 0;
    assert(!pe_allocate(&v).changed);
}

static _Alignas(16) unsigned char players[11][PE_ACTOR_SIZE], persons[11][64],
    team[512], opp[512], match[0xe500], field[0x300], manager[0x2000], ball[0x1080], history[64];
static unsigned n;
static int zone;
static bool third(PePtr b, PePtr t) {
    assert(b == ball && (t == team || t == opp));
    ++n;
    return t == team ? zone == 1 : zone == -1;
}
static void ptr(PePtr p, size_t off, PePtr q) { memcpy(p + off, &q, sizeof q); }
static void val(PePtr p, size_t off, unsigned q) { memcpy(p + off, &q, sizeof q); }
static void number(PePtr p, size_t off, float q) { memcpy(p + off, &q, sizeof q); }
static PeScope frame;
static unsigned work(int i) {
    frame.solver = players[i];
    return pe_work_position(players[i], pe.oop[i], third);
}

static void game(void) {
    pe_scope = &frame;
    pe_enabled = pe.has_allocation = pe.ready = true;
    pe.team = team;
    pe.match = match;
    ptr(match,0xcdf8,opp);
    ptr(match,0xce10,team);
    ptr(match,0xce58,field);
    ptr(match,0xd2a8,ball);
    ptr(ball,0xd10,match);
    ptr(ball,0x1038,history);
    ptr(opp,0x140,manager);
    number(field,0x28c,52.5f);
    PeAllocationInput v = fixture();
    for (unsigned i = 0; i < 11; ++i) {
        PePtr p = pe.slots[i].player = players[i];
        pe.oop[i] = v.pos[i];
        pe.states[0][i].role.key = "ok";
        pe.states[0][i].source_role = v.role[i];
        p[0x6c4] = i;
        p[0x6f8] = 255;
        p[0x1ec] = 1;
        ptr(p,0x1d8,opp);
        ptr(p,0x20,persons[i]);
        val(persons[i],12,pe.slots[i].uid = i+1);
        val(p,PE_C,v.pos[i]);
        val(p,PE_B,v.pos[i]);
    }
    val(players[7],0x1614,14);
    val(players[7],0x1618,12);
    static unsigned char original[sizeof players];
    memcpy(original,players,sizeof players);
    pe.tick = 30;
    assert(work(9)==0x202000 && work(7)==128 && n==2);
    ++pe.tick;
    assert(work(7)==128 && work(9)==8192 && n==4);
    pe.tick += 2;
    assert(work(9)==8192);
    pe.tick += 5;
    assert(work(9)==8192);
    pe.tick += 6;
    assert(work(9)==0x202000);
    assert(!memcmp(original,players,sizeof players));
    frame.phase = 1;
    assert(work(9)==16384);
    frame.phase = 0;
    frame.keeper = true;
    assert(work(9)==16384);
    frame.keeper = false;
    assert(work(0)==1);
    pe_enabled = false;
    assert(work(9)==16384);
    pe_enabled = true;
    pe.tick = 5;
    assert(work(9)==0x202000);
    assert(pe_work_position(players[9],0x80,third)==0x80);
    match[0xa95] = 1;
    assert(work(9)==16384 && !pe.plan_valid);
    match[0xa95] = 0;
    zone = -1;
    assert(work(6)==v.pos[3] && work(3)==16);
    pe.states[0][3].manual = PE_BIT(33);
    assert(work(6)==v.pos[6] && work(3)==v.pos[3]);
    pe.states[0][3].manual = 0;
    ptr(players[6],0x6d0,opp);
    assert(work(3)==v.pos[3]);
    ptr(players[6],0x6d0,NULL);
    val(persons[6],12,70);
    assert(work(3)==v.pos[3]);
    val(persons[6],12,7);
    players[3][0x6f8] = 1;
    assert(work(6)==v.pos[6]);
    players[3][0x6f8] = 255;
    zone = 1;
    ++pe.tick;
    number(ball,0xd04,27);
    assert(work(5)==v.pos[5]);
    val(manager,PE_SLOT+8+72,128);
    ++pe.tick;
    number(ball,0xd04,26.25f);
    assert(work(5)==v.pos[5]);
    ++pe.tick;
    number(ball,0xd04,26.251f);
    assert(work(5)==0x200400);
    ++pe.tick;
    number(ball,0xd04,NAN);
    assert(work(5)==v.pos[5]);
    ptr(match,0xcdf8,team);
    assert(work(5)==v.pos[5] && !pe.plan_valid);
    assert(!memcmp(original,players,sizeof players));
}
int main(void) {
    shapes();
    game();
    puts("allocation OK");
    return 0;
}
