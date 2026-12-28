/* Port of bind_native_right and career_sync in fm24_phase_inmatch_native.h.
 * Read formation rows in native order. The 26 physical entries also contain
 * the bench; they must not participate in starter membership tests. */
static bool ui_career_read(PePtr owner,UiMatchXi *xi) {
    if(!ui_native_xi(owner,xi,FM24_WIN_TACTIC_CLIENT_VT_RVA)) return false;
    for(int i=0;i<11;i++) {
        if(!pe_position(xi->board.position[i],i)) return false;
        for(int j=0;j<i;j++)
            if(xi->board.position[j]==xi->board.position[i] ||
               (xi->board.uid[i] && xi->board.uid[i]==xi->board.uid[j])) return false;
    }
    return true;
}
static bool ui_career_place(const UiMatchXi *l,const UiMatchXi *r,const PeBoard *next) {
    if(!g_ui_oop_ref_held || g_ui_preview || g_ui_oop_kind!=1 ||
       g_ui_oop_tactic==g_ui_oop_source || l->formation==r->formation ||
       ep_formation(g_ui_oop_tactic)!=r->formation || ep_formation(g_ui_oop_source)!=l->formation)
        return false;
    int person[11];
    for(int i=0;i<11;i++) {
        uint32_t uid=next->uid[i];
        int k=im_index(l->board.uid,uid);
        if(!pe_position(next->position[i],i) || r->row[i]>=26) return false;
        if(!uid) person[i]=-1;
        else if(k>=0) person[i]=l->person[k];
        else if(uid==r->board.uid[i]) person[i]=r->person[i];
        else return false;
        for(int j=0;j<i;j++) if((uid && next->uid[j]==uid) ||
            next->position[j]==next->position[i] || r->row[i]==r->row[j]) return false;
    }
    for(int i=0;i<11;i++) {
        if(next->position[i]!=r->board.position[i])
            memcpy(r->formation+0x38+0x48*i,&next->position[i],4);
        ui_oop_write_formation_entry(r->row[i],person[i]);
        g_ui_oop_starters[r->row[i]]=person[i];
    }
    return true;
}
static bool ui_career_restore(const UiMatchXi *l,const UiMatchXi *r) {
    if(!ui_full_oop2_enabled()) return true;
    PeBoard seed={.career=g_ui_career_id,.team=g_ui_team_id};
    UiFullOopPayload p={0};
    size_t n=0;
    if(!fm24pro_fp_oop2_load(g_ui_oop_base,g_ui_career_id,g_ui_team_id,g_ui_tactic_slot,
        seed.uid,seed.position,&p,sizeof p,&n)) {
        /* A locked or truncated sidecar is not an empty tactic. */
        char path[384];
        snprintf(path,sizeof path,"%s.fmpro-oop.%u.%u.%u",g_ui_oop_base,
                 g_ui_career_id,g_ui_team_id,g_ui_tactic_slot);
        wchar_t wide[PATH_MAX];
        return fm_wide(path,wide) && GetFileAttributesW(wide)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
    }
    if(n!=sizeof p || memcmp(p.magic,"FMOOPX2",8) || !p.version || p.version>3 || p.count!=11) return false;
    if(p.version<3) return true; /* legacy role migration uses the bound slots */
    if(!ep_normalize_board(&seed) || !pe_valid_board(&l->board)) return false;
    PeBoard next=seed;
    ImPairs pairs={0};
    if(!im_lineup(seed.uid,l->board.uid,seed.uid,next.uid,&pairs)) return false;
    if(!pe_valid_board(&next) || !pe_same_xi(next.uid,l->board.uid) ||
       !ui_career_place(l,r,&next)) return false;
    career_xi.restored=true;
    ui_probe("FPORT OOP2 XI restored=1 legacy=0 native=1 team=%u tactic=%u",g_ui_team_id,g_ui_tactic_slot);
    return true;
}
static bool ui_career_lineup(const UiMatchXi *l,const UiMatchXi *r) {
    if(!memcmp(career_xi.left,l->board.uid,sizeof career_xi.left)) return false;
    PeBoard next=r->board;
    uint32_t before[11],previous[11],departed[11];
    int vacancy[11];
    memcpy(before,career_xi.left,sizeof before);
    memcpy(previous,r->board.uid,sizeof previous);
    memcpy(departed,career_xi.departed,sizeof departed);
    memcpy(vacancy,career_xi.vacancy,sizeof vacancy);
    for(int i=0;i<11;i++) {
        uint32_t old=before[i];
        if(!old || im_index(l->board.uid,old)>=0) continue;
        int j=im_index(r->board.uid,old);
        if(j>=0 || departed[i]!=old) vacancy[i]=j;
        departed[i]=old;
        if(j>=0) next.uid[j]=0;
    }
    for(int i=0;i<11;i++) {
        uint32_t uid=l->board.uid[i];
        if(!uid || !departed[i]) continue;
        int j=vacancy[i];
        before[i]=departed[i];
        if(j>=0 && !next.uid[j] && im_index(next.uid,uid)<0) {
            next.uid[j]=uid;
            previous[j]=departed[i];
        }
        departed[i]=0;
    }
    bool changed=memcmp(next.uid,r->board.uid,sizeof next.uid)!=0;
    if(changed && !ui_career_place(l,r,&next)) return false;
    memcpy(career_xi.left,l->board.uid,sizeof career_xi.left);
    memcpy(career_xi.departed,departed,sizeof departed);
    memcpy(career_xi.vacancy,vacancy,sizeof vacancy);
    if(ep_loaded) {
        for(unsigned phase=0;phase<2;phase++) for(int i=0;i<11;i++) {
            Fm24TacticsRoleRecord key={.career=g_ui_career_id,.team=g_ui_team_id,.tactic=g_ui_tactic_slot,
                .phase=phase,.slot=i+1,.position=phase?next.position[i]:l->board.position[i]};
            if(im_inherit_slot(&ep_roles,key,phase?previous:before,phase?next.uid:l->board.uid))
                ep_dirty=true;
        }
        if(ep_dirty && ep_save()) ep_publish_board(&next);
    }
    ui_probe("FPORT OOP2 starters changed right_changed=%d",changed);
    return changed;
}
static void ui_career_prepare(void) {
    if(!g_ui_oop_source || g_ui_preview || !g_ui_oop_ref_held || !ep_attach()) return;
    UiMatchXi l={0},r={0};
    if(!ui_career_read(g_ui_oop_source,&l) || !ui_career_read(g_ui_oop_tactic,&r) ||
       l.formation==r.formation) {
        static unsigned gaps;
        if(gaps++<8) ui_probe("FPORT OOP2 native pending left=%p right=%p",l.formation,r.formation);
        return;
    }
    if(!career_xi.ready) {
        if(!ui_career_restore(&l,&r)) {
            static unsigned waits;
            if(waits++<8) ui_probe("FPORT OOP2 restore pending team=%u",g_ui_team_id);
            return;
        }
        memcpy(career_xi.left,l.board.uid,sizeof career_xi.left);
        career_xi.ready=true;
        if(career_xi.restored && ui_pitch_tactic_raw(g_ui_right_pitch)==g_ui_oop_tactic)
            ui_oop_refresh_right_cards();
    } else if(ui_career_lineup(&l,&r) && ui_pitch_tactic_raw(g_ui_right_pitch)==g_ui_oop_tactic)
        ui_oop_refresh_right_cards();
}
/* Cards can still carry the old owner's masks while a layout is being
 * rebuilt. Snapshot the held model, including edits on dgdp/drge. */
static bool ui_career_capture(UiOopSlot *rows) {
    UiMatchXi r={0};
    if(!career_xi.ready || !g_ui_oop_ref_held || !g_ui_oop_source ||
       ui_pitch_tactic_raw(g_ui_left_pitch)!=g_ui_oop_source ||
       ui_pitch_tactic_raw(g_ui_right_pitch)!=g_ui_oop_tactic ||
       !ui_career_read(g_ui_oop_tactic,&r)) return false;
    for(int i=0;i<11;i++) {
        UiOopSlot *s=rows+i;
        for(int j=0;j<11;j++) if(g_ui_oop_slots[j].mask==r.board.position[i] &&
                g_ui_oop_slots[j].uid==r.board.uid[i]) { *s=g_ui_oop_slots[j];break; }
        s->mask=r.board.position[i];
        s->uid=r.board.uid[i];
        s->person_index=r.person[i];
        s->card_slot=r.row[i];
    }
    return true;
}
