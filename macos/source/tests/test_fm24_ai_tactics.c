#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "../host/fm24/fm24_ai_tactics.h"

#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

enum { BURNLEY = 448 };

static const struct { uint32_t uid; int32_t index; } players[] = {
    {28126242, 8499}, {28106528, 7805}, {91172542, 20988}, {18097134, 6344},
    {28059140, 7328}, {53101282, 16724}, {28087685, 7548}, {39007034, 11730},
    {84154064, 19576}, {2000102722, 26324}, {28053447, 7286},
};

/* Reproduce the parser fixture offline, including the swapped OOP pair. */
static FILE *sample(void) {
    static const char *const positions[][11] = {
        {"GK","DR","DCR","DCL","DL","DMR","DML","AMR","AMC","AML","ST"},
        {"GK","DR","DCR","DCL","DL","DMR","DML","MR","ML","STR","STL"},
    };
    static const char *const roles[][11] = {
        {"BallPlayingGoalkeeper","FullBack","BallPlayingCentreBack","BallPlayingCentreBack",
         "InsideFullBack","DefensiveMidfielder","DeepLyingPlaymaker","InsideForward",
         "AdvancedPlaymaker","Winger","AdvancedForward"},
        {"OPGoalkeeper","OPPressingFullBack","OPStoppingCentreBack","OPCentreBack",
         "OPHoldingFullBack","OPDefensiveMidfielder","OPDefensiveMidfielder",
         "OPWideMidfielder","OPWideMidfielder","OPCentralOutletCentreForward","OPTrackingCentreForward"},
    };
    FILE *f = tmpfile();
    assert(f);
    fputs("{\"contract_version\": 1, \"status\": \"ok\", \"source\": \"FM27\", "
          "\"fm24_team_id\": 448, \"capture_sha256\": \"test\", \"instructions\": []", f);
    for (int phase = 0; phase < 2; ++phase) {
        fprintf(f, ", \"%s\": {\"formation\": \"%s\", \"mentality\": \"balanced\", \"slots\": [",
                phase ? "out_of_possession" : "in_possession", phase ? "4-2-2-2" : "4-2-3-1");
        for (int i = 0; i < 11; ++i) {
            int k = phase && (i == 8 || i == 9) ? 17-i : i;
            const char duty = (phase ? "dsdddddssad" : "ssddddsaasa")[i];
            fprintf(f, "%s{\"slot\": %d, \"fm24_uid\": %u, \"fm24_index\": %d, "
                    "\"position_code\": \"%s\", \"role\": \"%s\", \"duty\": \"%s\"}",
                    i ? "," : "", i+1, players[k].uid, players[k].index, positions[phase][i],
                    roles[phase][i], duty == 'd' ? "defend" : duty == 'a' ? "attack" : "support");
        }
        fputs("]}", f);
    }
    fputs("}", f);
    rewind(f);
    return f;
}

static void check_burnley(const Fm24AiTactics *snapshot) {
    static const uint32_t positions[][FM24_AI_STARTERS] = {
        {1, 4, 0x200010, 0x100010, 8, 0x200080, 0x100080, 0x800, 0x2000, 0x1000, 0x4000},
        {1, 4, 0x200010, 0x100010, 8, 0x200080, 0x100080, 0x100, 0x200, 0x204000, 0x104000},
    };
    static const uint64_t roles[][FM24_AI_STARTERS] = {
        {0x401000, 0x400004, 0x1200000, 0x1200000, UINT64_C(0x10000000200000),
         0x200010, 0x408000, 0x8800000, 0x820000, 0x400080, 0x800800},
        {0x200001, 0x400004, 0x2000002, 0x200002, 0x200004, 0x200010,
         0x200010, 0x400040, 0x400040, 0x800800, 0x80200000},
    };
    static const uint16_t compact[][FM24_AI_STARTERS] = {
        {0xdb31, 0xd8f3, 0xbd74, 0xbd76, 0xa3b7, 0xb979, 0xdbfb, 0xfd87, 0xfc44, 0xda06, 0xfac9},
        {0xb871, 0xd8f3, 0x18b4, 0xb8b6, 0xb8f7, 0xb979, 0xb97b, 0xd9fd, 0xd9c1, 0xfac8, 0xbe8a},
    };
    static const unsigned lineup[][FM24_AI_STARTERS] = {
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
        {0, 1, 2, 3, 4, 5, 6, 7, 9, 8, 10},
    };
    const Fm24AiPhase *phases[] = {&snapshot->in_possession, &snapshot->out_of_possession};
    assert(strcmp(phases[0]->formation, "4-2-3-1") == 0);
    assert(strcmp(phases[1]->formation, "4-2-2-2") == 0);
    for (size_t phase = 0; phase < 2; ++phase) {
        assert(phases[phase]->mentality == 4);
        for (size_t i = 0; i < FM24_AI_STARTERS; ++i) {
            const Fm24AiSlot *slot = &phases[phase]->slots[i];
            assert(slot->position == positions[phase][i]);
            assert(slot->role_and_duty == roles[phase][i]);
            assert(slot->compact == compact[phase][i]);
            assert(slot->uid == players[lineup[phase][i]].uid);
            assert(slot->index == players[lineup[phase][i]].index);
        }
    }
}

static bool parse_change(const char *data, const char *old, const char *new, Fm24AiTactics *out) {
    const char *at = strstr(data, old);
    assert(at);
    char revised[FM24_AI_MAX_BYTES];
    const int count = snprintf(revised, sizeof revised, "%.*s%s%s",
        (int)(at - data), data, new, at + strlen(old));
    assert(count > 0 && (size_t)count < sizeof revised);
    return fm24_ai_tactics_parse(revised, (size_t)count, BURNLEY, out);
}

