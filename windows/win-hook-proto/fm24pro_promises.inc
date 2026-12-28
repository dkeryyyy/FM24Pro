#include "fm24pro_promise_text.h"
/* The signed record (4ac1110) and the offered MPpr record (31528a0)
 * have different layouts. Only the former is passed to the evaluators. */
typedef struct { unsigned played,matched,qualified,roleless; } PromiseHistory;
static bool promise_human(unsigned type,PePtr manager) {
    return fm24pro_promise_type_is_208(type) && manager &&
           ui_exact(manager,0x5a6a388);
}
static bool promise_owned(PePtr p,PePtr team) {
    if(!p || !team || pe_ptr(p,0x28)!=team) return false;
    PePtr manager=pe_ptr(p,0x18);
    if(!manager) return false;
    uint16_t type;
    memcpy(&type,p+0x4e,2);
    return promise_human(type,manager);
}
static PromiseHistory promise_history(PePtr player,PePtr team,PePtr p,bool strength) {
    PromiseHistory h={0};
    const uint32_t wanted=pe_word(p,0x44);
    if(!player || !team || !wanted) return h;
    /* 4ac8e7b..8ed4 locates one team's record container. Windows
     * Count/At slots precede their Mac counterparts by one pointer. */
    PePtr all=pe_ptr(player,0xf8);
    PePtr teams=all?pe_ptr(all,0x58):NULL;
    if(!teams) return h;
    PePtr first=pe_ptr(teams,0),end=pe_ptr(teams,8),records=NULL;
    uintptr_t bytes=(uintptr_t)end-(uintptr_t)first;
    if(!first || bytes%8 || bytes>4096*8) return h;
    for(unsigned i=0;i<bytes;i+=8) {
        PePtr row=pe_ptr(first,i);
        if(row && pe_ptr(row,8)==team) {records=row;break;}
    }
    if(!records) return h;
    const uint32_t start=pe_word(p,0x38)&0xffff01ff,end_day=pe_word(p,0x3c)&0xffff01ff;
    PePtr vt=pe_ptr(records,0);
    unsigned n=((uint8_t (*)(void *))pe_ptr(vt,0x28))(records);
    unsigned strong=strength?((unsigned (*)(void *,uint8_t))pe_ptr(pe_ptr(player,0),0x468))(player,15):0;
    while(n) {
        PePtr match=((PePtr (*)(void *,size_t))pe_ptr(vt,0x38))(records,--n);
        if(!match) continue;
        uint32_t day=pe_word(match,0x10)&0xffff01ff;
        if(day<start) break;
        if(end_day>=start && day>end_day) continue;
        PePtr stats=pe_ptr(match,8);
        if(!stats) continue;
        uint32_t actual=pe_word(stats,0);
        if(!actual) continue;
        ++h.played;
        h.matched+=(wanted&~actual)==0;
        if(strength) {
            h.qualified+=(actual&strong)!=0;
            h.roleless+=stats[6]==0xff;
        }
    }
    return h;
}
static void promise_view(PePtr view,PePtr p,PromiseHistory h) {
    memcpy(view+0x38,p+0x38,0x52-0x38);
    view[0x40]=0xff;
    const unsigned saved = p[0x51];
    if (h.played && h.played <= INT8_MAX &&
        (h.played == saved || h.played - h.roleless == saved)) {
        memcpy(view + 0x48, &h.matched, sizeof h.matched);
        view[0x50] = (unsigned char)h.qualified;
        view[0x51] = (unsigned char)h.played;
    } else if (h.played && saved && saved <= INT8_MAX) {
        /* Retain the native denominator for truncated or ambiguous history.
         * With extra rows, even if every surplus row was a match, the rest
         * are proved matches. Never add overlapping counts or give credit
         * for missing rows. An all-MC history still proves every MC start. */
        const unsigned extra = h.played > saved ? h.played - saved : 0;
        const unsigned matched = h.matched > extra ? h.matched - extra : 0;
        const unsigned qualified = h.qualified > extra ? h.qualified - extra : 0;
        if (matched > pe_word(p, 0x48)) memcpy(view + 0x48, &matched, sizeof matched);
        if (qualified > view[0x50]) view[0x50] = (unsigned char)qualified;
    }
}
typedef uint16_t (*CareerEvaluate)(PePtr,PePtr,PePtr);
static uint16_t promise_evaluate(CareerEvaluate original,PePtr player,PePtr team,PePtr p) {
    InterlockedIncrement(&g_inflight);
    _Alignas(16) unsigned char view[0x58]={0};
    if(!g_stopping && promise_owned(p,team)) {
        PromiseHistory h=promise_history(player,team,p,true);
        promise_view(view,p,h);
        static _Atomic unsigned count;
        if(atomic_fetch_add(&count,1)<32) diag("CAREER promise type=208 played=%u matched=%u saved=%u final=%u",
            h.played,h.matched,p[0x51],pe_word(view,0x48));
        p=view;
    }
    uint16_t result=original(player,team,p);
    InterlockedDecrement(&g_inflight);
    return result;
}
static uint8_t promise_progress(PePtr player,PePtr team,PePtr p) {
    return (uint8_t)promise_evaluate(FN(0x4ac7900,CareerEvaluate),player,team,p);
}
static uint16_t promise_review(PePtr player,PePtr team,PePtr p) {
    return promise_evaluate(FN(0x4ac8e00,CareerEvaluate),player,team,p);
}
static void promise_reason(PePtr person,PePtr p,uint8_t reason,void *ctx,uint8_t a,uint8_t b) {
    InterlockedIncrement(&g_inflight);
    PePtr team=p?pe_ptr(p,0x28):NULL;
    if(!g_stopping && person && promise_owned(p,team) && pe_ptr(p,0x20)==person) {
        PePtr player=ui_player(person);
        if(player) {
            PromiseHistory h=promise_history(player,team,p,false);
            reason=h.played>h.matched?0x37:0x4e;
        }
    }
    FN(0x4ad74a0,void (*)(PePtr,PePtr,uint8_t,void *,uint8_t,uint8_t))(person,p,reason,ctx,a,b);
    InterlockedDecrement(&g_inflight);
}
/* 3150ae0 returns an owned SI string. Preserve its contents verbatim
 * unless the localized title is missing or exactly the stock English.
 * Convert a fresh Value into a fresh string before releasing the old one. */
