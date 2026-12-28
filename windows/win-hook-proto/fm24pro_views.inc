/* SI viewer, roster and comparison adapters for the Epic x64 skin. */
typedef void (*ViewRefresh)(void *,const void *,const void *);
typedef struct { uint64_t pad,begin,end,capacity; } ViewList;
static unsigned view_count(void *list) {
    if (!list || !is_readable(list,24)) return 0;
    uintptr_t begin=(uintptr_t)rd_ptr(list),end=(uintptr_t)rd_ptr(AT(list,8));
    if (!begin || end<=begin || (end-begin)%8 || end-begin>4096 || !is_readable((void *)begin,end-begin)) return 0;
    return (unsigned)((end-begin)/8);
}
static void *view_list(const UiFullValue *value) {
    return value && value->storage[0] ? FN(0x197dd30,void *(*)(const void *))(value):NULL;
}
static void *view_record(const UiFullValue *value) {
    if (!value || !value->storage[0] || !FN(0x197df70,bool (*)(const void *))(value)) return NULL;
    return FN(0x197dd50,void *(*)(const void *))(value);
}
static bool view_prop(void *widget,uint32_t key,UiFullValue *v) {
    FN(0x197d280,SiDestroy)(v);
    SiGet get=si_is_widget(widget)?(SiGet)ui_link(ui_link(widget,0x38),0x10):NULL;
    return get && get(AT(widget,0x38),key,v);
}
static uint32_t view_base(uint32_t mask) {
    const Fm27RolePosition *s=fm24_overview_role_position(FM27_IN_POSSESSION,mask);
    return s?s->position_mask:0;
}
static int view_fam(const Fm24Ratings *r,uint32_t mask) {
    uint32_t base=view_base(mask);
    for(int i=0;base && i<15;i++) if(fm_position_masks[i]==base) return r->positions[i];
    return -1;
}
static uint32_t view_best_position(const Fm24Ratings *r) {
    int best=0; uint32_t mask=0;
    for(size_t i=0;i<FM27_EXACT_POSITION_COUNT;i++) {
        const Fm27RolePosition *p=&fm27_role_positions[0][i];
        if(strcmp(p->key,fm27_base_positions[p->base_index])) continue;
        int n=view_fam(r,p->position_mask);
        if (n>best) { best=n; mask=p->position_mask; }
    }
    return mask;
}
static void view_release(void *entity) {
    void *vt=ui_link(entity,0x38);
    SiDestroy release=(SiDestroy)ui_link(vt,0x10);
    if (release) release(AT(entity,0x38));
}
/* CLIENT_BASE_PERSON::get and the list reader used at 944159 and 9446b9.
 * Consume only published bounds, including on partially scouted players.
 * Never use the third (underlying) byte of an attribute. */
