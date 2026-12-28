/* fm24pro_bridge.c — FM24Pro Windows x64 hook bridge (Phase-3D, hardened).
 *
 * Epic Windows FM24 24.4.2+2081827, fm.exe.
 *
 * Build (Zig 0.14.1): sh build.sh
 */
#include "fm24pro_hook.h"
#include "fm24_decode.h"
#include "fm24pro_full_port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>

/* The live dual-phase engine (header-only, Windows-ready). */
#define FM24_EPIC_ENGINE 1
#include "../src/host/fm24/fm24_phase_engine.h"
#include "../src/host/fm24/fm24_phase_inmatch.h"   /* Phase-5 P2 in-match handlers */
#include "../src/host/fm24/fm24_phase_save.h"      /* Phase-6 FM24OOP2 persistence (gated) */
#include "../src/host/fm24/fm24_training_roles.h"  /* Career-scoped training roles. */
#include "../src/host/fm24/fm24_progression.h"
#include "../src/host/fm24/fm24_progression_sites.h" /* Phase-6B progression sites (gated) */

/* ====================================================================== */
/* Compact SHA-256 (self-contained; avoids extra DLL imports)             */
/* ====================================================================== */
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t bufn; } Fm24Sha256;
static const uint32_t kShaK[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha256_block(Fm24Sha256 *s, const uint8_t *p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) |
               ((uint32_t)p[i*4+2] << 8) | (uint32_t)p[i*4+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i-15],7) ^ ROR(w[i-15],18) ^ (w[i-15] >> 3);
        uint32_t s1 = ROR(w[i-2],17) ^ ROR(w[i-2],19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=s->h[0],b=s->h[1],c=s->h[2],d=s->h[3],e=s->h[4],f=s->h[5],g=s->h[6],h=s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROR(e,6) ^ ROR(e,11) ^ ROR(e,25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + kShaK[i] + w[i];
        uint32_t S0 = ROR(a,2) ^ ROR(a,13) ^ ROR(a,22);
        uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + mj;
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    s->h[0]+=a; s->h[1]+=b; s->h[2]+=c; s->h[3]+=d;
    s->h[4]+=e; s->h[5]+=f; s->h[6]+=g; s->h[7]+=h;
}
static void sha256_init(Fm24Sha256 *s) {
    s->h[0]=0x6a09e667; s->h[1]=0xbb67ae85; s->h[2]=0x3c6ef372; s->h[3]=0xa54ff53a;
    s->h[4]=0x510e527f; s->h[5]=0x9b05688c; s->h[6]=0x1f83d9ab; s->h[7]=0x5be0cd19;
    s->len = 0; s->bufn = 0;
}
static void sha256_update(Fm24Sha256 *s, const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    s->len += n;
    while (n) {
        size_t take = 64 - s->bufn;
        if (take > n) take = n;
        memcpy(s->buf + s->bufn, p, take);
        s->bufn += take; p += take; n -= take;
        if (s->bufn == 64) { sha256_block(s, s->buf); s->bufn = 0; }
    }
}
static void sha256_final(Fm24Sha256 *s, uint8_t out[32]) {
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80;
    sha256_update(s, &pad, 1);
    uint8_t zero = 0;
    while (s->bufn != 56) sha256_update(s, &zero, 1);
    uint8_t lenbuf[8];
    for (int i = 0; i < 8; i++) lenbuf[i] = (uint8_t)(bits >> (56 - 8*i));
    sha256_update(s, lenbuf, 8);
    for (int i = 0; i < 8; i++) {
        out[i*4]   = (uint8_t)(s->h[i] >> 24);
        out[i*4+1] = (uint8_t)(s->h[i] >> 16);
        out[i*4+2] = (uint8_t)(s->h[i] >> 8);
        out[i*4+3] = (uint8_t)(s->h[i]);
    }
}
static bool file_sha256_hex(const char *path, char out[65]) {
    FILE *f = fm_open(path, "rb");
    if (!f) return false;
    Fm24Sha256 s; sha256_init(&s);
    uint8_t chunk[1 << 16];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) sha256_update(&s, chunk, n);
    fclose(f);
    uint8_t digest[32];
    sha256_final(&s, digest);
    static const char hexd[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[i*2]   = hexd[digest[i] >> 4];
        out[i*2+1] = hexd[digest[i] & 15];
    }
    out[64] = 0;
    return true;
}
/* Hash an arbitrary byte range into 32 hex chars (for runtime identifiers). */
static void hash32_hex(const void *data, size_t n, char out[33]) {
    Fm24Sha256 s; sha256_init(&s);
    sha256_update(&s, data, n);
    uint8_t digest[32]; sha256_final(&s, digest);
    static const char hexd[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[i*2]   = hexd[digest[i] >> 4];
        out[i*2+1] = hexd[digest[i] & 15];
    }
    out[32] = 0;
}

/* ====================================================================== */
/* Guarded state                                                           */
/* ====================================================================== */
typedef struct {
    SRWLOCK lock;
    LONG initialized;          /* InterlockedXXX idempotence flag     */
    bool observe_only;         /* read-only observe mode (default on) */
    bool gate_passed;
    bool hooks_armed;
    bool engine_bound;
    FILE *diag;                /* logs/live-diag.log   */
    FILE *jsonl;               /* logs/phase-read.jsonl */
    FILE *calib;               /* logs/calib-dump.log  */
    uint64_t calib_seen;       /* distinct actors already hex-dumped      */
    /* Phase-7A UI-1 tactics-page widget hook (gated, FM24PRO_UI_HOOK). */
    FILE *ui_probe;            /* logs/ui-probe.log      */
    bool ui1_hooked;           /* UI-1 vtable slot hook installed          */
    uintptr_t ui1_slot_addr;   /* first installed vtable slot address      */
    uintptr_t ui1_orig_slot;   /* original value of that slot              */
    uint64_t ui1_events;       /* observed UI-1 event counter              */
    char exe_sha[65], panels_sha[65], skins_sha[65];
    Fm24NativeSolver native;
    uint64_t seq;              /* per-run JSONL sequence              */
    uint64_t qpc_per_us;       /* QPC counts per microsecond          */
    uint64_t mono_base;
    Fm24Image img;
} Fm24State;

static Fm24State g_st;
static bool g_lock_ready = false;
/* Phase-7E (Codex block-4): shutdown coordination. g_stopping makes every
 * detour pass straight through to the original function (no logs, no state);
 * g_inflight counts detours currently inside our code so shutdown can drain
 * them before closing the log FILE*. g_ui_busy serialises the UI locate/drive
 * section (block-3) so two events can never race the handle table. */
static volatile LONG g_stopping = 0;
static volatile LONG g_inflight = 0;
static volatile LONG g_ui_busy  = 0;
/* Phase-7F: UI adapter real-team capture (defined in the UI adapter section). */
static void fm24_ui_capture_team(void *team);

static void state_lock(void)   { if (g_lock_ready) AcquireSRWLockExclusive(&g_st.lock); }
static void state_unlock(void) { if (g_lock_ready) ReleaseSRWLockExclusive(&g_st.lock); }

/* ====================================================================== */
/* Community builds keep sidecars in the current user's Local AppData.
 * Use UTF-8 in shared code and wide paths at the Windows API boundary. */
static char kTestRoot[MAX_PATH];
static bool make_folder(const wchar_t *path) {
    if(CreateDirectoryW(path,NULL)) return true;
    if(GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    DWORD a=GetFileAttributesW(path);
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool resolve_test_root(void) {
    if(*kTestRoot) return true;
    wchar_t dir[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
    if(!n || n>=MAX_PATH-24 || wcscat_s(dir,MAX_PATH,L"\\FM24Pro") || !make_folder(dir)) return false;
    char root[MAX_PATH];
    if(!WideCharToMultiByte(CP_UTF8,0,dir,-1,root,MAX_PATH-112,NULL,NULL)) return false;
    strcpy_s(kTestRoot,MAX_PATH,root);
    return true;
}
static bool open_logs(void) {
    char log[MAX_PATH];
    wchar_t dir[PATH_MAX];
    snprintf(log,sizeof log,"%s\\logs",kTestRoot);
    if(!fm_wide(log,dir) || !make_folder(dir)) return false;
    snprintf(log,sizeof log,"%s\\logs\\live-diag.log",kTestRoot);
    g_st.diag=fm_open(log,"w");
    const char *detail=getenv("FM24PRO_TRACE");
    if(detail && !strcmp(detail,"1")) {
        snprintf(log,sizeof log,"%s\\logs\\ui-probe.log",kTestRoot);
        g_st.ui_probe=fm_open(log,"w");
    }
    return g_st.diag!=NULL;
}
static bool module_utf8(HMODULE module,char *out,size_t capacity) {
    wchar_t name[MAX_PATH];
    DWORD n=GetModuleFileNameW(module,name,MAX_PATH);
    return n && n<MAX_PATH && WideCharToMultiByte(CP_UTF8,0,name,-1,out,(int)capacity,NULL,NULL)>0;
}

static void diag(const char *fmt, ...) {
    if (!g_st.diag) return;
    va_list ap; va_start(ap, fmt);
    vfprintf(g_st.diag, fmt, ap);
    va_end(ap);
    fputc('\n', g_st.diag);
    fflush(g_st.diag);
}

/* ====================================================================== */
/* Observe-mode detection (default ON; flag file / env override)           */
/* ====================================================================== */
static bool file_exists(const char *path) {
    wchar_t wide[PATH_MAX];
    if(!fm_wide(path,wide)) return false;
    DWORD a = GetFileAttributesW(wide);
    return a != (DWORD)-1 && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool detect_observe_mode(void) {
    /* Environment override wins: FM24PRO_OBSERVE_ONLY = 0/false/no -> active. */
    const char *env = getenv("FM24PRO_OBSERVE_ONLY");
    if (env && env[0]) {
        if (!strcmp(env, "0") || !strcmp(env, "false") || !strcmp(env, "no"))
            return false;
        return true;
    }
    /* Flag file next to the DLL or in the test root -> observe (explicit). */
    char path[MAX_PATH];
    if (module_utf8(NULL,path,MAX_PATH-32)) {
        char *slash = strrchr(path, '\\');
        if (slash) {
            strcpy_s(slash + 1, MAX_PATH - (slash + 1 - path), "fm24pro_observe_only.flag");
            if (file_exists(path)) return true;
        }
    }
    _snprintf(path, MAX_PATH, "%s\\fm24pro_observe_only.flag", kTestRoot);
    if (file_exists(path)) return true;
    return false;
}

/* ====================================================================== */
/* Triple integrity gate                                                   */
/* ====================================================================== */
static bool gate_identity(void) {
    HMODULE fm = GetModuleHandleA("fm.exe");
    if (!fm) return false;
    char modpath[MAX_PATH];
    if (!module_utf8(fm,modpath,MAX_PATH-28)) return false;

    bool ok = true;
    ok = ok && file_sha256_hex(modpath, g_st.exe_sha);
    /* Derive data/game/<fmf> from the fm.exe directory. */
    char *slash = strrchr(modpath, '\\');
    if (slash) {
        char panels[MAX_PATH], skins[MAX_PATH];
        /* Game dir = fm.exe directory; data/game/<fmf> beneath it. */
        size_t dlen = (size_t)(slash - modpath);
        char gdir[MAX_PATH];
        memcpy(gdir, modpath, dlen); gdir[dlen] = 0;
        _snprintf(panels, MAX_PATH, "%s\\data\\game\\panels.fmf", gdir);
        _snprintf(skins,  MAX_PATH, "%s\\data\\game\\skins.fmf",  gdir);
        ok = ok && file_sha256_hex(panels, g_st.panels_sha);
        ok = ok && file_sha256_hex(skins,  g_st.skins_sha);
    } else {
        ok = false;
    }
    if (!ok) return false;
    bool match = !strcmp(g_st.exe_sha, FM24_EXPECT_EXE_SHA)
              && !strcmp(g_st.panels_sha, FM24_EXPECT_PANELS_SHA)
              && !strcmp(g_st.skins_sha, FM24_EXPECT_SKINS_SHA);
    diag("gate exe=%s panels=%s skins=%s match=%d build=%s",
         g_st.exe_sha, g_st.panels_sha, g_st.skins_sha, match ? 1 : 0,
         FM24_EXPECT_BUILD);
    return match;
}

/* ====================================================================== */
/* Read the actor's consumed tactic slot (read-only)                       */
/* ====================================================================== */
static bool is_readable(const void *p, size_t len) {
    if (!p || len == 0) return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    DWORD prot = mbi.Protect & 0xFF;
    if (prot == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD)) return false;
    uintptr_t end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    return (uintptr_t)p + len <= end;
}

/* Guarded reads: 0 when the region is not committed/readable. */
static uint8_t rd_byte(const void *p) {
    if (!is_readable(p, 1)) return 0;
    return *(const uint8_t *)p;
}
static uint32_t rd_u16(const void *p) {
    if (!is_readable(p, 2)) return 0;
    uint16_t v; memcpy(&v, p, 2); return v;
}
static uint32_t rd_u32(const void *p) {
    if (!is_readable(p, 4)) return 0;
    uint32_t v; memcpy(&v, p, 4); return v;
}
static PePtr rd_ptr(const void *p) {
    if (!is_readable(p, 8)) return NULL;
    PePtr v; memcpy(&v, p, 8); return v;
}

static uint32_t read_player_uid(const uint8_t *actor) {
    return rd_u32(actor + PE_ACTOR_UID);
}
static bool fm24_solver_detour_core(PePtr,PePtr,uint32_t,uint32_t,uint32_t);

static bool __fastcall detour_site0(uint8_t *a, uint8_t *x, uint32_t p, uint32_t s) {
    InterlockedIncrement(&g_inflight);
    bool r;
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0)
        r = g_st.native ? g_st.native(a, x, p, s) : true;
    else
        r = fm24_solver_detour_core(a, x, p, s, FM24_WIN_SITE_PRIMARY_RVA);
    InterlockedDecrement(&g_inflight);
    return r;
}
static bool __fastcall detour_site1(uint8_t *a, uint8_t *x, uint32_t p, uint32_t s) {
    InterlockedIncrement(&g_inflight);
    bool r;
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0)
        r = g_st.native ? g_st.native(a, x, p, s) : true;
    else
        r = fm24_solver_detour_core(a, x, p, s, FM24_WIN_SITE_OPPOSITE_RVA);
    InterlockedDecrement(&g_inflight);
    return r;
}

/* Overwrite a 5-byte `call rel32` with `call rel32` to the detour; no
 * instruction is stolen. The detour is a normal C function ending in `ret`,
 * so the site MUST stay a CALL (0xE8): the call pushes the return address and
 * the detour's `ret` resumes the host function right after the original call.
 * A `jmp` (0xE9) here would leave no return address and the detour's `ret`
 * would pop garbage. The detour then calls the real solver and returns its
 * bool, preserving the original call semantics exactly. */
/* Allocate a 16-byte executable relay stub (FF 25 00 00 00 00 <abs64>)
 * within +-2GB of `site` so a 5-byte `call rel32` (0xE8) never overflows
 * int32_t under Windows x64 ASLR. */
static uint8_t *alloc_near_relay(uint8_t *site, void *detour) {
    uintptr_t origin = (uintptr_t)(site + 5);
    int64_t direct = (int64_t)(uintptr_t)detour - (int64_t)origin;
    if (direct >= INT32_MIN && direct <= INT32_MAX) return (uint8_t *)detour;

    SYSTEM_INFO si; GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000u;
    uintptr_t min_addr = (origin > 0x70000000ull) ? (origin - 0x70000000ull) : 0x10000ull;
    uintptr_t max_addr = origin + 0x70000000ull;

    for (uintptr_t step = gran; step < 0x70000000ull; step += gran) {
        uintptr_t cands[2] = { origin + step, (origin > step) ? (origin - step) : 0 };
        for (int k = 0; k < 2; k++) {
            uintptr_t a = cands[k] & ~(gran - 1);
            if (a < min_addr || a > max_addr) continue;
            uint8_t *mem = (uint8_t *)VirtualAlloc((void *)a, 64,
                                MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (!mem) continue;
            int64_t d = (int64_t)(uintptr_t)mem - (int64_t)origin;
            if (d < INT32_MIN || d > INT32_MAX) {
                VirtualFree(mem, 0, MEM_RELEASE);
                continue;
            }
            /* jmp qword ptr [rip+0]; dq detour */
            mem[0] = 0xFF; mem[1] = 0x25;
            mem[2] = 0x00; mem[3] = 0x00; mem[4] = 0x00; mem[5] = 0x00;
            uint64_t target = (uint64_t)(uintptr_t)detour;
            memcpy(mem + 6, &target, 8);
            FlushInstructionCache(GetCurrentProcess(), mem, 16);
            return mem;
        }
    }
    return NULL;
}

static bool hook_call_site(Fm24Image *img, uint32_t site_rva, uint32_t expected, void *detour) {
    uint8_t *site = img->image + site_rva;
    if (site[0] != 0xE8) { diag("hook_call_site %x: opcode=%02x != E8", site_rva, site[0]); return false; }
    int32_t rel; memcpy(&rel,site+1,sizeof rel);
    uint32_t callee = site_rva + 5 + rel;
    if (callee != expected) { diag("hook_call_site %x: callee=%x != %x", site_rva, callee, expected); return false; }
    /* Reuse one relay for all callers within rel32 range of a handler. */
    static struct {void *fn; uint8_t *address;} cache[24];
    static size_t used;
    uint8_t *relay=NULL;
    for(size_t i=0;i<used;i++) if(cache[i].fn==detour) {
        int64_t off=(int64_t)(uintptr_t)cache[i].address-(int64_t)(uintptr_t)(site+5);
        if(off>=INT32_MIN && off<=INT32_MAX) {relay=cache[i].address;break;}
    }
    if(!relay) {
        relay=alloc_near_relay(site,detour);
        if(relay && used<24) {cache[used].fn=detour;cache[used++].address=relay;}
    }
    if (!relay) { diag("hook_call_site %x: failed to alloc +-2GB relay", site_rva); return false; }
    int64_t diff = (int64_t)(uintptr_t)relay - (int64_t)(uintptr_t)(site + 5);
    if (diff < INT32_MIN || diff > INT32_MAX) { diag("hook_call_site %x: rel32 overflow", site_rva); return false; }
    DWORD old;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) { diag("hook_call_site %x: VirtualProtect err=%lu", site_rva, (unsigned long)GetLastError()); return false; }
    site[0] = 0xE8;                                /* keep CALL */
    int32_t jrel = (int32_t)diff;
    memcpy(site + 1, &jrel, 4);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    BOOL restored = VirtualProtect(site, 5, old, &old);
    diag("hook_call_site %x: armed relay=%p detour=%p jrel=%d", site_rva, (void *)relay, detour, jrel);
    if(!restored) diag("hook_call_site %x: page protection restore failed",site_rva);
    return true;
}

/* ====================================================================== */
/* Trampoline (full RIP/rel32 relocation) — retained for function hooks    */
/* ====================================================================== */
static uint8_t *build_trampoline(uint8_t *src, uint64_t src_va, size_t n) {
    uint8_t *out = (uint8_t *)VirtualAlloc(NULL, n + 64,
                        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!out) return NULL;
    size_t off = 0;
    uint64_t dst_va = (uint64_t)(uintptr_t)out;
    while (off < n) {
        Fm24Insn in;
        int len = decode_insn(src + off, src_va + off, &in);
        if (len <= 0 || off + len > n) { out[off] = src[off]; off++; continue; }
        memcpy(out + off, src + off, len);
        if (in.rip_relative) {
            int32_t nd = (int32_t)((int64_t)in.rip_target -
                                   (int64_t)(dst_va + in.rip_disp_pos + 4));
            memcpy(out + off + in.rip_disp_pos, &nd, 4);
        }
        if (in.branch_rel) {
            int64_t target = (int64_t)in.branch_target;
            int64_t next = (int64_t)(dst_va + off + in.branch_pos + in.branch_rel_len);
            if (in.branch_rel_len == 4) {
                int32_t rel = (int32_t)(target - next);
                memcpy(out + off + in.branch_pos, &rel, 4);
            } else {
                int64_t rel = target - next;
                if (rel >= -128 && rel <= 127) out[off + in.branch_pos] = (uint8_t)(int8_t)rel;
            }
        }
        off += len;
    }
    {
        uint64_t back = src_va + n;
        int32_t rel = (int32_t)((int64_t)back - (int64_t)(dst_va + off + 5));
        out[off] = 0xE9; memcpy(out + off + 1, &rel, 4); off += 5;
    }
    FlushInstructionCache(GetCurrentProcess(), out, off);
    return out;
}

static void *g_slots[4];
static int g_slot_count;

bool fm24_hook_install2(Fm24Image *img, Fm24Hook2 *h, void *target, void *detour) {
    (void)img;
    memset(h, 0, sizeof *h);
    h->target = target; h->detour = detour;
    if (g_slot_count >= 4) return false;
    void *slot = calloc(1, sizeof(void *));
    if (!slot) return false;
    g_slots[g_slot_count++] = slot;
    *(void **)slot = detour;
    uint8_t *t = (uint8_t *)target;
    size_t stolen = 0;
    while (stolen < 12 && stolen < 32) {
        Fm24Insn in;
        int len = decode_insn(t + stolen, (uint64_t)(uintptr_t)(t + stolen), &in);
        if (len <= 0) break;
        if (stolen + len > 32) break;
        stolen += len;
    }
    if (stolen < 6) { free(slot); return false; }
    memcpy(h->backup, t, stolen);
    h->stolen = (int)stolen;
    h->trampoline = build_trampoline(t, (uint64_t)(uintptr_t)t, stolen);
    if (!h->trampoline) { free(slot); return false; }
    DWORD old;
    if (!VirtualProtect(t, stolen + 6, PAGE_EXECUTE_READWRITE, &old)) return false;
    int32_t disp = (int32_t)((int64_t)(uintptr_t)slot - (int64_t)(uintptr_t)(t + 6));
    t[0] = 0xFF; t[1] = 0x15; memcpy(t + 2, &disp, 4);
    FlushInstructionCache(GetCurrentProcess(), t, 6);
    VirtualProtect(t, stolen + 6, old, &old);
    h->installed = true;
    return true;
}

bool fm24_hook_remove2(Fm24Image *img, Fm24Hook2 *h) {
    (void)img;
    if (!h->installed) return false;
    uint8_t *t = (uint8_t *)h->target;
    DWORD old;
    VirtualProtect(t, 32, PAGE_EXECUTE_READWRITE, &old);
    memcpy(t, h->backup, h->stolen);
    FlushInstructionCache(GetCurrentProcess(), t, h->stolen);
    VirtualProtect(t, 32, old, &old);
    h->installed = false;
    return true;
}

/* ====================================================================== */
/* RTTI / registry / function-map helpers (Phase-3B; retained)             */
/* ====================================================================== */
static uint8_t *rtti_pool(Fm24Image *img) {
    if (FM24_RTTI_POOL_RVA + FM24_RTTI_POOL_COUNT * 64u > img->image_size) return NULL;
    return img->image + FM24_RTTI_POOL_RVA;
}
uint8_t *fm24_find_type_info(Fm24Image *img, const char *mangled) {
    uint8_t *pool = rtti_pool(img);
    if (!pool) return NULL;
    size_t name_len = strlen(mangled);
    size_t span = FM24_RTTI_POOL_COUNT * 256u;
    for (size_t off = 0; off + 24 + name_len < span; off += 8) {
        uint8_t *rec = pool + off;
        uint64_t vftable, spare;
        memcpy(&vftable, rec, 8); memcpy(&spare, rec + 8, 8);
        if (vftable != FM24_TI_VFTABLE_IMAGE || spare != 0) continue;
        if (memcmp(rec + 16, mangled, name_len) != 0) continue;
        if (rec[16 + name_len] != 0) continue;
        img->rtti_ready = true;
        return rec;
    }
    return NULL;
}
#define IDATA_RVA  0x557F000u
#define IDATA_SIZE 0xCE5000u
uint8_t *fm24_find_registry_record(Fm24Image *img, uint32_t ti_rva) {
    uint8_t *idata = img->image + IDATA_RVA;
    if (IDATA_RVA + IDATA_SIZE > img->image_size) return NULL;
    for (size_t off = 0; off + 160 <= IDATA_SIZE; off += 4) {
        uint8_t *rec = idata + off;
        uint32_t v, w12, w20;
        memcpy(&v, rec, 4); memcpy(&w12, rec + 12, 4); memcpy(&w20, rec + 20, 4);
        if (v != ti_rva) continue;
        if (w12 == 0xFFFFFFFFu && w20 == 0x40u) return rec;
    }
    return NULL;
}
int fm24_registry_methods(const uint8_t *rec, uint32_t *out, int max) {
    int n = 0;
    for (int off = 0x20; off + 8 <= 0x58 && n < max; off += 8) {
        uint32_t lo, hi;
        memcpy(&lo, rec + off, 4); memcpy(&hi, rec + off + 4, 4);
        uint32_t vals[2] = {lo, hi};
        for (int k = 0; k < 2 && n < max; k++) {
            uint32_t v = vals[k];
            if (v && (v & 0xF0000000u) == 0x40000000u) out[n++] = v & 0x0FFFFFFFu;
        }
    }
    return n;
}
bool fm24_func_bounds(Fm24Image *img, uint32_t rva, uint32_t *start, uint32_t *end) {
    const uint8_t *tab = img->image + FM24_EXCEPT_DIR_RVA;
    if (FM24_EXCEPT_DIR_RVA + FM24_EXCEPT_COUNT * 12u + 12u > img->image_size) return false;
    for (uint32_t i = 0; i < FM24_EXCEPT_COUNT; i++) {
        uint32_t b, e, u;
        memcpy(&b, tab + i*12, 4); memcpy(&e, tab + i*12 + 4, 4); memcpy(&u, tab + i*12 + 8, 4);
        (void)u;
        if (b == 0 && e == 0) break;
        if (rva >= b && rva < e) { if (start) *start = b; if (end) *end = e; return true; }
        if (b > rva) break;
    }
    return false;
}

/* ====================================================================== */
/* Image init                                                              */
/* ====================================================================== */
bool fm24_image_init(Fm24Image *img) {
    HMODULE fm = GetModuleHandleA("fm.exe");
    if (!fm) return false;
    uint8_t *base = (uint8_t *)fm;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    img->game = fm; img->image = base;
    img->image_size = nt->OptionalHeader.SizeOfImage;
    img->rtti_ready = false; img->funcs_ready = false;
    return true;
}

/* ====================================================================== */
/* Phase-7A UI-1: tactics-page widget event hook (gated, FM24PRO_UI_HOOK). */
/* The old CAPTAIN_BUTTON slot (0x565d390 -> 0x3b08e0) never fires on the   */
/* tactics overview page. We now hook slot 5 (vptr+0x28) of the classes     */
/* instantiated by that page: PITCH_WITH_TACTICS (left pitc + right fmP2)   */
/* and TEAM_TACTICS_OVERVIEW_PANEL. Each slot keeps its own original handler */
/* and is restored by fm24_ui1_uninstall().                                 */
/* ====================================================================== */
#define FM24_WIN_UI1_SLOT5_OFF       0x28u    /* slot 5 = vptr + 0x28       */
/* Verified Windows vtables (vptr points at slot 0; vptr[-8] = RTTI COL):
 *   PITCH_WITH_TACTICS               0x5762118 -> slot5 handler 0xaa60f0
 *   PITCH_WITH_BOTH_TACTICS          0x5761748 -> slot5 handler 0xaa60f0 (same)
 *   PITCH_WITH_TACTICS_OUT_OF_POSSESSION 0x57629f8 -> slot5 handler 0xaaeef0
 *   TEAM_TACTICS_OVERVIEW_PANEL      0x5769608 -> slot5 handler 0xb0cbc0
 * We install two targeted slots: the pitch class actually used by pitc/fmP2
 * (PITCH_WITH_TACTICS) and the overview panel; CAPTAIN_BUTTON is no longer
 * hooked because the tactics overview page does not instantiate it. */
#define FM24_WIN_UI1_PITCH_VT_RVA    0x5762118u
#define FM24_WIN_UI1_PITCH_HANDLER_RVA 0xaa60f0u
#define FM24_WIN_UI1_PANEL_VT_RVA    0x5769608u
#define FM24_WIN_UI1_PANEL_HANDLER_RVA 0xb0cbc0u
#define FM24_WIN_UI1_BOTH_VT_RVA     0x5761748u
#define FM24_WIN_UI1_BOTH_HANDLER_RVA 0xaa60f0u
#define FM24_WIN_UI1_OOP_VT_RVA      0x57629f8u
#define FM24_WIN_UI1_OOP_HANDLER_RVA 0xaaeef0u
#define FM24_WIN_UI1_CARD_VT_RVA     0x57664a8u
#define FM24_WIN_UI1_CARD_HANDLER_RVA 0xadc8e0u
/* Full-port UI-2 / UI-3 / P2 event anchors (all verified slot5 value ==
 * handler and 20-byte handler/target prologue in work/deepseek-full-rva-map.md §6). */
#define FM24_WIN_UI1_ROLE_PANEL_VT_RVA     0x5763538u
#define FM24_WIN_UI1_ROLE_PANEL_HANDLER_RVA 0xabcce0u
#define FM24_WIN_UI1_ROLE_MINI_VT_RVA      0x5691b48u
#define FM24_WIN_UI1_ROLE_MINI_HANDLER_RVA 0x4a3f00u
#define FM24_WIN_UI1_MINI_BASE_HANDLER_RVA 0x1216440u
#define FM24_WIN_UI1_ROLE_BUTTON_VT_RVA    0x5690918u
#define FM24_WIN_UI1_ROLE_BUTTON_HANDLER_RVA 0x49ff00u
#define FM24_WIN_UI1_ROLE_POPUP_VT_RVA     0x56964a8u
#define FM24_WIN_UI1_ROLE_POPUP_HANDLER_RVA 0x4b2e20u
#define FM24_WIN_UI1_PI_PANEL_VT_RVA       0x5767868u
#define FM24_WIN_UI1_PI_PANEL_HANDLER_RVA  0xaffa60u
#define FM24_WIN_UI1_TI_PANEL_VT_RVA       0x5768698u
#define FM24_WIN_UI1_TI_PANEL_HANDLER_RVA  0xa9afc0u
#define FM24_WIN_UI1_OVERVIEW_VT_RVA       0x574f7a8u
#define FM24_WIN_UI1_OVERVIEW_HANDLER_RVA  0x9da380u
#define FM24_WIN_UI1_STARS_VT_RVA          0x565ff98u
#define FM24_WIN_UI1_STARS_HANDLER_RVA     0x11e6cd0u
#define FM24_WIN_UI1_STARS_PROLOGUE_RVA    0xd160820u
#define FM24_WIN_UI1_DUTY_STAR_VT_RVA      0x5691e98u
#define FM24_WIN_UI1_DUTY_STAR_HANDLER_RVA 0x4a5130u
#define FM24_WIN_UI1_TRAIN_FOCUS_VT_RVA    0x56a8088u
#define FM24_WIN_UI1_TRAIN_FOCUS_HANDLER_RVA 0x501300u
#define FM24_WIN_UI1_TRAIN_WEEK_VT_RVA     0x5793a88u
#define FM24_WIN_UI1_TRAIN_WEEK_HANDLER_RVA 0x1121470u

/* Windows native role-table / Value / Record APIs (stock role renderer
 * 0xaba910 evidence, see work/deepseek-full-rva-map.md §6.1). */
#define FM24_WIN_TABLE_FACTORY_RVA   0x6365ef0u
#define FM24_WIN_TABLE_CELL_RVA      0x1166a10u
#define FM24_WIN_TABLE_ROWSET_RVA    0x1167150u
#define FM24_WIN_TABLE_CELLAT_RVA    0x11679d0u
#define FM24_WIN_TABLE_SELECT_RVA    0x116a3c0u
#define FM24_WIN_REC_INIT_KV_RVA     0x19735e0u
#define FM24_WIN_REC_DESTROY_RVA     0x19732f0u
#define FM24_WIN_VALUE_STR_RVA       0x197d540u
#define FM24_WIN_VALUE_BOOL_RVA      0x197d250u
#define FM24_WIN_VALUE_INT_RVA       0x197d3a0u
#define FM24_WIN_VALUE_U64_RVA       0x197d430u
#define FM24_WIN_VALUE_DTOR_RVA      0x197cea0u
#define FM24_WIN_UI1_PROP_RVA        0x1974e70u /* SI widget property fn       */
#define FM24_WIN_UI1_DISPATCH_RVA    0x119a3a0u /* base widget event dispatch  */

/* Exact handler prologues verified against fm.exe 33e8a2e4. */
static const uint8_t kUi1PitchPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
    0x55,0x53,0x48,0x81,0xec,0x48,0x01,0x00,0x00,0x44
};
static const uint8_t kUi1PanelPrologue[20] = {
    0x56,0x57,0x48,0x83,0xec,0x28,0x4c,0x89,0xc6,0x48,
    0x89,0xc8,0x81,0xfa,0x57,0x74,0x6e,0x44,0x74,0x24
};
static const uint8_t kUi1OopPrologue[20] = {
    0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xec,0x88,0x00,
    0x00,0x00,0x48,0x89,0xce,0x81,0xfa,0x42,0x65,0x6f
};
static const uint8_t kUi1CardPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
    0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x4c,0x89,0xc7
};
static const uint8_t kUi1RolePanelPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
    0x48,0x81,0xec,0xc0,0x00,0x00,0x00,0x4c,0x89,0xc7
};
static const uint8_t kUi1RoleButtonPrologue[20] = {
    0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x58,0x4c,
    0x89,0xc6,0x89,0xd3,0x48,0x89,0xcf,0x81,0xfa,0x77
};
static const uint8_t kUi1RolePopupPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
    0x55,0x53,0x48,0x83,0xec,0x38,0x41,0xb5,0x01,0x81
};
static const uint8_t kUi1PiPanelPrologue[20] = {
    0x56,0x57,0x48,0x83,0xec,0x28,0x4c,0x89,0xc7,0x48,
    0x89,0xce,0x81,0xfa,0x6b,0x73,0x70,0x65,0x7f,0x31
};
static const uint8_t kUi1TiPanelPrologue[20] = {
    0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x4c,0x89,0xc7,
    0x89,0xd3,0x48,0x89,0xce,0x81,0xfa,0x6d,0x77,0x68
};
static const uint8_t kUi1OverviewPrologue[20] = {
    0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x4c,
    0x89,0xc6,0x89,0xd3,0x48,0x89,0xcf,0x81,0xfa,0x4c
};
static const uint8_t kUi1StarsPrologue[20] = {
    0x56,0x53,0x48,0x83,0xec,0x28,0x48,0x89,0xce,0x81,
    0xfa,0x74,0x69,0x6e,0x69,0x75,0x42,0x48,0x89,0xf1
};
static const uint8_t kUi1DutyStarPrologue[20] = {
    0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,
    0x40,0x4d,0x89,0xc6,0x89,0xd7,0x48,0x89,0xcb,0x81
};
static const uint8_t kUi1TrainFocusPrologue[20] = {
    0x56,0x57,0x53,0x48,0x83,0xec,0x70,0x4c,0x89,0xc7,
    0x89,0xd3,0x48,0x89,0xce,0x81,0xfa,0x74,0x62,0x70
};
static const uint8_t kUi1TrainWeekPrologue[20] = {
    0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x60,
    0x4c,0x89,0xc7,0x89,0xd5,0x48,0x89,0xce,0x81,0xfa
};
static const uint8_t kUi1RoleMiniPrologue[20] = {
    0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x4c,0x89,0xc6,
    0x89,0xd7,0x48,0x89,0xcb,0x81,0xfa,0x6f,0x75,0x74
};
static const uint8_t kUiMiniBasePrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
    0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x4d,0x89,0xc6
};
static const uint8_t kUiTableCellPrologue[20] = {
    0xe9,0x0b,0x22,0x79,0x0b,0xc3,0xa9,0x09,0xd0,0xaf,
    0xe9,0xd7,0xe1,0x0e,0x00,0x0f,0x8e,0x27,0xf5,0x9e
};
static const uint8_t kUiTableRowSetPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
    0x48,0x83,0xec,0x50,0x8b,0x81,0x8c,0x03,0x00,0x00
};
static const uint8_t kUiTableCellAtPrologue[20] = {
    0xe9,0x6b,0x71,0x7a,0x0b,0x0f,0x80,0x45,0xd4,0xe3,
    0x00,0x6a,0x0f,0x8a,0xd8,0x48,0x20,0x00,0xe5,0xf2
};
static const uint8_t kUiTableSelectPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
    0x55,0x53,0x48,0x83,0xec,0x58,0x44,0x89,0xce,0x45
};
static const uint8_t kUiRecInitKvPrologue[20] = {
    0x55,0x56,0x57,0x53,0x48,0x83,0xec,0x48,0x48,0x8d,
    0x6c,0x24,0x40,0x48,0xc7,0x45,0x00,0xfe,0xff,0xff
};
static const uint8_t kUiRecDestroyPrologue[20] = {
    0x55,0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,
    0x48,0x83,0xec,0x30,0x48,0x8d,0x6c,0x24,0x30,0x48
};
static const uint8_t kUiValStrPrologue[20] = {
    0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x48,
    0x89,0xd3,0x48,0x89,0xce,0xe8,0x1c,0xfb,0xff,0xff
};
static const uint8_t kUiValBoolPrologue[20] = {
    0x56,0x53,0x48,0x83,0xec,0x28,0x89,0xd3,0x48,0x89,
    0xce,0xe8,0x10,0xfe,0xff,0xff,0x48,0x83,0xc0,0x18
};
static const uint8_t kUiValIntPrologue[20] = {
    0x56,0x57,0x48,0x83,0xec,0x28,0x89,0xd6,0x48,0x89,
    0xcf,0xe8,0xc0,0xfc,0xff,0xff,0x48,0x83,0xc0,0x28
};
static const uint8_t kUiValDtorPrologue[20] = {
    0x55,0x48,0x83,0xec,0x30,0x48,0x8d,0x6c,0x24,0x30,
    0x48,0xc7,0x45,0xf8,0xfe,0xff,0xff,0xff,0x48,0x89
};

