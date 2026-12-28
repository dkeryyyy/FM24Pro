/* FM24 Epic 24.4.2+2081827. Included after the bridge Value/Table adapters.
 * All SI objects here are borrowed on the UI thread unless explicitly retained. */
#include "../win-full-port/host/fm24/fm24_team_instructions.h"
#include "../win-full-port/host/fm24/fm24_team_instructions_modal.h"
#define TAG4(s) (((uint32_t)(s)[0]<<24)|((uint32_t)(s)[1]<<16)|((uint32_t)(s)[2]<<8)|(uint32_t)(s)[3])
#define FN(rva,type) ((type)((uintptr_t)g_st.img.image + (rva)))
#define AT(p,n) ((unsigned char *)(p)+(n))
typedef void (*SiDestroy)(void *);
typedef void (*SiMake)(void *,const void *);
typedef void (*SiRecordSet)(void *,uint32_t,const void *);
typedef void *(*SiRecordGet)(void *,uint32_t);
typedef void *(*SiLookup)(int32_t);
typedef void *(*SiIndexed)(void *,size_t);
typedef uint32_t (*SiToUInt)(const void *);
typedef bool (*SiGet)(void *,uint32_t,void *);
typedef bool (*SiSend)(void *,uint32_t,uint32_t);

static bool ui_exact(const void *p,uint32_t vt) {
    return p && is_readable(p,8) && (uintptr_t)rd_ptr(p)==(uintptr_t)g_st.img.image+vt;
}
static void *ui_link(void *p,unsigned off) {
    return p && is_readable(AT(p,off),8) ? rd_ptr(AT(p,off)) : NULL;
}
static bool ui_lifecycle(uint32_t e) {
    return e==TAG4("init") || e==TAG4("layo") || e==TAG4("shwn") ||
           e==TAG4("shwp") || e==TAG4("etup") || e==TAG4("poly");
}
static void *ui_desc(void *w,uint32_t id) {
    return ui_role_find_desc(w,id,14);
}
static bool ui_bool_prop(void *,uint32_t,bool);
static void ui_hide(void *w,bool hidden) {
    if (w && ui_bool_prop(w,TAG4("hidn"),!hidden)!=hidden) ui_role_set_bool(w,TAG4("hidn"),hidden);
}
/* Compare the live SI string before writing. A widget may be rebound or
 * cleared in place without changing its address or our cached summary. */
