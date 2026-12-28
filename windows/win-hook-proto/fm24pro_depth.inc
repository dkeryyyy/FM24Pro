/* Epic aab630 -> [pitch.vt+1f8] -> a9ed80 -> 1136800. Adjust pitch
 * units before projection so draw, click and drag share the same frame.
 * Gather players only at board changes, never traverse widgets per draw. */
typedef struct {
    uint32_t mask,uid;
    int slot,person;
    const Fm27PositionRole *role;
} UiDepthRow;
typedef struct {
    void *pitch,*owner;
    unsigned count;
    UiDepthRow rows[11];
} UiDepth;
static UiDepth ui_depth[2];
static _Thread_local bool depth_laying_out;
typedef void (*UiGeometry)(void *,const uint32_t *,size_t,float *,float *);

static void ui_depth_resolve(UiDepth *d,unsigned phase) {
    unsigned cb=0,dms=0;
    for(unsigned i=0;i<d->count;i++) {
        unsigned base=d->rows[i].mask&0xfffff;
        cb+=base==0x10; dms+=base==0x80;
    }
    for(unsigned i=0;i<d->count;i++) {
        UiDepthRow *r=d->rows+i;
        Fm24TacticsRoleMenu menu=fm24_tactics_role_menu(
            phase?FM24_ROLE_RIGHT_PITCH:FM24_ROLE_LEFT_PITCH,r->mask,cb,dms);
        if(g_ui_preview) {
            r->role=ui_preview_role(phase,r->mask);
            if(!r->role && menu.count) r->role=menu.rows[0];
            continue;
        }
        const Fm24TacticsRoleRecord *s=ep_menu_record(phase,r->mask,r->uid,&menu);
        r->role=s?fm24_tactics_role_find(&menu,s->role_id,s->role_mask):NULL;
        if(!r->role && menu.count) r->role=menu.rows[0];
    }
}
static void ui_role_relayout(void *pitch) {
    if(!pitch || depth_laying_out || (!ep_loaded && !g_ui_preview) || !g_ui_oop_slots_ready ||
       (pitch!=g_ui_left_pitch && pitch!=g_ui_right_pitch) ||
       !ui_exact(pitch,FM24_WIN_UI1_PITCH_VT_RVA)) return;
    unsigned phase=pitch==g_ui_right_pitch;
    void *owner=ui_pitch_tactic_raw(pitch);
    if(!owner || owner!=(phase?g_ui_oop_tactic:g_ui_oop_source)) return;
    void *cards=ui_pitch_cards(pitch);
    if(!cards) return;
    unsigned n=si_child_count(cards);
    UiDepth d={.pitch=pitch,.owner=owner};
    for(unsigned i=0;i<n && i<32 && d.count<11;i++) {
        void *c=si_child_at(cards,i);
        if(!ui_exact(c,FM24_WIN_CARD_VT_RVA) || ui_link(c,0x1b0)!=owner) continue;
        unsigned slot=rd_byte(AT(c,0x1d2));
        if(slot>=26) continue;
        int person=ui_role_read_i32(AT(owner,0x1398+slot*4));
        uint32_t mask=si_widget_id(c);
        if(!ui_person_idx_ok(person) || !fm27_role_position(phase,mask)) continue;
        bool dup=false;
        for(unsigned j=0;j<d.count;j++)
            if(d.rows[j].mask==mask || d.rows[j].person==person) dup=true;
        if(dup) continue;
        d.rows[d.count++]=(UiDepthRow){mask,ui_oop_uid_for_person_idx(person),slot,person,NULL};
    }
    if(!d.count) {
        ui_depth[phase]=(UiDepth){0};
        return;
    }
    ui_depth_resolve(&d,phase);
    ui_depth[phase]=d;
    ui_probe("FPORT depth board phase=%u count=%u",phase,d.count);
    if(ui_link(rd_ptr(pitch),0x1c0)!=g_st.img.image+0xaab630) return;
    depth_laying_out=true;
    FN(0xaab630,void (*)(void *,bool))(pitch,false);
    depth_laying_out=false;
    ui_badge_board(phase);
}
/* A skin reload can replace either pitch without changing the tactic. */
static void ui_depth_sync(bool changed) {
    if(changed || ui_depth[0].pitch!=g_ui_left_pitch || ui_depth[0].owner!=g_ui_oop_source)
        ui_role_relayout(g_ui_left_pitch);
    if(changed || ui_depth[1].pitch!=g_ui_right_pitch || ui_depth[1].owner!=g_ui_oop_tactic)
        ui_role_relayout(g_ui_right_pitch);
}
static void ui_role_geometry(void *pitch,const uint32_t *position,size_t layer,
                             float *center,float *size) {
    InterlockedIncrement(&g_inflight);
    unsigned phase=pitch==g_ui_right_pitch;
    const UiDepth *d=ui_depth+phase;
    const Fm27PositionRole *role=NULL;
    if(!g_stopping && !layer && position && center && pitch && g_ui_oop_slots_ready &&
       (phase || pitch==g_ui_left_pitch) && pitch==d->pitch &&
       d->owner==(phase?g_ui_oop_tactic:g_ui_oop_source) && d->owner &&
       rd_ptr(AT(pitch,0x610))==d->owner) {
        for(unsigned j=0;j<d->count;j++) {
            const UiDepthRow *r=&d->rows[j];
            if(r->mask==*position && (int32_t)rd_u32(AT(d->owner,0x1398+4*r->slot))==r->person) {
                role=r->role; break;
            }
        }
    }
    /* a9f8bc tests +625 before requesting tarf. Disable it only for this
     * one call, including FM27 roles with a zero depth adjustment. */
    uint8_t saved=0;
    if(role) {saved=*AT(pitch,0x625);*AT(pitch,0x625)=0;}
    FN(0xa9ed80,UiGeometry)(pitch,position,layer,center,size);
    if(role) {
        *AT(pitch,0x625)=saved;
        float length; memcpy(&length,AT(pitch,0x1b0),sizeof length);
        if(isfinite(length) && length>0 && isfinite(center[1])) {
            float before=center[1];
            if(g_ui_oop_kind==2 && phase && *position==1 && role->pitch_offset_y>0) {
                if(before<0 && before>-length*(40.f/90.f)) center[1]=-length*(40.f/90.f);
            } else fm24_tactics_pitch_offset(role,length,center);
            if(depth_laying_out && role->pitch_offset_y) {
                static unsigned samples;
                if(samples++<160) ui_probe("FPORT depth phase=%u mask=%x role=%s units=%d delta=%.3f",
                    phase,*position,fm27_roles[role->role_index].key,role->pitch_offset_y,center[1]-before);
            }
        }
    }
    InterlockedDecrement(&g_inflight);
}