static bool fm24_ui_hook_enabled(void) {
    const char *e = getenv("FM24PRO_UI_HOOK");
    if (e && *e)
        return !(!strcmp(e, "0") || !strcmp(e, "off") || !strcmp(e, "false"));
    /* The exact game/resource checks run before this branch. */
    return true;
}

#ifndef FM24PRO_BUILD_ID
#define FM24PRO_BUILD_ID __DATE__ "-" __TIME__
#endif
static HMODULE g_core_module;
static uint32_t g_ui_probe_lines = 0;
static void ui_probe(const char *fmt, ...) {
    if (!g_st.ui_probe) return;
    va_list ap; va_start(ap, fmt);
    vfprintf(g_st.ui_probe, fmt, ap);
    va_end(ap);
    fputc('\n', g_st.ui_probe);
    if ((++g_ui_probe_lines & 63u) == 0 || !strncmp(fmt,"UI1 install summary",19) ||
        !strncmp(fmt,"FPORT CORE",10) || !strncmp(fmt,"FPORT TI ",9) || !strncmp(fmt,"FPORT PI ",9) ||
        !strncmp(fmt,"FPORT UI3 profile",17) || !strncmp(fmt,"FPORT P2 menus",14) ||
        !strncmp(fmt,"FPORT P2 FM24TRN2",17) || !strncmp(fmt,"FPORT drag ",11) ||
        !strncmp(fmt,"FPORT UI2 role render",21) || !strncmp(fmt,"FPORT bind",10))
        fflush(g_st.ui_probe);
}
static bool ui_is_teardown_event(uint32_t fourcc) {
    return fourcc == 0x6b696c6cu /* kill */ ||
           fourcc == 0x6470646cu /* dpdl */ ||
           fourcc == 0x70486444u /* pHdD */;
}

/* UI-1 event detour: same calling convention as the original handler
 * (Microsoft x64: rcx=self, rdx=event FourCC, r8=event data). Logs the
 * event, forwards to the slot's original handler, returns its value. */
typedef bool (*Fm24Ui1Handler)(void *, uint32_t, void *);
/* Phase-7C forward refs (defined in the adapter section below): cache a live
 * SI widget from the first event and re-drive the UI-1 render, so the real
 * vtable calls (Find slot 29 / Property slot 16) execute against a real widget
 * as soon as the tactics page emits events. */
static void     *g_ui_widget;
static void     *g_ui_container;
static uint32_t  g_ui_nhandles;
static bool      si_is_widget(void *p);
static void     *si_parent(void *w);
static uint32_t  si_widget_id(void *w);
static uint32_t  ui_vtable_rva(void *w);
static void      fm24_ui_win_drive(void);
static bool      fm24_ui_win_locate(void);
static void     *si_vptr(void *w);
static bool      fm24_ui_right_bound_state(void);
static bool      fm24_ui_on_kill(void *self);
static bool g_ui_preview;
static void      ui_oop_release_copy(void);
static bool      ui_oop_is_right_card_widget(void *w);
static void      ui_oop_sync_table_from_cards(void);
static void      ui_mm_unbind(void);
static uint32_t  g_ui_active_oop_mask = 0;
static uint32_t  g_ui_active_ip_mask = 0;
static volatile LONG g_ui_role_panel_seen = 0;
static uint64_t g_ui_role_last_panel_ms = 0;
static void      ui_full_event_probe(int kind, void *self, uint32_t fourcc, void *data);
static void      ui_fullport_init(void);
static void      ui_fullport_persist_save(void);
static void      ui_fullport_after_table_sync(bool changed);
static bool      ui_is_teardown_event(uint32_t fourcc);
static bool      ui_role_panel_event(void *self, uint32_t fourcc, void *data,
                                     Fm24Ui1Handler orig);
static bool      ui_role_mini_event(void *self, uint32_t fourcc, void *data,
                                    Fm24Ui1Handler orig);
static void     *ui_role_find_desc(void *root, uint32_t id, int depth);
static void      ui_role_send_click(void *widget);
static volatile LONG g_ui_drive_suppressed = 0;
static volatile LONG g_ui1_reentries = 0;
static uint64_t  g_ui1_next_unbound_ms = 0;
static uint64_t  g_ui1_last_bound_drive_ms = 0;
static bool      g_ui1_unbound_initial_done = false;
static uint64_t  g_ui1_unbound_cooldown_ms = 32;

static _Atomic bool ui_copy_pending,ui_match_ti_ready;
static void ui_sidebar_after_bind(void *root);
static bool ui1_common_detour(void *self, uint32_t fourcc, void *data,
                              Fm24Ui1Handler orig, const char *source) {
    /* Increment inflight BEFORE checking g_stopping, and decrement AFTER orig() returns. */
    InterlockedIncrement(&g_inflight);
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0) {
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    /* Reentrancy guard: while locate/native_bind/drive holds g_ui_busy (the
     * game can synchronously emit PITCH_WITH_TACTICS events from 0x9b3bdb0 /
     * card rebuilds), forward the original handler directly. Never acquire a
     * second lock, never drop the event, never deadlock. */
    if (InterlockedCompareExchange(&g_ui_busy, 0, 0) != 0) {
        InterlockedIncrement(&g_ui1_reentries);
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    g_st.ui1_events++;
    if (g_st.ui1_events <= 200 || (g_st.ui1_events % 16384 == 0)) {
        char tag[5] = { (char)(fourcc >> 24), (char)(fourcc >> 16),
                        (char)(fourcc >> 8), (char)fourcc, 0 };
        ui_probe("UI1 event #%llu source=%s fourcc=%s self=%p data=%p",
                 (unsigned long long)g_st.ui1_events, source, tag, self, data);
    }
    /* Destruction/teardown events must never trigger locate+drive or any
     * si_setprop. Clear cached widget state and suppress further drives until
     * a fresh tactics-page pitch/panel attach event. */
    if (ui_is_teardown_event(fourcc)) {
        InterlockedExchange(&g_ui_drive_suppressed, 1);
        if (InterlockedCompareExchange(&g_ui_busy, 1, 0) == 0) {
            if (fm24_ui_on_kill(self)) {
                g_ui1_unbound_initial_done = false;
                g_ui1_next_unbound_ms = 0;
                g_ui1_last_bound_drive_ms = 0;
                g_ui1_unbound_cooldown_ms = 32;
            }
            bool tr = orig(self, fourcc, data);
            InterlockedExchange(&g_ui_busy, 0);
            InterlockedDecrement(&g_inflight);
            return tr;
        }
        bool tr = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return tr;
    }
    /* Bind after SI builds the children and fills CLIENT_TACTIC. The
     * constructor event has neither. Never wait for the first mouse move. */
    bool r=orig(self,fourcc,data);
    /* Live match pitches send TacP and redraw notifications continuously.
     * Only an attach/layout event or a pending copy can change the binding. */
    bool attach = fourcc==0x6c61796fu || fourcc==0x696e6974u ||
                  fourcc==0x666f6343u || fourcc==0x65747570u;
    bool ready = attach || fourcc==0x75706467u || fourcc==0x7368776eu ||
                 fourcc==0x73687770u || fourcc==0x706f6c79u;
    /* Reopening a match popup can first notify the real left pitch via
     * TacP. Permit that first attachment, not polling by every match pitch. */
    bool late=!g_ui_widget && (fourcc==0x54616350u || fourcc==0x70726c79u ||
               fourcc==0x654d5570u || fourcc==0x73755570u || fourcc==0x436f5570u);
    if (!ready && late && !g_stopping && !g_ui_busy) {
        uint32_t id=si_widget_id(self);
        ready=id==0x70697463u || id==0x666d5032u;
    }
    if (fourcc==0x6e657720u || g_stopping || g_ui_busy ||
        (!ready && !atomic_load(&ui_copy_pending))) {
        InterlockedDecrement(&g_inflight);
        return r;
    }
    if (self && si_is_widget(self)) {
        uint32_t svt = ui_vtable_rva(self);
        if (svt == FM24_WIN_UI1_PITCH_VT_RVA ||
            svt == FM24_WIN_UI1_PANEL_VT_RVA ||
            svt == FM24_WIN_UI1_CARD_VT_RVA)
            InterlockedExchange(&g_ui_drive_suppressed, 0);
        bool bound = fm24_ui_right_bound_state();
        uint64_t now = GetTickCount64();
        bool unbound_try = false;
        bool want = false;
        if (!bound) {
            uint32_t id=si_widget_id(self);
            bool root=svt==FM24_WIN_UI1_PANEL_VT_RVA || id==0x666d5032u;
            bool retry=!g_ui1_unbound_initial_done || now>=g_ui1_next_unbound_ms;
            want=(ready && root && fourcc!=0x706f6c79u && fourcc!=0x666f6343u) ||
                 (retry && (ready || atomic_load(&ui_copy_pending)));
            unbound_try=want;
        } else {
            bool first = (g_ui_widget == NULL);
            bool time_ok = attach && (now >= g_ui1_last_bound_drive_ms + 500);
            bool force_update = (fourcc == 0x65747570u); /* 'etup' tactic update */
            want = first || force_update || atomic_load(&ui_copy_pending) ||
                   (attach && (g_st.ui1_events % 64 == 0)) || time_ok;
        }
        /* The pitch drive is throttled. A completed layout must still
         * recover the cards even inside the 500 ms interval. */
        if (!want && (fourcc==0x6c61796fu || fourcc==0x7368776eu || fourcc==0x73687770u) &&
            (svt==FM24_WIN_UI1_PANEL_VT_RVA || si_widget_id(self)==0x70697463u) &&
            InterlockedCompareExchange(&g_ui_busy,1,0)==0) {
            ui_sidebar_after_bind(self);
            InterlockedExchange(&g_ui_busy,0);
        }
        if (want) {
            if (InterlockedCompareExchange(&g_ui_busy, 1, 0) == 0) {
                LONG re_before = InterlockedCompareExchange(&g_ui1_reentries, 0, 0);
                bool first = (g_ui_widget == NULL);
                char tag[5] = { (char)(fourcc >> 24), (char)(fourcc >> 16),
                                (char)(fourcc >> 8), (char)fourcc, 0 };
                g_ui_widget = self;
                ui_probe("UI1 %s [%s] widget %p (fourcc %.4s bound=%d unbound_try=%d) "
                         "- locate+drive",
                         first ? "cached" : "refresh", source, self, tag,
                         bound ? 1 : 0, unbound_try ? 1 : 0);
                if (fm24_ui_win_locate()) fm24_ui_win_drive();
                bool now_bound = fm24_ui_right_bound_state();
                if (unbound_try) g_ui1_unbound_initial_done = true;
                if (now_bound) {
                    g_ui1_unbound_initial_done = false; /* bind loss -> immediate next try */
                    g_ui1_next_unbound_ms = 0;
                    g_ui1_last_bound_drive_ms = GetTickCount64();
                    g_ui1_unbound_cooldown_ms = 32;
                } else if (unbound_try) {
                    g_ui1_next_unbound_ms = GetTickCount64() + g_ui1_unbound_cooldown_ms;
                    if (g_ui1_unbound_cooldown_ms < 256)
                        g_ui1_unbound_cooldown_ms *= 2;
                }
                LONG re_after = InterlockedCompareExchange(&g_ui1_reentries, 0, 0);
                if (re_after != re_before)
                    ui_probe("UI1 reentry during drive: %ld event(s) forwarded to orig",
                             (long)(re_after - re_before));
                InterlockedExchange(&g_ui_busy, 0);
            }
        }
    }
    InterlockedDecrement(&g_inflight);
    return r;
}

static bool __fastcall ui1_pitch_detour(void *self, uint32_t fourcc, void *data) {
    Fm24Ui1Handler orig =
        (Fm24Ui1Handler)(g_st.img.image + FM24_WIN_UI1_PITCH_HANDLER_RVA);
    return ui1_common_detour(self, fourcc, data, orig, "pitch");
}
static bool ui_full_record_u64(void *record, uint32_t key, uint64_t *out);
static bool __fastcall ui1_panel_detour(void *self, uint32_t fourcc, void *data) {
    Fm24Ui1Handler orig = (Fm24Ui1Handler)(g_st.img.image + FM24_WIN_UI1_PANEL_HANDLER_RVA);
    return ui1_common_detour(self, fourcc, data, orig, "panel");
}
static bool ui_drag_route(void *,uint32_t,void *,Fm24Ui1Handler,bool *);
static void ui_drag_prepare(void *);
/* Card widget events: intercept only right-pitch cards owned by our detached
 * tactic (card+0x1b0 == g_ui_oop_tactic). Native card drag/drop (drgs/dgen/
 * dgex/dgdp) already operates on the card owner; we hold g_ui_busy while
 * forwarding it so nested card events pass straight through orig and the
 * independent OOP slot table is re-synchronised from the 24 real cards after
 * a drop. Left cards and all other card events pass through untouched. */
static bool __fastcall ui1_card_detour(void *self, uint32_t fourcc, void *data) {
    Fm24Ui1Handler orig =
        (Fm24Ui1Handler)(g_st.img.image + FM24_WIN_UI1_CARD_HANDLER_RVA);
    InterlockedIncrement(&g_inflight);
    bool routed = false;
    if (!g_stopping && ui_drag_route(self, fourcc, data, orig, &routed)) {
        InterlockedDecrement(&g_inflight);
        return routed;
    }
    if (fourcc!=0x636c6963u && fourcc!=0x64726773u &&
        fourcc!=0x6467656eu && fourcc!=0x65747570u) {
        bool r=orig(self,fourcc,data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    if ((fourcc==0x636c6963u || fourcc==0x64726773u) && self && si_is_widget(self) &&
        ui_vtable_rva(self) == FM24_WIN_UI1_CARD_VT_RVA &&
        !ui_oop_is_right_card_widget(self)) {
        g_ui_active_oop_mask = 0; /* left-pitch card interaction clears right target */
        g_ui_active_ip_mask = si_widget_id(self);
    }
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_ui_busy, 0, 0) != 0 ||
        !ui_oop_is_right_card_widget(self)) {
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    {
        uint32_t mid = si_widget_id(self);
        if (mid && (fourcc == 0x636c6963u /* clic */ || fourcc == 0x64726773u ||
                    fourcc == 0x6467656eu || fourcc == 0x65747570u))
            g_ui_active_oop_mask = mid;
        if (fourcc == 0x636c6963u || fourcc == 0x64726773u)
            g_ui_active_ip_mask = 0;
    }
    bool r = orig(self,fourcc,data);
    if (!g_ui_preview && fourcc == 0x636c6963u /* clic */ &&
        InterlockedCompareExchange(&g_stopping, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_ui_busy, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_ui_drive_suppressed, 0, 0) == 0) {
        /* Clicking a right OOP card itself should also reach the role
         * selector, even if the embedded mini role button is hidden or too
         * small for the user to hit. */
        uint64_t now = GetTickCount64();
        bool recent_panel = (g_ui_role_last_panel_ms &&
                             now < g_ui_role_last_panel_ms + 300);
        void *rodu = ui_role_find_desc(self, 0x726f6475u /* rodu */, 10);
        if (rodu && !recent_panel) {
            g_ui_active_oop_mask = si_widget_id(self);
            ui_probe("FPORT UI2 right card click -> rodu=%p mask=0x%x", rodu,
                     (unsigned)g_ui_active_oop_mask);
            ui_role_send_click(rodu);
        } else if (rodu)
            ui_probe("FPORT UI2 right card click fallback skipped: role panel just opened");
    }
    InterlockedDecrement(&g_inflight);
    return r;
}

/* Full-port UI-2 / UI-3 / P2 event hooks (stage 7-J).  Each hook is installed
 * only after exact slot-value + 20-byte prologue verification and restored by
 * fm24_ui1_uninstall().  Probe is read-only unless a verified path updates the
 * bridge-owned OOP/roles state; unknown secondary paths downgrade to logging. */
#define UI_FULL_DETOURS(X) \
    X(role_button,    4, FM24_WIN_UI1_ROLE_BUTTON_HANDLER_RVA) \
    X(role_popup,     5, FM24_WIN_UI1_ROLE_POPUP_HANDLER_RVA) \
    X(pi_panel,       6, FM24_WIN_UI1_PI_PANEL_HANDLER_RVA) \
    X(ti_panel,       7, FM24_WIN_UI1_TI_PANEL_HANDLER_RVA) \
    X(overview,       8, FM24_WIN_UI1_OVERVIEW_HANDLER_RVA) \
    X(stars,          9, FM24_WIN_UI1_STARS_HANDLER_RVA) \
    X(duty_star,     10, FM24_WIN_UI1_DUTY_STAR_HANDLER_RVA) \
    X(train_focus,   11, FM24_WIN_UI1_TRAIN_FOCUS_HANDLER_RVA) \
    X(train_week,    12, FM24_WIN_UI1_TRAIN_WEEK_HANDLER_RVA)

static bool __fastcall ui_full_detour_common(void *self, uint32_t fourcc, void *data,
                                             Fm24Ui1Handler orig, int kind) {
    InterlockedIncrement(&g_inflight);
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0) {
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    if (ui_is_teardown_event(fourcc) ||
        InterlockedCompareExchange(&g_ui_drive_suppressed, 0, 0) != 0) {
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    if (InterlockedCompareExchange(&g_ui_busy, 0, 0) == 0) {
        if (InterlockedCompareExchange(&g_ui_busy, 1, 0) == 0) {
            ui_full_event_probe(kind, self, fourcc, data);
            InterlockedExchange(&g_ui_busy, 0);
        }
    }
    bool r = orig(self, fourcc, data);
    InterlockedDecrement(&g_inflight);
    return r;
}
#define UI_FULL_DETOUR_FN(name, kind, hrva) \
static bool __fastcall ui_full_##name##_detour(void *self, uint32_t fourcc, void *data) { \
    Fm24Ui1Handler orig = (Fm24Ui1Handler)(g_st.img.image + (hrva)); \
    return ui_full_detour_common(self, fourcc, data, orig, (kind)); \
}
UI_FULL_DETOURS(UI_FULL_DETOUR_FN)
#undef UI_FULL_DETOUR_FN

static bool __fastcall ui_full_role_panel_detour(void *self, uint32_t fourcc, void *data) {
    Fm24Ui1Handler orig =
        (Fm24Ui1Handler)(g_st.img.image + FM24_WIN_UI1_ROLE_PANEL_HANDLER_RVA);
    return ui_role_panel_event(self, fourcc, data, orig);
}

static bool __fastcall ui_full_role_mini_detour(void *self, uint32_t fourcc, void *data) {
    Fm24Ui1Handler orig =
        (Fm24Ui1Handler)(g_st.img.image + FM24_WIN_UI1_ROLE_MINI_HANDLER_RVA);
    return ui_role_mini_event(self, fourcc, data, orig);
}

#define FM24_WIN_UI1_POS_IND_VT_RVA      0x5750958u
#define FM24_WIN_UI1_POS_IND_HANDLER_RVA 0x9e45b0u
static const uint8_t kUi1PosIndPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
    0x53,0x48,0x81,0xec,0xd0,0x00,0x00,0x00,0x4c,0x89
};
static bool view_positions_event(void *p,uint32_t e,void *data);
static void view_positions_refresh(void *p,const void *o,const void *change);
static bool view_pitch_event(void *p,uint32_t e,void *data);
static void view_pitch_refresh(void *p,const void *o,const void *change);
static bool view_attributes_event(void *p,uint32_t e,void *data);
static void view_attributes_refresh(void *p,const void *o,const void *change);
static bool view_page_event(void *p,uint32_t e,void *data);
static bool view_role_prop(void *,uint32_t,const void *);
static bool view_sidebar(void *p,uint32_t e,void *data);
static void ep_staff_refresh(void *,const void *,const void *);
static void ep_preview_refresh(void *,const void *,const void *);
static bool ep_preview_event(void *,uint32_t,void *);
static bool view_instructions(void *p,uint32_t e,void *data);
static void view_list_refresh(void *p,const void *o,const void *change);
static bool ui_full_pos_ind_detour(void *,uint32_t,void *);
static void *ui_full_ti_factory_detour(void *,void *);
static bool ui_full_ti_strat_detour(void *,uint32_t,void *);
static bool ui_ti_overview(void *,uint32_t,void *);
static bool ui_ti_modal(void *,uint32_t,void *);
static bool ui_pitch_bind_tactic_call(void *,void *,const char *);
static bool ui_ti_pitch_property(void *,uint32_t,const void *);
static void ui_ti_pitch_layout(void *,bool);
static void ui_role_geometry(void *,const uint32_t *,size_t,float *,float *);
static void ui_role_relayout(void *);
static void ui_badge_board(unsigned);
static bool ui_dial_property(void *,uint32_t,const void *);
static bool ui_mm_event(void *,uint32_t,void *);
static bool ui_mm_continue(void *,uint32_t,void *);
static void ui_hover_refresh(void *,const void *,const void *);
static void ui_roster_refresh(void *);
static bool planner_property(void *,uint32_t,const void *);
static bool planner_event(void *,uint32_t,void *);
static void planner_refresh(void *,const void *,const void *);
static bool planner_list_refresh(void *);
static void planner_list_changed(void *,const void *,const void *);
static void growth_assign(void *,void *);
static void ui_ti_overview_refresh(void *);
static void ui_ti_side_refresh(void *);
static bool ui_copy_can_publish(void *);
static bool ui_copy_is_match(void *);
static bool planner_set(void *,uint32_t,const void *);
static void ui_mini_refresh(void *);
static bool ui_mini_property(void *,uint32_t,const void *);
static const Fm27PositionRole *ui_preview_role(unsigned phase,uint32_t mask);
static void ui_depth_sync(bool);
static void ui_scout_card(void *);
static void ui_roster_sync(void);
static bool ui_ti_property(void *,uint32_t,const void *);
static bool ui_train_ip(void *,uint32_t,void *);
static bool ui_train_oop(void *,uint32_t,void *);
static void ui_profile_refresh(void *,const void *,const void *);
static bool ui_train_info(void *,uint32_t,void *);
static void ui_train_refresh(void *,const void *,const void *);
static void ui_train_show(void *,bool);
static void ui_role_build(void *);
static void ui_role_refresh(void *,const void *,const void *);
#define FM24_WIN_UI1_INDIV_TRAIN_VT_RVA      0x5670ac8u
#define FM24_WIN_UI1_INDIV_TRAIN_HANDLER_RVA 0x40fd00u
static const uint8_t kUi1IndivTrainPrologue[20] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
    0x55,0x53,0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x0f
};
static bool ui_full_indiv_train_detour(void *,uint32_t,void *);