static bool view_prop(void *,uint32_t,UiFullValue *);
static bool ui_string_equal(void *w,uint32_t key,const char *text) {
    UiFullValue v={0};
    bool same=false;
    if(view_prop(w,key,&v) && v.storage[0]) {
        void *str=NULL;
        FN(0x197dcf0,void *(*)(const void *,void *))(&v,&str);
        const char *utf8=FN(0x192f750,const char *(*)(void *))(&str);
        same=utf8 && !strcmp(utf8,text);
        FN(0x192e8a0,SiDestroy)(&str);
    }
    ui_role_val_dtor(&v);
    return same;
}
static bool ui_text_equal(void *w,const char *text) {
    return ui_string_equal(w,TAG4("text"),text);
}
static const UiFullValue *ui_value(void *rec,uint32_t key) {
    if (!rec || !is_readable(rec,24)) return NULL;
    const UiFullValue *v=FN(0x1975340,SiRecordGet)(rec,key);
    return v && (uintptr_t)v!=(uintptr_t)g_st.img.image+0x64278a0 &&
           is_readable(v,16) && v->storage[0] ? v:NULL;
}
static uint32_t ui_number(void *rec,uint32_t key) {
    const UiFullValue *v=ui_value(rec,key);
    return v ? FN(0x197dc90,SiToUInt)(v):0;
}
static void ui_put(void *r,uint32_t key,UiFullValue *v) {
    FN(0x1974e70,SiRecordSet)(r,key,v);
    ui_role_val_dtor(v);
}
static void ui_put_u32(void *r,uint32_t key,uint32_t n) {
    UiFullValue v={0};
    FN(0x197d3d0,UiRoleValBoolFn)(&v,n);
    ui_put(r,key,&v);
}
static void ui_put_string(void *r,uint32_t key,const char *text) {
    UiFullValue v;
    ui_role_val_str(&v,text);
    ui_put(r,key,&v);
}
static void ui_hint_record(void *w,const char *title,const char *text) {
    if (!w) return;
    UiRoleRecord r={0};
    UiFullValue v={0};
    FN(0x1973210,SiDestroy)(&r);
    ui_put_string(&r,TAG4("titl"),title);
    ui_put_string(&r,TAG4("text"),text);
    FN(0x197d920,SiMake)(&v,&r);
    si_setprop(w,TAG4("inhi"),&v);
    ui_role_val_dtor(&v);
    FN(0x19732f0,SiDestroy)(&r);
}
static bool ui_bool_prop(void *w,uint32_t key,bool fallback) {
    if (!si_is_widget(w)) return fallback;
    SiGet get=(SiGet)ui_link(ui_link(w,0x38),0x10);
    if (!get) return fallback;
    UiFullValue v={0};
    FN(0x197d280,SiDestroy)(&v);
    bool ok=get(AT(w,0x38),key,&v);
    bool result=ok ? (bool)(uint8_t)FN(0x197dc30,SiToUInt)(&v) : fallback;
    ui_role_val_dtor(&v);
    return result;
}
static int ui_data_rows(void *table) {
    if (!ui_exact(table,0x5818778) || !ui_link(table,0x6e8)) return 0;
    int total=FN(0x1164b60,int (*)(void *))(table);
    int headers=ui_role_read_i32(AT(table,0x38c));
    return headers>=0 && total>=headers && total-headers<=256 ? total-headers:0;
}
static void *ui_cell(void *table,int col,int row) {
    if (!ui_exact(table,0x5818778) || !ui_link(table,0x6e8)) return NULL;
    void *cell=FN(FM24_WIN_TABLE_CELLAT_RVA,UiRoleCellAtFn)(table,col,row);
    return si_is_widget(cell)?cell:NULL;
}
static void ui_select(void *table,int row) {
    FN(0x1167ff0,void (*)(void *,bool))(table,false);
    if (row<0) return;
    UiFullValue v; ui_role_val_u64(&v,(uint64_t)row);
    FN(FM24_WIN_TABLE_SELECT_RVA,UiRoleSelectFn)(table,&v,1,0,1);
    ui_role_val_dtor(&v);
}

/* 0x24d7db0 assigns both dref and dcnt. The latter is a live Value at +8.
 * Supplying just a uint32_t here corrupts the stack on non-null references. */
static uint32_t ui_person_ref(const UiFullValue *obj) {
    if (!obj || !is_readable(obj,16) || !obj->storage[0] ||
        (uintptr_t)obj==(uintptr_t)g_st.img.image+0x64278a0) return 0;
    struct { uint32_t id,pad; UiFullValue context; } ref={0};
    FN(0x197d280,SiDestroy)(&ref.context);
    FN(0x24d7db0,SiMake)(&ref,obj);
    ui_role_val_dtor(&ref.context);
    return (ref.id>>24)==1 && ui_person_idx_ok(ref.id&0x7fffff) ? ref.id:0;
}
static uint32_t ui_panel_person(void *panel) {
    if (!ui_exact(panel,FM24_WIN_UI1_POS_IND_VT_RVA) && !ui_exact(panel,0x572d608) &&
        !ui_exact(panel,0x573a8b8) && !ui_exact(panel,0x574f7a8)) return 0;
    UiFullValue *obj=FN(0x111ff80,SiIndexed)(panel,0);
    return ui_person_ref(obj);
}
static void *ui_person(int32_t index) {
    return ui_person_idx_ok(index) ? FN(FM24_WIN_FIND_PERSON_RVA,SiLookup)(index):NULL;
}
static void *ui_player(void *person) {
    /* MSVC virtual PERSON base. The combined player/staff variant has a
     * different adjustment. Only use the two verified player thunks. */
    if (!ui_exact(person,0x5a4ee78) && !ui_exact(person,0x5c7ecb8)) return NULL;
    void *p=FN(ui_exact(person,0x5a4ee78)?0x21d5200:0x499b080,void *(*)(void *))(person);
    return (ui_exact(p,0x5a4e958)||ui_exact(p,0x5c7e798)) && is_readable(p,0x250)?p:NULL;
}
/* The viewed tactic belongs to the subject of the page. Resolve the
 * user's club independently, even if an opposition board is open. */
