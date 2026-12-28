#pragma once
#include "score.h"
enum {
    FM24_ROLE_LEFT_PITCH = 0x70697463,  /* pitc */
    FM24_ROLE_RIGHT_PITCH = 0x666d5032, /* fmP2 */
};
typedef struct {
    const Fm27RolePosition *position;
    const Fm27PositionRole *rows[FM27_ROLE_MENU_MAX];
    size_t count;
} Fm24TacticsRoleMenu;
static inline Fm24TacticsRoleMenu fm24_tactics_role_menu(uint32_t pitch, uint32_t exact_position,
                                                       unsigned centre_backs, unsigned dms) {
    Fm24TacticsRoleMenu result = {0};
    if (pitch != FM24_ROLE_LEFT_PITCH && pitch != FM24_ROLE_RIGHT_PITCH) {
        return result;
    }
    const Fm27RolePhase phase = pitch == FM24_ROLE_LEFT_PITCH ? FM27_IN_POSSESSION
                                                            : FM27_OUT_OF_POSSESSION;
    const Fm27RolePosition *position = fm27_role_position(phase, exact_position);
    if (!position) {
        return result;
    }
    result.position = position;
    const Fm27RoleMenu *rows = centre_backs >= 3 && position->three_centre_backs.count
        ? &position->three_centre_backs : &position->two_centre_backs;
    for (size_t i = 0; i < rows->count; ++i) {
        const Fm27PositionRole *candidate = &position->candidates[rows->rows[i]];
        bool excluded = false;
        for (size_t j = 0; j < sizeof fm27_role_menu_exclusions / sizeof *fm27_role_menu_exclusions;
             ++j) {
            const Fm27RoleMenuExclusion *rule = &fm27_role_menu_exclusions[j];
            if (rule->phase == phase && rule->base_index == position->base_index &&
                rule->defensive_midfielders == dms && rule->role_index == candidate->role_index) {
                excluded = true;
                break;
            }
        }
        if (!excluded) {
            result.rows[result.count++] = candidate;
        }
    }
    return result;
}
