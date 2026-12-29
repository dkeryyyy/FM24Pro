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
static PePtr test_db, test_coach;
static bool ui_exact(const void *p,uint32_t vt) {
    if(!p) return false;
    return vt==10 || (vt==0x5a78848 && p==test_db) ||
           (vt==0x5c7f458 && p==test_coach) || (vt==0x5c7ecb8 && test_coach && p==test_coach+0xf8);
}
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
    g_ui_oop_persist_dirty=g_ui_ip_slots_ready=true;
    ui_mm_prepare();
    assert(!g_ui_oop_persist_dirty && !g_ui_ip_slots_ready);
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
/* Synthetic Epic rosters, with a separate report allocation and an
 * AI manager change. Only generator/converter and OS calls are stubbed. */
typedef struct {
    _Alignas(16) unsigned char team[0x570], db[0x88], coach[0x120], manager[0x2340];
    _Alignas(16) unsigned char actor[18][PE_ACTOR_SIZE];
} TestTeam;

static TestTeam human, rival, human_before, rival_before;
static _Alignas(16) unsigned char unrelated[sizeof fixture], fixture_before[sizeof fixture];
static const uint64_t reserved = UINT64_C(15) << 50;

static void put32(PePtr p, size_t off, uint32_t value) {
    memcpy(p + off, &value, sizeof value);
}

static bool test_allowed(uint32_t k, const void *pos, uint64_t role, const void *version, uint32_t *status) {
    assert(k && pos && role && (version == fixture+0x6a0 || version == unrelated+0x6a0));
    *status = 0;
    return true;
}

static void test_generate(PePtr tactic_data) {
    assert(tactic_data == pe_tmp.manager + PE_TACTIC);
    for (int i = 0; i < PE_XI; ++i) {
        PePtr d = pe_tmp.manager + PE_D + 16*i;
        uint64_t bits = PE_BIT(50) | PE_BIT(52) | 9;
        memcpy(d, &bits, 8);
        memset(d+8, 11, 8);
    }
}

static void test_convert(PePtr p) {
    assert(p == pe_tmp.actor && pe_ptr(p, 0x1c8) == pe_tmp.match);
    assert(pe_ptr(p, 0x1e0) == pe_tmp.manager && !pe_ptr(pe_tmp.match, PE_REPORT));
    ++pe_tmp.match[0xe3c0];
    put32(p, 0x14fc, 12);
    put32(p, 0x1504, 9);
}

enum { SUB_TICK = 21778, WINNER = 23468 };
static const unsigned goals[] = {1945, 3498, 13032, 21545, WINNER};
static const uint32_t report_ip[] = {
    1,4,0x200010,0x100010,8,128,0x200400,0x100400,2048,4096,0x102000
};
static TestTeam replay_home, replay_away;
typedef struct {
    unsigned right[PE_XI];
    uint32_t oop[PE_XI], ai_manager_uid;
    PeSnapshot states[2][PE_XI];
} GoalState;
static GoalState goal_states[5][2];

static void report_teams(TestTeam *home, TestTeam *away, PePtr match, bool detached) {
    memset(match, 0, sizeof fixture);
    put32(match, 0x20, 0x5dc2d65b);
    pe_set_ptr(match, PE_BALL_TEAM, away->team);
    pe_set_ptr(match, 0xce20, away->team);
    test_db = home->db;
    test_coach = home->coach;
    for (unsigned side = 0; side < 2; ++side) {
        TestTeam *t = side ? home : away;
        memset(t, 0, sizeof *t);
        put32(t->db, 12, side ? 777 : 120);
        pe_set_ptr(t->db, 0x80, t->coach);
        if (!detached) pe_set_ptr(t->team, 0x50, t->db);
        pe_set_ptr(t->team, 0x138, t->manager);
        t->team[0x3c1] = 18;
        t->manager[PE_TACTIC+0x19] = 4;
        for (unsigned i = 0; i < 18; ++i) {
            PePtr p = t->actor[i];
            pe_set_ptr(t->team, 0x178 + i*8, p);
            pe_set_ptr(p, 0x1c8, match);
            pe_set_ptr(p, 0x1d0, t->team);
            pe_set_ptr(p, 0x1d8, side ? away->team : home->team);
            pe_set_ptr(p, 0x1e0, t->manager);
            put32(p, PE_ACTOR_UID, (side ? 77700 : 12000) + i);
            p[0xab0] = i < PE_XI;
            p[0x6bc] = i;
            p[PE_MARK_PERSON] = 0xff;
            put32(p, PE_C, i ? 0x400010 : 1);
            put32(p, PE_B, i ? 0x200400 : 1);
            put32(p, 0x17d4, 0x00280000);
            if (i >= PE_XI) continue;
            PePtr slot = t->manager + PE_SLOT + 0x48*i;
            put32(slot, 0, i ? 0x400020 : 0x200001);
            put32(slot, 8, report_ip[i]);
        }
    }
}

