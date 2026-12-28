#ifndef FMPRO_FM24_PREMATCH_BRIEFING_NATIVE_H
#define FMPRO_FM24_PREMATCH_BRIEFING_NATIVE_H

#include "fm24_ai_tactics.h"
#include "fm27_formation_data.h"
#include "fm24_staff_formations.h"

/* The fixture owns the shirts. A coach supplies only a shape. */
typedef struct {
    uint32_t position[FM24_AI_STARTERS], uid[FM24_AI_STARTERS];
} Fm24BriefingXI;

typedef struct {
    uint16_t slots[FM24_AI_STARTERS];
    uint8_t mentality, fluidity;
} Fm24BriefingCompact;

_Static_assert(sizeof(Fm24BriefingCompact) == 24, "FM24 compact formation");

/* Strip redundant centre and flank flags only for pairing. Keep the
 * original native masks on the source tactic and match actors. */
static inline uint32_t briefing_live_mask(uint32_t mask) {
    mask &= ~0x400000u;
    if (!(mask & (16 | 128 | 1024 | 8192 | 16384))) mask &= ~0x300000u;
    return mask;
}

/* The distance metric can describe wide strikers. FM24 compact tactics cannot. */
static inline const Fm24AiPosition *briefing_position(uint32_t mask) {
    static const Fm24AiPosition wide[] = {
        {"STRW", 0x8000, 0, AI_ST}, {"STLW", 0x10000, 0, AI_ST}
    };
    if (mask == 0x8000 || mask == 0x10000) return &wide[mask == 0x10000];
    return fm24_ai_position_by_mask(mask);
}

/* Distances are only used to pair players. PITCH_WITH_TACTICS lays out
 * the actual shirts using the full position mask, including L/C/R. */
static inline int briefing_line(const Fm24AiPosition *p) {
    static const int rows[] = {0, 1, 1, 2, 2, 3, 3, 4, 4, 5};
    return rows[p->line];
}

static inline int briefing_lane(const Fm24AiPosition *p) {
    if (p->mask == 0x8000) return 2;
    if (p->mask == 0x10000) return -2;
    switch (p->line) {
        case AI_FB: case AI_WB: case AI_WM: case AI_WA:
            return p->name[strlen(p->name) - 1] == 'R' ? 2 : -2;
        default:
            return (p->mask & 0x200000) ? 1 : (p->mask & 0x100000) ? -1 : 0;
    }
}

/* Assign all eleven together. A shared UID outranks any distance, and
 * nobody can displace a keeper. The second phase follows the first
 * phase's matched identities when supplied. */
static inline bool briefing_assign(const Fm24BriefingXI *xi, const Fm24AiPhase *phase,
                                   uint8_t order[FM24_AI_STARTERS]) {
    enum { N = FM24_AI_STARTERS, STATES = 1 << N };
    int cost[N][N];
    for (int i = 0; i < N; ++i) {
        const Fm24AiPosition *from = briefing_position(xi->position[i]);
        if (!from) return false;
        for (int j = 0; j < N; ++j) {
            const Fm24AiSlot *slot = &phase->slots[j];
            const Fm24AiPosition *to = briefing_position(slot->position);
            if (!to) return false;
            int dx = briefing_lane(from) - briefing_lane(to);
            int dy = briefing_line(from) - briefing_line(to);
            int distance = dx * dx + dy * dy;
            /* Only templates lack UIDs. On equal total distance keep the
             * back line and pivots in their lanes, then preserve exact
             * positions. Each tie-break contributes at most N across the XI. */
            if (!slot->uid) {
                bool change_lane = dx && (briefing_line(from) <= 2 || briefing_line(to) <= 2);
                distance = (distance * (N + 1) + change_lane) * (N + 1) + (from->mask != to->mask);
            } else if (xi->uid[i] && xi->uid[i] != slot->uid) distance += 512;
            cost[i][j] = (from->line == AI_GK) != (to->line == AI_GK) ? -1 : distance;
        }
    }
    int best[STATES] = {0};
    uint8_t last[STATES];
    for (unsigned mask = 1; mask < STATES; ++mask) {
        int i = __builtin_popcount(mask) - 1;
        best[mask] = INT32_MAX;
        for (unsigned bits = mask; bits; bits &= bits - 1) {
            int j = __builtin_ctz(bits);
            int prev = best[mask ^ (1u << j)];
            if (cost[i][j] >= 0 && prev != INT32_MAX && prev + cost[i][j] < best[mask]) {
                best[mask] = prev + cost[i][j];
                last[mask] = (uint8_t)j;
            }
        }
    }
    if (best[STATES - 1] == INT32_MAX) return false;
    unsigned mask = STATES - 1;
    for (int i = N - 1; i >= 0; --i) {
        order[i] = last[mask];
        mask ^= 1u << order[i];
    }
    return true;
}

