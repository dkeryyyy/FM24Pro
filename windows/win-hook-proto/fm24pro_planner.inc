#include "fm24pro_planner_text.h"
/* Club squad planner only. fmSN belongs to the private sidebar. The
 * detached formation never becomes an engine board or an editable XI. */
static _Thread_local bool planner_busy,planner_drawing;
static _Thread_local PePtr planner_rendering;
static Fm24TacticsRoleStore planner_snapshot;
static uint32_t planner_revision;
typedef struct {
    PePtr owner,team;
    uint32_t positions[11];
    unsigned cb,dm;
    const Fm24TacticsRoleStore *roles;
} PlannerPitch;
static bool planner_page(PePtr page) {
    return !g_stopping && g_ui_fullport_ready && ui_exact(page,0x578add8) &&
        is_readable(page,0x2400) && (page==planner_rendering || ui_desc(page,FM24PRO_PLANNER_FMSN));
}
static bool planner_pitch(PePtr page,PlannerPitch *v) {
    PePtr owner=ui_link(page,0x21d8);
    if(!ui_exact(owner,FM24_WIN_TACTIC_CLIENT_VT_RVA) || !is_readable(owner,0x4ab8) ||
       page[0x21e8] || owner[0x1390]) return false;
    PePtr team=pe_ptr(owner,0x4ab0),form=ep_formation(owner);
    if(!form || !ui_exact(team,0x5a78848) || team!=ui_controlled_team()) return false;
    *v=(PlannerPitch){.owner=owner,.team=team};
    for(unsigned i=0;i<11;i++) {
        uint32_t m=v->positions[i]=briefing_live_mask(pe_word(form,0x38+0x48*i));
        if(!fm27_role_position(FM27_IN_POSSESSION,m)) return false;
        for(unsigned j=0;j<i;j++) if(v->positions[j]==m) return false;
        v->cb+=(m&0xfffff)==0x10;v->dm+=(m&0xfffff)==0x80;
    }
    if(ep_loaded && ep_db==team && !ep_context_slot && !ui_match.valid) v->roles=&ep_roles;
    else if(planner_revision && planner_revision==career_ui.revision) v->roles=&planner_snapshot;
    return true;
}
static int planner_slot(const PlannerPitch *v,uint32_t mask) {
    for(int i=0;i<11;i++) if(v->positions[i]==mask) return i;
    return -1;
}
static const Fm27Role *planner_role(const PlannerPitch *v,uint32_t mask) {
    int slot=planner_slot(v,mask);
    if(slot<0) return NULL;
    PePtr owner=v->owner;
    unsigned k=FN(0x1c1f440,uint8_t (*)(PePtr,uint8_t))(owner+0x360,(uint8_t)slot);
    int player=k<26?(int32_t)pe_word(owner,0x1398+k*4):-1;
    Fm24TacticsRoleRecord key={.career=g_ui_career_id,.team=pe_word(v->team,12),
        .phase=0,.position=mask,.slot=(unsigned)slot+1,
        .uid=ui_person_idx_ok(player)?ui_oop_uid_for_person_idx(player):0};
    Fm24TacticsRoleMenu menu=fm24_tactics_role_menu(FM24_ROLE_LEFT_PITCH,mask,v->cb,v->dm);
    uint64_t instructions=0;
    const Fm27PositionRole *r=v->roles?fm24_tactics_role_effective(v->roles,&menu,key,&instructions):
        (menu.count?menu.rows[0]:NULL);
    return r?&fm27_roles[r->role_index]:NULL;
}
static bool planner_caption_apply(void *label,uint32_t mask,const PlannerPitch *v) {
    if(!label || !mask) return false;
    const Fm27RolePosition *position=fm27_role_position(FM27_IN_POSSESSION,mask);
    const Fm27Role *role=planner_role(v,mask);
    char text[160];
    if(!fm24pro_planner_caption(!!position,position?position->base_index:0,mask,
                                role?role->name.chinese:NULL,text,sizeof text) || !*text) return false;
    if(!ui_text_equal(label,text)) ui_role_set_str(label,TAG4("text"),text);
    if(!ui_string_equal(label,TAG4("hint"),text)) ui_role_set_str(label,TAG4("hint"),text);
    return true;
}
/* SI's 557da0 resolves a bound Value through the viewer manager, not
 * the unfiltered PERSON database. Keep the context live until resolution. */