typedef struct {
    const char *name;
    uint32_t vtable_rva;
    uint32_t handler_rva;
    uint32_t prologue_rva;      /* 0 = handler_rva; thunk target otherwise */
    const uint8_t *prologue;
    size_t prologue_len;
    uintptr_t slot_addr;
    uintptr_t orig_slot;
    uintptr_t detour_va;
    bool installed;
    int kind;
    uint32_t slot_offset; /* zero defaults to the event slot */
} Fm24UiHookSlot;
static Fm24UiHookSlot g_ui_hook_slots[] = {
    { "PITCH_WITH_TACTICS", FM24_WIN_UI1_PITCH_VT_RVA,
      FM24_WIN_UI1_PITCH_HANDLER_RVA, 0, kUi1PitchPrologue,
      sizeof kUi1PitchPrologue, 0, 0, 0, false, 0 },
    { "TEAM_TACTICS_OVERVIEW_PANEL", FM24_WIN_UI1_PANEL_VT_RVA,
      FM24_WIN_UI1_PANEL_HANDLER_RVA, 0, kUi1PanelPrologue,
      sizeof kUi1PanelPrologue, 0, 0, 0, false, 1 },
    { "TACTICS_ICON_INFO_PANEL_CARD", FM24_WIN_UI1_CARD_VT_RVA,
      FM24_WIN_UI1_CARD_HANDLER_RVA, 0, kUi1CardPrologue,
      sizeof kUi1CardPrologue, 0, 0, 0, false, 2 },
    { "ROLE_DUTY_SELECTOR_PANEL", FM24_WIN_UI1_ROLE_PANEL_VT_RVA,
      FM24_WIN_UI1_ROLE_PANEL_HANDLER_RVA, 0, kUi1RolePanelPrologue,
      sizeof kUi1RolePanelPrologue, 0, 0, 0, false, 3 },
    { "POSITION_ROLE_DUTY_POPUP_BUTTON", FM24_WIN_UI1_ROLE_BUTTON_VT_RVA,
      FM24_WIN_UI1_ROLE_BUTTON_HANDLER_RVA, 0, kUi1RoleButtonPrologue,
      sizeof kUi1RoleButtonPrologue, 0, 0, 0, false, 4 },
    { "ROLE_POPUP_BUTTON", FM24_WIN_UI1_ROLE_POPUP_VT_RVA,
      FM24_WIN_UI1_ROLE_POPUP_HANDLER_RVA, 0, kUi1RolePopupPrologue,
      sizeof kUi1RolePopupPrologue, 0, 0, 0, false, 5 },
    { "TACTICS_PLAYER_INSTRUCTIONS_PANEL", FM24_WIN_UI1_PI_PANEL_VT_RVA,
      FM24_WIN_UI1_PI_PANEL_HANDLER_RVA, 0, kUi1PiPanelPrologue,
      sizeof kUi1PiPanelPrologue, 0, 0, 0, false, 6 },
    { "TACTICS_TEAM_INSTRUCTIONS_PANEL", FM24_WIN_UI1_TI_PANEL_VT_RVA,
      FM24_WIN_UI1_TI_PANEL_HANDLER_RVA, 0, kUi1TiPanelPrologue,
      sizeof kUi1TiPanelPrologue, 0, 0, 0, false, 7 },
    { "PLAYER_OVERVIEW_PANEL", FM24_WIN_UI1_OVERVIEW_VT_RVA,
      FM24_WIN_UI1_OVERVIEW_HANDLER_RVA, 0, kUi1OverviewPrologue,
      sizeof kUi1OverviewPrologue, 0, 0, 0, false, 8 },
    { "STARS_RANGE_STRIP", FM24_WIN_UI1_STARS_VT_RVA,
      FM24_WIN_UI1_STARS_HANDLER_RVA, FM24_WIN_UI1_STARS_PROLOGUE_RVA,
      kUi1StarsPrologue, sizeof kUi1StarsPrologue, 0, 0, 0, false, 9 },
    { "POSITION_ROLE_DUTY_STAR_RANGE_BASED_PICTURE",
      FM24_WIN_UI1_DUTY_STAR_VT_RVA, FM24_WIN_UI1_DUTY_STAR_HANDLER_RVA, 0,
      kUi1DutyStarPrologue, sizeof kUi1DutyStarPrologue, 0, 0, 0, false, 10 },
    { "TRAINING_FOCUS_SELECTION_WIDGET", FM24_WIN_UI1_TRAIN_FOCUS_VT_RVA,
      FM24_WIN_UI1_TRAIN_FOCUS_HANDLER_RVA, 0, kUi1TrainFocusPrologue,
      sizeof kUi1TrainFocusPrologue, 0, 0, 0, false, 11 },
    { "TEAM_TRAINING_WEEK_PANEL", FM24_WIN_UI1_TRAIN_WEEK_VT_RVA,
      FM24_WIN_UI1_TRAIN_WEEK_HANDLER_RVA, 0, kUi1TrainWeekPrologue,
      sizeof kUi1TrainWeekPrologue, 0, 0, 0, false, 12 },
    { "POSITION_ROLE_DUTY_POPUP_BUTTON_MINI", FM24_WIN_UI1_ROLE_MINI_VT_RVA,
      FM24_WIN_UI1_ROLE_MINI_HANDLER_RVA, 0, kUi1RoleMiniPrologue,
      sizeof kUi1RoleMiniPrologue, 0, 0, 0, false, 13 },
    { "PLAYER_POSITIONS_INDICATOR_PANEL", FM24_WIN_UI1_POS_IND_VT_RVA,
      FM24_WIN_UI1_POS_IND_HANDLER_RVA, 0, kUi1PosIndPrologue,
      sizeof kUi1PosIndPrologue, 0, 0, 0, false, 14 },
    { "TI_STRATEGIES_FACTORY", 0x55a64a8u, 0x1431f0u, 0,
      (const uint8_t[]){0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x89,0xd6,0xe8,0x22,0xde,0x7b,0x01,0xba,0xe0,0x0b,0x00,0x00,0x48},
      20, 0, 0, 0, false, 15, 0x8 },
    { "TACTICS_TEAM_STRATEGIES_CONTAINER", 0x55a5d38u, 0x141a30u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xc0,0x00,0x00,0x00,0x4c,0x89,0xc7},
      20, 0, 0, 0, false, 16, 0x28 },
    { "TACTICS_OVERVIEW_PANEL", 0x5767498u, 0xaf1f80u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xb8,0x05,0x00,0x00,0x44},
      20, 0, 0, 0, false, 18, 0x28 },
    { "MODAL_SHEET", 0x5811c68u, 0x10fa0a0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x38,0x4c,0x89,0xc7,0x89,0xd3,0x48,0x89},
      20, 0, 0, 0, false, 19, 0x28 },
    { "TACTICS_TEAM_STRATEGIES_CONTAINER::set", 0x55a5ea8u, 0x13c440u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x4d,0x89,0xc6,0x49,0x89,0xcf,0x81,0xfa,0x42},
      20, 0, 0, 0, false, 20, 0x18 },
    { "INDIVIDUAL_POSITION_TRAINING_POPUP", 0x566ff18u, 0x40d230u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xa8,0x00,0x00,0x00,0x0f},
      20, 0, 0, 0, false, 21, 0x28 },
    { "POPUP_BUTTON::fmOT", 0x581f858u, 0x11ca450u, 0,
      (const uint8_t[]){0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x70,0x4c,0x89,0xc7,0x89,0xd3,0x48,0x89,0xce,0x81,0xfa},
      20, 0, 0, 0, false, 22, 0x28 },
    { "PLAYER_POSITIONS_INDICATOR_PANEL::refresh", 0x5750958u, 0x9e1e50u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x98,0x01,0x00,0x00,0x48},
      20, 0, 0, 0, false, 23, 0x1e0 },
    { "PLAYER_TRAINING_INFORMATION", 0x57531d8u, 0xa0c6d0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xc8,0x00,0x00,0x00,0x4c},
      20, 0, 0, 0, false, 24, 0x28 },
    { "PLAYER_TRAINING_INFORMATION::refresh", 0x57531d8u, 0xa0a7f0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x49},
      20, 0, 0, 0, false, 25, 0x1e0 },
    { "INDIVIDUAL_POSITION_TRAINING_POPUP::show", 0x566ff18u, 0x11cce90u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x10,0x01,0x00,0x00,0x41,0x89,0xd6},
      20, 0, 0, 0, false, 26, 0x1f0 },
    { "INDIVIDUAL_TRAINING_POPUP::show", 0x5670ac8u, 0x11cce90u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x10,0x01,0x00,0x00,0x41,0x89,0xd6},
      20, 0, 0, 0, false, 52, 0x1f0 },
    { "POPUP_BUTTON::fmOT::show", 0x581f858u, 0x11cce90u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x10,0x01,0x00,0x00,0x41,0x89,0xd6},
      20, 0, 0, 0, false, 27, 0x1f0 },
    { "ROLE_DUTY_SELECTOR_PANEL::build", 0x5763538u, 0xab9bd0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x78,0x48,0x89,0xcb,0x48},
      20, 0, 0, 0, false, 28, 0x1d0 },
    { "ROLE_DUTY_SELECTOR_PANEL::refresh", 0x5763538u, 0xaba910u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x78,0x01,0x00,0x00,0x48},
      20, 0, 0, 0, false, 29, 0x1e0 },
    { "view_positions_event", 0x5750408u, 0x9e4410u, 0,
      (const uint8_t[]){0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xec,0x98,0x00,0x00,0x00,0x4c,0x89,0xc7,0x48,0x89,0xce,0x81,0xfa},
      20, 0, 0, 0, false, 30, 0x28 },
    { "view_positions_refresh", 0x5750408u, 0x9dfa90u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x98,0x00,0x00,0x00,0x48},
      20, 0, 0, 0, false, 31, 0x1e0 },
    { "view_pitch_event", 0x56844e8u, 0x466e80u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x38,0x4c,0x89,0xc6,0x48,0x89,0xcf,0x81},
      20, 0, 0, 0, false, 32, 0x28 },
    { "view_pitch_refresh", 0x56844e8u, 0x467130u, 0,
      (const uint8_t[]){0x4c,0x8d,0x81,0xb8,0x01,0x00,0x00,0x8b,0x91,0xb0,0x01,0x00,0x00,0xe9,0x0e,0x00,0x00,0x00,0xcc,0xcc},
      20, 0, 0, 0, false, 33, 0x1e0 },
    { "view_attributes_event", 0x573a5c8u, 0x93dd90u, 0,
      (const uint8_t[]){0x81,0xfa,0x70,0x55,0x6f,0x43,0x75,0x11,0xc6,0x81,0x40,0x04,0x00,0x00,0x01,0xba,0x70,0x55,0x6f,0x43},
      20, 0, 0, 0, false, 34, 0x28 },
    { "view_attributes_refresh", 0x573a5c8u, 0x93e4b0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x98,0x01,0x00,0x00,0x48},
      20, 0, 0, 0, false, 35, 0x1e0 },
    { "view_page_event", 0x573b518u, 0x9506d0u, 0,
      (const uint8_t[]){0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x60,0x4c,0x89,0xc7,0x89,0xd3,0x48,0x89,0xce,0x81,0xfa},
      20, 0, 0, 0, false, 36, 0x28 },
    { "view_role_prop", 0x56a0058u, 0x4de2e0u, 0,
      (const uint8_t[]){0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x70,0x4c,0x89,0xc7,0x48,0x89,0xce,0x81,0xfa,0x53,0x41},
      20, 0, 0, 0, false, 37, 0x18 },
    { "view_sidebar", 0x57688c8u, 0xb091e0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x4c,0x89,0xc3,0x89,0xd6,0x48},
      20, 0, 0, 0, false, 38, 0x28 },
    { "view_list_refresh", 0x56bd068u, 0x39be80u, 0,
      (const uint8_t[]){0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x56,0x57,0x48,0x83},
      20, 0, 0, 0, false, 40, 0x1e0 },
    { "view_instructions", 0x55a3c88u, 0x130640u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x60,0x4d,0x89,0xc6,0x89,0xd3},
      20, 0, 0, 0, false, 39, 0x28 },
    { "ep_staff_refresh", 0x572d608u, 0x8798f0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xf8,0x00,0x00,0x00,0x49},
      20, 0, 0, 0, false, 41, 0x1e0 },
    { "ep_preview_refresh", 0x5780568u, 0xbd25c0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x98,0x00,0x00,0x00,0x48},
      20, 0, 0, 0, false, 42, 0x1e0 },
    { "ep_preview_event", 0x5780568u, 0xbd2040u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x38,0x4d,0x89,0xc6,0x89,0xd7,0x48,0x89},
      20, 0, 0, 0, false, 43, 0x28 },
    { "ui_ti_pitch_property", 0x5762c08u, 0xaad7f0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28,0x49,0x89,0xcf,0x81},
      20, 0, 0, 0, false, 44, 0x18 },
    { "ui_ti_pitch_layout", 0x57629f8u, 0xaad900u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xb8,0x05,0x00,0x00,0x44},
      20, 0, 0, 0, false, 45, 0x1c0 },
    { "TACTICS_ROLE_MINI::refresh", 0x5691b48u, 0x4a4760u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x78,0x48,0x89,0xcf,0xe8,0xab,0xea,0xff},
      20, 0, 0, 0, false, 47, 0x1f0 },
    { "TACTICS_ROLE_MINI::set", 0x5691d48u, 0x4a46e0u, 0,
      (const uint8_t[]){0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x48,0x89,0xce,0x81,0xfa,0x54,0x73,0x6f,0x70,0x74,0x18,0x81,0xfa},
      20, 0, 0, 0, false, 48, 0x18 },
    { "POSITION_ROLE_DUTY_STAR_RANGE_BASED_PICTURE::set", 0x5691fc8u, 0x4a4fc0u, 0,
      (const uint8_t[]){0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x4c,0x89,0xc7,0x48,0x89,0xce,0x81,0xfa,0x75,0x6c,0x61},
      20, 0, 0, 0, false, 49, 0x18 },
    { "MATCH_TACTICS_PANEL_BASE::event", 0x56ec9f8u, 0x715fc0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xe0,0x00,0x00,0x00,0x4c,0x89,0xc7},
      20, 0, 0, 0, false, 50, 0x28 },
    { "MATCH_CONTINUE_PANEL::event", 0x56dd538u, 0x6ae950u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x68,0x4d,0x89,0xc7,0x89,0xd3,0x48,0x89,0xce},
      20, 0, 0, 0, false, 51, 0x28 },
    { "PLAYER_OVERVIEW_PANEL::refresh", 0x574f7a8u, 0x9dafb0u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x48,0x89,0xce},
      20, 0, 0, 0, false, 53, 0x1e0 },
    { "POSITION_ROLE_DUTY_POPUP_BUTTON::refresh", 0x5690918u, 0x49f670u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x48},
      20, 0, 0, 0, false, 54, 0x1f0 },
    { "STARS_RANGE_STRIP::planner", 0x5660188u, 0x11e69b0u, 0xd155310u,
      (const uint8_t[]){0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x4c,0x89,0xc7,0x89,0xd3,0x48,0x89,0xce,0x81,0xfa,0x64,0x67,0x72},
      20, 0, 0, 0, false, 55, 0x18 },
    { "SQUAD_PLANNER::property", 0x578b038u, 0xc29d60u, 0x0u,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x50,0x4c,0x89,0xc3,0x48,0x89,0xce,0x48,0x8d,0x79},
      20, 0, 0, 0, false, 56, 0x18 },
    { "SQUAD_PLANNER::event", 0x578add8u, 0xc2b8f0u, 0x0u,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xf8,0x00,0x00,0x00,0x4c},
      20, 0, 0, 0, false, 57, 0x28 },
    { "SQUAD_PLANNER::refresh", 0x578add8u, 0xc398c0u, 0x0u,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x78,0x48,0x89,0xcd,0xe8},
      20, 0, 0, 0, false, 58, 0x1e0 },
    { "CLIENT_LIST_TABLE::refresh", 0x56bc168u, 0x1115a70u, 0x0u,
      (const uint8_t[]){0x48,0x83,0xec,0x38,0xc7,0x44,0x24,0x28,0xff,0xff,0xff,0xff,0xc7,0x44,0x24,0x20,0xff,0xff,0xff,0xff},
      20, 0, 0, 0, false, 59, 0x168 },
    { "CLIENT_LIST_TABLE::changed", 0x56bc168u, 0x1116520u, 0xc3a3c00u,
      (const uint8_t[]){0x56,0x57,0x48,0x83,0xec,0x28,0xf6,0x41,0x7c,0x01,0x75,0x32,0x48,0x89,0xd6,0x48,0x89,0xcf,0x4c,0x89},
      20, 0, 0, 0, false, 60, 0x178 },
    { "TRAINING::assign_group", 0x5aa7390u, 0x2d22310u, 0x0u,
      (const uint8_t[]){0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x38,0x49,0x89,0xd6,0x8b,0x05,0x9e,0xcb,0x66,0x03,0x65,0x48},
      20, 0, 0, 0, false, 61, 0x200 },
    { "TACTICS_OVERVIEW::refresh", 0x5767498u, 0xaf4bd0u, 0x0u,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x48},
      20, 0, 0, 0, false, 62, 0x178 },
    { "TEAM_INSTRUCTIONS::refresh", 0x57688c8u, 0xb09fa0u, 0x0u,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x98,0x01,0x00,0x00,0x66},
      20, 0, 0, 0, false, 63, 0x178 },
    { "CLIENT_TACTIC::can_publish", 0x5604738u, 0x231430u, 0x0u,
      (const uint8_t[]){0x48,0x83,0xec,0x28,0x80,0xb9,0x53,0x03,0x00,0x00,0x00,0x74,0x32,0x80,0xb9,0x2d,0x4b,0x00,0x00,0x00},
      20, 0, 0, 0, false, 64, 0x2b0 },
    { "CLIENT_TACTIC::is_match", 0x5604738u, 0x220a00u, 0x0u,
      (const uint8_t[]){0x31,0xc0,0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x31,0xc0,0xc3,0xcc},
      20, 0, 0, 0, false, 65, 0x58 },
    { "ui_role_geometry", 0x5762118u, 0xa9ed80u, 0,
      (const uint8_t[]){0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x38,0x01,0x00,0x00,0x44},
      20, 0, 0, 0, false, 46, 0x1f8 },
    { "INDIVIDUAL_TRAINING_POPUP", FM24_WIN_UI1_INDIV_TRAIN_VT_RVA,
      FM24_WIN_UI1_INDIV_TRAIN_HANDLER_RVA, 0, kUi1IndivTrainPrologue,
      sizeof kUi1IndivTrainPrologue, 0, 0, 0, false, 17 },
};
#define FM24_UI_HOOK_SLOT_COUNT (sizeof g_ui_hook_slots / sizeof g_ui_hook_slots[0])

static bool fm24_ui1_install(void) {
    if (!g_st.gate_passed || !g_st.img.image) return false;
    uintptr_t image = (uintptr_t)g_st.img.image;
    ui_fullport_init();
    /* Verify the additional static anchors first so ui-probe.log records all
     * three classes even though only pitch + overview panel are installed. */
        ui_probe("UI1 verified anchors: PITCH_WITH_TACTICS vt=0x%x slot5=0x%x handler=0x%x | "
             "TEAM_TACTICS_OVERVIEW_PANEL vt=0x%x slot5=0x%x handler=0x%x | "
             "PITCH_WITH_TACTICS_OOP vt=0x%x slot5=0x%x handler=0x%x (OOP not hooked) | "
             "PITCH_WITH_BOTH_TACTICS vt=0x%x slot5=0x%x handler=0x%x (not hooked) | "
             "TACTICS_ICON_INFO_PANEL vt=0x%x slot5=0x%x handler=0x%x",
             FM24_WIN_UI1_PITCH_VT_RVA, FM24_WIN_UI1_PITCH_VT_RVA + FM24_WIN_UI1_SLOT5_OFF,
             FM24_WIN_UI1_PITCH_HANDLER_RVA,
             FM24_WIN_UI1_PANEL_VT_RVA, FM24_WIN_UI1_PANEL_VT_RVA + FM24_WIN_UI1_SLOT5_OFF,
             FM24_WIN_UI1_PANEL_HANDLER_RVA,
             FM24_WIN_UI1_OOP_VT_RVA, FM24_WIN_UI1_OOP_VT_RVA + FM24_WIN_UI1_SLOT5_OFF,
             FM24_WIN_UI1_OOP_HANDLER_RVA,
             FM24_WIN_UI1_BOTH_VT_RVA, FM24_WIN_UI1_BOTH_VT_RVA + FM24_WIN_UI1_SLOT5_OFF,
             FM24_WIN_UI1_BOTH_HANDLER_RVA,
             FM24_WIN_UI1_CARD_VT_RVA, FM24_WIN_UI1_CARD_VT_RVA + FM24_WIN_UI1_SLOT5_OFF,
             FM24_WIN_UI1_CARD_HANDLER_RVA);
    uintptr_t oop_handler = image + FM24_WIN_UI1_OOP_HANDLER_RVA;
    if (is_readable((const void *)oop_handler, sizeof kUi1OopPrologue) &&
        memcmp((const void *)oop_handler, kUi1OopPrologue, sizeof kUi1OopPrologue) == 0)
        ui_probe("UI1 OOP handler 0xaaeef0 prologue verified (not hooked)");
    else
        ui_probe("UI1 OOP handler 0xaaeef0 prologue mismatch (not hooked)");
    {
        uintptr_t oop_slot = image + FM24_WIN_UI1_OOP_VT_RVA + FM24_WIN_UI1_SLOT5_OFF;
        uintptr_t both_slot = image + FM24_WIN_UI1_BOTH_VT_RVA + FM24_WIN_UI1_SLOT5_OFF;
        uintptr_t oop_val = 0, both_val = 0;
        if (is_readable((const void *)oop_slot, 8))
            memcpy(&oop_val, (const void *)oop_slot, 8);
        if (is_readable((const void *)both_slot, 8))
            memcpy(&both_val, (const void *)both_slot, 8);
        ui_probe("UI1 OOP slot5 anchor: slot=%p value=%p expected=%p -> %s (prologue %s)",
                 (void *)oop_slot, (void *)oop_val, (void *)oop_handler,
                 oop_val == oop_handler ? "OK" : "MISMATCH",
                 (is_readable((const void *)oop_handler, sizeof kUi1OopPrologue) &&
                  memcmp((const void *)oop_handler, kUi1OopPrologue, sizeof kUi1OopPrologue) == 0)
                     ? "OK" : "MISMATCH");
        ui_probe("UI1 BOTH slot5 anchor: slot=%p value=%p expected=%p -> %s",
                 (void *)both_slot, (void *)both_val,
                 (void *)(image + FM24_WIN_UI1_BOTH_HANDLER_RVA),
                 both_val == image + FM24_WIN_UI1_BOTH_HANDLER_RVA ? "OK" : "MISMATCH");
    }
    int installed = 0;
    uint64_t installed_kinds=0;
    for (size_t i = 0; i < FM24_UI_HOOK_SLOT_COUNT; i++) {
        Fm24UiHookSlot *h = &g_ui_hook_slots[i];
        h->slot_addr = image + h->vtable_rva + (h->slot_offset ? h->slot_offset : FM24_WIN_UI1_SLOT5_OFF);
        uintptr_t handler_va = image + h->handler_rva;
        if (!is_readable((const void *)h->slot_addr, 8)) {
            ui_probe("UI1 anchor FAIL [%s]: slot %p not readable",
                     h->name, (void *)h->slot_addr);
            continue;
        }
        uintptr_t slot_val = 0;
        memcpy(&slot_val, (const void *)h->slot_addr, 8);
        if (slot_val != handler_va) {
            ui_probe("UI1 anchor FAIL [%s]: slot %p = %p, expected handler %p",
                     h->name, (void *)h->slot_addr, (void *)slot_val,
                     (void *)handler_va);
            continue;
        }
        uintptr_t pro_va = image + (h->prologue_rva ? h->prologue_rva : h->handler_rva);
        uint8_t *pro_ptr = (uint8_t *)pro_va;
        if (!is_readable(pro_ptr, h->prologue_len) ||
            memcmp(pro_ptr, h->prologue, h->prologue_len) != 0) {
            ui_probe("UI1 anchor FAIL [%s]: handler=%p prologue_rva=0x%x prologue mismatch",
                     h->name, (void *)handler_va,
                     (unsigned)(h->prologue_rva ? h->prologue_rva : h->handler_rva));
            continue;
        }
        ui_probe("UI1 anchor OK [%s]: slot_rva=0x%x slot=%p -> handler_rva=0x%x handler=%p "
                 "prologue_rva=0x%x (%u bytes verified)",
                 h->name, h->vtable_rva + (h->slot_offset ? h->slot_offset : FM24_WIN_UI1_SLOT5_OFF),
                 (void *)h->slot_addr, h->handler_rva, (void *)handler_va,
                 (unsigned)(h->prologue_rva ? h->prologue_rva : h->handler_rva),
                 (unsigned)h->prologue_len);
        switch (h->kind) {
        case 0: h->detour_va = (uintptr_t)(void *)&ui1_pitch_detour; break;
        case 1: h->detour_va = (uintptr_t)(void *)&ui1_panel_detour; break;
        case 2: h->detour_va = (uintptr_t)(void *)&ui1_card_detour; break;
        case 3: h->detour_va = (uintptr_t)(void *)&ui_full_role_panel_detour; break;
        case 4: h->detour_va = (uintptr_t)(void *)&ui_full_role_button_detour; break;
        case 5: h->detour_va = (uintptr_t)(void *)&ui_full_role_popup_detour; break;
        case 6: h->detour_va = (uintptr_t)(void *)&ui_full_pi_panel_detour; break;
        case 7: h->detour_va = (uintptr_t)(void *)&ui_full_ti_panel_detour; break;
        case 8: h->detour_va = (uintptr_t)(void *)&ui_full_overview_detour; break;
        case 9: h->detour_va = (uintptr_t)(void *)&ui_full_stars_detour; break;
        case 10: h->detour_va = (uintptr_t)(void *)&ui_full_duty_star_detour; break;
        case 11: h->detour_va = (uintptr_t)(void *)&ui_full_train_focus_detour; break;
        case 12: h->detour_va = (uintptr_t)(void *)&ui_full_train_week_detour; break;
        case 13: h->detour_va = (uintptr_t)(void *)&ui_full_role_mini_detour; break;
        case 14: h->detour_va = (uintptr_t)(void *)&ui_full_pos_ind_detour; break;
        case 15: h->detour_va = (uintptr_t)(void *)&ui_full_ti_factory_detour; break;
        case 16: h->detour_va = (uintptr_t)(void *)&ui_full_ti_strat_detour; break;
        case 18: h->detour_va = (uintptr_t)(void *)&ui_ti_overview; break;
        case 19: h->detour_va = (uintptr_t)(void *)&ui_ti_modal; break;
        case 20: h->detour_va = (uintptr_t)(void *)&ui_ti_property; break;
        case 21: h->detour_va = (uintptr_t)(void *)&ui_train_ip; break;
        case 22: h->detour_va = (uintptr_t)(void *)&ui_train_oop; break;
        case 23: h->detour_va = (uintptr_t)(void *)&ui_profile_refresh; break;
        case 24: h->detour_va = (uintptr_t)(void *)&ui_train_info; break;
        case 25: h->detour_va = (uintptr_t)(void *)&ui_train_refresh; break;
        case 26: h->detour_va = (uintptr_t)(void *)&ui_train_show; break;
        case 27: h->detour_va = (uintptr_t)(void *)&ui_train_show; break;
        case 28: h->detour_va = (uintptr_t)(void *)&ui_role_build; break;
        case 29: h->detour_va = (uintptr_t)(void *)&ui_role_refresh; break;
        case 30: h->detour_va = (uintptr_t)(void *)&view_positions_event; break;
        case 31: h->detour_va = (uintptr_t)(void *)&view_positions_refresh; break;
        case 32: h->detour_va = (uintptr_t)(void *)&view_pitch_event; break;
        case 33: h->detour_va = (uintptr_t)(void *)&view_pitch_refresh; break;
        case 34: h->detour_va = (uintptr_t)(void *)&view_attributes_event; break;
        case 35: h->detour_va = (uintptr_t)(void *)&view_attributes_refresh; break;
        case 36: h->detour_va = (uintptr_t)(void *)&view_page_event; break;
        case 37: h->detour_va = (uintptr_t)(void *)&view_role_prop; break;
        case 38: h->detour_va = (uintptr_t)(void *)&view_sidebar; break;
        case 39: h->detour_va = (uintptr_t)(void *)&view_instructions; break;
        case 41: h->detour_va = (uintptr_t)(void *)&ep_staff_refresh; break;
        case 42: h->detour_va = (uintptr_t)(void *)&ep_preview_refresh; break;
        case 43: h->detour_va = (uintptr_t)(void *)&ep_preview_event; break;
        case 47: h->detour_va = (uintptr_t)(void *)&ui_mini_refresh; break;
        case 50: h->detour_va = (uintptr_t)(void *)&ui_mm_event; break;
        case 53: h->detour_va = (uintptr_t)(void *)&ui_hover_refresh; break;
        case 56: h->detour_va = (uintptr_t)(void *)&planner_property; break;
        case 57: h->detour_va = (uintptr_t)(void *)&planner_event; break;
        case 58: h->detour_va = (uintptr_t)(void *)&planner_refresh; break;
        case 59: h->detour_va = (uintptr_t)(void *)&planner_list_refresh; break;
        case 60: h->detour_va = (uintptr_t)(void *)&planner_list_changed; break;
        case 61: h->detour_va = (uintptr_t)(void *)&growth_assign; break;
        case 62: h->detour_va = (uintptr_t)(void *)&ui_ti_overview_refresh; break;
        case 63: h->detour_va = (uintptr_t)(void *)&ui_ti_side_refresh; break;
        case 64: h->detour_va = (uintptr_t)(void *)&ui_copy_can_publish; break;
        case 65: h->detour_va = (uintptr_t)(void *)&ui_copy_is_match; break;
        case 55: h->detour_va = (uintptr_t)(void *)&planner_set; break;
        case 54: h->detour_va = (uintptr_t)(void *)&ui_roster_refresh; break;
        case 52: h->detour_va = (uintptr_t)(void *)&ui_train_show; break;
        case 51: h->detour_va = (uintptr_t)(void *)&ui_mm_continue; break;
        case 49: h->detour_va = (uintptr_t)(void *)&ui_dial_property; break;
        case 48: h->detour_va = (uintptr_t)(void *)&ui_mini_property; break;
        case 46: h->detour_va = (uintptr_t)(void *)&ui_role_geometry; break;
        case 45: h->detour_va = (uintptr_t)(void *)&ui_ti_pitch_layout; break;
        case 44: h->detour_va = (uintptr_t)(void *)&ui_ti_pitch_property; break;
        case 40: h->detour_va = (uintptr_t)(void *)&view_list_refresh; break;
        case 17: h->detour_va = (uintptr_t)(void *)&ui_full_indiv_train_detour; break;
        default: h->detour_va = 0; break;
        }
        if (!h->detour_va) continue;
        DWORD old;
        if (!VirtualProtect((void *)h->slot_addr, 8, PAGE_READWRITE, &old)) {
            ui_probe("UI1 hook FAIL [%s]: VirtualProtect(%p) err=%lu",
                     h->name, (void *)h->slot_addr,
                     (unsigned long)GetLastError());
            continue;
        }
        h->orig_slot = slot_val;
        *(uintptr_t *)h->slot_addr = h->detour_va;
        DWORD tmp;
        VirtualProtect((void *)h->slot_addr, 8, old, &tmp);
        FlushInstructionCache(GetCurrentProcess(), (const void *)h->slot_addr, 8);
        h->installed = true;
        if ((unsigned)h->kind<64) installed_kinds|=UINT64_C(1)<<h->kind;
        installed++;
        if (installed == 1) {
            g_st.ui1_slot_addr = h->slot_addr;
            g_st.ui1_orig_slot = h->orig_slot;
        }
        ui_probe("UI1 hook INSTALLED [%s]: slot_rva=0x%x slot=%p -> detour=%p "
                 "(orig handler_rva=0x%x handler=%p)",
                 h->name, h->vtable_rva + (h->slot_offset ? h->slot_offset : FM24_WIN_UI1_SLOT5_OFF),
                 (void *)h->slot_addr, (void *)h->detour_va,
                 h->handler_rva, (void *)handler_va);
    }
    /* Mac inmatch_ready is set by installing the native match hooks.
     * It does not depend on the second pitch having finished layout. */
    const uint64_t match_ti=PE_BIT(15)|PE_BIT(16)|PE_BIT(18)|PE_BIT(19)|
                            PE_BIT(20)|PE_BIT(50)|PE_BIT(51);
    atomic_store(&ui_match_ti_ready,(installed_kinds&match_ti)==match_ti);
    g_st.ui1_hooked = installed > 0;
    ui_probe("UI1 install summary: installed=%d/%u (UI-1 + UI-2/UI-3/P2 full-port hooks)",
             installed, (unsigned)FM24_UI_HOOK_SLOT_COUNT);
    return installed > 0;
}

static void fm24_ui1_uninstall(void) {
    atomic_store(&ui_match_ti_ready,false);
    int restored = 0, failed = 0;
    for (size_t i = 0; i < FM24_UI_HOOK_SLOT_COUNT; i++) {
        Fm24UiHookSlot *h = &g_ui_hook_slots[i];
        if (!h->installed) continue;
        DWORD old;
        if (!VirtualProtect((void *)h->slot_addr, 8, PAGE_READWRITE, &old)) {
            ui_probe("UI1 hook UNINSTALL FAILED [%s]: VirtualProtect err=%lu",
                     h->name, (unsigned long)GetLastError());
            failed++;
            continue;
        }
        *(uintptr_t *)h->slot_addr = h->orig_slot;
        DWORD tmp;
        if (!VirtualProtect((void *)h->slot_addr, 8, old, &tmp)) {
            ui_probe("UI1 hook UNINSTALL FAILED [%s]: restore-protect err=%lu",
                     h->name, (unsigned long)GetLastError());
            failed++;
            continue;
        }
        FlushInstructionCache(GetCurrentProcess(), (const void *)h->slot_addr, 8);
        h->installed = false;
        restored++;
        ui_probe("UI1 hook RESTORED [%s]: slot_rva=0x%x slot=%p orig=%p",
                 h->name, h->vtable_rva + (h->slot_offset ? h->slot_offset : FM24_WIN_UI1_SLOT5_OFF),
                 (void *)h->slot_addr, (void *)h->orig_slot);
    }
    if (restored || failed) {
        g_st.ui1_hooked = failed > 0;
        ui_probe("UI1 hook UNINSTALL: restored=%d failed=%d total_events=%llu",
                 restored, failed, (unsigned long long)g_st.ui1_events);
    }
}

/* ====================================================================== */
/* Phase-7B: Windows SI control adapter for Fm24UiHostVtable.      */
/* Implements the 14 host callbacks and drives board.c (UI-1) so the       */
/* tactics-page off-ball pitch is rendered through the cross-platform      */
/* business logic. Gated by FM24PRO_UI_HOOK (shared with the UI-1 event    */
/* hook). Every memory read is is_readable-guarded and every callback logs */
/* to ui-probe.log so the next live run shows exactly which SI RVAs still  */
/* need confirmation.                                                       */
/*   CONFIRMED : generation transactions (fake.c semantics); property      */
/*               lookup fn 0x1974e70; team XI array team+0x180.            */
/*   PENDING   : WidgetFind (child), set_text/set_pos, person->name offset, */
/*               formation-mask mapping. These safe-degrade (staged handle  */
/*               + log) so board.c still runs end-to-end with zero risk.   */
/* ====================================================================== */
#include "../win-ui-logic/fm24_ui.h"

#define FM24_UI_HANDLES 160
#define FM24_UI_ROOT_TOKEN 1u
#define UIW_ROOT ((void *)(uintptr_t)0x524F4F54u)  /* 'ROOT' sentinel handle */
static Fm24Ui     g_ui;
static bool       g_ui_ready = false;
static uint64_t   g_ui_gen = 1;
static bool       g_ui_active = false;
static void      *g_ui_handles[FM24_UI_HANDLES]; /* token(1-based) -> SI ctrl */
static uint32_t   g_ui_nhandles = 0;
static PePtr      g_ui_team = NULL;              /* cached user team (XI)     */
static uint64_t   g_ui_calls = 0;
static void      *g_ui_widget = NULL;            /* widget cached from a live SI event */

/* ---- Phase-7F: real team/tactics snapshot + real native pitch cards ----
 * Win Epic 24.4.2 static evidence (fm.exe 33e8a2e4):
 *   team+0x138        -> tactics controller g (not +0x140)
 *   g+0x1460          -> PE_SLOT[11], stride 0x48:
 *                        +0x00 role word u64, +0x08 position mask u32
 *   team+0x178+i*8    -> starter actor pointer, count at team+0x3C1
 *   actor+0x20        -> PERSON pointer; UID at person+0xC
 *   PITCH_WITH_TACTICS vtable (image+0x5762118):
 *       +0x1d8(pitch,0) -> cards container (0xaabee0 -> 0x9b832a0)
 *       +0x1c8/+0x1d0/+0x1f0 shared tactic clear/get/set
 *   pitch+0x610        -> bound TACTIC pointer (read via vtable +0x1d0)
 *   0x9b3bdb0(pitch,&tactic,0) binds a tactic and calls 0xaa2240/0xaa70b0
 *       which rebuild the card widgets from that tactic.
 *   0x23d3580(index)   -> person object (global registry at image+0x642ed38)
 *   0x197d3a0          -> int32 Value ctor; 0x7374506c = 'stPl' card property
 * WidgetFind (slot 24) works from a common ancestor that contains BOTH
 * pitches; the earlier locate stopped at the first ancestor containing pitc
 * and never reached the sibling right pitch fmP2. */
#define FM24_WIN_PITCH_TACTICS_VT_RVA 0x5762118u
#define FM24_WIN_PITCH_BOTH_VT_RVA    0x5761748u
#define FM24_WIN_PITCH_OOP_VT_RVA     0x57629f8u
#define FM24_WIN_PITCH_CARDS_FN_RVA   0xaabee0u
#define FM24_WIN_PITCH_BIND_TACTIC_RVA 0x9b3bdb0u
#define FM24_WIN_FIND_PERSON_RVA      0x23d3580u
#define FM24_WIN_VALUE_CTOR_INT_RVA   0x197d3a0u