static inline bool briefing_pair(const Fm24BriefingXI *xi, Fm24AiTactics *tactics) {
    Fm24BriefingXI current = *xi;
    Fm24AiPhase *phases[] = {&tactics->in_possession, &tactics->out_of_possession};
    for (int p = 0; p < 2; ++p) {
        uint8_t order[FM24_AI_STARTERS];
        Fm24AiPhase original = *phases[p];
        if (!briefing_assign(&current, &original, order)) return false;
        for (int i = 0; i < FM24_AI_STARTERS; ++i) {
            Fm24AiSlot slot = original.slots[order[i]];
            if (p && current.uid[i] != slot.uid) return false;
            phases[p]->slots[i] = slot;
            current.position[i] = slot.position;
            current.uid[i] = slot.uid;
        }
    }
    return true;
}

/* Same ordering as fmpro.fm27_formations.match_formation: line counts,
 * base positions, exact lanes, then formation id. The input can be a
 * customised FM24 shape, so don't infer a formation from its name. */
static inline int briefing_shape_score(const Fm24BriefingXI *xi, const Fm24AiPhase *shape) {
    int rows[6] = {0}, bases[32] = {0}, exact = 0;
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        const Fm24AiPosition *a = briefing_position(xi->position[i]);
        const Fm24AiPosition *b = briefing_position(shape->slots[i].position);
        if (!a || !b) return INT32_MAX;
        ++rows[briefing_line(a)];
        --rows[briefing_line(b)];
        ++bases[__builtin_ctz(a->mask)];
        --bases[__builtin_ctz(b->mask)];
        for (int j = 0; j < FM24_AI_STARTERS; ++j)
            if (a->mask == shape->slots[j].position) ++exact;
    }
    int score = FM24_AI_STARTERS - exact;
    for (int i = 0; i < 32; ++i) if (bases[i] > 0) score += 16 * bases[i];
    for (int i = 0; i < 6; ++i) if (rows[i] > 0) score += 256 * rows[i];
    return score;
}

static inline bool briefing_name(const char *name) {
    int sum = 0;
    for (size_t i = 0; name[i]; ++i) {
        if (i % 2) {
            if (name[i] != '-' || !name[i + 1]) return false;
        } else {
            if (name[i] < '1' || name[i] > '9') return false;
            sum += name[i] - '0';
        }
    }
    return sum == 10;
}

static inline bool briefing_shape(const Fm27Formation *row, Fm24AiPhase *phase, bool compact) {
    *phase = (Fm24AiPhase){.mentality = 4};
    memcpy(phase->formation, row->name, sizeof row->name);
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        Fm24AiSlot *slot = &phase->slots[i];
        slot->position = row->position[i];
        const Fm24AiPosition *p = fm24_ai_position_by_mask(slot->position);
        if (!p) return false;
        if (compact) fm24_ai_role(p, "", "support", slot);
    }
    return true;
}

