#ifndef FMPRO_FM24_TEAM_INSTRUCTIONS_H
#define FMPRO_FM24_TEAM_INSTRUCTIONS_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { FM24_TI_SUMMARY_CAPACITY = 1024 };
typedef struct { uint32_t words[3]; } Fm24TiBits;
_Static_assert(sizeof(Fm24TiBits) == 12, "FM24 team instruction bitmap");

static inline bool fm24_ti_has_bit(Fm24TiBits bits, unsigned bit) {
    return bit < 96 && (bits.words[bit / 32] & (UINT32_C(1) << (bit % 32)));
}

/* Native FM24 24.4.2 instruction IDs, in card order. The two transition
 * directions belong to their resulting phases. Unnamed bits stay invisible. */
typedef struct { uint8_t bit; const char *label; } Fm24TiLine;

static const Fm24TiLine fm24_ti_possession[] = {
    {1, "很多直传"}, {2, "更多直传"}, {3, "短传出球"}, {4, "很多短传"},
    {41, "极快的节奏"}, {42, "加快节奏"}, {43, "放慢节奏"}, {44, "极慢的节奏"},
    {45, "大幅拉开"}, {46, "相对拉开"}, {47, "相对收缩"}, {48, "大幅收缩"},
    {5, "多传空当"}, {6, "防守区域短传出球"},
    {18, "多走左路"}, {19, "多走右路"}, {20, "多走中路"}, {21, "多走两翼"},
    {22, "寻找边路插上机会"}, {23, "左侧套边插上"}, {24, "右侧套边插上"},
    {25, "肋部插上"}, {26, "左侧肋部插上"}, {27, "右侧肋部插上"},
    {8, "高球传中"}, {9, "弧线球传中"}, {10, "低平球传中"},
    {7, "尽早传中"}, {13, "有机会就射门"}, {14, "尝试把球做入禁区"},
    {15, "制造定位球机会"}, {11, "突破穿越防线"}, {12, "减少带球"},
    {16, "注重发挥"}, {17, "坚守纪律"}, {75, "更多浪费时间"}, {76, "浪费时间"},
    {49, "立即反击"}, {50, "保持队形"},
    {39, "门将 · 快速出球"}, {40, "门将 · 节奏缓一缓"},
    {28, "门将 · 地滚球出球"}, {29, "门将 · 长距离手抛球"},
    {30, "门将 · 尽量短传"}, {31, "门将 · 大脚开球"},
    {32, "出给中后卫"}, {33, "出给边后卫"}, {34, "交给两翼"}, {35, "发过对方防线"},
    {36, "出球找组织核心"}, {37, "出球找站桩中锋"}, {38, "出给指定队友"},
};

static const Fm24TiLine fm24_ti_defending[] = {
    {58, "高位逼抢"}, {59, "中位逼抢"}, {60, "低位逼抢"},
    {53, "防线大幅前压"}, {54, "后防线压上"}, {55, "后防线后撤"}, {56, "防线后撤"},
    {73, "压得更靠前"}, {74, "收缩更多"},
    {62, "大幅增加触发紧逼"}, {63, "增加触发紧逼"},
    {64, "较少触发紧逼"}, {65, "大幅减少触发紧逼"},
    {67, "立刻反抢"}, {68, "重组队形"}, {66, "逼抢门将"},
    {69, "凶狠拼抢"}, {70, "动作不要太大"},
    {77, "逼迫对手走中路"}, {78, "逼迫对手走边路"},
    {79, "阻止传中"}, {80, "放任传中"},
};

/* Collapse pairs only in the summary. FM keeps independent selections,
 * including the two compatible goalkeeper targets and the legacy flank IDs. */
static inline const char *fm24_ti_summary_label(Fm24TiBits bits, Fm24TiLine line) {
    if (!fm24_ti_has_bit(bits, line.bit)) return NULL;
    static const struct {
        uint8_t left, right, legacy;
        const char *both;
    } pairs[] = {
        {18, 19, 21, "多走两翼"},
        {23, 24, 22, "两侧套边插上"},
        {26, 27, 25, "两侧肋部插上"},
        {32, 33, 0, "出给中后卫和边后卫"},
    };
    for (size_t i = 0; i < sizeof pairs / sizeof *pairs; ++i) {
        if (line.bit == pairs[i].left && fm24_ti_has_bit(bits, pairs[i].right)) return pairs[i].both;
        if (line.bit == pairs[i].right && fm24_ti_has_bit(bits, pairs[i].left)) return NULL;
        if (line.bit == pairs[i].legacy &&
            (fm24_ti_has_bit(bits, pairs[i].left) || fm24_ti_has_bit(bits, pairs[i].right))) return NULL;
    }
    return line.label;
}

static inline void fm24_ti_format_summary(Fm24TiBits bits, char text[2][FM24_TI_SUMMARY_CAPACITY]) {
    const Fm24TiLine *lines[] = {fm24_ti_possession, fm24_ti_defending};
    const size_t counts[] = {sizeof fm24_ti_possession / sizeof *fm24_ti_possession,
                             sizeof fm24_ti_defending / sizeof *fm24_ti_defending};
    for (size_t phase = 0; phase < 2; ++phase) {
        size_t used = 0;
        for (size_t i = 0; i < counts[phase]; ++i) {
            const char *label = fm24_ti_summary_label(bits, lines[phase][i]);
            if (!label) continue;
            size_t length = strlen(label);
            if (used + (used != 0) + length >= FM24_TI_SUMMARY_CAPACITY) break;
            if (used) text[phase][used++] = '\n';
            memcpy(text[phase] + used, label, length + 1);
            used += length;
        }
        if (!used) strcpy(text[phase], "标准");
    }
}

#endif
