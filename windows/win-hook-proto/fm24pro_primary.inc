/* Editable career tactic only. Never change the vector, opposition board,
 * match-specific owner or either detached copy. CLIENT_TACTIC::+58 returns
 * false, unlike the match subclass. */
static bool primary_owner(PePtr t) {
    if(g_stopping || !t || t==g_ui_oop_tactic || g_ui_preview ||
       !ui_exact(t,FM24_WIN_TACTIC_CLIENT_VT_RVA) || !is_readable(t,0x4ab8)) return false;
    PePtr team=pe_ptr(t,0x4ab0);
    return ui_exact(team,0x5a78848) && team==ui_controlled_team() && (team[0x2e]&1);
}
/* 244d91..244df1 copies this manager vector and the selection into
 * the editor. 3743c82..3743c93 checks the same field on TEAM lookup.
 * The offsets differ by 16 bytes from the arm64 manager record. */
static bool primary_vector(PePtr record,unsigned at,const char *kind) {
    PePtr first=pe_ptr(record,at),end=pe_ptr(record,at+8);
    uintptr_t bytes=(uintptr_t)end-(uintptr_t)first;
    if(!first || !bytes || bytes>24 || bytes%8 || !is_readable(first,bytes) || !pe_ptr(first,0)) return false;
    if(record[at+24]) {
        ui_probe("FPORT primary %s slot=%u count=%u -> 0",kind,record[at+24],(unsigned)bytes/8);
        record[at+24]=0;
    }
    return true;
}
/* TPTI: 2f19b99 -> 38fd4e0 -> 17d4ad70. TEAM resolves the human
 * manager; 38f0760 matches its PERSON (+450) to the training map.
 * 4eb11dd returns node+28 and 17d4ada7 reads value+51. Repeat only
 * the lookup so a missing TEAM can never cause an insertion. */
static bool primary_training(PePtr tm,PePtr human,PePtr team) {
    if(!ui_exact(tm,0x5b04b38) || !is_readable(tm,0x30) ||
       !ui_exact(human,0x5a6a318) || !ui_exact(human+0x450,0x5a6a388) ||
       !team || team!=ui_controlled_team()) return false;
    PePtr first=pe_ptr(tm,0x20),end=pe_ptr(tm,0x28);
    uintptr_t size=(uintptr_t)end-(uintptr_t)first;
    if(!first || !size || size>256*8 || size%8 || !is_readable(first,size)) return false;
    for(unsigned off=0;off<size;off+=8) {
        PePtr map=pe_ptr(first,off);
        if(!map || !is_readable(map,0x70) || pe_ptr(map,0x68)!=human+0x450) continue;
        PePtr head=ui_link(map,0x40),node=ui_link(head,8);
        for(unsigned depth=0;depth<64 && node && node!=head;depth++) {
            if(!is_readable(node,0x28) || node[0x19]) break;
            PePtr key=pe_ptr(node,0x20);
            if(key==team) {
                if(!is_readable(node,0x7a)) return false;
                if(node[0x79]) {
                    ui_probe("FPORT primary training slot=%u -> 0",node[0x79]);
                    node[0x79]=0;
                }
                return true;
            }
            node=pe_ptr(node,(uintptr_t)key<(uintptr_t)team?0x10:0);
        }
    }
    return false;
}
static void primary_manager(PePtr team) {
    if(g_stopping || !ui_exact(team,0x5a78848) || !is_readable(team,0x88) || !(team[0x2e]&1) ||
       team[0x2f] || !pe_ptr(team,0x30) || !ui_link(g_st.img.image,0x642dee0)) return;
    PePtr record=FN(0x3745030,PePtr (*)(PePtr))(team);
    bool valid=record && is_readable(record,0x102a) && primary_vector(record,0x1010,"manager");
    bool trained=valid && primary_training(ui_link(g_st.img.image,0x63651c8),
        FN(0x38f6250,PePtr (*)(PePtr))(team),team);
    static unsigned seen;
    if(seen++<12) ui_probe("FPORT primary manager team=%u found=%d training=%d",pe_word(team,12),valid,trained);
}
static bool primary_lock(PePtr t) {
    return primary_owner(t) && primary_vector(t,0x1378,"editor");
}
static void primary_select(PePtr owner,uint8_t slot,uint8_t update,uint8_t swap) {
    InterlockedIncrement(&g_inflight);
    if(!slot || !primary_lock(owner))
        FN(0x229710,void (*)(PePtr,uint8_t,uint8_t,uint8_t))(owner,slot,update,swap);
    else ui_probe("FPORT primary rejected slot=%u swap=%u",slot,swap);
    InterlockedDecrement(&g_inflight);
}
static void primary_shape(PePtr owner,uint8_t slot,uint8_t shape) {
    InterlockedIncrement(&g_inflight);
    if(!slot || !primary_owner(owner)) FN(0x23da30,void (*)(PePtr,uint8_t,uint8_t))(owner,slot,shape);
    InterlockedDecrement(&g_inflight);
}
static void primary_set(PePtr owner,uint8_t slot,void *shape) {
    InterlockedIncrement(&g_inflight);
    if(!slot || !primary_owner(owner)) FN(0x23dc70,void (*)(PePtr,uint8_t,void *))(owner,slot,shape);
    InterlockedDecrement(&g_inflight);
}
/* Use the exact constructor, allocation size and single-element destroy
 * path of the native formation-vector initializer at 11dd1fa0. */
