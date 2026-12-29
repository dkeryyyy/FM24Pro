/* Epic 24.4.2, MATCH_CLIENT_TACTIC. Never write the match controller's
 * own roster or its formation. Only the independently owned copy is writable. */
typedef struct {
    PeBoard board;
    PePtr formation;
    int person[11];
    unsigned row[11];
} UiMatchXi;
static struct {
    PePtr db;
    void *action,*controller,*copy,*buttons;
    unsigned disabled;
    bool updating,restoring,retry,restore_pending;
    uint32_t hidden[11];
    uint64_t next_review;
} mm;

static void ui_mm_unbind(void) {
    mm.copy=mm.buttons=NULL;
    mm.disabled=0;
}
static bool ui_mm_ready(void) {
    return ui_match.valid && mm.db==ep_db && ui_match.career==g_ui_career_id &&
        ui_match.team==g_ui_team_id && ui_match.tactic==g_ui_tactic_slot &&
        g_ui_oop_kind==2 && !g_ui_preview && mm.copy && mm.copy==g_ui_oop_tactic;
}
static void ui_mm_end(void) {
    md_dispose(&ui_match);
    memset(&mm,0,sizeof mm);
}
static void *ui_mm_parent(void) {
    if(!ui_mm_ready()) return NULL;
    void *w=g_ui_left_pitch;
    for(unsigned i=0;i<28 && w && si_is_widget(w);i++,w=si_parent(w))
        if(ui_exact(w,0x56ec9f8)) return w;
    return NULL;
}
static void ui_mm_buttons(void *panel,bool enable) {
    if(!panel || !ui_exact(panel,0x56ec9f8)) return;
    if(panel!=mm.buttons) { mm.disabled=0; mm.buttons=panel; }
    uint32_t keys[]={TAG4("conf"),TAG4("uchc")};
    for(unsigned i=0;i<2;i++) {
        void *w=ui_desc(panel,keys[i]);
        if(!w) continue;
        bool disabled=ui_bool_prop(w,TAG4("disa"),false);
        if(enable && disabled) {
            mm.disabled|=1u<<i;
            ui_role_set_bool(w,TAG4("disa"),false);
        } else if(!enable && (mm.disabled&(1u<<i)) && !disabled)
            ui_role_set_bool(w,TAG4("disa"),true);
    }
    if(!enable) mm.disabled=0;
}
static void ui_mm_touch(void) {
    if(!ui_mm_ready() || mm.restoring || ui_match.draft.applying) return;
    im_edit(&ui_match.draft);
    mm.action=NULL;
    ui_mm_buttons(ui_mm_parent(),true);
}
/* Read only scalar fields copied by the solver. No cached actor pointer
 * is followed, and no SI call or allocation occurs under pe_lock. */
static bool ui_mm_fielded(const uint32_t uid[11]) {
    if(!pe_original || pe_scope || !uid[0]) return false;
    bool match=false;
    pthread_mutex_lock(&pe_lock);
    for(int n=0;!match && n<PE_STREAMS && pe_db_team==ep_db;n++) {
        const PeState *state=&pe_streams[n].sides[PE_HUMAN];
        if(pe_read_only(&pe_streams[n]) || !state->bound || !state->ready || !state->match || pe_streams[n].published!=state->match ||
           state->board.team!=g_ui_team_id || state->board.career!=g_ui_career_id) continue;
        int i=0;
        while(i<11 && state->slots[i].uid==uid[i] && uid[i]!=UINT32_MAX &&
              !!uid[i]==!!state->slots[i].player) i++;
        match=i==11;
        if(match && pe_live.key.career && pe_streams[n].opening==pe_live.key.opening)
            pe_live.registered=true;
    }
    pthread_mutex_unlock(&pe_lock);
    return match;
}
/* A sent-off player may remain on the native roster. A missing widget
 * during layout alone does not prove a vacancy (Mac im_scan_pitch). */