/* Choose the defensive block from the actual XI. In particular a custom
 * back three must not lose a centre-back to a nearer four-back template.
 * IDs refer to fm27_formations. A settled block may keep its own shape. */
static inline unsigned briefing_family_oop(const Fm24BriefingXI *xi) {
    unsigned lines[AI_ST + 1] = {0};
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        const Fm24AiPosition *p = fm24_ai_position_by_mask(xi->position[i]);
        if (!p) return 0; /* includes FM27-only STRW and STLW */
        ++lines[p->line];
    }
    unsigned dm = lines[AI_DM], mc = lines[AI_MC], am = lines[AI_AM], st = lines[AI_ST];
    if (lines[AI_DC] >= 3 || lines[AI_DC] + lines[AI_FB] + lines[AI_WB] >= 5) {
        if (st == 3) return 47;                    /* 5-2-3 */
        if (st == 2) {
            if (dm) return 30;                     /* 5-1-2-2, keep a screen */
            return am ? 41 : 2;                    /* 5-2-1-2 or flat 5-3-2 */
        }
        /* In a 3-2-4-1 the wide pair drop outside the double pivot.
         * Other lone forwards, including both 35 and 63, get two banks. */
        return am == 2 && lines[AI_WA] == 2 ? 63 : 38; /* 5-2-2-1 or 5-4-1 */
    }

    if (st == 2) {
        /* Keep the double pivot or fold a diamond into it. Otherwise
         * the wide players recover alongside the central midfielders. */
        return dm == 2 || (dm && am) ? 22 : 3;     /* 4-2-2-2 or 4-4-2 */
    }
    if (!st && am == 2) return 3;                  /* two central runners in 4-2-4 */
    if (dm == 1 || (dm == 2 && mc && lines[AI_WA])) return 32; /* 4-1-4-1 */
    if (mc == 3 || st == 3) return 8;              /* 4-5-1 */
    /* In a high 4-2-3-1 the No. 10 joins the press. With deeper pivots
     * or an existing midfield four, keep him behind the striker. */
    return mc == 2 && !lines[AI_WM] && am ? 3 : 16; /* 4-4-2 or 4-4-1-1 */
}

typedef struct {
    const Fm27Formation *oop; /* original slot order for the match board */
    uint32_t source_uid;      /* zero for a family template */
} BriefingChoice;

static inline const Fm27Formation *briefing_formation(unsigned id) {
    for (size_t i = 0; i < sizeof fm27_formations / sizeof *fm27_formations; ++i)
        if (fm27_formations[i].id == id) return &fm27_formations[i];
    return NULL;
}

/* Compare the live XI with the whole catalogue. Only prefer the secondary
 * pair if its IP is a closest match and beats the primary. Unrelated shapes
 * and ties keep the primary. Never use the profile's generated preferences. */
