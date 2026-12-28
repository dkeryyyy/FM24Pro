/* Host-only Epic regression fixture. No game, widgets or client files.
 * clang -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -pthread
 *   -fsanitize=address,undefined test_phase_sync.c -o test_phase_sync
 * Repeat with -fsanitize=thread to exercise the concurrent entry checks. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#define FM24_OFFLINE_REPLAY 1
#define FM24_EPIC_ENGINE 1
#include <assert.h>
#include "../src/host/fm24/fm24_phase_engine.h"
#include "../src/host/fm24/fm24_phase_inmatch.h"
#include "../win-hook-proto/fm24pro_match_draft.h"
#include "../win-hook-proto/fm24pro_match_rows.h"
#include "../win-hook-proto/fm24pro_pi_memory.h"

/* Stub only the OS and SI edges of the real Epic lock adapter. */
#define FN(address,type) ((type)0)
#define FM24_WIN_SITE_PRIMARY_RVA 0
#ifndef _WIN32
typedef long LONG;
static long InterlockedIncrement(volatile long *v) { return ++*v; }
#endif
static volatile LONG g_inflight;
static void diag(const char *fmt,...) { (void)fmt; }
static bool is_readable(const void *p,size_t n) { return p && n; }
static bool ui_exact(const void *p,uint32_t vt) { return vt==10 && p; }
static bool ui_full_rva_prologue_ok(uint32_t a,const void *p,size_t n) {
    (void)a; (void)p; (void)n; return false;
}
static uint32_t rd_u32(PePtr p) { return pe_word(p,0); }
static uint8_t rd_byte(PePtr p) { return *p; }
static void *ui_link(PePtr p,size_t off) { return pe_ptr(p,off); }
static uint32_t read_player_uid(PePtr p) { return pe_uid(p); }
static struct { bool (*native)(PePtr,PePtr,uint32_t,uint32_t); } g_st;
#include "../win-hook-proto/fm24pro_match.inc"

static _Alignas(8) unsigned char db[64],actors[2][PE_ACTOR_SIZE],teams[2][0x570],fixture[0x10000];
static void *swap_words(void *unused) {
    (void)unused;
    for(unsigned i=0;i<5000;i++) {
        pthread_mutex_lock(&pe_lock);
        for(unsigned j=0;j<2;j++) {
            uint32_t value=(i&1)?1:4;
            memcpy(actors[j]+PE_C,&value,4);
            memcpy(actors[j]+PE_B,&value,4);
        }
        pthread_mutex_unlock(&pe_lock);
    }
    return NULL;
}
static void concurrent_entry(void) {
    PePtr t=teams[0],o=teams[1],match=fixture,human=db;
    memcpy(t+0x50,&human,sizeof human);
    for(unsigned i=0;i<2;i++) {
        memcpy(actors[i]+0x1c8,&match,sizeof match);
        memcpy(actors[i]+0x1d0,&t,sizeof t);
        memcpy(actors[i]+0x1d8,&o,sizeof o);
        actors[i][0x6bc]=i;
    }
    pe_db_team=db;
    pthread_t writer;
    assert(!pthread_create(&writer,NULL,swap_words,NULL));
    for(unsigned n=0;n<5000;n++) {
        PeScope ctx={0};
        /* No publication. Both callers must release the lock on refusal. */
        assert(!pe_enter_at(&ctx,actors[1],PE_SOLVE,1,false));
        assert(!ep_keeper(&ctx,actors[0]));
    }
    assert(!pthread_join(writer,NULL) && !pthread_mutex_trylock(&pe_lock));
    pe_scope=&(PeScope){0};
    assert(!pe_publish_board(db,NULL,NULL,false));
    pe_scope=NULL;
    pthread_mutex_unlock(&pe_lock);
    pe_db_team=NULL;
}

