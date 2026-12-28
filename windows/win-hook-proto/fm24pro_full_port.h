#ifndef FM24PRO_FULL_PORT_H
#define FM24PRO_FULL_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../win-full-port/ui3/fm24_profile.h"
#include "../win-full-port/training/fm24_training.h"
const char *fm24pro_fp_animation(const char *key);
void fm24pro_fp_summary(const char *key, uint32_t mask, uint64_t manual,
                        char *out, size_t cap);
const char *fm24pro_fp_position_label(unsigned index);
void fm24pro_fp_heading(uint32_t pitch, uint32_t mask, char *out, size_t cap);
Fm24RatingResult fm24pro_fp_rate(const char *key, uint32_t mask,
                                 const Fm24Ratings *ratings, const Fm24Assessment *assessment);

/* Integration boundary to work/win-full-port (Codex 33 business/data headers
 * + compat).  All functions are side-effect free unless the name says save. */

void fm24pro_fp_catalog(int *roles_ip, int *roles_oop, int *team_instr,
                        int *training_items, int *calibration_programs,
                        int *formations);
void fm24pro_fp_health_line(char *out, size_t cap);

int fm24pro_fp_role_menu(uint32_t pitch, uint32_t position, unsigned centre_backs,
                         unsigned dms, char keys[][64], char names[][96], int cap,
                         const char **position_name);
int fm24pro_fp_role_menu_data(uint32_t pitch, uint32_t position, unsigned centre_backs,
                              unsigned dms, char keys[][64], char names[][96],
                              char descs[][768], uint64_t *words, uint64_t *role_ids,
                              uint64_t *role_masks, int *phases, int cap,
                              const char **position_name);
bool fm24pro_fp_role_text(const char *key, char *desc, size_t desc_cap,
                          char traits[2][96], char icons[2][192],
                          int *trait_count);
bool fm24pro_fp_role_key_word(const char *key, uint32_t position, uint64_t *role_word,
                              uint64_t *role_id, uint64_t *role_mask, int *phase);
bool fm24pro_fp_role_codes(const char *key, uint32_t position, uint32_t *role_code,
                           uint32_t *duty_code, uint64_t *role_word);
bool fm24pro_fp_role_event_match(uint64_t bits, char key[64], uint64_t *role_word,
                                 uint64_t *role_id, uint64_t *role_mask, int *phase);
bool fm24pro_fp_role_event_match_phase(uint64_t bits, int phase_hint,
                                       char key[64], uint64_t *role_word,
                                       uint64_t *role_id, uint64_t *role_mask,
                                       int *phase);
bool fm24pro_fp_role_suitability(const char *key, uint32_t position,
                                 const int8_t attributes[47], const int8_t positions[15],
                                 unsigned ca, unsigned *score, unsigned *ability,
                                 unsigned *familiarity, unsigned *reference);
bool fm24pro_fp_role_instructions(const char *key, uint64_t *available,
                                  uint64_t *opposed, uint64_t *hardcoded);
bool fm24pro_fp_calibrate(const char *key, uint32_t position, int phase,
                          unsigned mentality, uint64_t effective, uint64_t manual,
                          const unsigned char base[16], const unsigned char team[16],
                          unsigned char out[16]);

bool fm24pro_fp_star_range(unsigned score, unsigned person_index, unsigned baseline,
                           unsigned youth_baseline, bool youth_eligible, bool uncertain,
                           int8_t judging, uint8_t *lower, uint8_t *upper);

bool fm24pro_fp_oop2_save(const char *base, uint32_t career, uint32_t team,
                          uint32_t slot, const uint32_t uids[11],
                          const uint32_t positions[11], const void *payload,
                          size_t payload_len);
bool fm24pro_fp_oop2_load(const char *base, uint32_t career, uint32_t team,
                          uint32_t slot, uint32_t uids[11], uint32_t positions[11],
                          void *payload, size_t payload_cap, size_t *payload_len);

bool fm24pro_fp_training_probe(const char *save_base, uint32_t career,
                               uint32_t team, uint32_t uid, int *focus_id,
                               unsigned *oop_count);
int fm24pro_fp_training_focus_from_code(uint32_t event_code);
uint32_t fm24pro_fp_training_focus_mask(int focus_id, bool goalkeeper);

bool fm24pro_fp_inmatch_lineup(const uint32_t before[11], const uint32_t left[11],
                               const uint32_t right[11], uint32_t out[11]);
bool fm24pro_fp_inmatch_draft_probe(const uint32_t left[11], const uint32_t right[11],
                                    unsigned *dirty, bool *external);

int fm24pro_fp_team_instruction_default(void);

#endif
