/* UI thread owns the writable FMPRROL1 store. pe_publish_board makes an
 * immutable, tactic-local copy. Closing a widget never retracts a valid XI. */
static bool ui_exact(const void *,uint32_t);
static void *ui_link(void *,unsigned);
static void *ui_viewer_team(void *);
static Fm24TacticsRoleStore ep_roles;
static bool ep_loaded, ep_dirty;
static PePtr ep_db;
static uint32_t ep_context_slot=UINT32_MAX;

static unsigned ep_last_slot(uint32_t team);
static Fm24TacticsRoleStore *ep_edit_store(void) {
#ifdef FM24_MATCH_UI
    if(g_ui_oop_kind==2) return ui_mm_ready()?&ui_match.live.roles:NULL;
#endif
    return &ep_roles;
}
static bool ep_attach(void) {
#ifdef _WIN32
    if(!career_sync()) return false;
#endif
    void *t=g_ui_oop_source?g_ui_oop_source:ui_pitch_tactic_raw(g_ui_left_pitch);
    if(!t || !is_readable(t,0x1391)) return false;
    PePtr db=ui_viewer_team(ui_link(t,0x4ab0));
    if(!ui_exact(db,0x5a78848)) return false;
    uint32_t team=rd_u32(db+12), slot=rd_byte((PePtr)t+0x1390);
    if(getenv("FM24PRO_TEAM_ID")) team=g_ui_team_id;
    if(getenv("FM24PRO_TACTIC_SLOT") || slot>2) slot=g_ui_tactic_slot;
    if(!team || team==UINT32_MAX) return false;
    if(g_ui_oop_kind==2) slot=ep_db==db && ep_context_slot<3?ep_context_slot:ep_last_slot(team);
    if(ep_db!=db || team!=g_ui_team_id || slot!=ep_context_slot) {
        if(ep_db && ep_db!=db) pe_publish(NULL,NULL,NULL);
        ep_db=db; ep_context_slot=slot;
        g_ui_team_id=team; g_ui_tactic_slot=slot;
        g_ui_oop_persist_loaded=false;
        memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
        g_ui_ip_slots_ready=false;
        for(int i=0;i<11;i++) {
            UiOopSlot *s=&g_ui_oop_slots[i];
            if(s->role_explicit) {
                s->role_explicit=0; s->role_word=s->role_id=s->role_mask=0;
                s->marking_target=0; s->instructions=0; s->role_key[0]=0;
            }
        }
        ui_probe("FPORT context career=%u team=%u tactic=%u db=%p",g_ui_career_id,team,slot,db);
    }
    if(!ep_loaded) {
        ep_loaded=fm24_tactics_roles_load(g_ui_oop_base,&ep_roles);
        ui_probe("FPORT FMPRROL1 load ok=%d rows=%zu",ep_loaded,ep_roles.count);
    }
    return ep_loaded;
}
static bool ep_current(const Fm24TacticsRoleRecord *r) {
    return r->career==g_ui_career_id && r->team==g_ui_team_id && r->tactic==g_ui_tactic_slot;
}
static const Fm24TacticsRoleRecord *ep_find(unsigned phase,uint32_t mask,uint32_t uid) {
    const Fm24TacticsRoleRecord *fallback=NULL;
    const Fm24TacticsRoleStore *store=ep_edit_store();
    if(!store) return NULL;
    for(size_t i=0;i<store->count;i++) {
        const Fm24TacticsRoleRecord *r=store->rows+i;
        if(!ep_current(r) || r->phase!=phase || r->position!=mask) continue;
        if(r->uid==uid) return r;
        if(!r->uid) fallback=r;
    }
    return fallback;
}
/* A saved role can become unavailable after moving the player or
 * changing the number of centre backs/DMs. Use the live, unsorted menu. */
