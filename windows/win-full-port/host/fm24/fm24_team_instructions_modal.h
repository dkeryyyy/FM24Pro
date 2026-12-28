#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FOURCC(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
enum {
    TI_CLICK = FOURCC('c','l','i','c'),
    TI_POSSESSION = FOURCC('p','o','S','E'),
    TI_DEFENDING = FOURCC('o','p','S','E'),
};

typedef struct { float x, y; } TiPoint;
typedef struct { float x, y, width, height; } TiBounds;
static bool ti_hit(TiBounds bounds,TiPoint point){
    return point.x >= bounds.x && point.x <= bounds.x + bounds.width - 1 &&
           point.y >= bounds.y && point.y <= bounds.y + bounds.height - 1;
}
typedef struct { unsigned tactic,slot; } TiOwner;
static uint32_t ti_card_target(bool ip,TiBounds viewport,TiBounds other,TiPoint point,
                               TiOwner owner,TiOwner panel){
    const uint32_t target = ip ? TI_DEFENDING : TI_POSSESSION;
    if(!ti_hit(viewport,point)||!ti_hit(other,point)||
        owner.tactic != panel.tactic || owner.slot != panel.slot) {
        return 0;
    }
    return target;
}
#undef FOURCC