static void draft(void) {
    PeBoard board={.career=17,.team=24,.position={1,4,8,16,32,64,128,256,512,1024,2048}};
    uint32_t left[11],before[11];
    for(int i=0;i<11;i++) board.uid[i?11-i:0]=before[i]=left[i]=100+i;
    EpDraft m={0};
    assert(md_begin(&m,&board,left,0,&(Fm24TacticsRoleStore){0}));
    assert(md_lineup(&m,left,board.position)==MD_UNCHANGED);
    left[5]=left[10]=0;
    assert(md_lineup(&m,left,board.position)==MD_CHANGED);
    uint32_t accept[11],hidden[11]={0};
    assert(!md_dismissals(&m,hidden,accept));
    left[5]=205;
    assert(md_lineup(&m,left,board.position)==MD_CHANGED && m.live.uid[6]==205 && !m.live.uid[1]);
    left[10]=210;
    assert(md_lineup(&m,left,board.position)==MD_CHANGED && m.live.uid[1]==210);
    assert(md_restore(&m,true) && !memcmp(m.live.uid,board.uid,sizeof board.uid));
    PeBoard swap=board;
    swap.uid[1]=105; swap.uid[6]=110;
    assert(md_reorder(&m,&swap));
    memcpy(left,before,sizeof left);
    left[5]=205;
    assert(md_lineup(&m,left,board.position)==MD_CHANGED && m.live.uid[1]==205 && m.live.uid[6]==110);
    left[10]=0; hidden[10]=110;
    assert(md_lineup(&m,left,board.position)==MD_CHANGED && !m.live.uid[6]);
    assert(md_dismissals(&m,hidden,accept) && accept[5]==105 && !accept[10]);
    assert(md_rebase(&m,db,board.position,accept));
    assert(m.draft.dirty && !m.draft.committed.uid[1] && m.draft.committed.uid[6]==105);
    assert(!pe_latest->board.uid[1] && pe_latest->board.uid[6]==105);
    im_cancel(&m.draft);
    assert(md_restore(&m,false) && m.live.uid[6]==105 && !m.live.uid[1]);
    left[5]=105; left[0]=101; left[1]=100;
    assert(md_lineup(&m,left,board.position)==MD_FAILED && m.live.uid[0]==100);
    left[0]=100; left[1]=101; left[5]=305;
    EpDraft stage={0};
    assert(md_copy(&stage,&m) && md_lineup(&stage,left,board.position)==MD_CHANGED);
    assert(stage.live.uid[6]==305 && !stage.live.uid[1] && m.live.uid[6]==105);
    md_accept(&m,&stage);
    assert(m.live.uid[6]==305 && !stage.valid);
    md_dispose(&m);
    pe_publish(NULL,NULL,NULL);
}

static int32_t people[26];
static int reject;
static bool place(int32_t index,int32_t person) {
    if(reject && !--reject) return false;
    people[index]=person;
    return true;
}
static void rollback(void) {
    uint32_t masks[11],original[11];
    MdRows rows={0};
    for(int i=0;i<11;i++) {
        unsigned j=25-i;
        rows.row[i]=j;
        rows.person[i]=(PePtr)&people[j]; rows.mask[i]=(PePtr)&masks[i];
        people[j]=rows.old[i]=rows.wanted[i]=100+i;
        original[i]=masks[i]=rows.prior[i]=rows.position[i]=1u<<i;
    }
    assert(md_apply_rows(&rows,place)==MD_UNCHANGED);
    rows.wanted[1]=301; rows.wanted[6]=306;
    rows.position[1]=0x200010; rows.position[6]=0x100010;
    reject=2;
    assert(md_apply_rows(&rows,place)==MD_FAILED && !rows.applied);
    assert(!memcmp(masks,original,sizeof masks) && people[24]==101 && people[19]==106);
    assert(md_apply_rows(&rows,place)==MD_CHANGED && people[24]==301 && people[19]==306);
    md_revert_rows(&rows);
    rows.row[6]=24;
    assert(md_apply_rows(&rows,place)==MD_FAILED && people[24]==101 && people[19]==106);
}


/* Simulate the SI boundary. The stock lineup can change one row at a time,
 * and the detached model's row writer can fail after a successful write. */
