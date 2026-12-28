/* Native menus belong to SI. Only replace the children of the two existing
 * sources, after constructing complete replacements with SI's allocators.
 * No menu pointers are held by the portable business layer. */
typedef struct { void **begin,**end,**cap; } UiMenuChildren;
typedef struct {
    uint32_t position;
    uint64_t mask;
    Fm24TrainingHighlights targets;
} UiNativeTrain;
typedef struct {
    void *host,*popup[2],*root[2],*first[2];
    Fm24TrainingView view;
    uint32_t token;
    int32_t index;
    bool dirty,goalkeeper;
    int focus;
    void *focus_popup;
    size_t masks;
    UiNativeTrain native[384];
    uint64_t bridge[FM24_TRAIN_ITEMS];
} UiTraining;
static UiTraining training[6];
static unsigned train_hand;
static uint32_t train_token;
static _Thread_local bool training_busy;
static char train_path[MAX_PATH+32];

static UiMenuChildren train_children(void *root) {
    UiMenuChildren list={0};
    if (ui_exact(root,0x5811b88)) memcpy(&list,AT(root,0x38),sizeof list);
    uintptr_t n=(uintptr_t)list.end-(uintptr_t)list.begin;
    if (!n || n%8 || n>8*512 || !is_readable(list.begin,n)) return (UiMenuChildren){0};
    return list;
}
static void *train_first(void *root) {
    UiMenuChildren c=train_children(root);
    return c.begin ? c.begin[0]:NULL;
}
static void train_release(void *item) {
    if (item && !InterlockedDecrement((LONG *)AT(item,0x20))) {
        typedef void (*DeletingDestructor)(void *,unsigned);
        ((DeletingDestructor)rd_ptr(rd_ptr(item)))(item,1);
    }
}
static void *train_source(void) {
    UiMenuChildren empty={0};
    void *item=NULL;
    FN(0x10f1fe0,void *(*)(void **,const void *))(&item,&empty);
    return item;
}
/* Transfer the caller's one reference. The grow path increments it itself. */
static void train_append(void *parent,void *child) {
    UiMenuChildren list;
    memcpy(&list,AT(parent,0x38),sizeof list);
    if (list.end!=list.cap) {
        *list.end++=child;
        memcpy(AT(parent,0x40),&list.end,8);
    } else {
        FN(0x10f82f0,void *(*)(void *,void **,void **))(AT(parent,0x38),list.end,&child);
        train_release(child);
    }
}
static void train_put_bool(void *rec,uint32_t key,bool b) {
    UiFullValue v; ui_role_val_bool(&v,b); ui_put(rec,key,&v);
}
static uint64_t train_mask(void *rec) {
    const UiFullValue *v=ui_value(rec,TAG4("itrm"));
    return v?FN(0x197dcb0,uint64_t (*)(const void *))(v):0;
}
static bool train_position(uint32_t p) {
    return p && p!=2 && p<=0x4000 && !(p&(p-1));
}
static void train_scan(UiTraining *s,void *root,unsigned depth,uint32_t base) {
    UiMenuChildren c=train_children(root);
    for (void **p=c.begin;p!=c.end && s->masks<384;p++) {
        void *item=*p;
        if (!item || !is_readable(item,0x38)) continue;
        void *rec=AT(item,8);
        if (ui_exact(item,0x5811b88)) {
            uint32_t pos=ui_number(rec,TAG4("id  "));
            if (depth) train_scan(s,item,depth-1,base?base:train_position(pos)?pos:0);
            continue;
        }
        uint64_t mask=train_mask(rec);
        if (!mask) continue;
        uint32_t pos=base?base:ui_number(rec,TAG4("posn"));
        if (!train_position(pos)) continue;
        size_t i=0;
        while (i<s->masks && s->native[i].mask!=mask) i++;
        if (i<s->masks && s->native[i].position==pos) continue;
        UiNativeTrain *r=&s->native[s->masks];
        *r=(UiNativeTrain){.position=pos,.mask=mask};
        if (i<s->masks) r->targets=s->native[i].targets;
        else for (int k=0;k<47;k++) {
            int8_t attr=FN(0x19cfc00,int8_t (*)(int))(k);
            uint8_t key=0;
            if (FN(0x19cf110,bool (*)(int8_t,uint64_t,int8_t,uint8_t *))(attr,mask,-1,&key)) {
                if (key) r->targets.key|=UINT64_C(1)<<k;
                else r->targets.preferable|=UINT64_C(1)<<k;
            }
        }
        s->masks++;
    }
}
static uint64_t train_nearest(UiTraining *s,const Fm24TrainingItem *item) {
    Fm24TrainingHighlights t={item->key_targets,item->preferred_targets};
    uint64_t mask=0,best=0;
    for (size_t i=0;i<s->masks;i++) {
        const UiNativeTrain *r=&s->native[i];
        if (r->position!=item->base) continue;
        uint64_t score=fm24_training_similarity(t,r->targets);
        if (!mask || score>best) { best=score; mask=r->mask; }
    }
    return mask;
}
/* The stock position popup uses an SI list of icon records at 40cdbe,
 * with a four-byte alignment value. Keep the selection tick in that list. */