static void check_bad_inputs(const char *data, size_t size) {
    Fm24AiTactics out;
    assert(fm24_ai_tactics_parse(data, size, BURNLEY, &out));
    assert(!fm24_ai_tactics_parse(data, size, 621, &out));
    assert(!fm24_ai_tactics_parse(data, size - 9, BURNLEY, &out));
    assert(!fm24_ai_tactics_parse(data, FM24_AI_MAX_BYTES + 1, BURNLEY, &out));
    assert(!parse_change(data, "\"status\": \"ok\"", "\"status\": \"error\"", &out));
    assert(!parse_change(data, "\"fm24_team_id\": 448", "\"fm24_team_id\": 621", &out));
    assert(!parse_change(data, "\"slot\": 11", "\"slot\": 12", &out));
    assert(!parse_change(data, "\"slot\": 11", "\"slot\": 0", &out));
    assert(!parse_change(data, "\"slot\": 11", "\"slot\": 2", &out));
    assert(!parse_change(data, "\"slot\": 1", "\"slot\": 1, \"slot\": 1", &out));
    assert(!parse_change(data, "\"fm24_uid\": 28126242", "\"fm24_uid\": 4294967296", &out));
    assert(!parse_change(data, "\"fm24_uid\": 28126242", "\"fm24_uid\": 28106528", &out));
    assert(!parse_change(data, "\"fm24_index\": 8499", "\"fm24_index\": 8388607", &out));
    assert(!parse_change(data, "\"fm24_index\": 8499", "\"fm24_index\": -1", &out));
    assert(!parse_change(data, "\"fm24_index\": 8499", "\"fm24_index\": 08499", &out));
    assert(!parse_change(data, "\"fm24_index\": 8499", "\"fm24_index\": 8.499e3", &out));
    assert(!parse_change(data, "\"position_code\": \"GK\"", "\"position_code\": \"UNKNOWN\"", &out));
    assert(!parse_change(data, "\"position_code\": \"DR\"", "\"position_code\": \"GK\"", &out));
    assert(!parse_change(data, "\"instructions\": []", "\"instructions\": [1,]", &out));
    assert(!parse_change(data, "\"instructions\": []", "\"instructions\": [\"\\q\"]", &out));
    assert(!parse_change(data, "\"instructions\": []", "\"instructions\": [\"\xc0\x80\"]", &out));
    assert(!parse_change(data, "\"instructions\": []", "\"instructions\": [[[[[[[[[[[[[[[[[[[[[[[[[0"
                                                      "]]]]]]]]]]]]]]]]]]]]]]]]]", &out));
    assert(!parse_change(data, "\"capture_sha256\"", "\"bad\": true,}, \"capture_sha256\"", &out));
    check_burnley(&out);

    assert(parse_change(data, "\"BallPlayingGoalkeeper\"", "\"FutureRole\"", &out));
    assert(out.in_possession.slots[0].role_and_duty == 0x200001);
    assert(parse_change(data, "\"role\": \"OPWideMidfielder\"", "\"role\": \"AdvancedForward\"", &out));
    assert(out.out_of_possession.slots[7].role_and_duty == 0x400040);
    assert(parse_change(data, "\"mentality\": \"balanced\"", "\"mentality\": \"very_attacking\"", &out));
    assert(out.in_possession.mentality == 7);
}

int main(int argc, char **argv) {
    assert(argc <= 2);
    FILE *file = argc == 2 ? fopen(argv[1], "rb") : sample();
    assert(file);
    char data[FM24_AI_MAX_BYTES + 1];
    const size_t size = fread(data, 1, sizeof data, file);
    assert(size && size <= FM24_AI_MAX_BYTES && feof(file) && !ferror(file));
    assert(fclose(file) == 0);
    data[size] = '\0';
    check_bad_inputs(data, size);

    // A valid snapshot at the former default location must be ignored.
    char home[] = "./fm24-ai-tactics-test.XXXXXX";
    assert(mkdtemp(home) && !setenv("HOME", home, 1) && !chdir(home));
    const char *dirs[] = {"Library", "Application Support", "FMPro", "frontend", "fm24_ai_tactics"};
    for (size_t i = 0; i < sizeof dirs / sizeof *dirs; ++i)
        assert(!mkdir(dirs[i], 0700) && !chdir(dirs[i]));
    file = fopen("team_448.json", "wb");
    assert(file && fwrite(data, 1, size, file) == size && !fclose(file));
    Fm24AiTactics snapshot = {0};
    assert(!unsetenv("FMPRO_AI_TACTICS_DIR"));
    assert(!fm24_ai_tactics_load(BURNLEY, &snapshot));
    assert(!setenv("FMPRO_AI_TACTICS_DIR", "", 1));
    assert(!fm24_ai_tactics_load(BURNLEY, &snapshot));
    assert(!setenv("FMPRO_AI_TACTICS_DIR", ".", 1));
    assert(fm24_ai_tactics_load(BURNLEY, &snapshot));
    check_burnley(&snapshot);
    assert(!fm24_ai_tactics_load(621, &snapshot));
    assert(!unlink("team_448.json"));
    for (size_t i = sizeof dirs / sizeof *dirs; i > 0; --i)
        assert(!chdir("..") && !rmdir(dirs[i-1]));
    assert(!chdir("..") && !rmdir(home));
    puts("FM24 AI tactics tests passed");
}