/* ---- Phase-7G: Windows 1:1 equivalent of Mac fm24_phase_drag.c detached
 * right tactic (TacticCopyConstruct -> right_tactic, bound to fmP2) ----
 * CLIENT_TACTIC      primary vtable RVA 0x5604738, secondary 0x5604a38,
 *                    copy constructor 0x222480(dst, src)
 * MATCH_CLIENT_TACTIC primary vtable RVA 0x5605738, secondary 0x5605a38,
 *                    copy constructor 0x249710(dst, src)
 * Allocator 0x54e8a4c (same one game callers use before 0x249710);
 * secondary refcount +0x80, refinc [copy+0x38]+8 (0x220dc0),
 * refdec [copy+0x38]+0x10 (0x220dd0). The left pitch keeps its own tactic;
 * the right pitch renders the detached copy and is no longer touched by
 * left-side swaps. */
#define FM24_WIN_TACTIC_CLIENT_VT_RVA     0x5604738u
#define FM24_WIN_TACTIC_MATCH_VT_RVA      0x5605738u
#define FM24_WIN_TACTIC_CLIENT_SEC_VT_RVA 0x5604a38u
#define FM24_WIN_TACTIC_MATCH_SEC_VT_RVA  0x5605a38u
#define FM24_WIN_TACTIC_COPY_CLIENT_RVA   0x222480u
#define FM24_WIN_TACTIC_COPY_MATCH_RVA    0x249710u
#define FM24_WIN_TACTIC_ALLOC_RVA         0x54e8a4cu
#define FM24_WIN_TACTIC_REF_INC_RVA       0x220dc0u
#define FM24_WIN_TACTIC_REF_DEC_RVA       0x220dd0u
#define FM24_WIN_TACTIC_COPY_SIZE         0x6d08u
#define FM24_WIN_CARD_VT_RVA              0x57664a8u  /* live 7539 24 cards */
static _Atomic(void *) g_ui_oop_tactic = NULL;      /* detached right-tactic copy */
static void      *g_ui_oop_source = NULL;      /* left tactic it was copied from */
static uint32_t   g_ui_oop_kind = 0;           /* 1=CLIENT 2=MATCH_CLIENT */
static bool       g_ui_oop_ref_held = false;   /* our own secondary reference */
static int32_t    g_ui_oop_prev_left[26];
static bool       g_ui_oop_prev_valid = false;
static int32_t    g_ui_oop_starters[26];
static struct {
    uint32_t left[11],departed[11];
    int vacancy[11];
    bool ready,restored;
} career_xi;
static void ui_clear_page_depth(void);
static void      *g_ui_oop_last_verify_copy = NULL;
static uint64_t   g_ui_oop_last_verify_ms = 0;
/* Independent OOP slot table (initial snapshot from the detached copy; right
 * edits in the drag phase will write here; phase==OOP solver reads it next). */
typedef struct {
    int32_t  person_index;
    uint32_t uid;
    uint32_t mask;
    uint64_t role_word;
    int32_t  card_slot;     /* card+0x1d2 index into tactic+0x1398[26] */
    uint64_t role_id;       /* Fm27Role.role_id (catalog bit) */
    uint64_t role_mask;     /* Fm27Role.role_mask */
    uint64_t instructions;  /* user instruction bits (PI) */
    uint32_t marking_target;
    char     role_key[40];  /* Fm27Role.key */
    uint32_t role_code;     /* PeRole.role_id (small duty table id) */
    uint32_t duty_code;     /* PeRole.duty_id */
    uint8_t  role_explicit; /* 1 = user selected or restored from FM24OOP2 v2 */
} UiOopSlot;
static UiOopSlot  g_ui_oop_slots[11];
static bool       g_ui_oop_slots_ready = false;
static UiOopSlot  g_ui_ip_slots[11];
static bool       g_ui_ip_slots_ready = false;
static bool       g_ui_fullport_ready = false;
static bool       g_ui_oop_persist_loaded = false;
static bool       g_ui_oop_persist_busy = false;
static bool       g_ui_oop_persist_dirty = false;
static uint32_t   g_ui_career_id = 1, g_ui_team_id = 1, g_ui_tactic_slot = 0;
static char       g_ui_oop_base[320];
static uint64_t   g_ui_full_events = 0;
static uint64_t   g_ui_full_last_calib_log = 0;

typedef struct {
    void    *actor;
    void    *person;
    uint32_t uid;
    uint32_t mask;
    uint64_t role_word;
    int32_t  person_index;  /* native person index for stPl; -1 unknown */
} UiRealSlot;

#define UI_REAL_XI 11
static UiRealSlot g_ui_real[UI_REAL_XI];
static int        g_ui_real_n = 0;       /* resolved real starters */
static void      *g_ui_real_team = NULL; /* team the snapshot came from */
static uint64_t   g_ui_real_sig = 0;     /* change detector */
static uint32_t   g_ui_real_cell[24];    /* 0 = active empty, 1..11 = slot */
static bool       g_ui_real_ready = false;
static void      *g_ui_left_pitch = NULL;   /* pitc (in-possession native) */
static void      *g_ui_right_pitch = NULL;  /* fmP2 / fmPO (OOP target)     */
static void      *g_ui_right_cards = NULL;  /* PitchCards container         */
static uint32_t   g_ui_right_card_count = 0;
static void      *g_ui_right_card_arr[32];
static bool       g_ui_card_stpl_ok[32];
static bool       g_ui_right_native_bound = false;
static void      *g_ui_right_native_bound_pitch = NULL;
static void      *g_ui_last_probed_right = NULL;
static void      *g_ui_last_probed_left = NULL;
static void      *g_ui_last_cards_seen = NULL;
static uint32_t   g_ui_last_card_count = 0;
static bool       g_ui_legacy_cards = false; /* true when native bind failed */
static uint32_t   g_ui_card_writes = 0;

/* Called by the pitch/overview-panel event detours. */
static void *ui_pitch_tactic_raw(void *pitch);
static bool fm24_ui_right_bound_state(void) {
    if (!g_ui_right_native_bound || !g_ui_right_native_bound_pitch) return false;
    if (g_ui_right_pitch != g_ui_right_native_bound_pitch) return false;
    if(!si_is_widget(g_ui_right_native_bound_pitch)) return false;
    if(!g_ui_oop_tactic) return true; /* explicit legacy binding */
    return g_ui_oop_source && ui_pitch_tactic_raw(g_ui_right_pitch)==g_ui_oop_tactic &&
           ui_pitch_tactic_raw(g_ui_left_pitch)==g_ui_oop_source;
}
static bool ui_widget_is_ancestor(void *ancestor, void *widget) {
    if (!ancestor || !widget) return false;
    void *w = widget;
    for (int depth = 0; w && depth < 64; depth++) {
        if (w == ancestor) return true;
        w = si_parent(w);
    }
    return false;
}
/* Clear every pointer cached from the live tactics page on widget 'kill'.
 * Ignore unrelated pitch/panel kills from other pages; a kill on any widget
 * that is an ancestor of our cached pitches (e.g. overview panel / lt00)
 * does tear down the live page. Returns true when our cached page died. */
static bool fm24_ui_on_kill(void *self) {
    bool relevant = (!self) || (self == g_ui_widget) || (self == g_ui_container) ||
                    (self == g_ui_left_pitch) || (self == g_ui_right_pitch) ||
                    (self == g_ui_right_native_bound_pitch) ||
                    ui_widget_is_ancestor(self, g_ui_left_pitch) ||
                    ui_widget_is_ancestor(self, g_ui_right_pitch);
    if (!relevant) return false;
    g_ui_widget = NULL;
    /* A page owns the widgets. The active career owns the detached XI.
     * Drop every borrowed page pointer even if our native reference lives. */
    bool keep=self && !g_stopping && !g_ui_preview && g_ui_oop_kind==1 &&
              g_ui_oop_ref_held && g_ui_oop_tactic;
    if(keep) {
        ui_probe("FPORT OOP2 parked copy=%p ready=%d",g_ui_oop_tactic,career_xi.ready);
        g_ui_oop_source=NULL;
    } else ui_oop_release_copy();
    ui_clear_page_depth();
    g_ui_container = NULL;
    g_ui_left_pitch = NULL;
    g_ui_right_pitch = NULL;
    g_ui_right_cards = NULL;
    g_ui_right_card_count = 0;
    memset(g_ui_right_card_arr, 0, sizeof g_ui_right_card_arr);
    memset(g_ui_card_stpl_ok, 0, sizeof g_ui_card_stpl_ok);
    g_ui_right_native_bound = false;
    g_ui_right_native_bound_pitch = NULL;
    g_ui_last_probed_left = NULL;
    g_ui_last_probed_right = NULL;
    g_ui_last_cards_seen = NULL;
    g_ui_last_card_count = 0;
    g_ui_legacy_cards = false;
    g_ui_oop_prev_valid = false;
    if(!keep) {
        memset(g_ui_oop_starters,0xff,sizeof g_ui_oop_starters);
        g_ui_oop_slots_ready=false;
        memset(g_ui_oop_slots,0,sizeof g_ui_oop_slots);
        g_ui_oop_persist_loaded=g_ui_oop_persist_dirty=false;
    }
    g_ui_oop_last_verify_copy = NULL;
    g_ui_oop_last_verify_ms = 0;
    g_ui_ip_slots_ready = false;
    memset(g_ui_ip_slots, 0, sizeof g_ui_ip_slots);
    g_ui_active_oop_mask=g_ui_active_ip_mask=0;
    g_ui_nhandles = 1;
    g_ui_handles[0] = UIW_ROOT;
    return true;
}

/* The 24 UI field cells (row-major, from board.c). All masks are distinct;
 * active formation cells are chosen from the real PE_SLOT masks. */
static const uint32_t uiw_field24[24] = {
    /* active OOP XI (cells 1..11): GK, back four, double pivot, mid three */
    0x1u, 0x8u, 0x10u, 0x100010u, 0x200010u,
    0x80u, 0x100080u,
    0x400u, 0x200400u, 0x2000u, 0x4000u,
    /* empty formation seats (cells 12..24) */
    0x104000u, 0x204000u, 0x1000u, 0x102000u, 0x202000u, 0x800u,
    0x200u, 0x100400u, 0x100u, 0x40u, 0x200080u, 0x20u, 0x4u
};
static const uint32_t uiw_active_default[11] = {
    0x1u, 0x8u, 0x10u, 0x100010u, 0x200010u,
    0x80u, 0x100080u, 0x400u, 0x200400u, 0x2000u, 0x4000u
};
static uint32_t   g_ui_cell_mask[24];
static uint8_t    g_ui_cell_active[24];
static uint8_t    g_ui_cell_person_slot[24]; /* index 1..11 or 0 */
static bool       g_ui_cell_data_ok = false;

/* ---- real SI vtable access (Phase-7C) ---- */
/* Verified MSVC vtable slots (vptr[-8] is RTTI COL, vptr[0] is slot 0):
 *   slot 5  (vptr+0x28)  = event handler (pitch 0xaa60f0 / OOP 0xaaeef0 /
 *                          overview panel 0xb0cbc0; CAPTAIN_BUTTON 0x3b08e0)
 *   slot 15 (vptr+0x78)  = shared widget marker 0x11fb380
 *   slot 24 (vptr+0xc0)  = WidgetFind5 (container 0x1098940, leaf stub 0x6b290)
 *   slot 35 (vptr+0x118) = recursive WidgetFind (0x10989a0)
 *   slot 63 (vptr+0x1f8) = WidgetRefresh
 *   slot 64 (vptr+0x200) = PitchCards
 * Secondary property interface: pv = *(void**)(w + 0x38); [pv+0x18](w+0x38, key, &Value).
 * Parent pointer: fixed *(void**)(w + 0x50). Widget ID: *(uint32_t*)(w + 0x5c). */
#define SI_SLOT_EVENT      5
#define SI_SLOT_MARK       15
#define SI_SLOT_FIND5      24
#define SI_SLOT_FIND_REC   35
#define SI_SLOT_REFRESH    63
#define SI_SLOT_PITCHCARDS 64

typedef void *(*SiFindFn)(void *, uint64_t, void *, void *, bool);
typedef bool  (*SiPropFn)(void *, uint32_t, const void *);
typedef void  (*SiValueCtorBool)(void *, uint32_t);
typedef void  (*SiValueCtorStr)(void *, const char *);
typedef void  (*SiValueDtor)(void *);
static uint32_t si_widget_id(void *w);
static bool si_is_widget(void *p);

static void *si_vptr(void *w) {
    if (!w || w == UIW_ROOT) return NULL;
    if (!is_readable(w, 8)) return NULL;
    void *v; memcpy(&v, w, 8);
    return ((uintptr_t)v >= 0x10000) ? v : NULL;
}
static void *si_slotfn(void *w, int idx) {
    void *v = si_vptr(w);
    if (!v || !is_readable(v, (size_t)(idx + 1) * 8)) return NULL;
    void *fn; memcpy(&fn, (char *)v + (size_t)idx * 8, 8);
    if (!is_readable(fn, 4)) return NULL;
    return fn;
}
static void *si_find(void *w, uint32_t fourcc) {
    if (!si_is_widget(w)) return NULL;
    SiFindFn fn = (SiFindFn)si_slotfn(w, SI_SLOT_FIND5);
    if (!fn) return NULL;
    if ((uintptr_t)fn == (uintptr_t)g_st.img.image + 0x6b290u) return NULL; /* leaf stub */
    uintptr_t matcher[2] = { 0, 0 };
    void *found = fn(w, (uint64_t)fourcc << 32, NULL, matcher, true);
    if (!found || !is_readable(found, 0x60)) return NULL;
    if (!si_is_widget(found)) return NULL;
    if (si_widget_id(found) != fourcc) return NULL;
    return found;
}
static bool si_setprop(void *w, uint32_t fourcc, const void *value) {
    if (!si_is_widget(w)) return false;
    if (!is_readable((char *)w + 0x38, 8)) return false;
    uintptr_t pv; memcpy(&pv, (char *)w + 0x38, 8);
    if (!pv || !is_readable((void *)pv, 0x20)) return false;
    void *fn; memcpy(&fn, (void *)(pv + 0x18), 8);
    if (!fn || !is_readable(fn, 4)) return false;
    return ((SiPropFn)fn)((char *)w + 0x38, fourcc, value);
}
static bool si_is_real(void *h) { return si_is_widget(h); }

static int   g_ui_parent_off = 0x50; /* fixed parent offset +0x50 */
static void *g_ui_container;         /* tactics-page container root */

static uint32_t si_widget_id(void *w) {
    if (!w || w == UIW_ROOT || !is_readable((const char *)w + 0x5c, 4)) return 0;
    uint32_t id; memcpy(&id, (const char *)w + 0x5c, 4);
    return id;
}
static bool si_is_widget(void *p) {
    if (!p || p == UIW_ROOT || !g_st.img.image) return false;
    if (!is_readable(p, 0x110)) return false;
    uintptr_t v; memcpy(&v, p, 8);
    uintptr_t img = (uintptr_t)g_st.img.image;
    if (v < img || v + 0x80 > img + g_st.img.image_size) return false;
    uintptr_t mark; memcpy(&mark, (void *)(v + 0x78), 8);
    return mark == img + 0x11fb380u;
}
static void *si_parent(void *w) {
    if (!w || w == UIW_ROOT || !is_readable((const char *)w + 0x50, 8)) return NULL;
    void *p; memcpy(&p, (const char *)w + 0x50, 8);
    return si_is_widget(p) ? p : NULL;
}
static bool fm24_env_true(const char *name) {
    const char *e = getenv(name);
    if (!e || !*e) return false;
    return !_stricmp(e, "1") || !_stricmp(e, "true") || !_stricmp(e, "on");
}
static bool fm24_env_false(const char *name, bool fallback) {
    const char *e = getenv(name);
    if (!e || !*e) return fallback;
    return _stricmp(e, "0") && _stricmp(e, "false") && _stricmp(e, "off");
}
/* Native rendering is enabled by default whenever the UI hook is on; the
 * old FM24PRO_UI_WRITE=0 kill switch and the new FM24PRO_UI_RENDER=0 both
 * disable all writes for a pure observe run. */
static bool fm24_ui_render_enabled(void) {
    if (!fm24_env_false("FM24PRO_UI_WRITE", true)) return false;
    return fm24_env_false("FM24PRO_UI_RENDER", true);
}
static bool fm24_ui_native_bind_enabled(void) {
    return fm24_ui_render_enabled() &&
           fm24_env_false("FM24PRO_UI_NATIVE_BIND", true);
}
static void fm24_ui_capture_team(void *team) {
    if (!team || !is_readable(team, 0x30)) return;
    void *cur = (void *)g_ui_team;
    if (!cur || !is_readable(cur, 0x30)) {
        InterlockedCompareExchangePointer((PVOID volatile *)&g_ui_team, team, NULL);
    }
}
static uint32_t ui_vtable_rva(void *w) {
    void *v = si_vptr(w);
    if (!v || !g_st.img.image) return 0;
    uintptr_t img = (uintptr_t)g_st.img.image;
    uintptr_t vt = (uintptr_t)v;
    if (vt < img || vt >= img + g_st.img.image_size) return 0;
    return (uint32_t)(vt - img);
}
static bool ui_pitch_known(void *w) {
    if (!si_is_widget(w)) return false;
    uint32_t rva = ui_vtable_rva(w);
    return rva == FM24_WIN_PITCH_TACTICS_VT_RVA ||
           rva == FM24_WIN_PITCH_BOTH_VT_RVA ||
           rva == FM24_WIN_PITCH_OOP_VT_RVA;
}
/* Find the right OOP pitch: fmP2, fmPO, or lower-case fmpO
 * container (if fmpO is a container, resolve the fmP2 pitch inside it). */
static void *ui_find_right_pitch_in(void *root) {
    if (!root) return NULL;
    static const uint32_t keys[3] = {
        FCC('f','m','P','2'), FCC('f','m','P','O'), FCC('f','m','p','O')
    };
    for (int k = 0; k < 3; k++) {
        void *hit = si_find(root, keys[k]);
        if (!hit) continue;
        if (ui_pitch_known(hit)) return hit;
        void *inner = si_find(hit, FCC('f','m','P','2'));
        if (inner && ui_pitch_known(inner)) return inner;
    }
    return NULL;
}
static uint32_t si_child_count(void *w) {
    if (!si_is_widget(w) || !is_readable((char *)w + 0x100, 16)) return 0;
    uintptr_t begin, end;
    memcpy(&begin, (char *)w + 0x100, 8);
    memcpy(&end, (char *)w + 0x108, 8);
    if (!begin || !end || end <= begin || ((end - begin) & 7)) return 0;
    uint64_t n = (uint64_t)(end - begin) / 8;
    return n > 512 ? 512u : (uint32_t)n;
}
static void *si_child_at(void *w, uint32_t i) {
    if (!si_is_widget(w) || !is_readable((char *)w + 0x100, 16)) return NULL;
    uintptr_t begin, end;
    memcpy(&begin, (char *)w + 0x100, 8);
    memcpy(&end, (char *)w + 0x108, 8);
    if (!begin || !end || end <= begin || ((end - begin) & 7)) return NULL;
    uint64_t n = (uint64_t)(end - begin) / 8;
    if ((uint64_t)i >= n) return NULL;
    const void *slot = (const void *)(begin + (uintptr_t)i * 8);
    if (!is_readable(slot, 8)) return NULL;
    void *p = NULL;
    memcpy(&p, slot, 8);
    return (p && is_readable(p, 0x60) && si_is_widget(p)) ? p : NULL;
}
/* Pitch method +0x1d8(pitch,0) -> linked cards widget (0xaabee0 ->
 * 0x9b832a0). Only called after the exact known pitch vtable is verified. */
