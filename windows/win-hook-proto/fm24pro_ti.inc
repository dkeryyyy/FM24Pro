/* af2aa6 -> af6cf0 asks for "tactics_team_strategies_container" (5767807).
 * Factory 55a64a8[1], not the separate team instructions overview class. */
typedef struct {
    void *overview,*panel,*owner,*labels[2];
    uint32_t phase;
    unsigned slot;
    char summary[2][FM24_TI_SUMMARY_CAPACITY];
} UiTi;
static _Thread_local UiTi ti;
static _Thread_local unsigned ti_refresh_depth;
static _Thread_local bool ti_factory_scope,ti_painting,ti_switching;
static PePtr ep_formation(PePtr);
static bool ui_ti_owner(void *overview) {
    if (!ui_exact(overview,0x5767498)) return false;
    void *owner=ui_link(overview,0x160);
    if (!owner || owner==g_ui_oop_tactic || !is_readable(owner,0x1391) ||
        rd_byte(AT(owner,0x1390))>=3) return false;
    /* Mac ti_active_context: accept the human match owner even before
     * fmP2 is ready. No summary, draft or edit may target the right copy. */
    if (ui_exact(owner,FM24_WIN_TACTIC_MATCH_VT_RVA)) {
        void *team=ui_link(owner,0x4ab0);
        return ui_match_ti_ready && team && team==ui_controlled_team() && ep_formation(owner);
    }
    return ui_exact(owner,FM24_WIN_TACTIC_CLIENT_VT_RVA);
}
static bool ui_ti_same(void) {
    return ui_ti_owner(ti.overview) && ui_link(ti.overview,0x160)==ti.owner &&
           rd_byte(AT(ti.owner,0x1390))==ti.slot && ui_exact(ti.panel,0x55a5d38) &&
           ui_link(ti.panel,0x160)==ti.owner;
}
/* "hidn" doesn't distinguish a visible scrolling box from a zero-height
 * one. Observe the actual post-layout bounds; remeasure only when the
 * viewport first acquires space, the content is replaced or it was hidden. */
