/* Complete Windows integration of Codex's win-full-port business layer.
 *
 * Compiled as a separate translation unit from the old Windows host bridge
 * (fm24pro_bridge.c) because the full-port headers intentionally contain the
 * verified Mac business/storage subset while the bridge keeps the hardened
 * pe_* engine and SI hook host.  Every wrapper below uses the full-port
 * headers (never duplicated logic) and is safe to call from the live bridge
 * after its prologue/is_readable guards. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "fm24_phase_engine.h"
#include "fm24_phase_allocation.h"
#include "fm24_phase_attack.h"
#include "fm24_phase_coordination.h"
#include "fm24_phase_defence.h"
#include "fm24_phase_expressive.h"
#include "fm24_phase_lanes.h"
#include "fm24_files.h"
#include "fm24_phase_inmatch.h"
#include "fm24_phase_save.h"
#include "fm24_phase_archive.h"
#include "fm24_phase_calibration.h"
#include "fm24_phase_calibration_data.h"
#include "fm24_phase_role_map.h"
#include "fm24_phase_compare.h"
#include "fm24_phase_lineup.h"
#include "fm24_progression.h"
#include "fm24_team_instructions.h"
#include "fm24_team_instructions_modal.h"
#include "fm24_player_instructions_controls.h"
#include "fm24_player_instructions_visibility.h"
#include "fm24_tactics_roles.h"
#include "fm24_overview_roles.h"
#include "fm24_training_roles.h"
#include "fm24_ai_tactics.h"
#include "fm24_staff_formations.h"
#include "fm27_formation_data.h"
#include "fm27_role_catalog_data.h"
#include "fm27_staff_formations_data.h"
#include "fm27_team_instructions_data.h"
#include "fm27_training_catalog_data.h"
#include "host/fm27_analytics.h"
#include "host/fm27_live_inputs.h"
#include "host/fm27_live_observer.h"
#include "host/fm27_replay.h"
#include "host/fm27_routine.h"
#include "host/fm27_semantics.h"
#include "host/fm27_session.h"
#include "host/fm27_setpiece.h"
#include "host/fm27_settlement.h"
#include "host/fm27_settlement_roster.h"
#include "host/fm27_shout.h"
#include "host/fm27_sub.h"
#include "host/fm27_trajectory.h"
#include "preferences.h"
#include "fm24_platform_abi.h"

#define FPF_ROLES (sizeof fm27_roles / sizeof *fm27_roles)

static const Fm27Role *fpf_role_by_key(const char *key, int *phase_out) {
    if (!key || !*key) return NULL;
    for (size_t i = 0; i < FPF_ROLES; i++) {
        if (!strcmp(fm27_roles[i].key, key)) {
            if (phase_out) *phase_out = (int)fm27_roles[i].phase;
            return &fm27_roles[i];
        }
    }
    return NULL;
}

void fm24pro_fp_catalog(int *roles_ip, int *roles_oop, int *team_instr,
                        int *training_items, int *calibration_programs,
                        int *formations) {
    int ip = 0, oop = 0;
    for (size_t i = 0; i < FPF_ROLES; i++) {
        if (fm27_roles[i].phase == FM27_IN_POSSESSION) ip++; else oop++;
    }
    if (roles_ip) *roles_ip = ip;
    if (roles_oop) *roles_oop = oop;
    if (team_instr) *team_instr = FM27_TI_OPTION_COUNT;
    if (training_items) *training_items = FM27_OOP_TRAINING_COUNT;
    if (calibration_programs)
        *calibration_programs = (int)(sizeof pe_programs / sizeof *pe_programs);
    if (formations) *formations = (int)(sizeof fm27_formations / sizeof *fm27_formations);
}

void fm24pro_fp_health_line(char *out, size_t cap) {
    if (!out || !cap) return;
    int ip = 0, oop = 0, ti = 0, tr = 0, ca = 0, fo = 0;
    fm24pro_fp_catalog(&ip, &oop, &ti, &tr, &ca, &fo);
    char pref[PATH_CAP];
    (void)pref_path("", 0, false, pref); /* keep compat/preferences.c linked/used */
    snprintf(out, cap,
             "full_port catalog: roles_ip=%d roles_oop=%d team_instr=%d training_oop=%d "
             "calibration_programs=%d formations=%d staff=%u compat=1",
             ip, oop, ti, tr, ca, fo, (unsigned)(sizeof staff_index / sizeof *staff_index));
}

