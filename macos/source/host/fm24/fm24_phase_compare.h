#ifndef FMPRO_FM24_PHASE_COMPARE_H
#define FMPRO_FM24_PHASE_COMPARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The offsets and storage sizes are for the inspected FM24 arm64 executable. */
typedef struct { uint64_t storage[7]; } Fm24CompareEvent;
typedef struct { uint64_t storage[3]; } Fm24CompareRecord;
typedef struct { uint64_t storage[3]; } Fm24CompareList;
typedef struct { uint64_t storage[2]; } Fm24CompareProperty;

typedef Fm24CompareEvent *(*Fm24CompareEventInit)(Fm24CompareEvent *, uint32_t, uint32_t);
typedef void (*Fm24CompareEventDestroy)(Fm24CompareEvent *);
typedef bool (*Fm24CompareEventSend)(void *, Fm24CompareEvent *);
typedef bool (*Fm24CompareEventSendById)(void *, uint32_t, uint32_t);
typedef Fm24CompareRecord *(*Fm24CompareRecordInit)(Fm24CompareRecord *, uint32_t,
                                                  Fm24CompareProperty *);
typedef void (*Fm24CompareRecordDestroy)(Fm24CompareRecord *);
typedef Fm24CompareList *(*Fm24CompareListInit)(Fm24CompareList *);
typedef void (*Fm24CompareListAppend)(Fm24CompareList *, Fm24CompareProperty *);
typedef void (*Fm24CompareListDestroy)(Fm24CompareList *);
typedef Fm24CompareProperty *(*Fm24ComparePropertyInt)(Fm24CompareProperty *, int32_t);
typedef Fm24CompareProperty *(*Fm24ComparePropertyUInt)(Fm24CompareProperty *, uint32_t);
typedef Fm24CompareProperty *(*Fm24ComparePropertyUInt64)(Fm24CompareProperty *, uint64_t);
typedef Fm24CompareProperty *(*Fm24ComparePropertyBool)(Fm24CompareProperty *, bool);
typedef Fm24CompareProperty *(*Fm24ComparePropertyRecord)(Fm24CompareProperty *,
                                                        const Fm24CompareRecord *);
typedef Fm24CompareProperty *(*Fm24ComparePropertyList)(Fm24CompareProperty *, const Fm24CompareList *);
typedef void (*Fm24ComparePropertyDestroy)(Fm24CompareProperty *);
typedef void (*Fm24CompareEventSet)(Fm24CompareEvent *, uint32_t, Fm24CompareProperty *);

enum {
    FM24_COMPARE_SHOW = 0x65434f50,    /* eCOP */
    FM24_COMPARE_HIDE = 0x656e436f,    /* enCo */
    FM24_COMPARE_OBJECTS = 0x6f626a4c, /* objL */
    FM24_COMPARE_POSITION = 0x706f736e, /* posn */
    FM24_COMPARE_ROLE = 0x74617266,    /* tarf */
    FM24_COMPARE_SUBSTITUTES = 0x69536e69, /* iSni */
    FM24_COMPARE_REFERENCE = 0x64726566, /* dref */
    FM24_COMPARE_PERSON_TYPE = 0x01000000,
    FM24_COMPARE_INVALID_PERSON_INDEX = 0x007fffff,
};

/* Send from a live widget in the tactics overview on the game's UI thread. */
static inline bool fm24_phase_compare_show(uintptr_t image_base, void *widget,
                                          uint32_t source_person, uint32_t incumbent_person,
                                          uint32_t position_mask, uint64_t role_and_duty,
                                          bool include_substitutes) {
    if (!image_base || !widget || !position_mask || source_person == incumbent_person ||
        source_person >= FM24_COMPARE_INVALID_PERSON_INDEX ||
        incumbent_person >= FM24_COMPARE_INVALID_PERSON_INDEX) {
        return false;
    }

    const Fm24CompareEventInit init_event = (Fm24CompareEventInit)(image_base + 0x02b6e5f8);
    const Fm24CompareEventDestroy destroy_event = (Fm24CompareEventDestroy)(image_base + 0x04317348);
    const Fm24CompareEventSend send_event = (Fm24CompareEventSend)(image_base + 0x02b70b74);
    const Fm24CompareEventSet put_property = (Fm24CompareEventSet)(image_base + 0x04317874);
    const Fm24CompareRecordInit init_reference = (Fm24CompareRecordInit)(image_base + 0x04316b54);
    const Fm24CompareRecordDestroy destroy_record = (Fm24CompareRecordDestroy)(image_base + 0x043165f4);
    const Fm24CompareListInit init_list = (Fm24CompareListInit)(image_base + 0x0431d21c);
    const Fm24CompareListAppend append = (Fm24CompareListAppend)(image_base + 0x0431d808);
    const Fm24CompareListDestroy destroy_list = (Fm24CompareListDestroy)(image_base + 0x0431d2dc);
    const Fm24ComparePropertyInt make_int = (Fm24ComparePropertyInt)(image_base + 0x0431fbc4);
    const Fm24ComparePropertyUInt make_uint = (Fm24ComparePropertyUInt)(image_base + 0x0431fcc8);
    const Fm24ComparePropertyUInt64 make_uint64 = (Fm24ComparePropertyUInt64)(image_base + 0x0431fd2c);
    const Fm24ComparePropertyBool make_bool = (Fm24ComparePropertyBool)(image_base + 0x0431faf8);
    const Fm24ComparePropertyRecord make_record = (Fm24ComparePropertyRecord)(image_base + 0x04320270);
    const Fm24ComparePropertyList make_list = (Fm24ComparePropertyList)(image_base + 0x0431ff38);
    const Fm24ComparePropertyDestroy destroy_property = (Fm24ComparePropertyDestroy)(image_base + 0x0431f804);

    Fm24CompareEvent event;
    Fm24CompareList players;
    Fm24CompareProperty property;
    init_event(&event, FM24_COMPARE_SHOW, 0);
    init_list(&players);

    const uint32_t people[] = {source_person, incumbent_person};
    for (size_t index = 0; index < sizeof people / sizeof people[0]; ++index) {
        Fm24CompareRecord person;
        make_int(&property, (int32_t)(FM24_COMPARE_PERSON_TYPE | people[index]));
        init_reference(&person, FM24_COMPARE_REFERENCE, &property);
        destroy_property(&property);
        make_record(&property, &person);
        append(&players, &property);
        destroy_property(&property);
        destroy_record(&person);
    }

    make_list(&property, &players);
    put_property(&event, FM24_COMPARE_OBJECTS, &property);
    destroy_property(&property);
    destroy_list(&players);

    make_uint(&property, position_mask);
    put_property(&event, FM24_COMPARE_POSITION, &property);
    destroy_property(&property);
    make_uint64(&property, role_and_duty);
    put_property(&event, FM24_COMPARE_ROLE, &property);
    destroy_property(&property);
    make_bool(&property, include_substitutes);
    put_property(&event, FM24_COMPARE_SUBSTITUTES, &property);
    destroy_property(&property);

    const bool handled = send_event(widget, &event);
    destroy_event(&event);
    return handled;
}

static inline bool fm24_phase_compare_hide(uintptr_t image_base, void *widget) {
    if (!image_base || !widget) {
        return false;
    }
    const Fm24CompareEventSendById send_event = (Fm24CompareEventSendById)(image_base + 0x02b70c88);
    return send_event(widget, FM24_COMPARE_HIDE, 0);
}

#endif
