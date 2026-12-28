/* Mac phase_drag.set_rating_dial / tactics_right_rating. The Epic build
 * inlines NativeSuitabilityRange immediately after 26e4d10, 2819263..c9.
 * The lower bound equals the upper bound. This is not a star conversion. */
static int ui_dial_grade(float score) {
    static const float minima[]={1.f,.98f,.94f,.88f,.80f,.70f,.60f,.50f,.40f};
    for(unsigned i=0;i<sizeof minima/sizeof *minima;i++)
        if(score>=minima[i]) return 20-(int)i;
    return 11;
}
static int view_fam(const Fm24Ratings *,uint32_t);
static PePtr ep_formation(PePtr);
typedef struct {
    void *card,*owner,*dial;
    int person,slot,fam,grade;
    uint32_t mask;
    uint64_t native_role;
    bool saved;
} UiDial;
static _Thread_local UiDial ui_dials[26];
static _Thread_local bool ui_dial_busy;
static bool ui_dial_person(UiDial *out,const UiDepthRow *r) {
    void *p=ui_player(ui_person(r->person));
    if(!p) return false;
    const int8_t *pos=FN(0x2178f30,const int8_t *(*)(void *))(p);
    Fm24Ratings ratings={0};
    if(!pos || !is_readable(pos,sizeof ratings.positions)) return false;
    memcpy(ratings.positions,pos,sizeof ratings.positions);
    out->fam=view_fam(&ratings,r->mask);
    if(out->fam<0 || out->fam>20) return false;
    out->grade=out->fam;
    const Fm24TacticsRoleRecord *saved=!g_ui_preview && ep_loaded?ep_find(1,r->mask,r->uid):NULL;
    if(!saved || !r->role) return true;
    const Fm27Role *role=&fm27_roles[r->role->role_index];
    if(saved->role_id!=role->role_id || saved->role_mask!=role->role_mask) return true;
    unsigned ca=FN(0x2178430,uint16_t (*)(void *))(p);
    if(!ca || ca>200) return true;
    for(int i=0;i<15;i++) if(pos[i]<0 || pos[i]>20) return true;
    for(int i=0;i<47;i++) {
        int8_t raw=FN(0x218ed00,int8_t (*)(void *,int8_t,bool,bool))(p,(int8_t)i,false,false);
        if(raw<0 || raw>100) return true;
        ratings.attributes[i]=raw;
    }
    float score=fm24_tactics_oop_suitability(role,ratings.attributes,ratings.positions,
                                           r->mask,(unsigned)out->fam,ca);
    out->saved=true;
    out->grade=ui_dial_grade(score);
    return true;
}
static bool ui_dial_apply(const UiDial *d) {
    if(!ui_exact(d->dial,FM24_WIN_UI1_DUTY_STAR_VT_RVA) ||
       si_widget_id(d->dial)!=TAG4("prdF") || ui_link(d->dial,0x38)!=g_st.img.image+0x5691fc8)
        return false;
    /* The Epic setter receives the +38 property interface. Its record
     * reader at 4a506e extracts posn, tarf and passes PCrs to 4d7cf0. */
    UiRoleRecord rec={0};
    UiFullValue v={0};
    FN(0x1973210,SiDestroy)(&rec);
    ui_role_val_int(&v,d->grade);ui_put(&rec,TAG4("PCrs"),&v);
    ui_role_val_int(&v,d->fam);ui_put(&rec,TAG4("PCbP"),&v);
    ui_put_u32(&rec,TAG4("posn"),d->mask);
    ui_role_val_u64(&v,d->native_role);ui_put(&rec,TAG4("tarf"),&v);
    FN(0x197d920,SiMake)(&v,&rec);
    bool ok=FN(0x4a4fc0,SiPropFn)(AT(d->dial,0x38),TAG4("valu"),&v);
    ui_role_val_dtor(&v);
    FN(0x19732f0,SiDestroy)(&rec);
    if(ok) ui_hide(d->dial,false);
    return ok;
}
static void ui_dial_board(void *card,const UiDepth *board) {
    unsigned slot=rd_byte(AT(card,0x1d2));
    if(ui_dial_busy || slot>=26 || board->owner!=g_ui_oop_tactic ||
       ui_link(card,0x1b0)!=board->owner) return;
    uint32_t mask=si_widget_id(card);
    int person=ui_role_read_i32(AT(board->owner,0x1398+4*slot));
    void *dial=ui_desc(card,TAG4("prdF"));
    /* A reused dial can move to another roster row in the same frame. */
    for(unsigned i=0;i<26;i++) if(i==slot || (dial && ui_dials[i].dial==dial))
        ui_dials[i]=(UiDial){0};
    if(!ui_exact(dial,FM24_WIN_UI1_DUTY_STAR_VT_RVA)) return;
    for(unsigned i=0;i<board->count;i++) {
        const UiDepthRow *r=board->rows+i;
        if(r->mask!=mask || r->slot!=(int)slot || r->person!=person) continue;
        UiDial d={.card=card,.owner=board->owner,.dial=dial,.slot=(int)slot,.mask=mask,.person=person};
        PePtr f=ep_formation(board->owner);
        /* Card slot is a roster index. Use the 11-position formation
         * for role words, also for a substitute wearing a later shirt. */
        if(f) for(unsigned j=0;j<11;j++) if(pe_word(f,0x38+0x48*j)==mask) {
            d.native_role=pe_u64(f,0x30+0x48*j);
            break;
        }
        for(unsigned j=0;!g_ui_preview && j<11;j++) {
            const UiOopSlot *s=g_ui_oop_slots+j;
            if(s->person_index==person && s->mask==mask && s->role_word) d.native_role=s->role_word;
        }
        ui_dial_busy=true;
        bool valid=ui_dial_person(&d,r);
        bool set=valid && ui_dial_apply(&d);
        if(set) ui_dials[slot]=d;
        if(!valid) ui_hide(dial,true);
        ui_dial_busy=false;
        static unsigned samples;
        if(samples++<22 || d.saved) ui_probe("FPORT dial slot=%u mask=%x fam=%d grade=%d saved=%d set=%d",
             slot,mask,d.fam,d.grade,d.saved,set);
        return;
    }
}
/* PCpQ is for the active team tactic. Let the detached card keep its own
 * rating, but only after successfully publishing it for this exact binding. */
static bool ui_dial_property(void *sec,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    bool keep=false;
    if(!g_stopping && !ui_dial_busy && g_ui_oop_tactic && g_ui_oop_slots_ready &&
       (key==TAG4("valu") || key==TAG4("TPRD"))) {
        void *dial=AT(sec,-0x38);
        if(si_widget_id(dial)==TAG4("prdF")) {
            for(unsigned i=0;i<26;i++) {
                const UiDial *d=&ui_dials[i];
                if(d->dial!=dial || d->owner!=g_ui_oop_tactic) continue;
                void *card=dial;
                for(int j=0;j<12 && card && card!=d->card;j++) card=si_parent(card);
                keep=card==d->card && ui_exact(card,FM24_WIN_CARD_VT_RVA) &&
                    ui_link(card,0x1b0)==d->owner && si_widget_id(card)==d->mask &&
                    rd_byte(AT(card,0x1d2))==i &&
                    ui_role_read_i32(AT(d->owner,0x1398+4*i))==d->person;
                break;
            }
        }
    }
    bool ok=keep || FN(0x4a4fc0,SiPropFn)(sec,key,value);
    InterlockedDecrement(&g_inflight);
    return ok;
}