static _Thread_local struct {
    void *side,*viewport,*labels[2],*owner;
    bool visible_area,sized,ready;
    unsigned samples;
} ti_layout;
static float ti_height(void *p) {
    float n=0;
    if(p && is_readable(AT(p,0x6c),4)) memcpy(&n,AT(p,0x6c),4);
    return isfinite(n) && n>0 && n<32768?n:0;
}
static void *ui_ti_viewport(void *side) {
    void *vp=ui_desc(side,TAG4("fmVP"));
    return vp?vp:ui_desc(side,TAG4("TINS"));
}
static bool ui_sidebar_show(void *side,void *owner) {
    if(ti_painting || ti_refresh_depth || !ui_exact(side,0x57688c8) || si_widget_id(side)!=TAG4("Tein")) return false;
    void *bar=si_parent(side);
    if(si_widget_id(bar)!=TAG4("at02")) return false;
    /* Epic af4d46..af4d84 can hide the native TINS after our layout.
     * fmVP isolates just the FMPro cards. Accept the cached XML as well. */
    void *vp=ui_ti_viewport(side);
    void *ip=ui_desc(vp,TAG4("inpC")),*op=ui_desc(vp,TAG4("ouPC"));
    void *a=ui_desc(ip,TAG4("tiIS")),*b=ui_desc(op,TAG4("tiOS"));
    if(!a || !b) {
        /* Some binds initially create only the viewport. Allow the
         * remaining children to lay out before the next etup/layo. */
        ti_painting=true;
        ui_hide(bar,false);ui_hide(side,false);ui_hide(vp,false);
        ti_painting=false;
        ti.labels[0]=ti.labels[1]=NULL;
        ti_layout.ready=ti_layout.sized=ti_layout.visible_area=false;
        return false;
    }
    void *body=si_parent(vp);
    bool visible_area=ti_height(side)>1;
    bool sized=visible_area && ti_height(vp)>1;
    bool ready=sized && ti_height(ip)>1 && ti_height(op)>1;
    bool reset=ti_layout.side!=side || ti_layout.viewport!=vp || ti_layout.labels[0]!=a ||
        ti_layout.labels[1]!=b || (owner && ti_layout.owner!=owner);
    bool hidden=ui_bool_prop(side,TAG4("hidn"),false) || ui_bool_prop(vp,TAG4("hidn"),false) ||
        ui_bool_prop(ip,TAG4("hidn"),false) || ui_bool_prop(op,TAG4("hidn"),false);
    hidden=hidden || ui_bool_prop(bar,TAG4("hidn"),false) || ui_bool_prop(body,TAG4("hidn"),false)
        || ui_bool_prop(si_parent(ip),TAG4("hidn"),false) || ui_bool_prop(a,TAG4("hidn"),false)
        || ui_bool_prop(b,TAG4("hidn"),false);
    void *clickIP=si_parent(a),*clickOP=si_parent(b);
    hidden=hidden || ui_bool_prop(clickIP,TAG4("hidn"),false) ||
        ui_bool_prop(clickOP,TAG4("hidn"),false);
    bool transition=reset || hidden || visible_area!=ti_layout.visible_area || sized!=ti_layout.sized || ready!=ti_layout.ready;
    if(transition) ti.labels[0]=ti.labels[1]=NULL;
    if(reset) ti_layout.samples=0;
    ti_layout.side=side;ti_layout.viewport=vp;ti_layout.labels[0]=a;ti_layout.labels[1]=b;
    if(owner || reset) ti_layout.owner=owner;
    ti_layout.visible_area=visible_area;ti_layout.sized=sized;ti_layout.ready=ready;
    ti_painting=true;
    ui_hide(bar,false);ui_hide(side,false);ui_hide(body,false);
    ui_hide(si_find(side,TAG4("StMe")),false);ui_hide(vp,false);
    ui_hide(si_parent(ip),false);ui_hide(ip,false);ui_hide(op,false);
    ui_hide(clickIP,false);ui_hide(clickOP,false);
    ui_hide(a,false);ui_hide(b,false);
    ti_painting=false;
    if(transition && ti_layout.samples++<10)
        ui_probe("FPORT sidebar Tein=%d TINS=%d at02=%d xml=%u heights=%.0f/%.0f/%.0f/%.0f sized=%d",
            !ui_bool_prop(side,TAG4("hidn"),true),!ui_bool_prop(vp,TAG4("hidn"),true),
            !ui_bool_prop(bar,TAG4("hidn"),true),si_widget_id(vp)==TAG4("fmVP")?8:si_widget_id(body)==TAG4("fmS7")?7:0,
            ti_height(side),ti_height(vp),ti_height(ip),ti_height(op),ready);
    return true;
}
static void ui_ti_hide_legacy(void *container) {
    void *old=ui_desc(container,TAG4("tiLg"));
    if(!old) return;
    ui_hide(old,true);
    const uint32_t keys[]={TAG4("trSE"),TAG4("trAC"),TAG4("trAb"),
                           TAG4("tinP"),TAG4("tinO"),TAG4("tinT")};
    for(unsigned i=0;i<sizeof keys/sizeof *keys;i++) ui_hide(si_find(old,keys[i]),true);
}
static void ui_ti_summary(void *o) {
    if(ti_painting || ti_refresh_depth || !ui_ti_owner(o)) return;
    void *bar=ui_desc(o,TAG4("at02"));
    void *side=ui_desc(bar,TAG4("Tein"));
    if(!side) side=ui_desc(o,TAG4("Tein"));
    if(!ui_sidebar_show(side,ui_link(o,0x160))) return;
    void *vp=ti_layout.viewport;
    /* Changing visibility can synchronously unbind the overview. */
    if(!ui_ti_owner(o)) return;
    void *owner=ui_link(o,0x160);
    void *bits=ep_formation(owner);
    if (!bits || !is_readable(bits,sizeof(Fm24TiBits))) return;
    Fm24TiBits active; memcpy(&active,bits,sizeof active);
    char text[2][FM24_TI_SUMMARY_CAPACITY];
    fm24_ti_format_summary(active,text);
    ti_painting=true;
    unsigned restored=0,written=0;
    for (int i=0;i<2;i++) {
        if(!ui_ti_owner(o) || ui_link(o,0x160)!=owner || !si_is_widget(vp)) break;
        void *label=ui_desc(vp,i?TAG4("tiOS"):TAG4("tiIS"));
        if(!label) {ti.labels[i]=NULL;continue;}
        bool refresh=label!=ti.labels[i] || strcmp(text[i],ti.summary[i]);
        if(!refresh && !ui_text_equal(label,text[i])) {refresh=true;restored|=1u<<i;}
        if(refresh && ui_role_set_str(label,TAG4("text"),text[i])) {
            written|=1u<<i;
            ti.labels[i]=label;
            memcpy(ti.summary[i],text[i],strlen(text[i])+1);
        }
    }
    if(si_is_widget(side)) ui_ti_hide_legacy(side);
    if((written || restored) && ti_layout.samples++<10)
        ui_probe("FPORT sidebar written=%u restored=%u ready=%d",written,restored,ti_layout.ready);
    ti_painting=false;
}
/* The common pitch container can be lt00, a sibling of at02. Walk to
 * this pitch's overview, not a descendant of a stale global page. */