static inline bool briefing_catalogue(const Fm24BriefingXI *xi, const StaffEntry *entry,
                                      Fm24AiTactics *out, BriefingChoice *choice) {
    const Fm27Formation *nearest = NULL;
    int best = INT32_MAX, first = INT32_MAX, second = INT32_MAX;
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        if (!fm24_ai_position_by_mask(xi->position[i]) || (xi->position[i] == 1) != (i == 0))
            return false;
        for (int j = 0; j < i; ++j)
            if (xi->position[i] == xi->position[j] || (xi->uid[i] && xi->uid[i] == xi->uid[j]))
                return false;
    }
    for (size_t i = 0; i < sizeof fm27_formations / sizeof *fm27_formations; ++i) {
        const Fm27Formation *row = &fm27_formations[i];
        Fm24AiPhase shape;
        if (!briefing_shape(row, &shape, false)) continue;
        int score = briefing_shape_score(xi, &shape);
        if (entry && row->id == entry->ids[0]) first = score;
        if (entry && row->id == entry->ids[2]) second = score;
        if (score < best) {
            nearest = row;
            best = score;
            /* IDs 42 and 69 have the same masks in different orders. */
            if (!best && !entry) break;
        }
    }
    if (!nearest) return false;
    out->in_possession = (Fm24AiPhase){.mentality = 4};
    memcpy(out->in_possession.formation, nearest->name, sizeof nearest->name);
    /* Label a custom IP by its nearest shape, but pair from real positions. */
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        Fm24AiSlot *slot = &out->in_possession.slots[i];
        slot->position = xi->position[i];
        fm24_ai_role(fm24_ai_position_by_mask(slot->position), "", "support", slot);
    }
    if (entry) {
        unsigned preferred = second == best && second < first ? 2 : 0;
        for (unsigned i = 0; i < 2; ++i) {
            unsigned pair = i ? 2 - preferred : preferred;
            const Fm27Formation *row = briefing_formation(entry->ids[pair + 1]);
            if (!row || !briefing_shape(row, &out->out_of_possession, true)) continue;
            *choice = (BriefingChoice){row, entry->uid};
            return true;
        }
    }
    const Fm27Formation *row = briefing_formation(briefing_family_oop(xi));
    if (!row || !briefing_shape(row, &out->out_of_possession, true)) return false;
    *choice = (BriefingChoice){row, 0};
    return true;
}

/* Shared by the match solver and both read-only previews. */
static inline const char *pe_ai_default(uint32_t pos, unsigned centre, unsigned dms, unsigned strikers) {
    switch (pos & 0x1ffff) {
        case 1: return "OPGoalkeeper";
        case 4: case 8: return "OPHoldingFullBack";
        case 16: return centre >= 3 && (pos & 0x300000) ? "OPWideCentreBack" : "OPCentreBack";
        case 32: case 64: return "OPWingBack";
        case 128: return dms >= 2 && (pos & 0x200000) ?
                         "OPPressingDefensiveMidfielder" : "OPScreeningDefensiveMidfielder";
        case 256: case 512: return "OPTrackingWideMidfielder";
        case 1024: return "OPCentralMidfielder";
        case 2048: case 4096: case 0x8000: case 0x10000: return "OPTrackingWinger";
        case 8192: return "OPTrackingAttackingMidfielder";
        case 16384:
            if (strikers == 2) return (pos & 0x100000) ?
                "OPTrackingCentreForward" : "OPCentralOutletCentreForward";
            return "OPCentreForward";
        default: return NULL;
    }
}

typedef struct { unsigned centre, dms, strikers; } Fm24AiCounts;

static inline Fm24AiCounts briefing_counts(const Fm24AiPhase *phase) {
    Fm24AiCounts counts = {0};
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        const uint32_t base = phase->slots[i].position & 0x1ffff;
        counts.centre += base == 16;
        counts.dms += base == 128;
        counts.strikers += base == 16384;
    }
    return counts;
}

static inline bool briefing_resolve_for_manager(uint32_t manager_uid, const Fm24BriefingXI *xi,
                                                Fm24AiTactics *out, BriefingChoice *choice) {
    if (!briefing_catalogue(xi, staff_lookup(manager_uid), out, choice)) return false;
    Fm24AiPhase *oop = &out->out_of_possession;
    const Fm24AiCounts n = briefing_counts(oop);
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        Fm24AiSlot *slot = &oop->slots[i];
        const char *key = pe_ai_default(slot->position, n.centre, n.dms, n.strikers);
        if (!key) return false;
        snprintf(slot->role_key, sizeof slot->role_key, "%s", key);
        fm24_ai_role(fm24_ai_position_by_mask(slot->position), key, "support", slot);
    }
    if (!briefing_pair(xi, out)) return false;
    for (int i = 0; i < FM24_AI_STARTERS; ++i)
        out->in_possession.slots[i].uid = oop->slots[i].uid = xi->uid[i];
    return true;
}

