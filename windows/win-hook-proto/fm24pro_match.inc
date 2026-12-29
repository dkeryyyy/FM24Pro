/* Epic 24.4.2+2081827. The two native callers pass timing arguments.
 * Neither the call site nor the direction byte identifies possession. */
static bool ep_memory(const void *p,size_t n) {
    return p && (uintptr_t)p<=UINTPTR_MAX-n && is_readable(p,n);
}
/* As on Mac, each call follows the live actor, teams and roster. Only
 * the Windows VM checks can be shared within one tick. Do not cache
 * possession, actions, XI, PI values, match results or rejected binds. */
static _Thread_local struct {
    PePtr match,db,teams[2];
    uint32_t tick,publication;
    struct { const void *addr; size_t n; } checked[32];
    struct { PePtr a,b,result; bool valid; } links[2];
    unsigned count;
} ep_frame;
static _Thread_local struct {
    uint64_t calls,passed,frames,reads,hits,foreign;
} ep_stats;
static bool ep_frame_read(const void *p,size_t n) {
    if(!p) return false;
    for(unsigned i=0;i<ep_frame.count;i++) {
        if(ep_frame.checked[i].addr==p && ep_frame.checked[i].n>=n) {
            ++ep_stats.hits;
            return true;
        }
    }
    ++ep_stats.reads;
    if(!ep_memory(p,n)) return false;
    if(ep_frame.match && ep_frame.count<sizeof ep_frame.checked/sizeof *ep_frame.checked) {
        unsigned i=ep_frame.count++;
        ep_frame.checked[i].addr=p;
        ep_frame.checked[i].n=n;
    }
    return true;
}
static bool ep_frame_begin(PePtr a,PePtr match,PePtr t,PePtr o,PePtr db) {
    if(t==o || !pe_address(match) || !pe_address(t) || !pe_address(o)) return false;
    uint32_t rev=atomic_load(&ep_publication);
    if(ep_frame.match==match && ep_frame.db==db && ep_frame.publication==rev &&
       ((ep_frame.teams[0]==t && ep_frame.teams[1]==o) ||
        (ep_frame.teams[0]==o && ep_frame.teams[1]==t)) &&
       ep_frame.tick==pe_word(match,0x9e8)) return true;
    ep_frame.match=NULL;
    ep_frame.count=0;
    ++ep_stats.frames;
    if(!ep_memory(t,0x570) || !ep_memory(o,0x570) || !ep_memory(match,sizeof pe_tmp.match) ||
       pe_ptr(a,0x1c8)!=match || pe_ptr(a,0x1d0)!=t || pe_ptr(a,0x1d8)!=o) return false;
    ep_frame.teams[0]=t; ep_frame.teams[1]=o;
    ep_frame.links[0].valid=ep_frame.links[1].valid=false;
    ep_frame.tick=pe_word(match,0x9e8);
    ep_frame.match=match; ep_frame.db=db; ep_frame.publication=rev;
    return true;
}
static PePtr ep_team_db(PePtr team) {
    /* Compare both current links, including for background fixtures.
     * A reused TEAM address alone never identifies the controlled club. */
    if(!team || !ep_frame.match || (team!=ep_frame.teams[0] && team!=ep_frame.teams[1])) return NULL;
    unsigned i=(team==ep_frame.teams[1]);
    PePtr a=pe_ptr(team,0x50),b=pe_ptr(team,0x48);
    if(!ep_frame.links[i].valid || ep_frame.links[i].a!=a || ep_frame.links[i].b!=b) {
        ep_frame.links[i].a=a; ep_frame.links[i].b=b;
        ep_frame.links[i].result=ui_exact(a,0x5a78848)?a:ui_exact(b,0x5a78848)?b:NULL;
        ep_frame.links[i].valid=true;
    }
    return ep_frame.links[i].result;
}
static uint32_t ep_manager(PePtr db,uint32_t *team_id) {
    if(team_id) *team_id=0;
    if(!ui_exact(db,0x5a78848)) return 0;
    if(team_id) *team_id=rd_u32(db+12);
    /* 211baa6..211bacc resolves the acting manager for delegated sides. */
    PePtr staff=rd_byte(db+0x28)?FN(0x286bca0,PePtr (*)(PePtr))(db):ui_link(db,0x80);
    if(ui_exact(staff,0x5c7f458) && ui_exact(staff+0xf8,0x5c7ecb8))
        return rd_u32(staff+0xf8+12);
    if(ui_exact(staff,0x5a4c2e8) && ui_exact(staff+0xf8,0x5a4c358))
        return rd_u32(staff+0xf8+12);
    return 0;
}
static bool ep_configure(void) {
    static const uint8_t gen[]={0x56,0x48,0x83,0xec,0x20,0x48,0x89,0xce,0xe8,0x43,0x00,0x00,0x00,0x48,0x89,0xf1,0xe8,0xdb,0x05,0x00};
    static const uint8_t cvt[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x58,0x49,0x89,0xce,0x48};
    if(!ui_full_rva_prologue_ok(0x1bfe1b0,gen,sizeof gen) ||
       !ui_full_rva_prologue_ok(0x43af3b0,cvt,sizeof cvt)) return false;
    pe_original=(uintptr_t)FN(0x44beea0,PeSolver);
    pe_native.generate=FN(0x1bfe1b0,void (*)(PePtr));
    pe_native.convert=FN(0x43af3b0,void (*)(PePtr));
    static const uint8_t allowed[]={0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x7c,0x24,0x60,0xc7,0x07,0x00,0x00,0x00,0x00,0xff,0xc9};
    static const uint8_t acting[]={0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x48,0x89,0xce,0x80,0x79,0x28,0x2c,0x0f,0x85,0xdc,0x00,0x00,0x00};
    if(!ui_full_rva_prologue_ok(0x1a11520,allowed,sizeof allowed) ||
       !ui_full_rva_prologue_ok(0x286bca0,acting,sizeof acting)) return false;
    pe_native.allowed=FN(0x1a11520,__typeof__(pe_native.allowed));
    return true;
}
static unsigned ep_overlap(PePtr t,PePtr match,const PeBoard *board,PePtr *one) {
    int n=(int8_t)t[0x3c1];
    if(n<11 || n>PE_ROSTER) return 0;
    unsigned seen=0;
    for(int i=0;i<n;i++) {
        PePtr a=pe_ptr(t,0x178+i*8);
        if(!pe_address(a) || !ep_frame_read(a,PE_ACTOR_SIZE) || pe_ptr(a,0x1c8)!=match || pe_ptr(a,0x1d0)!=t ||
           a[0xab0]!=1 || a[0x6bc]>=11) continue;
        uint32_t id=pe_uid(a);
        if(!id) continue;
        if(!*one) *one=a;
        if(!board) return 1; /* AI first. pe_collect_for checks the full XI once. */
        for(int j=0;j<11;j++) if(id==board->uid[j]) seen|=1u<<j;
    }
    return __builtin_popcount(seen);
}
/* A first AI query can build the human side as well. Record both once. */
static bool ep_collect(unsigned side,PePtr t,PePtr match,PePtr a) {
    EP_STAGE("roster");
    PeState *s=&pe_side[side];
    uint64_t builds=s->builds;
    if(!pe_collect_for(s,t,match,a)) return false;
    if(s->builds!=builds && (s->builds<20 || !(s->builds%256))) {
        diag("MATCH build side=%s tick=%u ready=%d team=%u coach=%u rows=%zu",
             side?"ai":"human",s->tick,s->ready,s->board.team,s->ai_manager_uid,s->roles.count);
        for(int i=0;i<11;i++) {
            const PeSnapshot *ip=&s->states[1][i],*op=&s->states[0][i];
            diag("MATCH slot side=%s n=%d uid=%u ip=%x/%s pi=%llx target=%u oop=%x/%s pi=%llx target=%u",
                side?"ai":"human",i+1,s->slots[i].uid,s->slots[i].ip,ip->role.key?ip->role.key:"native",
                (unsigned long long)ip->manual,ip->target,s->oop[i],op->role.key?op->role.key:"native",
                (unsigned long long)op->manual,op->target);
        }
    }
    return true;
}
static bool pe_acquire(PeScope *scope,PePtr a,PePtr db,unsigned slot) {
    PePtr match=pe_ptr(a,0x1c8),t=pe_ptr(a,0x1d0),o=pe_ptr(a,0x1d8);
    if(slot>=PE_XI) return false;
    if(pe_scope) {
        if(pe_scope->team!=t || pe.match!=match || !slot || a[0x6bc]!=slot ||
           pe.slots[slot].player!=a || (pe_word(a,PE_C)&1)) return false;
        scope->team=t; scope->side=pe_scope->side; scope->parent=pe_scope;
        scope->root=pe_scope->root;
        return true;
    }
    EP_STAGE("context");
    ++ep_stats.calls;
    if(!ep_frame_begin(a,match,t,o,db)) return false;
    PePtr t50=pe_ptr(t,0x50),o50=pe_ptr(o,0x50),t48=pe_ptr(t,0x48),o48=pe_ptr(o,0x48);
    if(t50!=db && o50!=db && t48!=db && o48!=db && ep_team_db(t) && ep_team_db(o)) {
        EP_STAGE("foreign");
        ++ep_stats.foreign;
        return false;
    }
#ifdef _WIN32
    /* Wall time and the native match tick distinguish a slow skip from
     * a stopped simulation. Sample only a candidate match, outside pe_lock. */
    if(!(ep_stats.calls%4096)) {
        static _Thread_local uint64_t next;
        uint64_t now=GetTickCount64();
        if(now>=next) {
            next=now+3000;
            diag("MATCH perf thread=%lu match=%p ms=%llu tick=%u calls=%llu passed=%llu frames=%llu reads=%llu hits=%llu foreign=%llu",
                (unsigned long)GetCurrentThreadId(),match,(unsigned long long)now,ep_frame.tick,
                (unsigned long long)ep_stats.calls,(unsigned long long)ep_stats.passed,
                (unsigned long long)ep_stats.frames,(unsigned long long)ep_stats.reads,
                (unsigned long long)ep_stats.hits,(unsigned long long)ep_stats.foreign);
        }
    }
#endif
    EP_STAGE("team");
    pthread_mutex_lock(&pe_lock);
    /* Both words are temporarily substituted by the owning solver. */
    if(a[0x6bc]!=slot || (slot ? (pe_word(a,PE_C)&1) :
        (pe_word(a,PE_C)!=1 || pe_word(a,PE_B)!=1))) goto fail;
    if(pe_db_team!=db || !pe_latest || ep_frame.publication!=atomic_load(&ep_publication) ||
       pe_ptr(t,0x50)!=t50 || pe_ptr(t,0x48)!=t48 || pe_ptr(o,0x50)!=o50 || pe_ptr(o,0x48)!=o48 ||
       pe_ptr(a,0x1c8)!=match || pe_ptr(a,0x1d0)!=t || pe_ptr(a,0x1d8)!=o) goto fail;
    /* Epic +2081827 reads the opening seed at MATCH+0x20 in both
     * initializers (4393069 and 4400d82). The mutable RNG is separate.
     * Use no match or DB address as an archive identity. */
    PeFixture key={pe_latest->board.career,pe_latest->board.team,pe_word(match,PE_OPENING_SEED)};
    PeHistory *hit=pe_find_history(&key);
    /* Epic has no calendar gate. An uncached, different seed still gets
     * the original career board, never another game's live edits. */
    bool baseline=!hit && (!key.opening ||
        (pe_live.key.career && memcmp(&key,&pe_live.key,sizeof key)));
    PePtr human=NULL,starter=NULL;
    if(t50==db || t48==db) human=t;
    else if(o50==db || o48==db) human=o;
    else {
        /* Some match copies have no db::TEAM link. Require a verified XI
         * before binding either side and revalidate after pointer reuse. */
        for(int i=0;i<PE_STREAMS;i++) {
            PeState *s=&pe_streams[i].sides[PE_HUMAN];
            if(s->match!=match || !s->bound || s->tick>pe_word(match,0x9e8) ||
               (s->team!=t && s->team!=o) || s->opponent!=(s->team==t?o:t) ||
               pe_ptr(s->team,0x138)!=s->manager) continue;
            PePtr keeper=pe_ptr(s->team,0x178);
            if(keeper && s->slots[0].player==keeper && ep_frame_read(keeper,PE_ACTOR_SIZE) && pe_uid(keeper)==s->slots[0].uid) human=s->team;
        }
        const PeRevision *r=hit?pe_revision_at(hit->latest,ep_frame.tick):pe_latest;
        if(baseline) while(r->previous) r=r->previous;
        if(!human && ep_overlap(t,match,&r->board,&starter)>=10) human=t;
        if(!human) {
            starter=NULL;
            if(ep_overlap(o,match,&r->board,&starter)>=10) human=o;
        }
    }
    if(!human || !pe_select_stream(match,human,PE_HUMAN)) goto fail;
    if(hit && hit->opponent) {
        PePtr other=ep_team_db(human==t?o:t);
        if(other && hit->opponent->team && (!ep_frame_read(other,16) || pe_word(other,12)!=hit->opponent->team)) {
            hit=NULL;
            baseline=true;
        }
    }
    PeState *live=&pe_side[PE_HUMAN];
    if(hit!=pe_active->replay || (!hit && baseline!=pe_active->baseline) || key.opening!=pe_active->opening ||
       live->match!=match || live->team!=human || live->opponent!=(human==t?o:t)) {
        pe_clear_opponent();
        *live=(PeState){0};
        pe_active->restart=false;
        pe_active->opening=key.opening;
        pe_active->replay=hit;
        pe_active->baseline=baseline;
    }
    unsigned side=t==human?PE_HUMAN:PE_AI;
    /* At a dead ball the XI may settle without advancing the clock.
     * Retry a mismatched archive before borrowing the AI assignment. */
    if(side==PE_AI && (!pe_is_opponent(a,t,match) ||
       (pe_active->replay && pe_active->baseline) ||
       (pe_read_only(pe_active) && pe_side[PE_HUMAN].tick!=ep_frame.tick))) {
        if(!starter) ep_overlap(human,match,NULL,&starter);
        if(!starter || pe_ptr(starter,0x1d8)!=t ||
           !ep_collect(PE_HUMAN,human,match,starter) ||
           !pe_is_opponent(a,t,match)) goto fail;
    }
    if(!ep_collect(side,t,match,a)) goto fail;
    PeState *s=&pe_side[side];
    EP_STAGE(s->ready?"caller":"build");
    if(!s->ready || a[0x6bc]>=11 || s->slots[a[0x6bc]].player!=a) goto fail;
    ++ep_stats.passed;
    scope->side=side; scope->team=t; scope->parent=NULL; scope->root=scope;
    return true;
fail:
    pthread_mutex_unlock(&pe_lock);
    return false;
}
static void ep_observe_scope(PeScope *scope,int site) {
    uint64_t n=++pe.sites[site];
    uint64_t count=++pe.samples[site][scope->phase];
    if(count<=2 || !(n%32768))
        diag("MATCH scope site=%d side=%s phase=%s tick=%u changed=%03x n=%llu",
            site,scope->side?"ai":"human",scope->phase?"ip":"oop",pe.tick,scope->changed,(unsigned long long)n);
}
/* Only after Epic returns a real top-level movement target. The owning
 * scope holds pe_lock. Sample once per shirt and phase, including subs. */
