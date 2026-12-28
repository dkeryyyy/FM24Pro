/* Native position instructions dialog. The source card and the edit buffer
 * outlive the role popover. Native children are only used on the UI thread. */
#include "../win-full-port/host/fm24/fm24_player_instructions_controls.h"
typedef struct {
    void *dialog,*menu,*origin,*button[FM24_ROLE_OPTION_COUNT];
    UiRolePanel source;
    Fm24PiDraft draft;
    Fm24PiSelection history[32];
    unsigned depth;
    uint8_t index;
    bool painted;
} UiPi;
static UiPi pi_dialog;
static _Thread_local bool pi_busy;
typedef struct {
    void *owner,*card,*panel;
    uint64_t time;
    uint32_t mask;
    int slot,person,phase;
    bool personal;
} PiOrigin;
static _Thread_local PiOrigin pi_pending;

static bool pi_source_live(const UiRolePanel *b) {
    if(!b || !b->valid || !b->owner || b->card_slot<0 || b->card_slot>=26 ||
       (b->phase!=0 && b->phase!=1) ||
       b->pitch_id!=(b->phase?FM24_ROLE_RIGHT_PITCH:FM24_ROLE_LEFT_PITCH) ||
       (b->owner==g_ui_oop_tactic)!=(b->phase==1)) return false;
    return ui_pitch_tactic_raw(b->phase?g_ui_right_pitch:g_ui_left_pitch)==b->owner &&
           ui_exact(b->card,FM24_WIN_CARD_VT_RVA) && ui_link(b->card,0x1b0)==b->owner &&
           si_widget_id(b->card)==b->position_mask && rd_byte(AT(b->card,0x1d2))==b->card_slot &&
           ui_role_read_i32(AT(b->owner,0x1398+4*b->card_slot))==b->person_index;
}

/* abcce0 normally redispatches shPI via the panel's +3d0 owner, which
 * is the primary tactic even for fmP2. Like tactics_pi_open on Mac,
 * call CLIENT_TACTIC's shPI implementation with the actual card owner.
 * 229510 translates TsIx to TcIx and retains that owner for the dialog. */