static void train_icons(void *rec,Fm24RatingResult stars,bool tick) {
    char path[64];
    snprintf(path,sizeof path,"icons/custom/role rating/stars/%u",stars.code_high);
    uint64_t list[3]={0};
    FN(0x197a840,SiDestroy)(list);
    for (int i=0;i<1+(int)tick;i++) {
        UiRoleRecord icon={0};
        UiFullValue v={0};
        FN(0x1973210,SiDestroy)(&icon);
        ui_put_string(&icon,TAG4("icon"),i?"icons/16px/tick":path);
        FN(0x197d920,SiMake)(&v,&icon);
        FN(0x197b1b0,SiMake)(list,&v);
        ui_role_val_dtor(&v);
        FN(0x19732f0,SiDestroy)(&icon);
    }
    int32_t align=4;
    UiFullValue v={0};
    FN(0x197e910,SiMake)(&v,&align);
    ui_put(rec,TAG4("ical"),&v);
    FN(0x197d600,SiMake)(&v,list);
    ui_put(rec,TAG4("ic0L"),&v);
    FN(0x197a920,SiDestroy)(list);
}
static bool train_leaf(UiTraining *s,void *parent,unsigned ph,size_t index) {
    const Fm24TrainingItem *x=&s->view.menu[ph].items[index];
    void *mem=FN(0x1a5f0,void *(*)(size_t))(0x38);
    if (!mem) return false;
    void *item=FN(0x10f1290,void *(*)(void *,uint32_t))(mem,TAG4("ft00")+(uint32_t)index);
    InterlockedIncrement((LONG *)AT(item,0x20));
    void *rec=AT(item,8);
    ui_put_string(rec,TAG4("text"),x->name_zh);
    if (x->hint_zh && *x->hint_zh) ui_put_string(rec,TAG4("hint"),x->hint_zh);
    ui_put_u32(rec,TAG4("evid"),ph?TAG4("fmOc"):TAG4("iPch"));
    ui_put_u32(rec,TAG4("fmTc"),(uint32_t)index+1);
    ui_put_u32(rec,TAG4("fmTu"),s->view.current.owner.uid);
    ui_put_u32(rec,TAG4("fmTv"),s->token);
    ui_put_u32(rec,TAG4("posn"),x->value.position);
    if (x->rating.known && x->rating.code_high) train_icons(rec,x->rating,x->checked);
    else train_put_bool(rec,TAG4("tick"),x->checked);
    if (!ph) {
        UiFullValue v; ui_role_val_u64(&v,s->bridge[index]);
        ui_put(rec,TAG4("itrm"),&v);
        train_put_bool(rec,TAG4("diti"),true);
    }
    train_append(parent,item);
    return true;
}
static bool train_fill(UiTraining *s,void *root,unsigned ph) {
    const Fm24Dropdown *menu=&s->view.menu[ph];
    if (!train_leaf(s,root,ph,0)) return false;
    for (size_t i=0;i<menu->groups;i++) {
        const Fm24TrainingGroup *g=&menu->group[i];
        void *sub=root;
        if (g->base!=1) {
            sub=train_source();
            if (!sub) return false;
            ui_put_u32(AT(sub,8),TAG4("id  "),g->base);
            ui_put_string(AT(sub,8),TAG4("text"),g->label);
            train_put_bool(AT(sub,8),TAG4("tick"),g->checked);
            train_append(root,sub);
        }
        for (size_t j=g->first;j<g->first+g->count;j++)
            if (!train_leaf(s,sub,ph,j)) return false;
    }
    return true;
}
static UiTraining *train_slot(void *host,bool create) {
    if (!host) return NULL;
    for (unsigned i=0;i<6;i++) if (training[i].host==host) return &training[i];
    if (!create) return NULL;
    UiTraining *s=&training[train_hand++%6];
    memset(s,0,sizeof *s);
    s->host=host;
    return s;
}
static void *train_host(void *p) {
    for (int i=0;p && i<18;i++,p=si_parent(p))
        if (ui_exact(p,0x57531d8) || si_widget_id(p)==TAG4("fmTJ")) return p;
    return NULL;
}
static bool train_owner(void *ip,Fm24Trainee *owner,int32_t *index,void **team) {
    if (!career_sync() || !ui_exact(ip,0x566ff18) || !is_readable(ip,0x6b7)) return false;
    void *begin=ui_link(ip,0x670);
    if (!begin || !is_readable(begin,8) || AT(begin,8)!=ui_link(ip,0x678)) return false;
    const UiFullValue *v=FN(0x197ae50,SiIndexed)(AT(ip,0x670),0);
    if (!v || !v->storage[0]) return false;
    *index=FN(0x197dc80,int32_t (*)(const void *))(v);
    int32_t tid=rd_u32(AT(ip,0x658))&0x7fffff;
    if (!ui_person_idx_ok(*index) || !ui_person_idx_ok(tid) ||
        !ui_link(g_st.img.image,0x642ed68)) return false;
    *team=FN(0x23e0430,SiLookup)(tid);
    void *person=ui_person(*index);
    if (!ui_exact(*team,0x5a78848) || !ui_player(person)) return false;
    /* 24d1850 -> 137374aa encodes db index +8 into dref. The
     * stable Windows TEAM and PERSON UIDs are at +0xc. */
    *owner=(Fm24Trainee){g_ui_career_id,rd_u32(AT(*team,12)),rd_u32(AT(person,12))};
    return owner->uid && owner->team;
}
static bool train_matches(UiTraining *s) {
    Fm24Trainee live;
    int32_t index;
    void *team;
    return s && s->view.open && train_owner(s->popup[0],&live,&index,&team) &&
           index==s->index && live.uid==s->view.current.owner.uid &&
           live.team==s->view.current.owner.team && live.career==s->view.current.owner.career;
}
static void train_focus_update(UiTraining *);
static void train_caption(UiTraining *s) {
    for (unsigned ph=0;ph<2;ph++) {
        const char *text=s->view.menu[ph].caption;
        if (text) ui_role_set_str(s->popup[ph],TAG4("text"),text);
    }
}
static void train_sync(void *host,bool force) {
    if (!host || !g_ui_fullport_ready || !ui_role_api_check() || !career_sync()) return;
    void *ip=ui_desc(host,TAG4("itpu")),*op=ui_desc(host,TAG4("fmOT"));
    if (!ui_exact(ip,0x566ff18) || !ui_exact(op,0x581f858) || !ui_desc(host,TAG4("fmTR"))) {
        static unsigned misses;
        if (force && misses++<12) ui_probe("FPORT bind P2 waiting host=%08x ip_vt=%x op_vt=%x marker=%d",
             si_widget_id(host),ui_vtable_rva(ip),ui_vtable_rva(op),!!ui_desc(host,TAG4("fmTR")));
        return;
    }
    UiTraining *s=train_slot(host,true);
    void *roots[]={ui_link(ip,0x4f8),ui_link(op,0x4f8)},*team=NULL;
    Fm24Trainee owner;
    int32_t index=-1;
    if (!train_owner(ip,&owner,&index,&team) || !ui_exact(roots[0],0x5811b88) ||
        !ui_exact(roots[1],0x5811b88) || roots[0]==roots[1]) {
        if (s->view.open) fm24_train_close(&s->view);
        if (!ui_bool_prop(op,TAG4("disa"),true)) ui_role_set_bool(op,TAG4("disa"),true);
        if (force) ui_probe("FPORT bind P2 waiting teamRef=%08x team_vt=%x person=%d person_vt=%x roots=%x/%x",
                            rd_u32(AT(ip,0x658)),ui_vtable_rva(team),index,ui_vtable_rva(ui_person(index)),
                            ui_vtable_rva(roots[0]),ui_vtable_rva(roots[1]));
        return;
    }
    bool editable=rd_byte(AT(ip,0x6b6))!=0;
    if (ui_bool_prop(op,TAG4("disa"),true)==editable) ui_role_set_bool(op,TAG4("disa"),!editable);
    if (!force && !s->dirty && s->view.open && s->view.editable==editable &&
        owner.uid==s->view.current.owner.uid && owner.team==s->view.current.owner.team &&
        s->popup[0]==ip && s->popup[1]==op && s->index==index &&
        s->root[0]==roots[0] && s->root[1]==roots[1] &&
        s->first[0]==train_first(roots[0]) && s->first[1]==train_first(roots[1])) return;
    if (ui_link(ip,0x558) || ui_link(op,0x558)) {
        /* Layout may fire while a menu owns references to its visible rows. */
        if (s->popup[0]!=ip || s->popup[1]!=op || s->view.editable!=editable ||
            s->view.current.owner.uid!=owner.uid || s->view.current.owner.team!=owner.team)
            s->dirty=true;
        return;
    }
    s->popup[0]=ip; s->popup[1]=op; s->index=index;
    s->dirty=true;
    if (!train_path[0]) return;
    Fm24TrainingPair pair;
    if (!fm24_train_load_with_focus(train_path,owner,&pair,&s->focus)) {
        fm24_train_close(&s->view);
        ui_role_set_bool(op,TAG4("disa"),true);
        ui_probe("FPORT P2 read failed uid=%u",owner.uid);
        return;
    }
    UiScores scores=ui_scores(index,team);
    if (!++train_token) ++train_token;
    s->token=train_token;
    Fm24TrainingInput in={.owner=owner,.view_id=s->token,.revision=s->token,
        .goalkeeper=scores.available && scores.r.positions[0]>=15,.editable=editable,
        .ip_inherited=!pair.phase[0].position && ui_link(ip,0x688)!=NULL,
        .ratings=scores.available?&scores.r:NULL,.assessment=scores.a.club?&scores.a:NULL};
    void *first=train_first(roots[0]);
    if (first && !ui_number(AT(first,8),TAG4("fmTv"))) {
        s->masks=0;
        train_scan(s,roots[0],3,0);
    } else if (!s->masks) train_scan(s,roots[0],3,0);
    if (!in.goalkeeper) for (size_t i=0;i<s->masks && in.positions<13;i++) {
        uint32_t pos=s->native[i].position;
        if (pos==1) continue;
        size_t j=0;
        while (j<in.positions && in.order[j]!=pos) j++;
        if (j==in.positions) in.order[in.positions++]=pos;
    }
    if (fm24_train_open(&s->view,&in,&pair)!=FM24_TRAIN_OK) {
        ui_role_set_bool(op,TAG4("disa"),true);
        ui_probe("FPORT P2 model rejected uid=%u positions=%zu",owner.uid,in.positions);
        return;
    }
    size_t mapped=0;
    for (size_t i=1;i<s->view.menu[0].count;i++) {
        s->bridge[i]=train_nearest(s,&s->view.menu[0].items[i]);
        if (s->bridge[i]) mapped++;
    }
    /* A not-yet-populated stock menu must not be replaced with simulated
     * role words. Keep it untouched until its native masks arrive. */
    bool ip_ready=mapped && mapped+1==s->view.menu[0].count;
    void *tmp[2]={ip_ready?train_source():NULL,train_source()};
    bool ok=tmp[1] && train_fill(s,tmp[1],1) && (!ip_ready || (tmp[0] && train_fill(s,tmp[0],0)));
    if (ok) for (unsigned ph=0;ph<2;ph++) {
        if (tmp[ph]) {
            UiMenuChildren old;
            memcpy(&old,AT(roots[ph],0x38),sizeof old);
            memcpy(AT(roots[ph],0x38),AT(tmp[ph],0x38),sizeof old);
            memcpy(AT(tmp[ph],0x38),&old,sizeof old);
        }
        s->root[ph]=roots[ph]; s->first[ph]=train_first(roots[ph]);
    }
    train_release(tmp[0]); train_release(tmp[1]);
    if (ok) { s->goalkeeper=in.goalkeeper; s->dirty=false; train_focus_update(s); train_caption(s); }
    else fm24_train_close(&s->view);
    unsigned rated[2]={0};
    if (ok) for (unsigned ph=0;ph<2;ph++)
        for (size_t i=1;i<s->view.menu[ph].count;++i) rated[ph]+=s->view.menu[ph].items[i].rating.known;
    ui_probe("FPORT P2 menus uid=%u team=%u editable=%d GK=%d masks=%zu itpu=%zu/%zu fmOT=%zu version=%u stars=%u/%u",
        owner.uid,owner.team,editable,in.goalkeeper,s->masks,ok?mapped:0,
        ok?s->view.menu[0].count-1:0,ok?s->view.menu[1].count-1:0,s->token,rated[0],rated[1]);
}
typedef struct {
    UiTraining *s;
    uint32_t position,action_type;
    uint64_t mask;
} TrainAction;
static bool train_apply(void *data) {
    TrainAction *a=data;
    if (!train_matches(a->s)) return false;
    unsigned char *ip=a->s->popup[0];
    if (!ip[0x6b6] || FN(0x10e8140,bool (*)(void *))(ip+0x6a0)) return false;
    unsigned char saved[12],mode=ip[0x6b4];
    memcpy(saved,ip+0x688,sizeof saved);
    memcpy(ip+0x688,&a->mask,8);
    memcpy(ip+0x690,&a->position,4);
    ip[0x6b4]=1;
    bool sent=FN(0x40d9b0,bool (*)(void *,bool,const uint32_t *))(ip,true,&a->action_type);
    if (!sent && train_matches(a->s)) {
        memcpy(ip+0x688,saved,sizeof saved);
        ip[0x6b4]=mode;
    }
    return sent;
}
static bool train_publish(void *data,const Fm24TrainingEdit *edit) {
    Fm24TrainingFile file={train_path};
    bool ok=fm24_train_store_apply(&file,edit,edit->phase?NULL:train_apply,data);
    if(ok) career_changed();
    return ok;
}
static void train_pick(void *host,unsigned ph,void *event) {
    UiTraining *s=train_slot(host,false);
    uint32_t token=ui_number(event,TAG4("fmTc"));
    if (!train_matches(s) || s->dirty || !token || token>s->view.menu[ph].count ||
        !rd_byte(AT(s->popup[0],0x6b6)) ||
        ui_number(event,TAG4("fmTu"))!=s->view.current.owner.uid ||
        ui_number(event,TAG4("fmTv"))!=s->token) {
        ui_probe("FPORT P2 stale selection phase=%u token=%u",ph,token);
        return;
    }
    size_t i=token-1;
    Fm24TrainingItem *item=&s->view.menu[ph].items[i];
    TrainAction a={.s=s,.position=item->value.position,.mask=s->bridge[i]};
    if (a.position!=ui_number(event,TAG4("posn"))) return;
    if (!ph) {
        if ((!item->clear && !a.mask) || a.mask!=train_mask(event)) return;
        if (item->clear && !s->view.current.phase[0].position) return;
        void *date=FN(0x1975340,SiRecordGet)(event,TAG4("enDT"));
        FN(0x20fdf60,void *(*)(void *,uint32_t *,const void *))(
            FN(0x20fde20,void *(*)(void))(),&a.action_type,date);
    }
    Fm24TrainingEvent choice=fm24_train_event(&s->view,ph,i);
    Fm24TrainStatus status=fm24_train_choose(&s->view,choice,s->view.revision+1,train_publish,&a);
    ui_probe("FPORT P2 FM24TRN2 uid=%u phase=%u key=%s position=%x status=%d",
        choice.owner.uid,ph,item->key?item->key:"clear",a.position,status);
    s->dirty=true;
    if (status==FM24_TRAIN_OK && train_matches(s)) { train_focus_update(s); train_caption(s); }
}
static bool train_event(void *w,uint32_t e,void *data,unsigned kind,Fm24Ui1Handler orig) {
    InterlockedIncrement(&g_inflight);
    bool result=false;
    bool target=kind==2 || si_widget_id(w)==(kind?TAG4("fmOT"):TAG4("itpu"));
    bool pick=e==TAG4("iPch") || e==TAG4("fmOc");
    bool end=ui_is_teardown_event(e);
    bool paint=ui_lifecycle(e) || e==TAG4("imst") || e==TAG4("CoUp");
    bool before=e==TAG4("clic") || e==TAG4("clci") || e==TAG4("keyd");
    if (!target || g_stopping || !(pick || end || paint || before)) {
        result=orig(w,e,data);
    } else if (pick && ui_value(data,TAG4("fmTv"))) {
        /* Never pass an expired custom selection to the stock iPch action. */
        if (!training_busy) {
            training_busy=true;
            train_pick(train_host(w),e==TAG4("fmOc"),data);
            training_busy=false;
        }
        result=true;
    } else {
        if (!training_busy && end && kind==2) {
            UiTraining *s=train_slot(w,false);
            if (s) memset(s,0,sizeof *s);
        }
        if (!training_busy && before) {
            training_busy=true; train_sync(train_host(w),false); training_busy=false;
        }
        result=orig(w,e,data);
        if (!training_busy && paint && !end) {
            training_busy=true; train_sync(train_host(w),false); training_busy=false;
        }
    }
    InterlockedDecrement(&g_inflight);
    return result;
}
static bool ui_train_ip(void *w,uint32_t e,void *data) {
    return train_event(w,e,data,0,FN(0x40d230,Fm24Ui1Handler));
}
static bool ui_train_oop(void *w,uint32_t e,void *data) {
    return train_event(w,e,data,1,FN(0x11ca450,Fm24Ui1Handler));
}
static bool ui_train_info(void *w,uint32_t e,void *data) {
    return train_event(w,e,data,2,FN(0x0a0c6d0,Fm24Ui1Handler));
}
static void ui_train_refresh(void *w,const void *value,const void *changed) {
    InterlockedIncrement(&g_inflight);
    bool outer=!g_stopping && !training_busy;
    if (outer) training_busy=true;
    FN(0xa0a7f0,void (*)(void *,const void *,const void *))(w,value,changed);
    if (outer) { train_sync(w,true); training_busy=false; }
    InterlockedDecrement(&g_inflight);
}
static void ui_train_show(void *w,bool alt) {
    InterlockedIncrement(&g_inflight);
    if (!training_busy && !g_stopping &&
        (si_widget_id(w)==TAG4("itpu") || si_widget_id(w)==TAG4("fmOT") || si_widget_id(w)==TAG4("itat"))) {
        training_busy=true;
        void *host=train_host(w);
        ui_probe("FPORT bind P2 show popup=%08x host=%08x root_vt=%x",si_widget_id(w),
                 si_widget_id(host),ui_vtable_rva(ui_link(w,0x4f8)));
        train_sync(host,true);
        training_busy=false;
    }
    FN(0x11cce90,void (*)(void *,bool))(w,alt);
    InterlockedDecrement(&g_inflight);
}