static inline bool briefing_resolve(uint32_t manager_uid, const Fm24BriefingXI *xi, Fm24AiTactics *out) {
    BriefingChoice choice;
    return briefing_resolve_for_manager(manager_uid, xi, out, &choice);
}

#ifdef FMPRO_FM24_OVERVIEW_NATIVE
/* FM24 24.4.2 arm64. prLI's +0x210 reads Topt, constructs a
 * PREDICTION_CLIENT_TACTIC and assigns it to otpc at +0x9f5da8.
 * Other opposition reports share this class but not the prLI/pbSw pair. */
enum {
    BRIEFING_PANEL_VTABLE = 0x5011258,
    BRIEFING_PREDICTION_VTABLE = 0x4f57e98,
    BRIEFING_REFRESH = 0x9f5c50,
    BRIEFING_EVENT = 0x9f579c,
    BRIEFING_IN = FOURCC('p','b','S','i'),
    BRIEFING_OUT = FOURCC('p','b','S','o'),
};

typedef struct {
    void *bar, *ip, *oop, *left, *right;
} Fm24BriefingWidgets;

static bool briefing_widgets(void *panel, Fm24BriefingWidgets *ui) {
    if (widget_id(panel) != FOURCC('p','r','L','I')) return false;
    ui->bar = find_descendant(panel, FOURCC('p','b','S','w'));
    if (!ui->bar) return false;
    ui->ip = find_descendant(panel, FOURCC('o','t','p','c'));
    ui->oop = find_descendant(panel, FOURCC('p','b','O','P'));
    ui->left = find_descendant(ui->bar, FOURCC('p','b','I','n'));
    ui->right = find_descendant(ui->bar, FOURCC('p','b','O','u'));
    return ui->left && ui->right && native_tactics_pitch(ui->ip) && native_tactics_pitch(ui->oop);
}

static void briefing_select(const Fm24BriefingWidgets *ui, bool oop) {
    set_slot_hidden(ui->ip, oop);
    set_slot_hidden(ui->oop, !oop);
    overview_set_radio(ui->left, !oop);
    overview_set_radio(ui->right, oop);
}

static bool briefing_event(void *panel, uint32_t id, Fm24CompareEvent *event) {
    Fm24BriefingWidgets ui;
    if ((id == BRIEFING_IN || id == BRIEFING_OUT) && briefing_widgets(panel, &ui) &&
        !NATIVE(WidgetHidden, 0x2ec1ec4)(ui.bar, false)) {
        briefing_select(&ui, id == BRIEFING_OUT);
        return true;
    }
    return NATIVE(WidgetEvent, BRIEFING_EVENT)(panel, id, event);
}

static void *briefing_copy(void *prediction, const Fm24AiPhase *phase) {
    Fm24BriefingCompact compact = {.mentality = phase->mentality, .fluidity = 2};
    for (int i = 0; i < FM24_AI_STARTERS; ++i) compact.slots[i] = phase->slots[i].compact;

    _Alignas(16) unsigned char formation[0x488];
    const uint32_t preset = 0x218;
    NATIVE(FormationConstruct, 0xcb360)(formation, &preset, true);
    NATIVE(FormationUnpack, 0x4442f70)(formation, &compact, false, false);
    /* Same detached base copy as the tactics board. Never assign players,
     * publish a tactic or write through the original prediction. */
    unsigned char *copy = NATIVE(GameAllocate, 0x495999c)(0x4b10);
    if (copy) {
        NATIVE(TacticCopyConstruct, 0x2690e8)(copy, prediction);
        METHOD(TacticReference, copy, 0x38)(copy);
        METHOD(TacticSetMode, copy, 0xb8)(copy, true, true, false);
        copy[0x356] = 0;
        copy[0x4b05] = copy[0x4b06] = 1;
        NATIVE(FormationReplace, 0x20c6f1c)(copy + 0x360, formation);
    }
    destroy_native_formation(formation);
    if (!copy) return NULL;
    const void *installed = native_formation(copy);
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        if (phase_u32(installed, 0x38 + i * 0x48) != phase->slots[i].position) {
            METHOD(TacticReference, copy, 0x40)(copy);
            return NULL;
        }
    }
    return copy;
}

