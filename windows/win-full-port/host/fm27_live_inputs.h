#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void opening_colour(uint8_t *dest, const uint8_t *rgba) {
    float colour[4];
    for (unsigned k = 0; k < 4; ++k) colour[k] = rgba[k] / 255.0f;
    memcpy(dest, colour, sizeof colour);
}
static bool opening_valid(unsigned start,unsigned split,unsigned end,unsigned size,
                          unsigned day,unsigned reverse){
    if(end>size ||
        start < 64 || split <= start || end <= split || split-start < 32 || end-split < 32) return false;
    if (!day || day > 366 || reverse > 1) return false;
    return true;
}
