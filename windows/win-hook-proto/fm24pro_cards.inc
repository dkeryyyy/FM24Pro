/* Public report surfaces use only the published opinion, never ui_scores.
 * Match the scopes in Mac role_views_native: incomplete scouting uses the
 * native role mapping and unknown/hidden labels are never filled in. */
static const Fm27Role *ui_public_best(void *entity,uint32_t mask,const UiFullValue *bit) {
    if(!entity || !mask || !bit || !bit->storage[0]) return NULL;
    uint64_t native=FN(0x197dcb0,uint64_t (*)(const void *))(bit);
    const Fm27Role *role=list_public_role(mask,native);
    bool rated=false;
    return view_rank_public(entity,mask,role,true,&rated);
}
static void ui_scout_card(void *p) {
    if(!g_ui_fullport_ready || !ui_exact(p,FM24_WIN_UI1_POS_IND_VT_RVA) ||
       si_widget_id(p)!=TAG4("ppos") || !is_readable(p,0x2f4)) return;
    void *parent=si_parent(p);
    if(!parent || si_widget_id(parent)!=TAG4("riAP")) return;
    bool report=false,card=false,scope=false;
    for(unsigned i=0;i<32 && (parent=si_parent(parent));i++) {
        if(ui_exact(parent,0x57519e8)) report=si_widget_id(parent)==TAG4("sCSB");
        if(ui_exact(parent,0x5814088)) card=report && si_widget_id(parent)==TAG4("nRec");
        if(ui_exact(parent,0x5770de8)) { scope=card; break; }
    }
    if(!scope) return;
    void *label=ui_desc(p,TAG4("roL1")),*hint=ui_desc(p,TAG4("hnt1"));
    uint32_t pos=rd_u32(AT(p,0x2f0));
    if(!ui_exact(label,0x5824808) || !ui_exact(hint,0x581d918) || !view_base(pos) ||
       ui_bool_prop(label,TAG4("hidn"),false) || !view_has_text(label)) return;
    void *entity=view_person(p,0);
    if(!entity) return;
    void *rows=view_list(ui_value(AT(entity,8),TAG4("PPPc")));
    void *row=view_count(rows)?view_record(FN(0x197ae50,SiIndexed)(rows,0)):NULL;
    const Fm27Role *role=row?ui_public_best(entity,pos,ui_value(row,TAG4("paro"))):NULL;
    view_release(entity);
    if(!role || ui_text_equal(label,role->name.chinese)) return;
    if(!ui_role_set_str(label,TAG4("text"),role->name.chinese)) return;
    ui_hint_record(hint,role->name.chinese,role->overview_hint_chinese);
    static unsigned samples;
    if(samples++<24) ui_probe("FPORT report surface=scout pos=%x role=%s",pos,role->key);
}
static void ui_hover_render(void *p,const UiFullValue *obj) {
    if(!ui_exact(p,0x574f7a8) || !obj) return;
    void *area=si_find(p,TAG4("PoRl"));
    if(!area || si_parent(area)!=p || ui_bool_prop(area,TAG4("hidn"),false)) return;
    void *pos=ui_desc(area,TAG4("PUbp")),*label=ui_desc(area,TAG4("PUrl")),*duty=ui_desc(area,TAG4("PUdl"));
    if(!ui_exact(pos,0x568fe58) || !ui_exact(label,0x5824808) || !ui_exact(duty,0x5824808) ||
       si_parent(label)!=si_parent(duty) || ui_bool_prop(label,TAG4("hidn"),false) ||
       !view_has_text(label)) return;
    uint32_t ref=ui_panel_person(p);
    if(!ref || ref!=ui_person_ref(obj)) return;
    void *entity=view_person(p,0);
    if(!entity) return;
    void *rec=AT(entity,8);
    const UiFullValue *coach=ui_value(rec,TAG4("Pbpc"));
    const UiFullValue *bit=ui_value(rec,coach && coach->storage[0]?TAG4("Pbrc"):TAG4("Pbrs"));
    uint32_t mask=(uint32_t)view_label_bits(pos,true);
    const Fm27Role *role=ui_public_best(entity,mask,bit);
    view_release(entity);
    if(!role) return;
    if(!ui_text_equal(label,role->name.chinese)) ui_role_set_str(label,TAG4("text"),role->name.chinese);
    if(!ui_text_equal(duty,"有球最佳")) ui_role_set_str(duty,TAG4("text"),"有球最佳");
    static unsigned samples;
    if(samples++<24) ui_probe("FPORT report surface=hover pos=%x role=%s",mask,role->key);
}
static void ui_hover_refresh(void *p,const void *obj,const void *change) {
    InterlockedIncrement(&g_inflight);
    FN(0x9dafb0,ViewRefresh)(p,obj,change);
    if(!g_stopping && !view_writing && g_ui_fullport_ready) {
        view_writing=true;
        ui_hover_render(p,obj);
        view_writing=false;
    }
    InterlockedDecrement(&g_inflight);
}

