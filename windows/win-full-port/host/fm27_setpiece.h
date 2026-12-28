#pragma once
#include <stdint.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static unsigned fm27_setpiece_number(const char **cursor, unsigned limit) {
    const char *p = *cursor;
    if (*p < '0' || *p > '9') return limit;
    unsigned value = 0;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (unsigned)(*p++ - '0');
        if (value >= limit) return limit;
    }
    *cursor = p;
    return value;
}
typedef struct { unsigned side,id,lists,used,slots[26]; int style; } Restart;
static int restart_parse(const char *spec,unsigned count,const uint32_t roster[26],Restart *out){
    if(!spec||!roster||!out||count>26||!count)return 0;
    const char *p = spec;
    unsigned side = fm27_setpiece_number(&p, 2);
    if (side > 1 || *p++ != ':') goto invalid;
    unsigned id = fm27_setpiece_number(&p, 12);
    if (id < 1 || id > 11) goto invalid;
    unsigned lists = 1;
    if (*p == ',') {
        p++;
        if (id % 2 || fm27_setpiece_number(&p, 12) != id + 1) goto invalid;
        lists = 2;
    }
    if (*p++ != ':') goto invalid;
    uint32_t keys[26];
    unsigned slots[26], used = 0;
    if (*p && *p != ':') {
        for (;;) {
            unsigned slot = fm27_setpiece_number(&p, count);
            if(slot>=count||used>=count||roster[slot]==UINT32_MAX)goto invalid;
            keys[used]=roster[slot];
            for (unsigned i = 0; i < used; i++) if (keys[i] == keys[used]) goto invalid;
            slots[used++] = slot;
            if (!*p || *p == ':') break;
            if (*p++ != ',') goto invalid;
        }
    }
    int style=-1;
    if (*p) {
        if (id < 10 || (strcmp(p, ":long") && strcmp(p, ":short"))) goto invalid;
        style = !strcmp(p, ":long");
    }
    *out=(Restart){.side=side,.id=id,.lists=lists,.used=used,.style=style};
    memcpy(out->slots,slots,used*sizeof *slots);
    return 1;
invalid:return 0;
}
static unsigned restart_type(unsigned code){
    static const uint8_t types[] = {0,5,0,0,9,9,0,0,6,6,7,5,8,7};
    return code<sizeof types?types[code]:0;
}