int fm24pro_fp_role_menu(uint32_t pitch, uint32_t position, unsigned centre_backs,
                         unsigned dms, char keys[][64], char names[][96], int cap,
                         const char **position_name) {
    if (pitch != FM24_ROLE_LEFT_PITCH && pitch != FM24_ROLE_RIGHT_PITCH) return 0;
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(pitch, position, centre_backs, dms);
    if (position_name) *position_name = menu.position ? menu.position->key : "";
    int n = (int)menu.count;
    if (n > cap) n = cap;
    for (int i = 0; i < n; i++) {
        const Fm27Role *r = &fm27_roles[menu.rows[i]->role_index];
        if (keys) snprintf(keys[i], 64, "%s", r->key);
        if (names) snprintf(names[i], 96, "%s", r->name.chinese);
    }
    return n;
}

int fm24pro_fp_role_menu_data(uint32_t pitch, uint32_t position, unsigned centre_backs,
                              unsigned dms, char keys[][64], char names[][96],
                              char descs[][768], uint64_t *words, uint64_t *role_ids,
                              uint64_t *role_masks, int *phases, int cap,
                              const char **position_name) {
    if (cap < 0 || (pitch != FM24_ROLE_LEFT_PITCH && pitch != FM24_ROLE_RIGHT_PITCH)) {
        if (position_name) *position_name = "";
        return 0;
    }
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(pitch, position, centre_backs, dms);
    if (position_name) *position_name = menu.position ? menu.position->key : "";
    int n = (int)menu.count;
    if (n > cap) n = cap;
    for (int i = 0; i < n; i++) {
        const Fm27Role *r = &fm27_roles[menu.rows[i]->role_index];
        PeRole pr = pe_role(r->key, position);
        if (keys) snprintf(keys[i], 64, "%s", r->key);
        if (names) snprintf(names[i], 96, "%s", r->name.chinese);
        if (descs) {
            const char *d = r->overview_hint_chinese && *r->overview_hint_chinese
                                ? r->overview_hint_chinese : r->description.chinese;
            /* Soft-wrap markers can exceed the fixed row. Prefer complete Chinese text. */
            if (d && strlen(d) >= sizeof descs[i]) d = r->description.chinese;
            snprintf(descs[i], sizeof descs[i], "%s", d && strlen(d) < sizeof descs[i] ? d : "");
        }
        if (words) words[i] = pr.key ? (PE_BIT(pr.role_bit) | PE_BIT(pr.duty_bit)) : 0;
        if (role_ids) role_ids[i] = r->role_id;
        if (role_masks) role_masks[i] = r->role_mask;
        if (phases) phases[i] = (int)r->phase;
    }
    return n;
}

