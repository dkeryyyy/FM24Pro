#ifndef FMPRO_FM24_AI_TACTICS_H
#define FMPRO_FM24_AI_TACTICS_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    FM24_AI_STARTERS = 11,
    FM24_AI_MAX_BYTES = 64 * 1024,
    FM24_AI_MAX_DEPTH = 24,
    FM24_AI_MAX_TOKENS = 4096,
    FM24_AI_INVALID_PERSON_INDEX = 0x7fffff,
};

typedef struct {
    uint32_t position, uid;
    int32_t index;
    uint64_t role_and_duty;
    uint16_t compact;
    char role_key[80];
} Fm24AiSlot;

typedef struct {
    char formation[32];
    uint8_t mentality;
    Fm24AiSlot slots[FM24_AI_STARTERS];
} Fm24AiPhase;

typedef struct {
    Fm24AiPhase in_possession, out_of_possession;
} Fm24AiTactics;

enum Fm24AiLine { AI_GK, AI_DC, AI_FB, AI_WB, AI_DM, AI_MC, AI_WM, AI_AM, AI_WA, AI_ST };

typedef struct {
    const char *name;
    uint32_t mask;
    int compact;
    enum Fm24AiLine line;
} Fm24AiPosition;

// FM24 24.4.2 ARM64 compact decoder at +0x4442f70. Its low six signed
// bits select the native mask stored at formation + 0x38 + 0x48 * slot.
static const Fm24AiPosition fm24_ai_positions[] = {
    {"GK",  0x000001, -15, AI_GK},
    {"DR",  0x000004, -13, AI_FB}, {"DL",  0x000008, -9, AI_FB},
    {"DC",  0x000010, -11, AI_DC}, {"DCR", 0x200010, -12, AI_DC}, {"DCL", 0x100010, -10, AI_DC},
    {"WBR", 0x000020,  -8, AI_WB}, {"WBL", 0x000040, -4, AI_WB},
    {"DM",  0x000080,  -6, AI_DM}, {"DMR", 0x200080, -7, AI_DM}, {"DML", 0x100080, -5, AI_DM},
    {"MR",  0x000100,  -3, AI_WM}, {"ML",  0x000200,  1, AI_WM},
    {"MC",  0x000400,  -1, AI_MC}, {"MCR", 0x200400, -2, AI_MC}, {"MCL", 0x100400,  0, AI_MC},
    {"AMR", 0x000800,   7, AI_WA}, {"AML", 0x001000,  6, AI_WA},
    {"AMC", 0x002000,   4, AI_AM}, {"AMCR",0x202000,  3, AI_AM}, {"AMCL",0x102000,  5, AI_AM},
    {"ST",  0x004000,   9, AI_ST}, {"STR", 0x204000,  8, AI_ST}, {"STL", 0x104000, 10, AI_ST},
};

static inline const Fm24AiPosition *fm24_ai_position_by_mask(uint32_t mask) {
    for (size_t i = 0; i < sizeof fm24_ai_positions / sizeof *fm24_ai_positions; ++i) {
        if (fm24_ai_positions[i].mask == mask) return &fm24_ai_positions[i];
    }
    return NULL;
}

enum { AI_DEFEND = 1, AI_SUPPORT = 2, AI_ATTACK = 4, AI_STOPPER = 8, AI_COVER = 16 };

typedef struct {
    const char *name;
    unsigned lines, duties, default_duty, role_bit;
    int compact;
} Fm24AiRole;

#define AI_LINE(line) (1u << (line))
#define AI_WIDE (AI_LINE(AI_WM) | AI_LINE(AI_WA))
#define AI_BACK (AI_LINE(AI_FB) | AI_LINE(AI_WB))
#define AI_DS (AI_DEFEND | AI_SUPPORT)
#define AI_SA (AI_SUPPORT | AI_ATTACK)

