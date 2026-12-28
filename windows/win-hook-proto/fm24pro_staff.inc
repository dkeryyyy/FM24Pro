/* The staff page and opposition preview use the same catalogue as pe_ai_bind. */
static _Thread_local bool ep_staff_busy,ep_preview_busy;
static int ep_staff_num(void *entity,uint32_t key) {
    UiFullValue v={0}; FN(0x197d280,SiDestroy)(&v);
    SiGet get=(SiGet)ui_link(rd_ptr(entity),0x10);
    int result=get && get(entity,key,&v)?FN(0x197dc40,int8_t (*)(const void *))(&v):-1;
    ui_role_val_dtor(&v);
    return result;
}
/* PERSON::non_player at +698 is a pure adjusting thunk for both
 * staff classes. The seven signed coaching values are also read by
 * the PD property getter at 27480c0. Do not infer from a PLAYER. */
static bool ep_coaching(PePtr person,uint8_t live[7]) {
    if(!person || (!ui_exact(person,0x5a4c358) && !ui_exact(person,0x5c7ecb8))) return false;
    if(ui_link(rd_ptr(person),0x698)!=g_st.img.image+0x2120930 ||
       !ep_memory(person-4,4) || pe_word(person-4,0)) return false;
    PePtr a=person-0xf8;
    if((!ui_exact(a,0x5a4c2e8) && !ui_exact(a,0x5c7f458)) || !ep_memory(a,0x44)) return false;
    static const uint8_t order[]={34,35,39,38,37,36,51};
    for(int i=0;i<7;i++) live[i]=a[16+order[i]];
    return true;
}
static void ep_staff_draw(void *p) {
    void *box=ui_desc(p,TAG4("ptSF"));
    if(!box) return;
    void *shape=ui_desc(box,TAG4("Nppf")),*group=ui_desc(box,TAG4("ptSC")),*style=ui_desc(box,TAG4("npTs"));
    if(!shape || !group || !style) return;
    uint32_t ref=ui_panel_person(p);
    PePtr person=ref?ui_person(ref&0x7fffff):NULL;
    uint32_t uid=person?rd_u32(person+12):0;
    void *entity=uid?view_person(p,0):NULL;
    if(!entity) { ui_hide(box,true); return; }
    int native=ep_staff_num(entity,TAG4("nppt")),job=ep_staff_num(entity,TAG4("Pcjo"));
    const StaffEntry *known=staff_lookup(uid);
    char label[144]={0};
    UiFullValue v={0}; FN(0x197d280,SiDestroy)(&v);
    SiGet get=(SiGet)ui_link(rd_ptr(entity),0x10);
    bool preferred=get && get(entity,TAG4("Nppf"),&v);
    if(preferred && !known) {
        void *str=NULL;
        FN(0x197dcf0,void *(*)(const void *,void *))(&v,&str);
        const char *raw=str?FN(0x192f750,const char *(*)(void *))(&str):NULL;
        if(raw) snprintf(label,sizeof label,"%s",raw);
        FN(0x192e8a0,SiDestroy)(&str);
    }
    ui_role_val_dtor(&v); view_release(entity);
    StaffEntry entry=known?*known:staff_preferences(uid,label,NULL);
    uint8_t live[7]={0};
    bool rated=!known && ep_coaching(person,live);
    unsigned id=staff_style(&entry,rated?live:NULL,native);
    bool show=(native>=0 || (job&0xfe)==0x10) && id<STAFF_STYLES;
    ui_hide(box,!preferred && !show && !known);
    ui_hide(group,!show);
    ui_role_set_str(style,TAG4("text"),show?staff_styles[id]:"");
    if(!staff_valid(entry.ids[0]) || !staff_valid(entry.ids[1])) {ui_hide(box,true);return;}
    char text[256];
    snprintf(text,sizeof text,"有球：%s\n无球：%s",staff_shapes[entry.ids[0]].name,staff_shapes[entry.ids[1]].name);
    ui_role_set_str(shape,TAG4("text"),text);
    static unsigned samples;
    if(samples++<48) ui_probe("FPORT staff uid=%u known=%d ip=%u oop=%u style=%u live=%d",uid,!!known,entry.ids[0],entry.ids[1],id,rated);
}
static void ep_staff_refresh(void *p,const void *o,const void *change) {
    InterlockedIncrement(&g_inflight);
    bool draw=!ep_staff_busy && !g_stopping;
    if(draw) ep_staff_busy=true;
    FN(0x8798f0,ViewRefresh)(p,o,change);
    if(draw) {
        if(ui_exact(p,0x572d608)) ep_staff_draw(p);
        ep_staff_busy=false;
    }
    InterlockedDecrement(&g_inflight);
}

