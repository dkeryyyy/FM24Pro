#include "fm24_training.h"
#include "../ui3/rates_private.h"
#include "../host/fm24/fm27_training_catalog_data.h"
#include "rules.inc"
#include "labels.inc"
_Static_assert(sizeof fm27_roles/sizeof *fm27_roles==79,"review capacity on catalog change");
static bool same(Fm24Trainee a,Fm24Trainee b){
    return a.uid==b.uid&&a.career==b.career&&a.team==b.team;
}
static const Fm27Role *resolve(Fm24TrainingValue value,unsigned ph){
    Fm24TrainingRole row={.phase=ph,.position=value.position,.training_index=value.training_index,
        .role_id=value.role_id,.role_mask=value.role_mask};
    return fm24_training_role(&row);
}
static void paint(Fm24TrainingView *v,unsigned ph){
    Fm24Dropdown *d=&v->menu[ph];
    Fm24TrainingValue s=v->current.phase[ph];
    const Fm27Role *role=resolve(s,ph);
    const Fm27RolePosition *at=fm27_role_position((Fm27RolePhase)ph,s.position);
    uint32_t base=at?fm24_overview_role_position((Fm27RolePhase)ph,s.position)->position_mask:0;
    bool inherited=!ph && !role && v->ip_inherited;
    d->caption=role?role->name.chinese:(inherited?NULL:"无");
    d->items[0].checked=!role&&!inherited;
    for(size_t j=0;j<d->groups;j++)d->group[j].checked=d->group[j].base==base;
    for(size_t j=1;j<d->count;j++){
        Fm24TrainingItem *item=&d->items[j];
        item->checked=role && item->base==base && item->value.role_id==role->role_id;
    }
}
static const char *label(uint32_t mask){
    if(mask==1)return "门将";
    for(size_t i=0;i<13;i++)if(mask==(4u<<i))return training_position_fallback[i];
    return NULL;
}
static bool group(Fm24Dropdown *d,uint32_t mask,const Rates *rates){
    unsigned ph=d->phase;
    const Fm27RolePosition *slot;
    const Fm27RoleMenu *menu=fm24_training_menu((Fm27RolePhase)ph,mask,&slot);
    if(!menu||!label(mask)||d->groups>=FM24_TRAIN_GROUPS)return false;
    for(size_t i=0;i<d->groups;i++)if(d->group[i].base==mask)return false;
    Fm24TrainingMenuRole rows[79]={0};
    Fm24RatingResult scores[79]={0};
    size_t n;
    if(ph && mask!=1)n=fm24_training_oop_menu_roles(slot->base_index,rows);
    else{
        n=ph?slot->candidate_count:menu->count;
        for(size_t i=0;i<n;i++){
            size_t j=ph?i:menu->rows[i];
            rows[i]=(Fm24TrainingMenuRole){.role=&fm27_roles[slot->candidates[j].role_index],.position=mask};
        }
    }
    if(!n||n>FM24_TRAIN_ITEMS-d->count)return false;
    for(size_t i=0;i<n;i++){
        Fm24TrainingMenuRole *r=rows+i;
        size_t id=(size_t)(r->role-fm27_roles);
        scores[id]=rates_menu(rates,r->role,r->position);
        r->score=scores[id].score;
    }
    fm24_training_sort_menu_roles(rows,n);
    d->group[d->groups++]=(Fm24TrainingGroup){mask,label(mask),d->count,n,false};
    for(size_t i=0;i<n;i++){
        const Fm27Role *r=rows[i].role;
        Fm24TrainingHighlights h=fm24_training_highlights(ph?NULL:r,ph?r:NULL,0);
        Fm24TrainingItem *x=&d->items[d->count++];
        *x=(Fm24TrainingItem){.value={rows[i].position,r->training_role_index,r->role_id,r->role_mask},
            .base=mask,.key=r->key,.name_zh=r->name.chinese,.hint_zh=r->overview_hint_chinese,
            .rating=scores[r-fm27_roles],.key_targets=h.key,.preferred_targets=h.preferable};
        if(resolve(x->value,ph)!=r)return false;
    }
    return true;
}
void fm24_train_close(Fm24TrainingView *v){
    if(v)*v=(Fm24TrainingView){.serial=v->serial};
}
Fm24TrainStatus fm24_train_open(Fm24TrainingView *v,const Fm24TrainingInput *in,const Fm24TrainingPair *pair){
    if(!v)return FM24_TRAIN_INVALID;
    Fm24TrainingPair data=pair?*pair:(Fm24TrainingPair){0};
    fm24_train_close(v);
    if(!in||!in->view_id||!in->owner.uid||!in->revision||v->serial==UINT64_MAX||in->positions>13||
       (pair&&!same(data.owner,in->owner))||
       (in->goalkeeper&&in->positions&&(in->positions!=1||in->order[0]!=1)))return FM24_TRAIN_INVALID;
    v->serial++;v->view_id=in->view_id;v->revision=in->revision;data.owner=in->owner;v->current=data;
    v->editable=in->editable;v->ip_inherited=in->ip_inherited;
    for(unsigned ph=0;ph<2;ph++){
        Fm24TrainingValue saved=data.phase[ph];
        if((saved.position||saved.role_id||saved.role_mask||saved.training_index)&&
           (!resolve(saved,ph)||((saved.position==1)!=in->goalkeeper)))goto invalid;
        Rates rates;
        if(!rates_prepare(&rates,ph,in->ratings,in->assessment))goto invalid;
        Fm24Dropdown *d=&v->menu[ph];
        d->phase=ph;d->count=1;
        d->items[0]=(Fm24TrainingItem){.clear=true,.name_zh=ph?"无（不安排无球角色）":"无"};
        if(in->goalkeeper){
            if(!group(d,1,&rates))goto invalid;
        }else{
            d->fallback_order=!in->positions||(ph&&in->positions!=13);
            size_t n=d->fallback_order?13:in->positions;
            for(size_t i=0;i<n;i++){
                uint32_t m=d->fallback_order?(4u<<i):in->order[i];
                if(m==1||!group(d,m,&rates))goto invalid;
            }
        }
        paint(v,ph);
    }
    v->open=true;
    return FM24_TRAIN_OK;
invalid:
    fm24_train_close(v);
    return FM24_TRAIN_INVALID;
}
Fm24TrainingEvent fm24_train_event(const Fm24TrainingView *v,unsigned ph,size_t i){
    if(!v||!v->open||ph>1||i>=v->menu[ph].count)return (Fm24TrainingEvent){0};
    return (Fm24TrainingEvent){v->serial,v->revision,v->view_id,v->current.owner,ph,i,ph*FM24_TRAIN_ITEMS+i+1};
}
Fm24TrainStatus fm24_train_choose(Fm24TrainingView *v,Fm24TrainingEvent e,uint64_t next,
                                  Fm24TrainPublish apply,void *owner){
    if(!v||!apply||e.phase>1)return FM24_TRAIN_INVALID;
    if(!v->open||v->view_id!=e.view_id||v->serial!=e.serial||v->serial==UINT64_MAX||v->revision!=e.revision||
        next<=e.revision||!same(e.owner,v->current.owner))return FM24_TRAIN_STALE;
    if(!v->editable)return FM24_TRAIN_DENIED;
    Fm24Dropdown *d=&v->menu[e.phase];
    if(e.index>=d->count||e.source!=e.phase*FM24_TRAIN_ITEMS+e.index+1)return FM24_TRAIN_INVALID;
    Fm24TrainingEdit edit={e.owner,e.phase,v->current.phase[e.phase],d->items[e.index].value};
    if(!apply(owner,&edit))return FM24_TRAIN_FAILED;
    v->current.phase[e.phase]=edit.next;
    if(!e.phase)v->ip_inherited=false;
    v->revision=next;v->serial++;
    paint(v,0);paint(v,1);
    return FM24_TRAIN_OK;
}
