#ifndef FMPRO_FM24_PHASE_COMPARE_H
#define FMPRO_FM24_PHASE_COMPARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum {
    FM24_COMPARE_INVALID_PERSON_INDEX = 0x007fffff,
};
static bool comparable_players(uint32_t source_person,uint32_t incumbent_person,uint32_t position_mask){
    if(!position_mask||source_person==incumbent_person||
        source_person >= FM24_COMPARE_INVALID_PERSON_INDEX ||
        incumbent_person >= FM24_COMPARE_INVALID_PERSON_INDEX) {
        return false;
    }
    return true;
}
#endif