static bool briefing_bind(void *pitch, void *copy) {
    Value value;
    NATIVE(TacticValue, 0xd7930)(&value, &copy);
    METHOD(WidgetProperty, pitch, 0x80)(pitch, TACTIC_PROPERTY, &value);
    destroy_value(&value);
    return pitch_tactic(pitch) == copy;
}

static bool briefing_render(const Fm24BriefingWidgets *ui, void *prediction) {
    const unsigned char *formation = native_formation(prediction);
    if (!formation) return false;
    /* The prediction already belongs to the opposition, home or away. */
    const void *team = phase_ptr(prediction, 0x4a88);
    Fm24BriefingXI xi;
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        xi.position[i] = briefing_live_mask(phase_u32(formation, 0x38 + i * 0x48));
        xi.uid[i] = native_player_uid(prediction, i);
    }
    Fm24AiTactics phases;
    if (!briefing_resolve(native_team_manager_uid(team, NULL), &xi, &phases)) return false;

    void *ip = briefing_copy(prediction, &phases.in_possession);
    void *oop = ip ? briefing_copy(prediction, &phases.out_of_possession) : NULL;
    char left[48], right[48];
    snprintf(left, sizeof left, "有球  %s", phases.in_possession.formation);
    snprintf(right, sizeof right, "无球  %s", phases.out_of_possession.formation);
    /* Bind otpc last. Replacing it releases the stock prediction. Each
     * pitch retains its own model until the next refresh or destruction. */
    bool ready = oop && overview_set_text(ui->left, ROLE_TEXT, left) &&
                 overview_set_text(ui->right, ROLE_TEXT, right) &&
                 briefing_bind(ui->oop, oop) && briefing_bind(ui->ip, ip);
    if (ip) METHOD(TacticReference, ip, 0x40)(ip);
    if (oop) METHOD(TacticReference, oop, 0x40)(oop);
    return ready;
}

static void briefing_refresh(void *panel, const Value *object, const Value *context) {
    NATIVE(WidgetBoundRefresh, BRIEFING_REFRESH)(panel, object, context);
    Fm24BriefingWidgets ui;
    if (!briefing_widgets(panel, &ui)) return;
    void *prediction = pitch_tactic(ui.ip);
    void *previous = pitch_tactic(ui.oop);
    bool fresh = prediction && *(const uintptr_t *)prediction == fm_image + BRIEFING_PREDICTION_VTABLE;
    bool oop = fresh && previous && phase_ptr(previous, 0x4a88) == phase_ptr(prediction, 0x4a88) &&
               !NATIVE(WidgetHidden, 0x2ec1ec4)(ui.oop, false);
    bool ready = fresh && briefing_render(&ui, prediction);
    set_slot_hidden(ui.bar, !ready);
    /* A recycled panel can lose Topt altogether. Never leave the previous
     * opponent's copies visible or use them as a new native prediction. */
    if (!ready && pitch_tactic(ui.oop)) {
        briefing_bind(ui.oop, NULL);
        if (!fresh && prediction && *(const uintptr_t *)prediction == fm_image + TACTIC_VTABLE)
            briefing_bind(ui.ip, NULL);
    }
    briefing_select(&ui, ready && oop);
}

static void install_prematch_briefing(void) {
    const CallbackHook hooks[] = {
        {BRIEFING_PANEL_VTABLE + 0x30, BRIEFING_EVENT, (uintptr_t)briefing_event},
        {BRIEFING_PANEL_VTABLE + 0x210, BRIEFING_REFRESH, (uintptr_t)briefing_refresh},
    };
    install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "pre-match opposition phases");
}
#endif
#endif
