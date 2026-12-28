#include "fm24pro_focus.h"

/* Player attributes: Epic 943833 stores hiat on the +38 property interface
 * at +440. Compare the two live lists before writing. This also handles a
 * player switch or a skin replacing the native widget at the same address. */
static bool tf_list_matches(void *record,uint32_t key,const uint8_t *ids,unsigned count) {
    void *list=view_list(ui_value(record,key));
    if(!list || view_count(list)!=count) return false;
    for(unsigned i=0;i<count;i++) {
        void *v=FN(0x197ae50,SiIndexed)(list,i);
        if(!v || FN(0x197dc80,int32_t (*)(const void *))(v)!=ids[i]) return false;
    }
    return true;
}
static bool tf_overlay(void *w,uint32_t person,const uint8_t *required,unsigned n,
                       const uint8_t *preferred,unsigned m,const char *origin) {
    if(!person || !ui_exact(w,0x573a8b8) || !is_readable(w,0x488)) return false;
    uint32_t target=ui_panel_person(w);
    if(!target || (target&0x7fffff)!=(person&0x7fffff)) return false;
    void *rec=view_record((const UiFullValue *)AT(w,0x478));
    if(!n && !m && !rec) return true;
    if(rec && tf_list_matches(rec,TAG4("hiaR"),required,n) &&
       tf_list_matches(rec,TAG4("hiaP"),preferred,m)) return true;
    bool ok=view_attribute_lists(w,required,n,preferred,m);
    ui_probe("FPORT hiat page=%s player=%u required=%u preferred=%u ok=%d",origin,person&0x7fffff,n,m,ok);
    return ok;
}
static void *tf_ancestor(void *w,unsigned vt) {
    for(int i=0;i<24 && w && si_is_widget(w);i++,w=si_parent(w))
        if(ui_exact(w,vt)) return w;
    return NULL;
}
static void ui_profile_highlights(void *p,const Fm24Profile *model,int selected) {
    if(!model->player || model->report) return;
    void *page=tf_ancestor(p,0x574f7a8);
    if(!page) return;
    /* skpa forwarding in 9da3c8 uses the overview's patt link at +1e8. */
    void *attrs=ui_link(page,0x1e8);
    if(!ui_exact(attrs,0x573a8b8) || si_widget_id(attrs)!=TAG4("patt")) attrs=ui_desc(page,TAG4("patt"));
    const Fm27Role *role=NULL;
    if(selected>=0 && (size_t)selected<model->total) {
        const char *key=model->rows[selected].key;
        for(unsigned i=0;key && i<VIEW_ROLES;i++)
            if(fm27_roles[i].phase==model->phase && !strcmp(key,fm27_roles[i].key)) { role=&fm27_roles[i]; break; }
        if(!role) return;
    }
    tf_overlay(attrs,model->player,role?role->hiPc:NULL,role?role->hiPc_count:0,
               role?role->hiPa:NULL,role?role->hiPa_count:0,"profile");
}
static void tf_training_highlights(UiTraining *s,int focus) {
    void *page=tf_ancestor(s->host,0x5756678);
    if(!page) return;
    /* a1d5e1 resolves aptt. Inbox fmTJ does not own this page. */
    void *w=ui_link(page,0x1e0);
    if(!ui_exact(w,0x573a8b8) || si_widget_id(w)!=TAG4("aptt")) w=ui_desc(page,TAG4("aptt"));
    if(!ui_exact(w,0x573a8b8)) w=ui_desc(page,TAG4("patt"));
    if(!ui_exact(w,0x573a8b8)) return;
    uint64_t mask=0;
    memcpy(&mask,AT(s->popup[0],0x688),8);
    Fm24TrainingHighlights legacy={0};
    for(size_t i=0;i<s->masks;i++) if(mask && s->native[i].mask==mask) { legacy=s->native[i].targets;break; }
    Fm24TrainingHighlights h=tf_highlights(&s->view.current,legacy,s->goalkeeper,focus);
    uint8_t keys[47],pref[47];
    unsigned a=0,b=0;
    for(unsigned i=0;i<47;i++) {
        if(h.key&(UINT64_C(1)<<i)) keys[a++]=i;
        else if(h.preferable&(UINT64_C(1)<<i)) pref[b++]=i;
    }
    tf_overlay(w,0x1000000u|(unsigned)s->index,keys,a,pref,b,"training");
}
/* a1d8d7..a1d8eb. FM24 maps several of the new training focuses to
 * the same native action. Use its exact attribute set for legacy saves. */
