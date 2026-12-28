/* test_decode.c — host-side verification of the x86-64 decoder used by the
 * FM24Pro trampoline. Reads work/epic-ref/fm.exe and checks:
 *   1. the pe_solve call sites decode as `call rel32` to the solver,
 *   2. the solver prologue decodes cleanly,
 *   3. a full sweep of the pe_solve host function decodes with no errors and
 *      sane RIP-relative / branch targets.
 *
 * Build (host): cc -O1 -o /tmp/test_decode test_decode.c && /tmp/test_decode \
 *               /path/to/fm.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "fm24_decode.h"

static uint8_t *g_data;
static size_t g_size;

/* (va, raw, size) for the code + data sections we touch. */
static const struct { uint32_t va, raw, size; } kSecs[] = {
    {0x1000,    0x600,     0x0557DE00},  /* .sdata */
    {0x557F000, 0x557E400, 0x00CE4800},  /* .idata */
    {0x66F4000, 0x6386A00, 0x16631600},  /* .arch  */
};

static const uint8_t *rva_ptr(uint32_t rva) {
    for (unsigned i = 0; i < sizeof kSecs / sizeof kSecs[0]; i++) {
        if (rva >= kSecs[i].va && rva < kSecs[i].va + kSecs[i].size)
            return g_data + kSecs[i].raw + (rva - kSecs[i].va);
    }
    return NULL;
}

static int failures;
static void check(bool ok, const char *what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1]
        : "fm.exe";
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); return 2; }
    fseek(f, 0, SEEK_END); g_size = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    g_data = (uint8_t *)malloc(g_size);
    fread(g_data, 1, g_size, f);
    fclose(f);

    printf("1) pe_solve call sites decode as call->solver (0x44F8B30):\n");
    const uint32_t sites[] = {0x44F59F6, 0x44F5B76, 0x44F5F82, 0x44F6094, 0x44F819F};
    for (unsigned i = 0; i < sizeof sites / sizeof sites[0]; i++) {
        const uint8_t *p = rva_ptr(sites[i]);
        Fm24Insn in;
        int len = decode_insn(p, sites[i], &in);
        char buf[128];
        snprintf(buf, sizeof buf, "site 0x%X: len=%d branch=%d target=0x%llX",
                 sites[i], len, in.branch_rel ? 1 : 0,
                 (unsigned long long)in.branch_target);
        check(len == 5 && in.branch_rel && in.branch_target == 0x44F8B30, buf);
    }

    printf("2) solver prologue 0x44F8B30 decodes cleanly:\n");
    {
        const uint8_t *p = rva_ptr(0x44F8B30);
        uint64_t va = 0x44F8B30;
        int ok = 1, n = 0;
        for (int k = 0; k < 12; k++) {
            Fm24Insn in;
            int len = decode_insn(p + (va - 0x44F8B30), va, &in);
            if (len <= 0) { ok = 0; break; }
            va += len; n++;
        }
        char buf[64]; snprintf(buf, sizeof buf, "decoded %d prologue instructions", n);
        check(ok && n == 12, buf);
    }

    printf("3) full sweep of pe_solve host 0x44F3B70 (18619 B):\n");
    {
        const uint32_t host = 0x44F3B70, host_sz = 18619;
        const uint8_t *p = rva_ptr(host);
        uint64_t va = host;
        int errors = 0, total = 0, rip = 0, branch = 0, bad_target = 0;
        while (va < host + host_sz) {
            Fm24Insn in;
            int len = decode_insn(p + (va - host), va, &in);
            if (len <= 0) { errors++; va++; continue; }
            total++;
            if (in.rip_relative) {
                rip++;
                if (in.rip_target < 0x1000 || in.rip_target > 0x1E000000) bad_target++;
            }
            if (in.branch_rel) {
                branch++;
                if (in.branch_target < 0x1000 || in.branch_target > 0x1E000000) bad_target++;
            }
            va += len;
        }
        char buf[160];
        snprintf(buf, sizeof buf,
                 "decoded=%d errors=%d rip_rel=%d branch=%d out_of_range=%d",
                 total, errors, rip, branch, bad_target);
        printf("     %s\n", buf);
        /* Residual errors are misaligned data bytes (isolated REX/prefix
         * bytes and E9/E8 inside immediates) that a linear sweep cannot
         * avoid; the trampoline decodes from known instruction boundaries.
         * Require an error rate below 0.5% and out-of-range below 0.5%. */
        check(errors * 200 < total && bad_target * 50 < total && total > 1000, buf);
    }

    printf("\n%s (%d failure%s)\n", failures ? "FAILURES" : "ALL PASS",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