static bool pi_open(UiRolePanel *b) {
    if(!pi_source_live(b) || !b->menu_count) {
        ui_probe("FPORT PI open ignored stale source");
        return true;
    }
    PiOrigin origin={.owner=b->owner,.card=b->card,.panel=b->panel,.mask=b->position_mask,
        .slot=b->card_slot,.person=b->person_index,.phase=b->phase,
        .personal=b->personal && b->uid && ui_person_idx_ok(b->person_index),.time=GetTickCount64()};
    uint64_t request[8]={0};
    FN(0x104d2a0,void (*)(void *,uint32_t,uint32_t))(request,TAG4("shPI"),0);
    UiFullValue v={0};
    FN(0x197d310,UiRoleValBoolFn)(&v,(unsigned)origin.slot);
    ui_put(request,TAG4("TsIx"),&v);
    if(origin.personal) {
        uint64_t list[3]={0};
        FN(0x197a840,SiDestroy)(list);
        FN(0x197d3a0,UiRoleValBoolFn)(&v,(uint32_t)origin.person);
        FN(0x197b1b0,SiMake)(list,&v);
        ui_role_val_dtor(&v);
        FN(0x197d700,SiMake)(&v,list);
        ui_put(request,TAG4("sltd"),&v);
        FN(0x197a920,SiDestroy)(list);
    }
    pi_pending=origin;
    ui_probe("FPORT PI open phase=%d mask=%x slot=%d personal=%d owner=%p",
             origin.phase,origin.mask,origin.slot,origin.personal,origin.owner);
    bool opened=FN(0x229510,bool (*)(void *,void *))(origin.owner,request);
    FN(0x19732f0,SiDestroy)(request);
    if(!opened) pi_pending=(PiOrigin){0};
    return true;
}
static bool pi_current(const UiPi *q) {
    const UiRolePanel *b=&q->source;
    return q->dialog && ui_link(q->dialog,0x2c0)==b->owner &&
           rd_byte(AT(q->dialog,0x2d0))==q->index && pi_source_live(b) &&
           (int)q->draft.phase==b->phase;
}
static bool pi_bind(void *p,UiPi *q) {
    void *owner=ui_link(p,0x2c0);
    if((!ui_exact(owner,FM24_WIN_TACTIC_CLIENT_VT_RVA) &&
        !ui_exact(owner,FM24_WIN_TACTIC_MATCH_VT_RVA)) || !is_readable(p,0x2f0)) return false;
    void *pitch=owner==g_ui_oop_tactic?g_ui_right_pitch:g_ui_left_pitch;
    if(ui_pitch_tactic_raw(pitch)!=owner) return false;
    void *cards=ui_pitch_cards(pitch);
    if(!cards || !ui_desc(p,TAG4("fmMB"))) return false;
    uint8_t index=rd_byte(AT(p,0x2d0));
    bool pending=pi_pending.owner && GetTickCount64()-pi_pending.time<5000;
    if(pending && (pi_pending.owner!=owner || pi_pending.phase!=(owner==g_ui_oop_tactic))) return false;
    /* 130f0d -> 3a9a940 -> 1c1f310 uses the inverse position-to-roster
     * lookup at 1c1f440 before reading owner+1398. Slots can differ. */
    if(!pending && (index>=11 || !is_readable(owner,0x2500))) return false;
    int slot=pending?pi_pending.slot:FN(0x1c1f440,uint8_t (*)(void *,uint8_t))(AT(owner,0x360),index);
    if(slot<0 || slot>=26) return false;
    void *card=NULL;
    unsigned n=si_child_count(cards);
    for(unsigned i=0;i<n && i<32;i++) {
        void *c=si_child_at(cards,i);
        if(ui_exact(c,FM24_WIN_CARD_VT_RVA) && ui_link(c,0x1b0)==owner &&
           rd_byte(AT(c,0x1d2))==slot && (!pending || (c==pi_pending.card && si_widget_id(c)==pi_pending.mask))) {
            card=c; break;
        }
    }
    if(!card) return false;
    /* A multi-person edit cannot be represented by a single card. */
    uintptr_t a=(uintptr_t)rd_ptr(AT(p,0x2d8)),z=(uintptr_t)rd_ptr(AT(p,0x2e0));
    if(z!=a && (z-a!=8 || !is_readable((void *)a,8))) return false;
    memset(q,0,sizeof *q);
    UiRolePanel *b=&q->source;
    b->valid=true;
    if(!ui_role_bind_source(b,card) || b->owner!=owner || !pi_source_live(b) || b->selected_row<0 ||
       (pending && b->person_index!=pi_pending.person)) return false;
    Fm24TacticsRoleMenu m=fm24_tactics_role_menu(b->pitch_id,b->position_mask,b->centre_backs,b->dms);
    if(!m.count || m.count!=(size_t)b->menu_count) return false;
    q->draft.menu=m;
    q->draft.phase=(Fm27RolePhase)b->phase;
    for(int i=0;i<b->menu_count;i++) {
        const Fm27PositionRole *row=fm24_tactics_role_find(&m,b->role_ids[i],b->role_masks[i]);
        if(!row || strcmp(fm27_roles[row->role_index].key,b->keys[i])) return false;
        q->draft.menu.rows[i]=row;
    }
    /* The role menu may have been sorted by suitability. When leaving
     * personal mode, restore the position default before applying any
     * saved position role. Its display row need not be zero. */
    if(pending) {
        if(b->personal && !pi_pending.personal)
            for(int i=0;i<b->menu_count;i++)
                if(q->draft.menu.rows[i]==m.rows[0]) b->selected_row=i;
        b->personal=pi_pending.personal;
    } else if(z!=a) b->personal=true;
    const Fm24TacticsRoleRecord *saved=ep_menu_record(b->phase,b->position_mask,b->personal?b->uid:0,&m);
    if(saved) {
        for(int i=0;i<b->menu_count;i++)
            if(b->role_ids[i]==saved->role_id && b->role_masks[i]==saved->role_mask) b->selected_row=i;
        q->draft.current.instructions=saved->instructions & fm24_pi_phase_options(b->phase);
        q->draft.current.marking_target=saved->marking_target;
    }
    const Fm24TacticsRoleStore *store=ep_edit_store();
    if(!store || (unsigned)b->selected_row>=m.count) return false;
    Fm24TacticsRoleRecord key=ep_pi_key(b->phase,b->position_mask,b->personal?b->uid:0);
    for(size_t i=0;i<m.count;i++)
        q->draft.remembered[i]=ep_pi_recall(store,key,&m,q->draft.menu.rows[i]);
    q->draft.current.role=q->draft.menu.rows[b->selected_row];
    if(!fm24_pi_choose_role(&q->draft,b->selected_row)) return false;
    if(!(q->draft.current.instructions & FM24_PI_MARK_MASK)) q->draft.current.marking_target=0;
    q->draft.original=q->draft.current;
    q->origin=pending?pi_pending.panel:NULL;
    q->dialog=p;q->index=index;
    pi_pending=(PiOrigin){0};
    ui_probe("FPORT PI bind phase=%d mask=%x slot=%d index=%u origin=%d key=%s count=%d",
             b->phase,b->position_mask,b->card_slot,index,pending,b->keys[b->selected_row],b->menu_count);
    return true;
}
static int pi_selected(UiPi *q) {
    for(size_t i=0;i<q->draft.menu.count;i++) if(q->draft.current.role==q->draft.menu.rows[i]) return (int)i;
    return -1;
}
static void pi_style(UiPi *q,void *w,unsigned option) {
    if(!w || option>=FM24_ROLE_OPTION_COUNT) return;
    Fm24PiDraft *d=&q->draft;
    q->button[option]=w;
    Fm24PiState state=fm24_pi_display_state(d,option);
    bool active=state==FM24_PI_HARDCODED || state==FM24_PI_SELECTED;
    ui_hide(w,fm24_pi_state(d,option)==FM24_PI_UNAVAILABLE);
    ui_role_set_bool(w,PI_DISABLED,!fm24_pi_can_edit(d,option));
    if(option==34 || option==35) {
        int32_t target=active?(int32_t)d->current.marking_target:0;
        ui_role_set_int(w,TAG4("slct"),option==34?target-1:target);
    } else {
        ui_role_set_bool(w,TAG4("sltd"),active);
        const char *name=fm27_instruction_options[option].name.chinese;
        char text[144];snprintf(text,sizeof text,"%s%s",active?"✓ ":"",name?name:"");
        ui_role_set_str(w,TAG4("text"),text);
    }
}
static void pi_controls(UiPi *q) {
    void *p=q->dialog;
    Fm24PiDraft *d=&q->draft;
    Fm24PiLayout layout=fm24_pi_layout(d);
    bool ip=!d->phase,gk=layout.keeper;
    PiColumns columns=pi_columns(gk,ip);
    ui_hide(ui_desc(p,PI_KEEPER),!gk); ui_hide(ui_desc(p,PI_OUTFIELD),gk);
    ui_hide(ui_desc(p,columns.active),false); ui_hide(ui_desc(p,columns.inactive),true);
    ui_hide(ui_desc(p,PI_OPPOSITION_DIVIDER),true);
    memset(q->button,0,sizeof q->button);
    for(size_t i=0;i<sizeof tactics_pi_buttons/sizeof *tactics_pi_buttons;i++) {
        const TacticsPiButton *c=&tactics_pi_buttons[i];
        if(!tactics_pi_active_column(c->scope,ip,gk)) continue;
        void *scope=ui_desc(p,c->scope);
        if(c->group) scope=ui_desc(scope,c->group);
        pi_style(q,ui_desc(scope,c->widget),c->option);
    }
    if(ip && !gk) {
        void *ball=ui_desc(p,PI_PLAYER_BALL),*team=ui_desc(p,PI_TEAM_BALL);
        bool left=(d->menu.position->position_mask&0x111248)!=0;
        pi_style(q,ui_desc(ball,left?TAG4("left"):TAG4("righ")),9);
        pi_style(q,ui_desc(ball,left?TAG4("righ"):TAG4("left")),10);
        for(unsigned i=20;i<FM24_ROLE_OPTION_COUNT;i++)
            if(i==20 || i==21 || i==28 || i>=36) pi_style(q,si_find(team,tactics_pi_option_id(i)),i);
        void *follow=ui_desc(ui_desc(team,PI_MOVEMENT),PI_HOLD);
        q->button[0]=follow;
        ui_hide(follow,fm24_pi_state(d,24)==FM24_PI_UNAVAILABLE);
        ui_role_set_bool(follow,PI_DISABLED,!(d->current.instructions&PI_OPTION(24)));
    }
    unsigned low=ip?1:30,high=ip?2:29;
    void *slider=ui_desc(ui_desc(p,columns.active),ip?(gk?PI_PASS_KEEPER:PI_PASS_OUTFIELD):PI_CLDN);
    if(slider) {
        uint64_t selected=d->current.instructions | d->current.role->instructions.hardcoded;
        ui_role_set_int(slider,TAG4("minv"),1);ui_role_set_int(slider,TAG4("maxv"),3);
        ui_role_set_int(slider,TAG4("mnAv"),fm24_pi_can_edit(d,low)?1:2);
        ui_role_set_int(slider,TAG4("mxAv"),fm24_pi_can_edit(d,high)?3:2);
        ui_role_set_int(slider,TAG4("valu"),(selected&PI_OPTION(low))?1:(selected&PI_OPTION(high))?3:2);
    }
}
static bool pi_paint(UiPi *q,bool refresh) {
    void *p=q->dialog,*popup=ui_desc(p,TAG4("fmMR"));
    if(!ui_exact(popup,0x581f858)) return false;
    void *root=ui_link(popup,0x4f8);
    if(!ui_exact(root,0x5811b88)) return false;
    int sel=pi_selected(q);
    if(sel<0) return false;
    UiRolePanel *b=&q->source;
    if(!q->painted || q->menu!=root || refresh) {
        if(ui_link(popup,0x558)) { q->painted=false; return false; }
        void *tmp=train_source();
        if(!tmp) return false;
        for(int i=0;i<b->menu_count;i++)
            if(!view_leaf(tmp,b->names[i],b->descs[i],TAG4("fmMS"),i+1,b->ratings[i],i==sel)) {
                train_release(tmp); return false;
            }
        view_replace(root,tmp); q->menu=root;
    }
    ui_hide(si_parent(ui_desc(p,TAG4("menC"))),false);
    ui_hide(ui_desc(p,TAG4("fmML")),true);
    ui_hide(ui_desc(p,TAG4("fmMB")),false);
    ui_hide(ui_desc(p,TAG4("fmDu")),true);
    ui_hide(ui_desc(p,TAG4("fmMe")),true);
    ui_hide(ui_desc(p,TAG4("pres")),true);
    ui_role_set_bool(popup,PI_DISABLED,false);
    ui_role_set_str(popup,TAG4("text"),b->names[sel]);
    void *desc=ui_desc(p,TAG4("rolD"));
    ui_hide(si_parent(desc),false); ui_hide(desc,false);
    char summary[1024],text[2048];
    fm24pro_fp_summary(b->keys[sel],b->position_mask,q->draft.current.instructions,summary,sizeof summary);
    snprintf(text,sizeof text,"%s\n\n%s",b->descs[sel],summary);
    ui_role_set_str(desc,TAG4("text"),text);
    if(!q->painted) ui_role_set_int(p,TAG4("widt"),fm24_pi_layout(&q->draft).width);
    pi_controls(q);
    ui_role_set_bool(ui_desc(p,TAG4("ok  ")),PI_DISABLED,false);
    ui_role_set_bool(ui_desc(p,TAG4("undo")),PI_DISABLED,!q->depth);
    ui_role_set_bool(ui_desc(p,TAG4("revt")),PI_DISABLED,!fm24_pi_changed(&q->draft));
    ui_role_set_bool(ui_desc(p,TAG4("clea")),PI_DISABLED,!q->draft.current.instructions);
    q->painted=true;
    ui_probe("FPORT PI render phase=%d role=%s row=%d stars=%u changed=%d",b->phase,b->keys[sel],
             sel,b->ratings[sel].code_high,fm24_pi_changed(&q->draft));
    return true;
}
/* Same string conversion and release as 131186 and 1312d8 for sele.itID. */
static unsigned pi_option(UiPi *q,void *data) {
    void *src=ui_role_event_sender(data);
    if(src) {
        for(unsigned i=1;i<FM24_ROLE_OPTION_COUNT;i++) if(src==q->button[i]) return i;
        unsigned movement[3],passing[3];
        pi_directions((q->source.position_mask&0x111248)!=0,movement,passing);
        const uint32_t ids[]={TAG4("plTX"),TAG4("gfTX"),TAG4("prTX"),TAG4("huTX"),TAG4("mlTX"),TAG4("mrTX")};
        for(unsigned i=0;i<6;i++) if(si_widget_id(src)==ids[i]) return i<3?movement[i]:passing[i-3];
    }
    UiFullValue v={0};
    const UiFullValue *value=ui_value(data,PI_ITEM_INSTRUCTION);
    bool borrow=!value && src;
    if(borrow && view_prop(src,PI_ITEM_INSTRUCTION,&v)) value=&v;
    unsigned option=0;
    if(value && value->storage[0]) {
        void *str=NULL;
        FN(0x197dcf0,void *(*)(const void *,void *))(value,&str);
        const char *key=FN(0x192f750,const char *(*)(void *))(&str);
        option=business_option(key);
        FN(0x192e8a0,SiDestroy)(&str);
    }
    if(borrow) ui_role_val_dtor(&v);
    return option;
}
static bool pi_edit(UiPi *q,uint32_t e,void *data) {
    Fm24PiDraft *d=&q->draft;
    Fm24PiSelection prev=d->current;
    bool undo=e==TAG4("UNDO") || e==TAG4("undo");
    if(e==TAG4("fmMS")) {
        unsigned n=ui_number(data,TAG4("fmTc"));
        if(n) fm24_pi_choose_role(d,n-1);
    } else if(undo) {
        if(q->depth) d->current=q->history[--q->depth];
    } else if(e==TAG4("revt")) d->current=d->original;
    else if(e==TAG4("clse") || e==TAG4("clea")) {
        d->current.instructions=0; d->current.marking_target=0;
    } else if(e==TAG4("spsl") || e==TAG4("spsp")) {
        bool player=e==TAG4("spsl");
        uint32_t key=player?TAG4("TcIx"):TAG4("Ptpc");
        if(ui_value(data,key)) {
            uint32_t target=ui_number(data,key);
            fm24_pi_set_mark_target(d,player?34:35,player?target+1:target);
        }
    } else if(e==TAG4("psdC") || e==TAG4("cldC")) {
        bool press=e==TAG4("cldC");
        unsigned low=press?30:1,high=press?29:2;
        unsigned n=ui_number(data,TAG4("valu"));
        if(n>=1 && n<=3) {
            unsigned opt=n==1?low:n==3?high:0;
            uint64_t chosen=d->current.instructions&(PI_OPTION(low)|PI_OPTION(high));
            if(!opt && chosen) fm24_pi_toggle(d,(unsigned)__builtin_ctzll(chosen));
            if(opt && !(chosen&PI_OPTION(opt))) fm24_pi_toggle(d,opt);
        }
    } else if(e==PI_FOLLOW_POSITION ||
              (e==TAG4("sele") && q->button[0] && q->button[0]==ui_role_event_sender(data))) {
        if(d->current.instructions&PI_OPTION(24)) fm24_pi_toggle(d,24);
    } else if(e==TAG4("evsr") || e==TAG4("evsd") || e==TAG4("crmi") ||
              e==TAG4("SePr") || e==TAG4("LoPC") || e==TAG4("LoPr") ||
              e==TAG4("SaPA") || e==TAG4("SaPC") || e==TAG4("SaPr") ||
              e==TAG4("MaPC") || e==TAG4("MaPX") || e==TAG4("MaPr")) return true;
    else {
        unsigned option=0;
        if(e==TAG4("sele")) option=pi_option(q,data);
        else if((e>>16)==(TAG4("i000")>>16)) {
            for(unsigned i=1;i<FM24_ROLE_OPTION_COUNT;i++) if(e==tactics_pi_option_id(i)) { option=i; break; }
            if(!option) return false;
        } else return false;
        if(option && option!=34 && option!=35) fm24_pi_toggle(d,option);
    }
    if(!undo && (prev.role!=d->current.role || prev.instructions!=d->current.instructions ||
                 prev.marking_target!=d->current.marking_target)) {
        if(q->depth==32) { memmove(q->history,q->history+1,sizeof *q->history*31);q->depth--; }
        q->history[q->depth++]=prev;
    }
    pi_paint(q,true);
    return true;
}
static bool pi_save(UiPi *q) {
    int row=pi_selected(q);
    if(!pi_current(q) || row<0 || !ui_role_commit(&q->source,row,&q->draft.current)) return false;
    UiRolePanel *b=q->origin?ui_role_panel_slot(q->origin,false):NULL;
    if(b && b->card==q->source.card && b->position_mask==q->source.position_mask &&
       b->owner==q->source.owner && b->person_index==q->source.person_index &&
       ui_exact(b->panel,0x5763538)) {
        for(int i=0;i<b->menu_count;i++) if(!strcmp(b->keys[i],q->source.keys[row])) {
            b->selected_row=i; ui_role_render(b); break;
        }
    }
    return true;
}
static bool view_instructions(void *p,uint32_t e,void *data) {
    InterlockedIncrement(&g_inflight);
    Fm24Ui1Handler orig=FN(0x130640,Fm24Ui1Handler);
    UiPi *q=&pi_dialog;
    bool result=false,handled=false;
    bool end=ui_is_teardown_event(e) || e==TAG4("canc") || e==TAG4("new ");
    if(end && p==q->dialog) q->dialog=NULL;
    if(e==TAG4("canc") && pi_pending.owner==ui_link(p,0x2c0)) pi_pending=(PiOrigin){0};
    bool active=!g_stopping && g_ui_fullport_ready && !pi_busy && !end;
    if(active && q->dialog==p && (q->painted || q->menu)) {
        pi_busy=true;
        if(e==TAG4("ok  ")) {
            bool changed=fm24_pi_changed(&q->draft),ok=!changed || pi_save(q);
            ui_probe("FPORT PI confirm phase=%d changed=%d ok=%d",q->source.phase,changed,ok);
            if(ok) {
                q->dialog=NULL;
                FN(0x104f390,SiSend)(p,TAG4("canc"),0);
            } else ui_role_set_str(ui_desc(p,TAG4("rolD")),TAG4("text"),"阵容已改变，请取消后重新打开。");
            handled=true;
        } else handled=pi_edit(q,e,data);
        pi_busy=false;
    }
    if(active && !handled && e==TAG4("ok  ") &&
       ((g_ui_oop_tactic && ui_link(p,0x2c0)==g_ui_oop_tactic) ||
        (pi_pending.phase==1 && pi_pending.owner && GetTickCount64()-pi_pending.time<5000))) handled=true;
    if(handled) result=true;
    else {
        result=orig(p,e,data);
        if(active && ui_lifecycle(e) && ui_exact(p,0x55a3c88)) {
            pi_busy=true;
            bool setup=e==TAG4("init") || e==TAG4("shwn") || e==TAG4("shwp");
            if(q->dialog==p && !pi_current(q)) q->dialog=NULL;
            if(q->dialog!=p && (setup || e==TAG4("layo") || e==TAG4("etup"))) pi_bind(p,q);
            if(q->dialog==p && (!q->painted || setup ||
               (e==TAG4("layo") && ui_bool_prop(si_find(p,TAG4("fmMB")),TAG4("hidn"),false))))
                pi_paint(q,false);
            if(setup && (q->dialog!=p || !q->painted)) {
                static unsigned waiting;
                if(waiting++<10) ui_probe("FPORT PI pending owner=%x index=%u popup=%x",
                    ui_vtable_rva(ui_link(p,0x2c0)),rd_byte(AT(p,0x2d0)),ui_vtable_rva(si_find(p,TAG4("fmMR"))));
            }
            pi_busy=false;
        }
    }
    InterlockedDecrement(&g_inflight);
    return result;
}
#undef PI_OPTION
#undef PI_OPTIONS
