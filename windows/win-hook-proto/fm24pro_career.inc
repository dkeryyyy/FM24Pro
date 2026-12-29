#include <errno.h>
/* GAME ctor 316c8d4 / dtor 316d595. The save controller passes its
 * ref-counted filename at +28 to both open and create. Copy the name
 * before the operation, commit its identity only on status zero. */
static Fm24TrainingSnapshot career_training=FM24_TRAINING_SNAPSHOT_INIT;
static Fm24ProgressionAiCache career_ai;
static Fm24ProgressionTables career_tables;
typedef struct { PePtr game,db; uint32_t id,revision; uint64_t name; uint32_t lineage; uint64_t generation; } CareerWorld;
static SRWLOCK career_lock=SRWLOCK_INIT;
static CareerWorld career_event,career_ui;
static _Atomic uint32_t career_revision,career_human;
static _Atomic bool career_loading,career_blocked;
static uint64_t career_name(PePtr controller) {
    PePtr p=ui_link(controller,0x28);
    if(!p || !is_readable(p,4)) return 0;
    uint32_t n=rd_u32(p);
    if(n<1 || n>32767 || !is_readable(p+4,n)) return 0;
    unsigned char digest[32]; Fm24Sha256 hash;
    sha256_init(&hash);
    if(n>3 && p[n+1]=='.' && (p[n+2]|32)=='f' && (p[n+3]|32)=='m') n-=3;
    if(!n) return 0;
    for(uint32_t i=0;i<n;i++) {
        unsigned char c=p[4+i];
        if(!c) return 0;
        if(c=='\\') c='/';
        if(c>='A' && c<='Z') c+=32;
        sha256_update(&hash,&c,1);
    }
    sha256_final(&hash,digest);
    uint64_t id; memcpy(&id,digest,8);return id?id:1;
}
static CareerWorld career_current(void) {
    PePtr game=ui_link(g_st.img.image,0x6434ee0);
    /* The GAME singleton is set by 316c8d4. Like native_game(), read
     * the generation from the live instance (including derived classes).
     * Zero is a field value, not an indication of a missing world. */
    if(!game || !is_readable(game,0x94)) return (CareerWorld){0};
    return (CareerWorld){game,ui_link(g_st.img.image,0x642ed68),rd_u32(game+0x90),0,0,0,0};
}
static bool career_same(CareerWorld a,CareerWorld b) {
    return a.game==b.game && a.db==b.db && a.id==b.id;
}
static bool career_path(char *out,size_t cap,CareerWorld w) {
    if((!w.id && (!w.game || !w.db)) || (!w.name && !w.generation)) return false;
    int n=w.generation ?
        snprintf(out,cap,"%s\\fmpro_%08x_%016llx.g%016llx\\data",kTestRoot,w.id,
                 (unsigned long long)w.name,(unsigned long long)w.generation) :
        snprintf(out,cap,"%s\\fmpro_%08x_%016llx",kTestRoot,w.id,(unsigned long long)w.name);
    return n>0 && (size_t)n+48<cap;
}
static bool career_suffix(const char *suffix,uint32_t career) {
    if(!strcmp(suffix,".fmpro-training") || !strcmp(suffix,".fmpro-roles")) return true;
    unsigned c,t,slot;
    if(sscanf(suffix,".fmpro-oop.%u.%u.%u",&c,&t,&slot)!=3 || c!=career || !t || slot>2) return false;
    char check[48];snprintf(check,sizeof check,".fmpro-oop.%u.%u.%u",c,t,slot);
    return !strcmp(check,suffix);
}
/* A load starts a new lineage even when FM reuses the same GAME and
 * database addresses. A save-as within one lineage keeps the live XI. */
static bool career_reset_required(CareerWorld prior,CareerWorld event) {
    return !career_same(prior,event) || prior.lineage!=event.lineage;
}
/* The .active file is the only commit point. A generation lives under
 * this exact career/name pair and cannot name an arbitrary directory.
 * Pre-generation saves have no marker and continue to use the flat path. */
