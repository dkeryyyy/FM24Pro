#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "fm24_training.h"
/* The audited header defines unused static helpers in some units. */
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "../host/fm24/fm24_training_roles.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
static Fm24TrainingPlayer key(Fm24Trainee t){
    return (Fm24TrainingPlayer){t.career,t.team,t.uid};
}
static Fm24TrainingValue value(const Fm24TrainingRole *r){
    if(!r)return (Fm24TrainingValue){0};
    return (Fm24TrainingValue){r->position,r->training_index,r->role_id,r->role_mask};
}
static bool equal(Fm24TrainingValue a,Fm24TrainingValue b){
    return a.position==b.position&&a.training_index==b.training_index&&
        a.role_id==b.role_id&&a.role_mask==b.role_mask;
}
bool fm24_train_load(const char *path,Fm24Trainee player,Fm24TrainingPair *out){
    return fm24_train_load_with_focus(path,player,out,NULL);
}
bool fm24_train_load_with_focus(const char *path,Fm24Trainee player,Fm24TrainingPair *out,int *focus){
    if(!path||!*path||!player.uid||!out)return false;
    Fm24TrainingRoles data={0};
    if(!fm24_training_read(path,&data))return false;
    Fm24TrainingPair copy={.owner=player};
    for(unsigned ph=0;ph<2;ph++)
        copy.phase[ph]=value(fm24_training_lookup(&data,key(player),(Fm27RolePhase)ph));
    if(focus && !fm24_training_focus(&data,key(player),focus)) *focus=-2;
    free(data.rows);*out=copy;
    return true;
}
#ifdef FM24_TEST_FAULTS
void fm24_train_test_fault(bool enabled){fm_fail_before_move=enabled;}
#endif
bool fm24_train_store_apply(void *user,const Fm24TrainingEdit *e,
                            bool (*apply)(void *),void *context){
    Fm24TrainingFile *f=user;
    if(!f||!f->path||!*f->path||!e||e->phase>1||!e->owner.uid)return false;
    Fm24TrainingPlayer player=key(e->owner);
    Fm24TrainingRole row={player,e->phase,e->next.position,e->next.training_index,
                          e->next.role_id,e->next.role_mask};
    bool clear=equal(e->next,(Fm24TrainingValue){0});
    if(!clear&&!fm24_training_valid(&row))return false;
    int lock=fm24_training_lock(f->path);
    if(lock<0)return false;
    Fm24TrainingRoles data={0};
    bool ok=fm24_training_read(f->path,&data);
    if(ok){
        Fm24TrainingValue actual=value(fm24_training_lookup(&data,player,(Fm27RolePhase)e->phase));
        ok=equal(actual,e->prior);
        if(ok && (!clear||actual.position)){
            if(clear)fm24_training_clear(&data,player,e->phase);
            else ok=fm24_training_put(&data,row);
            if(ok)ok=fm24_training_write(f->path,&data,apply,context);
        }
    }
    free(data.rows);
    fm24_training_unlock(lock);
    return ok;
}
bool fm24_train_store(void *user,const Fm24TrainingEdit *e){
    return fm24_train_store_apply(user,e,NULL,NULL);
}
