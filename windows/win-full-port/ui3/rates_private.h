#ifndef FM24_RATES_PRIVATE_H
#define FM24_RATES_PRIVATE_H
#include "fm24_ratings.h"
/* The audited header defines unused static helpers in some units. */
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "../host/fm24/fm24_overview_roles.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
_Static_assert((int)FM24_ATTRS==(int)FM24_OVERVIEW_ATTRIBUTE_COUNT &&
               (int)FM24_POSITIONS==(int)FM_POSITION_COUNT,"input shape");
_Static_assert((int)FM24_VIEW_IP==(int)FM27_IN_POSSESSION &&
               (int)FM24_VIEW_OOP==(int)FM27_OUT_OF_POSSESSION,"phase");
typedef struct {
    const Fm24Ratings *r;
    const Fm24Assessment *a;
    Fm27StarContext ctx;
    unsigned reference, actual, scout;
    uint32_t primary;
    bool ready, stars;
} Rates;
static inline bool rates_prepare(Rates *v,unsigned phase,const Fm24Ratings *r,const Fm24Assessment *a){
    *v=(Rates){.r=r,.a=a};
    if(phase>1 || (a && (a->ca>200 || a->judging>20 || a->scout_primary>65535)))return false;
    if(!r)return true;
    v->ready=true;
    for(size_t i=0;i<FM24_ATTRS;i++){
        if(r->attributes[i]<0 || r->attributes[i]>100)return false;
        if(!r->attributes[i])v->ready=false;
    }
    for(size_t i=0;i<FM24_POSITIONS;i++)if(r->positions[i]<-1 || r->positions[i]>20)return false;
    if(!v->ready || !a || !a->ca || !a->club || (a->youth_eligible && !a->youth_club) ||
       (a->uncertain && (!a->has_person_index || !a->judging)))return true;
    v->ctx=(Fm27StarContext){.baseline=a->club>35000?35000:a->club,
        .youth_baseline=a->youth_club,.youth_eligible=a->youth_eligible,
        .uncertain=a->uncertain,.judging_ability=(int8_t)a->judging};
    v->reference=fm27_role_reference(r->attributes,r->positions,(Fm27RolePhase)phase);
    if(phase==FM24_VIEW_OOP){
        v->primary=fm27_primary_position(r->positions);
        unsigned f=display_familiarity(r->positions,v->primary);
        v->actual=a->ca*fm27_role_familiarity_multiplier(f,false);
        v->scout=v->actual && a->scout_primary?a->scout_primary:v->actual;
    }
    v->stars=true;
    return true;
}
static inline Fm24RatingResult rates_range(unsigned score,Fm27StarRange range){
    const bool youth=range.lower<=10;
    return (Fm24RatingResult){.score=score,.ranked=true,.known=true,.youth=youth,
        .lower=(uint8_t)(range.lower-(youth?0:10)),.upper=(uint8_t)(range.upper-(youth?0:10)),
        .code_low=range.lower,.code_high=range.upper};
}
static inline uint32_t rates_line(Fm27RolePhase phase,uint32_t exact) {
    if (value_position(exact)>=0) return exact;
    const Fm27RolePosition *base=fm24_overview_role_position(phase,exact);
    return base ? base->position_mask:0;
}
/* Business calculation shared with the two dropdowns. No data acquisition. */
static inline Fm24RatingResult rates_score(const Rates *v,const Fm27Role *role,uint32_t mask,int fam,uint32_t line){
    if(!v->ready || fam<0 || fam>20)return (Fm24RatingResult){0};
    const Fm24Ratings *r=v->r;
    unsigned score=fm27_role_suitability(role,r->attributes,mask,r->positions,(unsigned)fam);
    if(!v->stars)return (Fm24RatingResult){.score=score,.ranked=true};
    unsigned star_fam=display_familiarity(r->positions,line);
    unsigned ability=fm27_role_ability(role,score,(unsigned)fam,v->reference,v->a->ca);
    bool oop=role->phase==FM27_OUT_OF_POSSESSION;
    unsigned value=oop?fm27_oop_star_score(ability,v->actual,v->scout,v->primary,mask,(unsigned)fam,star_fam)
                      :ability*fm27_role_familiarity_multiplier(star_fam,true);
    Fm24RatingResult result=rates_range(score,fm27_role_star_range(value,v->a->person_index,&v->ctx));
    result.primary_fallback=oop && (!v->actual || !v->a->scout_primary);
    return result;
}
/* Profiles can provide their own exact familiarity. Keep their original
 * mask semantics. Selector and training rows only have the 15-slot array. */
static inline Fm24RatingResult rates_role(const Rates *v,const Fm27Role *role,uint32_t mask,int fam){
    return rates_score(v,role,mask,fam,mask);
}
static inline Fm24RatingResult rates_menu(const Rates *v,const Fm27Role *role,uint32_t mask){
    uint32_t line=rates_line(role->phase,mask);
    return rates_score(v,role,mask,v->r?value_rating(v->r->positions,line):-1,line);
}
#endif