static PePtr primary_empty(void) {
    PePtr f=FN(0x54e8a4c,PePtr (*)(size_t))(0x478);
    uint32_t shape=0x218;
    if(f) FN(0xc1e50,void (*)(PePtr,const uint32_t *,bool))(f,&shape,true);
    return f;
}
static void primary_dispose(PePtr f) {
    if(!f) return;
    PePtr item=f,*it=NULL;
    struct { PePtr *begin,*end,*cap; } v={&item,&item+1,&item+1};
    FN(0x1bf78c0,void *(*)(void *,void *,void *,void *))(&v,&it,v.begin,v.end);
}
static void primary_clear(PePtr owner,uint8_t slot) {
    InterlockedIncrement(&g_inflight);
    if(!primary_owner(owner)) FN(0x232fc0,void (*)(PePtr,uint8_t))(owner,slot);
    else if(!slot && primary_lock(owner)) {
        if(pe_ptr(owner,0x1380)==pe_ptr(owner,0x1378)+8)
            FN(0x232fc0,void (*)(PePtr,uint8_t))(owner,0);
        else {
            PePtr f=primary_empty();
            if(f) FN(0x23dc70,bool (*)(PePtr,uint8_t,PePtr))(owner,0,f);
            primary_dispose(f);
        }
    }
    InterlockedDecrement(&g_inflight);
}
static bool primary_import(PePtr owner,void *record) {
    InterlockedIncrement(&g_inflight);
    bool rejected=primary_lock(owner) && record && ui_number(record,TAG4("tacs"))!=0;
    bool ok=!rejected && FN(0x22b640,bool (*)(PePtr,void *))(owner,record);
    InterlockedDecrement(&g_inflight);
    return ok;
}
static void primary_name(PePtr formation,char name[256]) {
    if(!formation) return;
    PePtr str=NULL;
    FN(0x1bfcdf0,void *(*)(PePtr,PePtr *,bool))(formation,&str,false);
    if(!str) return;
    uint32_t n=rd_u32(str);
    if(n && n<256 && is_readable(str+4,n)) {memcpy(name,str+4,n);name[n]=0;}
    FN(0x192e8a0,SiDestroy)(&str);
}
static void primary_saved_name(uint32_t team,char name[256]) {
    UiFullOopPayload p;
    PeBoard saved={.career=g_ui_career_id,.team=team};
    size_t n=0;
    if(!fm24pro_fp_oop2_load(g_ui_oop_base,g_ui_career_id,team,0,saved.uid,saved.position,
       &p,sizeof p,&n) || n!=sizeof p || memcmp(p.magic,"FMOOPX2",8) ||
       p.version!=3 || p.count!=11 || !ep_normalize_board(&saved)) return;
    PePtr f=primary_empty();
    if(!f) return;
    for(unsigned i=0;i<11;i++) {
        memcpy(f+0x38+0x48*i,&saved.position[i],4);
        for(unsigned j=0;j<11;j++) if((p.rows[j].mask&0x7fffffff)==saved.position[i] && p.rows[j].role_word) {
            memcpy(f+0x30+0x48*i,&p.rows[j].role_word,8);break;
        }
    }
    primary_name(f,name);
    primary_dispose(f);
}
static __attribute__((noinline,used)) void *primary_overview_ui(void *entity,PePtr *out,void *panel) {
    InterlockedIncrement(&g_inflight);
    void *ret=FN(0xacae0,void *(*)(void *,PePtr *))(entity,out);
    static _Thread_local bool busy;
    if(!busy && !g_stopping && out && *out && ui_exact(panel,0x5794928)) {
        busy=true;
        void *label=ui_desc(panel,TAG4("fmPh"));
        if(label && career_sync() && primary_lock(*out)) {
            char ip[256]="—",oop[256],text[560];
            PePtr team=pe_ptr(*out,0x4ab0);
            primary_manager(team);
            primary_name(ep_formation(*out),ip);
            snprintf(oop,sizeof oop,"%s",ip);
            if(ep_db==team && !g_ui_tactic_slot && g_ui_oop_kind!=2 && g_ui_oop_slots_ready &&
               g_ui_oop_tactic && ep_formation(g_ui_oop_tactic))
                primary_name(ep_formation(g_ui_oop_tactic),oop);
            else primary_saved_name(pe_word(team,12),oop);
            snprintf(text,sizeof text,"有球：%s    |    无球：%s",ip,oop);
            ui_role_set_str(label,TAG4("text"),text);
            ui_probe("FPORT primary overview %s",text);
        }
        busy=false;
    }
    InterlockedDecrement(&g_inflight);
    return ret;
}
/* The original caller keeps TRAINING_OVERVIEW_PANEL in RSI. */
static __attribute__((naked,noinline)) void *primary_overview(void *entity,PePtr *out) {
    __asm__("movq %rsi,%r8\n jmp primary_overview_ui");
}
