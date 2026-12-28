typedef struct {
    uint32_t career, team, uid;
} Fm24TrainingPlayer;

/* Both versions use little-endian 40-byte rows keyed by player and selector.
 * FM24TRN2 adds selector 2, with the focus ID in training_index and zero role fields. */
typedef struct {
    Fm24TrainingPlayer player;
    uint32_t phase, position;
    int32_t training_index;
    uint64_t role_id, role_mask;
} Fm24TrainingRole;
static inline const Fm27RoleMenu *fm24_training_menu(Fm27RolePhase phase, uint32_t position,
                                                     const Fm27RolePosition **slot) {
    *slot = fm27_role_position(phase, position);
    if (!*slot || strcmp((*slot)->key, fm27_base_positions[(*slot)->base_index]) != 0) {
        return NULL;
    }
    return &(*slot)->two_centre_backs;
}

typedef struct {
    const Fm27Role *role;
    uint32_t position;
    unsigned score;
    Fm27StarRange stars;
} Fm24TrainingMenuRole;

static inline void fm24_training_sort_menu_roles(Fm24TrainingMenuRole *rows, size_t count) {
    for (size_t i = 1; i < count; ++i) {
        const Fm24TrainingMenuRole role = rows[i];
        size_t j = i;
        while (j && rows[j - 1].score < role.score) {
            rows[j] = rows[j - 1];
            --j;
        }
        rows[j] = role;
    }
}

static inline size_t fm24_training_oop_menu_roles(unsigned base, Fm24TrainingMenuRole
        rows[sizeof fm27_roles / sizeof *fm27_roles]) {
    bool seen[sizeof fm27_roles / sizeof *fm27_roles] = {0};
    size_t count = 0;
    for (size_t i = 0; i < FM27_EXACT_POSITION_COUNT; ++i) {
        const Fm27RolePosition *slot = &fm27_role_positions[FM27_OUT_OF_POSSESSION][i];
        if (slot->base_index != base) {
            continue;
        }
        for (size_t j = 0; j < slot->candidate_count; ++j) {
            const size_t index = slot->candidates[j].role_index;
            if (!seen[index]) {
                rows[count++] = (Fm24TrainingMenuRole){.role = &fm27_roles[index], .position = slot->position_mask};
                seen[index] = true;
            }
        }
    }
    return count;
}

static inline const Fm27Role *fm24_training_role(const Fm24TrainingRole *row) {
    if (row->phase >= FM27_PHASE_COUNT) {
        return NULL;
    }
    const Fm27RolePosition *slot;
    const Fm27RoleMenu *menu = NULL;
    size_t count;
    if (row->phase == FM27_IN_POSSESSION) {
        menu = fm24_training_menu(FM27_IN_POSSESSION, row->position, &slot);
        count = menu ? menu->count : 0;
    } else {
        slot = fm27_role_position(FM27_OUT_OF_POSSESSION, row->position);
        count = slot ? slot->candidate_count : 0;
    }
    for (size_t i = 0; i < count; ++i) {
        const size_t index = menu ? menu->rows[i] : i;
        const Fm27Role *role = &fm27_roles[slot->candidates[index].role_index];
        if (row->role_id == role->role_id && row->role_mask == role->role_mask &&
            row->training_index == role->training_role_index) {
            return role;
        }
    }
    return NULL;
}
typedef struct {
    uint64_t key, preferable;
} Fm24TrainingHighlights;

static inline Fm24TrainingHighlights fm24_training_highlights(
        const Fm27Role *ip, const Fm27Role *oop, uint64_t focus_targets) {
    Fm24TrainingHighlights result = {.key = focus_targets};
    if (ip) {
        for (size_t i = 0; i < ip->hiPc_count; ++i) {
            result.key |= UINT64_C(1) << ip->hiPc[i];
        }
        for (size_t i = 0; i < ip->hiPa_count; ++i) {
            result.preferable |= UINT64_C(1) << ip->hiPa[i];
        }
    }
    if (oop && oop->phase == FM27_OUT_OF_POSSESSION) {
        const unsigned row = (unsigned)oop->training_role_index - (unsigned)FM27_OOP_TRAINING_FIRST_INDEX;
        if (row < FM27_OOP_TRAINING_COUNT && fm27_oop_training[row].role_id == oop->role_id &&
            fm27_oop_training[row].training_index == oop->training_role_index) {
            result.key |= fm27_oop_training[row].display_targets;
        }
    }
    result.preferable &= ~result.key;
    return result;
}
