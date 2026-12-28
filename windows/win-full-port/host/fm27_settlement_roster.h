#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
struct FixtureSettlementRoster {uint32_t count,uids[127];};
static bool roster_emit(FILE *file,uint64_t match,uint32_t tick,uint32_t clock,
                        const struct FixtureSettlementRoster rosters[2]){
    if(!file||!rosters||rosters[0].count>127||rosters[1].count>127)return false;
    int saved;
        fprintf(file, "{\"format\":\"FMR1\",\"match\":\"0x%llx\",\"tick\":%u,\"clock\":%u,\"teams\":[",
                (unsigned long long)match, tick, clock);
        for (unsigned side = 0; side < 2; side++) {
            const struct FixtureSettlementRoster *roster = &rosters[side];
            fprintf(file, "%s{\"side\":%u,\"uids\":[", side ? "," : "", side);
            for (uint32_t slot = 0; slot < roster->count; slot++) {
                if (slot) fputc(',', file);
                if (roster->uids[slot]) fprintf(file, "%u", roster->uids[slot]);
                else fputs("null", file);
            }
            fputs("]}", file);
        }
        fputs("]}\n", file);
        saved = !ferror(file);
    return saved!=0;
}
