/* fm24pro_hook.h — FM24Pro Windows x64 hook bridge (Phase-3D, hardened).
 *
 * Targets: Epic Windows FM24 24.4.2+2081827, fm.exe.
 *
 * Phase-3D hardening (per win-ui/reports/防御审阅.md and
 * win-ui/diagnostics/契约.md):
 *   - Triple integrity gate: fm.exe + data/game/panels.fmf +
 *     data/game/skins.fmf SHA-256 must all match, else the proxy forwards
 *     only and no hook arms (safe bypass).
 *   - Definitive solver ABI (disassembly-verified, see HARDENING.md):
 *       bool __fastcall solver(uint8_t *actor,      // rcx
 *                               uint8_t *ref_struct, // rdx
 *                               uint32_t a3,         // r8d
 *                               uint32_t a4)         // r9d
 *     FOUR register arguments, NO stack argument, returns bool in AL.
 *     Verified: the solver body never reads the incoming stack-arg region
 *     ([rsp+0x150..0x1a0] after its 8-push + sub-rsp,0x118 prologue), its
 *     prologue saves exactly rcx/rdx/r8d/r9d, and all five call sites set
 *     exactly four register arguments (r9d comes from the host function's
 *     own local [rsp+0x44], a per-call flag). The Mac 5-arg PeSolver
 *     convention does NOT apply on Windows.
 *   - SRWLOCK-guarded state, idempotent init, full rollback on failure.
 *   - Optional read-only observe mode: the detour logs and forwards to the
 *     native solver without writing any game memory. Active dual-phase
 *     projection is enabled on matching builds by default.
 *   - phase-read/1 JSONL diagnostics compatible with
 *     win-ui/diagnostics/check.py.
 *
 * Build (Zig 0.14.1): see build.sh
 */
#ifndef FM24PRO_HOOK_H
#define FM24PRO_HOOK_H

#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

/* ---- verified binary identity (triple gate) --------------------------- */
#define FM24_IMAGE_BASE        0x140000000ull
#define FM24_EXPECT_BUILD      "24.4.2+2081827"
#define FM24_EXPECT_ARCH       "AMD64"
#define FM24_EXPECT_EXE_SHA    \
    "33e8a2e48c4986f2a15e11c4c93aca1199029d66b19bd765403eb22dea265378"
#define FM24_EXPECT_PANELS_SHA \
    "c2b2bbdf05c20127467f6df7688d2fd9dd70dcec42c1f403a311c2825977881f"
#define FM24_EXPECT_SKINS_SHA  \
    "da263197e5cf6b812de6496c88cac2b6bc36a2293adff9d3b62bfea8719a6685"

/* ---- verified structure anchors (work/win-hook-map.md) ---------------- */
#define FM24_RTTI_POOL_RVA     0x6264000u
#define FM24_RTTI_POOL_COUNT   12431u
#define FM24_TI_VFTABLE_IMAGE  0x14583FA0ull
#define FM24_EXCEPT_DIR_RVA    0x1D3FF000u
#define FM24_EXCEPT_COUNT      167866u
#define FM24_SDATA_RVA         0x1000u
#define FM24_SDATA_SIZE        0x557DE00u
#define FM24_ARCH_RVA          0x66F4000u
#define FM24_ARCH_SIZE         0x16631600u

/* Epic movement at 44beea0 has five arguments (phase in R9B).
 * 44f8b30 consumes a clock and flags. Direction at +1ec never selects
 * a phase. Match ownership at +ce08 takes priority on decision paths. */
#define FM24_WIN_MOVEMENT_RVA 0x44BEEA0u
#define FM24_WIN_PESOLVE_HOST_RVA   0x44F3B70u  /* 18,619 B; actor in r13 */
#define FM24_WIN_SOLVER_RVA         0x44F8B30u  /* 4-arg, returns bool    */
#define FM24_WIN_SITE_PRIMARY_RVA   0x44F59F6u
#define FM24_WIN_SITE_OPPOSITE_RVA  0x44F5B76u

/* actor model offsets (engine-verified, shared C++ layout). */
#define FM24_ACTOR_MATCH_OFF   0x1C8u   /* match pointer   (live-confirmed) */
#define FM24_ACTOR_TEAM_OFF    0x1D0u   /* team pointer    (live-confirmed) */
#define FM24_ACTOR_OPP_OFF     0x1D8u   /* opposing team   */
#define FM24_ACTOR_SLOT_OFF     0x6BCu  /* signed tactic index, 0..10 */
#define FM24_ACTOR_DIRECTION_OFF 0x1ECu
#define FM24_ACTOR_POSS_OFF     0x1864u /* fallback, 44b4023 */
#define FM24_ACTOR_XYZ_OFF      0x180u
#define FM24_MATCH_TICK_OFF     0x9E8u
#define FM24_MATCH_BALL_OFF     0xCE08u /* possession team */

/* ---- Phase-4B calibration candidates (disassembly-derived) ------------- */
/* Real match clock: match -> +0xD2B8 (match-state obj) -> +0xD10 (clock obj)
 * -> +0x9E8 (tick). The solver compares its time arg against exactly this:
 *   mov rax,[rbx+0xd10]; mov eax,[rax+0x9e8]; cmp eax, r13d(time arg).
 * match+0xD2B8 also carries +0xD18 (a count) and an 0x340-stride array. */