static void ep_observe_movement(const PeScope *scope,PePtr actor,uintptr_t site) {
    static struct { PePtr match; uint32_t uid[2][PE_XI]; } seen[PE_SIDES];
    unsigned side=scope->side, phase=scope->phase, slot=actor[0x6bc];
    if(side>=PE_SIDES || phase>1 || slot>=PE_XI || pe.slots[slot].player!=actor) return;
    if(seen[side].match!=pe.match) {
        memset(&seen[side],0,sizeof seen[side]);
        seen[side].match=pe.match;
    }
    uint32_t uid=pe.slots[slot].uid;
    if(!uid || seen[side].uid[phase][slot]==uid) return;
    seen[side].uid[phase][slot]=uid;
    const PeSnapshot *v=&pe.states[phase][slot];
    diag("MATCH movement side=%s phase=%s tick=%u changed=%03x uid=%u n=%u position=%x role=%s pi=%llx site=%x",
        side?"ai":"human",phase?"ip":"oop",pe.tick,scope->changed,uid,slot+1,
        pe_word(actor,PE_C),v->role.key?v->role.key:"native",(unsigned long long)v->manual,(unsigned)site);
}
static bool ep_keeper(PeScope *ctx,PePtr a) {
    PePtr db=atomic_load(&pe_db_team);
    if(!db || !pe_acquire(ctx,a,db,0)) return false;
    pe_scope=ctx; ctx->phase=pe_live_phase(a); ctx->keeper=true;
    PeSnapshot *snap=&pe.states[ctx->phase][0];
    if(snap->role.key && snap->work.c==1 && snap->work.b==1) {
        PeWork wanted=snap->work;
        ctx->before[0]=pe_read(a); ctx->changed=1;
        pe_keep_reserved(&wanted,ctx->before);
        wanted.mark_player=ctx->before[0].mark_player;
        wanted.mark_position=ctx->before[0].mark_position;
        pe_write(a,&wanted);
    }
    return true;
}
static _Thread_local bool ep_solving;
static bool fm24_solver_detour_core(PePtr a,PePtr ref,uint32_t time,uint32_t flags,uint32_t site) {
    if(!pe_enabled || pe_scope || ep_solving || !a || !atomic_load(&pe_db_team) || a[0x6bc]>=11)
        return g_st.native(a,ref,time,flags);
    ep_solving=true;
    EP_STAGE("eligibility");
    PeScope scope={0};
    bool active=a[0x6bc]?pe_enter_at(&scope,a,PE_SOLVE,-1,site==FM24_WIN_SITE_PRIMARY_RVA):ep_keeper(&scope,a);
    if(active) {
        uint64_t n=++pe.calls[scope.phase];
        if(n<=3 || n%16384==0)
            diag("MATCH solve side=%s phase=%s tick=%u changed=%03x n=%llu",
                scope.side?"ai":"human",scope.phase?"ip":"oop",pe.tick,scope.changed,(unsigned long long)n);
    } else {
        static volatile LONG skipped;
        LONG n=InterlockedIncrement(&skipped);
        if(n<=4 || n%32768==0)
            diag("MATCH skip=%ld slot=%u uid=%u active=%u db=%p liveTeam=%p liveOpp=%p stage=%s tick=%u",n,a[0x6bc],
                read_player_uid(a),a[0xab0],atomic_load(&pe_db_team),pe_ptr(a,0x1d0),pe_ptr(a,0x1d8),ep_stage,ep_frame.tick);
    }
    bool result=g_st.native(a,ref,time,flags);
    if(active) pe_leave(&scope);
    ep_solving=false;
    return result;
}
