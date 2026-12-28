#include "fm24_profile.h"
#include "rates_private.h"
_Static_assert((int)FM24_PROFILE_MAX==(int)FM27_ROLE_MENU_MAX,"row bound");
static Fm24OverviewRoles old_state(const Fm24Profile *p){
    Fm24OverviewRoles s={.player=p->player,.position=p->position_mask,.phase=(Fm27RolePhase)p->phase,
        .selection_explicit=p->explicit_choice,.highlight=true};
    for(size_t i=0;i<p->total;i++)if(p->rows[i].selected)
        for(size_t j=0;j<sizeof fm27_roles/sizeof *fm27_roles;j++)
            if(fm27_roles[j].key==p->rows[i].key)s.selected=&fm27_roles[j];
    return s;
}
Fm24ProfileResult fm24_profile_bind(Fm24Profile *p,const Fm24ProfileInput *in){
    if(!p)return FM24_PROFILE_INVALID;
    Fm24OverviewRoles s=old_state(p);
    bool prior_report=p->report;
    uint64_t g=p->generation;
    *p=(Fm24Profile){.generation=g==UINT64_MAX?g:g+1};
    if(g==UINT64_MAX || !in || in->phase>1 ||
       (in->exact_known&&(in->exact_familiarity<0||in->exact_familiarity>20)))return FM24_PROFILE_INVALID;
    if(!in->player)return FM24_PROFILE_EMPTY;
    Rates v;
    const Fm24Ratings *r=in->ratings;
    if(!rates_prepare(&v,in->phase,r,in->report?NULL:in->assessment))return FM24_PROFILE_INVALID;
    uint32_t mask=in->position_mask;
    if(!mask && !in->report && r)mask=best_display_position(r->positions);
    if(!mask)return FM24_PROFILE_EMPTY;
    Fm27RolePhase phase=(Fm27RolePhase)in->phase;
    const Fm27RolePosition *base=fm24_overview_role_position(phase,mask);
    if(!base)return FM24_PROFILE_INVALID;
    if(prior_report!=in->report)s=(Fm24OverviewRoles){0};
    fm24_overview_roles_bind(&s,in->player,mask);
    fm24_overview_roles_phase(&s,phase);
    int fam=in->exact_known?in->exact_familiarity:(r?value_rating(r->positions,mask):-1);
    Fm24OverviewRoleDisplay d={0};
    Fm24RatingResult values[FM24_PROFILE_MAX]={0};
    Fm27StarRange opinion={in->report_low,in->report_high};
    if(in->report){
        if(!r || !fm24_report_rank(&d,phase,mask,r->attributes,r->positions,fam,opinion))
            return FM24_PROFILE_EMPTY;
    }else{
        unsigned scores[FM24_PROFILE_MAX]={0};
        for(size_t j=0;j<base->two_centre_backs.count;j++){
            values[j]=rates_role(&v,fm24_overview_role_at(base,j),mask,fam);
            scores[j]=values[j].score;
        }
        fm24_overview_sort_roles(&d,base,scores);
    }
    if(!s.selection_explicit)s.selected=fm24_overview_display_role(&d,0);
    p->player=in->player;p->position_mask=mask;p->base_mask=base->position_mask;
    p->phase=in->phase;p->total=d.count;p->explicit_choice=s.selection_explicit;p->report=in->report;
    for(size_t i=0;i<d.count;i++){
        const Fm27Role *role=d.rows[i].role;
        Fm24ProfileRow *row=&p->rows[i];
        *row=(Fm24ProfileRow){.key=role->key,.name_zh=role->name.chinese,.hint_title=role->name.chinese,
            .hint_body=role->overview_hint_chinese,.description_zh=role->description.chinese,
            .duty_mask=role->internal_duty_mask,.visible=true,.selected=role==s.selected};
        if(in->report)row->rating=rates_range(d.rows[i].score,
            fm24_report_stars(opinion,d.rows[i].score,d.rows[0].score));
        else for(size_t j=0;j<d.count;j++)if(fm24_overview_role_at(base,j)==role)row->rating=values[j];
    }
    return FM24_PROFILE_OK;
}
static Fm24ProfileResult edit(Fm24Profile *p,uint64_t generation,size_t row,bool toggle,bool clear){
    if(!p)return FM24_PROFILE_INVALID;
    if(generation!=p->generation||!p->total||generation==UINT64_MAX)return FM24_PROFILE_STALE;
    if(!clear&&row>=p->total)return FM24_PROFILE_INVALID;
    Fm24OverviewRoles s=old_state(p);
    const Fm27Role *target=NULL;
    if(!clear)for(size_t i=0;i<sizeof fm27_roles/sizeof *fm27_roles;i++)
        if(fm27_roles[i].key==p->rows[row].key)target=&fm27_roles[i];
    if(toggle)fm24_overview_roles_choose(&s,target);
    else s.selected=target;
    for(size_t i=0;i<p->total;i++)p->rows[i].selected=s.selected&&p->rows[i].key==s.selected->key;
    p->explicit_choice=true;p->generation++;
    return FM24_PROFILE_OK;
}
Fm24ProfileResult fm24_profile_select(Fm24Profile *p,uint64_t g,size_t row,bool toggle){
    return edit(p,g,row,toggle,false);
}
Fm24ProfileResult fm24_profile_deselect(Fm24Profile *p,uint64_t g){
    return edit(p,g,0,false,true);
}
size_t fm24_profile_four(const Fm24Profile *p,size_t first,Fm24ProfileRow out[4]){
    if(!out)return 0;
    for(size_t i=0;i<4;i++)out[i]=(Fm24ProfileRow){0};
    if(!p||first>=p->total)return 0;
    size_t n=p->total-first;
    if(n>4)n=4;
    for(size_t i=0;i<n;i++)out[i]=p->rows[first+i];
    return n;
}