static void ui_mm_scan(UiMatchXi *l) {
    void *cards=ui_pitch_cards(g_ui_left_pitch);
    unsigned count=cards?si_child_count(cards):0,visible=0,present=0;
    for(unsigned j=0;j<count && j<32;j++) {
        void *card=si_child_at(cards,j);
        if(!ui_exact(card,FM24_WIN_CARD_VT_RVA) || ui_link(card,0x1b0)!=g_ui_oop_source) continue;
        unsigned k=rd_byte(AT(card,0x1d2));
        for(unsigned i=0;i<11;i++) if(l->row[i]==k) {
            present|=1u<<i;
            if(!ui_bool_prop(card,TAG4("hidn"),false)) visible|=1u<<i;
            break;
        }
    }
    if((visible&1) && __builtin_popcount(visible)>=7) {
        uint32_t shown[11]={0};
        for(int i=0;i<11;i++) if(visible&(1u<<i)) shown[i]=l->board.uid[i];
        bool confirmed=present!=0x7ff && ui_mm_fielded(shown);
        for(int i=1;i<11;i++) {
            if(visible&(1u<<i)) mm.hidden[i]=0;
            else if(confirmed || (present&(1u<<i))) mm.hidden[i]=l->board.uid[i];
        }
    }
    for(int i=1;i<11;i++) if(mm.hidden[i] && mm.hidden[i]==l->board.uid[i]) l->board.uid[i]=0;
}
static bool ui_native_xi(PePtr t,UiMatchXi *xi,uint32_t vt) {
    if(!ui_exact(t,vt) || !is_readable(t,0x1400)) return false;
    PePtr f=ep_formation(t);
    if(!f) return false;
    xi->formation=f;
    xi->board.career=g_ui_career_id; xi->board.team=g_ui_team_id;
    unsigned used=0;
    for(unsigned i=0;i<11;i++) {
        unsigned k=FN(0x1c1f440,uint8_t (*)(PePtr,uint8_t))(t+0x360,i);
        if(k>=26 || (used&(1u<<k))) return false;
        used|=1u<<k;
        xi->row[i]=k;
        int person=xi->person[i]=(int32_t)pe_word(t,0x1398+4*k);
        if(person!=-1 && !ui_person_idx_ok(person)) return false;
        uint32_t uid=person==-1?0:ui_oop_uid_for_person_idx(person);
        if(person!=-1 && (!uid || uid==UINT32_MAX)) return false;
        xi->board.uid[i]=uid;
        xi->board.position[i]=briefing_live_mask(pe_word(f,0x38+0x48*i));
    }
    return true;
}
static bool ui_mm_read(PePtr t,UiMatchXi *xi) {
    if(!ui_native_xi(t,xi,FM24_WIN_TACTIC_MATCH_VT_RVA)) return false;
    if(t==g_ui_oop_source) ui_mm_scan(xi);
    return pe_validate_board(&xi->board,true);
}
/* Validate all destinations before touching the first row. A sent-off
 * player leaves a zero UID in a real formation slot, never a compacted XI. */