// Native role icon switch +0x8e748c and compact role table +0x4b1ce08.
// Keep only role/position/duty combinations offered by FM24.
static const Fm24AiRole fm24_ai_roles[] = {
    {"Goalkeeper", AI_LINE(AI_GK), AI_DEFEND, AI_DEFEND, 0, -31},
    {"SweeperKeeper", AI_LINE(AI_GK), AI_DS | AI_ATTACK, AI_SUPPORT, 12, -20},
    {"CentralDefender", AI_LINE(AI_DC), AI_DEFEND | AI_STOPPER | AI_COVER, AI_DEFEND, 1, -30},
    {"BallPlayingDefender", AI_LINE(AI_DC), AI_DEFEND | AI_STOPPER | AI_COVER, AI_DEFEND, 24, -11},
    {"WideCentreBack", AI_LINE(AI_DC), AI_DS | AI_ATTACK, AI_DEFEND, 51, 13},
    {"FullBack", AI_LINE(AI_FB), AI_DS | AI_ATTACK, AI_SUPPORT, 2, -29},
    {"WingBack", AI_BACK, AI_DS | AI_ATTACK, AI_SUPPORT, 3, -28},
    {"InvertedFullBack", AI_LINE(AI_FB), AI_DEFEND, AI_DEFEND, 52, 14},
    {"InvertedWingBack", AI_BACK, AI_DS | AI_ATTACK, AI_SUPPORT, 44, 8},
    {"DefensiveMidfielder", AI_LINE(AI_DM), AI_DS, AI_DEFEND, 4, -27},
    {"HalfBack", AI_LINE(AI_DM), AI_DEFEND, AI_DEFEND, 35, -3},
    {"Anchor", AI_LINE(AI_DM), AI_DEFEND, AI_DEFEND, 33, -4},
    {"DeepLyingPlaymaker", AI_LINE(AI_DM) | AI_LINE(AI_MC), AI_DS, AI_SUPPORT, 15, -17},
    {"BallWinningMidfielder", AI_LINE(AI_DM) | AI_LINE(AI_MC), AI_DS, AI_DEFEND, 28, -9},
    {"CentralMidfielder", AI_LINE(AI_MC), AI_DS | AI_ATTACK, AI_SUPPORT, 5, -26},
    {"BoxToBoxMidfielder", AI_LINE(AI_MC), AI_SUPPORT, AI_SUPPORT, 16, -16},
    {"SegundoVolante", AI_LINE(AI_DM), AI_SA, AI_SUPPORT, 50, 12},
    {"WideMidfielder", AI_LINE(AI_WM), AI_DS | AI_ATTACK, AI_SUPPORT, 6, -25},
    {"Winger", AI_WIDE, AI_SA, AI_SUPPORT, 7, -24},
    {"InsideForward", AI_LINE(AI_WA), AI_SA, AI_ATTACK, 27, -10},
    {"InvertedWinger", AI_WIDE, AI_SA, AI_SUPPORT, 49, 10},
    {"AttackingMidfielder", AI_LINE(AI_AM), AI_SA, AI_SUPPORT, 9, -23},
    {"AdvancedPlaymaker", AI_LINE(AI_MC) | AI_LINE(AI_AM) | AI_LINE(AI_WA), AI_SA, AI_SUPPORT, 17, -15},
    {"ShadowStriker", AI_LINE(AI_AM), AI_ATTACK, AI_ATTACK, 41, 5},
    {"DeepLyingForward", AI_LINE(AI_ST), AI_SA, AI_SUPPORT, 10, -22},
    {"AdvancedForward", AI_LINE(AI_ST), AI_ATTACK, AI_ATTACK, 11, -21},
    {"TargetForward", AI_LINE(AI_ST), AI_SA, AI_SUPPORT, 18, -14},
    {"Poacher", AI_LINE(AI_ST), AI_ATTACK, AI_ATTACK, 19, -13},
    {"CompleteForward", AI_LINE(AI_ST), AI_SA, AI_SUPPORT, 20, -12},
    {"PressingForward", AI_LINE(AI_ST), AI_DS | AI_ATTACK, AI_DEFEND, 31, -6},
};