static const Fm24TacticsRoleRecord *ep_menu_record(unsigned phase,uint32_t mask,uint32_t uid,
                                                    const Fm24TacticsRoleMenu *menu) {
    for (;;) {
        const Fm24TacticsRoleRecord *r=ep_find(phase,mask,uid);
        if(!r) return NULL;
        const Fm27PositionRole *role=fm24_tactics_role_find(menu,r->role_id,r->role_mask);
        if(role && fm24_tactics_instructions_valid(&role->instructions,r->instructions)) return r;
        if(!r->uid) return NULL;
        uid=0;
    }
}
static bool ep_save(void) {
    if(!ep_dirty || !ep_loaded) return !ep_dirty;
#ifdef _WIN32
    if(!career_sync() || !ep_loaded || !ep_dirty) return false;
#endif
    bool ok=fm24_tactics_roles_save(g_ui_oop_base,&ep_roles);
    ep_dirty=!ok;
    ui_probe("FPORT FMPRROL1 save ok=%d rows=%zu",ok,ep_roles.count);
    return ok;
}
#include "fm24pro_pi_memory.h"
static Fm24TacticsRoleRecord ep_pi_key(unsigned phase,uint32_t position,uint32_t uid) {
    return (Fm24TacticsRoleRecord){.career=g_ui_career_id,.team=g_ui_team_id,.tactic=g_ui_tactic_slot,
        .phase=phase,.position=position,.uid=uid};
}
static bool ep_record(unsigned phase,const UiOopSlot *s,uint32_t uid,Fm24TacticsRoleRecord *row) {
    if(!ep_loaded || !ep_db || !s->role_explicit || !s->mask) return false;
    int k=s->card_slot;
    void *t=phase?g_ui_oop_tactic:g_ui_oop_source;
    if(t && k>=0 && k<26) {
        int q=rd_byte((PePtr)t+0x360+0x1284+0x90*k);
        if(q<11) k=q;
    }
    if(k<0 || k>=11) return false;
    const Fm24TacticsRoleRecord *old=ep_find(phase,s->mask,uid);
    Fm24TacticsRoleRecord r={.career=g_ui_career_id,.team=g_ui_team_id,.tactic=g_ui_tactic_slot,
        .phase=phase,.position=s->mask,.slot=old && old->uid==uid?old->slot:(uint32_t)k+1,
        .uid=uid,.role_id=s->role_id,.role_mask=s->role_mask,.instructions=s->instructions,
        .marking_target=s->marking_target};
    *row=r;
    return true;
}
static bool ep_put(unsigned phase,const UiOopSlot *s,uint32_t uid) {
    Fm24TacticsRoleRecord r;
    if(!ep_record(phase,s,uid,&r)) return false;
    Fm24TacticsRoleStore *store=ep_edit_store();
    if(!store || !fm24_tactics_role_put(store,r)) return false;
    if(store==&ep_roles) ep_dirty=true;
    return true;
}
static void ep_hydrate(UiOopSlot *s,unsigned phase) {
    const Fm24TacticsRoleRecord *r=ep_find(phase,s->mask,s->uid);
    if(!r) {
        if(s->role_explicit) {
            s->role_explicit=0; s->role_id=s->role_mask=s->instructions=s->role_word=0;
            s->role_key[0]=0; s->marking_target=0;
        }
        return;
    }
    const Fm27RolePosition *p=fm27_role_position(phase,s->mask);
    if(!p) return;
    for(size_t i=0;i<p->candidate_count;i++) {
        const Fm27Role *role=&fm27_roles[p->candidates[i].role_index];
        if(role->role_id!=r->role_id || role->role_mask!=r->role_mask) continue;
        if(!fm24pro_fp_role_codes(role->key,s->mask,&s->role_code,&s->duty_code,&s->role_word)) return;
        s->role_explicit=1; s->role_id=r->role_id; s->role_mask=r->role_mask;
        s->instructions=r->instructions; s->marking_target=r->marking_target;
        snprintf(s->role_key,sizeof s->role_key,"%s",role->key);
        return;
    }
}
static void ep_publish_board(const PeBoard *input) {
    if(!ep_loaded || !ep_db || !pe_valid_board(input)) return;
    PeBoard board=*input;
    Fm24TacticsRoleStore filtered={0};
    if(ep_roles.count && !(filtered.rows=calloc(ep_roles.count,sizeof *filtered.rows))) return;
    for(size_t j=0;j<ep_roles.count;j++) if(ep_current(ep_roles.rows+j)) {
        Fm24TacticsRoleRecord r=ep_roles.rows[j]; r.tactic=0;
        filtered.rows[filtered.count++]=r;
    }
    bool match=g_ui_oop_kind==2 && atomic_load(&pe_db_team)==ep_db;
    bool ok=pe_publish_board(ep_db,&board,&filtered,match);
    ui_probe("FPORT board publish=%d match=%d team=%u tactic=%u rows=%zu",ok,match,
             g_ui_team_id,g_ui_tactic_slot,filtered.count);
    fm24_tactics_role_dispose(&filtered);
}
static bool ep_normalize_board(PeBoard *b) {
    for(int i=1;i<11;i++) if(b->position[i]==1) {
        uint32_t uid=b->uid[i];
        b->uid[i]=b->uid[0]; b->position[i]=b->position[0];
        b->uid[0]=uid; b->position[0]=1;
        break;
    }
    return pe_valid_board(b);
}
static void ep_publish(void) {
    if(!ep_db || !g_ui_oop_slots_ready || !ep_loaded) return;
    PeBoard board={.career=g_ui_career_id,.team=g_ui_team_id};
    for(int i=0;i<11;i++) {
        board.uid[i]=g_ui_oop_slots[i].uid;
        board.position[i]=g_ui_oop_slots[i].mask;
    }
    if(!ep_normalize_board(&board)) return;
    ep_publish_board(&board);
}
/* A spare slot may have a newer timestamp than the manager's primary. */
static unsigned ep_last_slot(uint32_t team) {
    (void)team;
#ifdef _WIN32
    if(!getenv("FM24PRO_TACTIC_SLOT")) return 0;
#endif
    return g_ui_tactic_slot;
}
static void ep_resume(void) {
    /* A resumed save can jump straight to a fixture. Acquire the user's
     * team via the UI only. The simulator never does filesystem I/O. */
    static uint64_t next;
    uint64_t now=GetTickCount64();
    if(now<next || !g_ui_oop_base[0] || !ui_link(g_st.img.image,0x642ed68)) return;
    next=now+2500;
    PePtr db=ui_viewer_team(NULL);
    if(!ui_exact(db,0x5a78848)) return;
    uint32_t team=getenv("FM24PRO_TEAM_ID")?g_ui_team_id:rd_u32(db+12);
    if(!team || team==UINT32_MAX || (ep_db==db && g_ui_team_id==team && atomic_load(&pe_db_team))) return;
    if(ep_db && db!=ep_db) pe_publish(NULL,NULL,NULL);
    PeBoard board={.career=g_ui_career_id,.team=team};
    unsigned slot=ep_last_slot(team);
    UiFullOopPayload payload;
    size_t n=0;
    if(!fm24pro_fp_oop2_load(g_ui_oop_base,board.career,team,slot,
            board.uid,board.position,&payload,sizeof payload,&n) || n!=sizeof payload ||
            memcmp(payload.magic,"FMOOPX2",8) || payload.version!=3 || payload.count!=11 ||
            !ep_normalize_board(&board)) return;
    if(!ep_loaded) ep_loaded=fm24_tactics_roles_load(g_ui_oop_base,&ep_roles);
    if(!ep_loaded) return;
    ep_db=db; g_ui_team_id=team; ep_context_slot=g_ui_tactic_slot=slot;
    ui_probe("FPORT resume team=%u tactic=%u rows=%zu",team,slot,ep_roles.count);
    ep_publish_board(&board);
}
static bool ep_commit(UiOopSlot *s,int phase,uint32_t uid,const Fm24TacticsRoleMenu *menu) {
    Fm24TacticsRoleRecord row;
    Fm24TacticsRoleStore next={0},*store=ep_edit_store();
    if(!store || !ep_record(phase,s,uid,&row) || !fm24_tactics_role_copy(&next,store)) return false;
    bool career=store==&ep_roles;
    bool ok=ep_pi_update(&next,row,menu);
#ifdef _WIN32
    if(ok && career) ok=career_sync() && ep_loaded && ep_current(&row);
#endif
    if(ok && career) ok=fm24_tactics_roles_save(g_ui_oop_base,&next);
    if(!ok) { fm24_tactics_role_dispose(&next); return false; }
    fm24_tactics_role_dispose(store);
    *store=next;
    if(!ep_pi_active(store,row)) ep_hydrate(s,phase);
    if(career) { ep_dirty=false; ep_publish(); }
#ifdef FM24_MATCH_UI
    else ui_mm_touch();
#endif
    return true;
}
/* Reorder only the detached XI. Every player and position must match
 * exactly once before changing even the first entry. */