static void report_xi(TestTeam *away, bool late, uint32_t xi[PE_XI]) {
    static const unsigned in[] = {[9]=15, [10]=13, [8]=11, [7]=12, [4]=17};
    for (int i = 0; i < PE_XI; ++i) {
        xi[i] = 12000 + (late && in[i] ? in[i] : (unsigned)i);
        put32(away->actor[i], PE_ACTOR_UID, xi[i]);
        if (in[i]) put32(away->actor[in[i]], PE_ACTOR_UID, 12000 + (late ? (unsigned)i : in[i]));
        unsigned slot = late && (i == 1 || i == 4) ? 5-i : i;
        put32(away->manager, PE_SLOT + 0x48*i + 8, report_ip[slot]);
    }
}

static Fm24TacticsRoleRecord report_role(unsigned i, unsigned phase, uint32_t pos, uint32_t uid) {
    Fm24TacticsRoleMenu menu = fm24_tactics_role_menu(phase ? FM24_ROLE_RIGHT_PITCH :
                                                       FM24_ROLE_LEFT_PITCH, pos, 2, phase ? 2 : 1);
    unsigned choice = phase ? 0 : 1; /* inherited IP override must differ from the default */
    assert(menu.count > choice);
    const Fm27Role *r = &fm27_roles[menu.rows[choice]->role_index];
    return (Fm24TacticsRoleRecord){.career=220992, .team=120, .slot=i+1, .phase=phase,
        .position=pos, .uid=uid, .role_id=r->role_id, .role_mask=r->role_mask};
}

static void report_goal(unsigned goal, bool playback) {
    TestTeam *away = playback ? &replay_away : &human, *home = playback ? &replay_home : &rival;
    PePtr m = playback ? unrelated : fixture;
    uint32_t xi[PE_XI];
    report_xi(away, goals[goal] >= SUB_TICK, xi);
    put32(m, 0x9e8, goals[goal]);
    /* A later career coach must not rewrite the historical AI binding. */
    put32(home->coach, 0x104, playback ? 99999999 : goal < 2 ? 1120 : 884970);
    home->manager[PE_TACTIC+0x19] = goal < 3 ? 4 : 5;
    put32(home->actor[9], PE_ACTOR_UID, goal < 3 ? 77709 : 77711);
    put32(home->actor[11], PE_ACTOR_UID, goal < 3 ? 77711 : 77709);
    human_before = *away;
    rival_before = *home;
    memcpy(fixture_before, m, sizeof fixture);
    for (int k = 0; k < 2; ++k) {
        int side = playback ? 1-k : k;  /* replay may enter on the AI */
        TestTeam *t = side ? home : away;
        PeScope scope;
        assert(pe_enter_at(&scope, t->actor[2], PE_SOLVE, 0, true));
        assert(pe.bound && pe.ready && pe.right[0] == 0 && pe.oop[0] == 1);
        GoalState *expected = &goal_states[goal][side];
        if (!playback) {
            memcpy(expected->right, pe.right, sizeof pe.right);
            memcpy(expected->oop, pe.oop, sizeof pe.oop);
            expected->ai_manager_uid = pe.ai_manager_uid;
            memcpy(expected->states, pe.states, sizeof pe.states);
        }
        assert(!!pe_active->replay == playback);
        if (side) assert(pe.ai_manager_uid == (goal < 2 ? 1120u : 884970u));
        assert(!memcmp(pe.right, expected->right, sizeof pe.right));
        assert(!memcmp(pe.oop, expected->oop, sizeof pe.oop));
        assert(pe.ai_manager_uid == expected->ai_manager_uid);
        for (int i = 0; i < PE_XI; ++i) {
            assert(pe.board.uid[pe.right[i]] == pe_uid(t->actor[i]));
            assert(pe.states[0][i].source_role);
            assert((pe_u64(t->actor[i],0x17d0) & reserved) == (UINT64_C(10) << 50));
            for (int ph = 0; ph < 2; ++ph) {
                PeSnapshot *v = &pe.states[ph][i], *w = &expected->states[ph][i];
                assert(v->source_role == w->source_role && v->pi == w->pi && v->manual == w->manual);
                assert(pe_equal(&v->work, &w->work));
            }
        }
        if (!side && goal == 4) {
            assert(pe.match_board && pe.revision->from == SUB_TICK);
            Fm24TacticsRoleRecord inherited = report_role(4, 0, report_ip[1], xi[4]);
            assert(pe.states[1][4].role.key && pe.states[1][4].source_role == inherited.role_id);
        }
        if (playback) assert(!pe_frontier && !pe_latest->previous && !pe_latest->from);
        pe_leave(&scope);
        assert(!memcmp(away, &human_before, sizeof *away));
        assert(!memcmp(home, &rival_before, sizeof *home));
        assert(!memcmp(fixture_before, m, sizeof fixture));
    }
}

