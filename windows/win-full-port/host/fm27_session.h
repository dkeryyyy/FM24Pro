#pragma once
#include <stdint.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static int session_uint(const char **arg, unsigned *out) {
    char *end;
    const char *start = *arg;
    while (*start == ' ')
        ++start;
    if (!isdigit((unsigned char)*start))
        return 0;
    errno = 0;
    unsigned long value = strtoul(start, &end, 10);
    if (errno || value > UINT32_MAX || (*end && *end != ' '))
        return 0;
    while (*end == ' ')
        ++end;
    *arg = end;
    *out = (unsigned)value;
    return 1;
}
typedef struct { unsigned side,n,off[11],on[11]; } SessionSubs;
static int session_pairs(const char *arg,SessionSubs *result) {
    if(!arg || !result)return 0;
    SessionSubs next={0};
    unsigned side, off, on;
    if (!session_uint(&arg, &side) || side > 1)
        goto bad;
    unsigned n = 0;
    while (*arg && n < 11) {
        if (!session_uint(&arg, &off) || !session_uint(&arg, &on))
            goto bad;
        next.off[n]=off;next.on[n]=on;++n;
    }
    if (!n || *arg)
        goto bad;
    next.n=n;next.side=side;*result=next;
    return 1;
bad:return 0;
}
static int session_target(const char *arg,unsigned current,unsigned budget,int until_phase,unsigned *out){
    if(!arg||!out)return 0;
    unsigned target=budget,phase=0;
            if ((!session_uint(&arg, until_phase ? &phase : &target) || *arg || phase > 9 ||
                            target < current || target > budget))
        return 0;
    *out=until_phase?phase:target;
    return 1;
}