static inline void fm24_ai_role(const Fm24AiPosition *position, const char *role, const char *duty,
                                Fm24AiSlot *slot) {
    static const char *const defaults[] = {
        "Goalkeeper", "CentralDefender", "FullBack", "WingBack", "DefensiveMidfielder",
        "CentralMidfielder", "WideMidfielder", "AttackingMidfielder", "Winger", "AdvancedForward",
    };
    static const struct { const char *fm27, *fm24; } aliases[] = {
        {"BallPlayingGoalkeeper", "SweeperKeeper"}, {"BallPlayingCentreBack", "BallPlayingDefender"},
        {"CentreBack", "CentralDefender"}, {"InsideFullBack", "InvertedFullBack"},
        {"BoxToBoxPlaymaker", "DeepLyingPlaymaker"}, {"ChannelForward", "AdvancedForward"},
        {"OPPressingFullBack", "FullBack"}, {"OPStoppingCentreBack", "CentralDefender"},
        {"OPCoveringCentreBack", "CentralDefender"}, {"OPCentralOutletCentreForward", "AdvancedForward"},
        {"OPTrackingCentreForward", "PressingForward"}, {"OPCentreForward", "DeepLyingForward"},
        {"OPScreeningDefensiveMidfielder", "Anchor"}, {"OPPressingDefensiveMidfielder", "BallWinningMidfielder"},
    };
    unsigned wanted = AI_SUPPORT;
    if (strcmp(duty, "defend") == 0) {
        wanted = AI_DEFEND;
    } else if (strcmp(duty, "attack") == 0) {
        wanted = AI_ATTACK;
    }
    if (strcmp(role, "OPStoppingCentreBack") == 0) {
        wanted = AI_STOPPER;
    } else if (strcmp(role, "OPCoveringCentreBack") == 0) {
        wanted = AI_COVER;
    }
    const char *name = strncmp(role, "OP", 2) == 0 ? role + 2 : role;
    for (size_t i = 0; i < sizeof aliases / sizeof *aliases; ++i) {
        if (strcmp(role, aliases[i].fm27) == 0) {
            name = aliases[i].fm24;
            break;
        }
    }
    const Fm24AiRole *mapping = NULL;
    for (size_t i = 0; i < sizeof fm24_ai_roles / sizeof *fm24_ai_roles; ++i) {
        const Fm24AiRole *candidate = &fm24_ai_roles[i];
        if (!(candidate->lines & AI_LINE(position->line))) {
            continue;
        }
        if (strcmp(name, candidate->name) == 0) {
            mapping = candidate;
            break;
        }
        if (strcmp(defaults[position->line], candidate->name) == 0) {
            mapping = candidate;
        }
    }

    if (!(mapping->duties & wanted)) {
        wanted = mapping->default_duty;
    }
    static const struct { unsigned duty; int compact; uint64_t mask; } duties[] = {
        {AI_DEFEND, -3, 0x200000}, {AI_SUPPORT, -2, 0x400000}, {AI_ATTACK, -1, 0x800000},
        {AI_STOPPER, 0, 0x2000000}, {AI_COVER, 1, 0x4000000},
    };
    for (size_t i = 0; i < sizeof duties / sizeof *duties; ++i) {
        if (wanted == duties[i].duty) {
            slot->role_and_duty = (UINT64_C(1) << mapping->role_bit) | duties[i].mask;
            slot->compact = ((unsigned)position->compact & 63) |
                (((unsigned)mapping->compact & 127) << 6) | (((unsigned)duties[i].compact & 7) << 13);
            break;
        }
    }
}

// A bounded JSON reader. Each token's next index skips its complete subtree.
typedef struct { const char *first, *last; unsigned next; } Fm24AiJsonToken;
typedef struct {
    const char *at, *end;
    unsigned count;
    Fm24AiJsonToken tokens[FM24_AI_MAX_TOKENS];
} Fm24AiJson;

static inline char fm24_ai_peek(const Fm24AiJson *json) {
    return json->at < json->end ? *json->at : '\0';
}

static inline void fm24_ai_spaces(Fm24AiJson *json) {
    while (fm24_ai_peek(json) && strchr(" \t\r\n", fm24_ai_peek(json))) {
        ++json->at;
    }
}

static inline bool fm24_ai_take(Fm24AiJson *json, char ch) {
    if (fm24_ai_peek(json) != ch) {
        return false;
    }
    ++json->at;
    return true;
}

static inline bool fm24_ai_digit(char ch) { return ch >= '0' && ch <= '9'; }