#define FM24_MATCH_STATE_OFF     0xD2B8u  /* match-state object pointer   */
#define FM24_MSTATE_CLOCK_OFF    0xD10u   /* +0xD10 -> clock object       */
#define FM24_MSTATE_COUNT_OFF    0xD18u   /* +0xD18 -> count (cmp arg4)   */
#define FM24_CLOCK_TICK_OFF      0x9E8u   /* clock obj +0x9E8 -> tick     */
/* actor slot/flag candidates (the host reads these, not 0x6C4): */
#define FM24_ACTOR_SLOT_CAND_OFF 0x186Cu  /* dword, host: cmp [actor+186C],0xB */
#define FM24_ACTOR_FLAG1_OFF     0x119Cu  /* byte, host: cmp [actor+119C],0  */
#define FM24_ACTOR_FLAG2_OFF     0x1870u  /* byte, host/solver read it       */
#define FM24_ACTOR_ANGLE_OFF     0x1A8u   /* word angle (cmp vs 0x168=360)   */
#define FM24_ACTOR_CACHE_OFF     0x248u   /* dword cache (getter 0x43F9200,
                                           * alt +0x250 gated by +0x24F)     */
/* team -> tactics / XI (DeepSeek disassembly-verified Windows Epic 24.4.2):
 *  - team + 0x138 = tactics controller `g` (NOT +0x140!)
 *  - team + 0x178 + i*8 = roster actor pointer array, count byte at team+0x3C1
 *  - g + 0x1430 = PE_TACTIC (Mac +0x1420), g + 0x1460 = PE_SLOT (Mac +0x1450) */
#define FM24_TEAM_TACTICS_OFF    0x138u   /* Win: g = team[0x138] tactics ctl */
#define FM24_TEAM_XI_OFF         0x178u   /* Win: team[0x178 + i*8] roster    */
#define FM24_TEAM_COUNT_OFF      0x3C1u   /* Win: signed byte roster count    */
#define FM24_TACTIC_INSN_OFF     0x1430u  /* Win PE_TACTIC (g + 0x1430)       */
#define FM24_TACTIC_SLOT_OFF     0x1460u  /* Win PE_SLOT  (g + 0x1460, +0x48*) */
#define FM24_TACTIC_SLOT_STRIDE  0x48u

/* The roster index and tactical slot may differ after substitutions. */
#define FM24_ACTOR_PERSON_INDEX_OFF 0x54u /* check via FindPerson + PE_ACTOR_UID */
#define FM24_PERSON_UID_OFF      0xCu
#define FM24_ACTOR_PHASE_OFF     FM24_ACTOR_POSS_OFF
#define FM24_TEAM_DB_OFF         0x50u   /* db::TEAM identity key (non-zero) */
/* actor tactic-cache cluster (Mac PE_C/PE_B; live-confirmed non-zero masks): */
#define FM24_ACTOR_PEC_ROLE_OFF  0x16F0u /* c_role u64 (working role)        */
#define FM24_ACTOR_PEC_OFF       0x16F8u /* c current position                       */
#define FM24_ACTOR_PEB_ROLE_OFF  0x1738u /* b_role u64 (base role)       */
#define FM24_ACTOR_PEB_OFF       0x1740u /* b base position                      */
#define FM24_ACTOR_ROLE_ID_OFF   0x17C8u /* role_id u32 (Mac model)          */
#define FM24_ACTOR_DUTY_ID_OFF   0x17CCu /* duty_id u32 (Mac model)          */
#define FM24_ACTOR_BITS_OFF      0x17D0u /* bits u64 (Mac model)             */
/* team tactics-controller candidates (team+0x140 is zero on Windows): */
#define FM24_TEAM_TACTICS_CAND_A 0x28u
#define FM24_TEAM_TACTICS_CAND_B 0x48u
#define FM24_TEAM_TACTICS_CAND_C 0x58u
#define FM24_TEAM_TACTICS_CAND_D 0x60u

/* ---- public API -------------------------------------------------------- */
typedef struct {
    HMODULE game;
    uint8_t *image;
    uint32_t image_size;
    bool rtti_ready;
    bool funcs_ready;
} Fm24Image;

bool fm24_image_init(Fm24Image *img);

/* RTTI pool / SI registry helpers (Phase-3B; retained for Codex). */
uint8_t *fm24_find_type_info(Fm24Image *img, const char *mangled);
uint8_t *fm24_find_registry_record(Fm24Image *img, uint32_t ti_rva);
int fm24_registry_methods(const uint8_t *rec, uint32_t *out, int max);
bool fm24_func_bounds(Fm24Image *img, uint32_t rva, uint32_t *start, uint32_t *end);

/* x64 inline hook with full RIP/rel32 relocation. */
typedef struct {
    void *target;
    void *detour;
    void *trampoline;
    uint8_t backup[32];
    int stolen;
    bool installed;
} Fm24Hook2;
bool fm24_hook_install2(Fm24Image *img, Fm24Hook2 *h, void *target, void *detour);
bool fm24_hook_remove2(Fm24Image *img, Fm24Hook2 *h);

/* Definitive native solver signature (4 register args, returns bool). */
typedef bool (*Fm24NativeSolver)(uint8_t *actor, uint8_t *ref_struct,
                                 uint32_t a3, uint32_t a4);

/* Bridge lifecycle. fm24_bridge_init_ex returns 0 on success (hooks armed
 * or safe bypass), non-zero on a setup failure. Idempotent. */
int fm24_bridge_init_ex(void);
void fm24_bridge_shutdown(void);

#endif /* FM24PRO_HOOK_H */
