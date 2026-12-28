#include "common.h"
#include "lineup.h"
/* The same FIELD rows as tactics_board.py. The host chooses slot order. */
static const uint32_t field[6][5]={
    {0,0x104000,0x4000,0x204000,0},
    {0x1000,0x102000,0x2000,0x202000,0x800},
    {0x200,0x100400,0x400,0x200400,0x100},
    {0x40,0x100080,0x80,0x200080,0x20},
    {8,0x100010,16,0x200010,4},
    {0,0,1,0,0}
};
bool ui_xy(uint32_t mask,int *x,int *y){
    if(!mask||!x||!y)return false;
    for(int r=0;r<6;r++)for(int c=0;c<5;c++)if(field[r][c]==mask){
        *x=1000+2000*c;*y=(2*r+1)*10000/12;return true;
    }
    return false;
}
typedef struct {UiSlot s[2][UI_CELLS];} Boards;
static bool valid(unsigned i){return i>=1 && i<=UI_CELLS;}
static int find(const UiSlot *s,uint32_t id){
    if(id)for(int i=0;i<UI_CELLS;i++)if(s[i].person==id)return i;
    return -1;
}
static bool shape(const UiSlot *s){
    unsigned n=0;bool keeper=false;
    for(int i=0;i<UI_CELLS;i++){
        int x,y;
        if(!ui_xy(s[i].mask,&x,&y))return false;
        for(int j=0;j<i;j++)if(s[j].mask==s[i].mask)return false;
        if(s[i].active)n++;
        if(s[i].mask==1 && s[i].active)keeper=true;
        if(s[i].person && (!s[i].active||!person_ok(s[i].person)||find(s,s[i].person)!=i))return false;
    }
    return n==UI_XI && keeper;
}
static bool paired(const Boards *b){
    for(int p=0;p<2;p++)for(int i=0;i<UI_CELLS;i++){
        const UiSlot *s=&b->s[p][i];
        if(!s->person)continue;
        int j=find(b->s[1-p],s->person);
        if(j<0 || ((s->mask==1)!=(b->s[1-p][j].mask==1)))return false;
    }
    return true;
}
static UiResult read_boards(Fm24Ui *u,Boards *b){
    for(unsigned p=0;p<2;p++){
        for(unsigned i=0;i<UI_CELLS;i++)
            if(!CALL(u,slot,p,i+1,&b->s[p][i]))return UI_FAILED;
        if(!shape(b->s[p]))return UI_INVALID;
    }
    return UI_OK;
}
static bool paint(Fm24Ui *u,const UiSlot *s,unsigned p,bool clear){
    UiControl pitch=CALL(u,child,u->root,p?FCC('f','m','P','2'):FCC('p','i','t','c'));
    if(!pitch)return false;
    for(int i=0;i<UI_CELLS;i++){
        UiControl c=CALL(u,child,pitch,numbered('c',i+1));
        uint32_t id=clear?0:s[i].person;
        UiPlayer player={0};
        int x=0,y=0;
        if(!c||(!clear&&!ui_xy(s[i].mask,&x,&y)))return false;
        if(id && (!CALL(u,player,id,&player)||player.person!=id||!player.name[0]||
                  !memchr(player.name,0,sizeof player.name)))return false;
        if(!CALL(u,bind_person,c,id)||!CALL(u,text,c,player.name)||!CALL(u,place,c,x,y)||
           !CALL(u,visible,c,id!=0))return false;
    }
    return CALL(u,visible,pitch,!clear);
}
static bool marker(Fm24Ui *u,const UiSlot *dest,uint32_t id){
    UiControl c=CALL(u,child,u->root,FCC('d','r','a','g'));
    int x=0,y=0;
    return c && (!dest||ui_xy(dest->mask,&x,&y)) && CALL(u,bind_person,c,id) &&
        CALL(u,place,c,x,y) && CALL(u,visible,c,dest!=NULL);
}
UiResult ui_sync(Fm24Ui *u,const UiSub *changes,size_t n){
    if(n>UI_XI||(n&&!changes))return UI_INVALID;
    if(u&&!u->busy)u->drag=(UiDrag){0};
    UiResult r=start(u);if(r!=UI_OK)return r;
    Boards b={0};r=read_boards(u,&b);
    if(r!=UI_OK)return rollback(u,r);
    /* Only explicit departures can move a newcomer into an OOP assignment. */
    for(size_t i=0;i<n;i++){
        UiSub a=changes[i];int where=find(b.s[UI_OOP],a.out);
        if(where<0||find(b.s[UI_IP],a.out)>=0||
           (a.in && (find(b.s[UI_IP],a.in)<0||find(b.s[UI_OOP],a.in)>=0)))
            return rollback(u,UI_INVALID);
        b.s[UI_OOP][where].person=a.in;
    }
    if(!paired(&b))return rollback(u,UI_INVALID);
    if(!marker(u,NULL,0)||!paint(u,b.s[0],0,false)||!paint(u,b.s[1],1,false))
        return rollback(u,UI_FAILED);
    UiChange ch={.action=n?UI_SYNC:UI_DRAW,.binding.phase=UI_OOP,.board=n?b.s[1]:NULL};
    return publish(u,&ch,UI_OK);
}
UiResult ui_half_time(Fm24Ui *u){
    if(u&&!u->busy)u->drag=(UiDrag){0};
    UiResult r=start(u);if(r!=UI_OK)return r;
    u->menu_rev=0;u->selected=NULL;
    if(!marker(u,NULL,0)||!paint(u,NULL,0,true)||!paint(u,NULL,1,true))return rollback(u,UI_FAILED);
    return publish(u,&(UiChange){.action=UI_DRAW},UI_OK);
}
UiResult ui_drag_cancel(Fm24Ui *u){
    if(u&&!u->busy)u->drag=(UiDrag){0};
    UiResult r=start(u);if(r!=UI_OK)return r;
    if(!marker(u,NULL,0))return rollback(u,UI_FAILED);
    return publish(u,&(UiChange){.action=UI_DRAW},UI_OK);
}
UiResult ui_drag_begin(Fm24Ui *u,unsigned phase,unsigned source){
    if(phase>1||!valid(source))return UI_INVALID;
    UiResult r=start(u);if(r!=UI_OK)return r;
    if(u->drag.rev)return rollback(u,UI_BUSY);
    Boards b={0};r=read_boards(u,&b);
    if(r!=UI_OK)return rollback(u,r);
    UiSlot from=b.s[phase][source-1];
    if(!paired(&b)||!from.person||from.mask==1)return rollback(u,UI_INVALID);
    if(!marker(u,&from,from.person))return rollback(u,UI_FAILED);
    r=publish(u,&(UiChange){.action=UI_DRAW},UI_OK);
    if(r==UI_OK)u->drag=(UiDrag){u->rev,phase,source,0,from.person};
    return r;
}
static UiResult drop(Fm24Ui *u,unsigned target,bool commit){
    /* Even a failed begin must disarm the previous hover. */
    if(!commit&&u&&!u->busy)u->drag.target=0;
    UiResult r=start(u);if(r!=UI_OK)return r;
    UiDrag d=u->drag;
    if(!d.rev)return rollback(u,UI_STALE);
    if(d.rev!=u->rev){
        u->drag=(UiDrag){0};
        if(!marker(u,NULL,0))return rollback(u,UI_FAILED);
        return publish(u,&(UiChange){.action=UI_DRAW},UI_STALE);
    }
    if(commit)target=d.target;
    /* A rejected hover cannot commit the previous target. */
    u->drag.target=0;
    if(!valid(target)||target==d.source)return rollback(u,UI_INVALID);
    Boards b={0};r=read_boards(u,&b);if(r!=UI_OK)return rollback(u,r);
    UiSlot *s=b.s[d.phase],*to=&s[target-1];
    if(!paired(&b)||s[d.source-1].person!=d.person||to->mask==1)return rollback(u,UI_INVALID);
    if(!commit){
        if(!marker(u,to,d.person))return rollback(u,UI_FAILED);
        r=publish(u,&(UiChange){.action=UI_DRAW},UI_OK);
        if(r==UI_OK)u->drag.target=target;
        return r;
    }
    Fm24PhaseLineup slots;
    fm24_phase_lineup_init(&slots);slots.formation=0;
    for(int i=0;i<UI_CELLS;i++){
        if(s[i].active)slots.formation|=UINT32_C(1)<<i;
        if(s[i].person){
            slots.right[i]=(int32_t)s[i].person;
            slots.starters[slots.starter_count++]=slots.right[i];
        }
    }
    if(!fm24_phase_lineup_move(&slots,(int)d.source,(int32_t)d.person,(int)target))
        return rollback(u,UI_INVALID);
    for(int i=0;i<UI_CELLS;i++){
        s[i].person=slots.right[i]<0?0:(uint32_t)slots.right[i];
        s[i].active=fm24_phase_lineup_has_position(&slots,i+1);
    }
    if(!shape(s)||!paired(&b))return rollback(u,UI_INVALID);
    if(!marker(u,NULL,0)||!paint(u,s,d.phase,false))return rollback(u,UI_FAILED);
    UiChange ch={.action=UI_MOVE,.binding={.phase=d.phase,.slot=target,.person=d.person,.mask=to->mask},.board=s};
    r=publish(u,&ch,UI_OK);
    if(r==UI_OK)u->drag=(UiDrag){0};
    return r;
}
UiResult ui_drag_preview(Fm24Ui *u,unsigned target){return drop(u,target,false);}
UiResult ui_drag_commit(Fm24Ui *u){return drop(u,0,true);}