static void *ui_pitch_cards(void *pitch) {
    if (!ui_pitch_known(pitch)) return NULL;
    void *v = si_vptr(pitch);
    if (!v || !is_readable((char *)v + 0x1d8, 8)) return NULL;
    void *fn = NULL;
    memcpy(&fn, (char *)v + 0x1d8, 8);
    uintptr_t img = (uintptr_t)g_st.img.image;
    /* T: 0xaabee0 (0x9b832a0, link at +0x798); BOTH: 0xa9eca0 (link +0x870,
     * index 0); OOP: 0xaae460 (link +0x950). All are safe pure link reads. */
    if (!fn ||
        ((uintptr_t)fn != img + FM24_WIN_PITCH_CARDS_FN_RVA &&
         (uintptr_t)fn != img + 0xa9eca0u &&
         (uintptr_t)fn != img + 0xaae460u)) {
        ui_probe("UIH pitch_cards: unexpected slot+0x1d8 fn=%p (pitch=%p vt_rva=0x%x)",
                 fn, pitch, ui_vtable_rva(pitch));
        return NULL;
    }
    typedef void *(*CardsFn)(void *, size_t);
    void *cards = ((CardsFn)fn)(pitch, 0);
    if (!si_is_widget(cards)) return NULL;
    return cards;
}
static void *ui_pitch_tactic_raw(void *pitch) {
    if (!ui_pitch_known(pitch)) return NULL;
    if (!is_readable((char *)pitch + 0x610, 8)) return NULL;
    void *t = NULL;
    memcpy(&t, (char *)pitch + 0x610, 8);
    if (!t || !is_readable(t, 0x20)) return NULL;
    uintptr_t vt = 0;
    memcpy(&vt, t, 8);
    uintptr_t img = (uintptr_t)g_st.img.image;
    if (vt < img || vt >= img + g_st.img.image_size) return NULL;
    return t;
}
static bool ui_mask_index(uint32_t mask, int *out) {
    for (int i = 0; i < 24; i++)
        if (uiw_field24[i] == mask) { if (out) *out = i; return true; }
    return false;
}
static void ui_build_empty_cells(void) {
    for (int c = 0; c < 24; c++) {
        g_ui_cell_mask[c] = uiw_field24[c];
        g_ui_cell_active[c] = 0;
        g_ui_cell_person_slot[c] = 0;
    }
    int active = 0;
    for (int k = 0; k < 11; k++) {
        int ci = -1;
        if (ui_mask_index(uiw_active_default[k], &ci) && ci >= 0) {
            g_ui_cell_active[ci] = 1;
            active++;
        }
    }
    if (active != 11) { /* fallback: first 11 field cells */
        for (int c = 0; c < 11; c++) g_ui_cell_active[c] = 1;
    }
    g_ui_cell_data_ok = true;
}
static bool ui_rva_prologue_ok(uint32_t,const uint8_t *,size_t);
static bool ui_person_idx_ok(int32_t);
static void *ui_person_from_index(int32_t idx) {
    static const uint8_t fp_p[4]={0x31,0xc0,0x85,0xc9};
    if(!g_st.img.image || !ui_person_idx_ok(idx) ||
       !ui_rva_prologue_ok(FM24_WIN_FIND_PERSON_RVA,fp_p,sizeof fp_p)) return NULL;
    typedef void *(*FindPersonFn)(int32_t);
    return ((FindPersonFn)((uintptr_t)g_st.img.image+FM24_WIN_FIND_PERSON_RVA))(idx);
}
static void ui_real_refresh(void) {
    void *team = (void *)g_ui_team;
    PePtr g = NULL;
    int roster_count = 0;
    UiRealSlot next[UI_REAL_XI];
    memset(next, 0, sizeof next);
    int nn = 0;
    uint64_t sig = 0;
    if (team && is_readable(team, 0x30)) {
        if (is_readable((char *)team + FM24_TEAM_TACTICS_OFF, 8))
            g = rd_ptr((char *)team + FM24_TEAM_TACTICS_OFF);
        roster_count = (int)(int8_t)rd_byte((char *)team + FM24_TEAM_COUNT_OFF);
        if (pe_address(g) && roster_count >= UI_REAL_XI) {
            if (roster_count > 32) roster_count = 32;
            sig = (uint64_t)(uintptr_t)team * UINT64_C(1099511628211) ^
                  (uint64_t)(uintptr_t)g;
            for (int i = 0; i < UI_REAL_XI && i < roster_count; i++) {
                PePtr actor = rd_ptr((char *)team + FM24_TEAM_XI_OFF + (size_t)i * 8);
                if (!pe_address(actor) || !is_readable(actor, 0x30)) continue;
                uint32_t uid = read_player_uid(actor);
                int32_t idx = (int32_t)rd_u32(actor+FM24_ACTOR_PERSON_INDEX_OFF);
                void *person = uid && uid!=UINT32_MAX ? ui_person_from_index(idx) : NULL;
                if (!person || rd_u32((char *)person+FM24_PERSON_UID_OFF)!=uid) person = NULL;
                PePtr sl = g + FM24_TACTIC_SLOT_OFF +
                           (size_t)FM24_TACTIC_SLOT_STRIDE * (size_t)i;
                if (!is_readable(sl, 16)) continue;
                uint64_t role = pe_u64(sl, 0);
                uint32_t mask = pe_word(sl, 8);
                UiRealSlot *d = &next[nn++];
                d->actor = actor;
                d->person = person;
                d->uid = uid;
                d->mask = mask;
                d->role_word = role;
                d->person_index = person ? idx : -1;
                sig = (sig ^ (uint64_t)uid) * UINT64_C(1099511628211) ^
                      ((uint64_t)mask << 32) ^ role;
            }
        }
    }
    bool changed = (sig != g_ui_real_sig) || (team != g_ui_real_team) ||
                   (nn != g_ui_real_n) || !g_ui_cell_data_ok;
    if (changed) {
        g_ui_real_team = team;
        g_ui_real_sig = sig;
        g_ui_real_n = nn;
        memcpy(g_ui_real, next, sizeof next);
    }
    /* Build the 24-cell board snapshot from real PE_SLOT masks. */
    memset(g_ui_cell_active, 0, sizeof g_ui_cell_active);
    memset(g_ui_cell_person_slot, 0, sizeof g_ui_cell_person_slot);
    for (int c = 0; c < 24; c++) g_ui_cell_mask[c] = uiw_field24[c];
    bool used[24];
    memset(used, 0, sizeof used);
    int active = 0;
    bool keeper = false;
    int32_t seen_idx[UI_REAL_XI];
    int seen_n = 0;
    for (int i = 0; i < g_ui_real_n; i++) {
        UiRealSlot *s = &g_ui_real[i];
        if (!s->uid || !s->person) continue;
        /* board.c person_ok() requires 0 < person < 0x7fffff, i.e. the
         * native person index (same id the card stPl property wants). */
        if (s->person_index < 0 || s->person_index >= 0x7fffff) continue;
        int dup = 0;
        for (int k = 0; k < seen_n; k++) if (seen_idx[k] == s->person_index) dup = 1;
        if (dup) continue;
        int ci = -1;
        if (!ui_mask_index(s->mask, &ci) || ci < 0 || used[ci]) continue;
        used[ci] = true;
        g_ui_cell_active[ci] = 1;
        g_ui_cell_person_slot[ci] = (uint8_t)(i + 1);
        active++;
        seen_idx[seen_n++] = s->person_index;
        if (s->mask == 1u) keeper = true;
    }
    for (int k = 0; k < 11 && active < 11; k++) {
        int ci = -1;
        if (!ui_mask_index(uiw_active_default[k], &ci) || ci < 0 || used[ci]) continue;
        used[ci] = true;
        g_ui_cell_active[ci] = 1;
        g_ui_cell_person_slot[ci] = 0;
        active++;
        if (uiw_active_default[k] == 1u) keeper = true;
    }
    if (active == 11 && !keeper) {
        int kci = 0; /* field24[0] is mask 1 */
        int victim = -1;
        for (int c = 0; c < 24; c++)
            if (g_ui_cell_active[c] && g_ui_cell_person_slot[c] == 0) { victim = c; break; }
        if (victim < 0)
            for (int c = 0; c < 24; c++)
                if (g_ui_cell_active[c]) { victim = c; break; }
        if (victim >= 0 && victim != kci && !g_ui_cell_active[kci]) {
            g_ui_cell_active[victim] = 0;
            g_ui_cell_person_slot[victim] = 0;
            g_ui_cell_active[kci] = 1;
            g_ui_cell_person_slot[kci] = 0;
        }
    }
    if (active == 0) ui_build_empty_cells();
    g_ui_cell_data_ok = true;
    if (changed) {
        ui_probe("UIH realteam team=%p g=%p roster_count=%d real_n=%d active=%d keeper=%d "
                 "uid0=%u mask0=0x%x",
                 team, g, roster_count, g_ui_real_n, active, keeper ? 1 : 0,
                 g_ui_real_n ? (unsigned)g_ui_real[0].uid : 0u,
                 g_ui_real_n ? (unsigned)g_ui_real[0].mask : 0u);
        for (int i = 0; i < g_ui_real_n; i++)
            ui_probe("UIH realslot i=%d actor=%p person=%p uid=%u mask=0x%x role=%llx",
                     i, g_ui_real[i].actor, g_ui_real[i].person,
                     (unsigned)g_ui_real[i].uid, (unsigned)g_ui_real[i].mask,
                     (unsigned long long)g_ui_real[i].role_word);
    }
}
static void ui_probe_pitch(const char *label, void *pitch) {
    if (!pitch) { ui_probe("UIH probe %s pitch=NULL", label); return; }
    uint32_t vt = ui_vtable_rva(pitch);
    void *tactic = ui_pitch_tactic_raw(pitch);
    void *cards = ui_pitch_cards(pitch);
    uint32_t n = cards ? si_child_count(cards) : 0;
    ui_probe("UIH probe %s pitch=%p id=0x%x vt_rva=0x%x known=%d tactic=%p "
             "cards=%p cards_id=0x%x cards_vt=0x%x count=%u",
             label, pitch, si_widget_id(pitch), vt, ui_pitch_known(pitch) ? 1 : 0,
             tactic, cards, cards ? si_widget_id(cards) : 0u,
             cards ? ui_vtable_rva(cards) : 0u, n);
    for (uint32_t i = 0; i < n && i < 4; i++) {
        void *c = si_child_at(cards, i);
        void *owner = c ? rd_ptr((char *)c + 0x1b0) : NULL;
        uint8_t slot = c ? rd_byte((char *)c + 0x1d2) : 0;
        ui_probe("UIH probe %s card[%u]=%p id=0x%x vt_rva=0x%x children=%u "
                 "owner=%p slot=%u",
                 label, i, c, c ? si_widget_id(c) : 0u,
                 c ? ui_vtable_rva(c) : 0u, c ? si_child_count(c) : 0u,
                 owner, (unsigned)slot);
    }
    if (cards && n > 0) {
        void *c = si_child_at(cards, 0);
        uint32_t cn = c ? si_child_count(c) : 0;
        for (uint32_t i = 0; i < cn && i < 6; i++) {
            void *ch = si_child_at(c, i);
            ui_probe("UIH probe %s card0.child[%u]=%p id=0x%x vt_rva=0x%x",
                     label, i, ch, ch ? si_widget_id(ch) : 0u,
                     ch ? ui_vtable_rva(ch) : 0u);
        }
    }
}
static bool ui_rva_prologue_ok(uint32_t rva, const uint8_t *bytes, size_t n) {
    if (!g_st.img.image || !bytes || !n) return false;
    const void *p = (const void *)((uintptr_t)g_st.img.image + rva);
    return is_readable(p, n) && memcmp(p, bytes, n) == 0;
}
static uint32_t ui_tactic_vt_rva(void *tactic) {
    if (!tactic || !is_readable(tactic, 8)) return 0;
    uintptr_t vt = 0; memcpy(&vt, tactic, 8);
    uintptr_t img = (uintptr_t)g_st.img.image;
    if (!img || vt < img || vt >= img + g_st.img.image_size) return 0;
    return (uint32_t)(vt - img);
}
#define UI_OOP_ENTRIES 26
static bool ui_person_idx_ok(int32_t p) { return p >= 0 && p < 0x7fffff; }
static bool ui_read_formation_entries(void *tactic, int32_t out[UI_OOP_ENTRIES]) {
    if (!tactic || !out ||
        !is_readable((char *)tactic + 0x1398, UI_OOP_ENTRIES * 4)) return false;
    for (int i = 0; i < UI_OOP_ENTRIES; i++) {
        int32_t v = -1;
        memcpy(&v, (char *)tactic + 0x1398 + (size_t)i * 4, 4);
        out[i] = v;
    }
    return true;
}
static void ui_fmt_formation(char *buf, size_t n, const int32_t *v) {
    if (!buf || !n) return;
    buf[0] = 0;
    size_t used = 0;
    for (int i = 0; i < UI_OOP_ENTRIES && used + 16 < n; i++) {
        if (!ui_person_idx_ok(v[i])) continue;
        int w = _snprintf(buf + used, n - used, "%s%d:%d", used ? "," : "", i, (int)v[i]);
        if (w < 0) break;
        used += (size_t)w;
    }
    if (!used) _snprintf(buf, n, "(empty)");
}
static int ui_formation_valid(const int32_t *v, int32_t *out) {
    int n = 0;
    for (int i = 0; i < UI_OOP_ENTRIES; i++)
        if (ui_person_idx_ok(v[i])) {
            if (out) out[n] = v[i];
            n++;
        }
    return n;
}
static void *ui_oop_create_copy(void *source) {
    if (!source || !is_readable(source, 0x20)) return NULL;
    uintptr_t img = (uintptr_t)g_st.img.image;
    uintptr_t svt = 0; memcpy(&svt, source, 8);
    uint32_t copy_rva = 0, sec_rva = 0;
    const char *kind = "?";
    if (svt == img + FM24_WIN_TACTIC_CLIENT_VT_RVA) {
        copy_rva = FM24_WIN_TACTIC_COPY_CLIENT_RVA;
        sec_rva  = FM24_WIN_TACTIC_CLIENT_SEC_VT_RVA;
        kind = "CLIENT_TACTIC";
    } else if (svt == img + FM24_WIN_TACTIC_MATCH_VT_RVA) {
        copy_rva = FM24_WIN_TACTIC_COPY_MATCH_RVA;
        sec_rva  = FM24_WIN_TACTIC_MATCH_SEC_VT_RVA;
        kind = "MATCH_CLIENT_TACTIC";
    } else {
        ui_probe("UIH oop_copy: unsupported left tactic vt_rva=0x%x source=%p",
                 ui_tactic_vt_rva(source), source);
        return NULL;
    }
    /* Exact prologues verified in fm.exe 33e8a2e4. */
    static const uint8_t p_alloc[12] = {
        0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xeb,0x0f,0x48
    };
    static const uint8_t p_copy_client[14] = {
        0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x48,0x89,0xd7,0x48,0x89
    };
    static const uint8_t p_copy_match[12] = {
        0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x89,0xd7,0x48,0x89,0xce
    };
    static const uint8_t p_refinc[5] = { 0xf0,0xff,0x41,0x48,0xc3 };
    if (!ui_rva_prologue_ok(FM24_WIN_TACTIC_ALLOC_RVA, p_alloc, sizeof p_alloc) ||
        !ui_rva_prologue_ok(copy_rva,
                            copy_rva == FM24_WIN_TACTIC_COPY_CLIENT_RVA
                                ? p_copy_client : p_copy_match,
                            copy_rva == FM24_WIN_TACTIC_COPY_CLIENT_RVA
                                ? sizeof p_copy_client : sizeof p_copy_match) ||
        !ui_rva_prologue_ok(FM24_WIN_TACTIC_REF_INC_RVA, p_refinc, sizeof p_refinc)) {
        ui_probe("UIH oop_copy: prologue mismatch (alloc=0x%x copy=0x%x refinc=0x%x) - skip",
                 (unsigned)FM24_WIN_TACTIC_ALLOC_RVA, (unsigned)copy_rva,
                 (unsigned)FM24_WIN_TACTIC_REF_INC_RVA);
        return NULL;
    }
    typedef void *(*AllocFn)(size_t);
    typedef void  (*CopyTacticFn)(void *, const void *);
    typedef void  (*RefFn)(void *);
    AllocFn alloc = (AllocFn)(img + FM24_WIN_TACTIC_ALLOC_RVA);
    CopyTacticFn copy_fn = (CopyTacticFn)(img + copy_rva);
    RefFn ref_inc = (RefFn)(img + FM24_WIN_TACTIC_REF_INC_RVA);
    void *mem = alloc(FM24_WIN_TACTIC_COPY_SIZE);
    if (!mem) {
        ui_probe("UIH oop_copy: allocator 0x%x failed size=0x%x",
                 (unsigned)FM24_WIN_TACTIC_ALLOC_RVA,
                 (unsigned)FM24_WIN_TACTIC_COPY_SIZE);
        return NULL;
    }
    copy_fn(mem, source);
    uintptr_t nvt = 0, sec = 0;
    memcpy(&nvt, mem, 8);
    memcpy(&sec, (char *)mem + 0x38, 8);
    uint32_t ref_before = rd_u32((char *)mem + 0x80);
    {
        /* Pi disassembly of 0xaddd90 (drgs) & 0xade630 (dgdp):
         * drok=0 when (owner+0x4b2d != 0 && owner+0x4b2e != 0)!
         * Clear both bytes (0x0000) so right OOP cards allow drag & drop,
         * +35a is a card interaction flag, separate from publication. */
        uint16_t flags = 0x0000;
        memcpy((char *)mem + 0x4b2d, &flags, sizeof flags);
        ((uint8_t *)mem)[0x35a] = 0;
    }
    ui_probe("UIH oop_copy: CREATED kind=%s source=%p src_vt=0x%x copy=%p copy_vt=0x%x "
             "sec_vt=0x%x refcount=%u",
             kind, source, ui_tactic_vt_rva(source), mem,
             (uint32_t)(nvt >= img ? nvt - img : 0),
             (uint32_t)(sec >= img ? sec - img : 0), (unsigned)ref_before);
    if (nvt != svt || sec != img + sec_rva) {
        ui_probe("UIH oop_copy: vtable mismatch expected src_vt=0x%x sec_vt=0x%x - not binding",
                 (uint32_t)(svt - img), (unsigned)sec_rva);
        return NULL;
    }
    ref_inc((char *)mem + 0x38);  /* take our own reference (Mac TacticReference 0x38) */
    uint32_t ref_after = rd_u32((char *)mem + 0x80);
    g_ui_oop_ref_held = true;
    g_ui_oop_kind = (copy_rva == FM24_WIN_TACTIC_COPY_CLIENT_RVA) ? 1u : 2u;
    ui_probe("UIH oop_copy: own reference held refcount=%u->%u (secondary vtable+8 refinc)",
             (unsigned)ref_before, (unsigned)ref_after);
    {
        static const uint8_t p_setmode[16] = {
            0x56,0x57,0x53,0x48,0x83,0xec,0x40,0x83,0xb9,0x44,0x03,0x00,0x00,0x00,0x74,0x08
        };
        if (ui_rva_prologue_ok(0x224230u, p_setmode, sizeof p_setmode)) {
            typedef void (*TacticSetModeFn)(void *, bool, bool, bool);
            ((TacticSetModeFn)(img + 0x224230u))(mem, true, true, false);
            ui_probe("UIH oop_copy: TacticSetMode-equivalent 0x224230(copy,1,1,0) called");
        }
    }
    /* 222684 sets this to 1. 2330ab tests it before publishing a
     * player assignment. Clear it after set_mode, as in bind_native_right. */
    ((uint8_t *)mem)[0x356]=0;
    return mem;
}
static void ui_oop_release_copy(void) {
    void *copy = g_ui_oop_tactic;
    uint32_t kind = g_ui_oop_kind;
    if(kind==2) ui_mm_unbind();
    bool held = g_ui_oop_ref_held;
    g_ui_preview=false;
    g_ui_oop_tactic = NULL;
    atomic_store(&ui_copy_pending,false);
    g_ui_oop_source = NULL;
    g_ui_oop_kind = 0;
    g_ui_oop_ref_held = false;
    memset(&career_xi,0,sizeof career_xi);
    if (!copy) return;
    if (!held || !g_st.img.image || !is_readable(copy, 0x90)) {
        ui_probe("UIH oop_copy: release skipped copy=%p held=%d readable=%d",
                 copy, held ? 1 : 0, is_readable(copy, 0x90) ? 1 : 0);
        return;
    }
    uintptr_t img = (uintptr_t)g_st.img.image;
    uintptr_t sec = 0; memcpy(&sec, (char *)copy + 0x38, 8);
    uintptr_t expect = img + (kind == 2 ? FM24_WIN_TACTIC_MATCH_SEC_VT_RVA
                                        : FM24_WIN_TACTIC_CLIENT_SEC_VT_RVA);
    static const uint8_t p_refdec[8] = {
        0xf0,0xff,0x49,0x48,0x75,0x13,0x48,0x8b
    };
    if (sec != expect || !is_readable((void *)sec, 0x18)) {
        ui_probe("UIH oop_copy: release skipped copy=%p sec_vt=0x%x expected=0x%x",
                 copy, (uint32_t)(sec >= img ? sec - img : 0),
                 (unsigned)(expect - img));
        return;
    }
    uintptr_t dec = 0; memcpy(&dec, (void *)(sec + 0x10), 8);
    if (dec != img + FM24_WIN_TACTIC_REF_DEC_RVA ||
        !ui_rva_prologue_ok(FM24_WIN_TACTIC_REF_DEC_RVA, p_refdec, sizeof p_refdec)) {
        ui_probe("UIH oop_copy: release skipped copy=%p refdec=%p",
                 copy, (void *)dec);
        return;
    }
    ui_probe("UIH oop_copy: releasing own reference copy=%p kind=%u refcount_before=%u",
             copy, (unsigned)kind, (unsigned)rd_u32((char *)copy + 0x80));
    ((void (*)(void *))dec)((char *)copy + 0x38);
}
static bool ui_oop_is_right_card_widget(void *w) {
    if (!w || !g_ui_oop_tactic || !si_is_widget(w)) return false;
    if (ui_vtable_rva(w) != FM24_WIN_CARD_VT_RVA) return false;
    return rd_ptr((char *)w + 0x1b0) == g_ui_oop_tactic;
}
static uint32_t ui_oop_uid_for_person_idx(int32_t idx) {
    if (!ui_person_idx_ok(idx)) return 0;
    for (int i = 0; i < g_ui_real_n; i++)
        if (g_ui_real[i].person_index == idx) return g_ui_real[i].uid;
    for (int i = 0; i < 11; i++)
        if (g_ui_oop_slots[i].person_index == idx && g_ui_oop_slots[i].uid)
            return g_ui_oop_slots[i].uid;
    void *person = ui_person_from_index(idx);
    if (person && is_readable(person, 0x10))
        return rd_u32((char *)person + 0x0c);
    return 0;
}
static bool ui_oop_write_formation_entry(int32_t slot, int32_t person_idx) {
    if (!g_ui_oop_tactic || slot < 0 || slot >= UI_OOP_ENTRIES) return false;
    char *p = (char *)g_ui_oop_tactic + 0x1398 + (size_t)slot * 4;
    if (!is_readable(p, 4)) return false;
    int32_t cur = -2;
    memcpy(&cur, p, 4);
    if (cur == person_idx) return false;
    memcpy(p, &person_idx, 4);
    return true;
}
static bool ui_oop_refresh_right_cards(void) {
    if (!g_ui_oop_tactic || !g_st.img.image) return false;
    static const uint8_t p_refresh[16] = {
        0x56,0x53,0x48,0x83,0xec,0x28,0x48,0x89,0xce,0x48,0x8b,0x89,0xb0,0x01,0x00,0x00
    };
    static const uint8_t p_setmode[16] = {
        0x56,0x57,0x53,0x48,0x83,0xec,0x40,0x83,0xb9,0x44,0x03,0x00,0x00,0x00,0x74,0x08
    };
    uintptr_t img = (uintptr_t)g_st.img.image;
    int refreshed = 0;
    if (ui_rva_prologue_ok(0x9b656f0u, p_refresh, sizeof p_refresh)) {
        typedef void (*CardRefreshFn)(void *);
        CardRefreshFn refresh = (CardRefreshFn)(img + 0x9b656f0u);
        for (uint32_t i = 0; i < g_ui_right_card_count; i++) {
            void *c = g_ui_right_card_arr[i];
            if (!c || ui_vtable_rva(c) != FM24_WIN_CARD_VT_RVA) continue;
            if (rd_ptr((char *)c + 0x1b0) != g_ui_oop_tactic) continue;
            refresh(c);
            refreshed++;
        }
    }
    if (ui_rva_prologue_ok(0x224230u, p_setmode, sizeof p_setmode)) {
        typedef void (*TacticSetModeFn)(void *, bool, bool, bool);
        ((TacticSetModeFn)(img + 0x224230u))(g_ui_oop_tactic, true, true, false);
    }
    ui_probe("UIH oop_refresh: refreshed_cards=%d copy=%p", refreshed, g_ui_oop_tactic);
    return refreshed > 0;
}
static bool ui_career_capture(UiOopSlot *rows);
static void ui_oop_sync_table_from_cards(void) {
    if(g_ui_preview) atomic_store(&ui_copy_pending,false);
    if(g_ui_preview && (!g_ui_right_native_bound ||
       ui_pitch_tactic_raw(g_ui_right_pitch)!=g_ui_oop_tactic)) return;
    bool human=g_ui_oop_kind==1 && !g_ui_preview;
    if (!g_ui_oop_tactic || (!human && (!g_ui_right_cards || !g_ui_right_card_count))) return;
    int32_t entries[UI_OOP_ENTRIES];
    if (!ui_read_formation_entries(g_ui_oop_tactic, entries)) return;
    UiOopSlot tmp[11];
    memset(tmp, 0, sizeof tmp);
    int n = 0, bad_owner = 0;
    uint32_t valid_masks = 0;
    if(human) {
        atomic_store(&ui_copy_pending,false);
        if(!ui_career_capture(tmp)) return;
        n=11;valid_masks=0x7ff;
    } else for (uint32_t i = 0; i < g_ui_right_card_count && n < 11; i++) {
        void *c = g_ui_right_card_arr[i];
        if (!c || ui_vtable_rva(c) != FM24_WIN_CARD_VT_RVA) continue;
        if (rd_ptr((char *)c + 0x1b0) != g_ui_oop_tactic) { bad_owner++; continue; }
        uint32_t mask = si_widget_id(c);
        int slot = (int)rd_byte((char *)c + 0x1d2);
        if (slot < 0 || slot >= UI_OOP_ENTRIES) continue;
        int32_t person = entries[slot];
        if (!ui_person_idx_ok(person)) continue;
        bool dup = false;
        for (int k = 0; k < n; k++)
            if (tmp[k].mask == mask || tmp[k].person_index == person) dup = true;
        if (dup) continue;
        tmp[n].person_index = person;
        tmp[n].mask = mask;
        tmp[n].card_slot = slot;
        tmp[n].uid = ui_oop_uid_for_person_idx(person);
        for (int k = 0; k < 11; k++) {
            if (g_ui_oop_slots[k].mask == mask) {
                tmp[n].role_word = g_ui_oop_slots[k].role_word;
                tmp[n].role_id = g_ui_oop_slots[k].role_id;
                tmp[n].role_mask = g_ui_oop_slots[k].role_mask;
                tmp[n].instructions = g_ui_oop_slots[k].instructions;
                tmp[n].marking_target = g_ui_oop_slots[k].marking_target;
                tmp[n].role_code = g_ui_oop_slots[k].role_code;
                tmp[n].duty_code = g_ui_oop_slots[k].duty_code;
                tmp[n].role_explicit = g_ui_oop_slots[k].role_explicit;
                memcpy(tmp[n].role_key, g_ui_oop_slots[k].role_key,
                       sizeof tmp[n].role_key);
                break;
            }
        }
        if (!tmp[n].role_word) {
            for (int k = 0; k < g_ui_real_n; k++) {
                if (g_ui_real[k].mask == mask) {
                    tmp[n].role_word = g_ui_real[k].role_word;
                    break;
                }
            }
        }
        if (g_ui_fullport_ready && tmp[n].role_explicit && tmp[n].role_word && !tmp[n].role_key[0]) {
            uint64_t rid = 0, rmask = 0; int rph = -1;
            if (fm24pro_fp_role_event_match_phase(tmp[n].role_word, 1,
                                                  tmp[n].role_key,
                                                  &tmp[n].role_word, &rid, &rmask, &rph)) {
                tmp[n].role_id = rid;
                tmp[n].role_mask = rmask;
                fm24pro_fp_role_codes(tmp[n].role_key, tmp[n].mask,
                                      &tmp[n].role_code, &tmp[n].duty_code, NULL);
            }
        }
        valid_masks |= (1u << n);
        n++;
    }
    if (n < 1 || n > 11) {
        ui_probe("UIH oop_table: sync skipped n=%d (bad_owner=%u cards=%u slots=%s)",
                 n, (unsigned)bad_owner, (unsigned)g_ui_right_card_count,
                 "see card dump");
        return;
    }
    bool changed = !g_ui_oop_slots_ready || memcmp(tmp, g_ui_oop_slots, sizeof tmp) != 0;
    memcpy(g_ui_oop_slots, tmp, sizeof tmp);
    memset((char *)g_ui_oop_slots + sizeof tmp, 0, sizeof g_ui_oop_slots - sizeof tmp);
    g_ui_oop_slots_ready = true;
    memcpy(g_ui_oop_starters, entries, sizeof g_ui_oop_starters);
    if (changed) {
        ui_probe("UIH oop_table: SYNC n=%d bad_owner=%u copy=%p entries=%s",
                 n, (unsigned)bad_owner, g_ui_oop_tactic,
                 valid_masks ? "ready" : "?");
        for (int i = 0; i < n; i++)
            ui_probe("UIH oop_table slot=%d mask=0x%x card_slot=%d person_idx=%d uid=%u role=%llx",
                     i, (unsigned)g_ui_oop_slots[i].mask, g_ui_oop_slots[i].card_slot,
                     (int)g_ui_oop_slots[i].person_index,
                     (unsigned)g_ui_oop_slots[i].uid,
                     (unsigned long long)g_ui_oop_slots[i].role_word);
        if (g_ui_right_card_arr[0]) {
            void *rodu = ui_role_find_desc(g_ui_right_card_arr[0], 0x726f6475u, 6);
            ui_probe("FPORT UI2 right card0=%p rodu=%p rodu_vt=0x%x %s",
                     g_ui_right_card_arr[0], rodu,
                     rodu ? ui_vtable_rva(rodu) : 0u,
                     (rodu && is_readable((const char *)rodu + 0x7c0, 8))
                         ? "has7bc" : "no7bc");
        }
    }
    ui_fullport_after_table_sync(changed);
}
static void ui_oop_init_table(void) {
    if (g_ui_oop_slots_ready || !g_ui_oop_tactic) return;
    if(g_ui_oop_kind==1 && !g_ui_preview) {ui_oop_sync_table_from_cards();return;}
    if (g_ui_right_cards && g_ui_right_card_count > 0) {
        ui_oop_sync_table_from_cards();
        if (g_ui_oop_slots_ready) return;
    }
    if (g_ui_real_n < UI_REAL_XI) return;
    int32_t entries[UI_OOP_ENTRIES], active[UI_OOP_ENTRIES];
    if (!ui_read_formation_entries(g_ui_oop_tactic, entries)) return;
    int na = ui_formation_valid(entries, active);
    if (na < 1 || na > 11) {
        ui_probe("UIH oop_table: init fallback active=%d invalid (copy=%p)", na, g_ui_oop_tactic);
        return;
    }
    memset(g_ui_oop_slots, 0, sizeof g_ui_oop_slots);
    for (int i = 0; i < na && i < 11; i++) {
        UiOopSlot *s = &g_ui_oop_slots[i];
        s->person_index = active[i];
        s->uid = g_ui_real[i].uid;
        s->mask = g_ui_real[i].mask;
        s->role_word = g_ui_real[i].role_word;
        s->card_slot = -1;
    }
    g_ui_oop_slots_ready = true;
    ui_probe("UIH oop_table: FALLBACK READY n=%d copy=%p source=%p",
             na, g_ui_oop_tactic, g_ui_oop_source);
    ui_fullport_after_table_sync(false);
}
static void ui_oop_verify_cards(void) {
    if (!g_ui_oop_tactic || !g_ui_right_cards) return;
    uint32_t n = g_ui_right_card_count;
    uint32_t vt_ok = 0, owner_copy = 0, owner_other = 0, draggable=0;
    for (uint32_t i = 0; i < n; i++) {
        void *c = g_ui_right_card_arr[i];
        if (!c) continue;
        if (ui_vtable_rva(c) == FM24_WIN_CARD_VT_RVA) vt_ok++;
        void *owner = rd_ptr((char *)c + 0x1b0);
        if (owner == g_ui_oop_tactic) { owner_copy++; ui_drag_prepare(c); draggable+=rd_byte((char *)c+0x79)&1; }
        else {
            owner_other++;
            if (owner_other <= 2)
                ui_probe("UIH oop_cards: card[%u]=%p owner_other=%p expected_copy=%p id=0x%x",
                         i, c, owner, g_ui_oop_tactic, si_widget_id(c));
        }
    }
    uint64_t now = GetTickCount64();
    if (g_ui_oop_last_verify_copy != g_ui_oop_tactic || owner_other ||
        now >= g_ui_oop_last_verify_ms + 1000) {
        void *left = ui_pitch_tactic_raw(g_ui_left_pitch);
        if (g_ui_oop_last_verify_copy != g_ui_oop_tactic) {
            for (uint32_t i = 0; i < n && i < 4; i++) {
                void *c = g_ui_right_card_arr[i];
                if (!c) continue;
                ui_probe("UIH oop_cards: card[%u]=%p id=0x%x vt_rva=0x%x owner=%p slot=%u",
                         i, c, si_widget_id(c), ui_vtable_rva(c),
                         rd_ptr((char *)c + 0x1b0),
                         (unsigned)rd_byte((char *)c + 0x1d2));
            }
        }
        ui_probe("UIH oop_cards: total=%u card_vt_ok=%u/%u owner_copy=%u owner_other=%u "
                 "copy=%p left_tactic=%p drgb=%u",
                 n, vt_ok, n, owner_copy, owner_other,
                 g_ui_oop_tactic, left,draggable);
        g_ui_oop_last_verify_copy = g_ui_oop_tactic;
        g_ui_oop_last_verify_ms = now;
    }
}

/* ====================================================================== */
/* Stage 7-J: full-port integration (UI-2/UI-3/P2 + FM24OOP2 + calibration) */
/* ====================================================================== */
typedef struct {
    char magic[8];          /* "FMOOPX2" */
    uint32_t version;       /* 1 */
    uint32_t count;
    struct {
        uint32_t uid, person, mask, ins_lo, ins_hi;
        uint64_t role_id, role_mask, role_word;
        char role_key[40];
    } rows[11];
} UiFullOopPayload;
typedef struct { uint64_t storage[2]; } UiFullValue;

static bool ui_full_range_ok(const void *p, size_t n) {
    return p && n && is_readable(p, n);
}
static bool ui_full_rva_prologue_ok(uint32_t rva, const uint8_t *p, size_t n) {
    if (!g_st.img.image || !p || !n) return false;
    const void *a = (const void *)((uintptr_t)g_st.img.image + rva);
    return is_readable(a, n) && memcmp(a, p, n) == 0;
}
static void ui_fullport_init(void) {
    if (g_ui_fullport_ready) return;
    int ip = 0, oop = 0, ti = 0, tr = 0, cal = 0, fm = 0;
    fm24pro_fp_catalog(&ip, &oop, &ti, &tr, &cal, &fm);
    char line[256];
    fm24pro_fp_health_line(line, sizeof line);
    g_ui_fullport_ready = (ip == 40 && oop == 39 && ti == 101 &&
                           tr == 39 && cal == 227 && fm == 64);
    resolve_test_root();
    const char *env_base = getenv("FM24PRO_OOP2_PATH");
    if (env_base && *env_base)
        _snprintf(g_ui_oop_base, sizeof g_ui_oop_base, "%s", env_base);
    else
        _snprintf(g_ui_oop_base, sizeof g_ui_oop_base, "%s\\fmpro_oop2", kTestRoot);
    const char *e = getenv("FM24PRO_CAREER_ID");
    if (e && *e) g_ui_career_id = (uint32_t)strtoul(e, NULL, 10);
    e = getenv("FM24PRO_TEAM_ID");
    if (e && *e) g_ui_team_id = (uint32_t)strtoul(e, NULL, 10);
    e = getenv("FM24PRO_TACTIC_SLOT");
    if (e && *e) g_ui_tactic_slot = (uint32_t)strtoul(e, NULL, 10);
    if (g_ui_tactic_slot > 2) g_ui_tactic_slot = 2;
    ui_probe("FPORT init: %s -> %s | oop2_base=%s career=%u team=%u slot=%u",
             line, g_ui_fullport_ready ? "OK" : "DEGRADED",
             g_ui_oop_base, g_ui_career_id, g_ui_team_id, g_ui_tactic_slot);
}

/* Safe read of a Windows CompareEvent/Record property (0x1975340 RecordGet
 * -> Value -> 0x197dcb0 UInt64 getter).  Both helpers are prologue-checked;
 * any unexpected layout returns false and the caller only logs. */
static bool ui_full_record_u64(void *record, uint32_t key, uint64_t *out) {
    if (!out || !ui_full_range_ok(record, 0x40) || !g_st.img.image) return false;
    static const uint8_t p_get[12] = {
        0x48,0x8b,0x01,0x48,0x8b,0x49,0x08,0x45,0x31,0xc0,0x48,0x39
    };
    static const uint8_t p_u64[10] = {
        0x48,0x89,0xca,0x48,0x8b,0x09,0x48,0x8b,0x01,0x48
    };
    if (!ui_full_rva_prologue_ok(0x1975340u, p_get, sizeof p_get) ||
        !ui_full_rva_prologue_ok(0x197dcb0u, p_u64, sizeof p_u64))
        return false;
    typedef void *(*GetFn)(void *, uint32_t);
    typedef uint64_t (*U64Fn)(void *);
    void *value = ((GetFn)((uintptr_t)g_st.img.image + 0x1975340u))(record, key);
    if (!value || !ui_full_range_ok(value, 16)) return false;
    uintptr_t vt = 0;
    memcpy(&vt, value, sizeof vt);
    if (!vt || !ui_full_range_ok((const void *)vt, 0x58)) return false;
    *out = ((U64Fn)((uintptr_t)g_st.img.image + 0x197dcb0u))(value);
    return true;
}

#define FM24_MATCH_UI 1
#include "fm24pro_match_draft.h"
static EpDraft ui_match;
static bool ui_mm_ready(void);
static void ui_mm_touch(void);
static void ui_mm_sync(bool);
static void ui_mm_end(void);
static bool career_sync(void);
static void career_changed(void);
#include "fm24pro_state.inc"

static void *ui_full_right_card_ancestor(void *w) {
    void *p = w;
    for (int depth = 0; p && depth < 8; depth++) {
        if (ui_oop_is_right_card_widget(p)) return p;
        p = si_parent(p);
    }
    return NULL;
}

static void ui_full_training_probe(void *self, uint32_t fourcc, int kind) {
    const char *base=g_ui_oop_base;
    int focus = -1;
    unsigned oop_count = 0;
    uint32_t code = 0;
    if (ui_full_range_ok(self, 0x170) && kind == 11) {
        code = rd_byte((char *)self + 0x161);
        focus = fm24pro_fp_training_focus_from_code(code);
    }
    bool exists = fm24pro_fp_training_probe(base, g_ui_career_id, g_ui_team_id,
                                            0, &focus, &oop_count);
    uint32_t mask = focus >= 0 ? fm24pro_fp_training_focus_mask(focus, false) : 0;
    char tag[5] = { (char)(fourcc >> 24), (char)(fourcc >> 16),
                    (char)(fourcc >> 8), (char)fourcc, 0 };
    ui_probe("FPORT P2 %s self=%p fourcc=%.4s field_code=%u focus=%d "
             "focus_mask=0x%x save_exists=%d oop_catalog=%u",
             kind == 11 ? "TRAINING_FOCUS" : "TRAINING_WEEK",
             self, tag, (unsigned)code, focus, (unsigned)mask,
             exists ? 1 : 0, oop_count);
}

static void *ui_role_find_desc(void *root, uint32_t id, int max_depth);
static bool  ui_role_set_bool(void *w, uint32_t key, bool b);
static bool  ui_role_set_str(void *w, uint32_t key, const char *s);