static void *view_values(void *entity,uint32_t key,UiFullValue *temp) {
    FN(0x197d280,SiDestroy)(temp);
    SiGet get=(SiGet)ui_link(rd_ptr(entity),0x10);
    if (get && get(entity,key,temp)) return view_list(temp);
    return view_list(ui_value(AT(entity,8),key));
}
static bool view_public(void *entity,Fm24Ratings *r,bool strict) {
    UiFullValue v={0};
    void *list=view_values(entity,TAG4("Ppsa"),&v);
    unsigned n=view_count(list);
    bool complete=n>=15;
    for(unsigned i=0;i<15 && i<n;++i) {
        void *item=FN(0x197ae50,SiIndexed)(list,i);
        int8_t score=FN(0x197dc40,int8_t (*)(const void *))(item);
        if(score>=0 && score<=20) r->positions[i]=score;
        else if(i!=1) complete=false;
    }
    ui_role_val_dtor(&v);
    if(!n || (strict && !complete)) return false;
    list=view_values(entity,TAG4("PvaR"),&v);
    n=view_count(list);
    if(n) {
        ViewList proxy={0};
        memcpy(&proxy.begin,list,24);
        for(int i=0;i<47 && (unsigned)i<n;i++) {
            uint32_t packed=UINT32_MAX;
            FN(0x960db0,void *(*)(void *,void *,int8_t))(&proxy,&packed,(int8_t)i);
            r->attributes[i]=fm24_report_attribute(packed);
        }
    }
    ui_role_val_dtor(&v);
    return n>0;
}
static Fm27StarRange view_opinion(void *entity) {
    Fm27StarRange range={0};
    void *rows=view_list(ui_value(AT(entity,8),TAG4("PPPc")));
    if (!view_count(rows)) return range;
    void *row=view_record(FN(0x197ae50,SiIndexed)(rows,0));
    const UiFullValue *star=ui_value(row,TAG4("paNS"));
    const UiFullValue *role=ui_value(row,TAG4("paro"));
    /* 9e1097 -> 11e5380 accepts an SI Value. 1033fe0 consumes the
     * extracted stream, never the outer Value. */
    if (star && role && FN(0x197dcb0,uint64_t (*)(const void *))(role))
        FN(0x11e5380,SiMake)(&range,star);
    if(!fm24_report_stars_known(range)) return (Fm27StarRange){0};
    return range;
}
static void *view_person(void *panel,unsigned index) {
    void *entity=NULL;
    if (index>1 || !is_readable(panel,0x170)) return NULL;
    uintptr_t head=(uintptr_t)rd_ptr(AT(panel,0x160)),end=(uintptr_t)rd_ptr(AT(panel,0x168));
    if(!head || end<=head || end-head>4096 || (end-head)/8<=index) return NULL;
    FN(0x557da0,void *(*)(void *,void **,unsigned))(panel,&entity,index);
    if(entity && !ui_exact(entity,0x558e958)) {
        static unsigned misses;
        if(misses++<6) ui_probe("FPORT views object vt=%x panel=%08x",ui_vtable_rva(entity),si_widget_id(panel));
        view_release(entity); return NULL;
    }
    return entity;
}
static const Fm27Role *list_public_role(uint32_t positions, uint64_t role) {
    if (role & ~(PE_ROLE_BITS | PE_DUTY_BITS)) return NULL;
    role &= PE_ROLE_BITS;
    if (!role || (role & (role - 1))) return NULL;
    unsigned bit = (unsigned)__builtin_ctzll(role);
    switch (bit) {
        case 15: case 39: bit = (positions & 128) ? 15 : 57; break;
        case 47: bit = 56; break;  // Mezzala -> Channel Midfielder
        case 17: bit = (positions & (8192 | 1024)) ? 17 : 43; break;
        case 20: bit = 11; break;  // Complete Forward
        case 28: case 33: bit = (positions & 128) ? 4 : 5; break;
        case 30: bit = 6; break;
        case 32: bit = (positions & 8192) ? 32 : (positions & 16384) ? 10 : 43; break;
        case 36: bit = 2; break;
        case 37: bit = 17; break;
        case 38: bit = (positions & (32 | 64)) ? 38 : 3; break;
        case 42: bit = 45; break;
        case 50: bit = 16; break; // Segundo Volante -> Box-to-Box Midfielder
    }
    for (size_t i = 0; i < sizeof fm27_roles / sizeof *fm27_roles; ++i)
        if (fm27_roles[i].phase == FM27_IN_POSSESSION && fm27_roles[i].role_id == (UINT64_C(1) << bit))
            return &fm27_roles[i];
    return NULL;
}
static _Thread_local bool view_writing;
static uint32_t view_scope(void *w,void **viewer) {

    for (unsigned i=0;i<38 && (w=si_parent(w))!=NULL;i++) {
        uint32_t vt=ui_vtable_rva(w);
        if (!*viewer && (vt==0x56bd068 || vt==0x56bcbb8)) *viewer=w;
        if (vt==0x5770de8 || vt==0x56bd848 || vt==0x578add8 ||
            vt==0x57378e8 || vt==0x5735798 || vt==0x5788af8) return vt;
        if (vt==0x5767498 || vt==0x5769608) break;
    }
    return 0;
}
static uint64_t view_label_bits(void *label,bool position) {
    UiFullValue val={0};
    uint64_t result=0;
    if(view_prop(label,TAG4("valu"),&val)) {
        void *rec=view_record(&val);
        const UiFullValue *bit=rec ? ui_value(rec,position?TAG4("Ppos"):TAG4("TPdt")):&val;
        if (!bit && rec) bit=ui_value(rec,position?TAG4("posn"):TAG4("TPrl"));
        if (bit && bit->storage[0]) result=position?FN(0x197dc90,SiToUInt)(bit):
            FN(0x197dcb0,uint64_t (*)(const void *))(bit);
    }
    ui_role_val_dtor(&val);
    return result;
}
static bool view_has_text(void *label) {
    UiFullValue v={0};
    bool has=false;
    if(view_prop(label,TAG4("text"),&v) && v.storage[0]) {
        void *str=NULL;
        FN(0x197dcf0,void *(*)(const void *,void *))(&v,&str);
        const char *txt=FN(0x192f750,const char *(*)(void *))(&str);
        has=txt && *txt && strcmp(txt,"?") && strcmp(txt,"-") && strcmp(txt,"–") &&
            strcmp(txt,"—") && strcmp(txt,"未知") && strcmp(txt,"Unknown");
        FN(0x192e8a0,SiDestroy)(&str);
    }
    ui_role_val_dtor(&v);
    return has;
}
static const Fm27Role *view_rank_public(void *entity,uint32_t mask,const Fm27Role *role,
                                        bool strict,bool *ranked) {
    if(!role || !entity) return role;
    Fm24Ratings r={0};
    const UiFullValue *knowledge=ui_value(AT(entity,8),TAG4("PsKL"));
    if((!knowledge || FN(0x197dc40,int8_t (*)(const void *))(knowledge)>0) &&
       view_public(entity,&r,strict) && (!strict || !memchr(r.attributes,0,sizeof r.attributes))) {
        uint32_t exact=view_base(mask)?mask:view_best_position(&r);
        const Fm27RolePosition *p=fm24_overview_role_position(FM27_IN_POSSESSION,exact);
        int fam=view_fam(&r,exact);
        unsigned best=0;
        if(p && fam>0 && fm24_report_attributes_known(exact,r.attributes))
            for(size_t j=0;j<p->two_centre_backs.count;j++) {
                const Fm27Role *candidate=fm24_overview_role_at(p,j);
                unsigned score=fm27_role_suitability(candidate,r.attributes,exact,r.positions,(unsigned)fam);
                if(score>best) {role=candidate;best=score;*ranked=true;}
            }
    }
    return role;
}
static void view_caption(void *label,bool refreshed) {
    if(!label || si_widget_id(label)!=TAG4("Pbrs")) return;
    void *viewer=NULL;
    uint32_t page=view_scope(label,&viewer);
    if(!page || !ui_exact(label,0x569fe68) || ui_bool_prop(label,TAG4("hidn"),false)) return;
    if(!view_has_text(label)) {
        ui_role_set_str(label,TAG4("atxt"),"");
        ui_role_set_str(label,TAG4("hint"),"");
        return;
    }
    uint64_t bits=view_label_bits(label,false);
    if(!bits) return;
    void *pos=ui_role_find_desc(si_parent(label),TAG4("PPos"),3);
    if(!pos || si_parent(label)!=si_parent(pos)) return;
    uint32_t mask=(uint32_t)view_label_bits(pos,true);
    const Fm27Role *role=list_public_role(mask,bits);
    if(!role) return;
    /* The property setter may run before the viewer changes its player.
     * Rank only after the object bindings have been installed. */
    void *entity=refreshed && viewer?view_person(viewer,0):NULL;
    bool ranked=false;
    if(entity) {
        const UiFullValue *native=ui_value(AT(entity,8),TAG4("Pbrs"));
        uint64_t current=native?FN(0x197dcb0,uint64_t (*)(const void *))(native):bits;
        if(current!=bits) { view_release(entity); return; }
        role=view_rank_public(entity,mask,role,page==0x5770de8,&ranked);
        view_release(entity);
    }
    bool ok=ui_role_set_str(label,TAG4("text"),role->name.chinese);
    if(ok) {
        ui_role_set_str(label,TAG4("atxt"),role->name.chinese);
        ui_role_set_str(label,TAG4("hint"),role->name.chinese);
    }
    static unsigned logged[2];
    if(logged[page==0x578add8 || page==0x5788af8]++<32)
        ui_probe("FPORT list Pbrs page=%x viewer=%x pos=%x key=%s ranked=%d set=%d",
            page,ui_vtable_rva(viewer),mask,role->key,ranked,ok);
}
static bool view_role_prop(void *prop,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    bool result=FN(0x4de2e0,SiPropFn)(prop,key,value);
    if (!g_stopping && !view_writing && key==TAG4("valu") && result && g_ui_fullport_ready) {
        view_writing=true;
        view_caption((unsigned char *)prop-0x38,false);
        view_writing=false;
    }
    InterlockedDecrement(&g_inflight);
    return result;
}

