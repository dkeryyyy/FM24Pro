/* Windows 24.4.2 has two direct PLAYER update edges. Windows inlines
 * both role tests. Scope the plan to the actual native call, not the UI
 * thread, a squad selection or a process-global "last player". */
static inline bool fm24_progression_leap(unsigned year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static inline uint32_t fm24_progression_day(uint32_t date) {
    const unsigned year = date >> 16;
    const unsigned day = date & 0x1ff;
    if (!year || !day || day > 365u + fm24_progression_leap(year)) {
        return 0;
    }
    const unsigned preceding = year - 1;
    return preceding * 365 + preceding / 4 - preceding / 100 + preceding / 400 + day;
}
typedef struct {
    PePtr player,person;
    Fm24ProgressionPlan plan;
    bool active,human;
    uint32_t revision,uid;
    unsigned gains,ip,oop,focus,rehab;
    bool specialized_rehab;
} Growth;
static _Thread_local Growth *growth;
static _Atomic unsigned growth_samples[2];
static bool growth_focus_allowed(PePtr p,PePtr person) {
    /* Match 393ad76..393ae1d, including the 9-bit calendar day. */
    PePtr vb=pe_ptr(p,8);
    PePtr calendar=pe_ptr(g_st.img.image,0x6376370);
    if(!vb || !calendar || p[0x14a+(int32_t)pe_word(vb,8)]>0xf8) return false;
    PePtr first=pe_ptr(calendar,0x120),end=pe_ptr(calendar,0x128);
    if(first==end) return true;
    if(!first || (uintptr_t)end<(uintptr_t)first || (uintptr_t)end-(uintptr_t)first>8*1000000u) return false;
    unsigned id=pe_word(person,8);
    size_t count=((uintptr_t)end-(uintptr_t)first)/8;
    while(count) {
        size_t mid=count/2;
        if(pe_word(first,8*mid)<id) {first+=8*(mid+1);count-=mid+1;}
        else count=mid;
    }
    return first==end || pe_word(first,0)!=id || (pe_word(first,4)&0xffff01ffu)==0x76c0001;
}
/* Native focus eligibility: 38c47cb..38c487c and 38f1a91. */
static bool growth_eligible(unsigned id,PePtr p) {
    return FN(0x39242b0,bool (*)(uint8_t,PePtr,uint8_t,uint8_t,void *))((uint8_t)id,p,0,0,NULL);
}
static bool growth_prepare(Growth *g,PePtr p,PePtr assigning) {
    if(!p || g_stopping || atomic_load(&career_blocked) || atomic_load(&career_loading)) return false;
    PePtr image=g_st.img.image;
    if(pe_ptr(p,0)!=image+0x5a4e958 && pe_ptr(p,0)!=image+0x5c7e798) return false;
    PePtr person=p+8+(int32_t)pe_word(pe_ptr(p,8),4);
    if(pe_ptr(person,0)!=image+0x5a4ee78 && pe_ptr(person,0)!=image+0x5c7ecb8) return false;
    PePtr team=pe_ptr(p,0x130);
    if(!team || pe_ptr(team,0)!=image+0x5a78848) return false;
    uint32_t uid=pe_word(person,12),tid=pe_word(team,12);
    PePtr game=pe_ptr(image,0x6434ee0),db=pe_ptr(image,0x642ed68);
    if(!uid || !tid || !game || !db || !is_readable(game,0x94)) return false;
    uint32_t career=pe_word(game,0x90),revision=atomic_load(&career_revision);
    if(!revision) return false;
    bool human=(team[0x2e]&1) || tid==atomic_load(&career_human);
    PePtr staff=team[0x28]?FN(0x286bca0,PePtr (*)(void *))(team):pe_ptr(team,0x80);
    if(staff && pe_ptr(staff,0)==image+0x5a6a338) human=true;
    if(assigning && (human || assigning!=team || team[0x2f])) return false;
    Fm24ProgressionAiInput in={.stock_focus_id=-1};
    memcpy(in.positions,p+0x208,sizeof in.positions);
    in.goalkeeper=in.positions[FM_POSITION_GK]>=15;
    PePtr training_record=((PePtr (*)(void *))pe_ptr(pe_ptr(person,0),0x778))(person);
    PePtr selection=training_record?pe_ptr(training_record,8):NULL;
    if(selection)
        FN(0x49a8600,void (*)(void *,uint32_t *,uint64_t *,int,void *,void *,void *,void *))
            (selection,&in.position,&in.stock_role_mask,0,NULL,NULL,NULL,NULL);
    if(!in.position) in.position=fm27_primary_position(in.positions);
    PePtr focus=pe_ptr(p,0x170);
    if(focus && focus[6]<FM24_PROGRESSION_STOCK_FOCUS_COUNT) in.stock_focus_id=focus[6];
    in.day=fm24_progression_day(pe_word(image,0x631d5bc));
    uint64_t generation=fm24_progression_cache_generation(&career_ai,career);
    Fm24ProgressionPlan plan;
    Fm24ProgressionAssignment prev;
    bool found=!human && generation && fm24_progression_cache_get(&career_ai,career,uid,&prev) &&
        generation==fm24_progression_cache_generation(&career_ai,career);
    if(assigning) {
        if(!generation || !in.day) return false;
        const int8_t *raw=(const int8_t *)p+0x208+FM24_PROGRESSION_FIRST_ATTRIBUTE;
        for(unsigned i=0;i<sizeof in.attributes;i++) in.attributes[i]=raw[i]>0?raw[i]:0;
        for(unsigned i=0;i<5;i++) if(growth_eligible(i,p)) in.rehab_mask|=1u<<i;
        prev=fm24_progression_select_ai(&career_tables,&in,found?&prev:NULL);
        return revision==atomic_load(&career_revision) &&
            fm24_progression_cache_put_generation(&career_ai,generation,uid,prev);
    }
    if(found) plan=fm24_progression_assignment_plan(&career_tables,prev,in.goalkeeper);
    else {
        plan=fm24_progression_fallback(&career_tables,in.position,in.stock_role_mask,in.stock_focus_id,in.goalkeeper);
        if(human) {
            Fm24TrainingSelection sel=fm24_training_snapshot_get_scoped(&career_training,
                (Fm24TrainingPlayer){career,tid,uid},(Fm24TrainingSnapshotScope){game,db,revision});
            plan=fm24_progression_human(&career_tables,plan,sel,in.goalkeeper);
        }
    }
    if(plan.is_rehab && !growth_eligible((unsigned)plan.focus_id,p)) {
        if(found) plan.focus_id=in.stock_focus_id>=5?fm24_progression_stock_focus(in.stock_focus_id,in.goalkeeper):-1;
        plan.focus_mask=found?fm24_progression_focus_mask(plan.focus_id,in.goalkeeper):0;
        fm24_progression_finish_plan(&plan,in.goalkeeper);
    }
    if(plan.focus_mask && !plan.is_rehab && !growth_focus_allowed(p,person)) {
        plan.focus_mask=0;
        fm24_progression_finish_plan(&plan,in.goalkeeper);
    }
    *g=(Growth){.player=p,.person=person,.plan=plan,.active=true,.human=human,.revision=revision,.uid=uid};
    return revision==atomic_load(&career_revision);
}
/* 5aa7390 -> 2d22310 iterates group +18..20. Its single per-team
 * call is 38c6170. Match that method's own roster walk and PERSON
 * virtual adjustment. No edits to a club's training records. */
static unsigned growth_roster(PePtr team,uint32_t revision) {
    if(!team || pe_ptr(team,0)!=g_st.img.image+0x5a78848 || team[0x2f] || (team[0x2e]&1) ||
       pe_word(team,12)==atomic_load(&career_human) || !revision) return 0;
    PePtr roster=pe_ptr(team,0x38),end=pe_ptr(team,0x40);
    uintptr_t bytes=(uintptr_t)end-(uintptr_t)roster;
    if(!roster || bytes%8 || bytes>8*FM24_PROGRESSION_AI_CAPACITY) return 0;
    unsigned n=0;
    for(size_t off=0;off<bytes;off+=8) {
        if(g_stopping || atomic_load(&career_blocked) || atomic_load(&career_loading) || revision!=atomic_load(&career_revision)) break;
        PePtr row=pe_ptr(roster,off);
        if(!row) continue;
        PePtr person=row+8+(int32_t)pe_word(pe_ptr(row,8),4);
        PePtr player=((PePtr (*)(PePtr))pe_ptr(pe_ptr(person,0),0x6b8))(person);
        if(player && growth_prepare(NULL,player,team)) ++n;
    }
    return n;
}
static unsigned growth_group(PePtr group,uint32_t revision) {
    if(!group || !revision || atomic_load(&career_loading) || atomic_load(&career_blocked) ||
       revision!=atomic_load(&career_revision)) return 0;
    PePtr teams=pe_ptr(group,0x18),end=pe_ptr(group,0x20);
    uintptr_t size=(uintptr_t)end-(uintptr_t)teams;
    if(!teams || size%8 || size>8*FM24_PROGRESSION_AI_CAPACITY) return 0;
    unsigned players=0;
    for(size_t off=0;off<size;off+=8) {
        if(g_stopping || revision!=atomic_load(&career_revision)) break;
        players+=growth_roster(pe_ptr(teams,off),revision);
    }
    return players;
}
#ifndef EP_GROWTH_TEST
static SRWLOCK assignment_lock=SRWLOCK_INIT;
static void growth_assign(void *manager,void *group) {
    InterlockedIncrement(&g_inflight);
    uint32_t rev=atomic_load(&career_revision);
    CareerWorld before=career_current();
    FN(0x2d22310,void (*)(void *,void *))(manager,group);
    if(!g_stopping && before.game && group && rev) {
        AcquireSRWLockExclusive(&assignment_lock);
        if(career_same(before,career_current())) {
            unsigned n=growth_group(group,rev);
            static _Atomic unsigned count;
            if(n && atomic_fetch_add(&count,1)<24) diag("CAREER AI assignment group players=%u revision=%u",n,rev);
        }
        ReleaseSRWLockExclusive(&assignment_lock);
    }
    InterlockedDecrement(&g_inflight);
}
#endif
static void growth_update(PePtr p,uint8_t flag,uint8_t final) {
    InterlockedIncrement(&g_inflight);
    Growth current={0},*prior=growth;
    growth=growth_prepare(&current,p,NULL)?&current:NULL;
    FN(0x4f70400,void (*)(PePtr,uint8_t,uint8_t))(p,flag,final);
    if(growth && (growth->gains || growth->rehab) && atomic_fetch_add(&growth_samples[growth->human],1)<48)
        diag("CAREER growth side=%s uid=%u revision=%u union=%u gain=%u ip=%u oop=%u focus=%u id=%d rehab=%u",
            growth->human?"human":"ai",growth->uid,growth->revision,growth->plan.union_n,
            growth->gains,growth->ip,growth->oop,growth->focus,growth->plan.focus_id,growth->rehab);
    growth=prior;
    InterlockedDecrement(&g_inflight);
}
static bool growth_target(PePtr person,unsigned attr) {
    if(!growth || growth->person!=person) return FN(0x393ad30,bool (*)(void *,unsigned))(person,attr);
    return !growth->plan.is_rehab && (growth->plan.focus_mask&fm24_progression_attribute_bit(attr))!=0;
}
static const uint8_t growth_representative[FM27_TRAINING_FOCUS_COUNT] = {
        53, 61, 51, 52, 49, 50, 42, 23, 45, 53, 61, 51, 52, 17, 15, 37, 16,
        24, 20, 68, 21, 67, 17, 22, 15, 37, 24, 20, 18, 36, 27, 34, 30,
    };
static bool growth_operation(unsigned op,EpRegisters *f) {
    Growth *g=growth;
    if(!g || !g->active) return false;
    Fm24ProgressionPlan *p=&g->plan;
    /* 2904430 splits specialized and automatic rehab. Keep all native
     * injury-duration checks and the cap at the outstanding deficit. */
    if(op>=12 && op<=15) {
        if((PePtr)f->r13!=g->player || !p->is_rehab || !p->focus_mask) return false;
        bool specialized=op<=13;
        unsigned attr=specialized?((PePtr)f->rsi)[2*f->rdi]:((PePtr)f->r14)[2*f->rdi-2];
        bool hit=(p->focus_mask&fm24_progression_attribute_bit(attr))!=0;
        if(op==12) {
            g->specialized_rehab=true;
            if(!hit) f->rcx=f->rax;
            return hit;
        }
        if(!hit || (!specialized && g->specialized_rehab)) return false;
        unsigned budget=(uint8_t)(op==15?f->rsi:f->rax);
        int n=(int)roundf((float)budget*(float)p->focus_scale);
        if(n>INT8_MAX) n=INT8_MAX;
        if(op==15) f->rsi=n;else f->rax=n;
        ++g->rehab;
        return true;
    }
    if(op==8) {
        if((PePtr)f->r13!=g->player) return false;
        f->rdi=p->union_n;
        return true;
    }
    unsigned attr=(uint8_t)f->r14;
    Fm24ProgressionTarget kind=fm24_progression_target(p,attr);
    if(op==9) {
        if((PePtr)f->rdi!=g->player) return false;
        ((PePtr)f->rbp)[0x674]=kind==FM24_PROGRESSION_FOCUS && !p->is_rehab;
        f->r12=kind==FM24_PROGRESSION_IP || kind==FM24_PROGRESSION_OOP;
        return true;
    }
    if(op==11) {
        if(!p->focus_mask || (unsigned)p->focus_id>=FM27_TRAINING_FOCUS_COUNT || p->is_rehab) return false;
        f->rbx=growth_representative[p->focus_id];
        return true;
    }
    if(op!=10) return false;
    int bonus=(uint8_t)f->rdx;
    float mult=f->x[0].lo;
    unsigned intensity=((PePtr)f->rbp)[0x58c];
    ++g->gains;
    if(kind==FM24_PROGRESSION_FOCUS && !p->is_rehab) {
        ++g->focus;
        fm24_progression_scale_native((float)p->focus_scale,&mult,&bonus);
    } else if(kind==FM24_PROGRESSION_OOP && intensity<=2) {
        ++g->oop;
        static const float multiplier[]={1.5f,2.f,3.f};
        static const int add[]={3,6,8};
        mult=multiplier[intensity];bonus=add[intensity];
    } else if(kind==FM24_PROGRESSION_IP) ++g->ip;
    f->x[0].lo=mult;
    f->rdx=(f->rdx&~(uintptr_t)255)|(uint8_t)bonus;
    return true;
}
