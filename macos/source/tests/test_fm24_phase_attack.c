#include <assert.h>
#include "../host/fm24/fm24_phase_attack.h"

enum {
    BRIDGE_HOLD = 0x467cc14, BRIDGE_ROAM = 0x467cc24,
    SOLVER_HOLD = 0x46cc098, SOLVER_CHANNEL = 0x46cc0a8, SOLVER_ROAM = 0x46cc0b8,
    DM = 0x80, DML = 0x100080, DMR = 0x200080, MCL = 0x100400, AMC = 0x2000
};

static void readers(void) {
    for (int bridge = 0; bridge <= 1; ++bridge) {
        uintptr_t hold = bridge ? BRIDGE_HOLD : SOLVER_HOLD;
        uintptr_t roam = bridge ? BRIDGE_ROAM : SOLVER_ROAM;
        for (int i = 0; i < 3; ++i) {
            uint64_t role = (uint64_t[]){PE_BIT(4),PE_BIT(15),PE_BIT(35)}[i];
            assert(pe_attack_query(hold,23,1,role,0,0,0,DM));
            assert(!pe_attack_query(hold,23,1,role,PE_BIT(22),PE_BIT(22),0,DML));
            assert(!pe_attack_query(hold,23,0,role,0,0,0,DM));
            assert(!pe_attack_query(hold+4,23,1,role,0,0,0,DM));
            assert(!pe_attack_query(hold,24,1,role,0,0,0,DM));
        }
        assert(pe_attack_query(roam,24,1,PE_BIT(16),0,0,0,DMR));
        assert(!pe_attack_query(roam,24,1,PE_BIT(16),PE_BIT(23),0,0,DMR));
        assert(!pe_attack_query(roam,24,1,PE_BIT(16),0,0,0,MCL));
        assert(pe_attack_query(roam,24,1,PE_BIT(32),0,0,0,AMC) == bridge);
        assert(pe_attack_query(roam,24,1,PE_BIT(48),PE_BIT(24),0,0,MCL));
        assert(!pe_attack_query(hold,23,1,PE_BIT(17),0,PE_BIT(23),0,MCL));
        assert(pe_attack_query(hold,23,1,PE_BIT(17),0,PE_BIT(23),0,AMC) == !bridge);
        assert(pe_attack_query(hold,23,1,PE_BIT(17),PE_BIT(23),PE_BIT(23),0,MCL));
        assert(pe_attack_query(hold,23,1,PE_BIT(17),PE_BIT(42),PE_BIT(23),0,MCL));
        assert(pe_attack_query(hold,23,1,PE_BIT(9),PE_BIT(23),0,0,AMC));
        assert(pe_attack_query(hold,23,1,PE_BIT(56),PE_BIT(23),PE_BIT(27),0,MCL));
        assert(pe_attack_query(hold,23,1,PE_BIT(48),PE_BIT(23),PE_BIT(25),0,MCL));
    }
}

static void isolation(void) {
    const unsigned sites[] = {BRIDGE_HOLD,BRIDGE_ROAM,SOLVER_HOLD,SOLVER_CHANNEL,SOLVER_ROAM};
    const unsigned positions[] = {DM,MCL,AMC,1,0x10,0x8,0x4000,0x300080};
    const unsigned protected[] = {0,11,12,14,18,40,44,52,55};
    for (unsigned i = 0; i < sizeof sites/sizeof *sites; ++i) {
        for (unsigned j = 0; j < sizeof positions/sizeof *positions; ++j) {
            uint32_t p = positions[j];
            for (unsigned k = 1; k <= 35; ++k) {
                for (unsigned yes = 0; yes <= 1; ++yes) {
                    uint64_t pi = yes ? PE_BIT(k) : 0;
                    assert(pe_attack_query(sites[i],k,0,PE_BIT(17),0,pi,UINT64_MAX,p) == yes);
                    assert(pe_attack_query(sites[i],k,1,0,0,pi,UINT64_MAX,p) == yes);
                    assert(pe_attack_query(sites[i],k,1,PE_BIT(17)|PE_BIT(16),0,pi,0,p) == yes);
                    for (size_t z = 0; z < sizeof protected/sizeof *protected; ++z) {
                        uint64_t id = PE_BIT(protected[z]);
                        assert(pe_attack_query(sites[i],k,1,id,PE_BIT(23),pi,PE_BIT(49),p) == yes);
                    }
                }
            }
        }
    }
    assert(!pe_attack_query(SOLVER_CHANNEL,27,1,PE_BIT(9),0,0,PE_BIT(49),AMC));
    assert(pe_attack_query(SOLVER_CHANNEL,27,1,PE_BIT(56),0,PE_BIT(27),PE_BIT(48),AMC));
    assert(!pe_attack_query(SOLVER_ROAM,64,1,PE_BIT(16),0,UINT64_MAX,0,DM));
}

static void channels(void) {
    const uint64_t d = PE_BIT(49);
    for (int bit = 0; bit < 64; ++bit) {
        for (int dir = 0; dir < 2; ++dir) {
            for (int left = 0; left < 2; ++left) {
                const uint32_t p = left ? 0x102000 : 0x202000;
                const float x = left == dir ? -9.0f : 9.0f;
                const uint64_t role = PE_BIT(bit);
                const bool automatic = bit == 9 || bit == 32;
                assert(pe_channel27(role, 0, 0, d, p, p, x, dir) == automatic);
                assert(pe_channel27(role, PE_BIT(27), 0, d, p, p, x, dir) ==
                       (automatic || bit == 41));
                assert(!pe_channel27(role, 0, 0, d, p, p, -x, dir));
                assert(!pe_channel27(role, 0, 0, d, p, p ^ 0x300000, x, dir));
                assert(!pe_channel27(role, 0, 0, d, p, 0x10, x, dir));
                assert(!pe_channel27(role, 0, 0, d, AMC, AMC, x, dir));
                assert(!pe_channel27(role, 0, 0, d, p, p, 0, dir));
                assert(!pe_channel27(role, 0, 0, d, p, p, NAN, dir));
                assert(!pe_channel27(role, 0, 0, d, p, p, x, 255));
                assert(!pe_channel27(role, 0, 0, PE_BIT(48), p, p, x, dir));
                assert(!pe_channel27(role, PE_BIT(22), 0, d, p, p, x, dir));
                assert(!pe_channel27(role, PE_BIT(23), 0, d, p, p, x, dir));
                assert(!pe_channel27(role, 0, PE_BIT(23), d, p, p, x, dir));
                assert(!pe_channel27(role, 0, PE_BIT(27), d, p, p, x, dir));
            }
        }
    }
}

int main(void) {
    channels();
    readers();
    isolation();
    return 0;
}