static void ui_full_event_probe(int kind, void *self, uint32_t fourcc, void *data) {
    if (!g_ui_fullport_ready) ui_fullport_init();
    g_ui_full_events++;
    if(!ui_is_teardown_event(fourcc) && !career_sync()) return;
    if(!g_ui_left_pitch && !g_ui_oop_tactic && !ui_is_teardown_event(fourcc)) ep_resume();
    if (g_ui_full_events <= 80 || (g_ui_full_events % 300) == 0) {
        char tag[5] = { (char)(fourcc >> 24), (char)(fourcc >> 16),
                        (char)(fourcc >> 8), (char)fourcc, 0 };
        ui_probe("FPORT event kind=%d self=%p fourcc=%.4s data=%p #%llu",
                 kind, self, tag, data, (unsigned long long)g_ui_full_events);
    }
    switch (kind) {
    case 3: /* ROLE_DUTY_SELECTOR_PANEL */
        if (fourcc == 0x65767372u || fourcc == 0x65735244u ||
            fourcc == 0x6448764fu || fourcc == 0x5450726cu) {
            uint64_t bits = 0;
            uint32_t key = (fourcc == 0x6448764fu) ? 0x54506474u /* TPdt */
                                                   : 0x5450726cu /* TPrl */;
            if (ui_full_record_u64(data, key, &bits)) {
                char tag[5] = { (char)(fourcc >> 24), (char)(fourcc >> 16),
                                (char)(fourcc >> 8), (char)fourcc, 0 };
                ui_probe("FPORT UI2 role panel event=%.4s bits=0x%llx",
                         tag, (unsigned long long)bits);
                /* Only a confirmed FM27 row or PI dialog owns a write. */
            } else {
                ui_probe("FPORT UI2 role panel event recorded (record decode confirm-gated)");
            }
        }
        break;
    case 4: /* POSITION_ROLE_DUTY_POPUP_BUTTON */
    case 5: /* ROLE_POPUP_BUTTON */ {
        void *card = ui_full_right_card_ancestor(self);
        if (card) {
            g_ui_active_oop_mask = si_widget_id(card);
            ui_probe("FPORT UI2 button kind=%d right_card=%p mask=0x%x",
                     kind, card, (unsigned)g_ui_active_oop_mask);
        }
        break;
    }
    case 6: /* TACTICS_PLAYER_INSTRUCTIONS_PANEL */
    case 7: /* TACTICS_TEAM_INSTRUCTIONS_PANEL */
        if (kind == 6 && data && fourcc == 0x706f736cu /* posl */) {
            uint64_t ptcp = 0;
            if (ui_full_record_u64(data, 0x50746370u /* Ptcp */, &ptcp)) {
                if (g_ui_oop_slots_ready) {
                    for (int i = 0; i < 11; i++) {
                        if ((uint64_t)g_ui_oop_slots[i].card_slot == ptcp ||
                            (uint64_t)g_ui_oop_slots[i].mask == ptcp) {
                            g_ui_active_oop_mask = g_ui_oop_slots[i].mask;
                            break;
                        }
                    }
                }
                ui_probe("FPORT UI2 PI posl Ptcp=%llu active_mask=0x%x",
                         (unsigned long long)ptcp, (unsigned)g_ui_active_oop_mask);
            }
        }
        break;
    case 8:
        break; /* profile uses the bound position panel, never the outer page */
    case 9:
    case 10:
        break;
    case 11:
    case 12:
        ui_full_training_probe(self, fourcc, kind);
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------------- */
/* FM24OOP2 persistence of the bridge-owned independent OOP slot table.    */
/* ---------------------------------------------------------------------- */
static bool ui_full_oop2_enabled(void) {
    const char *e = getenv("FM24PRO_OOP2");
    if (e && *e) return !(!strcmp(e, "0") || !strcmp(e, "off") || !strcmp(e, "false"));
    return true; /* safe test-root path only; never writes game directory */
}
static void ui_oop_persist_load_once(void) {
    if (g_ui_oop_persist_loaded || !g_ui_oop_slots_ready || !g_ui_fullport_ready) return;
    g_ui_oop_persist_loaded = true;
    if (!ui_full_oop2_enabled() || !g_ui_oop_base[0]) return;
    UiFullOopPayload p;
    uint32_t uids[11] = {0}, pos[11] = {0};
    size_t n = 0;
    bool legacy=false;
    if (!fm24pro_fp_oop2_load(g_ui_oop_base,g_ui_career_id,g_ui_team_id,g_ui_tactic_slot,
                               uids,pos,&p,sizeof p,&n)) {
        if (g_ui_career_id!=1 || g_ui_tactic_slot!=0 || g_ui_team_id==1 ||
            !fm24pro_fp_oop2_load(g_ui_oop_base,1,1,0,uids,pos,&p,sizeof p,&n)) return;
        legacy=true;
    }
    if (n != sizeof p || memcmp(p.magic, "FMOOPX2", 8) ||
        (p.version < 1u || p.version > 3u) ||
        p.count > 11) {
        ui_probe("FPORT OOP2 load: invalid payload n=%u magic=%.8s ver=%u count=%u",
                 (unsigned)n, p.magic, (unsigned)p.version, (unsigned)p.count);
        return;
    }
    bool same=ep_restore_xi(&p);
    if(legacy && !same) return;
    ui_probe("FPORT OOP2 XI restored=%d legacy=%d",same,legacy);
    int restored = 0;
    for (uint32_t i = 0; i < p.count; i++) {
        uint32_t saved_mask = p.rows[i].mask & 0x7fffffffu;
        uint8_t saved_explicit = (p.version >= 2u &&
                                  (p.rows[i].mask & 0x80000000u)) ? 1u : 0u;
        int t = -1;
        for (int k = 0; k < 11; k++) {
            if (saved_mask && g_ui_oop_slots[k].mask == saved_mask) {
                t = k;
                break;
            }
        }
        if (t < 0) continue;
        UiOopSlot *s = &g_ui_oop_slots[t];
        if(p.version==3) { restored++; continue; }
        s->role_id = p.rows[i].role_id;
        s->role_mask = p.rows[i].role_mask;
        s->role_word = p.rows[i].role_word;
        s->instructions = ((uint64_t)p.rows[i].ins_hi << 32) | p.rows[i].ins_lo;
        s->role_explicit = saved_explicit;
        snprintf(s->role_key, sizeof s->role_key, "%.39s", p.rows[i].role_key);
        if (s->role_key[0])
            fm24pro_fp_role_codes(s->role_key, s->mask, &s->role_code,
                                  &s->duty_code, NULL);
        if(saved_explicit && p.version==2 && !ep_find(1,s->mask,s->uid)) ep_put(1,s,0);
        restored++;
    }
    ep_save();
    ui_probe("FPORT OOP2 load: restored=%d/%u base=%s career=%u team=%u slot=%u",
             restored, (unsigned)p.count, g_ui_oop_base,
             g_ui_career_id, g_ui_team_id, g_ui_tactic_slot);
}
static void ui_fullport_persist_save(void) {
    if(g_ui_preview || g_ui_oop_kind==2) return;
    if (!g_ui_fullport_ready || !g_ui_oop_slots_ready || !g_ui_oop_persist_dirty ||
        g_ui_oop_persist_busy || !ui_full_oop2_enabled()) return;
    if (!g_ui_oop_base[0]) ui_fullport_init();
    if (!career_sync() || !g_ui_oop_base[0] || !ep_db || !ep_loaded || !g_ui_oop_persist_loaded) return;
    g_ui_oop_persist_busy = true;
    UiFullOopPayload p;
    memset(&p, 0, sizeof p);
    memcpy(p.magic, "FMOOPX2", 8);
    p.version = 3; /* personal vs position roles now live only in FMPRROL1 */
    uint32_t uids[11] = {0}, pos[11] = {0};
    int count = 0;
    for (int i = 0; i < 11; i++) {
        if (g_ui_oop_slots[i].person_index < 0 && !g_ui_oop_slots[i].mask) continue;
        uids[count] = g_ui_oop_slots[i].uid;
        pos[count] = g_ui_oop_slots[i].mask;
        p.rows[count].uid = g_ui_oop_slots[i].uid;
        p.rows[count].person = (uint32_t)g_ui_oop_slots[i].person_index;
        p.rows[count].mask = g_ui_oop_slots[i].mask |
                             (g_ui_oop_slots[i].role_explicit ? 0x80000000u : 0u);
        p.rows[count].ins_lo = (uint32_t)g_ui_oop_slots[i].instructions;
        p.rows[count].ins_hi = (uint32_t)(g_ui_oop_slots[i].instructions >> 32);
        p.rows[count].role_id = g_ui_oop_slots[i].role_id;
        p.rows[count].role_mask = g_ui_oop_slots[i].role_mask;
        p.rows[count].role_word = g_ui_oop_slots[i].role_word;
        snprintf(p.rows[count].role_key, sizeof p.rows[count].role_key, "%.39s",
                 g_ui_oop_slots[i].role_key);
        count++;
    }
    p.count = (uint32_t)count;
    if (count!=11 || !ep_db) {
        g_ui_oop_persist_busy = false;
        return;
    }
    PeBoard saved={.career=g_ui_career_id,.team=g_ui_team_id};
    memcpy(saved.uid,uids,sizeof uids);
    memcpy(saved.position,pos,sizeof pos);
    if(!ep_normalize_board(&saved)) {
        g_ui_oop_persist_busy=false;
        return;
    }
    bool ok = fm24pro_fp_oop2_save(g_ui_oop_base, g_ui_career_id, g_ui_team_id,
                                   g_ui_tactic_slot, uids, pos, &p, sizeof p);
    g_ui_oop_persist_busy = false;
    g_ui_oop_persist_dirty = !ok;
    ui_probe("FPORT OOP2 save: ok=%d count=%d base=%s career=%u team=%u slot=%u",
             ok ? 1 : 0, count, g_ui_oop_base,
             g_ui_career_id, g_ui_team_id, g_ui_tactic_slot);
}
static void ui_fullport_after_table_sync(bool changed) {
    if(g_ui_preview) {
        if(g_ui_oop_slots_ready) ui_depth_sync(changed);
        return;
    }
    if (!g_ui_fullport_ready) ui_fullport_init();
    if (!career_sync() || !g_ui_oop_slots_ready) return;
    if(g_ui_oop_kind==2) { ui_mm_sync(changed); return; }
    if(ui_match.valid && g_ui_oop_kind==1) { ui_mm_end(); g_ui_oop_persist_loaded=false; }
    for(int k=0;k<11;k++) if(!g_ui_oop_slots[k].uid || g_ui_oop_slots[k].card_slot<0) return;
    if(!ep_attach()) return;
    bool first=!g_ui_oop_persist_loaded;
    if (first && career_xi.restored) g_ui_oop_persist_loaded=true;
    else if (first) ui_oop_persist_load_once();
    if(first || changed) {
        for(int k=0;k<11;k++) ep_hydrate(g_ui_oop_slots+k,1);
        ep_publish();
    }
    ui_depth_sync(first || changed);
    if (first || changed || g_ui_oop_persist_dirty) {
        g_ui_oop_persist_dirty = true;
        ui_fullport_persist_save();
    }

}
/* Stage 7-K: real UI-2 role menu (Mac fm24_tactics_roles_native.h port)   */
/* and right/left role-button popup activation.                            */
/* ====================================================================== */
#define UI_ROLE_PANEL_MAX 4
#define UI_ROLE_MENU_MAX  8
typedef struct {
    uint64_t a, b, c;       /* Windows Record (0x18 bytes) */
} UiRoleRecord;
typedef struct {
    void *panel;
    void *button;
    void *card;
    void *owner;
    void *table;
    uint32_t pitch_id;
    uint32_t position_mask;
    int32_t card_slot;
    int32_t person_index;
    uint32_t uid;
    bool personal;
    int phase;              /* FM27_IN_POSSESSION=0 / FM27_OUT_OF_POSSESSION=1 */
    unsigned centre_backs, dms;
    int menu_count;
    char keys[UI_ROLE_MENU_MAX][64];
    char names[UI_ROLE_MENU_MAX][96];
    char descs[UI_ROLE_MENU_MAX][768];
    char traits[UI_ROLE_MENU_MAX][2][96];
    char icons[UI_ROLE_MENU_MAX][2][192];
    uint64_t words[UI_ROLE_MENU_MAX];
    uint64_t role_ids[UI_ROLE_MENU_MAX];
    uint64_t role_masks[UI_ROLE_MENU_MAX];
    int phases[UI_ROLE_MENU_MAX];
    int trait_counts[UI_ROLE_MENU_MAX];
    Fm24RatingResult ratings[UI_ROLE_MENU_MAX];
    unsigned animation_attempts;
    bool animation_ready;
    int shown_row;
    const char *pos_name;
    void *cells[UI_ROLE_MENU_MAX];
    void *buttons[UI_ROLE_MENU_MAX];
    void *highlights[UI_ROLE_MENU_MAX];
    void *texts[UI_ROLE_MENU_MAX];
    void *stars[UI_ROLE_MENU_MAX];
    int selected_row;
    bool valid;
    bool rendered;
    uint64_t renders;
} UiRolePanel;
static UiRolePanel g_role_panels[UI_ROLE_PANEL_MAX];
static bool g_role_api_checked = false;
static bool g_role_api_ok = false;

typedef void *(*UiRoleRecInitKvFn)(void *, uint32_t, const void *);
typedef void  (*UiRoleRecDestroyFn)(void *);
typedef void *(*UiRoleCellFn)(void *, int32_t, int32_t, const void *, void *);
typedef bool  (*UiRoleRowSetFn)(void *, int32_t, uint32_t, const void *);
typedef void *(*UiRoleCellAtFn)(void *, int32_t, int32_t);
typedef int   (*UiRoleSelectFn)(void *, const void *, int, int, int);
typedef void  (*UiRoleValStrFn)(void *, const char *);
typedef void  (*UiRoleValBoolFn)(void *, uint32_t);
typedef void  (*UiRoleValIntFn)(void *, int32_t);
typedef void  (*UiRoleValU64Fn)(void *, uint64_t);
typedef void  (*UiRoleValDtorFn)(void *);

static bool ui_role_api_check(void) {
    if (g_role_api_checked) return g_role_api_ok;
    g_role_api_checked = true;
    g_role_api_ok = false;
    if (!g_st.img.image) return false;
    static const uint8_t p_u64[20] = {
        0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x89,0xd6,0x48,
        0x89,0xcf,0xe8,0x2f,0xfc,0xff,0xff,0x48,0x83,0xc0
    };
    bool ok =
        ui_full_rva_prologue_ok(FM24_WIN_TABLE_CELL_RVA, kUiTableCellPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_TABLE_ROWSET_RVA, kUiTableRowSetPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_TABLE_CELLAT_RVA, kUiTableCellAtPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_TABLE_SELECT_RVA, kUiTableSelectPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_REC_INIT_KV_RVA, kUiRecInitKvPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_REC_DESTROY_RVA, kUiRecDestroyPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_VALUE_STR_RVA, kUiValStrPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_VALUE_BOOL_RVA, kUiValBoolPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_VALUE_INT_RVA, kUiValIntPrologue, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_VALUE_U64_RVA, p_u64, 20) &&
        ui_full_rva_prologue_ok(FM24_WIN_VALUE_DTOR_RVA, kUiValDtorPrologue, 20) &&
        ui_full_range_ok((const uint8_t *)g_st.img.image + FM24_WIN_TABLE_FACTORY_RVA, 8);
    ui_probe("FPORT UI2 role API check: %s", ok ? "OK" : "FAILED (safe degrade)");
    g_role_api_ok = ok;
    return ok;
}

static void ui_role_val_str(UiFullValue *v, const char *s) {
    memset(v, 0, sizeof *v);
    ((UiRoleValStrFn)((uintptr_t)g_st.img.image + FM24_WIN_VALUE_STR_RVA))(v, s ? s : "");
}
static void ui_role_val_bool(UiFullValue *v, bool b) {
    memset(v, 0, sizeof *v);
    ((UiRoleValBoolFn)((uintptr_t)g_st.img.image + FM24_WIN_VALUE_BOOL_RVA))(v, b ? 1u : 0u);
}
static void ui_role_val_int(UiFullValue *v, int32_t n) {
    memset(v, 0, sizeof *v);
    ((UiRoleValIntFn)((uintptr_t)g_st.img.image + FM24_WIN_VALUE_INT_RVA))(v, n);
}
static void ui_role_val_u64(UiFullValue *v, uint64_t n) {
    memset(v, 0, sizeof *v);
    ((UiRoleValU64Fn)((uintptr_t)g_st.img.image + FM24_WIN_VALUE_U64_RVA))(v, n);
}
static void ui_role_val_dtor(UiFullValue *v) {
    if (v && v->storage[0])
        ((UiRoleValDtorFn)((uintptr_t)g_st.img.image + FM24_WIN_VALUE_DTOR_RVA))(v);
}
static bool ui_role_set_bool(void *w, uint32_t key, bool b) {
    if (!ui_role_api_check() || !si_is_widget(w)) return false;
    UiFullValue v;
    ui_role_val_bool(&v, b);
    bool ok = si_setprop(w, key, &v);
    ui_role_val_dtor(&v);
    return ok;
}
static bool ui_role_set_int(void *w, uint32_t key, int32_t n) {
    if (!ui_role_api_check() || !si_is_widget(w)) return false;
    UiFullValue v;
    ui_role_val_int(&v, n);
    bool ok = si_setprop(w, key, &v);
    ui_role_val_dtor(&v);
    return ok;
}
static bool ui_role_set_str(void *w, uint32_t key, const char *s) {
    if (!ui_role_api_check() || !si_is_widget(w) || !s) return false;
    UiFullValue v;
    ui_role_val_str(&v, s);
    if (!v.storage[0] || !ui_full_range_ok((const void *)(uintptr_t)v.storage[0], 8)) {
        ui_role_val_dtor(&v);
        return false;
    }
    bool ok = si_setprop(w, key, &v);
    ui_role_val_dtor(&v);
    return ok;
}
/* Find5 already searches descendants. A missing optional widget must not
 * trigger another recursive Find5 at every node. Some SI containers expose
 * the same child by multiple routes. Visit each widget at most once and
 * bound the total work, including invalid or duplicate child slots. */
static void *ui_role_find_desc(void *root, uint32_t id, int depth) {
    if (!si_is_widget(root)) return NULL;
    if (si_widget_id(root)==id) return root;
    if (depth<=0) return NULL;
    if (depth>=5) {
        void *direct=si_find(root,id);
        if (direct) return direct;
    }
    void *nodes[384];
    unsigned head=0,tail=1,budget=768;
    nodes[0]=root;
    while (head<tail && depth-->0 && budget) {
        unsigned level=tail;
        while (head<level && budget) {
            void *node=nodes[head++];
            uint32_t n=si_child_count(node);
            if (n>64) n=64;
            if (n>budget) n=budget;
            budget-=n;
            for (uint32_t i=0;i<n;i++) {
                void *c=si_child_at(node,i);
                if (!c) continue;
                if (si_widget_id(c)==id) return c;
                if (depth==0 || tail>=sizeof nodes/sizeof *nodes) continue;
                unsigned j=0;
                while (j<tail && nodes[j]!=c) ++j;
                if (j==tail) nodes[tail++]=c;
            }
        }
    }
    return NULL;
}
static int32_t ui_role_read_i32(const void *p) {
    int32_t v = -1;
    if (p && is_readable(p, 4)) memcpy(&v, p, 4);
    return v;
}
static void ui_role_send_click(void *widget) {
    if (!widget || !si_is_widget(widget) || !g_st.img.image) return;
    static const uint8_t p[20] = {
        0x56,0x57,0x53,0x48,0x83,0xec,0x60,0x48,0x89,0xce,
        0x48,0x8d,0x7c,0x24,0x28,0x48,0x89,0xf9,0xe8,0xf9
    };
    if (!ui_full_rva_prologue_ok(0x104f390u, p, sizeof p)) {
        ui_probe("FPORT UI2 click dispatch 0x104f390 prologue mismatch");
        return;
    }
    typedef bool (*SendClickFn)(void *, uint32_t, uint32_t);
    bool ok = ((SendClickFn)((uintptr_t)g_st.img.image + 0x104f390u))(
        widget, 0x636c6963u /* clic */, 0);
    ui_probe("FPORT UI2 synthesized click widget=%p ok=%d", widget, ok ? 1 : 0);
}
static bool ui_role_mini_ensure_config(void *mini) {
    if (!mini || !si_is_widget(mini) || !g_st.img.image) return false;
    static const uint8_t p[20] = {
        0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
        0x48,0x83,0xec,0x50,0x48,0x89,0xce,0x66,0xc7,0x81
    };
    if (!ui_full_rva_prologue_ok(0x4a3490u, p, sizeof p)) {
        ui_probe("FPORT UI2 mini config 0x4a3490 prologue mismatch");
        return false;
    }
    typedef void (*CfgFn)(void *);
    ((CfgFn)((uintptr_t)g_st.img.image + 0x4a3490u))(mini);
    return true;
}
static void ui_role_cb_dms(void *pitch, void *owner, int phase,
                           unsigned *cb, unsigned *dms) {
    *cb = 0; *dms = 0;
    void *cards = pitch ? ui_pitch_cards(pitch) : NULL;
    if (cards && si_is_widget(cards)) {
        uint32_t n = si_child_count(cards);
        if (n > 32) n = 32;
        for (uint32_t i = 0; i < n; i++) {
            void *c = si_child_at(cards, i);
            if (!c || !si_is_widget(c)) continue;
            if (ui_vtable_rva(c) != FM24_WIN_UI1_CARD_VT_RVA) continue;
            if (owner && rd_ptr((char *)c + 0x1b0) != owner) continue;
            unsigned slot = rd_byte((char *)c + 0x1d2);
            if (!owner || slot >= UI_OOP_ENTRIES ||
                !ui_person_idx_ok(ui_role_read_i32((char *)owner + 0x1398 + 4*slot))) continue;
            uint32_t base = si_widget_id(c) & 0xfffffu;
            if (base == 0x10u) (*cb)++;
            else if (base == 0x80u) (*dms)++;
        }
    }
    if (!*cb && !*dms) {
        if (phase == 1) {
            for (int i = 0; i < 11; i++) {
                uint32_t base = g_ui_oop_slots[i].mask & 0xfffffu;
                if (base == 0x10u) (*cb)++;
                else if (base == 0x80u) (*dms)++;
            }
        } else {
            for (int i = 0; i < g_ui_real_n; i++) {
                uint32_t base = g_ui_real[i].mask & 0xfffffu;
                if (base == 0x10u) (*cb)++;
                else if (base == 0x80u) (*dms)++;
            }
        }
    }
}
static UiRolePanel *ui_role_panel_slot(void *panel, bool create) {
    for (int i = 0; i < UI_ROLE_PANEL_MAX; i++)
        if (g_role_panels[i].valid && g_role_panels[i].panel == panel)
            return &g_role_panels[i];
    if (!create) return NULL;
    for (int i = 0; i < UI_ROLE_PANEL_MAX; i++) {
        if (!g_role_panels[i].valid) {
            UiRolePanel *b = &g_role_panels[i];
            memset(b, 0, sizeof *b);
            b->valid = true;
            b->panel = panel;
            b->card_slot = -1;
            b->person_index = -1;
            b->selected_row = -1;
            return b;
        }
    }
    return NULL;
}
static void ui_role_panel_clear(void *panel) {
    for (int i = 0; i < UI_ROLE_PANEL_MAX; i++)
        if (g_role_panels[i].valid && g_role_panels[i].panel == panel)
            memset(&g_role_panels[i], 0, sizeof g_role_panels[i]);
}
static void ui_role_rank(UiRolePanel *b);
static bool ui_role_bind_source(UiRolePanel *b,void *btn);
static bool ui_role_panel_bind(UiRolePanel *b) {
    if (!b || !b->valid || !si_is_widget(b->panel)) return false;
    void *panel = b->panel;
    void *btn = NULL;
    if (is_readable((char *)panel + 0x378, 8) &&
        is_readable((char *)panel + 0x370, 8))
        btn = rd_ptr((char *)panel + 0x370);
    if (!btn || !si_is_widget(btn)) {
        btn=NULL;
        /* Fallback to the active right/left card tracked by card/mini clicks. */
        uint32_t masks[2] = { g_ui_active_oop_mask, g_ui_active_ip_mask };
        void *pitches[2] = { g_ui_right_pitch, g_ui_left_pitch };
        for (int k = 0; k < 2 && !btn; k++) {
            if (!masks[k] || !pitches[k]) continue;
            void *cards = ui_pitch_cards(pitches[k]);
            if (!cards || !si_is_widget(cards)) continue;
            uint32_t n = si_child_count(cards);
            if (n > 32) n = 32;
            for (uint32_t i = 0; i < n; i++) {
                void *c = si_child_at(cards, i);
                if (c && si_is_widget(c) &&
                    ui_vtable_rva(c) == FM24_WIN_UI1_CARD_VT_RVA &&
                    si_widget_id(c) == masks[k]) {
                    btn = ui_role_find_desc(c, 0x726f6475u /* rodu */, 10);
                    if (!btn) btn = c;
                    break;
                }
            }
        }
    }
    if (!btn || !si_is_widget(btn)) {
        ui_probe("FPORT UI2 role bind: panel=%p weak source button unavailable", panel);
        return false;
    }
    return ui_role_bind_source(b,btn);
}
static bool ui_role_bind_source(UiRolePanel *b,void *btn) {
    void *panel=b->panel;
    void *card = NULL, *pitch = NULL;
    uint32_t pitch_id = 0;
    void *node = btn;
    for (int depth = 0; node && depth < 16; depth++) {
        if (!si_is_widget(node)) break;
        uint32_t vt = ui_vtable_rva(node);
        uint32_t id = si_widget_id(node);
        if (!card && vt == FM24_WIN_UI1_CARD_VT_RVA) card = node;
        if (vt == FM24_WIN_UI1_PITCH_VT_RVA &&
            (id == 0x70697463u || id == 0x666d5032u)) {
            pitch = node;
            pitch_id = id;
            break;
        }
        node = si_parent(node);
    }
    void *owner = card ? rd_ptr((char *)card + 0x1b0) : NULL;
    int32_t card_slot = card ? (int32_t)rd_byte((char *)card + 0x1d2) : -1;
    uint32_t mask = card ? si_widget_id(card) : 0;
    int phase = (pitch_id == 0x666d5032u || (owner && owner == g_ui_oop_tactic))
                    ? 1 : 0;
    if (!pitch_id) pitch_id = phase ? 0x666d5032u : 0x70697463u;
    if (!mask && phase == 1) mask = g_ui_active_oop_mask;
    if (!mask && card) mask = si_widget_id(card);
    if (!mask) {
        ui_probe("FPORT UI2 role bind: panel=%p button=%p card=%p pitch=%p no mask",
                 panel, btn, card, pitch);
        return false;
    }
    int32_t person = -1;
    if (owner && card_slot >= 0 && card_slot < 26)
        person = ui_role_read_i32((char *)owner + 0x1398 + (size_t)card_slot * 4);
    uint32_t uid = 0;
    if (phase == 1) {
        for (int i = 0; i < 11; i++)
            if (g_ui_oop_slots[i].mask == mask && g_ui_oop_slots[i].person_index >= 0 &&
                (!ui_person_idx_ok(person) || person==g_ui_oop_slots[i].person_index)) {
                if (!ui_person_idx_ok(person)) person = g_ui_oop_slots[i].person_index;
                uid = g_ui_oop_slots[i].uid;
                break;
            }
    }
    if (!uid && ui_person_idx_ok(person)) uid = ui_oop_uid_for_person_idx(person);
    if(!g_ui_preview && !ep_loaded && g_ui_fullport_ready && g_ui_left_pitch) ep_attach();
    if (!uid) {
        for (int i = 0; i < g_ui_real_n; i++)
            if (g_ui_real[i].mask == mask) { uid = g_ui_real[i].uid; break; }
    }
    unsigned cb = 0, dms = 0;
    ui_role_cb_dms(pitch, owner, phase, &cb, &dms);
    bool source_changed = (b->button != btn || b->card != card || b->owner != owner || b->person_index != person ||
                           b->pitch_id != pitch_id || b->position_mask != mask ||
                           b->card_slot != card_slot || b->uid != uid ||
                           b->phase != phase ||
                           b->centre_backs != cb || b->dms != dms ||
                           b->menu_count == 0);
    b->button = btn; b->card = card; b->owner = owner; b->pitch_id = pitch_id;
    b->position_mask = mask; b->card_slot = card_slot; b->person_index = person;
    b->uid = uid; b->phase = phase; b->centre_backs = cb; b->dms = dms;
    if (source_changed || b->renders == 0) {
        const char *pn = "";
        memset(b->cells, 0, sizeof b->cells);
        b->menu_count = fm24pro_fp_role_menu_data(
            pitch_id, mask, cb, dms, b->keys, b->names, b->descs,
            b->words, b->role_ids, b->role_masks, b->phases,
            UI_ROLE_MENU_MAX, &pn);
        b->pos_name = pn;
        for (int i = 0; i < b->menu_count; i++) {
            int tc = 0;
            fm24pro_fp_role_text(b->keys[i], NULL, 0, b->traits[i],
                                 b->icons[i], &tc);
            b->trait_counts[i] = tc;
        }
        b->selected_row = -1;
        if (b->menu_count > 0) {
            /* Select before sorting by suitability. Never infer an implicit
             * FM27 choice from a carried-over FM24 role/duty word. */
            Fm24TacticsRoleMenu menu=fm24_tactics_role_menu(pitch_id,mask,cb,dms);
            const Fm24TacticsRoleRecord *saved=g_ui_preview?NULL:ep_menu_record(phase,mask,uid,&menu);
            const Fm27PositionRole *preview=g_ui_preview?ui_preview_role(phase,mask):NULL;
            b->personal=saved && saved->uid;
            b->selected_row=0;
            for(int k=0;k<b->menu_count;k++) {
                if((saved && b->role_ids[k]==saved->role_id && b->role_masks[k]==saved->role_mask) ||
                   (preview && !strcmp(fm27_roles[preview->role_index].key,b->keys[k]))) {
                    b->selected_row=k;
                    break;
                }
            }
            char chosen[64];
            memcpy(chosen,b->keys[b->selected_row],sizeof chosen);
            ui_role_rank(b);
            for (int i=0;i<b->menu_count;i++)
                if (!strcmp(chosen,b->keys[i])) b->selected_row=i;
        }
        b->rendered = false;
        ui_probe("FPORT UI2 role bind: panel=%p btn=%p card=%p pitch=0x%x phase=%d "
                 "mask=0x%x slot=%d person=%d uid=%u cb=%u dms=%u pos=%s roles=%d "
                 "selected=%d",
                 panel, btn, card, pitch_id, phase, mask, (int)card_slot,
                 (int)person, uid, cb, dms, pn, b->menu_count, b->selected_row);
    }
    return b->menu_count > 0;
}

static void *ui_role_cell_create(void *table, int row) {
    uintptr_t img = (uintptr_t)g_st.img.image;
    UiRoleRecord rec = {0, 0, 0};
    UiFullValue sv;
    ui_role_val_str(&sv, "tactics/fmpro role row");
    ((UiRoleRecInitKvFn)(img + FM24_WIN_REC_INIT_KV_RVA))(&rec, 0x66696c65u /* file */, &sv);
    ui_role_val_dtor(&sv);
    void *factory = (void *)(img + FM24_WIN_TABLE_FACTORY_RVA);
    void *cell = ((UiRoleCellFn)(img + FM24_WIN_TABLE_CELL_RVA))(
        table, 1, row, factory, &rec);
    ((UiRoleRecDestroyFn)(img + FM24_WIN_REC_DESTROY_RVA))(&rec);
    return cell;
}
static bool ui_role_row_set_bool(void *table, int row, uint32_t key, bool b) {
    if (!ui_role_api_check() || !table) return false;
    UiFullValue v; ui_role_val_bool(&v, b);
    bool ok = ((UiRoleRowSetFn)((uintptr_t)g_st.img.image + FM24_WIN_TABLE_ROWSET_RVA))(
        table, row, key, &v);
    ui_role_val_dtor(&v);
    return ok;
}
static bool ui_role_row_set_u64(void *table, int row, uint32_t key, uint64_t n) {
    if (!ui_role_api_check() || !table) return false;
    UiFullValue v; ui_role_val_u64(&v, n);
    bool ok = ((UiRoleRowSetFn)((uintptr_t)g_st.img.image + FM24_WIN_TABLE_ROWSET_RVA))(
        table, row, key, &v);
    ui_role_val_dtor(&v);
    return ok;
}
#include "fm24pro_native.inc"
#include "fm24pro_depth.inc"
#include "fm24pro_dial.inc"
#include "fm24pro_badges.inc"
static bool ui_role_render(UiRolePanel *b) {
    if (!b || !b->valid || !si_is_widget(b->panel) || !ui_role_api_check()) return false;
    if (InterlockedCompareExchange(&g_ui_drive_suppressed, 0, 0) != 0) return false;
    void *panel = b->panel;
    void *table=ui_desc(panel,TAG4("rltb"));
    if (!ui_exact(table,0x5818778) || !ui_link(table,0x6e8) || !ui_desc(panel,TAG4("fmRL"))) {
        static unsigned misses;
        if (misses++<10) ui_probe("FPORT bind UI2 waiting id=%08x table_vt=%x fmRL=%d",
                               si_widget_id(panel),ui_vtable_rva(table),!!ui_desc(panel,TAG4("fmRL")));
        return false;
    }
    bool initial=!b->rendered || table!=b->table;
    b->table=table;
    if (initial) {
        int width=b->phase ? 780:1000;
        ui_role_set_int(panel,TAG4("widt"),width);
        ui_role_set_int(ui_desc(panel,TAG4("fmPS")),TAG4("widt"),width-320);
        ui_role_set_str(ui_desc(panel,TAG4("deWI")),TAG4("text"),"位置");
        ui_role_set_str(ui_desc(panel,TAG4("peWI")),TAG4("text"),"个人");
        ui_role_set_bool(ui_desc(panel,TAG4("clBX")),TAG4("stat"),false);
    }
    ui_hide(ui_desc(panel,TAG4("dutC")),true);
    ui_hide(si_parent(ui_desc(panel,TAG4("PIco"))),true);
    ui_hide(ui_desc(panel,TAG4("fmPB")),false);
    ui_hide(ui_desc(panel,TAG4("fmRL")),false);
    ui_hide(ui_desc(panel,TAG4("RlCn")),false);
    ui_hide(table,false);
    ui_role_set_str(ui_desc(panel,TAG4("INds")),TAG4("text"),"");

    unsigned created=0,filled=0,stars=0,icons=0,expected=0;
    for (int i=0;i<b->menu_count && i<UI_ROLE_MENU_MAX;i++) {
        /* SI adds the header offset for nonnegative rows. Re-read the cell:
         * a successful factory call alone says nothing about the attached row. */
        void *cell=ui_cell(table,1,i);
        if (!ui_desc(cell,TAG4("fmRB"))) {
            ui_role_cell_create(table,i);
            cell=ui_cell(table,1,i);
        }
        if (cell) created|=1u<<i;
        b->cells[i] = cell;
        if (!cell) {
            ui_probe("FPORT UI2 role row %d: cell create failed", i);
            continue;
        }
        void *btn = ui_role_find_desc(cell, 0x666d5242u /* fmRB */, 5);
        void *hl  = ui_role_find_desc(cell, 0x666d5248u /* fmRH */, 5);
        void *txt = ui_role_find_desc(cell, 0x666d5254u /* fmRT */, 5);
        void *str = ui_role_find_desc(cell, 0x666d5352u /* fmSR */, 5);
        b->buttons[i] = btn; b->highlights[i] = hl;
        b->texts[i] = txt; b->stars[i] = str;
        if (btn && txt && ui_role_set_str(txt,TAG4("text"),b->names[i])) filled|=1u<<i;
        ui_hide(cell,false);
        for (int t = 0; t < 2; t++) {
            uint32_t idbox = 0x66524230u + (uint32_t)t; /* fRB0/fRB1 */
            uint32_t idtxt = 0x66525430u + (uint32_t)t; /* fRT0/fRT1 */
            uint32_t idico = 0x66524930u + (uint32_t)t; /* fRI0/fRI1 */
            void *box = ui_role_find_desc(cell, idbox, 5);
            void *tt  = ui_role_find_desc(cell, idtxt, 5);
            void *ic  = ui_role_find_desc(cell, idico, 5);
            bool show = t < b->trait_counts[i] && b->traits[i][t][0];
            if (box) ui_role_set_bool(box, 0x6869646eu, !show);
            if (show) {
                if (tt) ui_role_set_str(tt, 0x74657874u, b->traits[i][t]);
                if (b->icons[i][t][0]) {
                    expected++;
                    if(ic) icons+=ui_role_set_str(ic,TAG4("file"),b->icons[i][t]);
                }
            }
        }
        stars+=ui_stars(str,b->ratings[i]);
        if (hl) ui_role_set_bool(hl, 0x6869646eu, i != b->selected_row);
        if (btn) ui_role_set_bool(btn, 0x64697361u /* disa */, false);
        ui_role_row_set_u64(table, i, 0x69642020u /* id   */, (uint64_t)i);
        ui_role_row_set_bool(table, i, 0x6869646eu /* hidn */, false);
    }
    int total=ui_data_rows(table);
    for (int i=b->menu_count;i<total;i++) ui_role_row_set_bool(table,i,TAG4("hidn"),true);
    int sel=b->selected_row;
    if (sel<0 || sel>=b->menu_count) return false;
    if (initial || b->shown_row!=sel) ui_select(table,sel);
    char header[128];
    if(initial) ui_role_familiarity(b);
    fm24pro_fp_heading(b->pitch_id,b->position_mask,header,sizeof header);
    ui_role_set_str(ui_desc(panel,TAG4("foIN")),TAG4("text"),header);
    bool desc=ui_role_set_str(ui_desc(panel,TAG4("dude")),TAG4("text"),b->descs[sel]);
    ui_role_set_str(ui_desc(panel,TAG4("fmRN")),TAG4("text"),b->names[sel]);
    bool anim=false;
    if (initial || b->shown_row!=sel) b->animation_attempts=0;
    if (!b->animation_attempts || (!b->animation_ready && b->animation_attempts<3)) {
        b->animation_attempts++;
        anim=ui_animation(ui_desc(panel,TAG4("rPAN")),b->keys[sel]);
        b->animation_ready=anim;
        b->shown_row=sel;
    }
    char summary[1024];
    UiOopSlot *slots=b->phase?g_ui_oop_slots:g_ui_ip_slots;
    uint64_t manual=0;
    for (int i=0;i<11;i++)
        if (slots[i].mask==b->position_mask) { manual=slots[i].instructions; break; }
    fm24pro_fp_summary(b->keys[sel],b->position_mask,manual,summary,sizeof summary);
    ui_role_set_str(ui_desc(panel,TAG4("fmPS")),TAG4("text"),summary);
    b->rendered=total>=b->menu_count && filled==((1u<<b->menu_count)-1) && desc;
    b->renders++;
    if (b->renders<=3 || anim || (b->renders%50)==0)
        ui_probe("FPORT UI2 role render: phase=%d mask=%x roles=%d data_rows=%d headers=%d "
                 "created=%x filled=%x stars=%u selected=%d key=%s dude=%d anim_set=%d icons=%u/%u",
                 b->phase,b->position_mask,b->menu_count,total,ui_role_read_i32(AT(table,0x38c)),
                 created,filled,stars,sel,b->keys[sel],desc,b->animation_ready,icons,expected);
    return b->rendered;
}


/* ab9bd0 builds the duties. aba910 builds the stock rows and resets the
 * description. Allow the initial SI setup, then retain only the rows we own.
 * A nested refresh from a layout or property write must not reset them. */
static _Thread_local bool role_setting_up;
static void ui_role_native(void *p,bool build,const void *obj,const void *changed) {
    InterlockedIncrement(&g_inflight);
    bool active=!g_stopping && g_ui_fullport_ready && !g_ui_drive_suppressed;
    UiRolePanel *b=active?ui_role_panel_slot(p,false):NULL;
    bool own=b && b->rendered && ui_exact(b->table,0x5818778) && b->menu_count &&
             ui_cell(b->table,1,0)==b->cells[0] && b->cells[0] && si_is_widget(b->buttons[0]);
    bool outer=!role_setting_up;
    role_setting_up=true;
    if (!own) {
        if (build) FN(0xab9bd0,SiDestroy)(p);
        else FN(0xaba910,void (*)(void *,const void *,const void *))(p,obj,changed);
    }
    if (outer && active && !g_ui_busy && ui_exact(p,0x5763538) &&
        InterlockedCompareExchange(&g_ui_busy,1,0)==0) {
        b=ui_role_panel_slot(p,true);
        if (b && ui_role_panel_bind(b)) {
            if (!own) b->rendered=false;
            ui_role_render(b);
        }
        InterlockedExchange(&g_ui_busy,0);
    }
    role_setting_up=!outer;
    InterlockedDecrement(&g_inflight);
}
static void ui_role_build(void *p) { ui_role_native(p,true,NULL,NULL); }
static void ui_role_refresh(void *p,const void *obj,const void *changed) {
    ui_role_native(p,false,obj,changed);
}
static bool ui_role_instructions(UiOopSlot *s,UiRolePanel *b,int row,const Fm24PiSelection *edit,
                                 const Fm24TacticsRoleMenu *menu) {
    const Fm27PositionRole *r=fm24_tactics_role_find(menu,b->role_ids[row],b->role_masks[row]);
    Fm24TacticsRoleStore *store=ep_edit_store();
    if(!r || !store || (edit && r!=edit->role)) return false;
    Fm24TacticsRoleRecord key=ep_pi_key(b->phase,b->position_mask,b->personal?b->uid:0);
    Fm24PiSelection saved=ep_pi_recall(store,key,menu,r);
    s->instructions=saved.instructions;
    s->marking_target=saved.marking_target;
    if(edit && r==edit->role) {
        s->instructions=edit->instructions;
        s->marking_target=edit->marking_target;
    }
    s->instructions &= fm24_tactics_instruction_choices(&r->instructions) & fm24_pi_phase_options(b->phase);
    if(!(s->instructions & FM24_PI_MARK_MASK)) s->marking_target=0;
    return true;
}
static bool ui_role_commit(UiRolePanel *b, int row,const Fm24PiSelection *edit) {
    if (g_ui_preview || !b || !b->valid || row < 0 || row >= b->menu_count ||
        !b->owner || !ui_exact(b->card,FM24_WIN_CARD_VT_RVA) || ui_link(b->card,0x1b0)!=b->owner ||
        si_widget_id(b->card)!=b->position_mask || rd_byte(AT(b->card,0x1d2))!=b->card_slot ||
        b->owner!=(b->phase?g_ui_oop_tactic:g_ui_oop_source) ||
        (g_ui_oop_kind==2 && !ui_mm_ready()) ||
        (b->card_slot>=0 && b->card_slot<UI_OOP_ENTRIES &&
         ui_role_read_i32(AT(b->owner,0x1398+4*b->card_slot))!=b->person_index)) return false;
    if(!ep_attach() || !ep_loaded || (b->personal && !b->uid)) return false;
    if(!g_ui_oop_persist_loaded && g_ui_oop_slots_ready) ui_fullport_after_table_sync(false);
    Fm24TacticsRoleMenu menu=fm24_tactics_role_menu(b->pitch_id,b->position_mask,b->centre_backs,b->dms);
    uint64_t word = b->words[row];
    uint32_t role_code = 0, duty_code = 0;
    uint64_t w2 = 0;
    if (fm24pro_fp_role_codes(b->keys[row], b->position_mask,
                              &role_code, &duty_code, &w2) && w2)
        word = w2;
    if (!word) {
        ui_probe("FPORT UI2 role SELECT row=%d key=%s word=0 (safe skip)",
                 row, b->keys[row]);
        return false;
    }
    if (b->phase == 1) {
        if (!g_ui_oop_slots_ready && g_ui_oop_tactic)
            ui_oop_sync_table_from_cards();
        int target = -1;
        for (int i = 0; i < 11; i++)
            if (g_ui_oop_slots[i].mask == b->position_mask) { target = i; break; }
        if (target < 0 && b->uid)
            for (int i = 0; i < 11; i++)
                if (g_ui_oop_slots[i].uid == b->uid) { target = i; break; }
        if (target < 0 && ui_person_idx_ok(b->person_index))
            for (int i = 0; i < 11; i++)
                if (g_ui_oop_slots[i].person_index == b->person_index) { target = i; break; }
        if (target < 0 || !g_ui_oop_slots_ready) {
            ui_probe("FPORT UI2 role SELECT OOP target missing mask=0x%x uid=%u "
                     "slot=%d key=%s (safe skip)",
                     b->position_mask, b->uid, (int)b->card_slot, b->keys[row]);
            return false;
        }
        UiOopSlot staged=g_ui_oop_slots[target],*s=&staged;
        if(!ui_role_instructions(s,b,row,edit,&menu)) return false;
        s->role_word = word;
        s->role_id = b->role_ids[row];
        s->role_mask = b->role_masks[row];
        s->role_code = role_code;
        s->duty_code = duty_code;
        s->role_explicit = 1;
        snprintf(s->role_key, sizeof s->role_key, "%s", b->keys[row]);
        if(!ep_commit(s,1,b->personal?b->uid:0,&menu)) return false;
        g_ui_oop_slots[target]=staged;
        if(g_ui_oop_kind!=2) { g_ui_oop_persist_dirty=true; ui_fullport_persist_save(); }
        ui_probe("FPORT UI2 role SELECT OOP slot=%d mask=0x%x uid=%u role=%s "
                 "name=%s word=0x%llx role_code=%u duty_code=%u explicit=1",
                 target, s->mask, s->uid, s->role_key, b->names[row],
                 (unsigned long long)word, role_code, duty_code);
    } else {
        int target = -1;
        for (int i = 0; i < 11; i++)
            if (g_ui_ip_slots[i].mask == b->position_mask) { target = i; break; }
        if (target < 0 && b->uid)
            for (int i = 0; i < 11; i++)
                if (g_ui_ip_slots[i].uid == b->uid) { target = i; break; }
        if (target < 0)
            for (int i = 0; i < 11; i++)
                if (!g_ui_ip_slots[i].mask && !g_ui_ip_slots[i].uid) { target = i; break; }
        /* A shape change can use all eleven display cells. The complete
         * per-position history remains in the store. */
        if (target < 0) target=b->card_slot>=0 && b->card_slot<11?b->card_slot:0;
        UiOopSlot staged=g_ui_ip_slots[target],*s=&staged;
        s->mask = b->position_mask;
        s->uid = b->uid;
        s->person_index = b->person_index;
        s->card_slot = b->card_slot;
        if(!ui_role_instructions(s,b,row,edit,&menu)) return false;
        s->role_word = word;
        s->role_id = b->role_ids[row];
        s->role_mask = b->role_masks[row];
        s->role_code = role_code;
        s->duty_code = duty_code;
        s->role_explicit = 1;
        snprintf(s->role_key, sizeof s->role_key, "%s", b->keys[row]);
        if(!ep_commit(s,0,b->personal?b->uid:0,&menu)) return false;
        g_ui_ip_slots[target]=staged;
        g_ui_ip_slots_ready = true;
        for (int i = 0; i < g_ui_real_n; i++)
            if (g_ui_real[i].mask == b->position_mask) {
                g_ui_real[i].role_word = word;
                break;
            }
        ui_probe("FPORT UI2 role SELECT IP slot=%d mask=0x%x uid=%u role=%s "
                 "name=%s word=0x%llx role_code=%u duty_code=%u explicit=1",
                 target, b->position_mask, b->uid, b->keys[row], b->names[row],
                 (unsigned long long)word, role_code, duty_code);
    }
    b->selected_row = row;
    ui_role_relayout(b->phase?g_ui_right_pitch:g_ui_left_pitch);
    if(b->panel) ui_role_render(b);
    return true;
}

static bool ui_role_apply_row(UiRolePanel *b,int row) {
    return ui_role_commit(b,row,NULL);
}
static void *ui_role_event_sender(void *data);
#include "fm24pro_views.inc"
#include "fm24pro_focus.inc"
#include "fm24pro_cards.inc"
#include "fm24pro_dialog.inc"

static void *ui_role_event_sender(void *data) {
    if (!data || !is_readable(data, 0x38)) return NULL;
    void *src = rd_ptr((char *)data + 0x20);
    if (src && si_is_widget(src)) return src;
    return NULL;
}

static bool ui_role_panel_event(void *self, uint32_t fourcc, void *data,
                                Fm24Ui1Handler orig) {
    InterlockedIncrement(&g_inflight);
    if (!ui_is_teardown_event(fourcc)) {
        InterlockedExchange(&g_ui_role_panel_seen, 1);
        g_ui_role_last_panel_ms = GetTickCount64();
    }
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0) {
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    if (ui_is_teardown_event(fourcc)) {
        ui_role_panel_clear(self);
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    if (InterlockedCompareExchange(&g_ui_drive_suppressed, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_ui_busy, 0, 0) != 0) {
        if (fourcc == 0x65767372u || fourcc == 0x65735244u ||
            fourcc == 0x6448764fu || fourcc == 0x6974656du ||
            fourcc == 0x6d736578u || fourcc == 0x6d736577u ||
            fourcc == 0x744d4f63u) {
            InterlockedDecrement(&g_inflight);
            return true;
        }
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    bool handled = false, result = false;
    if (InterlockedCompareExchange(&g_ui_busy, 1, 0) == 0) {
        if (!g_ui_fullport_ready) ui_fullport_init();
        UiRolePanel *b = ui_role_panel_slot(self, false);
        char tag[5] = { (char)(fourcc >> 24), (char)(fourcc >> 16),
                        (char)(fourcc >> 8), (char)fourcc, 0 };
        if (b && fourcc==TAG4("poTO")) {
            void *sender=ui_role_event_sender(data);
            uint32_t id=si_is_widget(sender)?si_widget_id(sender):0;
            uint64_t mode=0;
            if(id==TAG4("peWI") || id==TAG4("deWI")) b->personal=id==TAG4("peWI") && b->uid;
            else if(ui_full_record_u64(data,TAG4("mode"),&mode)) b->personal=mode && b->uid;
            ui_probe("FPORT ROLE scope personal=%d uid=%u",b->personal,b->uid);
        }
        if (g_ui_preview && (fourcc==TAG4("shPI") || fourcc==TAG4("fmRS"))) {
            handled=result=true;
        } else if (fourcc==TAG4("shPI") && g_ui_left_pitch && g_ui_right_pitch && g_ui_oop_tactic) {
            if(!b) {
                b=ui_role_panel_slot(self,true);
                if(b && !ui_role_panel_bind(b)) b=NULL;
            }
            handled=true;
            result=pi_open(b);
        } else if (fourcc == 0x666d5253u /* fmRS: custom row button choose */) {
            void *src = ui_role_event_sender(data);
            int row = -1;
            if (b) {
                for (int i = 0; i < b->menu_count; i++)
                    if (b->buttons[i] && (b->buttons[i] == src ||
                        (src && ui_widget_is_ancestor(b->buttons[i], src)))) {
                        row = i;
                        break;
                    }
                if (row < 0 && data && is_readable(data, 0x38)) {
                    static const int offs[4] = { 0x18, 0x20, 0x28, 0x30 };
                    for (int oi = 0; oi < 4 && row < 0; oi++) {
                        void *cand = rd_ptr((char *)data + offs[oi]);
                        if (!cand || !si_is_widget(cand)) continue;
                        for (int i = 0; i < b->menu_count; i++) {
                            if (!b->buttons[i]) continue;
                            if (b->buttons[i] == cand || b->cells[i] == cand ||
                                ui_widget_is_ancestor(b->buttons[i], cand)) {
                                row = i;
                                src = cand;
                                break;
                            }
                        }
                    }
                }
            }
            ui_probe("FPORT UI2 role choose event panel=%p data=%p src=%p row=%d", self, data, src, row);
            if (b && row >= 0) ui_role_apply_row(b, row);
            handled = true; result = true;
        } else if (fourcc == 0x666d5044u /* fmPD: reset */) {
            if (b && b->menu_count > 0) ui_role_apply_row(b, 0);
            ui_probe("FPORT UI2 role reset event panel=%p", self);
            handled = true; result = true;
        } else if (fourcc == 0x65767372u /* evsr */ ||
                   fourcc == 0x65735244u /* esRD */ ||
                   fourcc == 0x6448764fu /* dHvO */ ||
                   fourcc == 0x6974656du /* item */ ||
                   fourcc == 0x6d736578u /* msex */ ||
                   fourcc == 0x6d736577u /* msew */ ||
                   fourcc == 0x744d4f63u /* tMOc */) {
            /* Suppress stock role-list rebuild/replace; re-render on real stock list events,
             * skip high-frequency mouse-hover events (msex/msew/tMOc) once rendered. */
            bool is_hover = (fourcc == 0x6d736578u || fourcc == 0x6d736577u ||
                             fourcc == 0x744d4f63u);
            if (self && si_is_widget(self)) {
                if (!b) b = ui_role_panel_slot(self, true);
                if (b && ui_role_panel_bind(b) && (!b->rendered || !is_hover))
                    ui_role_render(b);
            }
            handled = true; result = true;
        } else {
            result = orig(self, fourcc, data);
            if (self && si_is_widget(self)) {
                bool must_render = (fourcc == TAG4("new ") || fourcc == 0x7368776eu /* shwn */ ||
                                    fourcc == 0x73687770u /* shwp */ ||
                                    fourcc == 0x65747570u /* etup */);
                bool first_only  = (fourcc == TAG4("poly") || fourcc == 0x696e6974u /* init */ ||
                                    fourcc == 0x6c61796fu /* layo */);
                if (must_render || first_only) {
                    if (!b) b = ui_role_panel_slot(self, true);
                    if (b && ui_role_panel_bind(b)) {
                        void *table=ui_desc(self,TAG4("rltb"));
                        bool replaced=table!=b->table || !ui_exact(table,0x5818778);
                        for (int i=0;!replaced && i<b->menu_count;i++)
                            replaced=ui_cell(table,1,i)!=b->cells[i];
                        if (replaced) b->rendered=false;
                        if (must_render || !b->rendered ||
                            (!b->animation_ready && b->animation_attempts<3)) ui_role_render(b);
                    }
                }
            }
            handled = true;
        }
        InterlockedExchange(&g_ui_busy, 0);
    }
    if (!handled) result = orig(self, fourcc, data);
    InterlockedDecrement(&g_inflight);
    return result;
}

static bool ui_role_mini_event(void *self, uint32_t fourcc, void *data,
                               Fm24Ui1Handler orig) {
    InterlockedIncrement(&g_inflight);
    if (InterlockedCompareExchange(&g_stopping, 0, 0) != 0 ||
        ui_is_teardown_event(fourcc) ||
        InterlockedCompareExchange(&g_ui_drive_suppressed, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_ui_busy, 0, 0) != 0) {
        bool r = orig(self, fourcc, data);
        InterlockedDecrement(&g_inflight);
        return r;
    }
    bool is_click = (fourcc == 0x636c6963u /* clic */ || fourcc == 0x64636c63u /* dclc */);
    bool click_on_right = false;
    if (is_click && self && si_is_widget(self)) {
        void *card = NULL, *pitch = NULL;
        void *node = si_parent(self);
        for (int d = 0; node && d < 10; d++) {
            if (!si_is_widget(node)) break;
            if (ui_vtable_rva(node) == FM24_WIN_UI1_CARD_VT_RVA) {
                card = node;
                break;
            }
            node = si_parent(node);
        }
        if (card) {
            void *pn = si_parent(card);
            for (int d = 0; pn && d < 8; d++) {
                if (!si_is_widget(pn)) break;
                uint32_t id = si_widget_id(pn);
                if (ui_vtable_rva(pn) == FM24_WIN_UI1_PITCH_VT_RVA &&
                    (id == 0x666d5032u || id == 0x70697463u)) {
                    pitch = pn;
                    break;
                }
                pn = si_parent(pn);
            }
            void *owner = is_readable((char *)card + 0x1b8, 8)
                              ? rd_ptr((char *)card + 0x1b0) : NULL;
            uint32_t mask = si_widget_id(card);
            int32_t slot = (int32_t)rd_byte((char *)card + 0x1d2);
            bool right = (owner && owner == g_ui_oop_tactic) ||
                         (pitch && si_widget_id(pitch) == 0x666d5032u);
            click_on_right = right;
            if (mask && right) {
                g_ui_active_oop_mask = mask;
                g_ui_active_ip_mask = 0;
            } else if (mask) {
                g_ui_active_ip_mask = mask;
                g_ui_active_oop_mask = 0;
            }
            ui_probe("FPORT UI2 mini click self=%p card=%p mask=0x%x slot=%d "
                     "owner=%p right=%d state7bc=0x%x",
                     self, card, mask, (int)slot,
                     owner, right ? 1 : 0,
                     is_readable((char *)self + 0x7c0, 8) ? (unsigned)rd_byte((char *)self + 0x7bc) : 0u);
        }
        InterlockedExchange(&g_ui_role_panel_seen, 0);
    }
    bool r = orig(self, fourcc, data);
    bool panel_opened = (InterlockedCompareExchange(&g_ui_role_panel_seen, 0, 0) != 0);
    bool need_force = is_click && self && si_is_widget(self) && !panel_opened &&
                      (click_on_right ||
                       (r && is_readable((char *)self + 0x7c0, 8) &&
                        rd_byte((char *)self + 0x7bc) != 0xff));
    if (need_force &&
        ui_full_rva_prologue_ok(FM24_WIN_UI1_MINI_BASE_HANDLER_RVA, kUiMiniBasePrologue, 20)) {
        /* Force-route through the popup base handler whenever right OOP click
         * or populated mini button did not open role_duty_selector_panel. */
        typedef bool (*MiniBaseFn)(void *, uint32_t, void *);
        InterlockedExchange(&g_ui_role_panel_seen, 0);
        ui_role_mini_ensure_config(self);
        bool base_r = ((MiniBaseFn)((uintptr_t)g_st.img.image +
                                    FM24_WIN_UI1_MINI_BASE_HANDLER_RVA))(
            self, fourcc, data);
        ui_probe("FPORT UI2 mini click forced popup right=%d base=%d panel_seen=%d",
                 click_on_right ? 1 : 0, base_r ? 1 : 0,
                 InterlockedCompareExchange(&g_ui_role_panel_seen, 0, 0) != 0 ? 1 : 0);
    }
    InterlockedDecrement(&g_inflight);
    return r;
}

#include "fm24pro_match.inc"
#include "fm24pro_coordination.inc"
#include "fm24pro_actions.inc"
static bool ui_pitch_bind_tactic_call(void *right, void *tactic, const char *what) {
    if (!right || !tactic) return false;
    uintptr_t img = (uintptr_t)g_st.img.image;
    uintptr_t fn = img + FM24_WIN_PITCH_BIND_TACTIC_RVA;
    static const uint8_t prologue[7] = { 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x40 };
    if (!ui_rva_prologue_ok(FM24_WIN_PITCH_BIND_TACTIC_RVA, prologue, sizeof prologue)) {
        ui_probe("UIH native_bind: 0x%x prologue mismatch - skip",
                 (unsigned)FM24_WIN_PITCH_BIND_TACTIC_RVA);
        return false;
    }
    typedef void (*BindTacticFn)(void *, void **, void *);
    void *arg = tactic;
    ui_probe("UIH native_bind: [%s] calling 0x%x right=%p tactic=%p",
             what, (unsigned)FM24_WIN_PITCH_BIND_TACTIC_RVA, right, tactic);
    ((BindTacticFn)fn)(right, &arg, NULL);
    void *after = ui_pitch_tactic_raw(right);
    bool bound = (after == tactic);
    ui_probe("UIH native_bind: [%s] after=%p bound=%d", what, after, bound ? 1 : 0);
    return bound;
}
#include "fm24pro_staff.inc"
#include "fm24pro_inmatch.inc"
static void ui_clear_page_depth(void) { memset(ui_depth,0,sizeof ui_depth); }
static bool primary_lock(PePtr t);
#include "fm24pro_opposition.inc"
#include "fm24pro_career.inc"
#include "fm24pro_planner.inc"
#include "fm24pro_primary.inc"
#include "fm24pro_career_board.inc"
#include "fm24pro_detached.inc"
#include "fm24pro_growth.inc"
#include "fm24pro_promises.inc"
#include "fm24pro_lifecycle.inc"
static void fm24_ui_win_bind_native(void) {
    if (!g_ui_right_pitch) return;
    if (!ui_pitch_known(g_ui_right_pitch)) {
        ui_probe("UIH native_bind: right pitch vtable unknown (vt_rva=0x%x) - skip",
                 ui_vtable_rva(g_ui_right_pitch));
        return;
    }
    if (!fm24_ui_native_bind_enabled()) {
        ui_probe("UIH native_bind: disabled/failed (render=%d)",
                 fm24_ui_render_enabled() ? 1 : 0);
        return;
    }
    void *left = ui_pitch_tactic_raw(g_ui_left_pitch);
    if(left && left==g_ui_oop_tactic) return;
    if(left) {
        if(!g_ui_fullport_ready) ui_fullport_init();
        if(atomic_load(&career_loading)) return;
        career_sync();
    }
    void *cur  = ui_pitch_tactic_raw(g_ui_right_pitch);
    bool detach = fm24_env_false("FM24PRO_UI_DETACHED_TACTIC", true);
    if (!detach) {
        if (!left) {
            ui_probe("UIH native_bind: left pitch %p has no readable tactic - skip",
                     g_ui_left_pitch);
            return;
        }
        if (cur == left) {
            g_ui_right_native_bound = true;
            g_ui_right_native_bound_pitch = g_ui_right_pitch;
            ui_probe("UIH native_bind: legacy same-tactic already bound tactic=%p", cur);
            return;
        }
        if (ui_pitch_bind_tactic_call(g_ui_right_pitch, left, "legacy_same_tactic")) {
            g_ui_right_native_bound = true;
            g_ui_right_native_bound_pitch = g_ui_right_pitch;
        } else {
            g_ui_right_native_bound = false;
            g_ui_right_native_bound_pitch = NULL;
        }
        return;
    }
    if (!left) {
        ui_probe("UIH native_bind: left pitch %p has no readable tactic - skip "
                 "(copy=%p right_tactic=%p)", g_ui_left_pitch, g_ui_oop_tactic, cur);
        return;
    }
    if(ui_opposition_route(left,cur)) return;
    if (!g_ui_oop_tactic) {
        void *copy = ui_oop_create_copy(left);
        if (!copy) {
            ui_probe("UIH native_bind: detached copy creation FAILED left=%p vt_rva=0x%x; "
                     "right pitch NOT bound to left (decoupling preserved)",
                     left, ui_tactic_vt_rva(left));
            if (fm24_env_true("FM24PRO_UI_SAME_TACTIC_FALLBACK")) {
                if (ui_pitch_bind_tactic_call(g_ui_right_pitch, left,
                                              "explicit_same_tactic_fallback")) {
                    g_ui_right_native_bound = true;
                    g_ui_right_native_bound_pitch = g_ui_right_pitch;
                }
            }
            return;
        }
        g_ui_oop_tactic = copy;
        g_ui_oop_source = left;
        g_ui_oop_persist_loaded=false;
        memset(&career_xi,0,sizeof career_xi);
        memset(g_ui_oop_slots, 0, sizeof g_ui_oop_slots);
        g_ui_oop_slots_ready = false;
        g_ui_oop_prev_valid = ui_read_formation_entries(left, g_ui_oop_prev_left);
        bool ok_starters = ui_read_formation_entries(copy, g_ui_oop_starters);
        char lb[512], rb[512];
        ui_fmt_formation(lb, sizeof lb, g_ui_oop_prev_left);
        ui_fmt_formation(rb, sizeof rb, g_ui_oop_starters);
        ui_probe("UIH oop_detach: INITIAL source=%p copy=%p kind=%u starters_ok=%d "
                 "left_starters=[%s] oop_starters=[%s]",
                 left, copy, (unsigned)g_ui_oop_kind, ok_starters ? 1 : 0, lb, rb);
    }
    if(g_ui_oop_kind==1) ui_career_prepare();
    if(g_ui_oop_kind==2 && !g_ui_oop_persist_loaded) ui_mm_prepare();
    if (cur == g_ui_oop_tactic) {
        g_ui_right_native_bound = true;
        g_ui_right_native_bound_pitch = g_ui_right_pitch;
        ui_oop_init_table();
        return;
    }
    const char *what = (cur == left) ? "rebind_detached_from_left"
                                     : (cur ? "rebind_detached_from_other"
                                            : "bind_detached");
    if (ui_pitch_bind_tactic_call(g_ui_right_pitch, g_ui_oop_tactic, what)) {
        g_ui_right_native_bound = true;
        g_ui_right_native_bound_pitch = g_ui_right_pitch;
        ui_probe("UIH oop_detach: BOUND right=%p to independent copy=%p "
                 "(left_tactic=%p copy_vt=0x%x refcount=%u)",
                 g_ui_right_pitch, g_ui_oop_tactic, left,
                 ui_tactic_vt_rva(g_ui_oop_tactic),
                 (unsigned)rd_u32((char *)g_ui_oop_tactic + 0x80));
        ui_oop_init_table();
    } else {
        g_ui_right_native_bound = false;
        g_ui_right_native_bound_pitch = NULL;
    }
}
static void ui_refresh_pitch_cards(void) {
    g_ui_right_cards = NULL;
    g_ui_right_card_count = 0;
    memset(g_ui_right_card_arr, 0, sizeof g_ui_right_card_arr);
    memset(g_ui_card_stpl_ok, 0, sizeof g_ui_card_stpl_ok);
    if (!g_ui_right_pitch) return;
    void *cards = ui_pitch_cards(g_ui_right_pitch);
    if (!cards) return;
    uint32_t n = si_child_count(cards);
    if (n > 32) n = 32;
    g_ui_right_cards = cards;
    g_ui_right_card_count = n;
    for (uint32_t i = 0; i < n; i++)
        g_ui_right_card_arr[i] = si_child_at(cards, i);
    if (cards != g_ui_last_cards_seen || n != g_ui_last_card_count) {
        g_ui_last_cards_seen = cards;
        g_ui_last_card_count = n;
        ui_probe("UIH cards right=%p container=%p count=%u native_bound=%d "
                 "first=%p first_id=0x%x first_vt=0x%x",
                 g_ui_right_pitch, cards, n,
                 g_ui_right_native_bound ? 1 : 0,
                 n ? g_ui_right_card_arr[0] : NULL,
                 n ? si_widget_id(g_ui_right_card_arr[0]) : 0u,
                 n ? ui_vtable_rva(g_ui_right_card_arr[0]) : 0u);
    }
    ui_oop_verify_cards();
}
static bool ui_is_right_card(void *w) {
    if (!w) return false;
    for (uint32_t i = 0; i < g_ui_right_card_count; i++)
        if (g_ui_right_card_arr[i] == w) return true;
    return false;
}
static int ui_right_card_index(void *w) {
    if (!w) return -1;
    for (uint32_t i = 0; i < g_ui_right_card_count; i++)
        if (g_ui_right_card_arr[i] == w) return (int)i;
    return -1;
}
static void fm24_ui_win_prepare(void) {
    if (g_ui_container && !si_is_widget(g_ui_container)) g_ui_container = NULL;
    if (!g_ui_container) fm24_ui_win_locate();
    if (g_ui_container) {
        g_ui_left_pitch = si_find(g_ui_container, FCC('p','i','t','c'));
        g_ui_right_pitch = ui_find_right_pitch_in(g_ui_container);
        if (!g_ui_left_pitch && !g_ui_right_pitch) {
            /* The cached container may belong to a different panel; retry
             * from the latest event widget once. */
            g_ui_container = NULL;
            fm24_ui_win_locate();
            if (g_ui_container) {
                g_ui_left_pitch = si_find(g_ui_container, FCC('p','i','t','c'));
                g_ui_right_pitch = ui_find_right_pitch_in(g_ui_container);
            }
        }
    } else {
        g_ui_left_pitch = NULL;
        g_ui_right_pitch = NULL;
    }
    ui_real_refresh();
    if (g_ui_right_pitch != g_ui_last_probed_right ||
        g_ui_left_pitch != g_ui_last_probed_left) {
        g_ui_last_probed_left = g_ui_left_pitch;
        g_ui_last_probed_right = g_ui_right_pitch;
        ui_probe_pitch("left", g_ui_left_pitch);
        ui_probe_pitch("right", g_ui_right_pitch);
    }
    fm24_ui_win_bind_native();
    ui_refresh_pitch_cards();
    if (g_ui_oop_tactic && g_ui_right_card_count > 0)
        ui_oop_sync_table_from_cards();
    if (g_ui_right_pitch && g_ui_right_native_bound &&
        g_ui_right_card_count == 0) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            ui_probe("UIH native_bind: right pitch bound but cards count=0 - card tree pending");
        }
    }
    g_ui_legacy_cards = !g_ui_right_native_bound;
    if(g_ui_left_pitch) ui_sidebar_after_bind(g_ui_left_pitch);
}
static bool fm24_ui_probe_find_enabled(void) {
    if (fm24_env_true("FM24PRO_UI_PROBE_FIND")) return true;
    return fm24_ui_hook_enabled(); /* safe read-only Find enabled when UI hook flag is on */
}
static bool fm24_ui_win_locate(void) {
    g_ui_container = NULL;
    g_ui_left_pitch = NULL;
    g_ui_right_pitch = NULL;
    if (!fm24_ui_probe_find_enabled()) {
        ui_probe("UIH locate: skipped (FM24PRO_UI_PROBE_FIND off)");
        return false;
    }
    uintptr_t img = (uintptr_t)g_st.img.image;
    void *stub = (void *)(img + 0x6b290u);   /* slot24 leaf NULL stub */
    void *w = g_ui_widget;
    int depth = 0;
    void *best_right = NULL;
    while (w && w != UIW_ROOT && depth < 32) {
        void *fn = si_slotfn(w, SI_SLOT_FIND5);
        if (fn && fn != stub) {
            void *hit_right = ui_find_right_pitch_in(w);
            if (hit_right) {
                void *hit_pitc = si_find(w, FCC('p','i','t','c'));
                if (!best_right) best_right = w;
                if (hit_pitc) {
                    g_ui_container = w;
                    g_ui_left_pitch = hit_pitc;
                    g_ui_right_pitch = hit_right;
                    ui_probe("UIH locate COMMON_CONTAINER=%p depth=%d left=%p right=%p "
                             "(right_id=0x%x)",
                             w, depth, hit_pitc, g_ui_right_pitch,
                             si_widget_id(g_ui_right_pitch));
                    return true;
                }
            }
        }
        /* Never climb into the whole match screen or steal a sibling page. */
        if (ui_vtable_rva(w)==0x5767498) break;
        w = si_parent(w);
        depth++;
    }
    if (best_right) {
        g_ui_container = best_right;
        ui_probe("UIH locate RIGHT_FALLBACK_CONTAINER=%p depth<=%d (pitc not common)",
                 best_right, depth);
        return true;
    }
    static unsigned misses;
    if (++misses<=4 || !(misses%256))
        ui_probe("UIH locate: no container in %d ancestors misses=%u",depth,misses);
    return false;
}

static UiControl uiw_alloc(void *ctrl) {
    if (g_ui_nhandles >= FM24_UI_HANDLES) return 0;
    g_ui_handles[g_ui_nhandles++] = ctrl;
    return (UiControl)g_ui_nhandles;
}
static void *uiw_resolve(UiControl c) {
    if (c < 1 || c > g_ui_nhandles) return NULL;
    return g_ui_handles[c - 1];
}

/* ---- transaction layer (confirmed semantics, mirrors tests/fake.c) ---- */
static bool uiw_begin(void *ctx, uint64_t *rev) {
    (void)ctx; *rev = g_ui_gen; g_ui_active = true;
    ui_probe("UIH begin gen=%llu", (unsigned long long)g_ui_gen);
    return true;
}
static bool uiw_commit(void *ctx, uint64_t rev, const UiChange *ch) {
    (void)ctx;
    if (rev != g_ui_gen) {
        ui_probe("UIH commit STALE rev=%llu gen=%llu",
                 (unsigned long long)rev, (unsigned long long)g_ui_gen);
        return false;
    }
    if (ch->action != UI_DRAW) g_ui_gen++;
    g_ui_active = false;
    ui_probe("UIH commit action=%u gen=%llu", (unsigned)ch->action,
             (unsigned long long)g_ui_gen);
    return true;
}
static void uiw_abort(void *ctx) {
    (void)ctx; g_ui_active = false; ui_probe("UIH abort");
}

/* ---- control operations: real SI vtable calls with safe degradation ----
 * Each resolves the target SI widget (real when a live event cached one and
 * WidgetFind returned a child); a miss degrades to the staged handle and is
 * logged, never crashing. WidgetProperty (slot 16) takes a Value = {ptr,type}
 * (ctor 0x197d250); the exact type byte per property is confirmed live — the
 * log records every attempt so the next round can tune it. */
static UiControl uiw_child(void *ctx, UiControl parent, uint32_t tag) {
    (void)ctx; g_ui_calls++;
    char t[5] = { (char)(tag >> 24), (char)(tag >> 16), (char)(tag >> 8), (char)tag, 0 };
    void *pw = (parent == FM24_UI_ROOT_TOKEN) ? (g_ui_container ? g_ui_container : g_ui_widget) : uiw_resolve(parent);
    void *cw = NULL;
    if (si_is_real(pw)) {
        /* Native card widgets are children of the pitch cards container
         * (PitchCards = vtable+0x1d8 -> 0x9b832a0), not Find-able fcNN IDs.
         * Map board.c's fc01..fc24 to the real card widgets of the right
         * OOP pitch; leave the native left pitch untouched. */
        if ((tag & 0xFFFF0000u) == 0x66630000u &&
            (pw == g_ui_right_pitch || pw == g_ui_left_pitch)) {
            char c1 = (char)((tag >> 8) & 0xff), c2 = (char)(tag & 0xff);
            if (c1 >= '0' && c1 <= '9' && c2 >= '0' && c2 <= '9') {
                int n = (c1 - '0') * 10 + (c2 - '0');
                if (pw == g_ui_right_pitch && n >= 1 &&
                    (uint32_t)n <= g_ui_right_card_count)
                    cw = g_ui_right_card_arr[n - 1];
            }
        }
        if (!cw && fm24_ui_probe_find_enabled()) cw = si_find(pw, tag);
    }
    UiControl c = uiw_alloc(cw);
    if (cw && (tag & 0xFFFF0000u) == 0x66630000u)
        ui_probe("UIH child parent=%u tag=%.4s -> CARD %p (dynamic pitch cards)",
                 (unsigned)parent, t, cw);
    else if (cw)
        ui_probe("UIH child parent=%u tag=%.4s -> REAL %p (Find slot24 hit)",
                 (unsigned)parent, t, cw);
    else
        ui_probe("UIH child parent=%u tag=%.4s -> staged (parent %s, Find/card %s)",
                 (unsigned)parent, t, si_is_real(pw) ? "real" : "absent",
                 si_is_real(pw) ? "miss" : "n/a");
    return c;
}
/* Windows SI Value (16B: storage[0]=descriptor*, storage[1]=payload).
 * Typed constructors (must zero val before calling, then release via dtor 0x197cea0):
 *   bool:   0x197d250(val, uint32_t b)
 *   int32:  0x197d3a0(val, int32_t i)
 *   string: 0x197d540(val, const char *s)  -- allocates refcounted SI string
 *   dtor:   0x197cea0(val)
 * All property writes stay behind FM24PRO_UI_RENDER (default ON when the UI
 * hook is enabled; FM24PRO_UI_WRITE=0 or FM24PRO_UI_RENDER=0 force observe).
 * Native 'stPl' int32 is the verified card player-binding property; 'place'
 * (fmpP absent in fm.exe) still never writes. */
typedef struct { uint64_t storage[2]; } UiwValue;
#define SI_VALUE_CTOR_BOOL_RVA 0x197d250u
#define SI_VALUE_CTOR_INT_RVA  0x197d3a0u
#define SI_VALUE_CTOR_STR_RVA  0x197d540u
#define SI_VALUE_DTOR_RVA      0x197cea0u
static bool fm24_ui_write_enabled(void) {
    return fm24_ui_render_enabled();
}
static bool uiw_set_bool(void *w, uint32_t fourcc, bool b,
                         const char *what, UiControl c) {
    UiwValue val = { { 0, 0 } };
    uintptr_t img = (uintptr_t)g_st.img.image;
    void *ctor = (void *)(img + SI_VALUE_CTOR_BOOL_RVA);
    void *dtor = (void *)(img + SI_VALUE_DTOR_RVA);
    if (!is_readable(ctor, 4) || !is_readable(dtor, 4)) {
        ui_probe("UIH %s ctrl=%u -> bool ctor/dtor unreadable, FAIL", what, (unsigned)c);
        return false;
    }
    ((SiValueCtorBool)ctor)(&val, b ? 1u : 0u);
    if (!val.storage[0] || !is_readable((const void *)(uintptr_t)val.storage[0], 8)) {
        ui_probe("UIH %s ctrl=%u -> bool ctor storage[0]=%p invalid, FAIL",
                 what, (unsigned)c, (void *)(uintptr_t)val.storage[0]);
        return false;
    }
    bool ok = si_setprop(w, fourcc, &val);
    ((SiValueDtor)dtor)(&val);
    ui_probe("UIH %s ctrl=%u -> prop(+0x38) %s (bool %d)",
             what, (unsigned)c, ok ? "OK" : "miss/stub", b ? 1 : 0);
    return ok;
}
static bool uiw_set_str(void *w, uint32_t fourcc, const char *s,
                        const char *what, UiControl c) {
    UiwValue val = { { 0, 0 } };
    uintptr_t img = (uintptr_t)g_st.img.image;
    void *ctor = (void *)(img + SI_VALUE_CTOR_STR_RVA);
    void *dtor = (void *)(img + SI_VALUE_DTOR_RVA);
    if (!is_readable(ctor, 4) || !is_readable(dtor, 4)) {
        ui_probe("UIH %s ctrl=%u -> str ctor/dtor unreadable, FAIL", what, (unsigned)c);
        return false;
    }
    ((SiValueCtorStr)ctor)(&val, s ? s : "");
    if (!val.storage[0] || !is_readable((const void *)(uintptr_t)val.storage[0], 8)) {
        ui_probe("UIH %s ctrl=%u -> str ctor storage[0]=%p invalid, FAIL",
                 what, (unsigned)c, (void *)(uintptr_t)val.storage[0]);
        return false;
    }
    bool ok = si_setprop(w, fourcc, &val);
    ((SiValueDtor)dtor)(&val);
    ui_probe("UIH %s ctrl=%u -> prop(+0x38) %s (str len %u)",
             what, (unsigned)c, ok ? "OK" : "miss/stub",
             (unsigned)(s ? strlen(s) : 0));
    return ok;
}
static bool uiw_set_int(void *w, uint32_t fourcc, int32_t n,
                        const char *what, UiControl c) {
    UiwValue val = { { 0, 0 } };
    uintptr_t img = (uintptr_t)g_st.img.image;
    void *ctor = (void *)(img + SI_VALUE_CTOR_INT_RVA);
    void *dtor = (void *)(img + SI_VALUE_DTOR_RVA);
    if (!is_readable(ctor, 4) || !is_readable(dtor, 4)) {
        ui_probe("UIH %s ctrl=%u -> int ctor/dtor unreadable, FAIL", what, (unsigned)c);
        return false;
    }
    ((SiValueCtorBool)ctor)(&val, (uint32_t)n);
    if (!val.storage[0] || !is_readable((const void *)(uintptr_t)val.storage[0], 8)) {
        ui_probe("UIH %s ctrl=%u -> int ctor storage[0]=%p invalid, FAIL",
                 what, (unsigned)c, (void *)(uintptr_t)val.storage[0]);
        return false;
    }
    bool ok = si_setprop(w, fourcc, &val);
    ((SiValueDtor)dtor)(&val);
    ui_probe("UIH %s ctrl=%u -> prop(+0x38) %s (int %d)",
             what, (unsigned)c, ok ? "OK" : "miss/stub", (int)n);
    return ok;
}
static bool uiw_text(void *ctx, UiControl c, const char *s) {
    (void)ctx; g_ui_calls++;
    void *w = uiw_resolve(c);
    if (!si_is_real(w) || !s) {
        if (s && s[0] && g_ui_card_writes < 64) {
            g_ui_card_writes++;
            ui_probe("UIH text ctrl=%u \"%s\" (staged, no real widget)",
                     (unsigned)c, s);
        }
        return true;                       /* degradation, not a write failure */
    }
    if (w == g_ui_left_pitch)
        return true;                       /* leave native left pitch untouched */
    if (ui_is_right_card(w)) {
        int ci = ui_right_card_index(w);
        if (g_ui_right_native_bound || (ci >= 0 && g_ui_card_stpl_ok[ci])) {
            if (g_ui_card_writes < 32) {
                g_ui_card_writes++;
                ui_probe("UIH text ctrl=%u card -> native-bound, keep native name "
                         "(ignore fallback \"%s\")", (unsigned)c, s);
            }
            return true;
        }
        if (!fm24_ui_write_enabled()) {
            ui_probe("UIH text ctrl=%u card -> OBSERVE (render off) \"%s\"",
                     (unsigned)c, s);
            return true;
        }
        /* Fallback when native binding is off/failed: set the card's nested
         * 'name' text widget (template widgets/player selection button tactics). */
        void *nw = si_find(w, FCC('n','a','m','e'));
        if (!nw) {
            ui_probe("UIH text ctrl=%u card -> no nested 'name' widget, skip",
                     (unsigned)c);
            return true;
        }
        return uiw_set_str(nw, FCC('t','e','x','t'), s, "card.name", c);
    }
    if (!fm24_ui_write_enabled()) {
        ui_probe("UIH text ctrl=%u -> OBSERVE (render off) \"%s\"",
                 (unsigned)c, s);
        return true;
    }
    return uiw_set_str(w, FCC('t','e','x','t'), s, "text", c);
}
static bool uiw_hint(void *ctx, UiControl c, const char *s) {
    (void)ctx; g_ui_calls++;
    void *w = uiw_resolve(c);
    if (!si_is_real(w) || !s) {
        ui_probe("UIH hint ctrl=%u (len %u, staged)",
                 (unsigned)c, (unsigned)(s ? strlen(s) : 0));
        return true;
    }
    if (!fm24_ui_write_enabled()) {
        ui_probe("UIH hint ctrl=%u -> OBSERVE (render off)", (unsigned)c);
        return true;
    }
    return uiw_set_str(w, FCC('h','i','n','t'), s, "hint", c);
}
static bool uiw_visible(void *ctx, UiControl c, bool v) {
    (void)ctx; g_ui_calls++;
    void *w = uiw_resolve(c);
    if (!si_is_real(w)) {
        if (v && g_ui_card_writes < 64) {
            g_ui_card_writes++;
            ui_probe("UIH visible ctrl=%u -> %d (staged)", (unsigned)c, v ? 1 : 0);
        }
        return true;
    }
    if (w == g_ui_left_pitch) {
        if (g_ui_card_writes < 64) {
            g_ui_card_writes++;
            ui_probe("UIH visible ctrl=%u -> %d (left native pitch untouched)",
                     (unsigned)c, v ? 1 : 0);
        }
        return true;
    }
    if (g_ui_right_native_bound &&
        (ui_is_right_card(w) || w == g_ui_right_pitch)) {
        /* Native pitch/cards are already laid out and shown by the game;
         * don't hide them through board.c's sparse cell mapping. */
        if (g_ui_card_writes < 64) {
            g_ui_card_writes++;
            ui_probe("UIH visible ctrl=%u -> %d (native-bound pitch/card, keep native)",
                     (unsigned)c, v ? 1 : 0);
        }
        return true;
    }
    if (!fm24_ui_write_enabled()) {
        ui_probe("UIH visible ctrl=%u -> %d OBSERVE (render off)",
                 (unsigned)c, v ? 1 : 0);
        return true;
    }
    (void)uiw_set_bool(w, FCC('h','i','d','n'), !v, "visible", c);
    return true; /* property miss must not abort board.c render */
}
static bool uiw_place(void *ctx, UiControl c, int x, int y) {
    (void)ctx; g_ui_calls++;
    void *w = uiw_resolve(c);
    if (g_ui_calls < 128 || !g_ui_right_native_bound)
        ui_probe("UIH place ctrl=%u (%d,%d) -> SKIP (native pitch layout / fmpP absent, %s)",
                 (unsigned)c, x, y, si_is_real(w) ? "real" : "staged");
    return true;
}
static bool uiw_bind_person(void *ctx, UiControl c, uint32_t person) {
    (void)ctx; g_ui_calls++;
    void *w = uiw_resolve(c);
    if (!person) return true;                 /* empty formation cell */
    if (!si_is_real(w) || !ui_is_right_card(w)) {
        if (g_ui_card_writes < 64) {
            g_ui_card_writes++;
            ui_probe("UIH bind_person ctrl=%u person=%u -> SKIP (non-card/staged %s)",
                     (unsigned)c, (unsigned)person,
                     si_is_real(w) ? "real" : "staged");
        }
        return true;
    }
    UiRealSlot *slot = NULL;
    for (int i = 0; i < g_ui_real_n; i++)
        if (g_ui_real[i].person_index == (int32_t)person) {
            slot = &g_ui_real[i]; break;
        }
    if (!slot) {
        ui_probe("UIH bind_person ctrl=%u idx=%u -> unknown real person index, skip",
                 (unsigned)c, (unsigned)person);
        return true;
    }
    if (g_ui_right_native_bound) {
        if (g_ui_card_writes < 32) {
            g_ui_card_writes++;
            ui_probe("UIH bind_person ctrl=%u idx=%u uid=%u -> native pitch "
                     "already bound, keep native card", (unsigned)c, (unsigned)person,
                     (unsigned)slot->uid);
        }
        return true;
    }
    if (!fm24_ui_write_enabled()) {
        ui_probe("UIH bind_person ctrl=%u idx=%u -> OBSERVE (render off)",
                 (unsigned)c, (unsigned)person);
        return true;
    }
    /* Native card property 'stPl' (card property setter 0x779540 -> int index
     * -> 0x23d3580 -> objt record) binds the real player, name and kit. */
    int ci = ui_right_card_index(w);
    if (uiw_set_int(w, FCC('s','t','P','l'), (int32_t)person, "stPl", c) &&
        ci >= 0 && ci < 32)
        g_ui_card_stpl_ok[ci] = true;
    return true;
}
static bool uiw_stars(void *ctx, UiControl c, UiStars v) {
    (void)ctx; g_ui_calls++;
    ui_probe("UIH stars ctrl=%u low=%u high=%u score=%u", (unsigned)c,
             (unsigned)v.low, (unsigned)v.high, (unsigned)v.score);
    return true;
}
static bool uiw_menu_reset(void *ctx, UiControl c) {
    (void)ctx; g_ui_calls++;
    ui_probe("UIH menu_reset ctrl=%u", (unsigned)c);
    return true;
}
static bool uiw_menu_add(void *ctx, UiControl c, unsigned n, const char *key,
                         const char *title, const char *desc, bool checked) {
    (void)ctx; g_ui_calls++;
    ui_probe("UIH menu_add ctrl=%u row=%u key=%s checked=%d",
             (unsigned)c, n, key ? key : "", checked ? 1 : 0);
    return true;
}

/* ---- engine data: real team XI + player identity ---- */
static bool uiw_slot(void *ctx, unsigned phase, unsigned i, UiSlot *out) {
    (void)ctx; g_ui_calls++;
    if (phase > 1 || i < 1 || i > UI_CELLS) return false;
    if (!g_ui_cell_data_ok) ui_real_refresh();
    int c = (int)i - 1;
    uint8_t ps = g_ui_cell_person_slot[c];
    uint32_t person = 0;
    char role[64] = { 0 };
    if (ps >= 1 && ps <= g_ui_real_n) {
        UiRealSlot *s = &g_ui_real[ps - 1];
        if (s->person_index >= 0 && s->person_index < 0x7fffff)
            person = (uint32_t)s->person_index;
        if (s->role_word)
            _snprintf(role, sizeof role, "%llx", (unsigned long long)s->role_word);
    }
    memset(out, 0, sizeof *out);
    out->mask = g_ui_cell_mask[c];
    out->person = person;
    out->active = g_ui_cell_active[c] != 0;
    if (role[0]) strncpy(out->role_key, role, sizeof out->role_key - 1);
    if (g_ui_calls % 200 == 0)
        ui_probe("UIH slot phase=%u i=%u mask=0x%x person=%u active=%d role=%s "
                 "(real PE_SLOT/team+0x178)",
                 (unsigned)phase, (unsigned)i, (unsigned)out->mask,
                 (unsigned)out->person, out->active ? 1 : 0, out->role_key);
    return true;
}
static bool uiw_player(void *ctx, uint32_t person, UiPlayer *out) {
    (void)ctx; g_ui_calls++;
    if (!out) return false;
    *out = (UiPlayer){0};
    out->person = person;
    if (!person) return true;
    UiRealSlot *slot = NULL;
    for (int i = 0; i < g_ui_real_n; i++)
        if (g_ui_real[i].person_index == (int32_t)person) {
            slot = &g_ui_real[i]; break;
        }
    _snprintf(out->name, sizeof out->name, "P%d", (int)person);
    if (g_ui_calls % 100 == 0 || g_ui_card_writes < 16)
        ui_probe("UIH player person=%u name=\"%s\" (%s; uid=%u native card name via stPl)",
                 (unsigned)person, out->name,
                 slot ? "real person index" : "fallback",
                 slot ? (unsigned)slot->uid : 0u);
    return true;
}

static const Fm24UiHostVtable g_uiw_host = {
    FM24_UI_VERSION, sizeof(Fm24UiHostVtable), NULL,   /* context filled below */
    uiw_begin, uiw_child, uiw_text, uiw_hint, uiw_visible, uiw_place,
    uiw_bind_person, uiw_stars, uiw_menu_reset, uiw_menu_add,
    uiw_player, uiw_slot, uiw_commit, uiw_abort
};

/* Build a mutable host vtable with a real context pointer, init the UI
 * instance, then drive one UI-1 sync so board.c paints the OOP board. */
static bool fm24_ui_win_init(void) {
    if (g_ui_ready) return true;
    static Fm24UiHostVtable host;
    host = g_uiw_host;
    host.context = &g_ui;                 /* context = the UI instance itself */
    g_ui_nhandles = 0;
    /* token 1 = root sentinel */
    g_ui_handles[0] = UIW_ROOT;
    g_ui_nhandles = 1;
    if (!ui_init(&g_ui, &host, FM24_UI_ROOT_TOKEN)) {
        ui_probe("UIH ui_init FAILED (host vtable rejected)");
        return false;
    }
    g_ui_ready = true;
    ui_probe("UIH ui_init OK root=%u gen=%llu (board.c UI-1 wired)",
             (unsigned)FM24_UI_ROOT_TOKEN, (unsigned long long)g_ui_gen);
    return true;
}

/* Drive one UI-1 render pass (called from init when the gate is on). */
static void fm24_ui_win_drive(void) {
    if (!g_ui_ready) return;
    if (InterlockedCompareExchange(&g_ui_drive_suppressed, 0, 0) != 0) {
        ui_probe("UIH drive skipped: teardown suppression active");
        return;
    }
    /* Block-3: recycle the transient child handles before every drive. The
     * root sentinel (slot 0) stays; g_ui_nhandles resets to 1 so the table can
     * never permanently exhaust (board.c re-creates all 51 children each
     * ui_sync, so without this uiw_alloc would return 0 after ~3 drives). */
    g_ui_nhandles = 1;
    g_ui_card_writes = 0;
    fm24_ui_win_prepare();
    if (!g_ui_container || !si_is_widget(g_ui_container) ||
        !g_ui_right_pitch || !si_is_widget(g_ui_right_pitch) ||
        !g_ui_right_native_bound || !g_ui_oop_tactic ||
        !g_ui_right_cards || !si_is_widget(g_ui_right_cards) ||
        g_ui_right_card_count == 0 ||
        !is_readable((const char *)g_ui_oop_tactic + 0x80, 4)) {
        ui_probe("UIH drive skipped: page not attached/readable "
                 "(container=%p right=%p bound=%d cards=%p n=%u copy=%p)",
                 g_ui_container, g_ui_right_pitch,
                 g_ui_right_native_bound ? 1 : 0, g_ui_right_cards,
                 (unsigned)g_ui_right_card_count, g_ui_oop_tactic);
        return;
    }
    if (g_ui_right_native_bound) {
        /* Native detached right_tactic already drives the 24 real cards;
         * skip the legacy offline board.c ui_sync (52 si_find calls/event). */
        return;
    }
    int active_cells = 0;
    for (int i = 0; i < 24; i++) active_cells += g_ui_cell_active[i] ? 1 : 0;
    ui_probe("UIH drive ui_sync (OOP board render; real_n=%d active_cells=%d "
             "right_pitch=%p native_bound=%d cards=%u)",
             g_ui_real_n, active_cells,
             g_ui_right_pitch, g_ui_right_native_bound ? 1 : 0,
             (unsigned)g_ui_right_card_count);
    UiResult r = ui_sync(&g_ui, NULL, 0);
    ui_probe("UIH ui_sync -> %d (0=OK 1=INVALID 2=FAILED 3=STALE 4=EMPTY 5=BUSY)",
             (int)r);
}

/* ====================================================================== */
/* Lifecycle: idempotent init, full rollback, SRWLOCK                      */
/* ====================================================================== */
/* Phase-6B: forward declarations so init can report the P2 gate states. */
static bool fm24_p2_inmatch_enabled(void);
static bool fm24_p2_save_enabled(void);


int fm24_bridge_init_ex(void) {
    if (!g_lock_ready) {
        InitializeSRWLock(&g_st.lock);
        g_lock_ready = true;
    }
    /* Idempotence: only the first caller proceeds. */
    if (InterlockedCompareExchange(&g_st.initialized, 1, 0) != 0) return 0;

    state_lock();
    if(!resolve_test_root()) { state_unlock(); return 1; }
    g_st.observe_only = detect_observe_mode();
    g_st.qpc_per_us = 0;
    {
        LARGE_INTEGER f;
        if (QueryPerformanceFrequency(&f) && f.QuadPart > 0)
            g_st.qpc_per_us = (uint64_t)(f.QuadPart / 1000000);
        LARGE_INTEGER q; QueryPerformanceCounter(&q);
        g_st.mono_base = q.QuadPart;
    }
    resolve_test_root();
    bool logs_ok = open_logs();
    char loaded_path[MAX_PATH]={0};
    DWORD path_len=g_core_module && module_utf8(g_core_module,loaded_path,MAX_PATH);
    if (!path_len || path_len>=MAX_PATH) strcpy(loaded_path,"unknown");
    ui_probe("FPORT CORE build=%s pid=%lu loaded=%s",FM24PRO_BUILD_ID,
             (unsigned long)GetCurrentProcessId(),loaded_path);
    diag("FM24Pro 0.1.0 build=%s",FM24PRO_BUILD_ID);
    diag("MATCH source=tactics p1_override=disabled");
    diag("init: observe_only=%d logs=%d user_root=%s",
         g_st.observe_only ? 1 : 0, logs_ok ? 1 : 0, kTestRoot);

    if (!fm24_image_init(&g_st.img)) {
        diag("init: image init failed (fm.exe not found)");
        state_unlock();
        return 1;
    }
    if (!gate_identity()) {
        /* Safe bypass: proxy forwards winmm only; no hooks arm. */
        diag("init: triple gate mismatch — hooks bypassed (safe)");
        g_st.gate_passed = false;
        state_unlock();
        return 0;
    }
    g_st.gate_passed = true;
    g_st.native = (Fm24NativeSolver)(g_st.img.image + FM24_WIN_SOLVER_RVA);
    ui_fullport_init();
    diag("full-port layer: ready=%d base=%s", g_ui_fullport_ready ? 1 : 0,
         g_ui_oop_base);

    pe_log=NULL;
    g_st.engine_bound=ep_configure();
    pe_enabled=g_st.engine_bound && !g_st.observe_only;
    size_t hooked=ep_install_calls();
    g_st.hooks_armed=hooked!=0;
    if(pe_enabled && hooked) {
        fm24_progression_tables_init(&career_tables);
        bool lifecycle=career_install();
        diag("CAREER installed=%d calls=%zu growth_ops=%zu",lifecycle,CAREER_CALL_COUNT,CAREER_STEP_COUNT);
    }
    diag("init: native calls=%zu/%zu engine=%s observe=%d",hooked,EP_CALL_COUNT,pe_enabled?"on":"off",g_st.observe_only);
    diag("MATCH roles=FMPRROL1 board=FM24OOP2 training=FM24TRN2 active=%d",pe_enabled);
    if (fm24_ui_hook_enabled()) {
        bool ui1_ok = fm24_ui1_install();
        diag("ui1 hook: enabled installed=%d", ui1_ok ? 1 : 0);
        /* Phase-7B: wire board.c (UI-1) through the Windows SI
         * adapter and drive one render pass so the off-ball pitch fill is
         * observable in ui-probe.log. Safe-degrades (staged handles + log)
         * until WidgetFind / set_text / person-name RVAs are confirmed. */
        /* do NOT drive UI inside state_lock (avoids SRWLOCK self-deadlock
         * if a UI callback triggers solver). Events will drive locate+render outside lock. */
        fm24_ui_win_init();
        diag("ui host: ready=%d", g_ui_ready ? 1 : 0);
    } else {
        diag("ui1 hook: disabled by environment");
    }
    if (hooked == 0) {
        /* Block-4: full rollback on a mid-init failure. The UI-1 vtable hook
         * may already be installed above, so remove it before reporting the
         * failure -- otherwise a failed init would leave a live detour armed
         * against a solver that never hooked. */
        diag("init: no call site hooked - unexpected fm.exe layout; rolling back UI-1");
        fm24_ui1_uninstall();
        state_unlock();
        return 2;
    }
    state_unlock();
    return 0;
}

void fm24_bridge_shutdown(void) {
    if (!g_lock_ready) return;
    /* Block-4: make every detour pass through FIRST, so no new log/state work
     * begins while the hooks come out. */
    InterlockedExchange(&g_stopping, 1);
    state_lock();
    if (g_st.hooks_armed) {
        bool all_ok=career_remove();
        if(!ep_restore_calls()) all_ok=false;
        if (all_ok) g_st.hooks_armed = false;
        else diag("shutdown: solver unhook INCOMPLETE (VirtualProtect failed); "
                  "hooks_armed left true");
    }
    /* Phase-7A: restore every UI-1 vtable slot (clears ui1_hooked only when
     * all restores actually succeed, per block-4). */
    fm24_ui1_uninstall();
    state_unlock();
    /* Block-4: drain in-flight detours BEFORE closing the log FILE*. A detour
     * that already passed the g_stopping check still owes us a decrement and
     * may be mid-write; the SRWLOCK is deliberately NOT held here so those
     * detours can finish. */
    for (long spin = 0;
         spin < 2000000 && InterlockedCompareExchange(&g_inflight, 0, 0) != 0;
         spin++) YieldProcessor();
    LONG left = InterlockedCompareExchange(&g_inflight, 0, 0);
    state_lock();
    diag("shutdown: hooks_armed=%d inflight_left=%ld",g_st.hooks_armed,(long)left);
    if (left == 0) {
        ui_mm_end();
        ep_save();
        fm24_tactics_role_dispose(&ep_roles);
        pe_publish(NULL,NULL,NULL);
        if (g_st.diag)  { fclose(g_st.diag);  g_st.diag = NULL; }
        if (g_st.jsonl) { fclose(g_st.jsonl); g_st.jsonl = NULL; }
        if (g_st.calib) { fclose(g_st.calib); g_st.calib = NULL; }
        if (g_st.ui_probe) { fclose(g_st.ui_probe); g_st.ui_probe = NULL; }
    } else {
        if (g_st.diag)  fflush(g_st.diag);
        if (g_st.jsonl) fflush(g_st.jsonl);
        if (g_st.calib) fflush(g_st.calib);
        if (g_st.ui_probe) fflush(g_st.ui_probe);
    }
    state_unlock();
}

/* The proxy winmm.dll loads this module via LoadLibraryA; DllMain is the
 * only entry point it relies on. */
BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    (void)hModule; (void)lpReserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_core_module=hModule;
        DisableThreadLibraryCalls(hModule);
        fm24_bridge_init_ex();
    } else if (reason == DLL_PROCESS_DETACH) {
        fm24_bridge_shutdown();
    }
    return TRUE;
}