static _Alignas(8) unsigned char stock[0x4b00],copy[0x4b00];
static PePtr g_ui_oop_tactic=copy,g_ui_oop_source=stock,ep_db=db;
static uint32_t g_ui_career_id=17,g_ui_team_id=24,g_ui_tactic_slot;
static int32_t g_ui_oop_starters[26],g_ui_oop_prev_left[26];
static bool g_ui_preview,g_ui_oop_ref_held=true,g_ui_oop_prev_valid,g_ui_oop_persist_loaded;
static bool g_ui_oop_persist_dirty,g_ui_ip_slots_ready,g_stopping;
static struct { uint32_t mask; } g_ui_oop_slots[11],g_ui_ip_slots[11];
static int g_ui_oop_kind=2,refreshes;
static EpDraft ui_match;
static Fm24TacticsRoleStore ep_roles;
typedef struct { char magic[8]; unsigned version,count; } UiFullOopPayload;
typedef bool (*Fm24Ui1Handler)(void *,uint32_t,void *);
#define g_ui_left_pitch stock
#define g_ui_right_pitch copy
#define UI_OOP_ENTRIES 26
#define FM24_WIN_TACTIC_MATCH_VT_RVA 10
#define FM24_WIN_CARD_VT_RVA 20
#define AT(t,n) ((PePtr)(t)+(n))
#define TAG4(x) pe_word(x,0)
#define ui_probe diag
#define ui_pitch_tactic_raw(p) (p)
#define ui_controlled_team() ep_db
#define ep_attach() true
#define ep_formation(t) AT(t,0x400)
#define fm24pro_fp_oop2_load(...) false
#define ep_normalize_board(b) pe_valid_board(b)
#define ui_person_idx_ok(x) ((unsigned)(x)<1000)
#define ui_oop_uid_for_person_idx(x) ((uint32_t)(x))
#define si_is_widget(p) false
#define si_parent(p) NULL
#define ui_desc(p,k) ((void)(k),NULL)
#define ui_bool_prop(w,k,d) (d)
#define ui_role_set_bool(w,k,v) ((void)0)
#define ui_pitch_cards(p) NULL
#define si_child_count(p) 0
#define si_child_at(p,n) NULL
#define ui_depth_sync(b) ((void)(b))
#define ep_hydrate(s,p) ((void)0)
#define ui_oop_sync_table_from_cards() ((void)0)
#define ui_oop_refresh_right_cards() (++refreshes)
#ifndef _WIN32
#define GetTickCount64() 2000
#define InterlockedDecrement(x) ((void)0)
#endif
static uint8_t fixture_row(PePtr p,uint8_t i) { (void)p; return i; }
static bool fixture_equal(void *a,void *b) { (void)a; (void)b; return false; }
static uintptr_t fixture_fn(uint32_t address) {
    if(address==0x1c1f440) return (uintptr_t)fixture_row;
    if(address==0x1c1cd30) return (uintptr_t)fixture_equal;
    abort();
}
#undef FN
#define FN(address,type) ((type)fixture_fn(address))
static bool ui_read_formation_entries(PePtr t,int32_t *a) {
    memcpy(a,t+0x1398,26*4); return true;
}
static bool ui_oop_write_formation_entry(int32_t k,int32_t person) {
    if(reject && !--reject) return false;
    memcpy(copy+0x1398+4*k,&person,4);
    return true;
}
#include "../win-hook-proto/fm24pro_inmatch.inc"

static void controller(void) {
    int32_t *left=(void *)(stock+0x1398),*right=(void *)(copy+0x1398);
    uint32_t masks[]={1,4,8,16,32,64,128,256,512,1024,2048};
    memcpy(stock+0x4ab0,&ep_db,sizeof ep_db);
    for(int i=0;i<11;i++) {
        left[i]=right[i?11-i:0]=100+i;
        memcpy(ep_formation(stock)+0x38+0x48*i,masks+i,4);
        memcpy(ep_formation(copy)+0x38+0x48*i,masks+i,4);
    }
    ui_mm_prepare();
    assert(ui_mm_ready() && g_ui_oop_persist_loaded && pe_latest && !mm.retry);
    left[5]=left[10]=-1;
    reject=2;
    int calls=refreshes;
    ui_mm_sync(true);
    assert(mm.retry && right[6]==105 && right[1]==110 && refreshes==calls);
    assert(ui_match.live.uid[6]==105 && !ui_mm_commit("refused"));
    ui_mm_sync(false);
    assert(!mm.retry && right[6]==-1 && right[1]==-1 && pe_latest->board.uid[6]==105);
    left[5]=205;
    ui_mm_sync(true);
    assert(right[6]==205 && right[1]==-1);
    left[10]=210;
    ui_mm_sync(true);
    assert(right[6]==205 && right[1]==210);
    left[5]=105; left[10]=110;
    reject=2;
    ui_mm_restore(true);
    assert(mm.retry && mm.restore_pending && right[6]==205 && right[1]==210);
    ui_mm_sync(false);
    assert(!mm.retry && !mm.restore_pending && right[6]==105 && right[1]==110);
    right[1]=105; right[6]=110;
    left[5]=305;
    ui_mm_sync(true);
    assert(ui_match.draft.dirty && right[1]==305 && right[6]==110);
    mm.hidden[10]=110;
    ui_mm_sync(true);
    assert(right[1]==305 && right[6]==-1 && pe_latest->board.uid[6]==105 && !pe_latest->board.uid[1]);
    left[5]=105;
    im_cancel(&ui_match.draft);
    ui_mm_restore(false);
    assert(right[6]==105 && right[1]==-1 && !mm.retry && !ui_match.draft.dirty);
    /* A second dismissal removes the card entirely. A stale, unpublished
     * stream cannot authorize it. The fielded XI excludes the queued sub. */
    left[10]=-1; left[5]=405; left[3]=-1;
    pe_original=1;
    PeStream *stream=&pe_streams[1];
    PeState *side=&stream->sides[PE_HUMAN];
    side->board=pe_latest->board; side->match=fixture; side->bound=side->ready=true;
    for(int i=0;i<11;i++) {
        side->slots[i].uid=i==3 || i==10?0:100+i;
        side->slots[i].player=side->slots[i].uid?actors[0]:NULL;
    }
    ui_mm_sync(true);
    assert(pe_latest->board.uid[8]==103 && pe_latest->board.uid[6]==105);
    stream->published=fixture;
    ui_mm_sync(true);
    assert(!pe_latest->board.uid[8] && pe_latest->board.uid[6]==105 && right[6]==405);
    pe_original=0;
    ui_mm_end();
    pe_publish(NULL,NULL,NULL);
}