#include "fm24pro_match_rows.h"
static MdChange ui_mm_write(const UiMatchXi *l,const UiMatchXi *r,const Fm24MatchSnapshot *s,MdRows *x) {
    if(!g_ui_oop_ref_held || !mm.copy || mm.copy!=g_ui_oop_tactic || mm.copy==g_ui_oop_source ||
       l->formation==r->formation || l->board.uid[0]!=s->uid[0] || !pe_same_xi(l->board.uid,s->uid) ||
       ep_formation(g_ui_oop_tactic)!=r->formation) return MD_FAILED;
    for(int j=0;j<11;j++) {
        int k=im_index(l->board.uid,s->uid[j]);
        if((s->uid[j] && (k<0 || !ui_person_idx_ok(l->person[k]))) ||
           !pe_position(s->position[j],j) || r->row[j]>=UI_OOP_ENTRIES) return MD_FAILED;
        x->row[j]=r->row[j];
        x->person[j]=(PePtr)mm.copy+0x1398+4*r->row[j];
        x->mask[j]=r->formation+0x38+0x48*j;
        if(!is_readable(x->person[j],4) || !is_readable(x->mask[j],4)) return MD_FAILED;
        x->old[j]=r->person[j];
        x->wanted[j]=k<0?-1:l->person[k];
        memcpy(&x->prior[j],x->mask[j],4);
        if(briefing_live_mask(x->prior[j])!=r->board.position[j]) return MD_FAILED;
        x->position[j]=r->board.position[j]==s->position[j]?x->prior[j]:s->position[j];
    }
    return md_apply_rows(x,ui_oop_write_formation_entry);
}
static void ui_mm_finish_rows(const MdRows *x,bool refresh) {
    for(int i=0;i<11;i++) g_ui_oop_starters[x->row[i]]=x->wanted[i];
    if(x->applied && refresh) ui_oop_refresh_right_cards();
}
static bool ui_mm_commit(const char *reason) {
    bool ok=!mm.retry && !mm.restore_pending && ui_match.valid && mm.db && mm.db==ep_db && ui_match.team==g_ui_team_id &&
        ui_match.career==g_ui_career_id && ui_match.tactic==g_ui_tactic_slot && md_publish(&ui_match,mm.db);
    ui_probe("FPORT match commit=%d reason=%s team=%u rows=%zu",ok,reason,ui_match.team,ui_match.live.roles.count);
    if(ok) { mm.action=NULL; mm.disabled=0; }
    return ok;
}
static void ui_mm_prepare(void) {
    if(mm.updating || mm.restoring || !g_ui_oop_ref_held || !g_ui_oop_source ||
       g_ui_oop_source==g_ui_oop_tactic || !ui_exact(g_ui_oop_source,FM24_WIN_TACTIC_MATCH_VT_RVA)) return;
    PePtr db=ui_controlled_team();
    if(!db || ui_link(g_ui_oop_source,0x4ab0)!=db || !ep_attach() || ep_db!=db) {
        static unsigned misses;
        if(misses++<6) ui_probe("FPORT match waiting owner=%d viewer=%d",ui_link(g_ui_oop_source,0x4ab0)==db,db!=NULL);
        return;
    }
    bool first=!ui_match.valid || mm.db!=db || ui_match.team!=g_ui_team_id ||
        ui_match.career!=g_ui_career_id || ui_match.tactic!=g_ui_tactic_slot;
    if(first) memset(mm.hidden,0,sizeof mm.hidden);
    UiMatchXi l={0},r={0};
    if(!ui_mm_read(g_ui_oop_source,&l) || !ui_mm_read(g_ui_oop_tactic,&r) ||
       l.formation==r.formation) {
        static unsigned pending;
        if(pending++<6) ui_probe("FPORT match waiting formation left=%d right=%d independent=%d",
            l.formation!=NULL,r.formation!=NULL,l.formation!=r.formation);
        return;
    }
    EpDraft next={0};
    if(first) {
        PeBoard b=r.board,seed={0};
        pthread_mutex_lock(&pe_lock);
        if(pe_latest && pe_db_team==db && !pe_latest->match_board) seed=pe_latest->board;
        pthread_mutex_unlock(&pe_lock);
        if(seed.career!=g_ui_career_id || seed.team!=g_ui_team_id || !pe_valid_board(&seed)) {
            UiFullOopPayload p;
            size_t n=0;
            seed=(PeBoard){.career=g_ui_career_id,.team=g_ui_team_id};
            if(!fm24pro_fp_oop2_load(g_ui_oop_base,seed.career,seed.team,g_ui_tactic_slot,
                    seed.uid,seed.position,&p,sizeof p,&n) || n!=sizeof p ||
                    memcmp(p.magic,"FMOOPX2",8) || p.version!=3 || p.count!=11 || !ep_normalize_board(&seed))
                seed=(PeBoard){0};
        }
        if(!pe_valid_board(&seed)) seed=r.board;
        ImPairs pairs={0};
        memcpy(b.position,seed.position,sizeof b.position);
        if(!im_lineup(seed.uid,l.board.uid,seed.uid,b.uid,&pairs) ||
           !md_begin(&next,&b,l.board.uid,g_ui_tactic_slot,&ep_roles)) return;
        next.live.pairs=next.draft.committed.pairs=pairs;
    } else if(!md_copy(&next,&ui_match)) return;
    mm.copy=g_ui_oop_tactic;
    mm.updating=true;
    MdRows rows={0};
    bool restore=!first && mm.restore_pending;
    MdChange changed=restore ? (md_restore(&next,true)?MD_CHANGED:MD_FAILED) :
        md_lineup(&next,l.board.uid,l.board.position);
    bool bound=ui_pitch_tactic_raw(g_ui_right_pitch)==g_ui_oop_tactic;
    if(changed!=MD_FAILED && ui_mm_write(&l,&r,&next.live,&rows)!=MD_FAILED) {
        md_accept(&ui_match,&next);
        if(first) { mm.action=mm.buttons=NULL; mm.disabled=0; mm.db=db; }
        mm.retry=mm.restore_pending=false;
        ui_mm_finish_rows(&rows,bound);
        g_ui_oop_persist_loaded=true;
        g_ui_oop_persist_dirty=false;
        g_ui_ip_slots_ready=false;
        memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
        g_ui_oop_prev_valid=ui_read_formation_entries(g_ui_oop_source,g_ui_oop_prev_left);
        ui_probe("FPORT match bind team=%u initial=%d lineup=%d rows=%zu",ui_match.team,first,changed,ui_match.live.roles.count);
        if(first) {
            bool vacancy=false;
            for(int j=1;j<11;j++) vacancy|=!l.board.uid[j];
            if(vacancy || !atomic_load(&pe_db_team)) ui_mm_commit("initial");
            else (void)ui_mm_fielded(l.board.uid); /* confirm the live session for archiving */
        }
    } else { md_dispose(&next); mm.retry=true; mm.copy=NULL; }
    mm.updating=false;
}
static void ui_mm_sync(bool changed) {
    if(mm.updating || mm.restoring || !ui_mm_ready() || !g_ui_oop_persist_loaded ||
       ui_match.draft.applying || (ui_match.draft.cancelling && !mm.restore_pending) ||
       ui_pitch_tactic_raw(g_ui_left_pitch)!=g_ui_oop_source ||
       ui_pitch_tactic_raw(g_ui_right_pitch)!=g_ui_oop_tactic) return;
    int32_t current[26];
    if(!ui_read_formation_entries(g_ui_oop_source,current)) { mm.retry=true; return; }
    bool roster_changed=!g_ui_oop_prev_valid || memcmp(current,g_ui_oop_prev_left,sizeof current)!=0;
    if(!changed && !roster_changed && !mm.retry && !mm.restore_pending) {
        bool pending=memcmp(ui_match.draft.committed.left,ui_match.live.left,sizeof ui_match.live.left)!=0;
        uint64_t now=GetTickCount64();
        if(!pending || now<mm.next_review) { ui_depth_sync(false); return; }
        mm.next_review=now+250;
    }
    UiMatchXi l={0},r={0};
    if(!ui_mm_read(g_ui_oop_source,&l) || !ui_mm_read(g_ui_oop_tactic,&r)) { mm.retry=true; return; }
    mm.updating=true;
    bool restore=mm.restore_pending;
    bool lineup=restore || memcmp(l.board.uid,ui_match.live.left,sizeof l.board.uid);
    bool reordered=false;
    EpDraft next={0};
    MdRows rows={0};
    EpDraft *work=&ui_match;
    if(lineup) {
        if(!md_copy(&next,&ui_match)) goto failed;
        work=&next;
        if(restore) {
            if(!md_restore(work,true)) goto failed;
        } else {
            /* FM may deliver a right drag and a left substitution together. */
            reordered=md_reorder(work,&r.board);
            if(md_lineup(work,l.board.uid,l.board.position)!=MD_CHANGED) goto failed;
        }
        if(ui_mm_write(&l,&r,&work->live,&rows)==MD_FAILED) goto failed;
    } else {
        if(r.board.uid[0]!=l.board.uid[0] || !pe_same_xi(r.board.uid,l.board.uid)) goto failed;
        reordered=md_reorder(work,&r.board);
    }
    const uint32_t *before=work->draft.committed.left;
    if(!restore && !work->draft.await_close && memcmp(before,l.board.uid,sizeof l.board.uid)) {
        bool vacancy=false,incoming=false;
        for(int j=0;j<11;j++) {
            vacancy|=j && !l.board.uid[j] && before[j];
            incoming|=l.board.uid[j] && im_index(before,l.board.uid[j])<0;
        }
        uint32_t partial[11];
        bool accepted=((incoming || vacancy) && ui_mm_fielded(l.board.uid)) ||
            (!incoming && !vacancy && FN(0x1c1cd30,bool (*)(void *,void *))(AT(g_ui_oop_source,0x2460),AT(g_ui_oop_source,0x360)));
        const uint32_t *xi=accepted?l.board.uid:NULL;
        if(!xi && md_dismissals(work,mm.hidden,partial)) xi=partial;
        if(!xi && vacancy && incoming) {
            /* A removed card has no hidden UID. Accept only the vacancies
             * if a published stream confirms the rest of the original XI. */
            memcpy(partial,before,sizeof partial);
            for(int j=1;j<11;j++)
                if(!l.board.uid[j] && im_index(l.board.uid,before[j])<0) partial[j]=0;
            if(memcmp(partial,before,sizeof partial) && ui_mm_fielded(partial)) xi=partial;
        }
        if(xi && !md_rebase(work,ep_db,l.board.position,xi)) goto failed;
    }
    if(lineup) md_accept(&ui_match,&next);
    mm.retry=mm.restore_pending=false;
    if(lineup) ui_mm_finish_rows(&rows,true);
    if(restore) {
        memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
        g_ui_ip_slots_ready=false;
        ui_oop_sync_table_from_cards();
    }
    if(reordered) ui_mm_touch();
    memcpy(g_ui_oop_prev_left,current,sizeof current); g_ui_oop_prev_valid=true;
    bool repaint=changed || roster_changed || lineup || reordered;
    if(repaint) for(int k=0;k<11;k++) if(g_ui_oop_slots[k].mask) ep_hydrate(g_ui_oop_slots+k,1);
    ui_depth_sync(repaint);
    mm.updating=false;
    return;
failed:
    md_revert_rows(&rows);
    md_dispose(&next);
    mm.retry=true;
    mm.updating=false;
}
static void ui_mm_restore(bool undo) {
    if(!ui_match.valid || (!undo && !ui_match.draft.cancelling)) return;
    mm.action=NULL;
    mm.restoring=true;
    mm.restore_pending=mm.retry=true;
    EpDraft next={0};
    if(ui_mm_ready() && ui_pitch_tactic_raw(g_ui_left_pitch)==g_ui_oop_source &&
       ui_pitch_tactic_raw(g_ui_right_pitch)==g_ui_oop_tactic && md_copy(&next,&ui_match)) {
        UiMatchXi l={0},r={0};
        MdRows rows={0};
        if(md_restore(&next,undo) && ui_mm_read(g_ui_oop_source,&l) && ui_mm_read(g_ui_oop_tactic,&r) &&
           ui_mm_write(&l,&r,&next.live,&rows)!=MD_FAILED) {
            md_accept(&ui_match,&next);
            mm.restore_pending=mm.retry=false;
            ui_mm_finish_rows(&rows,true);
            memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
            g_ui_ip_slots_ready=false;
            ui_oop_sync_table_from_cards();
            for(int k=0;k<11;k++) if(g_ui_oop_slots[k].mask) ep_hydrate(g_ui_oop_slots+k,1);
            ui_depth_sync(true);
        }
    }
    md_dispose(&next);
    mm.restoring=false;
    ui_probe("FPORT match restore undo=%d visible=%d",undo,!mm.retry);
}
static bool ui_mm_event_body(void *p,uint32_t e,void *data,Fm24Ui1Handler stock) {
    bool apply=e==TAG4("aptt") || e==TAG4("cftt"),cancel=e==TAG4("cntt"),undo=e==TAG4("uchc");
    bool kill=e==TAG4("kill"),closing=kill || e==TAG4("hTMT");
    if(!g_stopping && e==TAG4("etup") && ui_mm_ready() && !mm.restoring && !mm.updating &&
       p==ui_mm_parent()) {
        bool ok=stock(p,e,data);
        if(p==ui_mm_parent()) {
            ui_mm_sync(true);
            if(ui_match.draft.dirty) ui_mm_buttons(p,true);
        }
        return ok;
    }
    if(g_stopping || !ui_match.valid || !(apply || cancel || undo || closing) ||
       (closing ? p!=mm.action : p!=ui_mm_parent())) return stock(p,e,data);
    Fm24MatchDraft *d=&ui_match.draft;
    if(!closing) {
        if(apply || undo) d->cancelling=false;
        ui_mm_sync(true);
        if(apply && (mm.retry || mm.restore_pending)) return true;
        if(apply || cancel) mm.action=p;
        if(cancel) {
            if(d->dirty || memcmp(d->committed.left,ui_match.live.left,sizeof ui_match.live.left)) im_cancel(d);
            else mm.action=NULL;
        }
        if(apply) im_apply(d);
        if(undo) { mm.restoring=true; ui_mm_buttons(p,false); }
    } else {
        ImCloseAction a=im_close(d,kill);
        if(kill) mm.action=NULL;
        if(a==IM_COMMIT) ui_mm_commit("close");
        if(a==IM_DISCARD) ui_mm_restore(false);
    }
    bool handled=stock(p,e,data);
    if(undo) { mm.restoring=false; if(handled) ui_mm_restore(true); }
    if(cancel && !handled) { d->cancelling=false; mm.action=NULL; }
    if(apply && im_finish_apply(d,handled)) ui_mm_commit("apply");
    if(apply && !handled) mm.action=NULL;
    ui_probe("FPORT match event=%08x handled=%d dirty=%d await=%d cancel=%d",e,handled,d->dirty,d->await_close,d->cancelling);
    return handled;
}
static bool ui_mm_event(void *p,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    bool ok=ui_mm_event_body(p,e,data,FN(0x715fc0,Fm24Ui1Handler));
    InterlockedDecrement(&g_inflight);
    return ok;
}
static bool ui_mm_continue(void *p,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    if(!g_stopping) {
        Fm24MatchDraft *d=&ui_match.draft;
        if(e==TAG4("MTMc")) {
            mm.controller=p;
            if(d->applying || d->cancelling) d->continued=true;
        }
        if(e==TAG4("kill") && p==mm.controller) {
            mm.controller=NULL;
            if(ui_match.valid && !mm.action && !d->cancelling && !d->applying && !d->await_close &&
               (d->dirty || memcmp(d->committed.left,ui_match.live.left,sizeof ui_match.live.left)))
                ui_mm_commit("return");
        }
    }
    bool ok=FN(0x6ae950,Fm24Ui1Handler)(p,e,data);
    InterlockedDecrement(&g_inflight);
    return ok;
}