/* Keep header symbols referenced so the objects link. */
void fm24_unused_refs(void) {
    (void)build_trampoline; (void)decode_insn; (void)hash32_hex;
}

/* Force the engine build path (and its role catalog + calibration tables)
 * to be emitted. Observe mode does not call pe_enter_at at runtime, but the
 * active mode does; -O1 otherwise discards the whole static chain through
 * the void* detour indirection. Referencing the addresses here guarantees
 * the projection code and its data survive linking. */
__attribute__((used)) static const void *g_engine_keepalive[6] = {
    (void *)&pe_enter_at, (void *)&pe_leave, (void *)&pe_acquire,
    (void *)&pe_collect_for, (void *)&pe_build_for, (void *)&pe_select_for,
};

/* ====================================================================== */
/* Phase-5 P2 integration: in-match handlers (red card / substitution /    */
/* tactic change). The im_* logic (fm24_phase_inmatch.h) compiles cleanly  */
/* on x86-64 Windows and is emitted into the DLL via the keepalive below;  */
/* it is GATED (fm24_p2_inmatch_enabled) pending live confirmation of the  */
/* Windows in-match hook offsets, so it introduces no crash risk until the */
/* next observation round confirms them. FMPRROL1 (role records) is already */
/* linked through fm24_tactics_roles.h (pulled in by the engine header).   */
/* FM24OOP2 (fm24_phase_save.h) now COMPILES on x86-64 Windows: expat is
 * replaced by a built-in last_saved_game.xml extractor, _NSGetArgc/_NSGetArgv
 * and the ARM64 resolve trampoline are #ifdef'd out (safe NULL stub), and the
 * macOS paths map to USERPROFILE. It is GATED (fm24_p2_save_enabled, default
 * off) pending live confirmation of the Windows tactics-directory root and the
 * archive RVAs, so it introduces no crash risk. The training/progression
 * handlers (fm24_progression_sites.h) still need CoreFoundation stripped and
 * remain PENDING — documented in 测试记录与已知限制.md.                 */