bool fm24pro_fp_role_text(const char *key, char *desc, size_t desc_cap,
                          char traits[2][96], char icons[2][192],
                          int *trait_count) {
    int ph = -1;
    const Fm27Role *r = fpf_role_by_key(key, &ph);
    const char *d = r && r->overview_hint_chinese && *r->overview_hint_chinese
                        ? r->overview_hint_chinese : NULL;
    if (r && (!d || (desc && strlen(d) >= desc_cap))) d = r->description.chinese;
    if (!r || (desc && (!d || strlen(d) >= desc_cap))) {
        if (desc && desc_cap) desc[0] = '\0';
        if (traits) traits[0][0] = traits[1][0] = '\0';
        if (icons) icons[0][0] = icons[1][0] = '\0';
        if (trait_count) *trait_count = 0;
        return false;
    }
    if (desc) snprintf(desc, desc_cap, "%s", d);
    int n = r->trait_count > 2 ? 2 : (int)r->trait_count;
    if (traits) {
        for (int i = 0; i < 2; i++)
            snprintf(traits[i], 96, "%s", i < n ? r->traits[i].label.chinese : "");
    }
    if (icons) {
        for (int i = 0; i < 2; i++)
            snprintf(icons[i], 192, "%s", i < n && r->traits[i].icon ? r->traits[i].icon : "");
    }
    if (trait_count) *trait_count = n;
    return true;
}

bool fm24pro_fp_role_key_word(const char *key, uint32_t position, uint64_t *role_word,
                              uint64_t *role_id, uint64_t *role_mask, int *phase) {
    int ph = -1;
    const Fm27Role *r = fpf_role_by_key(key, &ph);
    if (!r) return false;
    PeRole pr = pe_role(r->key, position);
    if (!pr.key) return false;
    uint64_t word = PE_BIT(pr.role_bit) | PE_BIT(pr.duty_bit);
    if (role_word) *role_word = word;
    if (role_id) *role_id = r->role_id;
    if (role_mask) *role_mask = r->role_mask;
    if (phase) *phase = ph;
    return true;
}

bool fm24pro_fp_role_codes(const char *key, uint32_t position, uint32_t *role_code,
                           uint32_t *duty_code, uint64_t *role_word) {
    if (!key || !*key) return false;
    PeRole pr = pe_role(key, position);
    if (!pr.key) return false;
    if (role_code) *role_code = pr.role_id;
    if (duty_code) *duty_code = pr.duty_id;
    if (role_word) *role_word = PE_BIT(pr.role_bit) | PE_BIT(pr.duty_bit);
    return true;
}

bool fm24pro_fp_role_event_match_phase(uint64_t bits, int phase_hint,
                                       char key[64], uint64_t *role_word,
                                       uint64_t *role_id, uint64_t *role_mask,
                                       int *phase) {
    if (!bits) return false;
    const Fm27Role *best = NULL;
    int best_score = -1;
    for (size_t i = 0; i < FPF_ROLES; i++) {
        const Fm27Role *r = &fm27_roles[i];
        if (!r->role_id && !r->role_mask) continue;
        int score = 0;
        if (bits == r->role_mask) score = 3;
        else if (bits == r->role_id) score = 2;
        else if (r->role_id && (bits & r->role_id) == r->role_id) score = 1;
        if (phase_hint >= 0 && (int)r->phase == phase_hint && score > 0)
            score += 4;
        if (score > best_score) { best_score = score; best = r; }
    }
    if (!best) return false;
    PeRole pr = pe_role(best->key, 0);
    if (!pr.key) return false;
    if (key) snprintf(key, 64, "%s", best->key);
    if (role_word) *role_word = PE_BIT(pr.role_bit) | PE_BIT(pr.duty_bit);
    if (role_id) *role_id = best->role_id;
    if (role_mask) *role_mask = best->role_mask;
    if (phase) *phase = (int)best->phase;
    return best_score > 0;
}

bool fm24pro_fp_role_event_match(uint64_t bits, char key[64], uint64_t *role_word,
                                 uint64_t *role_id, uint64_t *role_mask, int *phase) {
    return fm24pro_fp_role_event_match_phase(bits, -1, key, role_word,
                                             role_id, role_mask, phase);
}