static bool career_marker(CareerWorld w,char *path) {
    w.generation=0;
    if(!w.name || !career_path(path,MAX_PATH,w)) return false;
    strcat(path,".active");
    return true;
}
static bool career_resolve(CareerWorld *w) {
    char path[MAX_PATH];
    if(!career_marker(*w,path)) return false;
    w->generation=0;
    FILE *f=fm_open(path,"rb");
    if(!f) return errno==ENOENT;
    uint64_t pair[2];
    bool ok=fread(pair,sizeof pair,1,f)==1 && fgetc(f)==EOF && !ferror(f) &&
        pair[0] && pair[1]==~pair[0];
    fclose(f);
    if(!ok) return false;
    w->generation=pair[0];
    if(!career_path(path,sizeof path,*w)) return false;
    *strrchr(path,'\\')=0;
    wchar_t wide[PATH_MAX];
    if(!fm_wide(path,wide))return false;
    DWORD attr=GetFileAttributesW(wide);
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY) && !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool career_fresh(CareerWorld *w) {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t seed;
    memcpy(&seed,&ft,sizeof seed);
    char path[MAX_PATH];
    for(unsigned i=0;i<32;++i) {
        w->generation=seed+i+1;
        if(!career_path(path,sizeof path,*w)) return false;
        *strrchr(path,'\\')=0;
        wchar_t wide[PATH_MAX];
        if(!fm_wide(path,wide)) return false;
        if(CreateDirectoryW(wide,NULL)) return true;
        if(GetLastError()!=ERROR_ALREADY_EXISTS) break;
    }
    return false;
}
static bool career_publish_files(CareerWorld next,const char *base) {
    char mark[MAX_PATH],tmp[MAX_PATH];
    if(!career_marker(next,mark) || !next.generation) return false;
    snprintf(tmp,sizeof tmp,"%s.part",base);
    FILE *f=fm_open(tmp,"wb");
    if(!f) return false;
    uint64_t pair[]={next.generation,~next.generation};
    bool ok=fwrite(pair,sizeof pair,1,f)==1;
    if(fclose(f)!=0 || !ok) return false;
    wchar_t a[PATH_MAX],b[PATH_MAX];
    return fm_wide(tmp,a) && fm_wide(mark,b) && MoveFileExW(a,b,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
static bool career_copy(CareerWorld old,CareerWorld *next) {
    char src[MAX_PATH],dst[MAX_PATH],file[MAX_PATH],to[MAX_PATH];
    if(!next->name || !career_same(old,*next) || !career_path(src,sizeof src,old)) return false;
    if(old.name==next->name) {next->generation=old.generation;return true;}
    if(!career_fresh(next) || !career_path(dst,sizeof dst,*next)) return false;
    snprintf(file,sizeof file,"%s.fmpro-*",src);
    WIN32_FIND_DATAW item;
    wchar_t in[PATH_MAX],out[PATH_MAX];
    if(!fm_wide(file,in))return false;
    HANDLE scan=FindFirstFileW(in,&item);
    const char *leaf=strrchr(src,'\\')+1;
    const size_t len=strlen(leaf);
    unsigned copied=0;
    bool ok=true;
    if(scan==INVALID_HANDLE_VALUE) ok=GetLastError()==ERROR_FILE_NOT_FOUND;
    else {
        do {
            if(item.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            char name[MAX_PATH];
            if(!WideCharToMultiByte(CP_UTF8,0,item.cFileName,-1,name,sizeof name,NULL,NULL) || strncmp(name,leaf,len)) continue;
            const char *suffix=name+len;
            if(!career_suffix(suffix,next->id)) continue;
            snprintf(file,sizeof file,"%s%s",src,suffix);
            snprintf(to,sizeof to,"%s%s",dst,suffix);
            if(!fm_wide(file,in) || !fm_wide(to,out) || !CopyFileW(in,out,TRUE)) {ok=false;break;}
            ++copied;
        } while(FindNextFileW(scan,&item));
        if(ok) ok=GetLastError()==ERROR_NO_MORE_FILES;
        FindClose(scan);
    }
    ok=ok && career_publish_files(*next,dst);
    diag("CAREER save-as copied=%u failed=%u",copied,!ok);
    return ok;
}
static void career_publish_training(CareerWorld w,const char *file) {
    Fm24TrainingRoles rows={0};
    bool ok=fm24_training_read(file,&rows);
    Fm24TrainingSnapshotScope scope={w.game,w.db,w.revision};
    if(!fm24_training_snapshot_publish_scoped(&career_training,ok?&rows:NULL,scope)) {
        fm24_training_snapshot_publish_scoped(&career_training,NULL,scope);
        ok=false;
    }
    diag("CAREER snapshot revision=%u rows=%zu ok=%d",w.revision,rows.count,ok);
    free(rows.rows);
}
static void career_changed(void) {
    AcquireSRWLockExclusive(&career_lock);
    if(!atomic_load(&career_blocked) && career_ui.revision && career_ui.revision==atomic_load(&career_revision))
        career_publish_training(career_ui,train_path);
    ReleaseSRWLockExclusive(&career_lock);
}
static const char *career_override(void) {
    const char *value=getenv("FM24PRO_OOP2_PATH");
    return value && *value?value:NULL;
}
static void career_publish(CareerWorld w,bool load) {
    AcquireSRWLockExclusive(&career_lock);
    CareerWorld old=career_event;
    bool same=career_same(old,w) && old.revision;
    if(!load && same && w.name==old.name) {
        atomic_store(&career_blocked,false);
        ReleaseSRWLockExclusive(&career_lock);return;
    }
    const char *override=career_override();
    if(!override && w.game && w.db) {
        bool ok=!load && same ? career_copy(old,&w) :
                w.name ? career_resolve(&w) : career_fresh(&w);
        if(!ok) {
            /* Keep the prior generation intact. A failed save-as is retried
             * on the next successful save; never bind B to A or partial files. */
            atomic_store(&career_blocked,true);
            if(load || !same) {
                /* Keep a monotonic sequence, even after an unreadable marker. */
                career_event=(CareerWorld){.revision=old.revision};
                atomic_store(&career_revision,0);
            }
            ReleaseSRWLockExclusive(&career_lock);
            diag("CAREER files unavailable load=%d id=%u",load,w.id);
            return;
        }
    }
    w.revision=old.revision+1;
    if(!w.revision) w.revision=1;
    w.lineage=load || !career_same(old,w)?w.revision:old.lineage;
    if(load || !career_same(old,w)) {
        atomic_store(&career_human,0);
        fm24_progression_cache_reset(&career_ai,w.id);
    }
    char base[MAX_PATH],file[MAX_PATH];
    if(w.game && w.db && (override || career_path(base,sizeof base,w))) {
        snprintf(file,sizeof file,"%s.fmpro-training",override?override:base);
        career_publish_training(w,file);
    }
    career_event=w;
    atomic_store(&career_revision,w.revision);
    atomic_store(&career_blocked,false);
    ReleaseSRWLockExclusive(&career_lock);
    diag("CAREER %s id=%u path=%016llx revision=%u game=%p db=%p",load?"load":"save",w.id,(unsigned long long)w.name,w.revision,w.game,w.db);
}
static uintptr_t career_load(PePtr controller,int *status,void *arg) {
    InterlockedIncrement(&g_inflight);
    uint64_t name=career_name(controller);
    atomic_store(&career_loading,true);
    uintptr_t rc=FN(0x31e3f50,uintptr_t (*)(void *,int *,void *))(controller,status,arg);
    if(!g_stopping && status && !*status) {
        CareerWorld w=career_current();w.name=name;career_publish(w,true);
    }
    atomic_store(&career_loading,false);
    InterlockedDecrement(&g_inflight);
    return rc;
}
static uintptr_t career_save(PePtr controller,int *status) {
    InterlockedIncrement(&g_inflight);
    uint64_t name=career_name(controller);
    uintptr_t rc=FN(0x31edb10,uintptr_t (*)(void *,int *))(controller,status);
    if(!g_stopping && status && !*status && name) {
        CareerWorld w=career_current();w.name=name;career_publish(w,false);
    }
    InterlockedDecrement(&g_inflight);
    return rc;
}
static void primary_manager(PePtr team);
static void career_bind_home(void) {
    PePtr home=ui_controlled_team();
    if(!home || !is_readable(home,16)) return;
    atomic_store(&career_human,rd_u32(home+12));
    primary_manager(home);
}
/* Only the UI owns the tactical store, drafts and menu bindings. */
static bool career_sync(void) {
    if(g_stopping || atomic_load(&career_blocked) || atomic_load(&career_loading)) return false;
    CareerWorld w=career_current();
    if(!w.game || !w.db) {
        static unsigned missing;
        if(missing++<3) ui_probe("FPORT career pending game=%p db=%p",w.game,w.db);
        return false;
    }
    if(career_same(w,career_ui) && career_ui.revision==atomic_load(&career_revision)) {
        static uint64_t retry;
        if(!atomic_load(&career_human) && GetTickCount64()>=retry) {
            retry=GetTickCount64()+2000;
            career_bind_home();
        }
        return true;
    }
    AcquireSRWLockShared(&career_lock);
    CareerWorld event=career_event;
    ReleaseSRWLockShared(&career_lock);
    if(!career_same(w,event)) {
        if((!event.game || event.game==w.game) && (!event.game || !event.db || event.db==w.db)) w.name=event.name;
        career_publish(w,true);
        AcquireSRWLockShared(&career_lock);
        event=career_event;
        ReleaseSRWLockShared(&career_lock);
        if(!career_same(w,event) || atomic_load(&career_blocked)) return false;
    }
    if(!career_override() && !career_path(g_ui_oop_base,sizeof g_ui_oop_base,event)) return false;
    const char *fixed_id=getenv("FM24PRO_CAREER_ID");
    if(!fixed_id || !*fixed_id) g_ui_career_id=w.id;
    /* Preload once on the UI thread, before the first board publication.
     * Save As and autosave generations share the same bounded directory. */
    char replay[PATH_MAX];
    int len=snprintf(replay,sizeof replay,"%s\\fmpro-replay-history",kTestRoot);
    if(len>0 && (size_t)len<sizeof replay) pe_replay_load(replay);
    if(career_reset_required(career_ui,event)) {
        ui_mm_end();
        pe_publish(NULL,NULL,NULL);
        fm24_tactics_role_dispose(&ep_roles);
        ep_db=NULL; ep_context_slot=UINT32_MAX; ep_dirty=ep_loaded=false;
        g_ui_ip_slots_ready=g_ui_oop_persist_loaded=false;
        g_ui_oop_persist_dirty=false;
        if(career_ui.revision) {
            ui_board_forget();
            g_ui_real_n=0;
            memset(g_ui_oop_slots,0,sizeof g_ui_oop_slots);
            g_ui_active_oop_mask=g_ui_active_ip_mask=0;
        }
        memset(g_ui_ip_slots,0,sizeof g_ui_ip_slots);
        memset(ui_depth,0,sizeof ui_depth);
        g_ui_tactic_slot=0;
    }
    memset(training,0,sizeof training);
    snprintf(train_path,sizeof train_path,"%s.fmpro-training",g_ui_oop_base);
    career_ui=event;
    career_bind_home();
    ui_probe("FPORT career id=%u revision=%u named=%d team=%u",w.id,event.revision,!!event.name,atomic_load(&career_human));
    return true;
}
