/* Tactics overview of another club. Preserve the live starter order and
 * never use the writable human store to resolve or publish this board. */
typedef struct {
    PePtr db,formation;
    uint32_t coach,team;
    Fm24BriefingXI xi;
    int32_t index[11];
    uint64_t words[11];
} UiGuestInput;
typedef struct {
    UiGuestInput input;
    uint32_t pos[11];
    const Fm27PositionRole *roles[11];
    unsigned moved;
} UiGuest;
static UiGuest ui_guest;

static const Fm27PositionRole *ui_preview_role(unsigned phase,uint32_t mask) {
    if(!g_ui_preview || !g_ui_oop_tactic) return NULL;
    for(int i=0;i<11;i++) {
        if(phase && ui_guest.pos[i]==mask) return ui_guest.roles[i];
        if(!phase && ui_guest.input.xi.position[i]==mask) {
            const Fm27Role *r=list_public_role(mask,ui_guest.input.words[i]);
            if(!r) return NULL;
            Fm24TacticsRoleMenu m=fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH,mask,2,1);
            return fm24_tactics_role_find(&m,r->role_id,r->role_mask);
        }
    }
    return NULL;
}
static bool ui_guest_pair(UiGuest *g,Fm24AiTactics *phases,BriefingChoice *choice) {
    const Fm24BriefingXI *xi=&g->input.xi;
    if(!briefing_resolve_for_manager(g->input.coach,xi,phases,choice)) return false;
    const Fm24AiPhase *op=&phases->out_of_possession;
    Fm24AiCounts counts=briefing_counts(op);
    g->moved=0;
    for(int i=0;i<11;i++) {
        const Fm24AiSlot *s=op->slots+i;
        if(!xi->uid[i] || s->uid!=xi->uid[i] || !pe_position(s->position,i)) return false;
        g->pos[i]=s->position;
        g->roles[i]=pe_ai_role(s->position,s->role_key,counts.centre,counts.dms,counts.strikers);
        if(!g->roles[i]) return false;
        g->moved+=s->position!=xi->position[i];
    }
    return true;
}
static bool ui_guest_read(PePtr t,PePtr db,UiGuestInput *q) {
    q->db=db; q->coach=ep_manager(db,&q->team);
    PePtr f=q->formation=ep_formation(t);
    if(!f || !q->team) return false;
    for(unsigned i=0;i<11;i++) {
        unsigned k=FN(0x1c1f440,uint8_t (*)(PePtr,uint8_t))(t+0x360,i);
        if(k>=26) return false;
        int32_t n=(int32_t)pe_word(t,0x1398+4*k);
        if(!ui_person_idx_ok(n)) return false;
        uint32_t uid=ui_oop_uid_for_person_idx(n);
        uint32_t mask=briefing_live_mask(pe_word(f,0x38+0x48*i));
        if(!uid || uid==UINT32_MAX || !pe_position(mask,i)) return false;
        q->xi.position[i]=mask; q->xi.uid[i]=uid; q->index[i]=n;
        memcpy(&q->words[i],f+0x30+i*0x48,8);
    }
    return true;
}
static void ui_board_forget(void) {
    ui_oop_release_copy();
    g_ui_right_native_bound=false;
    g_ui_right_native_bound_pitch=NULL;
    g_ui_oop_prev_valid=g_ui_oop_slots_ready=g_ui_ip_slots_ready=false;
    g_ui_oop_persist_loaded=g_ui_oop_persist_dirty=false;
    memset(g_ui_oop_slots,0,sizeof g_ui_oop_slots);
    memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
    memset(ui_depth,0,sizeof ui_depth);
    g_ui_active_ip_mask=g_ui_active_oop_mask=0;
}
/* World/lineage is invalidated by career_sync, including same-address
 * reloads. A different left editor pointer does not constitute a new XI. */