bool fm24pro_fp_role_suitability(const char *key, uint32_t position,
                                 const int8_t attributes[47], const int8_t positions[15],
                                 unsigned ca, unsigned *score, unsigned *ability,
                                 unsigned *familiarity, unsigned *reference) {
    int ph = -1;
    const Fm27Role *r = fpf_role_by_key(key, &ph);
    if (!r || !attributes || !positions) return false;
    unsigned fam = 0;
    for (int i = 0; i < FM_POSITION_COUNT; i++)
        if (fm_position_masks[i] == position) fam = (unsigned)positions[i];
    unsigned s = fm27_role_suitability(r, attributes, position, positions, fam);
    unsigned ref = fm27_role_reference(attributes, positions, r->phase);
    unsigned ab = fm27_role_ability(r, s, fam, ref, ca);
    if (score) *score = s;
    if (ability) *ability = ab;
    if (familiarity) *familiarity = fam;
    if (reference) *reference = ref;
    return true;
}

bool fm24pro_fp_role_instructions(const char *key, uint64_t *available,
                                  uint64_t *opposed, uint64_t *hardcoded) {
    int ph = -1;
    const Fm27Role *r = fpf_role_by_key(key, &ph);
    const Fm27RolePosition *pos = r ? fm27_role_position(r->phase, 0) : NULL;
    (void)pos;
    if (!r) return false;
    uint64_t av = 0, op = 0, hc = 0;
    for (int pi = 0; pi < FM27_EXACT_POSITION_COUNT; pi++) {
        const Fm27RolePosition *slot = &fm27_role_positions[r->phase][pi];
        for (int c = 0; c < slot->two_centre_backs.count; c++) {
            int idx = slot->two_centre_backs.rows[c];
            if (idx < 0 || slot->candidates[idx].role_index >= FPF_ROLES) continue;
            if (&fm27_roles[slot->candidates[idx].role_index] != r) continue;
            av |= slot->candidates[idx].instructions.available;
            op |= slot->candidates[idx].instructions.opposed_to_default;
            hc |= slot->candidates[idx].instructions.hardcoded;
        }
    }
    if (available) *available = av;
    if (opposed) *opposed = op;
    if (hardcoded) *hardcoded = hc;
    return true;
}

bool fm24pro_fp_calibrate(const char *key, uint32_t position, int phase,
                          unsigned mentality, uint64_t effective, uint64_t manual,
                          const unsigned char base[16], const unsigned char team[16],
                          unsigned char out[16]) {
    if (!key || !base || !team || !out) return false;
    PeRole pr = pe_role(key, position);
    if (!pr.key) return false;
    memcpy(out, base, 16);
    pe_calibrate(out, &pr, phase, position, mentality, effective, manual, team);
    return true;
}

bool fm24pro_fp_star_range(unsigned score, unsigned person_index, unsigned baseline,
                           unsigned youth_baseline, bool youth_eligible, bool uncertain,
                           int8_t judging, uint8_t *lower, uint8_t *upper) {
    if (!lower || !upper) return false;
    Fm27StarContext ctx = {
        .baseline = baseline ? baseline : 1,
        .youth_baseline = youth_baseline ? youth_baseline : 1,
        .youth_eligible = youth_eligible,
        .uncertain = uncertain,
        .judging_ability = judging,
    };
    Fm27StarRange r = fm27_role_star_range(score, person_index, &ctx);
    *lower = r.lower;
    *upper = r.upper;
    return true;
}

/* Opaque FM24OOP2 payload used by the UI-1 independent OOP slot table. */
typedef struct {
    char magic[8]; /* FMOOPX1\0 */
    uint32_t version;
    uint32_t count;
    struct {
        uint32_t uid, person, mask, reserved;
        uint64_t role_word;
    } rows[11];
} FpfOopPayload;