static void ui_sidebar_after_bind(void *root) {
    if(ti_painting || !root || g_stopping || !si_is_widget(root)) return;
    void *w=root;
    for(unsigned i=0;w && i<14;i++,w=si_parent(w)) {
        if(!ui_exact(w,0x5767498)) continue;
        if(ui_ti_owner(w)) ui_ti_summary(w);
        else ui_sidebar_show(si_find(si_find(w,TAG4("at02")),TAG4("Tein")),NULL);
        return;
    }
}
/* Both virtual refreshes can finish outside a widget event. The overview
 * also hides children after the inner refresh. Paint only after the outer
 * call, using the current tree, never a label retained across pages. */
static void ui_ti_refresh_after(void *panel,uint32_t vt) {
    if(g_stopping || ti_painting || ti_refresh_depth || !ui_exact(panel,vt)) return;
    if(vt==0x57688c8 && (si_widget_id(panel)!=TAG4("Tein") ||
       si_widget_id(si_parent(panel))!=TAG4("at02"))) return;
    ui_sidebar_after_bind(panel);
}
static void ui_ti_overview_refresh(void *o) {
    InterlockedIncrement(&g_inflight);
    ++ti_refresh_depth;
    FN(0xaf4bd0,void (*)(void *))(o);
    --ti_refresh_depth;
    ui_ti_refresh_after(o,0x5767498);
    InterlockedDecrement(&g_inflight);
}
static void ui_ti_side_refresh(void *p) {
    InterlockedIncrement(&g_inflight);
    ++ti_refresh_depth;
    FN(0xb09fa0,void (*)(void *))(p);
    --ti_refresh_depth;
    ui_ti_refresh_after(p,0x57688c8);
    InterlockedDecrement(&g_inflight);
}
static void ui_ti_display(bool trace) {
    if (ti_painting || !ti.phase || !ui_exact(ti.panel,0x55a5d38) ||
        !ui_desc(ti.panel,TAG4("tiCr"))) return;
    void *ip=ui_desc(ti.panel,TI_POSSESSION),*op=ui_desc(ti.panel,TI_DEFENDING);
    if (!ip || !op) return;
    ti_painting=true;
    ui_ti_hide_legacy(ti.panel);
    ui_hide(ui_desc(ti.panel,TAG4("trSE")),true);
    bool oop=ti.phase==TI_DEFENDING;
    ui_hide(oop?ip:op,true);
    ui_hide(oop?op:ip,false);
    if (trace) ui_probe("FPORT TI view phase=%s poSE.hidden=%d opSE.hidden=%d owner=%d match=%d",
        oop?"opSE":"poSE",ui_bool_prop(ip,TAG4("hidn"),false),
        ui_bool_prop(op,TAG4("hidn"),false),ui_ti_same(),ui_exact(ti.owner,FM24_WIN_TACTIC_MATCH_VT_RVA));
    ti_painting=false;
}
static void *ui_full_ti_factory_detour(void *factory,void *store) {
    InterlockedIncrement(&g_inflight);
    void *iface=FN(0x1431f0,void *(*)(void *,void *))(factory,store);
    if (iface && !g_stopping && ti_factory_scope) {
        void *panel=(unsigned char *)iface-0x40;
        bool ok=ui_exact(panel,0x55a5d38) && ui_role_set_str(panel,TAG4("file"),
            "tactics/fmpro team strategies container");
        if (ok) ti.panel=panel;
        ui_probe("FPORT TI factory=1431f0 class=%x file=%d",ui_vtable_rva(panel),ok);
    }
    InterlockedDecrement(&g_inflight);
    return iface;
}
static bool ui_ti_overview(void *o,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    if (ui_is_teardown_event(e) && ti.overview==o) ti=(UiTi){0};
    bool before=ti_factory_scope;
    bool enter=!g_stopping && e==TAG4("teIn") && ui_ti_owner(o) && ui_desc(o,TAG4("tiIS"));
    if (!g_stopping && e==TAG4("teIn") && !enter)
        ui_probe("FPORT TI teIn ignored overview=%x owner=%x ready=%d marker=%d slot=%u",
            ui_vtable_rva(o),ui_vtable_rva(ui_link(o,0x160)),(int)ui_match_ti_ready,ui_desc(o,TAG4("tiIS"))!=NULL,
            ui_link(o,0x160)?(unsigned)rd_byte(AT(ui_link(o,0x160),0x1390)):255u);
    if (enter) {
        const UiFullValue *value=ui_value(data,TAG4("indx"));
        typedef bool (*SiEquals)(const void *,uint32_t);
        uint32_t idx=!value?0:FN(0x197e1e0,SiEquals)(value,TI_POSSESSION)?TI_POSSESSION:
                     FN(0x197e1e0,SiEquals)(value,TI_DEFENDING)?TI_DEFENDING:0;
        void *owner=ui_link(o,0x160);
        if (ti.overview!=o || ti.owner!=owner) ti=(UiTi){0};
        ti.overview=o; ti.owner=owner; ti.slot=rd_byte(AT(owner,0x1390));
        ti.phase=(idx==TI_POSSESSION || idx==TI_DEFENDING)?idx:0;
        ti_factory_scope=true;
        ui_probe("FPORT TI teIn indx=%08x slot=%u switch=%d match=%d",idx,ti.slot,ti_switching,ui_exact(owner,FM24_WIN_TACTIC_MATCH_VT_RVA));
    }
    bool result=FN(0xaf1f80,Fm24Ui1Handler)(o,e,data);
    ti_factory_scope=before;
    if (enter && o==ti.overview && ui_ti_owner(o)) {
        bool ip=rd_byte(AT(o,0x170)),op=rd_byte(AT(o,0x172));
        if (ip!=op && !rd_byte(AT(o,0x171))) ti.phase=ip?TI_POSSESSION:TI_DEFENDING;
        void *popup=ui_link(o,0x190);
        void *panel=ui_desc(popup,TAG4("inCO"));
        if (ui_exact(panel,0x55a5d38) && ui_desc(panel,TAG4("tiCr"))) ti.panel=panel;
        if (ui_ti_same()) ui_ti_display(true);
    }
    if (!g_stopping && !ti_painting && (enter || ui_lifecycle(e) || e==TAG4("updg") || e==TAG4("CoUp") || e==TAG4("taua") || e==TAG4("rFRM")))
        ui_ti_summary(o);
    InterlockedDecrement(&g_inflight);
    return result;
}
static bool ui_full_ti_strat_detour(void *p,uint32_t e,void *event) {
    InterlockedIncrement(&g_inflight);
    if (ui_is_teardown_event(e) && ti.panel==p) ti.panel=NULL;
    bool result=FN(0x141a30,Fm24Ui1Handler)(p,e,event);
    if (!g_stopping && p==ti.panel && !ti_painting && !ui_is_teardown_event(e) &&
        (ui_lifecycle(e) || e==TAG4("sele") || e==TAG4("UNDO") || e==TAG4("UNDN") ||
         e==TAG4("revt") || e==TAG4("posl") || e==TAG4("croC") || e==TAG4("psdC") ||
         e==TAG4("wdtC") || e==TAG4("tmWc") || e==TAG4("tmpC") || e==TAG4("cldC") ||
         e==TAG4("delC"))) {
        ui_ti_display(false);
        if (ui_ti_same()) ui_ti_summary(ti.overview);
    }
    InterlockedDecrement(&g_inflight);
    return result;
}
static bool ui_ti_has_draft(void *p) {
    uintptr_t start=(uintptr_t)ui_link(p,0x170), end=(uintptr_t)ui_link(p,0x178);
    size_t index=(uintptr_t)ui_link(p,0x188);
    return start && end>start && index<(end-start)/8 && ui_link((void *)start,index*8);
}
/* Epic 13d7f7 sends inst to dwpi BEFORE 13d86e sends tact. The
 * inst setter calls aad900 directly, bypassing the layout vtable.
 * A visible pitch then calls 3a99420 on (pitch->tactic + 360).
 * Use the same native binding as a9eae4, before the first inst. */