static uint64_t tf_native(int id) {
    if(id<0 || id>127) return 0;
    static uint64_t bits[128];
    static bool known[128];
    if(!known[id]) {
        for(int k=15;k<=68;k++) if(FN(0x39356c0,bool (*)(int8_t,int8_t))(id,k)) {
            int j=FN(0x19cfbe0,int8_t (*)(int8_t))(k);
            if(j>=0 && j<47) bits[id]|=UINT64_C(1)<<j;
        }
        known[id]=true;
    }
    return bits[id];
}
static bool tf_context(UiTraining *s,void *w,unsigned *rehab) {
    *rehab=0;
    if(!s || !ui_exact(w,0x5670ac8) || !is_readable(w,0x690) || si_widget_id(w)!=TAG4("itat") ||
       !rd_byte(AT(w,0x66f)) || view_count(AT(w,0x628))!=1 ||
       FN(0x10e8140,bool (*)(void *))(AT(w,0x678))) return false;
    void *v=FN(0x197ae50,SiIndexed)(AT(w,0x628),0);
    if(!v || FN(0x197dc80,int32_t (*)(const void *))(v)!=s->index) return false;
    void *list=view_list((UiFullValue *)AT(w,0x640));
    unsigned n=view_count(list);
    for(unsigned i=0;i<n;i++) {
        void *v=FN(0x197ae50,SiIndexed)(list,i);
        int id=v?FN(0x197dc40,int8_t (*)(const void *))(v):-1;
        if(id>=0 && id<5) *rehab|=1u<<id;
    }
    return true;
}
static bool tf_item(UiTraining *s,void *parent,int id,bool checked) {
    unsigned token=id+2;
    if(!view_leaf(parent,id<0?"无":fm27_training_focuses[id].chinese,NULL,TAG4("itch"),token,
                  (Fm24RatingResult){0},checked)) return false;
    UiMenuChildren c=train_children(parent);
    if(!c.begin || c.end<=c.begin) return false;
    void *rec=AT(c.end[-1],8);
    ui_put_u32(rec,TAG4("fmTf"),token);
    ui_put_u32(rec,TAG4("fmTu"),s->view.current.owner.uid);
    ui_put_u32(rec,TAG4("fmTv"),s->token);
    return true;
}
static void train_focus_update(UiTraining *s) {
    void *w=ui_desc(s->host,TAG4("itat"));
    unsigned rehab=0;
    bool available=tf_context(s,w,&rehab);
    s->focus_popup=available?w:NULL;
    int selected=s->focus;
    if(selected==-2) {
        int native=available?(int8_t)rd_byte(AT(w,0x668)):-1;
        selected=tf_resolve(s->goalkeeper,rehab,native,tf_native(native));
    }
    tf_training_highlights(s,selected);
    if(!available || ui_link(w,0x558)) return;
    void *root=ui_link(w,0x4f8);
    if(!ui_exact(root,0x5811b88) || root==s->root[0] || root==s->root[1]) return;
    void *tmp=train_source();
    if(!tmp) return;
    bool ok=tf_item(s,tmp,-1,selected<0);
    for(unsigned k=0;ok && k<FM27_TRAINING_FOCUS_COUNT;k++) {
        unsigned id=fm27_training_focus_order[k];
        if(tf_eligible(s->goalkeeper,rehab,id)) ok=tf_item(s,tmp,id,selected==(int)id);
    }
    if(!ok) { train_release(tmp);return; }
    view_replace(root,tmp);
    const char *text=selected<0?"无":fm27_training_focuses[selected].chinese;
    if(!ui_text_equal(w,text)) ui_role_set_str(w,TAG4("text"),text);
    UiMenuChildren rows=train_children(root);
    ui_probe("FPORT focus uid=%u GK=%d rehab=%x rows=%u selected=%d",s->view.current.owner.uid,
        s->goalkeeper,rehab,rows.begin?(unsigned)(rows.end-rows.begin):0,selected);
}
typedef struct { UiTraining *slot; void *popup; int id; uint32_t type; } UiFocusAction;
static bool tf_dispatch(void *arg) {
    UiFocusAction *a=arg;
    unsigned rehab;
    if(!train_matches(a->slot) || !tf_context(a->slot,a->popup,&rehab) ||
       (a->id>=0 && !tf_eligible(a->slot->goalkeeper,rehab,a->id))) return false;
    int8_t *field=(int8_t *)AT(a->popup,0x668),prior=*field;
    int8_t goal=a->id<0?-1:fm27_training_focuses[a->id].fm24_focus_id;
    if(prior==goal) return true;
    *field=goal;
    bool ok=FN(0x410490,bool (*)(void *,bool,const uint32_t *))(
        a->popup,rd_byte(AT(a->popup,0x66d))!=0,&a->type);
    if(!ok && train_matches(a->slot) && a->slot->focus_popup==a->popup && ui_exact(a->popup,0x5670ac8))
        *field=prior;
    return ok;
}
static void tf_pick(void *w,void *data) {
    UiTraining *s=train_slot(train_host(w),false);
    unsigned rehab,token=ui_number(data,TAG4("fmTf"));
    if(!s || !token || token>FM27_TRAINING_FOCUS_COUNT+1 || s->focus_popup!=w || s->dirty ||
       s->token!=ui_number(data,TAG4("fmTv")) || s->view.current.owner.uid!=ui_number(data,TAG4("fmTu")) ||
       !train_matches(s) || !tf_context(s,w,&rehab)) return;
    int id=(int)token-2;
    if(id!=-1 && !tf_eligible(s->goalkeeper,rehab,id)) return;
    Fm24Trainee key=s->view.current.owner;
    Fm24TrainingPlayer player={key.career,key.team,key.uid};
    UiFocusAction action={s,w,id,0};
    void *date=FN(0x1975340,SiRecordGet)(data,TAG4("enDT"));
    FN(0x20fdf60,void *(*)(void *,uint32_t *,const void *))(
        FN(0x20fde20,void *(*)(void))(),&action.type,date);
    bool ok=fm24_training_focus_action(train_path,player,id,tf_dispatch,&action);
    if(ok) career_changed();
    ui_probe("FPORT focus commit=%d uid=%u id=%d",ok,player.uid,id);
    if(ok && train_matches(s) && s->focus_popup==w) {
        s->focus=id;
        const char *text=id<0?"无":fm27_training_focuses[id].chinese;
        if(!ui_text_equal(w,text)) ui_role_set_str(w,TAG4("text"),text);
        tf_training_highlights(s,id);
    }
}
static bool ui_full_indiv_train_detour(void *w,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    bool custom=e==TAG4("itch") && data && ui_value(data,TAG4("fmTf"));
    bool result=true;
    if(custom) {
        if(!training_busy && !g_stopping) {
            training_busy=true;tf_pick(w,data);training_busy=false;
        }
    } else result=FN(0x40fd00,Fm24Ui1Handler)(w,e,data);
    InterlockedDecrement(&g_inflight);
    return result;
}
