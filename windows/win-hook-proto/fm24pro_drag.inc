/* drgb is the SI "draggable" property (0x120b02b). It controls bit 8 of
 * widget+0x78 before the card ever receives drgs. Apply only to the copy. */
static bool ui_drag_editable(void *card) {
    uint32_t vt=g_ui_oop_kind==2?FM24_WIN_TACTIC_MATCH_VT_RVA:FM24_WIN_TACTIC_CLIENT_VT_RVA;
    if(g_ui_oop_kind==2 && !ui_mm_ready()) return false;
    if (g_ui_preview || !ui_oop_is_right_card_widget(card) || !is_readable(card,0x1d8) ||
        !ui_exact(g_ui_oop_tactic,vt) ||
        ui_pitch_tactic_raw(g_ui_right_pitch)!=g_ui_oop_tactic) return false;
    void *left=ui_pitch_tactic_raw(g_ui_left_pitch);
    return left && left!=g_ui_oop_tactic && ui_exact(left,vt) &&
           is_readable(left,0x4b2f) && !(rd_byte(AT(left,0x4b2d)) && rd_byte(AT(left,0x4b2e)));
}
static void ui_drag_prepare(void *card) {
    if (!ui_drag_editable(card)) return;
    unsigned slot=rd_byte(AT(card,0x1d2));
    if (slot>=UI_OOP_ENTRIES || !ui_person_idx_ok(ui_role_read_i32(AT(g_ui_oop_tactic,0x1398+4*slot)))) return;
    uint8_t flags=rd_byte(AT(card,0x79));
    if (!(flags&4)) ui_role_set_bool(card,TAG4("WMev"),true);
    if (!(flags&1)) ui_role_set_bool(card,TAG4("drgb"),true);
}
static bool ui_drag_route(void *card,uint32_t e,void *data,Fm24Ui1Handler orig,bool *out) {
    bool start=e==TAG4("drgs"), end=e==TAG4("drge"),drop=e==TAG4("dgdp");
    bool probe=e==TAG4("dgen") || e==TAG4("dgov");
    if (!start && !end && !drop && !probe && e!=TAG4("dgex")) return false;
    if (!g_ui_oop_tactic || !data) return false;
    bool right=ui_oop_is_right_card_widget(card);
    if(g_ui_preview && right) { *out=true; return true; }
    const UiFullValue *drag=ui_value(data,TAG4("drgr"));
    void *record=drag && FN(0x197df70,bool (*)(const void *))(drag)?
                 (void *)(uintptr_t)drag->storage[1]:NULL;
    void *source=ui_link(record,0x58);
    /* Never let a detached card edit the live tactic. */
    bool keeper_move=right && g_ui_oop_kind==2 && (probe || drop) &&
        ui_exact(source,FM24_WIN_CARD_VT_RVA) && ((si_widget_id(source)==1)!=(si_widget_id(card)==1));
    if (keeper_move || (!right && (probe || drop) && ui_oop_is_right_card_widget(source))) {
        if (probe) { UiFullValue v; ui_role_val_bool(&v,false); ui_put(data,TAG4("drIV"),&v); }
        *out=true;
        return true;
    }
    if (!right || !ui_drag_editable(card) || InterlockedCompareExchange(&g_ui_busy,1,0)!=0)
        return false;
    if (start) { g_ui_active_ip_mask=0; g_ui_active_oop_mask=si_widget_id(card); }
    /* 0xaddd90 and 0xade630 also test card-local read-only flags. Preserve
     * native roster checks, drag record construction and drop semantics. */
    uint8_t *flags=AT(card,0x1d6);
    uint8_t a=flags[0],b=flags[1];
    void *owner=g_ui_oop_tactic;
    flags[0]=flags[1]=0;
    *out=orig(card,e,data);
    if (owner==g_ui_oop_tactic && ui_oop_is_right_card_widget(card)) {
        flags[0]=a; flags[1]=b;
        if(drop && *out && g_ui_oop_kind==2) ui_mm_touch();
        if (drop || end) ui_oop_sync_table_from_cards();
        if (start || drop || end)
            ui_probe("FPORT drag event=%08x slot=%u flags=%u/%u drgb=%u drok=%u result=%u",
               e,rd_byte(AT(card,0x1d2)),a,b,rd_byte(AT(card,0x79))&1,
               start?ui_number(data,TAG4("drok")):0,*out);
    }
    InterlockedExchange(&g_ui_busy,0);
    return true;
}