/* ====================================================================== */
static bool fm24_p2_inmatch_enabled(void) {
    const char *e = getenv("FM24PRO_P2_INMATCH");
    return e && (!strcmp(e, "1") || !strcmp(e, "on") || !strcmp(e, "true"));
}
__attribute__((used)) static const void *g_p2_keepalive[8] = {
    (void *)&im_capture, (void *)&im_edit, (void *)&im_apply,
    (void *)&im_rollback, (void *)&im_lineup, (void *)&im_inherit_slot,
    (void *)&im_external_change, (void *)&im_finish_apply,
};

/* Phase-6: FM24OOP2 persistence gate (default OFF). The module is emitted into
 * the DLL via g_p2_save_keepalive so it is compiled and linked, but never
 * invoked until the Windows tactics-directory root + archive RVAs are
 * confirmed live. Zero crash risk while gated. */
static bool fm24_p2_save_enabled(void) {
    const char *e = getenv("FM24PRO_P2_SAVE");
    return e && (!strcmp(e, "1") || !strcmp(e, "on") || !strcmp(e, "true"));
}
__attribute__((used)) static const void *g_p2_save_keepalive[4] = {
    (void *)&fm24_phase_save_file, (void *)&fm24_phase_recent_save,
    (void *)&fm24_phase_archive_file, (void *)&fm24_phase_archive_directory,
};

/* The ARM contract remains available for parity checks. The Windows
 * growth and AI sites are installed through career_install. */
__attribute__((used)) static const void *g_p2_train_keepalive[6] = {
    (void *)&fm24_progression_contract, (void *)&fm24_training_magic,
    (void *)&fm24_training_read, (void *)&fm24_training_put,
    (void *)&fm24_training_clear,  (void *)&fm24_training_menu,
};
