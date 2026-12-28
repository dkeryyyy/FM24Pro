/* FM24 builds nptt as anonymous cells, conditionally prepending nppt.
 * Bind explicit labels instead. The native formatter still resolves Nppf
 * (including custom and context-dependent formations) before translation. */
#include "fm24_staff_formations.h"

typedef bool (*StaffFormat)(void *, int, void **, void *, void **);

static int staff_property(void *entity, uint32_t key) {
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    bool found = METHOD(OverviewEntityProperty, entity, 0x20)(entity, key, &value);
    int result = found ? NATIVE(OverviewValueByte, 0x4320848)(&value) : -1;
    destroy_value(&value);
    return result;
}

static void staff_refresh(void *panel, const Value *object, const Value *context) {
    NATIVE(OverviewRefresh, 0x6ade58)(panel, object, context);
    void *box = find_descendant(panel, FOURCC('p','t','S','F'));
    if (!box) return;
    void *group = find_descendant(box, FOURCC('p','t','S','C'));
    void *style = find_descendant(box, FOURCC('n','p','T','s'));
    void *shape = find_descendant(box, FOURCC('N','p','p','f'));
    if (!group || !style || !shape) return;
    uint32_t ref = overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(panel, 0));
    void *person = ref ? NATIVE(FindPerson, 0x34c710c)(ref & 0x7fffff) : NULL;
    uint32_t uid = native_person_uid(person);
    void *entity = NULL;
    if (uid) overview_player_entity(fm_image + 0x391428, panel, &entity);
    if (!entity) {
        set_slot_hidden(box, true);
        return;
    }
    /* npTs is the skin property. 6AEB30 queries nppt for the optional
     * column. A manager without an assigned style still needs inference. */
    int native = staff_property(entity, FOURCC('n','p','p','t'));
    int job = staff_property(entity, FOURCC('P','c','j','o'));
    void *primary = NULL;
    /* 6B1EFC selector 24 -> 6B1F5C -> Nppf. Never read Npsf (30). */
    bool preferred = NATIVE(StaffFormat, 0x6b1efc)(panel, 24, &entity, NULL, &primary);
    METHOD(WidgetRefresh, entity, 0x40)(entity);
    const char *label = primary ? NATIVE(RoleStringChars, 0x42a4220)(&primary) : "";
    const StaffEntry *known = staff_lookup(uid);
    StaffEntry entry = known ? *known : staff_preferences(uid, label, NULL);
    if (primary) NATIVE(Fm24PhaseArchivePathDestroy, 0x42a2dd4)(&primary);
    PhasePtr a = known ? NULL : METHOD(PhaseUnary, person, 0x698)(person);
    uint8_t live[7] = {0};
    if (a) {
        static const uint8_t indices[] = {34, 35, 39, 38, 37, 36, 51};
        for (int i = 0; i < 7; ++i) live[i] = a[16 + indices[i]];
    }
    unsigned id = staff_style(&entry, a ? live : NULL, native);
    bool show = (native >= 0 || (job & 0xfe) == 0x10) && id < STAFF_STYLES;
    set_slot_hidden(box, !preferred && !show);
    set_slot_hidden(group, !show);
    overview_set_text(style, ROLE_TEXT, show ? staff_styles[id] : "");
    char text[256];
    snprintf(text, sizeof text, "有球：%s\n无球：%s",
             staff_shapes[entry.ids[0]].name, staff_shapes[entry.ids[1]].name);
    overview_set_text(shape, ROLE_TEXT, text);
    if (overview_debug) fprintf(stderr, "[FMPro] staff uid=%u source=%s primary=%u/%u Nppf=%d "
        "job=%d nppt=%d stored=%u style=%u visible=%d live=%u,%u,%u,%u,%u,%u,%u\n", uid,
        known ? "qfm" : "fallback", entry.ids[0], entry.ids[1], preferred, job, native, entry.style, id,
        show, live[0], live[1], live[2], live[3], live[4], live[5], live[6]);
}