typedef void *(*CareerTitle)(void *,uint16_t,PePtr,void *,int);
static void *promise_title(void *out,uint16_t type,PePtr manager,void *player,int pos) {
    InterlockedIncrement(&g_inflight);
    void *r=FN(0x3150ae0,CareerTitle)(out,type,manager,player,pos);
    if(!g_stopping && promise_human(type,manager) && out && r==out &&
       fm24pro_promise_title_replace(true,rd_ptr(out))) {
        UiFullValue value={0};
        void *fresh=NULL;
        ui_role_val_str(&value,fm24pro_promise_short_title);
        FN(0x197dcf0,void *(*)(const void *,void *))(&value,&fresh);
        ui_role_val_dtor(&value);
        if(fresh) {
            FN(0x192e8a0,SiDestroy)(out);
            memcpy(out,&fresh,sizeof fresh);
        }
    }
    InterlockedDecrement(&g_inflight);return r;
}
/* SI's localization container owns the position parameter. 3141964..
 * 3141979 constructs a 24-byte POSITION and copies it into parameter 1.
 * 195a6c0 produces an owned, localized string, even when the text is empty. */
static bool promise_localize(void *out,uint32_t text,int pos) {
    void *language=ui_link(g_st.img.image,0x63634f8);
    if(!language || !out || !text) return false;
    _Alignas(16) unsigned char localized[0x30]={0},parameter[0x20]={0};
    FN(0x1960bb0,void *(*)(void *,void *,uint32_t))(language,localized,text);
    if(text==FM24PRO_PROMISE_TEXT_DETAIL && pos>0) {
        FN(0x19d5720,SiDestroy)(parameter);
        memcpy(parameter+0x10,&pos,4);
        FN(0x3142800,SiMake)(localized,parameter);
    }
    FN(0x195a6c0,void *(*)(void *,void *,int))(localized,out,0);
    FN(0x1958550,SiDestroy)(localized);
    static _Atomic unsigned log_count;
    if(atomic_fetch_add(&log_count,1)<12) diag("CAREER promise offer text=%u position=%d",text,pos);
    return true;
}
/* 8d3f22 passes panel+1b0 as the fifth argument. The preceding title
 * receives the same offer's manager (+1d0), player (+1c8) and position. */
