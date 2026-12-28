#include "common.h"
#include "score.h"
_Static_assert((int)UI_ATTR==(int)FM24_OVERVIEW_ATTRIBUTE_COUNT && (int)UI_POS==(int)FM_POSITION_COUNT,"rating shape");
static int position_index(uint32_t mask){
    /* Wide forward lanes use winger familiarity; overview still uses the ST base. */
    mask&=0xfffffu;
    if(mask==0x10000)return FM_POSITION_AML;
    if(mask==0x8000)return FM_POSITION_AMR;
    for(int i=0;i<UI_POS;i++)if(mask&&fm_position_masks[i]==mask)return i;
    return -1;
}
static bool inputs(const UiPlayer *p,unsigned phase,uint32_t mask){
    if(!p->ca||p->ca>200||!p->baseline||p->baseline>FM27_CLUB_STAR_BASELINE_CAP||
       (p->youth&&(!p->youth_baseline||p->youth_baseline>44000))||
       (p->uncertain&&(p->judging<1||p->judging>20))||
       (phase&&(!p->scout||p->scout>44000)))return false;
    for(int i=0;i<UI_POS;i++)if(p->positions[i]<0||p->positions[i]>20)return false;
    for(int i=0;i<UI_ATTR;i++)if(p->attributes[i]<0||p->attributes[i]>100)return false;
    /* Reject missing ratings before inverse attributes or reference scores can use them. */
    if(!fm24_report_attributes_known(mask,p->attributes))return false;
    for(int i=0;i<UI_POS;i++){
        if(!fm_position_masks[i]||p->positions[i]<10)continue;
        for(int j=(i==0?0:11);j<UI_ATTR;j++)if(!p->attributes[j])return false;
    }
    return true;
}
static bool fill(Fm24Ui *u,UiControl table,unsigned row,uint32_t person,const Fm27Role *role,UiStars stars){
    UiControl c=CALL(u,child,table,numbered('r',row+1));
    return c && CALL(u,bind_person,c,role?person:0) &&
        CALL(u,text,c,role?role->name.chinese:"") &&
        CALL(u,hint,c,role?role->description.chinese:"") &&
        CALL(u,stars,c,stars) && CALL(u,visible,c,role!=NULL);
}
UiResult ui_profile(Fm24Ui *u,unsigned phase,uint32_t person,uint32_t mask){
    UiResult r=start(u);if(r!=UI_OK)return r;
    const Fm27RolePosition *position=phase<=1?fm24_overview_role_position((Fm27RolePhase)phase,mask):NULL;
    int index=position_index(mask);
    UiPlayer p={0};
    bool ready=position&&person_ok(person)&&index>=0;
    if(ready&&!CALL(u,player,person,&p))return rollback(u,UI_FAILED);
    ready=ready && p.person==person && inputs(&p,phase,mask);
    uint32_t primary=ready?fm27_primary_position(p.positions):0;
    int pi=position_index(primary);
    if(phase&&pi<0)ready=false;
    UiControl table=CALL(u,child,u->root,FCC('s','t','a','r'));
    if(!table)return rollback(u,UI_FAILED);
    Fm24OverviewRoleDisplay display={0};
    unsigned familiarity=0,sf=0,reference=0,actual=0;
    if(ready){
        familiarity=(unsigned)p.positions[index];
        sf=fm27_star_position_familiarity(p.positions,(FmPositionIndex)index);
        reference=fm27_role_reference(p.attributes,p.positions,(Fm27RolePhase)phase);
        if(phase)actual=p.ca*fm27_role_familiarity_multiplier(
            fm27_star_position_familiarity(p.positions,(FmPositionIndex)pi),false);
        unsigned scores[UI_ROWS]={0};
        for(size_t i=0;i<position->two_centre_backs.count;i++)
            scores[i]=fm27_role_suitability(fm24_overview_role_at(position,i),p.attributes,mask,p.positions,familiarity);
        fm24_overview_sort_roles(&display,position,scores);
    }
    Fm27StarContext context={p.baseline,p.youth_baseline,p.youth,p.uncertain,p.judging};
    for(unsigned i=0;i<UI_ROWS;i++){
        const Fm27Role *role=fm24_overview_display_role(&display,i);
        UiStars st={0};
        if(role){
            st.score=display.rows[i].score;
            st.ability=fm27_role_ability(role,st.score,familiarity,reference,p.ca);
            st.star_score=phase?fm27_oop_star_score(st.ability,actual,p.scout,primary,mask,familiarity,sf):
                st.ability*fm27_role_familiarity_multiplier(sf,true);
            Fm27StarRange band=fm27_role_star_range(st.star_score,person,&context);
            st.youth=band.lower<=10;
            st.low=band.lower-(st.youth?0:10);st.high=band.upper-(st.youth?0:10);
        }
        if(!fill(u,table,i,person,role,st))return rollback(u,UI_FAILED);
    }
    if(!CALL(u,visible,table,display.count>0))return rollback(u,UI_FAILED);
    return publish(u,&(UiChange){.action=UI_DRAW},display.count?UI_OK:UI_EMPTY);
}