/* CLIENT_OBJECT_VIEWER_XML_PANEL receives +1e0 after the XML properties.
 * The original slot is a no-op. Scope the hook to position/role cells. */
static void view_list_refresh(void *p,const void *o,const void *change) {
    InterlockedIncrement(&g_inflight);
    FN(0x39be80,ViewRefresh)(p,o,change);
    if(!g_stopping && !view_writing && g_ui_fullport_ready && ui_exact(p,0x56bd068) && o) {
        view_writing=true;
        void *label=si_find(p,TAG4("Pbrs"));
        if(ui_exact(label,0x569fe68)) {
            void *pitch=si_find(p,TAG4("ppip"));
            if(ui_exact(pitch,0x5683ee8) && si_parent(pitch)==si_parent(si_parent(label)))
                view_caption(label,true);
        }
        view_writing=false;
    }
    InterlockedDecrement(&g_inflight);
}
#define VIEW_ROLES ((unsigned)(sizeof fm27_roles/sizeof *fm27_roles))
static bool view_leaf(void *parent,const char *name,const char *hint,uint32_t event,
                      unsigned token,Fm24RatingResult stars,bool selected) {
    void *mem=FN(0x1a5f0,void *(*)(size_t))(0x38);
    if(!mem) return false;
    void *item=FN(0x10f1290,void *(*)(void *,uint32_t))(mem,TAG4("fv00")+token);
    InterlockedIncrement((LONG *)AT(item,0x20));
    void *rec=AT(item,8);
    ui_put_string(rec,TAG4("text"),name);
    if(hint) ui_put_string(rec,TAG4("hint"),hint);
    ui_put_u32(rec,TAG4("evid"),event);
    ui_put_u32(rec,TAG4("fmTc"),token);
    if(stars.known && stars.code_high) train_icons(rec,stars,selected);
    else train_put_bool(rec,TAG4("tick"),selected);
    train_append(parent,item);
    return true;
}
static void view_replace(void *root,void *tmp) {
    UiMenuChildren old;
    memcpy(&old,AT(root,0x38),sizeof old);
    memcpy(AT(root,0x38),AT(tmp,0x38),sizeof old);
    memcpy(AT(tmp,0x38),&old,sizeof old);
    train_release(tmp);
}
static void view_highlight_list(void *rec,uint32_t id,const uint8_t *values,unsigned n) {
    uint64_t list[3]={0};
    FN(0x197a840,SiDestroy)(list);
    for(unsigned i=0;i<n;i++) {
        UiFullValue v;
        ui_role_val_int(&v,values[i]);
        FN(0x197b1b0,SiMake)(list,&v);
        ui_role_val_dtor(&v);
    }
    UiFullValue v={0};
    FN(0x197d600,SiMake)(&v,list);
    ui_put(rec,id,&v);
    FN(0x197a920,SiDestroy)(list);
}
static bool view_attribute_lists(void *panel,const uint8_t *required,unsigned n,const uint8_t *preferred,unsigned m) {
    UiRoleRecord r={0};
    UiFullValue v={0};
    FN(0x1973210,SiDestroy)(&r);
    view_highlight_list(&r,TAG4("hiaR"),required,n);
    view_highlight_list(&r,TAG4("hiaP"),preferred,m);
    FN(0x197d920,SiMake)(&v,&r);
    bool ok=si_setprop(panel,TAG4("hiat"),&v);
    ui_role_val_dtor(&v);
    FN(0x19732f0,SiDestroy)(&r);
    return ok;
}
static bool view_highlights(void *panel,const Fm27Role *role) {
    return view_attribute_lists(panel,role?role->hiPc:NULL,role?role->hiPc_count:0,
                                role?role->hiPa:NULL,role?role->hiPa_count:0);
}
static bool view_catalog(void *root,unsigned ph) {
    static const char *names[]={"门将","中后卫","边后卫与翼卫","后腰","中场与前腰","边路","前锋"};
    void *tmp=train_source();
    if(!tmp) return false;
    if(!view_leaf(tmp,"清除高亮",NULL,TAG4("fmCS"),VIEW_ROLES+1,(Fm24RatingResult){0},false)) goto fail;
    for (int group=0;group<FM24_COMPARE_GROUPS;group++) {
        void *sub=train_source();
        if(!sub) goto fail;
        ui_put_u32(AT(sub,8),TAG4("id  "),TAG4("fCG0")+group);
        ui_put_string(AT(sub,8),TAG4("text"),names[group]);
        train_append(tmp,sub);
        for(unsigned i=0;i<VIEW_ROLES;i++) {
            const Fm27Role *r=&fm27_roles[i];
            if(r->phase!=ph || fm24_compare_role_group(i)!=group) continue;
            if(!view_leaf(sub,r->name.chinese,r->overview_hint_chinese,TAG4("fmCS"),i+1,
                          (Fm24RatingResult){0},false)) goto fail;
        }
    }
    view_replace(root,tmp);
    ui_put_u32(AT(root,8),TAG4("fmCp"),ph+1);
    return true;
fail:
    train_release(tmp);
    return false;
}
static void view_tabs(void *tabs,unsigned ph) {
    ui_hide(tabs,false);
    void *ip=ui_desc(tabs,TAG4("fmiP")),*op=ui_desc(tabs,TAG4("fmoP"));
    if(ui_bool_prop(ip,TAG4("valu"),ph)!=!ph) ui_role_set_bool(ip,TAG4("sltd"),!ph);
    if(ui_bool_prop(op,TAG4("valu"),!ph)!=ph) ui_role_set_bool(op,TAG4("sltd"),ph);
}
static void view_attributes(void *p,uint32_t e,void *event) {
    void *tabs=ui_desc(p,TAG4("fmAT")),*popup=ui_desc(p,TAG4("fmCR"));
    if(!tabs || !ui_exact(popup,0x581f858)) return;
    void *root=ui_link(popup,0x4f8);
    if(!ui_exact(root,0x5811b88)) return;
    void *rec=AT(root,8);
    unsigned old=ui_number(rec,TAG4("fmCp"));
    unsigned ph=e==TAG4("fmAO")?1:e==TAG4("fmAI")?0:old==2;
    bool rebuild=old!=ph+1 || !train_first(root);
    if(rebuild && (ui_link(popup,0x558) || !view_catalog(root,ph))) return;
    unsigned token=ui_number(rec,TAG4("fmCv"));
    bool choose=e==TAG4("fmCS");
    if(choose) {
        token=ui_number(event,TAG4("fmTc"));
        if(!token || token>VIEW_ROLES+1 || (token<=VIEW_ROLES && fm27_roles[token-1].phase!=ph)) return;
        ui_put_u32(rec,TAG4("fmCv"),token);
    }
    const Fm27Role *r=token && token<=VIEW_ROLES && fm27_roles[token-1].phase==ph?
                      &fm27_roles[token-1]:NULL;
    ui_hide(ui_desc(p,TAG4("fmNA")),true);
    ui_hide(popup,false);
    if (rebuild || choose || ui_bool_prop(tabs,TAG4("hidn"),false) || e==TAG4("shwn")) {
        view_tabs(tabs,ph);
        ui_role_set_str(popup,TAG4("text"),r?r->name.chinese:"高亮显示角色的关键属性");
        bool ok=(choose || (old && rebuild) || r)?view_highlights(p,r):true;
        ui_probe("FPORT compare attributes phase=%u token=%u highlights=%d",ph,token,ok);
    }
}
/* The comparison can have public attributes before the first PPPc row
 * exists. Rank only complete public attributes. Never invent a rating, or
 * expose the underlying numeric values when scouting isn't complete. */