static void *report_reader(void *actor) {
    for (unsigned i = 0; i < 300; ++i) {
        PeScope scope;
        if (!pe_enter(&scope, actor, PE_DECIDE, 0)) continue;
        assert(pe_active->replay && pe.revision->from == SUB_TICK && !pe_frontier);
        pe_leave(&scope);
    }
    return NULL;
}

static const PeFixture report_key = {220992, 120, 0x5dc2d65b};

static void report_cold(const PeBoard *first) {
    /* Different uncached report, later tick, AI first. Neither a cold
     * seek nor the following rewind can confirm this game's pending XI. */
    PeRevision *pending = pe_latest;
    PeAiRevision *opponent = pe_live.opponent;
    uint32_t frontier = pe_frontier, from = pending->from, xi[PE_XI];
    assert(pending->wait_xi && pending->previous && opponent);
    report_teams(&replay_home, &replay_away, unrelated, false);
    pe_set_ptr(replay_away.team, 0x50, human.db);
    put32(unrelated, PE_OPENING_SEED, 991);
    report_xi(&replay_away, false, xi);
    put32(replay_home.coach, 0x104, 1120);
    for (int i = 0; i < 2; ++i) {
        put32(unrelated, 0x9e8, i ? goals[0] : WINNER);
        for (int side = 1; side >= 0; --side) {
            PeScope scope;
            TestTeam *t = side ? &replay_home : &replay_away;
            assert(pe_enter_at(&scope, t->actor[2], PE_SOLVE, 0, true));
            assert(pe.ready && pe.bound && scope.changed && pe_active->baseline && !pe_active->replay);
            if (side) assert(!pe.ai_revision && pe.ai_manager_uid == 1120);
            else assert(pe.revision == pending->previous && !memcmp(&pe.board, first, sizeof *first));
            pe_leave(&scope);
        }
        assert(pe_latest == pending && pending->wait_xi && pending->from == from);
        assert(pe_frontier == frontier && pe_live.opponent == opponent && pe_live.key.opening == report_key.opening);
    }
    report_xi(&replay_away, true, xi);
    put32(unrelated, 0x9e8, WINNER);
    PeScope scope;
    /* The bound stream can follow the substitutions but stays read-only. */
    assert(pe_enter_at(&scope, replay_away.actor[2], PE_SOLVE, 0, true));
    assert(scope.changed && pe_active->baseline && pe.revision == pending->previous);
    pe_leave(&scope);
    assert(pending->wait_xi && pending->from == from && pe_frontier == frontier);
}

