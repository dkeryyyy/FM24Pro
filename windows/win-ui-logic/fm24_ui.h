#ifndef FM24_UI_H
#define FM24_UI_H
#include "fm24_ui_host.h"
typedef enum { UI_OK,UI_INVALID,UI_FAILED,UI_STALE,UI_EMPTY,UI_BUSY } UiResult;
typedef struct { uint32_t out,in; } UiSub; /* in=0 means sent off */
typedef struct {uint64_t rev;unsigned phase,source,target;uint32_t person;} UiDrag;
typedef struct {
    const Fm24UiHostVtable *host;
    UiControl root;
    bool busy;
    uint64_t rev;
    UiDrag drag;
    UiBinding menu;
    uint64_t menu_rev;
    const char *selected;
} Fm24Ui;
/* Initialize once on unbound storage. Public calls are synchronous.
 * Host supplies 24 unique FIELD masks per board, exactly 11 active including GK.
 * Sync after the IP snapshot changes: explicitly name each OOP departure/replacement.
 * No guessing from a spare slot. Drag preview never mutates either stored board.
 * Rebuild after half-time with ui_sync(ui,NULL,0). */
bool ui_init(Fm24Ui *,const Fm24UiHostVtable *,UiControl);
UiResult ui_sync(Fm24Ui *,const UiSub *,size_t);
UiResult ui_half_time(Fm24Ui *);
UiResult ui_drag_begin(Fm24Ui *,unsigned phase,unsigned source);
UiResult ui_drag_preview(Fm24Ui *,unsigned target);
UiResult ui_drag_commit(Fm24Ui *);
UiResult ui_drag_cancel(Fm24Ui *);
bool ui_xy(uint32_t mask,int *x,int *y);
/* Menu binds a specific person, phase, slot and formation context. Select by key.
 * Re-open after any external revision. A new binding clears the previous choice.
 * ui_profile has separate controls, normalized two-CB overview as in the baseline.
 * UI_EMPTY means a missing rating or invalidated binding was rendered blank. */
UiResult ui_menu(Fm24Ui *,UiBinding);
UiResult ui_choose(Fm24Ui *,UiBinding,const char *key);
UiResult ui_profile(Fm24Ui *,unsigned phase,uint32_t person,uint32_t mask);
#endif