static bool ui_career_reusable(PePtr left,PePtr team) {
    PePtr copy=g_ui_oop_tactic;
    return !g_ui_preview && g_ui_oop_kind==1 && g_ui_oop_ref_held && copy && copy!=left &&
        ui_exact(copy,FM24_WIN_TACTIC_CLIENT_VT_RVA) && ui_link(copy,0x4ab0)==team &&
        is_readable(left,0x1391) && is_readable(copy,0x1391) && left[0x1390]<3 &&
        left[0x1390]==copy[0x1390];
}
static bool ui_opposition_route(PePtr left,void *current) {
    bool career=ui_exact(left,FM24_WIN_TACTIC_CLIENT_VT_RVA);
    PePtr db=career?ui_link(left,0x4ab0):NULL;
    PePtr viewer=career?ui_controlled_team():NULL;
    if(career && (!ui_exact(db,0x5a78848) || !viewer)) return true;
    bool guest=career && viewer!=db && rd_u32(viewer+12)!=rd_u32(db+12);
    if(career && !guest) {
        if(g_ui_preview) ui_board_forget();
        g_ui_preview=false;
        primary_lock(left);
        if(g_ui_oop_tactic && ui_career_reusable(left,db)) {
            if(g_ui_oop_source!=left) {
                ui_probe("FPORT OOP2 reuse team=%u slot=%u copy=%p source=%p",
                    rd_u32(db+12),left[0x1390],g_ui_oop_tactic,left);
                g_ui_oop_source=left;
                g_ui_ip_slots_ready=false;
                memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
                ui_clear_page_depth();
            }
            return false;
        }
        if(g_ui_oop_tactic) ui_board_forget();
        return false;
    }
    if(!career && !ui_exact(left,FM24_WIN_TACTIC_MATCH_VT_RVA)) return true;
    if(g_ui_oop_tactic && (guest!=g_ui_preview || left!=g_ui_oop_source ||
       (!career && g_ui_oop_kind!=2))) ui_board_forget();
    if(!guest) {g_ui_preview=false;return false;}
    UiGuest next={0};
    g_ui_preview=true;
    if(!ui_guest_read(left,db,&next.input)) {
        if(g_ui_oop_tactic) ui_board_forget();
        g_ui_preview=true;
        static unsigned gaps;
        if(gaps++<16) ui_probe("FPORT guest pending team=%u coach=%u formation=%p",next.input.team,next.input.coach,next.input.formation);
        return true;
    }
    if(!g_ui_oop_tactic || memcmp(&ui_guest.input,&next.input,sizeof next.input)) {
        Fm24AiTactics phases={0};
        BriefingChoice choice={0};
        bool paired=ui_guest_pair(&next,&phases,&choice);
        PePtr copy=paired?ep_preview_copy(left,next.input.formation,&phases.out_of_possession):NULL;
        if(copy) for(int i=0;i<11;i++) {
            unsigned k=FN(0x1c1f440,uint8_t (*)(PePtr,uint8_t))(copy+0x360,i);
            if(k>=26 || (int32_t)pe_word(copy,0x1398+4*k)!=next.input.index[i]) {
                ep_release_prediction(copy);copy=NULL;break;
            }
        }
        if(g_ui_oop_tactic) ui_board_forget();
        g_ui_preview=true;
        ui_probe("FPORT guest team=%u coach=%u source=%s ip=%s oop=%s moved=%u paired=%d copy=%d",
            next.input.team,next.input.coach,choice.source_uid?"staff":"family",
            phases.in_possession.formation,phases.out_of_possession.formation,next.moved,paired,copy!=NULL);
        if(!copy) return true;
        ui_guest=next;
        g_ui_oop_source=left;g_ui_oop_tactic=copy;
        g_ui_oop_ref_held=true;g_ui_oop_kind=1;
        g_ui_oop_slots_ready=false;
    }
    void *right=g_ui_right_pitch,*copy=g_ui_oop_tactic;
    bool ok=(current==copy || ui_pitch_bind_tactic_call(right,copy,"guest OOP"));
    if(right==g_ui_right_pitch && copy==g_ui_oop_tactic) {
        g_ui_right_native_bound=ok;
        g_ui_right_native_bound_pitch=ok?right:NULL;
    }
    return true;
}