static void *planner_entity(void *stars,uint32_t *id) {
    UiFullValue value={0};
    void *manager=ui_link(g_st.img.image,0x63634f0),*entity=NULL;
    if(view_prop(stars,TAG4("objt"),&value) && manager && (*id=ui_person_ref(&value))) {
        struct {uint32_t id,pad; UiFullValue context;} ref={0};
        FN(0x197d280,SiDestroy)(&ref.context);
        FN(0x24d7db0,SiMake)(&ref,&value);
        FN(0x211720,void *(*)(void *,void **,void *))(manager,&entity,&ref);
        ui_role_val_dtor(&ref.context);
        if(entity && !ui_exact(entity,0x558e958)) {view_release(entity);entity=NULL;}
    }
    ui_role_val_dtor(&value);
    return entity;
}
static bool planner_rating(void *entity,const Fm27Role *role,uint32_t mask,
                           Fm27StarRange opinion,Fm27StarRange *adjusted) {
    if(!role || role->phase!=FM27_IN_POSSESSION || !fm24_report_stars_known(opinion)) return false;
    const UiFullValue *knowledge=ui_value(AT(entity,8),TAG4("PsKL"));
    Fm24Ratings r={0};
    if((knowledge && FN(0x197dc40,int8_t (*)(const void *))(knowledge)<=0) ||
       !view_public(entity,&r,false)) return false;
    const uint8_t *groups[]={role->hiPc,role->hiPa,role->inverse};
    const size_t sizes[]={role->hiPc_count,role->hiPa_count,role->inverse_count};
    for(unsigned i=0;i<3;i++) for(size_t j=0;j<sizes[i];j++)
        if(!r.attributes[groups[i][j]]) return false;
    int fam=view_fam(&r,mask);
    Fm24OverviewRoleDisplay display;
    if(!fm24_report_rank(&display,FM27_IN_POSSESSION,mask,r.attributes,r.positions,fam,opinion)) return false;
    unsigned top=display.rows[0].score;
    unsigned score=fm27_role_suitability(role,r.attributes,mask,r.positions,(unsigned)fam);
    *adjusted=fm24_report_stars(opinion,score,score>top?score:top);
    return fm24_report_stars_known(*adjusted);
}
static int planner_column(void *table,uint32_t key) {
    int col=FN(0x1164cb0,int (*)(void *,uint32_t,bool))(table,key,true);
    return col>=0 && col<256?col:-1;
}
static void planner_report_row(void *table,int row,void *entity) {
    int pc=planner_column(table,TAG4("Pbpc")),rc=planner_column(table,TAG4("Pbrc"));
    if(pc<0 || rc<0) return;
    void *pos=ui_cell(table,pc,row),*label=ui_cell(table,rc,row);
    if(!ui_exact(label,0x569fe68) || !ui_exact(pos,0x568fe58) ||
        ui_bool_prop(label,TAG4("hidn"),false) || !view_has_text(label)) return;
    uint32_t mask=(uint32_t)view_label_bits(pos,true);
    const Fm27Role *native=list_public_role(mask,view_label_bits(label,false));
    bool ranked=false;
    const Fm27Role *best=view_rank_public(entity,mask,native,true,&ranked);
    if(!best || ui_text_equal(label,best->name.chinese)) return;
    ui_role_set_str(label,TAG4("text"),best->name.chinese);
    ui_role_set_str(label,TAG4("atxt"),best->name.chinese);
    ui_role_set_str(label,TAG4("hint"),best->name.chinese);
}
static void planner_fresh(PePtr stars) {
    if(!ui_exact(stars,FM24_WIN_UI1_STARS_VT_RVA) || !is_readable(stars,0x3a0+sizeof(Fm27StarRange))) return;
    void *list=NULL;PePtr page=stars;
    for(unsigned i=0;i<32;i++) {
        page=si_parent(page);
        if(!page) return;
        if(!list && ui_exact(page,0x56bc168)) list=page;
        if(ui_exact(page,0x578add8)) break;
    }
    if(!list || !ui_exact(page,0x578add8) || si_widget_id(list)!=TAG4("pltb") ||
       !planner_page(page) || !career_sync()) return;
    void *table=ui_link(list,0x1a8);
    if(!ui_exact(table,0x5818778)) table=ui_link(list,0x1b0);
    int n=ui_data_rows(table);
    if(!n || ui_bool_prop(stars,TAG4("hidn"),false)) return;
    /* Pcac reports are handled by the list hooks after row binding. Only
     * process the live PXcS interval here, never an already decorated cell. */
    int col=planner_column(table,TAG4("PXcS"));
    if(col<0) return;
    static int next,next_n;
    if(next_n!=n) {next=0;next_n=n;}
    for(int i=0;i<n;i++) {
        int j=(next+i)%n;
        if(ui_cell(table,col,j)!=stars) continue;
        next=(j+1)%n;
        uint32_t ref=0;
        void *entity=planner_entity(stars,&ref);
        if(!entity) return;
        {
            int wide=planner_column(table,TAG4("PpsP"));
            void *viewer=wide>=0?ui_cell(table,wide,j):NULL;
            if(ui_exact(viewer,0x56bd068) &&
               ui_person_ref(FN(0x111ff80,SiIndexed)(viewer,0))!=ref) {view_release(entity);return;}
            uint32_t mask=pe_word(page,0x21ec);
            PlannerPitch view;
            const Fm27Role *role=planner_pitch(page,&view)?planner_role(&view,mask):NULL;
            Fm27StarRange from,to={0};
            memcpy(&from,stars+0x3a0,sizeof from);
            bool ok=planner_rating(entity,role,mask,from,&to);
            if(fm24pro_planner_stars_write_needed(ok,from.lower,from.upper,to.lower,to.upper))
                ok=ui_write_stars(stars,(Fm24RatingResult){.known=true,.code_low=to.lower,.code_high=to.upper});
            static unsigned log_count;
            if(log_count++<32) ui_probe("FPORT planner row=%d pos=%x role=%s native=%u..%u rated=%d final=%u..%u",
                j,mask,role?role->key:"-",from.lower,from.upper,ok,ok?to.lower:from.lower,ok?to.upper:from.upper);
        }
        view_release(entity);return;
    }
}
static bool planner_set(void *prop,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    bool ok=FN(0x11e69b0,SiPropFn)(prop,key,value);
    if(ok && !g_stopping && !planner_busy && !view_writing && key==TAG4("valu") && g_ui_fullport_ready) {
        planner_busy=true;
        planner_fresh((PePtr)prop-0x38);
        planner_busy=false;
    }
    InterlockedDecrement(&g_inflight);
    return ok;
}
static void planner_report(void *list) {
    if(!ui_exact(list,0x56bc168) || si_widget_id(list)!=FM24PRO_PLANNER_PLTB) return;
    void *table=ui_link(list,0x1a8);
    if(!ui_exact(table,0x5818778)) table=ui_link(list,0x1b0);
    int n=ui_data_rows(table);
    if(!n) return;
    int ability=planner_column(table,TAG4("Pcac"));
    if(ability<0 || planner_column(table,TAG4("Pbpc"))<0 || planner_column(table,TAG4("Pbrc"))<0) return;
    for(int j=0;j<n;j++) {
        void *star=ui_cell(table,ability,j);
        if(!ui_exact(star,FM24_WIN_UI1_STARS_VT_RVA)) continue;
        uint32_t ref=0;
        void *entity=planner_entity(star,&ref);
        if(entity) {planner_report_row(table,j,entity);view_release(entity);}
    }
}
static void planner_sync(PePtr page) {
    if(planner_drawing || !planner_page(page) || !career_sync()) return;
    PlannerPitch view;
    if(!planner_pitch(page,&view)) return;
    planner_drawing=true;
    unsigned captions=planner_caption_apply(ui_desc(page,FM24PRO_PLANNER_TITL),pe_word(page,0x21ec),&view);
    void *bird=ui_desc(page,FM24PRO_PLANNER_BIRE);
    void *pitch=bird && !ui_bool_prop(bird,TAG4("hidn"),false)?ui_desc(bird,FM24PRO_PLANNER_BIRP):NULL;
    /* c33140, c33337: same keys and icon lookup as the native birP loop. */
    if(ui_exact(pitch,0x56848d8)) {
        for(int i=FM24PRO_PLANNER_FIRST_KEY;fm24pro_planner_title_key_in_range(i);++i) {
            uint32_t mask=FN(0x19a7920,uint32_t (*)(int))(i);
            if(!fm24pro_planner_full_title_visible(page[0x223d]!=0,planner_slot(&view,mask)>=0,mask)) continue;
            void *icon=FN(0x4684a0,void *(*)(void *,const uint32_t *))(pitch,&mask);
            if(icon) captions+=planner_caption_apply(ui_desc(icon,FM24PRO_PLANNER_LNKB),mask,&view);
        }
    }
    planner_report(ui_desc(page,FM24PRO_PLANNER_PLTB));
    static unsigned logged;
    if(logged++<20) ui_probe("FPORT planner sync pos=%x captions=%u source=%s",pe_word(page,0x21ec),captions,
        view.roles==&ep_roles?"live":view.roles?"snapshot":"default");
    planner_drawing=false;
}
static void planner_after_list(void *list) {
    if(g_stopping || planner_drawing || !g_ui_fullport_ready || !ui_exact(list,0x56bc168) ||
       si_widget_id(list)!=FM24PRO_PLANNER_PLTB) return;
    void *page=list;
    for(unsigned i=0;i<32 && (page=si_parent(page));i++) {
        if(!ui_exact(page,0x578add8)) continue;
        if(planner_page(page) && career_sync()) {
            planner_drawing=true;planner_report(list);planner_drawing=false;
        }
        break;
    }
}
static bool planner_list_refresh(void *list) {
    InterlockedIncrement(&g_inflight);
    bool ok=FN(0x1115a70,bool (*)(void *))(list);
    if(ok) planner_after_list(list);
    InterlockedDecrement(&g_inflight);return ok;
}
typedef void (*PlannerRefresh)(void *,const void *,const void *);
static void planner_list_changed(void *list,const void *object,const void *change) {
    InterlockedIncrement(&g_inflight);
    FN(0x1116520,PlannerRefresh)(list,object,change);
    planner_after_list(list);
    InterlockedDecrement(&g_inflight);
}
static bool planner_property(void *prop,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    PePtr page=(PePtr)prop-0x38;
    bool state=fm24pro_planner_property_is_stat(key),tactic=key==TAG4("tact");
    bool active=(state || tactic || fm24pro_planner_property_is_afmr(key)) && planner_page(page);
    UiFullValue local={0};
    void *source=active && state?view_record(value):NULL;
    if(source) {
        UiRoleRecord copy={0};
        FN(0x1973450,SiMake)(&copy,source);
        uint32_t mode=ui_number(&copy,FM24PRO_PLANNER_VIEW);
        Fm24ProPlannerStatFields fields=fm24pro_planner_sanitize_stat((Fm24ProPlannerStatFields){0,mode});
        ui_put_u32(&copy,FM24PRO_PLANNER_STID,fields.st_id);
        if(mode!=1) ui_put_u32(&copy,FM24PRO_PLANNER_VIEW,fields.view);
        FN(0x197d920,SiMake)(&local,&copy);
        FN(0x19732f0,SiDestroy)(&copy);
        value=&local;
    } else if(active && tactic) {
        FN(0x197d3d0,UiRoleValBoolFn)(&local,0);
        value=&local;
    }
    bool ok=FN(0xc29d60,SiPropFn)(prop,key,value);
    if(value==&local) ui_role_val_dtor(&local);
    if(active && !tactic) planner_sync(page);
    InterlockedDecrement(&g_inflight);return ok;
}
static void planner_refresh(void *self,const void *object,const void *change) {
    InterlockedIncrement(&g_inflight);
    PePtr page=self;
    PePtr outer=planner_rendering;
    bool nested=planner_drawing,active=planner_page(page);
    if(active) {
        planner_rendering=page;planner_drawing=true;
        if(!nested && career_sync()) {
            fm24_tactics_role_dispose(&planner_snapshot);planner_revision=0;
            if(!ui_match.valid && (!ep_loaded || ep_context_slot || ep_db!=ui_controlled_team()) &&
               fm24_tactics_roles_load(g_ui_oop_base,&planner_snapshot)) planner_revision=career_ui.revision;
        }
        page[0x21e8]=(uint8_t)fm24pro_planner_sanitize_slot(page[0x21e8]);
        uint32_t mode=fm24pro_planner_sanitize_mode(pe_word(page,0x328));
        memcpy(page+0x328,&mode,4);
    }
    FN(0xc398c0,PlannerRefresh)(page,object,change);
    planner_rendering=outer;planner_drawing=nested;
    if(active) planner_sync(page);
    InterlockedDecrement(&g_inflight);
}
static bool planner_event(void *self,uint32_t id,void *event) {
    InterlockedIncrement(&g_inflight);
    PePtr page=self;
    bool active=planner_page(page);
    bool swallow=active && fm24pro_planner_event_swallow(id);
    bool ok=swallow || FN(0xc2b8f0,bool (*)(void *,uint32_t,void *))(self,id,event);
    if(active && !swallow && fm24pro_planner_event_needs_sync(ok,planner_drawing,id) && planner_page(page)) {
        if(pe_word(page,0x328)>1) {
            memset(page+0x328,0,4);
            planner_drawing=true;
            FN(0xc2e7f0,void (*)(void *,bool))(page,page[0x223d]!=0);
            planner_drawing=false;
        }
        planner_sync(page);
    }
    InterlockedDecrement(&g_inflight);return ok;
}
