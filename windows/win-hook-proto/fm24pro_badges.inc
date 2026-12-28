/* Tactical role chips share the role chosen for the native card geometry.
 * The mini button also has a separate stock text refresh (4a4760). */
static _Thread_local bool ui_badge_busy;
static bool ui_badge_write(void *button,void *card,const UiDepth *d) {
    if(!ui_exact(button,FM24_WIN_UI1_ROLE_MINI_VT_RVA) || si_widget_id(button)!=TAG4("rodu") ||
       !ui_exact(card,FM24_WIN_CARD_VT_RVA) || !d->owner || ui_link(card,0x1b0)!=d->owner) return false;
    uint32_t mask=si_widget_id(card);
    unsigned slot=rd_byte(AT(card,0x1d2));
    if(slot>=26) return false;
    for(unsigned i=0;i<d->count;i++) {
        const UiDepthRow *r=d->rows+i;
        if(r->mask!=mask || (int)slot!=r->slot || !r->role ||
           ui_role_read_i32(AT(d->owner,0x1398+4*slot))!=r->person) continue;
        const char *name=fm27_roles[r->role->role_index].name.chinese;
        if(!name || !*name) return false;
        /* Mac tactics_role_card_label changes only text. The SI button
         * and the kit retain their native colours and state transitions. */
        return ui_text_equal(button,name) || ui_role_set_str(button,TAG4("text"),name);
    }
    return false;
}
static void ui_badge_board(unsigned phase) {
    const UiDepth *d=ui_depth+phase;
    if(ui_badge_busy || !d->pitch || d->pitch!=(phase?g_ui_right_pitch:g_ui_left_pitch) ||
       ui_pitch_tactic_raw(d->pitch)!=d->owner) return;
    ui_badge_busy=true;
    void *cards=ui_pitch_cards(d->pitch);
    unsigned n=cards?si_child_count(cards):0,done=0,lines=0;
    for(unsigned i=0;i<n && i<32;i++) {
        void *c=si_child_at(cards,i);
        if(!ui_exact(c,FM24_WIN_CARD_VT_RVA) || rd_byte(AT(c,0x1d2))>=26) continue;
        /* ad7472 resolves rldB at card+770 and uses the SI position line
         * lookup. Count actual native bindings, without recolouring rodu. */
        void *strip=ui_link(c,0x770);
        if(strip && si_is_widget(strip) && si_widget_id(strip)==TAG4("rldB")) lines++;
        if(phase) ui_dial_board(c,d);
        done+=ui_badge_write(ui_desc(c,TAG4("rodu")),c,d);
    }
    ui_probe("FPORT chips phase=%u labels=%u/%u guest=%d lines=%u",phase,done,d->count,g_ui_preview,lines);
    if(!phase && !g_ui_preview) ui_roster_sync();
    ui_badge_busy=false;
}
static void ui_mini_after(void *button) {
    if(!ui_badge_busy && !g_stopping && g_ui_oop_slots_ready && si_widget_id(button)==TAG4("rodu")) {
        ui_badge_busy=true;
        void *card=NULL,*w=button;
        for(int i=0;i<18 && (w=si_parent(w));i++) {
            if(ui_exact(w,FM24_WIN_CARD_VT_RVA)) card=w;
            if(w==g_ui_left_pitch || w==g_ui_right_pitch) {
                const UiDepth *d=&ui_depth[w==g_ui_right_pitch];
                if(card && d->pitch==w && d->owner==ui_link(w,0x610)) ui_badge_write(button,card,d);
                break;
            }
        }
        ui_badge_busy=false;
    }
}
static void ui_mini_refresh(void *button) {
    InterlockedIncrement(&g_inflight);
    FN(0x4a4760,SiDestroy)(button);
    ui_mini_after(button);
    InterlockedDecrement(&g_inflight);
}
/* 4a473b invokes the original refresh directly on posT. The vtable
 * refresh alone cannot retain the FM27 name during a position change. */
static bool ui_mini_property(void *sec,uint32_t key,const void *value) {
    InterlockedIncrement(&g_inflight);
    bool result=FN(0x4a46e0,SiPropFn)(sec,key,value);
    if(key==TAG4("posT") || key==TAG4("objt") || key==TAG4("valu"))
        ui_mini_after(AT(sec,-0x38));
    InterlockedDecrement(&g_inflight);
    return result;
}

/* Mirror the native Epic selector at abb05e. The roster row belongs to
 * the card's tactic (including the detached OOP copy), not to the XI index. */
static void ui_role_familiarity(UiRolePanel *b) {
    void *label=ui_desc(b->panel,TAG4("pnFN")),*icon=ui_desc(b->panel,TAG4("pnIC"));
    const Fm27RolePosition *pos=fm27_role_position(b->phase,b->position_mask);
    int k=b->card_slot;
    bool visible=pos && pos->base_index<FM27_BASE_POSITION_COUNT && k>=0 && k<26 &&
        b->owner && ui_person_idx_ok(b->person_index) && ui_exact(b->card,FM24_WIN_CARD_VT_RVA) &&
        ui_link(b->card,0x1b0)==b->owner && is_readable(b->owner,0x1398+26*4) &&
        ui_role_read_i32(AT(b->owner,0x1398+4*k))==b->person_index;
    ui_hide(label,!visible);
    ui_hide(icon,!visible);
    if(!visible) return;
    char s[64];
    snprintf(s,sizeof s,"%s熟悉度",fm24pro_fp_position_label(pos->base_index));
    if(label) ui_role_set_str(label,TAG4("text"),s);
    if(!icon) return;
    UiFullValue v={0};
    uint8_t alpha=0;
    FN(0x197d5d0,SiMake)(&v,g_st.img.image+0x6382de8);
    int rating=FN(0x279640,int (*)(void *,int,uint32_t))(AT(b->owner,0x1398),k,b->position_mask);
    FN(0x37d580,void (*)(int,void *,uint8_t *,bool))(rating,&v,&alpha,false);
    bool ok=si_setprop(icon,TAG4("Icol"),&v);
    ui_role_val_dtor(&v);
    ui_probe("FPORT familiarity phase=%d mask=%x row=%d rating=%d icon=%d",b->phase,b->position_mask,k,rating,ok);
}
