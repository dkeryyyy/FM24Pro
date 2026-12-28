/* win-full-port has its own serial, value-only revision timeline. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "../win-full-port/host/fm24/fm24_phase_engine.h"
#include "../win-full-port/host/fm24/fm24_phase_inmatch.h"

int main(void) {
    PeBoard b={.team=24,.career=17,.position={1,4,8,16,32,64,128,256,512,1024,2048}};
    PeSlot slots[11]={0};
    uint32_t before[11],left[11],out[11];
    for(int i=0;i<11;i++) {
        slots[i].player=100+i;
        slots[i].uid=left[i]=before[i]=b.uid[i?11-i:0]=100+i;
    }
    assert(!pe_validate_board(NULL,true));
    assert(publish_values(24,&b,NULL,true) && pe_bind(slots));
    assert(pe.right[0]==0 && pe.right[10]==1 && pe.right[5]==6);
    ImPairs pairs={0};
    left[5]=left[10]=0;
    assert(im_lineup(before,left,b.uid,out,&pairs) && !out[1] && !out[6]);
    memcpy(b.uid,out,sizeof out);
    memcpy(before,left,sizeof left);
    left[5]=205;
    assert(im_lineup(before,left,b.uid,out,&pairs) && out[6]==205 && !out[1]);
    memcpy(b.uid,out,sizeof out);
    pe_frontier=UINT32_MAX;
    assert(publish_values(24,&b,NULL,true) && pe_latest->from==UINT32_MAX && pe_latest->wait_xi);
    slots[5].uid=205;
    slots[10]=(PeSlot){0};
    slots[0].uid=101; slots[1].uid=100;
    pe_at_tick(&pe,21,slots);
    assert(pe_latest->wait_xi);
    slots[0].uid=100; slots[1].uid=101;
    pe_at_tick(&pe,22,slots);
    assert(!pe_latest->wait_xi && pe.revision==pe_latest && pe_bind(slots));
    assert(pe.right[0]==0 && pe.right[5]==6 && pe.right[10]==1);
    assert(publish_values(0,NULL,NULL,false) && !pe_latest && !pe_frontier);
    puts("PASS serial revision reset, saturation, keeper, split vacancies");
    return 0;
}
