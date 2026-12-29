/* win-full-port has its own serial, value-only revision timeline. */
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "../win-full-port/host/fm24/fm24_phase_engine.h"
#include "../win-full-port/host/fm24/fm24_phase_inmatch.h"

static void archives(void) {
    PeBoard first={.team=24,.career=17,.position={1,4,8,16,32,64,128,256,512,1024,2048}};
    PeSlot early[PE_XI]={0},late[PE_XI]={0};
    for(int i=0;i<PE_XI;i++) {
        first.uid[i]=early[i].player=early[i].uid=100+i;
        late[i].player=late[i].uid=100+i+(i>5?100:0);
    }
    PeBoard last=first;
    for(int i=6;i<PE_XI;i++) last.uid[i]=late[i].uid;
    last.uid[1]=late[4].uid;
    last.uid[4]=late[1].uid;
    Fm24TacticsRoleRecord row={.slot=5,.phase=1,.uid=late[1].uid};
    Fm24TacticsRoleStore roles={.rows=&row,.count=1};
    for(unsigned f=1;f<=PE_HISTORY+1;f++) {
        assert(publish_values(24,&first,NULL,false));
        assert(pe_bind_values(f,86,early));
        row.role_id=f;
        assert(publish_values(24,&last,&roles,true));
        if(f==PE_HISTORY+1) {
            assert(pe_bind_values(1,94,late) && pe.roles.rows[0].role_id==1);
            assert(pe_latest->wait_xi && pe_latest->from==87 && pe_frontier==86);
        }
        assert(pe_bind_values(f,87,late) && pe_bind_values(f,94,late));
        assert(pe.right[0]==0 && pe.right[1]==4 && pe.right[4]==1);
        assert(publish_values(24,&first,NULL,true) && pe_latest->wait_xi);
        assert(publish_values(0,NULL,NULL,false));
    }
    assert(publish_values(24,&first,NULL,false));
    assert(pe_bind_values(1,94,late) && pe.roles.rows[0].role_id==1);
    assert(pe_bind_values(1,51,early) && !pe.roles.count);
    assert(pe_bind_values(1,94,late) && pe.right[1]==4 && !pe_frontier);
    assert(!pe_bind_values(1,51,late) && !pe_frontier);
    pthread_mutex_lock(&pe_lock);
    PeFixture key={.career=17,.team=24,.opening=2};
    assert(!pe_find_history(&key));
    key.opening=1;
    assert(pe_find_history(&key) && !pe_find_history(&key)->latest->wait_xi);
    key.career++;
    assert(!pe_find_history(&key));
    pthread_mutex_unlock(&pe_lock);
    pe_dispose_histories();
    puts("PASS serial archive, LRU, pending draft, career isolation, read-only seek");
}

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
    assert(pe_bind_values(1,UINT32_MAX,slots));
    assert(publish_values(24,&b,NULL,true) && pe_latest->from==UINT32_MAX && pe_latest->wait_xi);
    slots[5].uid=205;
    slots[10]=(PeSlot){0};
    slots[0].uid=101; slots[1].uid=100;
    assert(!pe_bind_values(1,UINT32_MAX,slots));
    assert(pe_latest->wait_xi);
    slots[0].uid=100; slots[1].uid=101;
    assert(pe_bind_values(1,22,slots) && pe_latest->wait_xi && pe_latest->from==UINT32_MAX);
    assert(pe_bind_values(1,UINT32_MAX,slots) && !pe_latest->wait_xi && pe.revision==pe_latest);
    assert(pe.right[0]==0 && pe.right[5]==6 && pe.right[10]==1);
    assert(publish_values(0,NULL,NULL,false) && !pe_latest && !pe_frontier);
    pe_dispose_histories();
    archives();
    puts("PASS serial revision reset, saturation, keeper, split vacancies");
    return 0;
}