typedef void *(*CareerDetail)(void *,uint16_t,int,void *,PePtr);
static void *promise_detail(void *out,uint16_t type,int pos,void *value,PePtr offer) {
    InterlockedIncrement(&g_inflight);
    bool human=!g_stopping && fm24pro_promise_type_is_208(type) && promise_human(type,ui_link(offer,0x1d0));
    uint32_t text=fm24pro_promise_text_id(human,pos,FM24PRO_PROMISE_KIND_DETAIL);
    void *r=text && promise_localize(out,text,pos)?out:
        FN(0x314f200,CareerDetail)(out,type,pos,value,offer);
    InterlockedDecrement(&g_inflight);return r;
}
/* Jump table 31422fc[23] -> 31418a6 and 3144518[23] -> 3143270
 * format 502042/502070 using the first argument. A missing MPsv
 * must instead return the position label with no placeholder. */
typedef void *(*CareerSummary)(void *,uint16_t,PePtr,void *,void *,int,int,int,uint8_t);
typedef void *(*CareerTarget)(void *,uint16_t,uint8_t,PePtr,void *,void *,int,int,int);
typedef void *(*CareerStatus)(void *,uint16_t,uint8_t,uint8_t,int,int,uint8_t,PePtr,void *,void *,int,int,int);
static void *promise_summary(void *out,uint16_t type,PePtr manager,void *a,void *b,int role,int pos,int c,uint8_t d) {
    InterlockedIncrement(&g_inflight);
    bool human=!g_stopping && promise_human(type,manager);
    uint32_t id=fm24pro_promise_text_id(human,pos,FM24PRO_PROMISE_KIND_SUMMARY);
    if(id==FM24PRO_PROMISE_TEXT_LABEL && promise_localize(out,id,0)) {
        InterlockedDecrement(&g_inflight);return out;
    }
    fm24pro_promise_apply_position(human,pos,&type,&role);
    void *r=FN(0x3140b50,CareerSummary)(out,type,manager,a,b,role,pos,c,d);
    InterlockedDecrement(&g_inflight);return r;
}
static void *promise_target(void *out,uint16_t type,uint8_t a,PePtr manager,void *b,void *c,int role,int pos,int d) {
    InterlockedIncrement(&g_inflight);
    bool human=!g_stopping && promise_human(type,manager);
    uint32_t id=fm24pro_promise_text_id(human,pos,FM24PRO_PROMISE_KIND_TARGET);
    if(id==FM24PRO_PROMISE_TEXT_LABEL && promise_localize(out,id,0)) {
        InterlockedDecrement(&g_inflight);return out;
    }
    fm24pro_promise_apply_position(human,pos,&type,&role);
    void *r=FN(0x3142cf0,CareerTarget)(out,type,a,manager,b,c,role,pos,d);
    InterlockedDecrement(&g_inflight);return r;
}
static void *promise_status(void *out,uint16_t type,uint8_t a,uint8_t b,int c,int d,uint8_t grade,PePtr manager,
                            void *e,void *f,int role,int pos,int g) {
    InterlockedIncrement(&g_inflight);
    if(!g_stopping && fm24pro_promise_status_is_human(promise_human(type,manager)))
        type=24; /* 31452f7 is a status branch. Preserve MPsv and the other arguments. */
    void *r=FN(0x31451b0,CareerStatus)(out,type,a,b,c,d,grade,manager,e,f,role,pos,g);
    InterlockedDecrement(&g_inflight);return r;
}
