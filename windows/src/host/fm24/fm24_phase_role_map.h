#ifndef FMPRO_FM24_PHASE_ROLE_MAP_H
#define FMPRO_FM24_PHASE_ROLE_MAP_H

#include <stdint.h>
#include <string.h>

#define PE_BIT(n) (UINT64_C(1) << (n))
#define PE_ROLE_BITS UINT64_C(0x001ffffbf91fdeff)
#define PE_DUTY_BITS UINT64_C(0x406e00000)

enum {
    FM24_PHASE_FLAG_OUTLET = 1,
    FM24_PHASE_FLAG_TRACKING = 2,
    FM24_PHASE_FLAG_WIDE_COVER = 4,
};

typedef struct {
    const char *key;
    uint8_t role_bit, duty_bit, role_id, duty_id, flags;
    uint64_t extra_pi_mask;
} PeRole;

/* FM27 keys are phase-specific. Destination bit names from 0x8e748c,
 * numbers from calling 0x46d6a20 on each isolated FM24 bit. A role_id in
 * FMPRROL1 is a source BIT MASK, never the number to write to a player. */
#define PE_MAP(key, bit, id, duty, flags, pi) \
    {#key, bit, duty, id, (duty)==21 ? 47 : (duty)==22 ? 50 : (duty)==23 ? 51 : (duty)==25 ? 48 : 49, flags, pi}
#define PE_OUT FM24_PHASE_FLAG_OUTLET
#define PE_TRACK FM24_PHASE_FLAG_TRACKING
#define PE_COVER FM24_PHASE_FLAG_WIDE_COVER
static const PeRole pe_roles[] = {
    /* IP */
    PE_MAP(Goalkeeper,                  0,  1, 21, 0, 0),
    PE_MAP(CentreBack,                  1,  3, 21, 0, 0),
    PE_MAP(FullBack,                    2,  2, 22, 0, 0),
    PE_MAP(WingBack,                    3,  4, 22, 0, 0),
    PE_MAP(DefensiveMidfielder,         4,  5, 21, 0, 0),
    PE_MAP(CentralMidfielder,           5,  6, 22, 0, 0),
    PE_MAP(WideMidfielder,              6,  7, 22, 0, 0),
    PE_MAP(Winger,                      7,  8, 22, 0, 0),
    PE_MAP(AttackingMidfielder,         9, 11, 23, 0, 0),
    PE_MAP(DeepLyingForward,           10, 12, 23, 0, 0),
    PE_MAP(CentreForward,              11, 13, 23, 0, 0),
    PE_MAP(BallPlayingGoalkeeper,      12, 14, 22, 0, PE_BIT(3)),
    PE_MAP(AdvancedCentreBack,         14, 16, 22, 0, 0),
    PE_MAP(DeepLyingPlaymaker,         15, 18, 22, 0, 0),
    PE_MAP(BoxToBoxMidfielder,         16, 20, 22, 0, 0),
    PE_MAP(AdvancedPlaymaker,          17, 24, 23, 0, PE_BIT(23)),
    PE_MAP(TargetForward,              18, 25, 23, 0, 0),
    PE_MAP(Poacher,                    19, 26, 23, 0, PE_BIT(22)),
    PE_MAP(BallPlayingCentreBack,      24, 17, 21, 0, 0),
    PE_MAP(InsideForward,              27,  9, 23, 0, 0),
    PE_MAP(NoNonsenseCentreBack,       29, 28, 21, 0, 0),
    PE_MAP(ChannelForward,             11, 13, 23, 0, PE_BIT(27) | PE_BIT(22)),
    PE_MAP(FreeRole,                   32, 31, 23, 0, 0),
    PE_MAP(HalfBack,                   35, 33, 21, 0, 0),
    PE_MAP(AdvancedWingBack,            3,  4, 23, 0, 0),
    PE_MAP(FalseNine,                  40, 39, 22, 0, PE_BIT(23)),
    PE_MAP(SecondStriker,              41, 40, 23, 0, 0),
    PE_MAP(PlaymakingWinger,           43, 41, 22, 0, PE_BIT(23)),
    PE_MAP(InsideWingBack,             44, 42, 21, 0, 0),
    PE_MAP(WideForward,                45, 43, 23, 0, PE_BIT(1) | PE_BIT(22)),
    PE_MAP(BoxToBoxPlaymaker,          46, 44, 22, 0, PE_BIT(23)),
    PE_MAP(WideCentralMidfielder,      48, 22, 22, 0, PE_BIT(25)),
    PE_MAP(InsideWinger,               49, 10, 22, 0, 0),
    PE_MAP(WideCentreBack,             51, 45, 21, 0, 0),
    PE_MAP(InsideFullBack,             52, 46, 21, 0, 0),
    PE_MAP(NoNonsenseGoalkeeper,        0,  1, 21, 0, PE_BIT(4) | PE_BIT(14)),
    PE_MAP(OverlappingCentreBack,      51, 45, 23, 0, 0),
    PE_MAP(PlaymakingWingBack,         38, 36, 22, 0, PE_BIT(24)),
    PE_MAP(ChannelMidfielder,           5,  6, 23, 0, PE_BIT(27)),
    PE_MAP(MidfieldPlaymaker,          17, 24, 22, 0, 0),
    /* OOP. CD stopper/cover use native duty bits 25/26. WCB has D/S/A. */
    PE_MAP(OPGoalkeeper,                       0,  1, 21, 0, 0),
    PE_MAP(OPSweeperKeeper,                   12, 14, 23, 0, 0),
    PE_MAP(OPLineKeeper,                       0,  1, 21, 0, 0),
    PE_MAP(OPCentreBack,                       1,  3, 21, 0, 0),
    PE_MAP(OPStoppingCentreBack,               1,  3, 25, 0, PE_BIT(29)),
    PE_MAP(OPCoveringCentreBack,               1,  3, 26, 0, PE_BIT(30)),
    PE_MAP(OPWideCentreBack,                  51, 45, 21, 0, 0),
    PE_MAP(OPStoppingWideCentreBack,          51, 45, 22, 0, PE_BIT(29)),
    PE_MAP(OPCoveringWideCentreBack,          51, 45, 21, 0, PE_BIT(30)),
    PE_MAP(OPFullBack,                         2,  2, 21, 0, 0),
    PE_MAP(OPPressingFullBack,                 2,  2, 22, 0, PE_BIT(29)),
    PE_MAP(OPHoldingFullBack,                  2,  2, 21, 0, PE_BIT(30)),
    PE_MAP(OPWingBack,                         3,  4, 21, 0, 0),
    PE_MAP(OPPressingWingBack,                 3,  4, 22, 0, PE_BIT(29)),
    PE_MAP(OPHoldingWingBack,                  3,  4, 21, 0, PE_BIT(30)),
    PE_MAP(OPDefensiveMidfielder,              4,  5, 21, 0, 0),
    PE_MAP(OPDroppingDefensiveMidfielder,     35, 33, 21, 0, 0),
    PE_MAP(OPPressingDefensiveMidfielder,      4,  5, 22, 0, PE_BIT(29)),
    PE_MAP(OPScreeningDefensiveMidfielder,     4,  5, 21, 0, PE_BIT(30)),
    PE_MAP(OPWideCoverDefensiveMidfielder,     4,  5, 21, PE_COVER, PE_BIT(33)),
    PE_MAP(OPCentralMidfielder,                5,  6, 22, 0, 0),
    PE_MAP(OPPressingCentralMidfielder,        5,  6, 23, 0, PE_BIT(29)),
    PE_MAP(OPScreeningCentralMidfielder,       5,  6, 21, 0, PE_BIT(30)),
    PE_MAP(OPWideCoverCentralMidfielder,      48, 22, 22, PE_COVER, PE_BIT(33)),
    PE_MAP(OPAttackingMidfielder,              9, 11, 22, 0, 0),
    PE_MAP(OPTrackingAttackingMidfielder,      9, 11, 22, PE_TRACK, PE_BIT(33)),
    PE_MAP(OPCentralOutletAttackingMidfielder, 9, 11, 23, PE_OUT, 0),
    PE_MAP(OPSplittingOutletAttackingMidfielder,9,11, 23, PE_OUT, PE_BIT(27)),
    PE_MAP(OPWideMidfielder,                   6,  7, 22, 0, 0),
    PE_MAP(OPTrackingWideMidfielder,           6,  7, 21, PE_TRACK, PE_BIT(33)),
    PE_MAP(OPWideOutletWideMidfielder,         6,  7, 23, PE_OUT, PE_BIT(25)),
    PE_MAP(OPWinger,                           7,  8, 22, 0, 0),
    PE_MAP(OPTrackingWinger,                  30, 29, 21, PE_TRACK, PE_BIT(33)),
    PE_MAP(OPInsideOutletWinger,              27,  9, 23, PE_OUT, PE_BIT(26)),
    PE_MAP(OPWideOutletWinger,                 7,  8, 23, PE_OUT, PE_BIT(25)),
    PE_MAP(OPCentreForward,                   10, 12, 22, 0, 0),
    PE_MAP(OPTrackingCentreForward,           31, 30, 21, PE_TRACK, PE_BIT(33)),
    PE_MAP(OPCentralOutletCentreForward,      19, 26, 23, PE_OUT, 0),
    PE_MAP(OPSplittingOutletCentreForward,    11, 13, 23, PE_OUT, PE_BIT(27)),
};
#undef PE_MAP
#undef PE_OUT
#undef PE_TRACK
#undef PE_COVER
_Static_assert(sizeof pe_roles / sizeof *pe_roles == 79, "FM27 catalogue size");

static inline PeRole pe_role(const char *key, uint32_t pos) {
    for (size_t i = 0; key && i < sizeof pe_roles / sizeof *pe_roles; ++i) {
        if (strcmp(pe_roles[i].key, key)) continue;
        PeRole r = pe_roles[i];
        if ((pos & 0x2000) && !strcmp(key, "ChannelMidfielder")) {
            r.role_bit = 9;
            r.role_id = 11;
        }
        return r;
    }
    return (PeRole){0};
}

static inline uint8_t pe_outlet_press(unsigned m, uint64_t pi) {
    /* FM27 0x492d4a4, neutral team instructions, m=1..7. */
    int v = m == 7 ? 4 : m == 1 || m == 2 ? 2 : 3;
    if (pi & PE_BIT(29)) v += 5;
    if (pi & PE_BIT(30)) v -= 5;
    return v < 1 ? 1 : v > 20 ? 20 : v;
}
#endif