bool fm24pro_fp_oop2_save(const char *base, uint32_t career, uint32_t team,
                          uint32_t slot, const uint32_t uids[11],
                          const uint32_t positions[11], const void *payload,
                          size_t payload_len) {
    if (!base || !*base || !uids || !positions || !payload || !payload_len) return false;
    Fm24PhaseSave save = { .career = career, .team = team, .slot = slot };
    if (strlen(base) >= sizeof save.path) return false;
    strcpy(save.path, base);
    char path[PATH_MAX];
    if (!fm24_phase_slot_path(&save, path)) return false;
    char pending[PATH_MAX];
    FILE *f = fm_stage(path, pending);
    if (!f) return false;
    Fm24PhaseSlotHeader h = { .career = career, .team = team, .slot = slot };
    memcpy(h.players, uids, sizeof h.players);
    memcpy(h.position, positions, sizeof h.position);
    bool ok = fwrite("FM24OOP2", 1, 8, f) == 8 &&
              fwrite(&h, sizeof h, 1, f) == 1 &&
              fwrite(payload, 1, payload_len, f) == payload_len;
    return fm_finish(f, ok, pending, path, true, NULL, NULL);
}

bool fm24pro_fp_oop2_load(const char *base, uint32_t career, uint32_t team,
                          uint32_t slot, uint32_t uids[11], uint32_t positions[11],
                          void *payload, size_t payload_cap, size_t *payload_len) {
    if (!base || !*base || !uids || !positions || !payload || !payload_cap) return false;
    Fm24PhaseSave save = { .career = career, .team = team, .slot = slot };
    if (strlen(base) >= sizeof save.path) return false;
    strcpy(save.path, base);
    char path[PATH_MAX];
    if (!fm24_phase_slot_path(&save, path)) return false;
    FILE *f = fm_open(path, "rb");
    if (!f) return false;
    Fm24PhaseSlotHeader h;
    bool ok = fm24_phase_slot_header(f, &save, &h);
    size_t n = 0;
    if (ok) {
        n = fread(payload, 1, payload_cap, f);
        ok = n > 0 && !ferror(f);
    }
    fclose(f);
    if (!ok) return false;
    memcpy(uids, h.players, sizeof h.players);
    memcpy(positions, h.position, sizeof h.position);
    if (payload_len) *payload_len = n;
    return true;
}

bool fm24pro_fp_training_probe(const char *save_base, uint32_t career,
                               uint32_t team, uint32_t uid, int *focus_id,
                               unsigned *oop_count) {
    if (oop_count) *oop_count = FM27_OOP_TRAINING_COUNT;
    if (!save_base || !*save_base) return false;
    char path[PATH_MAX];
    if (!fm24_training_path(save_base, path)) return false;
    Fm24TrainingRoles data = {0};
    bool exists = fm24_training_read(path, &data);
    int focus = FM24_TRAINING_FOCUS_NONE;
    if (exists && uid) {
        Fm24TrainingPlayer player = { .career = career, .team = team, .uid = uid };
        if (!fm24_training_focus(&data, player, &focus)) focus = FM24_TRAINING_FOCUS_NONE;
    }
    free(data.rows);
    if (focus_id) *focus_id = focus;
    return exists;
}

int fm24pro_fp_training_focus_from_code(uint32_t event_code) {
    if (event_code >= FM27_TRAINING_FOCUS_COUNT) return -1;
    return (int)event_code;
}

uint32_t fm24pro_fp_training_focus_mask(int focus_id, bool goalkeeper) {
    uint64_t m = fm24_progression_focus_mask(focus_id, goalkeeper);
    return (uint32_t)(m ^ (m >> 32));
}

bool fm24pro_fp_inmatch_lineup(const uint32_t before[11], const uint32_t left[11],
                               const uint32_t right[11], uint32_t out[11]) {
    if (!before || !left || !right || !out) return false;
    ImPairs pairs = {0};
    return im_lineup(before, left, right, out, &pairs);
}

