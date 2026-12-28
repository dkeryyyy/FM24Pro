/* x64 caller 44b404b passes the phase in R9B and selector on the stack.
 * It requests a real movement target and may recurse on a dependency.
 * The timed 44f8b30 query is a separate four-argument routine. */
static bool ep_can_enter(PePtr a) {
    return !g_stopping && pe_enabled && atomic_load(&pe_db_team) && a &&
           a[0x6bc]<11 && (!ep_solving || pe_scope);
}
static __attribute__((noinline)) void ep_movement(PePtr p,const void *ref,void *out,uint8_t phase,uint8_t sel) {
    InterlockedIncrement(&g_inflight);
    uintptr_t site=(uintptr_t)__builtin_return_address(0)-(uintptr_t)g_st.img.image-5;
    if(ep_can_enter(p) && phase<=1) {
        bool prev=ep_solving;
        ep_solving=true;
        pe_solve(p,ref,out,phase,sel,site);
        ep_solving=prev;
    } else FN(0x44beea0,PeSolver)(p,ref,out,phase,sel);
    InterlockedDecrement(&g_inflight);
}
/* R8 is free at this two-argument entry. Preserve the caller stack
 * address explicitly, independent of the compiler-generated frame. */
static __attribute__((naked,noinline)) bool ep_query(PePtr a,uint32_t k) {
    __asm__("leaq 8(%rsp), %r8\n\tjmp ep_query_frame");
}
static __attribute__((used,noinline)) bool ep_query_frame(PePtr a,uint32_t k,PePtr frame) {
    InterlockedIncrement(&g_inflight);
    uintptr_t site=(uintptr_t)__builtin_return_address(0)-(uintptr_t)g_st.img.image-5;
    bool answer=false,handled=false;
    if(pe_scope && !pe_scope->keeper && pe_enabled && pe.ready && a && k && k<=35) {
        unsigned i=a[0x6bc];
        if(i && i<11 && pe.slots[i].player==a) {
            const PeSnapshot *v=&pe.states[pe_scope->phase][i];
            if(v->role.key) {
                /* Windows calls have the same hold -> channel -> roam order
                 * as fm24_phase_query. Translate only the verified readers. */
                uintptr_t mac=site==0x536f840?0x467cc14:site==0x536f858?0x467cc24:
                    site==0x44cb66f?0x46cc098:site==0x44cb695?0x46cc0b8:0;
                answer=pe_attack_query(mac,k,pe_scope->phase,v->source_role,v->manual,
                                       v->pi,v->work.bits,v->work.c);
                if(!answer && site==0x44cb684 && k==27 && pe_scope->phase==1 &&
                   pe_word(a,PE_C)==v->work.c) {
                    /* 44ca39c spills the temporary slot at caller RSP+80,
                     * 44cb62d reads the reference X at RSP+90. */
                    float x; memcpy(&x,frame+0x90,4);
                    answer=pe_channel27(v->source_role,v->manual,v->pi,pe_u64(v->d,0),
                                        v->work.c,pe_word(frame,0x80),x,a[0x1ec]);
                    if(answer) ++pe.channels;
                }
                handled=true; ++pe.pi_hits;
                if(answer!=!!(v->pi&PE_BIT(k))) ++pe.behavior_pi;
            }
        }
    }
    if(!handled) answer=FN(0x1b3c0c0,bool (*)(PePtr,uint32_t))(a,k);
    InterlockedDecrement(&g_inflight);
    return answer;
}
typedef uintptr_t (*EpBridge)(PePtr,void *,uint8_t);
typedef uintptr_t (*EpScore)(PePtr,void *,void *,void *,uint8_t);
typedef uintptr_t (*EpOptions)(PePtr,void *);
typedef uintptr_t (*EpAction)(PePtr);
typedef uintptr_t (*EpFlag)(PePtr,uint8_t);
#define EP_WRAP(name,signature,site,phase,invoke) \
    static uintptr_t ep_##name signature { \
        InterlockedIncrement(&g_inflight); \
        PeScope ctx={0}; bool prev=ep_solving; \
        bool eligible=ep_can_enter(a) && a[0x6bc] && (!pe_scope || (site)==PE_PRESS); \
        if(eligible) ep_solving=true; \
        bool active=eligible && pe_enter(&ctx,a,site,phase); \
        uintptr_t result=(invoke); \
        if(active) pe_leave(&ctx); \
        ep_solving=prev; \
        InterlockedDecrement(&g_inflight); \
        return result; \
    }