static bool ep_restore_xi(const UiFullOopPayload *p) {
    if(p->count!=11) return false;
    int from[11]; unsigned used=0,assigned=0;
    UiOopSlot old[11]; memcpy(old,g_ui_oop_slots,sizeof old);
    for(int i=0;i<11;i++) {
        int dst=-1,src=-1;
        for(int k=0;k<11;k++) {
            if(old[k].mask==(p->rows[i].mask&0x7fffffffu)) dst=k;
            if(old[k].uid && old[k].uid==p->rows[i].uid) src=k;
        }
        if(dst<0 || src<0 || (used&(1u<<src)) || (assigned&(1u<<dst)) ||
           (old[src].mask==1)!=(old[dst].mask==1) ||
           old[dst].card_slot<0 || old[dst].card_slot>=26 || !ui_person_idx_ok(old[src].person_index)) return false;
        used|=1u<<src; assigned|=1u<<dst; from[dst]=src;
    }
    bool changed=false;
    for(int i=0;i<11;i++) {
        UiOopSlot *s=&g_ui_oop_slots[i];
        s->uid=old[from[i]].uid; s->person_index=old[from[i]].person_index;
        g_ui_oop_starters[s->card_slot]=s->person_index;
        changed |= ui_oop_write_formation_entry(s->card_slot,s->person_index);
    }
    if(changed) ui_oop_refresh_right_cards();
    return true;
}
