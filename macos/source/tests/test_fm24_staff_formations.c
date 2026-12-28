#include "../host/fm24/fm24_staff_formations.h"
#include "../host/fm24/fm27_formation_data.h"
#include <assert.h>

static void check(StaffEntry row, int a, int b, int c, int d) {
    assert(row.ids[0] == a && row.ids[1] == b && row.ids[2] == c && row.ids[3] == d);
}

int main(void) {
    assert(!staff_lookup(0) && !staff_lookup(UINT32_MAX));
    size_t length = sizeof staff_index / sizeof *staff_index;
    assert(length == 11363);
    assert(!staff_lookup(99999999) && !staff_lookup(2002070053)); /* generated in England */
    assert(staff_lookup(2000594416)); /* high permanent UID */
    unsigned stored = 0;
    for (size_t i = 0; i < length; ++i) {
        const StaffEntry *row = staff_index + i;
        assert(!i || row[-1].uid < row->uid);
        assert(staff_lookup(row->uid) == row);
        for (int j = 0; j < 4; ++j) assert(staff_valid(row->ids[j]));
        assert(row->style == STAFF_NO_STYLE || row->style < STAFF_STYLES);
        assert(staff_style(row, NULL, STAFF_NO_STYLE) < STAFF_STYLES);
        stored += row->style != STAFF_NO_STYLE;
    }
    assert(stored == 518 && STAFF_STYLES == 10);
    bool seen[70] = {0};
    for (size_t i = 0; i < sizeof fm27_formations / sizeof *fm27_formations; ++i) {
        const Fm27Formation *f = fm27_formations + i;
        assert(staff_valid(f->id) && !seen[f->id] && f->position[0] == 1);
        assert(memchr(staff_shapes[f->id].candidates, f->default_oop, 3));
        seen[f->id] = true;
    }
    for (unsigned i = 0; i < 70; ++i) assert(seen[i] == staff_valid(i));

    /* England person trailers, primary IP/OOP and secondary IP/OOP. */
    check(*staff_lookup(20178), 28, 22, 4, 22);    /* Ancelotti */
    check(*staff_lookup(1120), 4, 32, 29, 22);     /* Guardiola */
    check(*staff_lookup(811316), 63, 63, 35, 35);  /* Alonso */
    check(*staff_lookup(6701089), 29, 22, 4, 22);  /* Arteta */
    check(*staff_lookup(9318), 4, 4, 29, 33);      /* Klopp */
    check(*staff_lookup(601329), 29, 22, 4, 22);   /* Slot */
    check(*staff_lookup(884970), 29, 4, 4, 33);    /* Flick */
    check(*staff_lookup(1123), 4, 32, 35, 35);     /* Luis Enrique */
    check(*staff_lookup(707720), 28, 22, 64, 63);  /* Simeone */
    check(*staff_lookup(6441), 29, 22, 64, 64);    /* Simone Inzaghi */
    check(*staff_lookup(6701095), 29, 22, 65, 32); /* Motta */
    check(*staff_lookup(8152558), 29, 22, 28, 22);
    assert(staff_style(staff_lookup(9318), NULL, 4) == 0);
    assert(!staff_lookup(14394));
    StaffEntry ten_hag = staff_preferences(14394, "4-3-3 防中场 拉边", NULL);
    assert(ten_hag.ids[0] == 4 && ten_hag.ids[1] == 32);
    assert(staff_style(&ten_hag, (uint8_t[]){70,75,75,70,70,35,70}, 4) == 2);
    assert(staff_lookup(6701089)->style == 2);
    assert(!strcmp(staff_styles[staff_style(staff_lookup(2004987), NULL, 9)], "控制球权"));
    assert(staff_lookup(1120)->style == STAFF_NO_STYLE);
    assert(staff_style(staff_lookup(1120), NULL, 0) == 2);
    const uint8_t styles[] = {3,8,9,4,0,1,4};
    StaffEntry generated = staff_preferences(2010000000, NULL, NULL);
    assert(generated.style == STAFF_NO_STYLE);
    for (int i = 0; i < 7; ++i) {
        uint8_t ratings[7] = {0};
        ratings[i] = 100;
        assert(staff_style(&generated, ratings, 2) == styles[i]);
        assert(staff_style(&generated, ratings, 9) == styles[i]);
    }
    assert(staff_infer_style((uint8_t[]){100,100,10,10,5,5,5}) == 3);
    assert(staff_infer_style((uint8_t[]){100,80,80,80,10,80,60}) == 3);
    assert(staff_infer_style((uint8_t[]){100,80,80,80,10,80,90}) == 2);
    assert(staff_style(&generated, NULL, 6) == 6);
    assert(staff_style(&generated, NULL, STAFF_NO_STYLE) == STAFF_NO_STYLE);
    check(staff_preferences(1120, "4-4-2", ""), 4, 32, 29, 22);
    check(*staff_lookup(2004987), 29, 22, 35, 35);
    check(*staff_lookup(134509), 29, 22, 4, 22);
    assert(staff_primary(29) == 29 && staff_primary(30) == 4 && staff_primary(97) == 7);
    assert(staff_secondary(50) == 3 && staff_secondary(65) == 64 && staff_secondary(99) == 7);
    StaffRng r = {UINT64_C(0xb6e1c3826d4e1bd9), UINT64_C(0x80001c175b0461cf)};
    check(staff_generate(r, 1000001, 0, 0, false), 63, 35, 7, 22);
    check(staff_generate(r, 1000001, 0, 0, true), 63, 35, 7, 33);
    assert(staff_map("4-2-3-1 防​中场 攻​中场 拉​边") == 29);
    assert(staff_map("5-2-3 防中场 拉边") == 35);
    assert(staff_map("4-4-2") == 3 && staff_map("4-4-2 菱形") == 7);
    assert(!staff_map("—") && !staff_map(NULL));
    for (unsigned i = 2; i < 70; ++i)
        if (staff_valid(i)) assert(staff_map(staff_shapes[i].name) == i);
    unsigned different = 0;
    for (uint32_t uid = 2010000000; uid < 2010010000; ++uid) {
        StaffEntry a = staff_preferences(uid, NULL, NULL);
        StaffEntry b = staff_preferences(uid, "", "");
        assert(!memcmp(&a, &b, sizeof a));
        assert(a.ids[2] != 3);
        for (int k = 0; k <= 2; k += 2) {
            unsigned ip = a.ids[k], oop = a.ids[k+1];
            assert(staff_valid(ip) && staff_valid(oop) && staff_score(oop) <= staff_score(ip));
            assert(ip == oop || memchr(staff_shapes[ip].candidates, oop, 3));
        }
        b = staff_preferences(uid, "4-4-2", "4-3-3 防中场 拉边");
        assert(b.ids[0] == 3 && b.ids[2] == 4);
        b = staff_preferences(uid, "4-4-2", NULL);
        assert(b.ids[0] == 3 && b.ids[2] == 3);
        different += b.ids[1] != b.ids[3];
    }
    assert(different > 1000);
}
