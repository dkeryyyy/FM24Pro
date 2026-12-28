/* Per-panel selection and score snapshots. Bind after native notifications.
 * ppov's phase buttons and fmRc are siblings, and TABLE owns its cell widgets. */
typedef struct {
    void *panel,*table,*first;
    uint32_t ref,mask;
    unsigned phase;
    Fm24Profile data;
    UiScores scores;
    bool painted;
    unsigned skipped;
    int rows;
    uint64_t sampled;
} UiProfileSlot;
static UiProfileSlot profiles[12];
static unsigned profile_hand;
static _Thread_local bool profile_busy;

static UiProfileSlot *ui_profile_slot(void *p,bool create) {
    for (size_t i=0;i<12;i++) if (profiles[i].panel==p) return &profiles[i];
    if (!create) return NULL;
    UiProfileSlot *s=&profiles[profile_hand++%12];
    *s=(UiProfileSlot){.panel=p};
    return s;
}
static uint64_t ui_profile_us(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)t.QuadPart/(g_st.qpc_per_us ? g_st.qpc_per_us:1);
}
/* Match the two live-data templates, never a scout report. Look up fmOv
 * first on the horizontal overview. ptRo is absent there by design. */
static bool ui_profile_scope(void *p) {
    uint32_t id=si_widget_id(p);
    if (id==TAG4("ppov")) return ui_desc(p,TAG4("ptRo"))!=NULL;
    return ui_desc(p,TAG4("fmOv")) || ui_desc(p,TAG4("ptRo"));
}
static void *ui_profile_cell(void *table,unsigned col,unsigned row,uint32_t id) {
    void *c=ui_cell(table,(int)col,(int)row);
    if (c && si_widget_id(c)==id) return c;
    return ui_role_find_desc(c,id,3);
}
static int ui_profile_selected(const Fm24Profile *m) {
    for (size_t i=0;i<m->total;++i) if (m->rows[i].selected) return (int)i;
    return -1;
}
static void ui_profile_choose(UiProfileSlot *s,uint32_t e,void *event) {
    Fm24Profile *m=&s->data;
    bool button=e>=TAG4("fmr1") && e<=TAG4("fmr8");
    unsigned i=button ? e-TAG4("fmr1"):UINT32_MAX;
    int prior=ui_profile_selected(m);
    if (e==TAG4("sdst")) {
        const UiFullValue *v=ui_value(event,TAG4("slct"));
        if (v && FN(0x197df70,bool (*)(const void *))(v)) {
            void *selection=FN(0x197dd50,void *(*)(const void *))(v);
            if (ui_value(selection,TAG4("indx"))) i=ui_number(selection,TAG4("indx"));
        }
    }
    if (i<m->total) fm24_profile_select(m,m->generation,i,button);
    else if (e==TAG4("slcd")) fm24_profile_deselect(m,m->generation);
    int selected=ui_profile_selected(m);
    /* sdst/slcd originate at the table: they already changed its selection.
     * Sending clear + select back to it can keep the event queue alive. */
    if (button && selected!=prior) ui_select(s->table,selected);
    if (selected!=prior || button) ui_profile_highlights(s->panel,m,selected);
}
static bool ui_profile_bind(void *p,uint32_t e,void *event) {
    if (!g_ui_fullport_ready || !ui_exact(p,FM24_WIN_UI1_POS_IND_VT_RVA) ||
        !ui_role_api_check()) return false;
    bool phase=e==TAG4("fmIP") || e==TAG4("fmOP");
    bool row=e>=TAG4("fmr1") && e<=TAG4("fmr8");
    bool select=e==TAG4("sdst") || e==TAG4("slcd");
    bool custom=phase || row || select;
    uint32_t id=si_widget_id(p);
    if (id==TAG4("ppos") || id==TAG4("ppoS") || id==TAG4("pPOS") || id==TAG4("Ppos"))
        return false;
    uint64_t start=ui_profile_us();
    UiProfileSlot *s=ui_profile_slot(p,false);
    uint32_t ref=ui_panel_person(p);
    /* Initial layout has no person. Do not hide rows or queue selection
     * changes while the rest of the player page is still being created. */
    if (!ref && (!s || !s->ref)) return false;
    uint32_t mask=rd_u32(AT(p,0x2f0));
    if (mask==UINT32_MAX) mask=0;
    unsigned target=phase ? (unsigned)(e==TAG4("fmOP")) : s?s->phase:0;
    bool same_person=s && ref==s->ref;
    bool same_source=same_person && mask==s->mask && target==s->phase;
    /* Resolve the current table through the panel, rather than relying on
     * cached widget addresses after an SI template rebuild. */
    if (same_source && s->painted && (e==TAG4("poly") || e==TAG4("layo"))) {
        ++s->skipped;
        return false;
    }
    void *table=ui_role_find_desc(p,TAG4("fmRc"),8);
    if (!ui_exact(table,0x5818778)) return false;
    if (select && ui_link(event,0x20)!=table) return false;
    if (e==TAG4("slcd") && FN(0x1975910,bool (*)(void *,uint32_t))(event,TAG4("slct")))
        return true;
    int n=ui_data_rows(table);
    if (n>8) n=8;
    if (!n) return false;
    void *first=ui_cell(table,2,0);
    if (!first) return false;
    bool rebuild=!s || s->table!=table || s->first!=first || s->rows!=n || e==TAG4("init");
    if (rebuild && !ui_profile_scope(p)) return false;
    bool ready=!rebuild && same_source && s->painted;
    if (ready && (row || select)) {
        ui_profile_choose(s,e,event);
        return true;
    }
    /* Refresh, position and colour notifications often repeat unchanged.
     * Never throttle user changes. Resample on subsequent native data
     * updates, but only rebind when the score inputs actually changed. */
    bool resample=!s || !same_person || !s->sampled ||
        ((e==TAG4("rfrs") || e==TAG4("shwn") || !s->scores.a.club) &&
         start-s->sampled>=1000000);
    if (ready && !resample) { ++s->skipped; return custom; }
    uint64_t located=ui_profile_us();
    if (!s) s=ui_profile_slot(p,true);
    if (resample) {
        UiScores now=ref ? ui_scores(ref&0x7fffff,NULL):(UiScores){0};
        s->sampled=start;
        bool equal=now.available==s->scores.available && now.a.ca==s->scores.a.ca &&
                   now.a.club==s->scores.a.club && !memcmp(&now.r,&s->scores.r,sizeof now.r);
        s->scores=now;
        if (ready && equal) { ++s->skipped; return custom; }
    }
    bool sync_phase=rebuild || target!=s->phase;
    void *ip=NULL,*op=NULL;
    if (sync_phase) {
        ip=ui_desc(p,TAG4("fmiP")); op=ui_desc(p,TAG4("fmoP"));
        if (!ip || !op) return false;
    }
    int prior=ui_profile_selected(&s->data);
    if (!same_person) s->data=(Fm24Profile){0};
    s->ref=ref; s->mask=mask; s->phase=target; s->table=table; s->first=first; s->rows=n;
    Fm24ProfileInput input={.player=ref,.phase=s->phase,.position_mask=mask,
        .ratings=s->scores.available?&s->scores.r:NULL,
        .assessment=s->scores.a.club?&s->scores.a:NULL};
    Fm24Profile *model=&s->data;
    Fm24ProfileResult status=fm24_profile_bind(model,&input);
    if (status==FM24_PROFILE_INVALID && mask && input.ratings) {
        input.position_mask=0;
        status=fm24_profile_bind(model,&input);
    }
    uint64_t ranked=ui_profile_us();
    unsigned names=0,stars=0,hints=0;
    int selected=ui_profile_selected(model);
    for (int i=0;i<n;i++) {
        bool show=(size_t)i<model->total;
        ui_role_row_set_bool(table,i,TAG4("hidn"),!show);
        if (rebuild) ui_role_row_set_u64(table,i,TAG4("id  "),(uint64_t)i);
        if (!show) continue;
        void *ws=ui_profile_cell(table,0,i,TAG4("fmS1")+i);
        void *wh=ui_profile_cell(table,1,i,TAG4("fmH1")+i);
        void *wd=ui_profile_cell(table,2,i,TAG4("fmD1")+i);
        Fm24ProfileRow *r=&model->rows[i];
        if (wd && ui_role_set_str(wd,TAG4("text"),r->name_zh)) ++names;
        if (wh) { ui_hint_record(wh,r->hint_title,r->hint_body); ++hints; }
        stars+=ui_stars(ws,r->rating);
    }
    ui_hide(table,!model->total);
    ui_hide(ui_desc(p,TAG4("inFC")),model->total!=0);
    if (sync_phase) {
        ui_role_set_bool(ip,TAG4("sltd"),!target);
        ui_role_set_bool(op,TAG4("sltd"),target!=0);
    }
    if (rebuild || selected!=prior) ui_select(table,selected);
    if (model->explicit_choice || (s->painted && (!same_person || !same_source)))
        ui_profile_highlights(p,model,model->explicit_choice?selected:-1);
    s->painted=status!=FM24_PROFILE_INVALID && names==model->total && hints==names;
    uint64_t finish=ui_profile_us();
    ui_probe("FPORT UI3 profile paint id=%08x ref=%08x pos=%x phase=%u cells=%d names=%u hints=%u stars=%u attrs=%d ca=%u club=%u selected=%d event=%08x skips=%u find_us=%llu rank_us=%llu write_us=%llu total_us=%llu",
             id,ref,model->position_mask,target,n,names,hints,stars,s->scores.available,
             s->scores.a.ca,s->scores.a.club,selected,e,s->skipped,
             (unsigned long long)(located-start),(unsigned long long)(ranked-located),
             (unsigned long long)(finish-ranked),(unsigned long long)(finish-start));
    s->skipped=0;
    return custom;
}

