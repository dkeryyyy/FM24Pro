#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* Team peers are supplied from a validated options table. */
static bool team_selection(uint8_t creator[16],unsigned option,unsigned fallback,
        unsigned bit,const uint8_t *peers,size_t count,bool semantic_keep_selection){
    if(!creator)return 0;
        int valid = !bit && option == fallback;
        if (!peers || count > 8) return 0;
        for (size_t j = 0; j < count; ++j) {
            if (peers[j] > 83) return 0;
            if (bit && peers[j] == bit) valid = 1;
        }
        if (!valid) return 0;
        for (size_t j = 0; j < count; ++j) {
            unsigned peer = peers[j];
            if (!semantic_keep_selection && peer) creator[peer / 8] &= ~(1u << (peer % 8));
        }
        if (!semantic_keep_selection && bit) creator[bit / 8] |= 1u << (bit % 8);
    return true;
}
typedef struct { uint64_t role,bits,marking; } OptionValue;
static bool cell_selection(OptionValue *entry,unsigned index,uint64_t value,
        bool changing_role,unsigned opponent,bool semantic_keep_selection){
    if(!entry)return 0;
    static const uint64_t masks[] = {
        7ULL<<25, 3ULL<<15, 3ULL<<13, 3ULL<<22, 1ULL<<24, 1ULL<<17, 3ULL<<18,
        3ULL<<1, 3ULL<<3, 15ULL<<9, 3ULL<<7, 3ULL<<29, 1ULL<<33, 3ULL<<31,
        3ULL<<34, 31ULL<<36, 3ULL<<41
    };
    const uint64_t role_mask = 0xfffffffbf91fffffULL;
    unsigned phase = index / 16, slot = index % 16;
    unsigned group = value >> 32, option = (uint8_t)value, target = (uint32_t)value >> 8;
    if (phase > 1 || slot >= 11) return 0;
    if (changing_role) {
        if (!value || (value & (value - 1)) || (value & ~role_mask)) return 0;
    } else if (group >= sizeof masks / sizeof *masks || phase != (group >= 11 && group <= 14) ||
               option >= 64 || (option && !(masks[group] & (1ULL << option)))) return 0;

    if (!changing_role) {
        if (group == 14 && option == 34) {
            if(!target || target>opponent || target>255)return 0;
        } else if (group == 14 && option == 35) {
            uint32_t lane = target >> 20, position = target & 0xfffff;
            if (!position || (position & (position - 1)) || !(position & 0x7ffd) || lane > 2 ||
                (lane && !(position & 0x6490))) return 0;
        } else if (target) return 0;
    }
    uint64_t before,expected,expected_marking=entry->marking,*role=&entry->role;
    if (changing_role) {
        before = *role;
        expected = *role = semantic_keep_selection ? before : (before & ~role_mask) | value;
    } else {
        if (group == 14) {
            uint32_t position = option == 35 ? target : 0;
            unsigned player = option == 34 ? target - 1 : 255;
            if (!semantic_keep_selection)
                entry->marking = (entry->marking & 0xffffff0000000000ULL) | ((uint64_t)player << 32) | position;
            expected_marking = entry->marking;
        }
        before = entry->bits;
        expected = entry->bits = semantic_keep_selection ? before :
                                 (before & ~masks[group]) | (option ? (1ULL << option) : 0);
    }
    return expected==(changing_role?entry->role:entry->bits) && entry->marking==expected_marking;
}