static void *ui_controlled_team(void) {
    /* 9e1e85 obtains the UI manager. 9fc80 reads its team at +30, then
     * 28adc00 resolves that team's club. This also works before pitc exists. */
    void *controller=FN(0x86f30,void *(*)(void))();
    void *manager=controller?FN(0x88990,void *(*)(void *,bool))(controller,true):NULL;
    void *current=ui_link(manager,0x30);
    return ui_exact(current,0x5a78848)?current:NULL;
}
static void *ui_viewer_team(void *team) {
    if (ui_exact(team,0x5a78848)) return team;
    void *current=ui_controlled_team();
    if(current || g_ui_preview) return current;
    void *t=ui_pitch_tactic_raw(g_ui_left_pitch);
    if (t && ui_exact(t,FM24_WIN_TACTIC_CLIENT_VT_RVA)) {
        /* CLIENT_TACTIC::team at 220a80, also used by af31cd. */
        void *candidate=ui_link(t,0x4ab0);
        if (ui_exact(candidate,0x5a78848)) return candidate;
    }
    return ui_exact(g_ui_team,0x5a78848)?g_ui_team:NULL;
}
typedef struct {
    Fm24Ratings r;
    Fm24Assessment a;
    bool available;
} UiScores;
static UiScores ui_scores(int32_t index,void *team) {
    UiScores out={0};
    void *person=ui_person(index),*p=ui_player(person);
    if (!p) {
        static unsigned failures;
        if (person && failures++<10)
            ui_probe("FPORT bind ratings person=%d person_vt=%x",index,ui_vtable_rva(person));
        return out;
    }
    /* ACTUAL_PLAYER +0x320 returns the 15-position prefix at +0x208.
     * +0xb8 maps display indices 0..46 into that block and reads raw /100. */
    const int8_t *pos=FN(0x2178f30,const int8_t *(*)(void *))(p);
    memcpy(out.r.positions,pos,15);
    for (int i=0;i<15;i++) if (pos[i]<0 || pos[i]>20) return out;
    for (int i=0;i<47;i++) {
        int8_t n=FN(0x218ed00,int8_t (*)(void *,int8_t,bool,bool))(p,(int8_t)i,false,false);
        if (n<0 || n>100) return out;
        out.r.attributes[i]=n;
    }
    out.available=true;
    unsigned ca=FN(0x2178430,uint16_t (*)(void *))(p);
    void *club=ui_link(ui_viewer_team(team),0x30);
    if (!ca || ca>200 || !ui_exact(club,0x5a51f38) || !ui_link(club,0x100)) {
        static unsigned incomplete;
        if (incomplete++<10) ui_probe("FPORT bind ratings person=%d ca=%u club_vt=%x",index,ca,ui_vtable_rva(club));
        return out;
    }
    int bench=FN(0x221ccc0,int (*)(void *,void *,uint8_t,uint8_t))(club,p,8,0);
    if (bench>0) out.a=(Fm24Assessment){.ca=ca,.club=(unsigned)bench,
                         .person_index=(unsigned)index,.has_person_index=true};
    return out;
}
static bool ui_write_stars(void *w,Fm24RatingResult r) {
    if (!ui_exact(w,FM24_WIN_UI1_STARS_VT_RVA)) return false;
    bool ok=false;
    if (r.known && r.code_low && r.code_high<=20 &&
        (ui_link(ui_link(w,0x38),0x18)==(void *)(g_st.img.image+0x11e69b0) ||
         ui_link(ui_link(w,0x38),0x18)==(void *)&planner_set)) {
        /* paNS at 271898f serializes both bytes at opinion+14, using
         * 1033f60, paired with 1033fe0 in STARS_RANGE_STRIP::set. */
        struct { uint32_t pad[5]; uint8_t low,high; } opinion={{0},r.code_low,r.code_high};
        UiFullValue v={0};
        FN(0x197d280,SiDestroy)(&v);
        if (FN(0x27184e0,SiGet)(&opinion,TAG4("paNS"),&v))
            ok=si_setprop(w,TAG4("valu"),&v);
        ui_role_val_dtor(&v);
        if (!ok && r.code_low==r.code_high) ok=ui_role_set_int(w,TAG4("valu"),r.code_low);
    }
    return ok;
}
static bool ui_stars(void *w,Fm24RatingResult r) {
    if(!ui_exact(w,FM24_WIN_UI1_STARS_VT_RVA)) return false;
    bool ok=ui_write_stars(w,r);
    ui_hide(w,!ok);
    return ok;
}
static void ui_role_rank(UiRolePanel *b) {
    memset(b->ratings,0,sizeof b->ratings);
    b->shown_row=-1;
    UiScores s=ui_scores(b->person_index,NULL);
    if (!s.available) return;
    for (int i=0;i<b->menu_count;++i) {
        b->ratings[i]=fm24pro_fp_rate(b->keys[i],b->position_mask,&s.r,&s.a);
        for (int j=i;j && b->ratings[j].score>b->ratings[j-1].score;--j) {
#define SWAP_ROW(field) do { unsigned char tmp[sizeof b->field[0]]; \
    memcpy(tmp,&b->field[j],sizeof tmp); memcpy(&b->field[j],&b->field[j-1],sizeof tmp); \
    memcpy(&b->field[j-1],tmp,sizeof tmp); } while(0)
            SWAP_ROW(keys); SWAP_ROW(names); SWAP_ROW(descs); SWAP_ROW(traits);
            SWAP_ROW(icons); SWAP_ROW(words); SWAP_ROW(role_ids); SWAP_ROW(role_masks);
            SWAP_ROW(phases); SWAP_ROW(trait_counts); SWAP_ROW(ratings);
#undef SWAP_ROW
        }
    }
}
static bool ui_animation(void *w,const char *key) {
    if (!ui_exact(w,0x5808c98)) {
        static unsigned misses;
        if (misses++<5) ui_probe("FPORT animation missing rPAN key=%s",key);
        return false;
    }
    const char *file=fm24pro_fp_animation(key);
    FN(0x104f390,SiSend)(w,TAG4("Estp"),0);
    bool accepted=ui_role_set_str(w,TAG4("anmF"),file?file:"");
    /* Epic 1090a80 passes widget+170 to 1436240. 1090f40 queries the
     * loaded model there before starting playback. */
    bool ok=file && *file && accepted && FN(0x143a840,bool (*)(void *))(AT(w,0x170));
    ui_hide(w,!ok);
    static unsigned traced;
    if (traced++<40) ui_probe("FPORT animation key=%s vt=%x accepted=%d loaded=%d file=%s",
                              key,ui_vtable_rva(w),accepted,ok,file?file:"");
    if (ok) {
        ui_role_set_str(w,TAG4("APrm"),"repeat");
        ui_role_set_bool(w,TAG4("APly"),true);
        FN(0x104f390,SiSend)(w,TAG4("Eply"),0);
    }
    return ok;
}
static void ui_profile_highlights(void *,const Fm24Profile *,int);
#include "fm24pro_profile.inc"
#include "fm24pro_ti.inc"
#include "fm24pro_training.inc"
#include "fm24pro_drag.inc"