typedef struct {void *bar,*left,*right,*ip,*op;} EpPreview;
static bool ep_preview_widgets(void *p,EpPreview *w) {
    if(!ui_exact(p,0x5780568) || si_widget_id(p)!=TAG4("prLI")) return false;
    w->bar=ui_desc(p,TAG4("pbSw"));
    if(!w->bar) return false;
    w->left=ui_desc(w->bar,TAG4("pbIn")); w->right=ui_desc(w->bar,TAG4("pbOu"));
    w->ip=ui_desc(p,TAG4("otpc")); w->op=ui_desc(p,TAG4("pbOP"));
    return w->left && w->right && ui_pitch_known(w->ip) && ui_pitch_known(w->op);
}
static void ep_preview_select(EpPreview *w,bool oop) {
    ui_hide(w->ip,oop); ui_hide(w->op,!oop);
    ui_role_set_bool(w->left,TAG4("sele"),!oop);
    ui_role_set_bool(w->right,TAG4("sele"),oop);
}
/* 1c1f310: active formation vector, not the per-player override list. */
static PePtr ep_formation(PePtr t) {
    if(!t || !is_readable(t,0x1391)) return NULL;
    unsigned n=t[0x1390];
    PePtr b=pe_ptr(t,0x1378),e=pe_ptr(t,0x1380);
    if(n>=3 || !b || (uintptr_t)e<=(uintptr_t)b || (uintptr_t)e-(uintptr_t)b>8*16 ||
       (uintptr_t)e-(uintptr_t)b<8*(n+1) || !is_readable(b,8*(n+1))) return NULL;
    PePtr f=pe_ptr(b,n*8);
    return f && is_readable(f,0x350)?f:NULL;
}
static void ep_release_prediction(PePtr t) {
    if(t) FN(0x220dd0,SiDestroy)(t+0x38);
}
static PePtr ep_preview_copy(PePtr prediction,PePtr source,const Fm24AiPhase *phase) {
    PePtr copy=FN(0x54e8a4c,PePtr (*)(size_t))(FM24_WIN_TACTIC_COPY_SIZE);
    if(!copy) return NULL;
    FN(0x222480,SiMake)(copy,prediction);
    FN(0x220dc0,SiDestroy)(copy+0x38);
    FN(0x224230,void (*)(void *,bool,bool,bool))(copy,true,true,false);
    copy[0x356]=copy[0x35a]=0; copy[0x4b2d]=copy[0x4b2e]=1;
    PePtr f=ep_formation(copy);
    if(!f || f==source || !ui_exact(copy,FM24_WIN_TACTIC_CLIENT_VT_RVA) ||
       !ui_exact(copy+0x38,FM24_WIN_TACTIC_CLIENT_SEC_VT_RVA)) goto reject;
    for(int i=0;i<11;i++) {
        const Fm24AiSlot *s=&phase->slots[i];
        if(!pe_position(s->position,i) || !s->role_and_duty ||
           pe_word(f,0x38+i*0x48)!=pe_word(source,0x38+i*0x48)) goto reject;
        memcpy(f+0x30+i*0x48,&s->role_and_duty,8);
        memcpy(f+0x38+i*0x48,&s->position,4);
    }
    return copy;
reject:
    ep_release_prediction(copy);
    return NULL;
}
static bool ep_preview_fill(EpPreview *w,PePtr prediction) {
    if(!ui_exact(prediction,0x56086d8)) return false;
    PePtr f=ep_formation(prediction);
    if(!f) return false;
    Fm24BriefingXI xi={0};
    for(int i=0;i<11;i++) {
        xi.position[i]=briefing_live_mask(pe_word(f,0x38+0x48*i));
        if(!pe_position(xi.position[i],i)) return false;
        unsigned k=FN(0x1c1f440,uint8_t (*)(PePtr,uint8_t))(prediction+0x360,i);
        if(k<26) {
            int index=(int)pe_word(prediction,0x1398+k*4);
            PePtr person=ui_person_idx_ok(index)?ui_person(index):NULL;
            if(person) xi.uid[i]=rd_u32(person+12);
        }
    }
    uint32_t team=0,uid=ep_manager(ui_link(prediction,0x4ab0),&team);
    Fm24AiTactics phases;
    if(!briefing_resolve(uid,&xi,&phases)) return false;
    /* Keep otpc as the host's fresh IP prediction, like the live AI. */
    PePtr op=ep_preview_copy(prediction,f,&phases.out_of_possession);
    if(!op) return false;
    char left[100],right[100];
    snprintf(left,sizeof left,"有球  %s",phases.in_possession.formation);
    snprintf(right,sizeof right,"无球  %s",phases.out_of_possession.formation);
    bool ok=ui_role_set_str(w->left,TAG4("text"),left) && ui_role_set_str(w->right,TAG4("text"),right) &&
        ui_pitch_bind_tactic_call(w->op,op,"briefing");
    ep_release_prediction(op);
    ui_probe("FPORT briefing team=%u coach=%u ip=%s oop=%s bound=%d",team,uid,left,right,ok);
    return ok;
}
static void ep_preview_refresh(void *p,const void *o,const void *change) {
    InterlockedIncrement(&g_inflight);
    bool draw=!ep_preview_busy && !g_stopping;
    if(draw) ep_preview_busy=true;
    FN(0xbd25c0,ViewRefresh)(p,o,change);
    if(draw) {
        EpPreview w;
        if(ep_preview_widgets(p,&w)) {
            PePtr t=ui_pitch_tactic_raw(w.ip),previous=ui_pitch_tactic_raw(w.op);
            bool keep=previous && t && ui_link(t,0x4ab0)==ui_link(previous,0x4ab0) && !ui_bool_prop(w.op,TAG4("hidn"),true);
            bool ready=ep_preview_fill(&w,t);
            ui_hide(w.bar,!ready); ep_preview_select(&w,ready && keep);
        }
        ep_preview_busy=false;
    }
    InterlockedDecrement(&g_inflight);
}
static bool ep_preview_event(void *p,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    EpPreview w;
    bool handled=!g_stopping && !ep_preview_busy && (e==TAG4("pbSi") || e==TAG4("pbSo")) &&
        ep_preview_widgets(p,&w) && !ui_bool_prop(w.bar,TAG4("hidn"),true) && ui_pitch_tactic_raw(w.op);
    if(handled) {
        ep_preview_busy=true; ep_preview_select(&w,e==TAG4("pbSo")); ep_preview_busy=false;
    } else handled=FN(0xbd2040,Fm24Ui1Handler)(p,e,data);
    InterlockedDecrement(&g_inflight);
    return handled;
}