static unsigned view_compare_rows(Fm24OverviewRoleDisplay *d,unsigned phase,uint32_t mask,
                                  const Fm24Ratings *r,Fm27StarRange op,bool available) {
    *d=(Fm24OverviewRoleDisplay){0};
    const Fm27RolePosition *pos=fm24_overview_role_position((Fm27RolePhase)phase,mask);
    if(!pos) return 0;
    int fam=view_fam(r,mask);
    bool ranked=available && fam>0 && fam<=20 && fm24_report_attributes_known(mask,r->attributes);
    if(ranked && fm24_report_stars_known(op))
        return fm24_compare_rank(d,(Fm27RolePhase)phase,mask,r->attributes,r->positions,fam,op);
    unsigned scores[FM27_ROLE_MENU_MAX]={0};
    if(ranked) for(size_t j=0;j<pos->two_centre_backs.count;j++)
        scores[j]=fm27_role_suitability(fm24_overview_role_at(pos,j),r->attributes,mask,r->positions,(unsigned)fam);
    fm24_overview_sort_roles(d,pos,scores);
    return 0;
}
typedef struct {
    void *panel;
    unsigned phase;
    uint32_t mask;
    bool rendered;
    uint64_t next_try;
    void *last_table[2];
    Fm24OverviewRoleDisplay prior[2];
    Fm27StarRange stars[2];
    unsigned reference[2];
} ViewCompare;
static ViewCompare compare_slots[10];
static unsigned compare_next;
static ViewCompare *view_slot(void *p,bool create) {
    for(unsigned i=0;i<10;i++) if(compare_slots[i].panel==p) return compare_slots+i;
    if(!create) return NULL;
    ViewCompare *c=&compare_slots[compare_next++%10];
    *c=(ViewCompare){.panel=p}; return c;
}
static bool view_side(ViewCompare *c,bool pitch,unsigned side,uint32_t mask,unsigned phase) {
    void *p=c->panel;
    void *stock=ui_desc(p,pitch?TAG4("fmNV"):side?TAG4("fmNR"):TAG4("fmNL"));
    void *dest=ui_desc(p,pitch?TAG4("fmVB"):side?TAG4("fmTR"):TAG4("fmTL"));
    if(!stock || !dest) return false;
    void *entity=view_person(p,side);
    Fm24Ratings r={0};
    Fm24OverviewRoleDisplay display={0};
    Fm27StarRange op={0};
    bool known=false;
    if(entity) {
        op=view_opinion(entity);
        known=view_public(entity,&r,false);
        view_release(entity);
    }
    if(!mask) mask=view_best_position(&r);
    unsigned ref=view_compare_rows(&display,phase,mask,&r,op,known);
    if(!display.count) goto fallback;
    unsigned written=0;
    if (dest==c->last_table[side] && c->mask==mask && ref==c->reference[side] && c->phase==phase &&
        !memcmp(&op,&c->stars[side],sizeof op) && !memcmp(&display,&c->prior[side],sizeof display)) {
        ui_hide(dest,false); ui_hide(stock,true); return true;
    }
    if(pitch) {
        const char *text=display.rows[0].score?display.rows[0].role->name.chinese:"暂无评估";
        if(!ui_role_set_str(dest,TAG4("text"),text)) goto fallback;
    } else {
        /* XML creates eight fixed rows. Use their identities even when
         * FM hasn't finished measuring the hidden table's row count. */
        ui_hide(dest,false);
        int n=ui_data_rows(dest);
        if(n>8 || display.count>8) goto fallback;
        for(int i=0;i<8;i++) {
            bool show=(unsigned)i<display.count;
            void *name=si_find(dest,(side?TAG4("fRD1"):TAG4("fLD1"))+i);
            void *star=si_find(dest,(side?TAG4("fRS1"):TAG4("fLS1"))+i);
            if(!name && i<n) name=ui_cell(dest,side,i);
            if(!star && i<n) star=ui_cell(dest,1-side,i);
            if(i<n) ui_role_row_set_bool(dest,i,TAG4("hidn"),!show);
            ui_hide(name,!show);
            if(!show) {ui_hide(star,true);continue;}
            if(!name || !ui_role_set_str(name,TAG4("text"),display.rows[i].role->name.chinese)) goto fallback;
            ui_role_set_str(name,TAG4("hint"),display.rows[i].role->overview_hint_chinese);
            Fm27StarRange range=ref?fm24_report_stars(op,display.rows[i].score,ref):(Fm27StarRange){0};
            if(!range.upper || !ui_stars(star,(Fm24RatingResult){.known=true,.code_low=range.lower,.code_high=range.upper}))
                ui_hide(star,true);
            else ++written;
        }
    }
    /* Retry after a late row/strip creation instead of caching a failed paint. */
    c->last_table[side]=(!pitch && ref && written!=display.count)?NULL:dest; c->reference[side]=ref; c->stars[side]=op; c->prior[side]=display;
    ui_hide(dest,false); ui_hide(stock,true);
    ui_probe("FPORT compare panel=%08x side=%u mask=%x phase=%u rows=%u top=%s stars=%u ranked=%d opinion=%u-%u strips=%u/%u",
             si_widget_id(p),side,mask,phase,(unsigned)display.count,display.rows[0].role->key,ref,display.rows[0].score!=0,op.lower,op.upper,written,pitch?0u:(unsigned)display.count);
    return true;
fallback:
    c->last_table[side]=NULL;
    /* During binding keep native scouting messages but suppress stale
     * FM24 role names for the preceding player. */
    ui_hide(dest,true); ui_hide(stock,true); return false;
}
static void view_draw(void *p,uint32_t e,void *event,int kind) {
    uint32_t id=si_widget_id(p);
    if(kind==2) {
        if(id==TAG4("attr")) view_attributes(p,e,event);
        return;
    }
    if(kind==3) {
        if(e!=TAG4("layo") && e!=TAG4("fmPI") && e!=TAG4("fmPO")) {
            void *panel=ui_desc(p,TAG4("attr"));
            if(ui_exact(panel,0x573a5c8)) view_attributes(panel,e,event);
        }
        void *pos=ui_desc(p,TAG4("pos1"));
        if(ui_exact(pos,0x5750408) && !ui_bool_prop(pos,TAG4("hidn"),false))
            view_draw(pos,e,event,0);
        return;
    }
    if(kind ? (id!=TAG4("pwr1") && id!=TAG4("pwr2")):id!=TAG4("pos1")) return;
    ViewCompare *c=view_slot(p,true);
    uint32_t mask=rd_u32(AT(p,kind?0x1b0:0x2f0));
    mask=briefing_live_mask(mask);
    if(!view_base(mask)) mask=0;
    bool toggle=e==TAG4("fmPI") || e==TAG4("fmPO") || e==TAG4("fmVI") || e==TAG4("fmVO");
    if(mask==c->mask && !toggle && (e==TAG4("poly") || e==TAG4("layo") || e==TAG4("updg")) &&
       GetTickCount64()<c->next_try) return;
    c->next_try=GetTickCount64()+(c->rendered?1100:300);
    void *tabs=ui_desc(p,kind?TAG4("fmVT"):TAG4("fmPT"));
    if(!tabs) return;
    unsigned phase=toggle?(e==TAG4("fmPO") || e==TAG4("fmVO")):c->phase;
    bool any=view_side(c,kind,0,mask,phase);
    bool both=any;
    if(!kind) { bool right=view_side(c,false,1,mask,phase); both=any && right; any|=right; }
    if(any) view_tabs(tabs,phase); else ui_hide(tabs,true);
    c->mask=mask;c->phase=phase;c->rendered=both;
}
static _Thread_local bool view_busy;
static bool view_event(void *p,uint32_t e,void *data,int kind,Fm24Ui1Handler orig) {
    InterlockedIncrement(&g_inflight);
    bool end=ui_is_teardown_event(e);
    if (end || e==TAG4("new ")) {
        ViewCompare *s=view_slot(p,false);
        if(s) *s=(ViewCompare){0};
    }
    bool custom=(kind==3 && (e==TAG4("fmPI")||e==TAG4("fmPO"))) || (kind==0?(e==TAG4("fmPI")||e==TAG4("fmPO")):
                kind==1?(e==TAG4("fmVI")||e==TAG4("fmVO")):
                (e==TAG4("fmAI")||e==TAG4("fmAO")||e==TAG4("fmCS")));
    bool take=!g_stopping && !end && !view_busy && g_ui_fullport_ready && custom;
    bool result=take || orig(p,e,data);
    if(!g_stopping && !end && !view_busy && g_ui_fullport_ready &&
       (custom || e==TAG4("PosS") || e==TAG4("CoUp") || e==TAG4("shwn") ||
        e==TAG4("etup") || e==TAG4("init") || e==TAG4("shwp") ||
        (kind==3 && (e==TAG4("sele") || e==TAG4("slrl") || e==TAG4("layo"))) ||
        (kind<2 && (e==TAG4("poly") || e==TAG4("layo") || e==TAG4("updg"))))) {
        view_busy=true;view_draw(p,e,data,kind);view_busy=false;
    }
    InterlockedDecrement(&g_inflight);return result;
}
static void view_refresh(void *p,const void *o,const void *change,int kind,ViewRefresh orig) {
    InterlockedIncrement(&g_inflight);
    orig(p,o,change);
    if(!g_stopping && !view_busy && g_ui_fullport_ready) {
        view_busy=true;view_draw(p,TAG4("rfrs"),NULL,kind);view_busy=false;
    }
    InterlockedDecrement(&g_inflight);
}
static bool view_positions_event(void *p,uint32_t e,void *data) { return view_event(p,e,data,0,FN(0x9e4410,Fm24Ui1Handler)); }
static void view_positions_refresh(void *p,const void *o,const void *change) { view_refresh(p,o,change,0,FN(0x9dfa90,ViewRefresh)); }
static bool view_pitch_event(void *p,uint32_t e,void *data) { return view_event(p,e,data,1,FN(0x466e80,Fm24Ui1Handler)); }
static void view_pitch_refresh(void *p,const void *o,const void *change) { view_refresh(p,o,change,1,FN(0x467130,ViewRefresh)); }
static bool view_attributes_event(void *p,uint32_t e,void *data) { return view_event(p,e,data,2,FN(0x93dd90,Fm24Ui1Handler)); }
static void view_attributes_refresh(void *p,const void *o,const void *change) { view_refresh(p,o,change,2,FN(0x93e4b0,ViewRefresh)); }
static bool view_page_event(void *p,uint32_t e,void *data) { return view_event(p,e,data,3,FN(0x9506d0,Fm24Ui1Handler)); }
static bool view_sidebar(void *p,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    bool result=FN(0xb091e0,Fm24Ui1Handler)(p,e,data);
    if(ui_is_teardown_event(e)) {
        if(p==ti_layout.side) {
            memset(&ti_layout,0,sizeof ti_layout);
            ti.labels[0]=ti.labels[1]=NULL;
        }
    } else if(ui_lifecycle(e) || e==TAG4("updg") || e==TAG4("CoUp") ||
              e==TAG4("tinD") || e==TAG4("SeMe")) {
        ui_ti_refresh_after(p,0x57688c8);
    }
    InterlockedDecrement(&g_inflight);
    return result;
}
