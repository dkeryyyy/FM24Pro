#include "../host/fm24/fm24_phase_coordination.h"
#include <assert.h>

static uint32_t bits(float x) {
    uint32_t u;
    memcpy(&u, &x, sizeof u);
    return u;
}

static void keeper_ip(void) {
    const char *keys[] = {"BallPlayingGoalkeeper", "Goalkeeper", "NoNonsenseGoalkeeper",
                          "OPGoalkeeper", "OPSweeperKeeper", "OPLineKeeper", NULL};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; ++i)
        assert(pe_keeper_ip_bpg(keys[i], 14, 50) == (i == 0));
    assert(!pe_keeper_ip_bpg(keys[0], 13, 50) && !pe_keeper_ip_bpg(keys[0], 14, 51));
    assert(bits(10.973f) == 0x412f9168 && bits(pe_keeper_ip_offset(10.973f)) == 0x40af9097);
    assert(bits(.15f * 3) == 0x3ee66667);
    assert(bits(pe_keeper_ip_scale(.15f * 3, .15f, 3)) == 0x3f100000);
    assert(bits(pe_keeper_ip_scale(.15f * 3.5f, .15f, 3.5f)) == 0x3f280001);
    for (int i = 4; i <= 8; ++i)
        assert(bits(pe_keeper_ip_scale(.15f * i, .15f, i)) == 0x3f400000);
    assert(pe_keeper_ip_scale(.15f * 2, .15f, 2) == .15f * 2);
    assert(pe_keeper_ip_scale(.2f * 3, .2f, 3) == .2f * 3);
    assert(pe_keeper_ip_scale(.15f * 9, .15f, 9) == .15f * 9);
    assert(pe_keeper_ip_scale(.45f, .15f, 3) == .45f);  /* one ULP below native */
    const float invalid[] = {NAN, INFINITY, -INFINITY, -0.f, nextafterf(10.973f, 0)};
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        float v = invalid[i];
        assert(bits(pe_keeper_ip_offset(v)) == bits(v));
        assert(bits(pe_keeper_ip_scale(v, .15f, 3)) == bits(v));
        assert(pe_keeper_ip_scale(.6f, v, 4) == .6f);
        assert(pe_keeper_ip_scale(.6f, .15f, v) == .6f);
    }
}

static void transition(void) {
    for (unsigned m = 1; m <= 7; ++m) {
        for (unsigned state = 0; state < 4; ++state) {
            for (int sign = -1; sign <= 1; ++sign) {
                unsigned limit = m < 3 || sign < 0 ? 8 : m < 5 ? 12 : 20;
                if (!state) limit /= 2;
                assert(pe_shape_delay(m,sign,state) == limit);
                PeShapeClock c = {0};
                pe_shape_step(&c,96,1,93,m,sign,state,0,true);
                assert(c.valid && c.ip);
                pe_shape_step(&c,97,0,96,m,sign,state,0,true);
                pe_shape_step(&c,98,-1,96,m,sign,state,0,true);
                assert(c.valid && c.ip);
                pe_shape_step(&c,100,0,100-limit,m,sign,state,0,true);
                assert(c.valid && c.ip); /* equality does not exit */
                pe_shape_step(&c,104,0,103-limit,m,sign,state,0,true);
                assert(c.valid && !c.ip);
                pe_shape_step(&c,104,1,104,m,sign,state,0,true);
                assert(!c.ip); /* a second actor cannot switch the XI */
                pe_shape_step(&c,108,1,104,m,sign,state,0,true);
                assert(c.ip);
                pe_shape_step(&c,109,0,108,m,sign,state,0,false);
                assert(!c.valid);
            }
        }
    }
    PeShapeClock c = {0};
    pe_shape_step(&c,116,1,112,4,0,0,1,true);
    pe_shape_step(&c,117,0,116,4,0,0,0,true);
    assert(!c.valid);
    pe_shape_step(&c,120,0,109,4,0,0,1,true);
    assert(c.valid && !c.ip);
    pe_shape_step(&c,125,0,109,4,0,0,1,true);
    assert(!c.valid);
    pe_shape_step(&c,128,1,128,4,0,0,1,true);
    pe_shape_step(&c,103,-1,100,4,0,0,1,true);
    assert(!c.valid);
    pe_shape_step(&c,104,1,106,4,0,0,1,true);
    assert(!c.valid);
    pe_shape_step(&c,108,1,106,4,NAN,0,1,true);
    assert(!c.valid);
}

int main(void) {
    keeper_ip();
    transition();
    for (unsigned i = 0; i < 20; ++i) {
        uint32_t pos = 1u << i;
        for (unsigned press = 1; press <= 20; ++press) {
            bool applies = i >= 2 && i <= 7;
            assert(pe_cover_stop(pos,1,41,30,6+press,press) == applies);
            assert(!pe_cover_stop(pos,1,40,30,6+press,press));
            assert(!pe_cover_stop(pos,1,30,10,6+press,press));
            assert(!pe_cover_stop(pos,0,41,30,6+press,press));
            assert(!pe_cover_stop(pos,1,41,30,5+press,press));
            assert(!pe_cover_stop(pos,1,41,30,NAN,press));
        }
    }
    assert(!pe_cover_stop(0x200010,1,INFINITY,4,40,11));
    assert(pe_cover_stop(0x100080,1,43,22,15,9));
    assert(!pe_cover_stop(0x100080,1,43,22,15,10));
    for (unsigned i=1;i<=20;i++) {
        float b=(40-i)*.5f/100.f;
        assert(pe_keeper_scale(53,i,1,1.5f*b)==2*b);
        assert(pe_keeper_scale(54,i,0,b)==.75f*b);
        assert(pe_keeper_scale(54,i,1,1.5f*b)==1.5f*b);
        assert(pe_keeper_scale(53,i,-1,b)==b);
        assert(pe_keeper_scale(52,i,2,b)==b);
        assert(pe_keeper_scale(54,i,NAN,b)==b);
    }
}