static inline bool fm24_ai_json_string(Fm24AiJson *json) {
    while (json->at < json->end) {
        const unsigned char ch = (unsigned char)*json->at++;
        if (ch == '"') {
            return true;
        }
        if (ch < 32) {
            return false;
        }
        if (ch == '\\') {
            const char escape = fm24_ai_peek(json);
            if (!escape || !strchr("\"\\/bfnrtu", escape)) {
                return false;
            }
            ++json->at;
            if (escape == 'u') {
                for (unsigned i = 0; i < 4; ++i) {
                    const char hex = fm24_ai_peek(json);
                    if (!hex || !strchr("0123456789abcdefABCDEF", hex)) {
                        return false;
                    }
                    ++json->at;
                }
            }
        } else if (ch >= 0x80) {
            unsigned count = ch < 0xe0 ? 1 : ch < 0xf0 ? 2 : 3;
            uint32_t point = ch & (0x7f >> (count + 1));
            if (ch < 0xc2 || ch > 0xf4 || json->end - json->at < count) {
                return false;
            }
            const uint32_t minimum = count == 1 ? 0x80 : count == 2 ? 0x800 : 0x10000;
            while (count--) {
                const unsigned char continuation = (unsigned char)*json->at++;
                if ((continuation & 0xc0) != 0x80) {
                    return false;
                }
                point = (point << 6) | (continuation & 63);
            }
            if (point < minimum || point > 0x10ffff || (point >= 0xd800 && point <= 0xdfff)) {
                return false;
            }
        }
    }
    return false;
}

static inline bool fm24_ai_json_number(Fm24AiJson *json) {
    fm24_ai_take(json, '-');
    if (!fm24_ai_digit(fm24_ai_peek(json))) {
        return false;
    }
    if (!fm24_ai_take(json, '0')) {
        while (fm24_ai_digit(fm24_ai_peek(json))) {
            ++json->at;
        }
    }
    if (fm24_ai_take(json, '.')) {
        if (!fm24_ai_digit(fm24_ai_peek(json))) {
            return false;
        }
        while (fm24_ai_digit(fm24_ai_peek(json))) {
            ++json->at;
        }
    }
    if (fm24_ai_take(json, 'e') || fm24_ai_take(json, 'E')) {
        if (!fm24_ai_take(json, '+')) {
            fm24_ai_take(json, '-');
        }
        if (!fm24_ai_digit(fm24_ai_peek(json))) {
            return false;
        }
        while (fm24_ai_digit(fm24_ai_peek(json))) {
            ++json->at;
        }
    }
    return true;
}

static inline bool fm24_ai_json_value(Fm24AiJson *json, unsigned depth) {
    if (depth == FM24_AI_MAX_DEPTH || json->count == FM24_AI_MAX_TOKENS) {
        return false;
    }
    fm24_ai_spaces(json);
    Fm24AiJsonToken *token = &json->tokens[json->count++];
    token->first = json->at;
    const char ch = fm24_ai_peek(json);
    if (ch == '{' || ch == '[') {
        const char close = ch == '{' ? '}' : ']';
        ++json->at;
        fm24_ai_spaces(json);
        if (!fm24_ai_take(json, close)) {
            do {
                fm24_ai_spaces(json);
                if (ch == '{') {
                    if (fm24_ai_peek(json) != '"' || !fm24_ai_json_value(json, depth + 1)) {
                        return false;
                    }
                    fm24_ai_spaces(json);
                    if (!fm24_ai_take(json, ':')) {
                        return false;
                    }
                }
                if (!fm24_ai_json_value(json, depth + 1)) {
                    return false;
                }
                fm24_ai_spaces(json);
            } while (fm24_ai_take(json, ','));
            if (!fm24_ai_take(json, close)) {
                return false;
            }
        }
    } else if (fm24_ai_take(json, '"')) {
        if (!fm24_ai_json_string(json)) {
            return false;
        }
    } else if (ch == 't' || ch == 'f' || ch == 'n') {
        const char *literal = ch == 't' ? "true" : ch == 'f' ? "false" : "null";
        const size_t size = strlen(literal);
        if ((size_t)(json->end - json->at) < size || memcmp(json->at, literal, size) != 0) {
            return false;
        }
        json->at += size;
    } else if (!fm24_ai_json_number(json)) {
        return false;
    }
    token->last = json->at;
    token->next = json->count;
    return true;
}

