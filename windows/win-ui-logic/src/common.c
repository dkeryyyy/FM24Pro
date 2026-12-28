#include "common.h"
bool ui_init(Fm24Ui *u,const Fm24UiHostVtable *h,UiControl root){
    if(!u||!h||!root||h->version!=FM24_UI_VERSION||h->size<sizeof *h||!h->context||
       !h->begin||!h->child||!h->text||!h->hint||!h->visible||!h->place||!h->bind_person||!h->stars||
       !h->menu_reset||!h->menu_add||!h->player||!h->slot||!h->commit||!h->abort)return false;
    *u=(Fm24Ui){.host=h,.root=root};
    return true;
}
UiResult start(Fm24Ui *u){
    if(!u||!u->host)return UI_INVALID;
    if(u->busy)return UI_BUSY;
    u->busy=true;
    u->rev=0;
    if(!CALL(u,begin,&u->rev)){u->busy=false;return UI_FAILED;}
    if(!u->rev)return rollback(u,UI_FAILED);
    return UI_OK;
}
UiResult rollback(Fm24Ui *u,UiResult error){
    HOST(u)->abort(CTX(u));u->busy=false;return error;
}
UiResult publish(Fm24Ui *u,const UiChange *change,UiResult result){
    if(!CALL(u,commit,u->rev,change))return rollback(u,UI_FAILED);
    u->busy=false;return result;
}
