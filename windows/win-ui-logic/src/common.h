#ifndef FM24_COMMON_H
#define FM24_COMMON_H
#include "fm24_ui.h"
#include <string.h>
#define HOST(u) ((u)->host)
#define CTX(u) (HOST(u)->context)
#define CALL(u,fn,...) (HOST(u)->fn(CTX(u),__VA_ARGS__))
static inline bool person_ok(uint32_t p){return p>0 && p<0x7fffffu;}
static inline uint32_t numbered(char kind,unsigned n){return FCC('f',kind,'0'+n/10,'0'+n%10);}
UiResult start(Fm24Ui *);
UiResult rollback(Fm24Ui *,UiResult);
UiResult publish(Fm24Ui *,const UiChange *,UiResult);
#endif