static inline bool fm24_ai_json_equal(const Fm24AiJsonToken *token, const char *name) {
    return *token->first == '"' && (size_t)(token->last - token->first) == strlen(name) + 2 &&
        memcmp(token->first + 1, name, strlen(name)) == 0;
}

static inline unsigned fm24_ai_json_field(const Fm24AiJson *json, unsigned object, const char *name) {
    const Fm24AiJsonToken *parent = &json->tokens[object];
    unsigned field = 0;
    if (*parent->first == '{') {
        for (unsigned key = object + 1; key < parent->next; key = json->tokens[key + 1].next) {
            if (fm24_ai_json_equal(&json->tokens[key], name)) {
                if (field) {
                    return 0;
                }
                field = key + 1;
            }
        }
    }
    return field;
}

static inline bool fm24_ai_json_uint(const Fm24AiJson *json, unsigned token, uint32_t *out) {
    if (!token) {
        return false;
    }
    uint32_t value = 0;
    const Fm24AiJsonToken *number = &json->tokens[token];
    for (const char *p = number->first; p < number->last; ++p) {
        if (!fm24_ai_digit(*p) || value > (UINT32_MAX - (unsigned)(*p - '0')) / 10) {
            return false;
        }
        value = value * 10 + (unsigned)(*p - '0');
    }
    *out = value;
    return true;
}

static inline bool fm24_ai_json_ascii(const Fm24AiJson *json, unsigned token, char *out, size_t cap) {
    if (!token || *json->tokens[token].first != '"') {
        return false;
    }
    const char *first = json->tokens[token].first + 1;
    const size_t size = (size_t)(json->tokens[token].last - first - 1);
    if (!size || size >= cap) {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        if ((unsigned char)first[i] >= 127 || first[i] == '\\') {
            return false;
        }
    }
    memcpy(out, first, size);
    out[size] = '\0';
    return true;
}

static inline bool fm24_ai_phase(const Fm24AiJson *json, unsigned object, Fm24AiPhase *phase) {
    if (!object || !fm24_ai_json_ascii(json, fm24_ai_json_field(json, object, "formation"),
                                       phase->formation, sizeof phase->formation)) {
        return false;
    }
    static const char *const mentalities[] = {
        "very_defensive", "defensive", "cautious", "balanced", "positive", "attacking", "very_attacking",
    };
    const unsigned mentality = fm24_ai_json_field(json, object, "mentality");
    phase->mentality = 4;
    for (size_t i = 0; mentality && i < sizeof mentalities / sizeof *mentalities; ++i) {
        if (fm24_ai_json_equal(&json->tokens[mentality], mentalities[i])) {
            phase->mentality = (uint8_t)(i + 1);
            break;
        }
    }
    const unsigned array = fm24_ai_json_field(json, object, "slots");
    if (!array || *json->tokens[array].first != '[') {
        return false;
    }
    unsigned count = 0;
    for (unsigned entry = array + 1; entry < json->tokens[array].next; entry = json->tokens[entry].next) {
        uint32_t number, uid, index;
        char code[8], role[sizeof phase->slots[0].role_key], duty[16];
        if (++count > FM24_AI_STARTERS ||
            !fm24_ai_json_uint(json, fm24_ai_json_field(json, entry, "slot"), &number) ||
            !number || number > FM24_AI_STARTERS || phase->slots[number - 1].position ||
            !fm24_ai_json_uint(json, fm24_ai_json_field(json, entry, "fm24_uid"), &uid) ||
            !uid || uid == UINT32_MAX ||
            !fm24_ai_json_uint(json, fm24_ai_json_field(json, entry, "fm24_index"), &index) ||
            index >= FM24_AI_INVALID_PERSON_INDEX ||
            !fm24_ai_json_ascii(json, fm24_ai_json_field(json, entry, "position_code"), code, sizeof code) ||
            !fm24_ai_json_ascii(json, fm24_ai_json_field(json, entry, "role"), role, sizeof role) ||
            !fm24_ai_json_ascii(json, fm24_ai_json_field(json, entry, "duty"), duty, sizeof duty)) {
            return false;
        }
        const Fm24AiPosition *position = NULL;
        for (size_t i = 0; i < sizeof fm24_ai_positions / sizeof *fm24_ai_positions; ++i) {
            if (strcmp(code, fm24_ai_positions[i].name) == 0) {
                position = &fm24_ai_positions[i];
                break;
            }
        }
        if (!position) {
            return false;
        }
        for (size_t i = 0; i < FM24_AI_STARTERS; ++i) {
            const Fm24AiSlot *other = &phase->slots[i];
            if (other->position && (other->uid == uid || other->index == (int32_t)index ||
                                    other->position == position->mask)) {
                return false;
            }
        }
        Fm24AiSlot *slot = &phase->slots[number - 1];
        *slot = (Fm24AiSlot){.position = position->mask, .uid = uid, .index = (int32_t)index};
        memcpy(slot->role_key, role, strlen(role) + 1);
        fm24_ai_role(position, role, duty, slot);
    }
    if (count != FM24_AI_STARTERS) {
        return false;
    }
    for (size_t i = 0; i < FM24_AI_STARTERS; ++i) {
        if (phase->slots[i].position == 1) {
            return true;
        }
    }
    return false;
}