static void pi_roundtrip(void) {
    for(int i=0;i<3;i++) {
        uint32_t pos=i==0?0x2000:i==1?8:0x800;
        Fm24TacticsRoleMenu menu=fm24_tactics_role_menu(i==2?FM24_ROLE_RIGHT_PITCH:FM24_ROLE_LEFT_PITCH,pos,2,1);
        const Fm27PositionRole *a=menu.rows[0],*b=menu.rows[1];
        if(!i) for(size_t j=0;j<menu.count;j++)
            if(!strcmp(fm27_roles[menu.rows[j]->role_index].key,"SecondStriker")) a=menu.rows[j];
        assert(a && b && a!=b);
        Fm24TacticsRoleRecord key={.team=24,.career=17,.phase=i==2,.slot=4,.uid=i==1?0:123,.position=pos};
        Fm24TacticsRoleStore store={0};
        Fm24TacticsRoleRecord row=key;
        row.role_id=fm27_roles[a->role_index].role_id;
        row.role_mask=fm27_roles[a->role_index].role_mask;
        row.instructions=i==0?10:i==1?0:UINT64_C(1)<<34;
        row.marking_target=i==2?7:0;
        assert(ep_pi_update(&store,row,&menu));
        size_t count=store.count;
        Fm24TacticsRoleRecord other=key;
        other.role_id=fm27_roles[b->role_index].role_id;
        other.role_mask=fm27_roles[b->role_index].role_mask;
        other.instructions=UINT64_C(1)<<(i==2?30:2);
        assert(!ep_pi_recall(&store,key,&menu,b).instructions && ep_pi_update(&store,other,&menu));
        key.slot=7; /* Epic sorted the card rows. */
        Fm24PiSelection choice=ep_pi_recall(&store,key,&menu,a);
        assert(choice.instructions==row.instructions && choice.marking_target==row.marking_target);
        Fm24TacticsRoleRecord unrelated=key; unrelated.uid=777;
        assert(!ep_pi_recall(&store,unrelated,&menu,a).instructions);
        assert(ep_pi_update(&store,row,&menu) && store.count==count);
        if(count) assert(!memcmp(store.rows,&row,sizeof row));
        assert(ep_pi_recall(&store,key,&menu,b).instructions==other.instructions);
        Fm24TacticsRoleStore copy={0};
        assert(fm24_tactics_role_copy(&copy,&store));
        fm24_tactics_role_dispose(&store);
        assert(ep_pi_recall(&copy,key,&menu,b).instructions==other.instructions);
        fm24_tactics_role_dispose(&copy);
    }
}
int main(void) {
    concurrent_entry();
    draft();
    rollback();
    controller();
    pi_roundtrip();
    puts("PASS Epic entry locking, split XI, drag, red/undo, rollback, PI");
    return 0;
}