static _Thread_local bool ui_roster_busy;
static bool ui_roster_current(void) {
    const UiDepth *d=&ui_depth[0];
    return !g_stopping && !g_ui_preview && ep_loaded && g_ui_oop_slots_ready &&
        d->count && d->pitch && d->pitch==g_ui_left_pitch && d->owner && d->owner==g_ui_oop_source &&
        ui_pitch_tactic_raw(d->pitch)==d->owner;
}
static void *ui_roster_scope(void *cell) {
    void *list=NULL;
    for(unsigned i=0;i<32 && (cell=si_parent(cell));i++) {
        if(!list && ui_exact(cell,0x56bc168)) {
            if(si_widget_id(cell)!=TAG4("pltb")) return NULL;
            list=cell;
        }
        if(si_widget_id(cell)==TAG4("tesA")) return list;
    }
    return NULL;
}
static const UiDepthRow *ui_roster_row(int player,uint32_t mask) {
    const UiDepth *d=&ui_depth[0];
    const UiDepthRow *hit=NULL;
    for(unsigned i=0;i<d->count;i++) {
        const UiDepthRow *r=d->rows+i;
        if(r->person!=player) continue;
        if(hit || (mask && r->mask!=mask) || !r->role || r->slot<0 || r->slot>=26 ||
           ui_role_read_i32(AT(d->owner,0x1398+4*r->slot))!=player) return NULL;
        hit=r;
    }
    return hit;
}
static bool ui_roster_text(void *w) {
    /* 49f68b: objt, 49f82e: posn, 49fa6b: SuIx. Exclude substitutes. */
    if(!ui_exact(w,0x5690918) || !is_readable(w,0x7bd) || rd_byte(AT(w,0x7bc))!=0xff) return false;
    unsigned mask=rd_u32(AT(w,0x7b8));
    uint32_t ref=ui_person_ref((const UiFullValue *)AT(w,0x798));
    const UiDepthRow *row=mask && ref?ui_roster_row(ref&0x7fffff,mask):NULL;
    if(!row) return false;
    const char *name=fm27_roles[row->role->role_index].name.chinese;
    if(!name || !*name) return false;
    if(!ui_text_equal(w,name)) {
        if(!ui_role_set_str(w,TAG4("text"),name)) return false;
        ui_role_set_str(w,TAG4("atxt"),name);
        ui_role_set_str(w,TAG4("STex"),"");
        ui_role_set_str(w,TAG4("asAt"),"");
    }
    return true;
}
static bool ui_roster_stars(void *w) {
    if(!ui_exact(w,FM24_WIN_UI1_STARS_VT_RVA) || si_widget_id(w)!=TAG4("PRPr") ||
       !is_readable(w,0x3a2) || ui_bool_prop(w,TAG4("hidn"),false) ||
       (rd_byte(AT(w,0x3a0))==255 && rd_byte(AT(w,0x3a1))==255)) return false;
    UiFullValue value={0};
    uint32_t ref=view_prop(w,TAG4("objt"),&value)?ui_person_ref(&value):0;
    ui_role_val_dtor(&value);
    const UiDepthRow *r=ref?ui_roster_row(ref&0x7fffff,0):NULL;
    if(!r) return false;
    UiScores score=ui_scores(r->person,NULL);
    if(!score.available || !score.a.club) return false;
    Fm24RatingResult rating=fm24pro_fp_rate(fm27_roles[r->role->role_index].key,r->mask,&score.r,&score.a);
    if(!rating.known || !rating.code_low || rating.code_high>20) return false;
    if(rd_byte(AT(w,0x3a0))==rating.code_low && rd_byte(AT(w,0x3a1))==rating.code_high) return true;
    return ui_stars(w,rating);
}
static void ui_roster_refresh(void *button) {
    InterlockedIncrement(&g_inflight);
    FN(0x49f670,SiDestroy)(button);
    if(!ui_roster_busy && ui_roster_current() && ui_roster_scope(button)) {
        ui_roster_busy=true;
        ui_roster_text(button);
        ui_roster_busy=false;
    }
    InterlockedDecrement(&g_inflight);
}
/* Triggered only by a real left-board change. Limit work to mounted cells
 * in tesA/pltb and never retain a table row across scrolling or sorting. */
static void ui_roster_sync(void) {
    if(ui_roster_busy || !ui_roster_current()) return;
    void *squad=g_ui_container?si_find(g_ui_container,TAG4("tesA")):NULL;
    if(!squad && g_ui_container) squad=si_find(si_parent(g_ui_container),TAG4("tesA"));
    void *list=squad?si_find(squad,TAG4("pltb")):NULL;
    if(!ui_exact(list,0x56bc168)) return;
    void *root=ui_link(list,0x1a8);
    if(!ui_exact(root,0x5818778) || !ui_widget_is_ancestor(list,root)) return;
    ui_roster_busy=true;
    void *queue[512]={root};
    unsigned n=1,names=0,stars=0,budget=768;
    for(unsigned at=0;at<n && budget;at++) {
        void *node=queue[at];
        unsigned count=si_child_count(node);
        if(count>budget) count=budget;
        budget-=count;
        for(unsigned i=0;i<count;i++) {
            void *w=si_child_at(node,i);
            if(!w || si_parent(w)!=node) continue;
            if(ui_exact(w,0x5690918)) names+=ui_roster_text(w);
            else if(ui_exact(w,FM24_WIN_UI1_STARS_VT_RVA)) stars+=ui_roster_stars(w);
            else if(n<512 && si_child_count(w)) queue[n++]=w;
        }
    }
    ui_roster_busy=false;
    static unsigned log_count;
    if(log_count++<32) ui_probe("FPORT roster labels=%u stars=%u nodes=%u",names,stars,n);
}