static bool ui_full_pos_ind_detour(void *p,uint32_t e,void *event) {
    InterlockedIncrement(&g_inflight);
    bool handled=false;
    if (ui_is_teardown_event(e) || e==TAG4("new ")) {
        UiProfileSlot *s=ui_profile_slot(p,false);
        if (s) *s=(UiProfileSlot){0};
    }
    bool custom=e==TAG4("fmIP") || e==TAG4("fmOP") ||
                (e>=TAG4("fmr1") && e<=TAG4("fmr8")) || e==TAG4("sdst") || e==TAG4("slcd");
    if (!g_stopping && custom && !profile_busy) {
        profile_busy=true;
        handled=ui_profile_bind(p,e,event);
        profile_busy=false;
    } else if (profile_busy && (e==TAG4("sdst") || e==TAG4("slcd"))) {
        UiProfileSlot *s=ui_profile_slot(p,false);
        handled=s && s->table && ui_link(event,0x20)==s->table;
    }
    bool result=handled || FN(0x9e45b0,Fm24Ui1Handler)(p,e,event);
    if (!custom && !profile_busy && !g_stopping &&
        (ui_lifecycle(e) || e==TAG4("PosS") || e==TAG4("CoUp"))) {
        profile_busy=true;
        ui_profile_bind(p,e,event);
        profile_busy=false;
    }
    InterlockedDecrement(&g_inflight);
    return result;
}
static void ui_profile_refresh(void *p,const void *object,const void *changed) {
    InterlockedIncrement(&g_inflight);
    bool paint=!profile_busy && !g_stopping;
    if (paint) profile_busy=true;
    FN(0x9e1e50,void (*)(void *,const void *,const void *))(p,object,changed);
    if (paint) {
        if(si_widget_id(p)==TAG4("ppos")) ui_scout_card(p);
        else ui_profile_bind(p,TAG4("rfrs"),NULL);
        profile_busy=false;
    }
    InterlockedDecrement(&g_inflight);
}