static void report_files(const char *directory) {
    PeDiskEntry files[PE_HISTORY+1];
    assert(pe_file_list(files, false) == 1 && files[0].length < 8192);
    char path[PATH_MAX], conflict[PATH_MAX];
    assert(pe_path(path, files[0].name));
    unsigned char bytes[8192];
    size_t n = files[0].length;
    FILE *f = fm_open(path, "rb");
    assert(f && fread(bytes, 1, n, f) == n && !fclose(f));
    PeFileHeader header;
    memcpy(&header, bytes, sizeof header);
    assert(header.humans == 2 && header.opponents == 2 && header.opponent == 777);
    assert(pe_crc("123456789", 9) == 0xcbf43926);
    pe_dispose_histories();
    assert(!pe_latest && !pe_find_history(&report_key));
    pe_replay_load(directory);
    PeHistory *hit = pe_find_history(&report_key);
    assert(hit && hit->latest->from == SUB_TICK && hit->opponent->manager == 884970);
    assert(hit->opponent->previous && hit->opponent->previous->manager == 1120);
    pe_replay_load(directory);
    assert(pe_find_history(&report_key) == hit);
    /* A second writer cannot replace this file with a different body. */
    PePending *candidate = calloc(1, offsetof(PePending, header)+n);
    assert(candidate);
    candidate->header = header;
    pe_write_history(candidate);
    free(candidate);
    unsigned char check[8192];
    f = fm_open(path, "rb");
    assert(f && fread(check, 1, n, f) == n && !fclose(f) && !memcmp(bytes, check, n));
    PeFixture other = report_key;
    ++other.career;
    assert(!pe_find_history(&other));
    pe_dispose_histories();

    /* Reject corruption, truncation and a valid CRC with an invalid AI
     * permutation. Partial chains must be freed. */
    for (int i = 0; i < 3; ++i) {
        unsigned char bad[8192];
        memcpy(bad, bytes, n);
        if (!i) bad[n-1] ^= 1;
        if (i == 2) {
            put32(bad, n-sizeof(PeFileAi)+offsetof(PeFileAi,right), PE_XI);
            put32(bad, 0, pe_crc(bad+4, n-4));
        }
        size_t len = n - (i == 1);
        f = fm_open(path, "wb");
        assert(f && fwrite(bad, 1, len, f) == len && !fclose(f));
        pe_replay_load(directory);
        assert(!pe_find_history(&report_key));
        pe_dispose_histories();
    }
    f = fm_open(path, "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    pe_replay_load(directory);
    char leaf[PE_FILE_NAME];
    ++header.kickoff;
    pe_file_name(&header, leaf);
    assert(pe_path(conflict, leaf));
    f = fm_open(conflict, "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    pe_dispose_histories();
    pe_replay_load(directory);
    assert(!pe_find_history(&report_key) && !fm_unlink(conflict));
    pe_dispose_histories();
    pe_replay_load(directory);
    assert(pe_find_history(&report_key));
    printf("PASS Epic .fmr reload, %zu bytes, CRC, truncation, invalid AI, ambiguity, career isolation\n", n);
}

static void limits(const char *directory) {
    pe_replay_load(directory);
    PeDiskEntry files[PE_HISTORY+1];
    char path[PATH_MAX], keep[PATH_MAX];
    assert(pe_file_list(files, false) == 1 && pe_path(path, files[0].name) && !fm_unlink(path));
    assert(pe_path(keep, "unrelated.fmr"));
    FILE *f = fm_open(keep, "wb");
    assert(f && !fclose(f));
    for (int i = 0; i < 2; ++i) {
        size_t size = i ? PE_FILE_LIMIT : 128;
        size_t expected = i ? PE_DIRECTORY_LIMIT / size : PE_HISTORY;
        for (size_t k = 0; k < expected+3; ++k) {
            char name[PE_FILE_NAME];
            pe_file_name(&(PeFileHeader){.seed=(uint32_t)k}, name);
            assert(pe_path(path, name));
            f = fm_open(path, "wb");
            assert(f && !fseek(f, (long)size-1, SEEK_SET) && fputc(0, f) == 0 && !fclose(f));
        }
        assert(pe_file_list(files, true) == expected);
        assert(pe_file_list(files, false) == expected);
        for (size_t k = 0; k < expected; ++k)
            assert(pe_path(path, files[k].name) && !fm_unlink(path));
    }
    assert(!fm_unlink(keep) && !fm_rmdir(directory));
    pe_dispose_histories();
    puts("PASS Epic 32 matches / 4 MiB, unrelated file retained");
}

static PeBoard report_board(void) {
    PeBoard first = {.career=220992, .team=120, .position={
        1,4,0x200010,0x100010,8,0x200080,0x202000,0x100080,256,512,0x102000}};
    for (int i = 0; i < PE_XI; ++i) first.uid[i] = 12000+i;
    first.uid[2] = 12003;
    first.uid[3] = 12002;
    return first;
}

static void report_replay(const char *directory, bool write_only) {
    pe_replay_load(directory);
    PeBoard first = report_board();
    Fm24TacticsRoleStore roles = {0};
    uint32_t starters[PE_XI], late[PE_XI];
    pe_enabled = true;
    pe_native = (PeNative){.allowed=test_allowed, .generate=test_generate, .convert=test_convert};
    report_teams(&rival, &human, fixture, false);
    report_xi(&human, false, starters);
    for (int i = 0; i < PE_XI; ++i)
        assert(fm24_tactics_role_put(&roles, report_role(i, 1, first.position[i], 0)));
    pe_publish(human.db, &first, &roles);
    for (unsigned i = 0; i < 4; ++i) report_goal(i, false);
    report_xi(&human, true, late);
    PeBoard last = first;
    ImPairs pairs = {0};
    assert(im_lineup(starters, late, first.uid, last.uid, &pairs));
    Fm24TacticsRoleRecord row = report_role(4, 0, report_ip[1], starters[4]);
    assert(fm24_tactics_role_put(&roles, row) && im_inherit_slot(&roles, row, starters, late));
    assert(pe_publish_board(human.db, &last, &roles, true));
    fm24_tactics_role_dispose(&roles);
    PeScope scope;
    report_cold(&first);
    puts("PASS Epic cold report, nonzero projections, AI-first rewind, pending XI isolation");
    /* Even an exact XI match behind the frontier cannot confirm a draft. */
    report_teams(&replay_home, &replay_away, unrelated, false);
    pe_set_ptr(replay_away.team, 0x50, human.db);
    report_xi(&replay_away, true, late);
    put32(unrelated, 0x9e8, goals[2]);
    assert(!pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
    assert(pe_latest->wait_xi && pe_latest->from == goals[3]+1 && pe_frontier == goals[3]);
    test_db = rival.db;
    test_coach = rival.coach;
    put32(fixture, 0x9e8, SUB_TICK);
    assert(pe_enter(&scope, human.actor[1], PE_DECIDE, 0));
    pe_leave(&scope);
    report_goal(4, false);
    if (write_only) {
        pe_dispose_histories(); /* normal shutdown without final UI reset */
        return;
    }
    pe_publish(NULL, NULL, NULL);
    report_files(directory);
    /* Same opening seed but the linked opponent is a different club. */
    report_teams(&replay_home, &replay_away, unrelated, false);
    pe_publish(replay_away.db, &first, NULL);
    report_xi(&replay_away, false, starters);
    put32(replay_home.db, 12, 778);
    put32(unrelated, 0x9e8, goals[0]);
    assert(pe_enter_at(&scope, replay_away.actor[2], PE_SOLVE, 0, true));
    assert(scope.changed && pe_active->baseline && !pe_active->replay && !pe_frontier);
    pe_leave(&scope);
    /* Same report, incomplete historical XI. Retry once it settles. */
    put32(replay_home.db, 12, 777);
    put32(unrelated, 0x9e8, WINNER);
    assert(pe_enter_at(&scope, replay_away.actor[2], PE_SOLVE, 0, true));
    assert(scope.changed && pe_active->baseline && pe_active->replay && !pe_frontier);
    pe_leave(&scope);
    report_goal(4, true);
    puts("PASS Epic opponent mismatch and same-tick XI recovery");
    pe_publish(NULL, NULL, NULL);
    for (int pass = 0; pass < 2; ++pass) {
        report_teams(&replay_home, &replay_away, unrelated, pass == 1);
        pe_publish(replay_away.db, &first, NULL);
        report_goal(4, true);  /* direct, AI first */
        report_goal(2, true);
        report_goal(4, true);
        pe_publish(NULL, NULL, NULL);
        report_teams(&replay_home, &replay_away, unrelated, pass == 1);
        pe_publish(replay_away.db, &first, NULL);
        for (unsigned i = 0; i < 5; ++i) report_goal(i, true);
        pe_publish(NULL, NULL, NULL);
    }
    pe_publish(replay_away.db, &first, NULL);
    pthread_t reader;
    assert(!pthread_create(&reader, NULL, report_reader, replay_away.actor[2]));
    for (unsigned i = 0; i < 150; ++i) {
        pe_publish(NULL, NULL, NULL);
        pe_publish(replay_away.db, &first, NULL);
    }
    assert(!pthread_join(reader, NULL));
    report_goal(4, true);
    pe_publish(NULL, NULL, NULL);
    /* The same squads in a different fixture cannot borrow this timeline. */
    report_teams(&replay_home, &replay_away, unrelated, false);
    put32(unrelated, 0x20, 777);
    pe_publish(replay_away.db, &first, NULL);
    report_xi(&replay_away, true, late);
    put32(unrelated, 0x9e8, WINNER);
    assert(!pe_enter(&scope, replay_away.actor[2], PE_DECIDE, 0));
    assert(!pe_frontier && !pe_live.key.career);
    report_xi(&replay_away, false, starters);
    for (unsigned i = 0; i < PE_HISTORY; ++i) {
        put32(unrelated, 0x20, 777+i);
        assert(pe_enter(&scope, replay_home.actor[2], PE_DECIDE, 0));
        pe_leave(&scope);
        pe_publish(replay_away.db, &first, NULL);
        assert(!pe_frontier);
    }
    pthread_mutex_lock(&pe_lock);
    assert(!pe_find_history(&(PeFixture){first.career, first.team, 0x5dc2d65b}));
    pthread_mutex_unlock(&pe_lock);
    pe_dispose_histories();
    /* Cold reports above had no live UI confirmation. Only the original
     * game should have reached disk. A verified live XI also qualifies
     * without substitutions. */
    pe_replay_load(directory);
    PeDiskEntry files[PE_HISTORY+1];
    assert(pe_file_list(files, false) == 1);
    report_teams(&rival, &human, fixture, false);
    put32(fixture, PE_OPENING_SEED, 321);
    pe_publish(human.db, &first, NULL);
    report_goal(0, false);
    pe_original = 1;
    ep_db = human.db;
    g_ui_team_id = first.team;
    g_ui_career_id = first.career;
    assert(ui_mm_fielded(starters) && pe_live.registered);
    pe_original = 0;
    pe_publish(NULL, NULL, NULL);
    assert(pe_file_list(files, false) == 2);
    for (int i = 0; i < 2; ++i) {
        PeHistory h = {0};
        assert(pe_read_history(&files[i], &h));
        if (h.key.opening == 321) {
            char path[PATH_MAX];
            assert(!h.latest->previous && pe_path(path, files[i].name) && !fm_unlink(path));
        } else assert(h.key.opening == report_key.opening);
        pe_free_history(&h);
    }
    pe_dispose_histories();
    puts("PASS Epic 5 goals, 5 subs, swaps, AI-first, no DB, rewind, scoped restore");
}

static void report_read(const char *directory) {
    /* Run in a second process, with no in-memory oracle or original match. */
    pe_replay_load(directory);
    PeHistory *h = pe_find_history(&report_key);
    assert(h && h->latest && h->latest->previous && h->opponent);
    pe_enabled = true;
    pe_native = (PeNative){.allowed=test_allowed, .generate=test_generate, .convert=test_convert};
    PeBoard first = report_board();
    report_teams(&replay_home, &replay_away, unrelated, false);
    pe_publish(replay_away.db, &first, NULL);
    for (int k = 0; k < 3; ++k) {
        uint32_t xi[PE_XI];
        report_xi(&replay_away, k != 1, xi);
        put32(unrelated, 0x9e8, k == 1 ? goals[0] : WINNER);
        for (int side = 1; side >= 0; --side) {
            PeScope scope;
            TestTeam *t = side ? &replay_home : &replay_away;
            assert(pe_enter_at(&scope, t->actor[2], PE_SOLVE, 0, true));
            assert(pe_active->replay == h && !pe_active->baseline && scope.changed);
            if (side) assert(pe.ai_manager_uid == (k == 1 ? 1120u : 884970u));
            else {
                assert(pe.revision->from == (k == 1 ? 0u : SUB_TICK));
                if (k != 1) assert(pe.states[1][4].source_role == report_role(4, 0, report_ip[1], xi[4]).role_id);
            }
            pe_leave(&scope);
        }
        assert(!pe_frontier && !pe_live.key.career);
    }
    pe_dispose_histories();
    puts("PASS Epic fresh process, AI-first direct seek, rewind, inherited role");
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--write")) { report_replay(argv[2], true); return 0; }
    if (argc == 3 && !strcmp(argv[1], "--read")) { report_read(argv[2]); return 0; }
    assert(argc == 1);
    concurrent_entry();
    draft();
    rollback();
    controller();
    pi_roundtrip();
    char directory[PATH_MAX];
    assert(fm_testdir(directory));
    report_replay(directory, false);
    limits(directory);
    puts("PASS Epic entry locking, split XI, drag, red/undo, rollback, PI");
    return 0;
}