static inline bool fm24_ai_tactics_parse(const char *data, size_t size, uint32_t team, Fm24AiTactics *out) {
    if (!data || !out || !size || size > FM24_AI_MAX_BYTES) {
        return false;
    }
    /* The match scheduler can have deep native call stacks. Keep the
     * bounded token array and file buffer off that stack. */
    Fm24AiJson *json = calloc(1, sizeof *json);
    if (!json) return false;
    json->at = data;
    json->end = data + size;
    if (!fm24_ai_json_value(json, 0)) {
        free(json);
        return false;
    }
    fm24_ai_spaces(json);
    uint32_t version, id;
    const unsigned status = fm24_ai_json_field(json, 0, "status");
    const unsigned source = fm24_ai_json_field(json, 0, "source");
    Fm24AiTactics parsed = {0};
    bool ok = json->at == json->end && status && source &&
        fm24_ai_json_equal(&json->tokens[status], "ok") &&
        fm24_ai_json_equal(&json->tokens[source], "FM27") &&
        fm24_ai_json_uint(json, fm24_ai_json_field(json, 0, "contract_version"), &version) &&
        version == 1 &&
        fm24_ai_json_uint(json, fm24_ai_json_field(json, 0, "fm24_team_id"), &id) && id == team &&
        fm24_ai_phase(json, fm24_ai_json_field(json, 0, "in_possession"), &parsed.in_possession) &&
        fm24_ai_phase(json, fm24_ai_json_field(json, 0, "out_of_possession"), &parsed.out_of_possession);
    free(json);
    if (ok) *out = parsed;
    return ok;
}

static inline size_t fm24_ai_read_file(const char *path, char data[FM24_AI_MAX_BYTES + 1]) {
#if defined(FM24_OFFLINE_MANAGER)
    FILE *file = fm_open(path,"rb");
#else
    FILE *file = fopen(path,"rb");
#endif
    if (!file) return 0;
    const size_t size = fread(data, 1, FM24_AI_MAX_BYTES + 1, file);
    const bool complete = feof(file) && !ferror(file);
    fclose(file);
    return complete && size <= FM24_AI_MAX_BYTES ? size : 0;
}

static inline bool fm24_ai_tactics_load(uint32_t team, Fm24AiTactics *out) {
    // Snapshot team and person indices are local to the exporting save.
    const char *directory = getenv("FMPRO_AI_TACTICS_DIR");
    if (!directory || !*directory) return false;
    char path[4096];
    const int length = snprintf(path, sizeof path, "%s/team_%u.json", directory, team);
    if (length < 0 || (size_t)length >= sizeof path) {
        return false;
    }
    char *data = malloc(FM24_AI_MAX_BYTES + 1);
    if (!data) return false;
    const size_t size = fm24_ai_read_file(path, data);
    bool ok = size && fm24_ai_tactics_parse(data, size, team, out);
    free(data);
    return ok;
}

#endif
