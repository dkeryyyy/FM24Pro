#include "common.h"
#include "menu.h"
static bool same(UiBinding a,UiBinding b){
    return a.phase==b.phase && a.person==b.person && a.mask==b.mask &&
        a.slot==b.slot && a.centre_backs==b.centre_backs && a.dms==b.dms;
}
static const Fm27Role *role_at(const Fm24TacticsRoleMenu *m,size_t i){
    return &fm27_roles[m->rows[i]->role_index];
}
static UiResult render(Fm24Ui *u,UiBinding b,const char *key){
    UiResult r=start(u);if(r!=UI_OK)return r;
    if(key && (!u->menu_rev||u->rev!=u->menu_rev||!same(u->menu,b)))return rollback(u,UI_STALE);
    bool ok=b.phase<=1 && b.slot>=1 && b.slot<=UI_CELLS && person_ok(b.person) &&
        b.centre_backs<=11 && b.dms<=11-b.centre_backs;
    UiSlot s={0};
    if(ok && !CALL(u,slot,b.phase,b.slot,&s))return rollback(u,UI_FAILED);
    ok=ok&&s.active&&s.person==b.person&&s.mask==b.mask;
    if(ok&&!memchr(s.role_key,0,sizeof s.role_key))return rollback(u,UI_FAILED);
    Fm24TacticsRoleMenu m={0};
    if(ok)m=fm24_tactics_role_menu(b.phase?FM24_ROLE_RIGHT_PITCH:FM24_ROLE_LEFT_PITCH,
                                    b.mask,b.centre_backs,b.dms);
    const Fm27Role *selected=NULL;
    for(size_t i=0;i<m.count;i++){
        const Fm27Role *role=role_at(&m,i);
        if(!strcmp(role->key,key?key:s.role_key))selected=role;
    }
    if(key&&!selected)return rollback(u,UI_INVALID);
    UiControl list=CALL(u,child,u->root,FCC('r','l','t','b'));
    if(!list||!CALL(u,menu_reset,list))return rollback(u,UI_FAILED);
    for(size_t i=0;i<m.count;i++){
        const Fm27Role *role=role_at(&m,i);
        if(!CALL(u,menu_add,list,(unsigned)i,role->key,role->name.chinese,
                 role->description.chinese,role==selected))return rollback(u,UI_FAILED);
    }
    if(!CALL(u,text,list,selected?selected->name.chinese:"")||
       !CALL(u,hint,list,selected?selected->description.chinese:"")||
       !CALL(u,visible,list,m.count>0))return rollback(u,UI_FAILED);
    UiChange ch={.action=key?UI_CHOOSE:UI_DRAW,.binding=b,.role_key=key?selected->key:NULL};
    r=publish(u,&ch,m.count?UI_OK:UI_EMPTY);
    if(r==UI_OK||r==UI_EMPTY){
        u->menu=b;u->menu_rev=m.count?u->rev:0;u->selected=selected?selected->key:NULL;
    }
    return r;
}
UiResult ui_menu(Fm24Ui *u,UiBinding b){return render(u,b,NULL);}
UiResult ui_choose(Fm24Ui *u,UiBinding b,const char *key){
    if(!key||!*key)return UI_INVALID;
    return render(u,b,key);
}