/* The two scoring helpers take their output as a pointer in RDX. */
EP_WRAP(score_one,(PePtr a,void *out,void *b,void *c,uint8_t f),PE_PASS,1,FN(0x4431760,EpScore)(a,out,b,c,f))
EP_WRAP(score_two,(PePtr a,void *out,void *b,void *c,uint8_t f),PE_PASS,1,FN(0x4433930,EpScore)(a,out,b,c,f))
EP_WRAP(options,(PePtr a,void *b),PE_TARGET,-1,FN(0x4417950,EpOptions)(a,b))
EP_WRAP(press,(PePtr a),PE_PRESS,-1,FN(0x534de90,EpAction)(a))
EP_WRAP(pressure,(PePtr a),PE_PRESS,-1,FN(0x44db5f0,EpAction)(a))
EP_WRAP(cover,(PePtr a),PE_BRIDGE,-1,FN(0x44d9060,EpAction)(a))
EP_WRAP(tracking,(PePtr a,uint8_t f),PE_ADVANCE,-1,FN(0x44e0220,EpFlag)(a,f))
EP_WRAP(decide,(PePtr a,uint8_t f),PE_DECIDE,-1,FN(0x4450b80,EpFlag)(a,f))
EP_WRAP(bridge,(PePtr a,void *b,uint8_t f),PE_BRIDGE,-1,FN(0x536d5c0,EpBridge)(a,b,f))
EP_WRAP(advance,(PePtr a,void *b),PE_ADVANCE,-1,FN(0x5367f90,EpOptions)(a,b))
EP_WRAP(target,(PePtr a,void *b),PE_TARGET,-1,FN(0x537b0b0,EpOptions)(a,b))
#undef EP_WRAP
#define ep_timed detour_site1
typedef struct { uint32_t rva,callee; void *handler; bool armed; } EpCall;
#define EP_TARGET(name,address,...)
#define EP_CALL(name,site,callee) {site,callee,(void *)&ep_##name,false},
static EpCall ep_calls[]={
    {FM24_WIN_SITE_PRIMARY_RVA,FM24_WIN_SOLVER_RVA,(void *)&detour_site0,false},
    {FM24_WIN_SITE_OPPOSITE_RVA,FM24_WIN_SOLVER_RVA,(void *)&detour_site1,false},
#include "fm24pro_epic_sites.def"
};
#undef EP_CALL
#undef EP_TARGET
#undef ep_timed
#define EP_CALL_COUNT (sizeof ep_calls/sizeof *ep_calls)
static bool ep_restore_calls(void) {
    bool ok=ep_coord_remove();
    for(size_t i=0;i<EP_CALL_COUNT;i++) {
        EpCall *c=&ep_calls[i];
        if(!c->armed) continue;
        PePtr addr=g_st.img.image+c->rva;
        DWORD old;
        if(addr[0]!=0xe8 || !VirtualProtect(addr,5,PAGE_EXECUTE_READWRITE,&old)) {ok=false;continue;}
        int32_t rel=(int32_t)(c->callee-c->rva-5);
        memcpy(addr+1,&rel,4);
        FlushInstructionCache(GetCurrentProcess(),addr,5);
        if(!VirtualProtect(addr,5,old,&old)) ok=false;
        c->armed=false;
    }
    return ok;
}
static size_t ep_install_calls(void) {
    size_t count=pe_enabled?EP_CALL_COUNT:2;
    if(pe_enabled) {
#define EP_CALL(name,site,callee)
#define EP_TARGET(name,address,...) if(!ui_full_rva_prologue_ok(address,(const uint8_t[]){__VA_ARGS__},20)) return 0;
#include "fm24pro_epic_sites.def"
#undef EP_TARGET
#undef EP_CALL
    }
    for(size_t i=0;i<count;i++) {
        EpCall *c=&ep_calls[i]; PePtr addr=g_st.img.image+c->rva;
        int32_t rel; memcpy(&rel,addr+1,4);
        if(addr[0]!=0xe8 || c->rva+5+rel!=c->callee) return 0;
    }
    for(size_t i=0;i<count;i++) {
        EpCall *c=&ep_calls[i];
        c->armed=hook_call_site(&g_st.img,c->rva,c->callee,c->handler);
        if(!c->armed) {
            if(!ep_restore_calls()) diag("MATCH rollback incomplete");
            return 0;
        }
    }
    if(pe_enabled && !ep_coord_install()) {
        diag("MATCH coordination guard failed");
        if(!ep_restore_calls()) diag("MATCH rollback incomplete");
        return 0;
    }
    return count;
}