static _Thread_local void *ti_assigning;
static bool ui_ti_pitch_property(void *sec,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    void *pitch=AT(sec,-0x38);
    bool ready=true;
    if(key==TAG4("inst") && !ui_link(pitch,0x610)) {
        void *panel=ti_assigning;
        if(!panel && ti.panel && ui_exact(ti.panel,0x55a5d38) &&
           ui_widget_is_ancestor(ti.panel,pitch)) panel=ti.panel;
        void *owner=ui_exact(panel,0x55a5d38)?ui_link(panel,0x160):NULL;
        ready=owner && owner!=g_ui_oop_tactic && ui_exact(pitch,0x57629f8) &&
              (ui_exact(owner,FM24_WIN_TACTIC_CLIENT_VT_RVA) ||
               ui_exact(owner,FM24_WIN_TACTIC_MATCH_VT_RVA)) &&
              ui_pitch_bind_tactic_call(pitch,owner,"TI before inst") &&
              ui_link(pitch,0x610)==owner;
        ui_probe("FPORT TI inst first id=%x prebind=%d",si_widget_id(pitch),ready);
    }
    /* A teardown/empty refresh must not enter the unsafe stock setter. */
    bool result=!ready || FN(0xaad7f0,SiPropFn)(sec,key,value);
    InterlockedDecrement(&g_inflight);
    return result;
}
static void ui_ti_pitch_layout(void *pitch,bool animate) {
    InterlockedIncrement(&g_inflight);
    /* Layout can also arrive independently from the parent during load. */
    if(ui_link(pitch,0x610)) FN(0xaad900,void (*)(void *,bool))(pitch,animate);
    InterlockedDecrement(&g_inflight);
}
static bool ui_ti_property(void *sec,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    void *p=(unsigned char *)sec-0x38;
    void *previous=ti_assigning;
    if(key==TAG4("tact") && ui_exact(p,0x55a5d38)) ti_assigning=p;
    bool refresh=!g_stopping && ti_switching && ti.panel==p && key==TAG4("tact") &&
        ui_ti_same() && ui_link((void *)value,8)==ti.owner && ui_ti_has_draft(p);
    bool result=true;
    if (refresh) {
        /* 13c481 clears the undo stack before it compares tactics. On a
         * same-draft switch run only its two post-assignment refreshes. */
        FN(0x13cde0,SiDestroy)(p);
        FN(0x13e080,SiDestroy)(p);
        ui_probe("FPORT TI draft preserved");
    } else result=FN(0x13c440,SiPropFn)(sec,key,value);
    ti_assigning=previous;
    if (!g_stopping && p==ti.panel && key==TAG4("tact")) ui_ti_display(false);
    InterlockedDecrement(&g_inflight);
    return result;
}
static bool ui_ti_hit(void *screen,void *widget,TiPoint pt) {
    if (!si_is_widget(widget) || ui_link(widget,0x48)!=screen ||
        ui_bool_prop(widget,TAG4("hidn"),false)) return false;
    FN(0x114d690,void (*)(void *,void *,TiPoint *))(screen,widget,&pt);
    TiBounds box; memcpy(&box,AT(widget,0x60),sizeof box);
    return ti_hit(box,pt);
}
static bool ui_ti_cross(void *sheet,void *event) {
    if (!ti.panel || !ti.overview || ti_switching || ti_painting || !ui_ti_same() ||
        !ui_ti_has_draft(ti.panel) || ui_link(event,0x20)!=sheet ||
        !rd_byte(AT(sheet,0x171)) || (rd_byte(AT(sheet,0x7c))&32) ||
        FN(0x1975910,bool (*)(void *,uint32_t))(event,TAG4("sfmd"))) return false;
    void *o=ti.overview,*popup=ui_link(o,0x190);
    if (si_parent(popup)!=sheet || ui_desc(popup,TAG4("inCO"))!=ti.panel ||
        ui_bool_prop(sheet,TAG4("hidn"),false) || ui_bool_prop(ti.panel,TAG4("hidn"),false)) return false;
    void *screen=ui_link(sheet,0x48),*top=ui_link(screen,0x208);
    const uintptr_t wants_mouse[]={(uintptr_t)g_st.img.image+0x5586468,0x400};
    if (!si_is_widget(top) || FN(0x11ff360,void *(*)(void *,const uintptr_t *,bool))(
            top,wants_mouse,true)!=sheet) return false;
    const UiFullValue *pos=ui_value(event,TAG4("posn"));
    if (!pos || pos->storage[0]!=FN(0x106e870,uintptr_t (*)(void))() ||
        !is_readable((void *)(uintptr_t)pos->storage[1],8)) return false;
    TiPoint pt; memcpy(&pt,(void *)(uintptr_t)pos->storage[1],8);
    bool ip=rd_byte(AT(o,0x170))!=0,op=rd_byte(AT(o,0x172))!=0;
    void *host=ui_link(o,0x178);
    if (ip==op || rd_byte(AT(o,0x171)) || !host || host!=ui_desc(o,TAG4("conG")) ||
        ui_ti_hit(screen,host,pt)) return false;
    void *vp=ui_ti_viewport(ui_desc(o,TAG4("Tein")));
    if (!ui_ti_hit(screen,vp,pt) || !ui_ti_hit(screen,ui_desc(vp,ip?TAG4("ouPC"):TAG4("inpC")),pt))
        return false;
    uint64_t change[8]={0};
    FN(0x104d2a0,void (*)(void *,uint32_t,uint32_t))(change,TAG4("teIn"),0);
    ui_put_u32(change,TAG4("indx"),ip?TI_DEFENDING:TI_POSSESSION);
    ti_switching=true;
    FN(0x104f2b0,bool (*)(void *,void *))(o,change);
    ti_switching=false;
    FN(0x19732f0,SiDestroy)(change);
    return true;
}
static bool ui_ti_modal(void *sheet,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    bool cut=!g_stopping && e==TAG4("clic") && ui_ti_cross(sheet,data);
    bool result=cut || FN(0x10fa0a0,Fm24Ui1Handler)(sheet,e,data);
    InterlockedDecrement(&g_inflight);
    return result;
}