bool fm24pro_fp_inmatch_draft_probe(const uint32_t left[11], const uint32_t right[11],
                                    unsigned *dirty, bool *external) {
    if (!left || !right) return false;
    Fm24MatchDraft draft = {0};
    Fm24MatchSnapshot live = {0};
    memcpy(live.left, left, sizeof live.left);
    memcpy(live.position, right, sizeof live.position);
    bool ok = im_capture(&draft, &live);
    if (ok) im_edit(&draft);
    if (dirty) *dirty = draft.dirty ? 1u : 0u;
    if (external) *external = im_external_change(&draft, false);
    fm24_tactics_role_dispose(&draft.committed.roles);
    return ok;
}

int fm24pro_fp_team_instruction_default(void) {
    return (int)fm27_ti_groups[0].default_option;
}

#include "../win-full-port/ui3/rates_private.h"
const char *fm24pro_fp_animation(const char *key) {
    const Fm27Role *role = fpf_role_by_key(key, NULL);
    return role ? role->animation : NULL;
}

const char *fm24pro_fp_position_label(unsigned index) {
    static const char *const zh[FM27_BASE_POSITION_COUNT] = {
        "门将","后卫(左)","后卫(中)","后卫(右)","翼卫(左)","翼卫(右)","后腰",
        "中场(左)","中场(中)","中场(右)","前腰(左)","前腰(中)","前腰(右)","前锋"
    };
    return index<FM27_BASE_POSITION_COUNT?zh[index]:"";
}

void fm24pro_fp_heading(uint32_t pitch, uint32_t mask, char *out, size_t cap) {
    bool oop = pitch == FM24_ROLE_RIGHT_PITCH;
    const Fm27RolePosition *p = fm27_role_position(oop ? FM27_OUT_OF_POSSESSION : FM27_IN_POSSESSION, mask);
    const char *side = mask & 0x100000 ? "左" : mask & 0x200000 ? "右" :
                       mask == 0x10000 ? "(左边路)" : mask == 0x8000 ? "(右边路)" : "";
    snprintf(out,cap,"%s%s%s%s",oop?"无球":"有球",p?" · ":"",p?fm24pro_fp_position_label(p->base_index):"",side);
}

Fm24RatingResult fm24pro_fp_rate(const char *key, uint32_t mask,
                                 const Fm24Ratings *r, const Fm24Assessment *a) {
    Rates rates;
    const Fm27Role *role = fpf_role_by_key(key, NULL);
    if (!r || !role || !rates_prepare(&rates, role->phase, r, a)) return (Fm24RatingResult){0};
    return rates_menu(&rates,role,mask);
}

/* Keep the instructions specific to the exact position. A role may have
 * different locked options on the left and right of the same line. */
void fm24pro_fp_summary(const char *key, uint32_t mask, uint64_t manual,
                        char *out, size_t cap) {
    if (!out || !cap) return;
    *out=0;
    const Fm27Role *role=fpf_role_by_key(key,NULL);
    const Fm27RolePosition *p=role?fm27_role_position(role->phase,mask):NULL;
    if (!p) return;
    for (size_t j=0;j<p->candidate_count;j++) {
        const Fm27PositionRole *candidate=&p->candidates[j];
        if (&fm27_roles[candidate->role_index]!=role) continue;
        uint64_t locked=candidate->instructions.hardcoded;
        uint64_t active=locked|(manual&candidate->instructions.available);
        size_t length=0;
        for (unsigned opt=1;opt<FM24_ROLE_OPTION_COUNT;opt++) {
            uint64_t bit=UINT64_C(1)<<opt;
            if (!(active&bit)) continue;
            const Fm27InstructionOption *data=&fm27_instruction_options[opt];
            const char *label=data->full_context.chinese?data->full_context.chinese:data->name.chinese;
            if (!label) continue;
            int n=snprintf(out+length,cap-length,"%s|c:%s|%s|/c|",length?"、\u200b":"",
                           locked&bit?"preselected instruction":"selected instruction",label);
            if (n<0 || (size_t)n>=cap-length) { out[length]=0; break; }
            length+=(size_t)n;
        }
        if (!length) snprintf(out,cap,"|c:disabled|无附加个人指令|/c|");
        return;
    }
}
