/* Launch-time adapter for FMPro's native tactics and player overview skin on FM24 24.4.2. */
#include "fm24_ai_tactics.h"
#include "fm24_phase_compare.h"
#include "fm24_phase_lineup.h"
#include "fm24_phase_save.h"
#include "fm27_role_catalog_data.h"

#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define FOURCC(a, b, c, d) \
    (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

enum {
    DRAG_START = FOURCC('d', 'r', 'g', 's'),
    DRAG_END = FOURCC('d', 'r', 'g', 'e'),
    ENTER = FOURCC('d', 'g', 'e', 'n'),
    HOVER = FOURCC('d', 'g', 'o', 'v'),
    EXIT = FOURCC('d', 'g', 'e', 'x'),
    DROP = FOURCC('d', 'g', 'd', 'p'),
    DRAG_TYPE = FOURCC('d', 'g', 'T', 'i'),
    RIGHT_TYPE = FOURCC('f', 'm', 'R', 'D'),
    LEFT_TYPE = FOURCC('t', 'a', 'c', 'p'),
    LEFT_PITCH = FOURCC('p', 'i', 't', 'c'),
    RIGHT_PITCH = FOURCC('f', 'm', 'p', 'O'),
    NATIVE_RIGHT_PITCH = FOURCC('f', 'm', 'P', '2'),
    TACTIC_PROPERTY = FOURCC('t', 'a', 'c', 't'),
    TACTIC_UPDATED = FOURCC('e', 't', 'u', 'p'),
    TACTIC_SLOT_ROLE = FOURCC('T', 'P', 'R', 'D'),
    OBJECT = FOURCC('o', 'b', 'j', 't'),
    DISPLAY_VALUE = FOURCC('v', 'a', 'l', 'u'),
    RATING_DIAL = FOURCC('p', 'r', 'd', 'F'),
    RATING_RANGE = FOURCC('P', 'C', 'r', 's'),
    RATING_POSITION = FOURCC('P', 'C', 'b', 'P'),
    SOURCE = FOURCC('d', 's', 'p', 'r'),
    SLOT = FOURCC('f', 'm', 'p', 'I'),
    MARKER = FOURCC('f', 'm', 'p', 'K'),
    SLOT_X = FOURCC('f', 'm', 'p', 'X'),
    SLOT_Y = FOURCC('f', 'm', 'p', 'Y'),
    HIDDEN = FOURCC('h', 'i', 'd', 'n'),
    PLAYER = FOURCC('i', 'n', 'd', 'x'),
    PERSON = FOURCC('P', 'e', 'r', 's'),
    RIGHT_PERSON = FOURCC('f', 'm', 'p', 'P'),
    TACTIC_SLOT = FOURCC('T', 's', 'I', 'x'),
    VALID = FOURCC('d', 'r', 'I', 'V'),
    START_ALLOWED = FOURCC('d', 'r', 'o', 'k'),
    NO_PLAYER = -1,
    SLOT_COUNT = FM24_PHASE_LINEUP_SLOTS,
    OVERVIEW_VTABLE = 0x4ffceb8,
    RIGHT_HANDLE_VTABLE = 0x5190d38,
    LEFT_CARD_VTABLE = 0x4ffc190,
    LEFT_PITCH_VTABLE = 0x4ff8b78,
    LEFT_PITCH_BASE_VTABLE = 0x4ff8e58,
    TACTIC_VTABLE = 0x4f55b28,
    MATCH_TACTIC_VTABLE = 0x4f565b8,
    MATCH_PANEL_VTABLE = 0x4f9c7a0,
    MATCH_CONTINUE_VTABLE = 0x4f914a0,
    ROLE_LABEL_VTABLE = 0x50af640,
    RATING_DIAL_VTABLE = 0x50a1728,
    RATING_DIAL_SET_PROPERTY = 0xfe3328,
    TACTIC_COUNT = 3,
};

typedef Fm24CompareProperty Value;
typedef bool (*WidgetEvent)(void *, uint32_t, Fm24CompareEvent *);
typedef bool (*WidgetProperty)(void *, uint32_t, const Value *);
typedef bool (*WidgetGetProperty)(void *, uint32_t, Value *);
typedef bool (*WidgetHidden)(void *, bool);
typedef void *(*WidgetFind)(void *, uint64_t, void *, const uintptr_t *, bool);
typedef void *(*WidgetParent)(void *);
typedef bool (*WidgetLinkResolve)(void *, void *, bool);
typedef Value *(*ValueDefault)(Value *);
typedef const Value *(*RecordGet)(const void *, uint32_t);
typedef bool (*RecordContains)(const void *, uint32_t);
typedef void (*RecordSet)(void *, uint32_t, Value *);
typedef const void *(*ValueRecord)(const Value *);
typedef bool (*ValueIsRecord)(const Value *);
typedef uint32_t (*ValueType)(const Value *);
typedef uint32_t (*ValueFourCC)(const Value *);
typedef int32_t (*ValueInt)(const Value *);
typedef int32_t (*StarterAt)(const void *, int32_t);
typedef void *(*FindPerson)(int32_t);
typedef void *(*PersonPlayer)(void *);
typedef void *(*PlayerKnowledge)(void *, const void *);
typedef float (*NativeRoleSuitability)(void *, void *, uint64_t, uint32_t);
typedef void (*NativeSuitabilityRange)(uint8_t *, float);
typedef Fm24CompareRecord *(*RecordInit)(Fm24CompareRecord *);
typedef void *(*GameAllocate)(size_t);
typedef void *(*TacticCopyConstruct)(void *, const void *);
typedef void (*TacticReference)(void *);
typedef Value *(*TacticValue)(Value *, void *const *);
typedef void (*TacticSetMode)(void *, bool, bool, bool);
typedef void (*TacticRemovePlayer)(void *, int32_t, bool);
typedef void (*TacticPlacePlayer)(void *, int32_t, int32_t, const void *, bool, bool);
typedef void (*TacticNotify)(void *, uint32_t);
typedef bool (*TacticPredicate)(void *);
typedef void *(*ActiveSaveContext)(void);
typedef void *(*ActiveFormation)(void *);
typedef const unsigned char *(*StarterPerson)(const void *, int32_t);
typedef void *(*FormationConstruct)(void *, const uint32_t *, bool);
typedef void (*FormationUnpack)(void *, const void *, bool, bool);
typedef void (*FormationReplace)(void *, const void *);
typedef void (*FormationDeleteRange)(void *, void *);
typedef bool (*TacticSlotProperty)(void *, int32_t, uint32_t, Value *);
typedef uint64_t (*ValueUInt64)(const Value *);
typedef void (*WidgetRefresh)(void *);
typedef void (*WidgetBoundRefresh)(void *, const Value *, const Value *);
typedef void *(*PitchCards)(void *, size_t);
typedef size_t (*WidgetChildCount)(void *);
typedef void *(*WidgetChildAt)(void *, size_t);
typedef void (*StarterObject)(const void *, int32_t, Value *, bool);
typedef bool (*PlayerProperty)(void *, const Value *, uint32_t, Value *, const Value *);

typedef struct {
    void *handle;
    int number;
    int32_t player;
    uint32_t position;
    uint32_t role_and_duty;
    int32_t x;
    int32_t y;
} RightSlot;

typedef struct {
    void *card;
    void *empty_label;
    void *empty_kit;
    void *rating;
    void *drop_kit;
} CardWidgets;

typedef struct {
    int32_t grade;
    int32_t familiarity;
} DialRating;

typedef struct {
    const void *card;
    const void *provider;
    const void *dial;
    int32_t player;
    uint32_t date;
    uint32_t position;
    uint64_t formation_role;
    uint64_t dial_role;
    uint64_t role_revision;
    DialRating rating;
} RightBadgeState;

typedef struct {
    void *overview;
    const void *target;
    const Fm27Role *role;
} DragComparison;

static uintptr_t fm_image;
static WidgetEvent original_label_event;
static WidgetEvent original_overview_event;
static WidgetEvent original_left_card_event;
static WidgetEvent original_left_pitch_event;
static WidgetEvent original_left_pitch_base_event;
static WidgetBoundRefresh original_card_refresh;
static TacticPredicate original_tactic_can_publish;
static TacticPredicate original_tactic_is_match;
static Fm24PhaseLineup lineups[TACTIC_COUNT];
static Fm24PhaseLineup *lineup;
static const void *lineup_team;
static const void *lineup_database;
static _Atomic bool updating_right;
static DragComparison comparison;
static void *drop_target_overview;
static void *right_tactic;
static const void *right_team;
static const void *right_database;
static const void *right_game;
static uint32_t right_generation;
static uint32_t right_team_id, right_slot;
static bool right_editable;
static _Atomic bool inmatch_active;
static bool inmatch_ready;
static bool inmatch_left_changed(const void *source);
typedef enum { IM_FAILED = -1, IM_UNCHANGED, IM_CHANGED } ImSync;
static ImSync inmatch_sync(void *source, bool initial);
static bool career_sync(void *source, bool initial);
static uint32_t career_left[FM24_PHASE_STARTERS];
static void inmatch_edit(void);
static void inmatch_clear(void);
static bool im_forget_break(void);
static void im_scan_pitch(void *pitch, const void *source);
static void career_kit(void *card, uint32_t uid);
static void inmatch_kit(void *card, int slot);
static void inmatch_card_updated(void *card);
static Fm24PhaseSave right_save;
static Fm24PhaseSave loaded_board;
static const unsigned char *loaded_board_game;
static uint32_t loaded_board_generation;
static _Atomic bool right_save_dirty;
static _Atomic bool right_save_has_state;
static pthread_mutex_t right_save_lock = PTHREAD_MUTEX_INITIALIZER;
static _Atomic bool right_save_queued;
static _Atomic uint64_t local_save_revision;
static uint64_t right_restore_revision;
static dispatch_once_t local_save_watch_once;
static char recent_save_file[PATH_MAX];
static struct stat recent_save_version;
static dispatch_source_t recent_save_file_source;
static bool recent_save_check_queued;
static RightBadgeState right_badges[FM24_PHASE_STARTERS];
static uint64_t right_role_revision;
static _Thread_local const void *refreshing_right_card;

static bool right_label_event(void *widget, uint32_t id, Fm24CompareEvent *event);
static bool right_native_card(const void *card);
static int32_t left_origin(void *overview, const void *record);
static void refresh_right_native_cards(void *pitch, bool refresh_model);
static DialRating tactics_right_rating(void *card, int32_t index, uint32_t position);
static void tactics_card_role(void *card);
static const Fm27Role *tactics_compare_target(void *overview, void *card);
static void tactics_roles_update_save(void);
static void refresh_tactics_role_cards(void *left, void *right);
static void tactics_roles_forget_pitch(void *pitch);
static void set_event_boolean(Fm24CompareEvent *event, uint32_t key, bool allowed);
static void watch_local_save(void);
static bool ti_overview_enter(void *overview, uint32_t id);
static void ti_overview_leave(void *overview, uint32_t id, bool factory_scope);
static void training_local_save_changed(void);
static void lock_primary_on_load(void);
static void engine_reset_board(void);
static void engine_load_board(void);
static bool lock_primary_owner(void *owner);
static void progression_save_loaded(void);
static void bind_ai_right(void *right, void *source);
static const Fm27PositionRole *ai_right_roles[FM24_AI_STARTERS];

#ifndef NATIVE
#define NATIVE(type, offset) ((type)(fm_image + (offset)))
#endif
#define METHOD(type, widget, offset) ((type)(*(const uintptr_t **)(widget))[(offset) / 8])

_Static_assert(FM24_AI_STARTERS == FM24_PHASE_STARTERS, "FM24 starting XI");
_Static_assert(FM24_AI_INVALID_PERSON_INDEX == FM24_COMPARE_INVALID_PERSON_INDEX, "FM24 person index");

static const Value *record_property(const void *record, uint32_t key) {
    return record && NATIVE(RecordContains, 0x4317cc4)(record, key)
        ? NATIVE(RecordGet, 0x4317d70)(record, key) : NULL;
}

static uint32_t property_tag(const Value *value) {
    return value ? NATIVE(ValueFourCC, 0x432090c)(value) : 0;
}

static int32_t property_integer(const Value *value) {
    return value ? NATIVE(ValueInt, 0x43208e8)(value) : NO_PLAYER;
}

static const void *property_record(const Value *value) {
    return value && NATIVE(ValueIsRecord, 0x4320d2c)(value)
        ? NATIVE(ValueRecord, 0x43209f8)(value) : NULL;
}

static void destroy_value(Value *value) {
    NATIVE(Fm24ComparePropertyDestroy, 0x431f804)(value);
}

static int32_t widget_integer(void *widget, uint32_t key) {
    Value value;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    const bool found = METHOD(WidgetGetProperty, widget, 0x88)(widget, key, &value);
    const int32_t number = found ? property_integer(&value) : NO_PLAYER;
    destroy_value(&value);
    return number;
}

static bool slot_number(int32_t number) {
    return number > 0 && number <= SLOT_COUNT;
}

static bool person_index(int32_t person) {
    return person >= 0 && person < FM24_COMPARE_INVALID_PERSON_INDEX;
}

static RightSlot read_slot(void *widget) {
    RightSlot slot = { .player = NO_PLAYER };
    if (!widget || *(const uintptr_t *)widget != fm_image + RIGHT_HANDLE_VTABLE) {
        return slot;
    }
    Value payload;
    NATIVE(ValueDefault, 0x431f7d4)(&payload);
    if (METHOD(WidgetGetProperty, widget, 0x88)(widget, SOURCE, &payload)) {
        const void *record = property_record(&payload);
        if (record && property_tag(record_property(record, MARKER)) == RIGHT_TYPE) {
            slot.number = property_integer(record_property(record, SLOT));
            const int32_t position = property_integer(record_property(record, FOURCC('o','p','n','s')));
            const int32_t role_and_duty = property_integer(record_property(record, FM24_COMPARE_ROLE));
            if (slot_number(slot.number) && position > 0 && role_and_duty > 0) {
                slot.handle = widget;
                slot.player = widget_integer(widget, PLAYER);
                slot.position = (uint32_t)position;
                slot.role_and_duty = (uint32_t)role_and_duty;
                slot.x = property_integer(record_property(record, SLOT_X));
                slot.y = property_integer(record_property(record, SLOT_Y));
            }
        }
    }
    destroy_value(&payload);
    return slot;
}

static uint32_t widget_id(void *widget) {
    // Native descendant matching compares the second FourCC at widget +0x5c.
    uint32_t id;
    memcpy(&id, (const unsigned char *)widget + 0x5c, sizeof id);
    return id;
}

static void *widget_parent(void *widget) {
    return widget ? NATIVE(WidgetParent, 0x2ebc10c)(widget) : NULL;
}

static void *find_descendant(void *container, uint32_t id) {
    if (!container) {
        return NULL;
    }
    const uintptr_t matcher[2] = {fm_image + 0x51a18e0, 0};
    void *found = METHOD(WidgetFind, container, 0xe8)(container, (uint64_t)id << 32, NULL, matcher, true);
    return found && widget_id(found) == id ? found : NULL;
}

static void *right_pitch(void *handle) {
    void *pitch = widget_parent(widget_parent(handle));
    return pitch && widget_id(pitch) == RIGHT_PITCH ? pitch : NULL;
}

static uint32_t slot_id(char kind, int number) {
    return FOURCC('f', kind, '0' + number / 10, '0' + number % 10);
}

static void *slot_widget(void *handle, char kind, int number) {
    void *pitch = right_pitch(handle);
    return pitch ? find_descendant(pitch, slot_id(kind, number)) : NULL;
}

static CardWidgets card_widgets(RightSlot slot) {
    void *container = widget_parent(slot.handle);
    return (CardWidgets){
        .card = find_descendant(container, slot_id('c', slot.number)),
        .empty_label = find_descendant(container, slot_id('e', slot.number)),
        .empty_kit = find_descendant(container, slot_id('i', slot.number)),
        .rating = find_descendant(container, slot_id('v', slot.number)),
        .drop_kit = find_descendant(container, slot_id('p', slot.number)),
    };
}

static bool card_ready(CardWidgets card) {
    return card.card && card.empty_label && card.empty_kit;
}

static void set_integer(void *widget, uint32_t key, int32_t number) {
    Value value;
    NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, number);
    METHOD(WidgetProperty, widget, 0x80)(widget, key, &value);
    destroy_value(&value);
}

static void set_hidden(void *widget, bool hidden) {
    Value value;
    NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, hidden);
    METHOD(WidgetProperty, widget, 0x80)(widget, HIDDEN, &value);
    destroy_value(&value);
}

static void set_slot_hidden(void *widget, bool hidden) {
    if (NATIVE(WidgetHidden, 0x2ec1ec4)(widget, false) != hidden) {
        set_hidden(widget, hidden);
    }
}

static bool native_rating_dial(const void *dial) {
    return dial && *(const uintptr_t *)dial == fm_image + RATING_DIAL_VTABLE;
}

static void set_rating_dial(void *dial, uint32_t position, uint64_t role, DialRating rating) {
    if (rating.grade < 0) {
        set_slot_hidden(dial, true);
        return;
    }
    // 0x1049bd0 decodes PCrs into the displayed bounds. The derived setter
    // at 0xfe3328 stores the position and native role used by the tooltip.
    const unsigned char *data = dial;
    uint32_t current_position;
    uint64_t current_role;
    memcpy(&current_position, data + 0x228, sizeof current_position);
    memcpy(&current_role, data + 0x220, sizeof current_role);
    if (data[0x218] == rating.grade && data[0x219] == rating.grade &&
        current_position == position && current_role == role) {
        const void *current = property_record((const Value *)(data + 0x230));
        if (rating.familiarity < 0 ||
            property_integer(record_property(current, RATING_POSITION)) == rating.familiarity) {
            set_slot_hidden(dial, false);
            return;
        }
    }
    Fm24CompareRecord packet;
    Value value;
    NATIVE(RecordInit, 0x4316534)(&packet);
    // The dial accepts an integer PCrs for a native range with equal bounds.
    NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, rating.grade);
    NATIVE(RecordSet, 0x4317874)(&packet, RATING_RANGE, &value);
    destroy_value(&value);
    if (rating.familiarity >= 0) {
        NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, rating.familiarity);
        NATIVE(RecordSet, 0x4317874)(&packet, RATING_POSITION, &value);
        destroy_value(&value);
    }
    NATIVE(Fm24ComparePropertyUInt, 0x431fcc8)(&value, position);
    NATIVE(RecordSet, 0x4317874)(&packet, FM24_COMPARE_POSITION, &value);
    destroy_value(&value);
    NATIVE(Fm24ComparePropertyUInt64, 0x431fd2c)(&value, role);
    NATIVE(RecordSet, 0x4317874)(&packet, FM24_COMPARE_ROLE, &value);
    destroy_value(&value);
    NATIVE(Fm24ComparePropertyRecord, 0x4320270)(&value, &packet);
    NATIVE(WidgetProperty, RATING_DIAL_SET_PROPERTY)(dial, DISPLAY_VALUE, &value);
    destroy_value(&value);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&packet);
    set_slot_hidden(dial, false);
}

static void display_rating(void *dial, const void *team, int32_t index,
                           uint32_t position, uint64_t role) {
    if (!native_rating_dial(dial)) {
        return;
    }
    void *person = person_index(index) && team && position
        ? NATIVE(FindPerson, 0x34c710c)(index) : NULL;
    void *player = person ? METHOD(PersonPlayer, person, 0x6a8)(person) : NULL;
    void *knowledge = player ? NATIVE(PlayerKnowledge, 0x329257c)(player, team) : NULL;
    int32_t rating = -1;
    if (knowledge) {
        const float score = NATIVE(NativeRoleSuitability, 0x382a134)(
            knowledge, player, role, position);
        uint8_t range[2];
        NATIVE(NativeSuitabilityRange, 0x382a288)(range, score);
        rating = range[1];
    }
    set_rating_dial(dial, position, role, (DialRating){.grade = rating, .familiarity = -1});
}

static void display_player(RightSlot slot, CardWidgets card, int32_t person) {
    const bool assigned = person_index(person);
    // The native viewer skips kit and status refreshes while the card is hidden.
    set_hidden(card.card, !assigned);
    if (assigned) {
        set_integer(card.card, FOURCC('s', 't', 'P', 'l'), person);
    }
    display_rating(card.rating, lineup_team, person, slot.position, slot.role_and_duty);
    set_integer(slot.handle, PLAYER, person);
}

static void *overview_for(void *widget) {
    for (void *parent = widget; parent; parent = widget_parent(parent)) {
        if (*(const uintptr_t *)parent == fm_image + OVERVIEW_VTABLE) {
            return parent;
        }
    }
    return NULL;
}

static void *live_left_pitch(void *overview) {
    void *left = find_descendant(overview, LEFT_PITCH);
    if (!left) {
        return NULL;
    }
    const uintptr_t vtable = *(const uintptr_t *)left;
    return vtable == fm_image + LEFT_PITCH_VTABLE || vtable == fm_image + LEFT_PITCH_BASE_VTABLE
        ? left : NULL;
}

static bool native_tactics_pitch(void *pitch) {
    return pitch && (*(const uintptr_t *)pitch == fm_image + LEFT_PITCH_VTABLE ||
                     *(const uintptr_t *)pitch == fm_image + LEFT_PITCH_BASE_VTABLE);
}

static void *pitch_tactic(const void *pitch) {
    void *owner;
    memcpy(&owner, (const unsigned char *)pitch + 0x610, sizeof owner);
    return owner;
}

static bool match_owner(const void *owner) {
    return owner && *(const uintptr_t *)owner == fm_image + MATCH_TACTIC_VTABLE;
}

/* A match keeps the starting XI in roster rows 0..10 even after a
 * substitution. Follow the stock card mapper (277958 -> 4431710) before
 * reading a person. The detached CLIENT_TACTIC is indexed by shape. */
static int32_t roster_index(const void *owner, int32_t slot) {
    if (!owner || (unsigned)slot >= FM24_PHASE_STARTERS) return -1;
    if (!match_owner(owner)) return slot;
    int32_t row = NATIVE(StarterAt, 0x277958)(owner, slot);
    return (unsigned)row < 26 ? row : -1; /* 4431710 scans rows 0..25 */
}

static int32_t native_starter(const void *owner, int32_t slot) {
    int32_t row = roster_index(owner, slot);
    return row < 0 ? -1 :
        NATIVE(StarterAt, 0x20c8d70)((const unsigned char *)owner + 0x360, row);
}

static void remove_native_starter(void *owner, int32_t index) {
    NATIVE(TacticRemovePlayer, 0x4453370)((unsigned char *)owner + 0x368, index, false);
}

static void notify_native_lineup(void *owner) {
    NATIVE(TacticNotify, 0x2b7a680)(owner, TACTIC_UPDATED);
}

static void *native_formation(void *owner) {
    return NATIVE(ActiveFormation, 0x20c6ef4)((unsigned char *)owner + 0x360);
}

typedef unsigned char *PhasePtr;
typedef void *(*PhaseUnary)(void *);

static PhasePtr phase_ptr(const void *object, size_t at) {
    PhasePtr ptr = NULL;
    if (object) memcpy(&ptr, (const uint8_t *)object + at, sizeof ptr);
    return ptr;
}

static uint32_t phase_u32(const void *object, size_t at) {
    uint32_t v = 0;
    if (object) memcpy(&v, (const uint8_t *)object + at, sizeof v);
    return v;
}

static bool phase_read_object(const void *object, void *copy, size_t size) {
    uintptr_t address = (uintptr_t)object;
    mach_vm_size_t got = 0;
    return address >= 0x10000 && !(address & 7) && address <= UINTPTR_MAX - size &&
           mach_vm_read_overwrite(mach_task_self(), address, size, (uintptr_t)copy, &got) == KERN_SUCCESS &&
           got == size;
}

static uint32_t native_person_uid(const unsigned char *person) {
    return phase_u32(person, 0xc);
}

static uint32_t native_player_uid(const void *owner, int32_t index) {
    int32_t row = roster_index(owner, index);
    if (row < 0) return 0;
    const unsigned char *tactic = (const unsigned char *)owner + 0x360;
    if (!person_index(NATIVE(StarterAt, 0x20c8d70)(tactic, row))) return 0;
    const unsigned char *person = NATIVE(StarterPerson, 0x20c6d64)(tactic, row);
    return person ? native_person_uid(person) : 0;
}

static bool human_team(const void *team) {
    // db::TEAM's control flags are set by +0x3a87cf0. The stock scoreline
    // tests bit 0 at +0x6b58d0/+0x6b58e4 for the human-controlled label.
    return (((const unsigned char *)team)[0x2e] & 1) != 0;
}

static const unsigned char *native_game(void) {
    return *(const unsigned char *const *)(fm_image + 0x52a2e08);
}

static uint32_t native_game_generation(const unsigned char *game) {
    uint32_t generation = 0;
    if (game) {
        memcpy(&generation, game + 0xa0, sizeof generation);
    }
    return generation;
}

static bool local_save_path(const char *path) {
    const size_t length = strlen(path);
    return length >= 4 && path[0] == '/' &&
        strcasecmp(path + length - 3, ".fm") == 0 && access(path, R_OK) == 0;
}

static bool read_local_save_path(char output[PATH_MAX]) {
    const unsigned char *context = NATIVE(ActiveSaveContext, 0x3490054)();
    const unsigned char *path = context ? *(const unsigned char *const *)(context + 0x20) : NULL;
    if (!context) {
        return false;
    }
    const char *name = path ? (const char *)path + sizeof(uint32_t) : "";
    if (local_save_path(name) && strlen(name) < PATH_MAX) {
        strcpy(output, name);
    } else {
        // Some local loads keep a virtual filesystem path in the manager
        // context. FM24 separately publishes the actual path for Recent Save.
        if (!fm24_phase_recent_save(output) || !local_save_path(output)) {
            return false;
        }
        const char *recent_name = strrchr(output, '/') + 1;
        const char *virtual_name = strrchr(name, '/');
        virtual_name = virtual_name ? virtual_name + 1 : name;
        const size_t recent_length = strlen(recent_name);
        const size_t virtual_length = strlen(virtual_name);
        if (!virtual_length ||
            (strcasecmp(virtual_name, recent_name) != 0 &&
             !(virtual_length + 3 == recent_length &&
               strncasecmp(virtual_name, recent_name, virtual_length) == 0))) {
            return false;
        }
    }
    return true;
}

static bool resolve_local_save_path(char output[PATH_MAX]) {
    watch_local_save();
    return read_local_save_path(output);
}

static bool active_save(Fm24PhaseSave *save) {
    const unsigned char *game = native_game();
    if (!game || game != right_game || native_game_generation(game) != right_generation ||
        *(const void *const *)(fm_image + 0x5302518) != right_database ||
        !resolve_local_save_path(save->path)) {
        return false;
    }
    memcpy(&save->career, game + 0x90, sizeof save->career);
    save->team = right_team_id;
    save->slot = right_slot;
    return true;
}

static void engine_right_board(void);
static bool engine_active(void);
static void engine_carry_roles(const char *source, const char *dest);

static void save_right_tactic_locked(void) {
    if (updating_right || inmatch_active) return;
    if (!right_tactic || !right_editable || !right_save_has_state) {
        const unsigned char *game = native_game();
        char path[PATH_MAX];
        if (loaded_board.path[0] && game == loaded_board_game &&
            native_game_generation(game) == loaded_board_generation &&
            phase_u32(game, 0x90) == loaded_board.career &&
            resolve_local_save_path(path)) {
            if (!fm24_phase_carry_board(&loaded_board, path))
                fputs("[FMPro] Could not carry off-ball tactic to new save\n", stderr);
            engine_carry_roles(loaded_board.path, path);
        }
        return;
    }
    Fm24PhaseSave current;
    if (!active_save(&current)) {
        return;
    }
    if (strcmp(right_save.path, current.path) == 0 && !right_save_dirty) {
        return;
    }
    void *formation = native_formation(right_tactic);
    if (!formation) {
        return;
    }
    const bool dirty = atomic_exchange(&right_save_dirty, false);
    uint32_t players[FM24_PHASE_STARTERS];
    for (int32_t index = 0; index < FM24_PHASE_STARTERS; ++index) {
        players[index] = native_player_uid(right_tactic, index);
    }
    const bool saved = fm24_phase_save_file(fm_image, &current, formation, players, true);
    if (saved) {
        right_save = current;
        if (!current.slot && engine_active()) {
            loaded_board = current;
            loaded_board_game = native_game();
            loaded_board_generation = native_game_generation(loaded_board_game);
        }
        fputs("[FMPro] Saved off-ball tactic\n", stderr);
    } else if (dirty) {
        right_save_dirty = true;
        fputs("[FMPro] Could not save off-ball tactic\n", stderr);
    }
}

static void save_right_tactic(void) {
    pthread_mutex_lock(&right_save_lock);
    save_right_tactic_locked();
    pthread_mutex_unlock(&right_save_lock);
}

static void flush_right_tactic(void *context) {
    (void)context;
    atomic_store(&right_save_queued, false);
    if (right_save_dirty) {
        save_right_tactic();
    }
}

static void right_tactic_changed(void) {
    if (!right_editable || updating_right) {
        return;
    }
    if (inmatch_active) {
        inmatch_edit();
        return;
    }
    right_save_has_state = true;
    engine_right_board();
    right_save_dirty = true;
    if (!atomic_exchange(&right_save_queued, true)) {
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 50 * NSEC_PER_MSEC),
                         dispatch_get_main_queue(), NULL, flush_right_tactic);
    }
}

static void recent_save_close(void *context) {
    close((int)(intptr_t)context);
}

static void recent_save_changed(void *context);

static dispatch_source_t recent_save_watch(const char *path, unsigned long mask) {
    const int fd = open(path, O_EVTONLY | O_CLOEXEC);
    if (fd < 0) {
        return NULL;
    }
    dispatch_source_t source = dispatch_source_create(DISPATCH_SOURCE_TYPE_VNODE,
        (uintptr_t)fd, mask, dispatch_get_main_queue());
    if (!source) {
        close(fd);
        return NULL;
    }
    dispatch_set_context(source, (void *)(intptr_t)fd);
    dispatch_source_set_cancel_handler_f(source, recent_save_close);
    dispatch_source_set_event_handler_f(source, recent_save_changed);
    dispatch_resume(source);
    return source;
}

static void recent_save_check(void *context) {
    (void)context;
    recent_save_check_queued = false;
    struct stat version;
    if (stat(recent_save_file, &version) != 0) {
        return;
    }
    const bool replaced = version.st_dev != recent_save_version.st_dev ||
                          version.st_ino != recent_save_version.st_ino;
    if (replaced || !recent_save_file_source) {
        if (recent_save_file_source) {
            dispatch_source_cancel(recent_save_file_source);
            dispatch_release(recent_save_file_source);
        }
        recent_save_file_source = recent_save_watch(recent_save_file,
            DISPATCH_VNODE_WRITE | DISPATCH_VNODE_RENAME | DISPATCH_VNODE_DELETE);
    }
    const bool changed = replaced || version.st_size != recent_save_version.st_size ||
        version.st_mtimespec.tv_sec != recent_save_version.st_mtimespec.tv_sec ||
        version.st_mtimespec.tv_nsec != recent_save_version.st_mtimespec.tv_nsec;
    recent_save_version = version;
    if (changed) {
        atomic_fetch_add(&local_save_revision, 1);
        save_right_tactic();
        if (!inmatch_active) training_local_save_changed();
    }
}

static void recent_save_changed(void *context) {
    (void)context;
    if (!recent_save_check_queued) {
        recent_save_check_queued = true;
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC),
                         dispatch_get_main_queue(), NULL, recent_save_check);
    }
}

static void install_local_save_watch(void *context) {
    (void)context;
    char directory[PATH_MAX];
    if (!fm24_phase_preferences_path(directory)) {
        return;
    }
    const int length = snprintf(recent_save_file, sizeof recent_save_file, "%s/%s",
                                directory, fm24_phase_recent_save_name);
    if (length < 0 || (size_t)length >= sizeof recent_save_file) {
        return;
    }
    // Watch the directory for atomic replacement and the file for in-place writes.
    stat(recent_save_file, &recent_save_version);
    recent_save_file_source = recent_save_watch(recent_save_file,
        DISPATCH_VNODE_WRITE | DISPATCH_VNODE_RENAME | DISPATCH_VNODE_DELETE);
    recent_save_watch(directory, DISPATCH_VNODE_WRITE);
}

static void watch_local_save(void) {
    dispatch_once_f(&local_save_watch_once, NULL, install_local_save_watch);
}

static void destroy_native_formation(unsigned char *formation) {
    for (size_t offset = 0x460; offset <= 0x478; offset += sizeof(void *)) {
        NATIVE(Fm24PhaseArchivePathDestroy, 0x42a2dd4)((void **)(formation + offset));
    }
    NATIVE(FormationDeleteRange, 0xcb420)(formation + 0x440, *(void **)(formation + 0x448));
    NATIVE(FormationDeleteRange, 0xcb488)(formation + 0x428, *(void **)(formation + 0x430));
    NATIVE(TacticReference, 0xcb564)(formation + 0x30);
    NATIVE(Fm24PhaseArchivePathDestroy, 0x42a2dd4)((void **)(formation + 0x20));
}

/* A legacy file has no slot key. Only accept it for slot zero, with
 * the same career, team and starting XI, and never over a keyed file. */
static bool load_off_ball(const Fm24PhaseSave *save, void *formation, uint32_t players[11],
                          const uint32_t xi[11]) {
    if (fm24_phase_save_file(fm_image, save, formation, players, false)) return true;
    return fm24_phase_archive_file(fm_image, save, formation, players, false, xi);
}

static bool restore_right_tactic(void *copy, const void *source) {
    if (!active_save(&right_save)) {
        return false;
    }
    uint32_t players[FM24_PHASE_STARTERS];
    // As in the native load path, decode into a temporary TACTIC before
    // replacing the live shape. A failed decode leaves the clone intact.
    _Alignas(16) unsigned char formation[0x488];
    const uint32_t default_shape = 0x218;
    NATIVE(FormationConstruct, 0xcb360)(formation, &default_shape, true);
    uint32_t xi[FM24_PHASE_STARTERS];
    for (int i = 0; i < FM24_PHASE_STARTERS; ++i) xi[i] = native_player_uid(source, i);
    const bool loaded = load_off_ball(&right_save, formation, players, xi);
    if (loaded) {
        NATIVE(FormationReplace, 0x20c6f1c)((unsigned char *)copy + 0x360, formation);
    }
    destroy_native_formation(formation);
    if (!loaded) {
        return false;
    }
    for (int32_t index = 0; index < FM24_PHASE_STARTERS; ++index) {
        if (!players[index]) {
            continue;
        }
        for (int32_t starter = 0; starter < FM24_PHASE_STARTERS; ++starter) {
            if (native_player_uid(source, starter) == players[index]) {
                const int32_t player = native_starter(source, starter);
                METHOD(TacticPlacePlayer, copy, 0x120)(
                    copy, index, player, right_team, false, true);
                break;
            }
        }
    }
    fputs("[FMPro] Restored off-ball tactic\n", stderr);
    return true;
}

static bool tactic_can_publish(void *owner) {
    if (owner == right_tactic) {
        // The native model has already applied the change when it tries
        // to publish. Coalesce this with the pitch's update notification.
        right_tactic_changed();
        return false;
    }
    return original_tactic_can_publish(owner);
}

static bool tactic_is_match(void *owner) {
    // The tail of the stock assignment handler also writes the active team
    // selection. Take its existing early exit for the off-ball owner only.
    const uintptr_t caller = (uintptr_t)__builtin_return_address(0) - fm_image;
    if (owner == right_tactic && caller == 0x27eb24) {
        return true;
    }
    return original_tactic_is_match(owner);
}

static bool career_left_changed(const void *source) {
    for (int i = 0; i < FM24_PHASE_STARTERS; ++i)
        if (native_player_uid(source, i) != career_left[i]) return true;
    return false;
}

static bool bind_native_right(void *overview, bool starters_changed) {
    if (!overview) {
        return false;
    }
    if (updating_right || refreshing_right_card) {
        return true;
    }
    void *right = find_descendant(overview, NATIVE_RIGHT_PITCH);
    if (!native_tactics_pitch(right)) {
        return false;
    }
    void *left = live_left_pitch(overview);
    if (!left) {
        return true;
    }
    unsigned char *source = pitch_tactic(left);
    if (!source || source == right_tactic) {
        return true;
    }
    const void *team;
    const void *database;
    memcpy(&team, source + 0x4a88, sizeof team);
    memcpy(&database, (const void *)(fm_image + 0x5302518), sizeof database);
    unsigned char team_header[0x30];
    if (!database || !phase_read_object(team, team_header, sizeof team_header)) {
        return true;
    }

    const unsigned char *game = native_game();
    const uint32_t generation = native_game_generation(game);
    const bool editable = human_team(team_header);
    const bool match = match_owner(source);
    if (match && (!editable || !inmatch_ready)) return true;
    if (!match && widget_id(overview) == FOURCC('t','a','c','c') &&
        match_owner(phase_ptr(overview, 0x160))) return true;
    if (inmatch_active && !match && *(const uintptr_t *)source != fm_image + TACTIC_VTABLE)
        return true;
    if (editable && !match && source[0x1380]) lock_primary_owner(source);
    const uint32_t selected_slot = match ? 0 : source[0x1380];
    const bool context_changed = match != inmatch_active || right_slot != selected_slot ||
        right_team != team || right_database != database || right_game != game ||
        right_generation != generation || right_editable != editable;
    const uint64_t save_revision = atomic_load(&local_save_revision);
    const bool restore_pending = !match && editable && !right_save_has_state &&
                                 right_restore_revision != save_revision;
    if (match && !context_changed) im_scan_pitch(left, source);
    if (editable && !context_changed && right_tactic && pitch_tactic(right) == right_tactic &&
        !starters_changed && !restore_pending &&
        !(match ? inmatch_left_changed(source) : career_left_changed(source))) {
        refresh_tactics_role_cards(left, right);
        refresh_right_native_cards(right, false);
        return true;
    }
    if (!match && context_changed && right_editable && right_save_dirty) {
        save_right_tactic();
    }
    // A queued save can hold the detached model while a new UI context is binding.
    pthread_mutex_lock(&right_save_lock);
    updating_right = true;
    pthread_mutex_unlock(&right_save_lock);
    if (context_changed) {
        /* A prior controller teardown may already have cleared inmatch_active. */
        bool left_break = !match && editable && im_forget_break();
        if (!match && (inmatch_active || left_break)) {
            engine_reset_board();
            engine_load_board();
        } else if (inmatch_active) {
            inmatch_clear();
        }
        inmatch_active = match;
        if (right_tactic) {
            METHOD(TacticReference, right_tactic, 0x40)(right_tactic);
            right_tactic = NULL;
        }
        right_slot = selected_slot;
        right_team = team;
        right_database = database;
        right_game = game;
        right_generation = generation;
        right_editable = editable;
        // db::TEAM + 8 is the team database index (lookup +0x350f908).
        right_team_id = phase_u32(team_header, 8);
        right_save = (Fm24PhaseSave){0};
        right_save_has_state = false;
        right_save_dirty = false;
        memset(right_badges, 0, sizeof right_badges);
    }
    if (!editable) {
        // AI previews never enter the editable lineup, save or publish paths.
        bind_ai_right(right, source);
        updating_right = false;
        return true;
    }
    const bool initial = !right_tactic;
    if (!right_tactic) {
        // The native copy constructor duplicates the formation, assignments,
        // and event source. Keep this instance across left tactic changes.
        unsigned char *copy = NATIVE(GameAllocate, 0x495999c)(0x4b10);
        if (!copy) {
            updating_right = false;
            return true;
        }
        NATIVE(TacticCopyConstruct, 0x2690e8)(copy, source);
        METHOD(TacticReference, copy, 0x38)(copy);
        right_tactic = copy;
        METHOD(TacticSetMode, copy, 0xb8)(copy, true, true, false);
        // Native player assignment has its own publication flag, separate
        // from the tactic snapshot publisher guarded by tactic_can_publish.
        copy[0x356] = 0;
        for (int32_t index = 0; index < FM24_PHASE_STARTERS; ++index) {
            remove_native_starter(copy, index);
        }
        right_restore_revision = save_revision;
        right_save_has_state = restore_right_tactic(copy, source);
    } else if (restore_pending) {
        right_restore_revision = save_revision;
        if (!right_save.path[0] && restore_right_tactic(right_tactic, source)) {
            right_save_has_state = true;
            notify_native_lineup(right_tactic);
        }
    }
    if (match && context_changed) im_scan_pitch(left, source);
    ImSync sync = match ? inmatch_sync(source, initial) :
        (career_sync(source, initial) ? IM_CHANGED : IM_UNCHANGED);
    if (sync == IM_FAILED) {
        /* Keep the last bound model. A later stock notification will retry.
         * false would run the unrelated legacy drag-handle fallback. */
        updating_right = false;
        return true;
    }
    const bool lineup_changed = sync == IM_CHANGED;
    if (lineup_changed) notify_native_lineup(right_tactic);
    const bool binding_pitch = pitch_tactic(right) != right_tactic;
    if (binding_pitch) {
        Value value;
        NATIVE(TacticValue, 0xd7930)(&value, &right_tactic);
        METHOD(WidgetProperty, right, 0x80)(right, TACTIC_PROPERTY, &value);
        destroy_value(&value);
    }
    refresh_tactics_role_cards(left, right);
    refresh_right_native_cards(right, binding_pitch || lineup_changed);
    updating_right = false;
    if (!match && lineup_changed) {
        right_tactic_changed();
    } else {
        engine_right_board();
    }
    return true;
}

static void *synchronize(void *overview) {
    void *pitch = find_descendant(overview, RIGHT_PITCH);
    void *first = find_descendant(pitch, slot_id('h', 1));
    if (!first || *(const uintptr_t *)first != fm_image + RIGHT_HANDLE_VTABLE) {
        return NULL;
    }
    void *left = live_left_pitch(overview);
    if (!left) {
        return NULL;
    }
    const unsigned char *owner;
    memcpy(&owner, (unsigned char *)left + 0x610, sizeof owner);
    if (!owner) {
        return NULL;
    }
    const void *team;
    const void *database;
    memcpy(&team, owner + 0x4a88, sizeof team);
    memcpy(&database, (const void *)(fm_image + 0x5302518), sizeof database);
    const unsigned int tactic = owner[0x1380];
    if (!team || !database || !human_team(team) || tactic >= TACTIC_COUNT) {
        return NULL;
    }
    if (lineup_team != team || lineup_database != database) {
        for (int index = 0; index < TACTIC_COUNT; ++index) {
            fm24_phase_lineup_init(&lineups[index]);
        }
        lineup_team = team;
        lineup_database = database;
    }
    lineup = &lineups[tactic];
    int32_t starters[FM24_PHASE_STARTERS];
    for (int index = 0; index < FM24_PHASE_STARTERS; ++index) {
        starters[index] = NATIVE(StarterAt, 0x20c8d70)(owner + 0x360, index);
    }
    fm24_phase_lineup_sync(lineup, starters, FM24_PHASE_STARTERS);
    return pitch;
}

static void refresh_right(void *overview, bool restore_cards) {
    void *pitch = updating_right ? NULL : synchronize(overview);
    if (!pitch) {
        return;
    }
    updating_right = true;
    for (int number = 1; number <= SLOT_COUNT; ++number) {
        const RightSlot slot = read_slot(find_descendant(pitch, slot_id('h', number)));
        if (!slot.handle) {
            continue;
        }
        const int32_t player = fm24_phase_lineup_player(lineup, number);
        const bool assigned = person_index(player);
        const bool active = fm24_phase_lineup_has_position(lineup, number);
        const bool candidate = !active && drop_target_overview == overview;
        const CardWidgets card = card_widgets(slot);
        if (!card_ready(card)) {
            continue;
        }
        if (slot.player != player || (restore_cards && assigned)) {
            display_player(slot, card, player);
        }
        set_slot_hidden(card.empty_label, assigned || !active);
        set_slot_hidden(card.empty_kit, assigned || (!active && (!candidate || card.drop_kit)));
        if (card.drop_kit) {
            set_slot_hidden(card.drop_kit, !candidate);
        }
    }
    updating_right = false;
}

static void show_drop_targets(void *overview) {
    if (drop_target_overview != overview) {
        drop_target_overview = overview;
        refresh_right(overview, false);
    }
}

static void hide_drop_targets(void *overview) {
    if (drop_target_overview == overview) {
        drop_target_overview = NULL;
        refresh_right(overview, false);
    }
}

static void close_comparison(void *overview) {
    if (overview && comparison.overview == overview) {
        comparison = (DragComparison){0};
        fm24_phase_compare_hide(fm_image, overview);
    }
}

static bool drop_target_event(uint32_t id) {
    return id == ENTER || id == HOVER || id == EXIT || id == DROP;
}

static bool reject_native_drag(uint32_t id, Fm24CompareEvent *event) {
    if (event && (id == ENTER || id == HOVER || id == DRAG_START)) {
        set_event_boolean(event, id == DRAG_START ? START_ALLOWED : VALID, false);
    }
    return true;
}

static void *right_slot_handle(void *overview, void *hit) {
    for (void *parent = hit; parent && parent != overview; parent = widget_parent(parent)) {
        const uint32_t id = widget_id(parent);
        if ((id >> 16) != ('f' << 8 | 's')) {
            continue;
        }
        void *pitch = widget_parent(parent);
        if (pitch && widget_id(pitch) == RIGHT_PITCH && overview_for(pitch) == overview) {
            return find_descendant(parent, FOURCC('f', 'h', (id >> 8) & 0xff, id & 0xff));
        }
        break;
    }
    return NULL;
}

static bool overview_event(void *overview, uint32_t event_id, Fm24CompareEvent *event) {
    if (event_id == FM24_COMPARE_SHOW) {
        // 0x907d38 sends eCOP *from the destination card*. Bind before the
        // overview's direct tarf setter can synchronously refresh comP.
        void *target = event ? (void *)(uintptr_t)event->storage[4] : NULL;
        const Fm27Role *role = tactics_compare_target(overview, target);
        comparison = role || right_native_card(target)
            ? (DragComparison){overview, target, role} : (DragComparison){0};
    } else if (event_id == FM24_COMPARE_HIDE && comparison.overview == overview) {
        comparison = (DragComparison){0};
    } else if (event_id == DRAG_END || event_id == DROP ||
               ((event_id == FOURCC('h','i','d','n') || event_id == FOURCC('h','i','d','p')) &&
                event && event->storage[4] == (uintptr_t)overview)) {
        close_comparison(overview);
    }
    if (event_id == FOURCC('k','i','l','l')) {
        close_comparison(overview);
        if (drop_target_overview == overview) {
            drop_target_overview = NULL;
        }
    }
    if (drop_target_event(event_id) && event) {
        // FM24 preserves the original hit control while bubbling through its parents.
        void *hit = (void *)(uintptr_t)event->storage[4];
        void *handle = right_slot_handle(overview, hit);
        if (handle && handle != hit && right_label_event(handle, event_id, event)) {
            return true;
        }
    }
    const bool factory_scope = ti_overview_enter(overview, event_id);
    const bool handled = original_overview_event(overview, event_id, event);
    switch (event_id) {
    case FOURCC('s','h','w','n'):
    case FOURCC('s','h','w','p'):
        // Returning through history can reset the native cards independently
        // of the drag handles. Rebind occupied slots after FM24 shows the page.
        if (!bind_native_right(overview, false)) {
            refresh_right(overview, true);
        }
        break;
    case FOURCC('M','p','U','p'):
    case FOURCC('t','a','u','a'):
    case FOURCC('l','a','y','o'):
    case FOURCC('r','F','R','M'):
        if (!bind_native_right(overview, false)) {
            refresh_right(overview, false);
        }
        break;
    }
    ti_overview_leave(overview, event_id, factory_scope);
    return handled;
}

static void native_pitch_destroy(void *pitch) {
    tactics_roles_forget_pitch(pitch);
    NATIVE(WidgetRefresh, 0x8ceea4)(pitch);
}

static void native_pitch_delete(void *pitch) {
    tactics_roles_forget_pitch(pitch);
    NATIVE(WidgetRefresh, 0x8ceeb8)(pitch);
}

static void native_pitch_base_destroy(void *pitch) {
    tactics_roles_forget_pitch(pitch);
    NATIVE(WidgetRefresh, 0x8d3b34)(pitch);
}

static void native_pitch_base_delete(void *pitch) {
    tactics_roles_forget_pitch(pitch);
    NATIVE(WidgetRefresh, 0x8d3b48)(pitch);
}

static bool left_pitch_event(void *pitch, uint32_t event_id, Fm24CompareEvent *event) {
    if (!right_editable && right_tactic && (drop_target_event(event_id) || event_id == DRAG_START) &&
        pitch_tactic(pitch) == right_tactic && widget_id(pitch) == NATIVE_RIGHT_PITCH) {
        return reject_native_drag(event_id, event);
    }
    const WidgetEvent original = *(const uintptr_t *)pitch == fm_image + LEFT_PITCH_VTABLE
        ? original_left_pitch_event : original_left_pitch_base_event;
    const bool handled = original(pitch, event_id, event);
    if (event_id == TACTIC_UPDATED && !updating_right && widget_id(pitch) == NATIVE_RIGHT_PITCH &&
        right_tactic && pitch_tactic(pitch) == right_tactic) {
        updating_right = true;
        // Other slots can change the number of centre-backs or DMs and
        // therefore the roles available at an otherwise unchanged slot.
        ++right_role_revision;
        refresh_right_native_cards(pitch, true);
        updating_right = false;
        right_tactic_changed();
    }
    // On a history return the overview can lay out before the left pitch is
    // bound. Retry when the native pitch finishes its own layout.
    if ((event_id == FOURCC('l','a','y','o') || event_id == TACTIC_UPDATED ||
         ((event_id == FOURCC('s','h','w','n') || event_id == FOURCC('s','h','w','p')) &&
          match_owner(pitch_tactic(pitch)))) &&
        widget_id(pitch) == LEFT_PITCH) {
        void *overview = overview_for(pitch);
        if (!bind_native_right(overview, event_id == TACTIC_UPDATED)) {
            refresh_right(overview, false);
        }
    }
    return handled;
}

static void *drag_record(const Fm24CompareEvent *event) {
    const Value *value = record_property(event, FOURCC('d','r','g','r'));
    if (!value || (NATIVE(ValueType, 0x4320a24)(value) & 0xfe) != 6) {
        return NULL;
    }
    return (void *)(uintptr_t)value->storage[1];
}

static void set_event_boolean(Fm24CompareEvent *event, uint32_t key, bool allowed) {
    Value value;
    NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, allowed);
    NATIVE(RecordSet, 0x4317874)(event, key, &value);
    destroy_value(&value);
}

static bool inside_widget(void *widget, const void *ancestor) {
    for (; widget; widget = widget_parent(widget)) {
        if (widget == ancestor) {
            return true;
        }
    }
    return false;
}

static void *drag_source_widget(const void *record);

static int32_t card_slot(const void *widget) {
    // 906ef8 stores the roster row at +1d2 and the formation slot at
    // +1d1. A substitute still owns one of the same eleven role menus.
    const void *owner = phase_ptr(widget, 0x1b0);
    return ((const int8_t *)widget)[match_owner(owner) ? 0x1d1 : 0x1d2];
}

static bool native_slot(int32_t index) {
    return index >= 0 && index < FM24_PHASE_STARTERS;
}

static bool right_native_card(const void *card) {
    return card && right_tactic && *(const uintptr_t *)card == fm_image + LEFT_CARD_VTABLE &&
        *(void *const *)((const unsigned char *)card + 0x1b0) == right_tactic;
}

static bool native_rating_property(void *dial, uint32_t key, const Value *value) {
    if ((key == DISPLAY_VALUE || key == TACTIC_SLOT_ROLE) && widget_id(dial) == RATING_DIAL) {
        for (void *parent = widget_parent(dial); parent; parent = widget_parent(parent)) {
            if (*(const uintptr_t *)parent == fm_image + LEFT_CARD_VTABLE) {
                if (right_native_card(parent) && native_slot(card_slot(parent))) {
                    // Stock PCpQ resolves the player's active team tactic. The detached
                    // card supplies its own valu and position/role to the original setter.
                    return true;
                }
                break;
            }
        }
    }
    return NATIVE(WidgetProperty, RATING_DIAL_SET_PROPERTY)(dial, key, value);
}

static uint64_t native_slot_role(void *owner, int32_t slot, uint32_t *position) {
    Value value;
    uint64_t role = 0;
    NATIVE(ValueDefault, 0x431f7d4)(&value);
    if (METHOD(TacticSlotProperty, owner, 0x130)(owner, slot, TACTIC_SLOT_ROLE, &value)) {
        const void *record = property_record(&value);
        const Value *role_value = record_property(record, FM24_COMPARE_ROLE);
        *position = property_tag(record_property(record, FM24_COMPARE_POSITION));
        role = role_value ? NATIVE(ValueUInt64, 0x4320944)(role_value) : 0;
    }
    destroy_value(&value);
    return role;
}

static void bind_card_status(void *card, bool occupied, Value *person) {
    static const uint32_t object_badges[] = {FOURCC('P','c','O','2'), FOURCC('P','f','t','2')};
    for (size_t index = 0; index < sizeof object_badges / sizeof *object_badges; ++index) {
        void *badge = find_descendant(card, object_badges[index]);
        if (badge) {
            set_slot_hidden(badge, !occupied);
            METHOD(WidgetProperty, badge, 0x80)(badge, OBJECT, person);
        }
    }
}

/* PcO2 and Pft2 are skin IDs, unlike the stock portrait and cond.
 * Bind them to the MATCH_CLIENT_TACTIC player as well as the detached XI. */
static void bind_match_status(void *card) {
    if (!inmatch_active || refreshing_right_card) return;
    void *owner = phase_ptr(card, 0x1b0);
    int slot = card_slot(card);
    if (!match_owner(owner) || !native_slot(slot) || phase_ptr(owner, 0x4a88) != right_team) return;
    refreshing_right_card = card;
    bool occupied = person_index(native_starter(owner, slot));
    Value person;
    NATIVE(ValueDefault, 0x431f7d4)(&person);
    if (occupied)
        NATIVE(StarterObject, 0x20c8d90)((const unsigned char *)owner + 0x360,
                                            roster_index(owner, slot), &person, true);
    bind_card_status(card, occupied, &person);
    void *portrait = find_descendant(card, FOURCC('p','r','o','p'));
    if (portrait) METHOD(WidgetProperty, portrait, 0x80)(portrait, OBJECT, &person);
    destroy_value(&person);
    refreshing_right_card = NULL;
}

static void refresh_right_native_badges(void *card) {
    const int32_t slot = card_slot(card);
    if (refreshing_right_card || !native_slot(slot)) {
        return;
    }
    void *provider = *(void **)((unsigned char *)card + 0x180);
    // Stock 0x9019f0 resolves prdF through this tracked child link.
    unsigned char *dial_link = (unsigned char *)card + 0x458;
    void *dial = NATIVE(WidgetLinkResolve, 0x2ec8140)(dial_link, card, true)
        ? *(void **)dial_link : NULL;
    const int32_t player = native_starter(right_tactic, slot);
    RightBadgeState next = {
        .card = card, .provider = provider, .dial = dial, .player = player,
        .date = *(const uint32_t *)(fm_image + 0x528cc28),
        .role_revision = right_role_revision, .rating = {.grade = -1, .familiarity = -1},
    };
    const unsigned char *formation = native_formation(right_tactic);
    if (formation) {
        // 0x279864–0x279870 selects the active shape row by its 0x48-byte stride.
        memcpy(&next.formation_role, formation + 0x30 + 0x48 * (size_t)slot,
               sizeof next.formation_role);
        memcpy(&next.position, formation + 0x38 + 0x48 * (size_t)slot, sizeof next.position);
    }
    RightBadgeState *previous = &right_badges[slot];
    const bool same_badges = previous->card == card && previous->provider == provider &&
        previous->player == player && previous->date == next.date &&
        previous->position == next.position && previous->formation_role == next.formation_role;
    const bool has_dial = native_rating_dial(dial) && widget_id(dial) == RATING_DIAL;
    if (same_badges && previous->dial == dial && previous->role_revision == next.role_revision) {
        next.rating = previous->rating;
        next.dial_role = previous->dial_role;
    } else if (has_dial && person_index(player) && next.position) {
        uint32_t role_position = 0;
        const uint64_t role = native_slot_role(right_tactic, slot, &role_position);
        next.dial_role = role && role_position == next.position ? role : next.formation_role;
        next.rating = tactics_right_rating(card, player, next.position);
    }
    // The snapshot caches the inputs, while set_rating_dial checks the live widget.
    *previous = next;
    refreshing_right_card = card;
    if (inmatch_active) {
        set_slot_hidden(card, !person_index(player));
        if (person_index(player)) inmatch_kit(card, slot);
    }
    if (has_dial) {
        set_rating_dial(dial, next.position, next.dial_role, next.rating);
    }
    if (same_badges) {
        refreshing_right_card = NULL;
        return;
    }

    // Bind the skin's existing widgets to the same native player reference
    // that the card uses for its kit and name.
    Value person;
    NATIVE(ValueDefault, 0x431f7d4)(&person);
    if (person_index(player)) {
        NATIVE(StarterObject, 0x20c8d90)((const unsigned char *)right_tactic + 0x360,
                                       slot, &person, true);
    }
    bind_card_status(card, person_index(player), &person);
    static const struct { uint32_t widget; uint32_t property; } foot_badges[] = {
        {FOURCC('v','b','p','1'), FOURCC('P','l','f','t')},
        {FOURCC('v','b','p','3'), FOURCC('P','r','f','t')},
    };
    const Value *empty_context = (const Value *)(fm_image + 0x5304e88);
    for (size_t index = 0; index < sizeof foot_badges / sizeof *foot_badges; ++index) {
        void *badge = find_descendant(card, foot_badges[index].widget);
        if (!badge) {
            continue;
        }
        Value value;
        NATIVE(ValueDefault, 0x431f7d4)(&value);
        const bool found = person_index(player) && provider &&
            METHOD(PlayerProperty, provider, 0x78)(
                provider, &person, foot_badges[index].property, &value, empty_context);
        set_slot_hidden(badge, !found);
        METHOD(WidgetProperty, badge, 0x80)(badge, DISPLAY_VALUE, &value);
        destroy_value(&value);
    }
    destroy_value(&person);
    refreshing_right_card = NULL;
}

static void native_card_refresh(void *card, const Value *object, const Value *changed) {
    if (card == refreshing_right_card) {
        return;
    }
    original_card_refresh(card, object, changed);
    bind_match_status(card);
    tactics_card_role(card);
    if (inmatch_active && !updating_right && !refreshing_right_card) inmatch_card_updated(card);
    if (right_native_card(card)) {
        refresh_right_native_badges(card);
    }
}

static void forget_right_card(const void *card) {
    if (comparison.target == card) {
        // The card is being dismantled. Only a live overview can send enCo.
        comparison.target = NULL;
        comparison.role = NULL;
    }
    for (size_t slot = 0; slot < FM24_PHASE_STARTERS; ++slot) {
        if (right_badges[slot].card == card) {
            right_badges[slot] = (RightBadgeState){0};
        }
    }
}

static void native_card_destroy(void *card) {
    forget_right_card(card);
    NATIVE(WidgetRefresh, 0x939360)(card);
}

static void native_card_delete(void *card) {
    forget_right_card(card);
    NATIVE(WidgetRefresh, 0x939364)(card);
}

static void refresh_right_native_cards(void *pitch, bool refresh_model) {
    void *cards = METHOD(PitchCards, pitch, 0x208)(pitch, 0);
    if (!cards) {
        return;
    }
    const size_t count = NATIVE(WidgetChildCount, 0x2c06d3c)(cards);
    for (size_t index = 0; index < count; ++index) {
        void *card = NATIVE(WidgetChildAt, 0x2c0885c)(cards, index);
        if (right_native_card(card)) {
            if (refresh_model) {
                // Reuse the stock slot re-evaluation and player-object refresh.
                METHOD(TacticPredicate, card, 0x250)(card);
                METHOD(WidgetRefresh, card, 0x200)(card);
            }
            if (!right_editable || (inmatch_active && refresh_model)) tactics_card_role(card);
            refresh_right_native_badges(card);
        }
    }
}

static void compare_native_import(void *card, void *owner, int32_t target, int32_t player) {
    const int32_t incumbent = native_starter(owner, target);
    if (!person_index(incumbent) || incumbent == player) {
        return;
    }
    uint32_t position = 0;
    const uint64_t role = native_slot_role(owner, target, &position);
    if (role) {
        // Match the native event source even when importing from pitc to fmP2.
        fm24_phase_compare_show(fm_image, card, (uint32_t)player,
                                (uint32_t)incumbent, position, role, false);
    }
}

static bool bridge_native_drop(void *overview, void *right, void *target,
                               uint32_t id, Fm24CompareEvent *event, const void *record) {
    void *source = record ? drag_source_widget(record) : NULL;
    const bool from_right = inside_widget(source, right);
    const bool to_right = inside_widget(target, right);
    if (inmatch_active && to_right && source && *(const uintptr_t *)source == fm_image + LEFT_CARD_VTABLE &&
        ((card_slot(source) == 0) != (card_slot(target) == 0))) {
        if (id == ENTER || id == HOVER) set_event_boolean(event, VALID, false);
        return true;
    }
    if (from_right == to_right && (!to_right ||
        property_tag(record_property(record, DRAG_TYPE)) == LEFT_TYPE)) {
        // Stock handles same-pitch moves and builds the two player references.
        return false;
    }
    void *left = live_left_pitch(overview);
    void *source_owner = left ? pitch_tactic(left) : NULL;
    void *owner = pitch_tactic(right);
    const int32_t destination = card_slot(target);
    const int32_t origin = source && *(const uintptr_t *)source == fm_image + LEFT_CARD_VTABLE &&
        match_owner(source_owner)
        ? card_slot(source) : property_integer(record_property(record, TACTIC_SLOT));
    const int32_t player = property_integer(record_property(record, PERSON));
    const bool allowed = right_editable && !from_right && to_right &&
        source_owner && owner && owner == right_tactic &&
        source && *(const uintptr_t *)source == fm_image + LEFT_CARD_VTABLE &&
        inside_widget(source, left) && native_slot(origin) && native_slot(destination) &&
        person_index(player) && native_starter(source_owner, origin) == player;
    if (id == ENTER || id == HOVER) {
        set_event_boolean(event, VALID, allowed);
        if (allowed && id == ENTER) {
            compare_native_import(target, owner, destination, player);
        }
    } else if (id == DROP && allowed) {
        // Last flag keeps the native placement on the detached XI.
        METHOD(TacticPlacePlayer, owner, 0x120)(owner, destination, player,
                                               right_team, false, true);
        notify_native_lineup(owner);
        right_tactic_changed();
    }
    return true;
}

static bool left_card_event(void *widget, uint32_t id, Fm24CompareEvent *event) {
    const bool drag_target = drop_target_event(id);
    const bool context_menu = id == FOURCC('c','n','t','x');
    if (!drag_target && !context_menu && id != DRAG_START && id != DRAG_END) {
        const bool handled = original_left_card_event(widget, id, event);
        if (id == TACTIC_UPDATED) {
            tactics_card_role(widget);
            if (right_native_card(widget)) {
                refresh_right_native_badges(widget);
            }
        }
        return handled;
    }
    void *overview = overview_for(widget);
    void *right = overview && drag_target ? find_descendant(overview, NATIVE_RIGHT_PITCH) : NULL;
    const bool on_right = drag_target ? right && inside_widget(widget, right) : right_native_card(widget);
    if (id == FOURCC('c','n','t','x') && on_right) {
        return true;
    }
    if (id == DRAG_START && on_right && !right_editable) {
        return reject_native_drag(id, event);
    }
    if (id == DRAG_START || id == DRAG_END || id == DROP ||
        (id == EXIT && comparison.target == widget)) {
        close_comparison(overview);
    }
    if (id == DRAG_END) {
        hide_drop_targets(overview);
    }
    if (drag_target && event) {
        const void *record = drag_record(event);
        if (right && !right_editable &&
            (on_right || inside_widget(record ? drag_source_widget(record) : NULL, right))) {
            return reject_native_drag(id, event);
        }
        if (right && bridge_native_drop(overview, right, widget, id, event, record)) {
            return true;
        }
        if (property_tag(record_property(record, DRAG_TYPE)) == RIGHT_TYPE) {
            if (overview && find_descendant(overview, RIGHT_PITCH)) {
                close_comparison(overview);
                if (id == ENTER || id == HOVER) {
                    set_event_boolean(event, VALID, false);
                }
                return true;
            }
        }
    }
    const bool handled = original_left_card_event(widget, id, event);
    if (id == DRAG_START && event) {
        const void *record = drag_record(event);
        if (record && property_tag(record_property(record, DRAG_TYPE)) == LEFT_TYPE &&
            synchronize(overview) && person_index(left_origin(overview, record))) {
            show_drop_targets(overview);
        }
    }
    return handled;
}

static void *drag_source_widget(const void *record) {
    void *source;
    memcpy(&source, (const unsigned char *)record + 0x58, sizeof source);
    return source;
}

static RightSlot right_origin(RightSlot target, const void *record) {
    const void *payload = property_record(record_property(record, SOURCE));
    if (!payload || property_tag(record_property(payload, MARKER)) != RIGHT_TYPE) {
        return (RightSlot){0};
    }
    const int32_t origin = property_integer(record_property(payload, SLOT));
    void *handle = slot_number(origin) && origin != target.number
        ? slot_widget(target.handle, 'h', origin) : NULL;
    const int32_t person = property_integer(record_property(record, RIGHT_PERSON));
    return handle && handle == drag_source_widget(record) &&
        person_index(person) && fm24_phase_lineup_player(lineup, origin) == person
        ? read_slot(handle) : (RightSlot){0};
}

static int32_t left_origin(void *overview, const void *record) {
    void *source = drag_source_widget(record);
    if (!source || *(const uintptr_t *)source != fm_image + LEFT_CARD_VTABLE) {
        return NO_PLAYER;
    }
    const int32_t index = property_integer(record_property(record, TACTIC_SLOT));
    const int32_t person = property_integer(record_property(record, PERSON));
    if (index < 0 || index >= FM24_PHASE_STARTERS || !person_index(person) ||
        lineup->starters[index] != person) {
        return NO_PLAYER;
    }
    void *left = live_left_pitch(overview);
    for (void *parent = source; parent && parent != overview; parent = widget_parent(parent)) {
        if (parent == left) {
            return person;
        }
    }
    return NO_PLAYER;
}

static int nearest_vacancy(RightSlot target) {
    int nearest = 0;
    int64_t nearest_distance = INT64_MAX;
    for (int number = 1; number <= SLOT_COUNT; ++number) {
        if (!fm24_phase_lineup_has_position(lineup, number) ||
            person_index(fm24_phase_lineup_player(lineup, number))) {
            continue;
        }
        const RightSlot vacancy = read_slot(slot_widget(target.handle, 'h', number));
        if (!vacancy.handle) {
            continue;
        }
        const int64_t x = target.x - vacancy.x;
        const int64_t y = target.y - vacancy.y;
        const int64_t distance = x * x + y * y;
        if (distance < nearest_distance) {
            nearest_distance = distance;
            nearest = number;
        }
    }
    return nearest;
}

static void set_comparison_role_labels(void *overview, uint32_t role_and_duty) {
    void *panel = find_descendant(overview, FOURCC('c','o','m','P'));
    if (!panel) {
        return;
    }
    // The stock comparison updates its attributes independently of the two cached role labels.
    const uint32_t ids[] = {FOURCC('t','R','0','1'), FOURCC('t','R','0','2')};
    Value value;
    NATIVE(Fm24ComparePropertyUInt64, 0x431fd2c)(&value, role_and_duty);
    for (size_t index = 0; index < sizeof ids / sizeof *ids; ++index) {
        void *label = find_descendant(panel, ids[index]);
        if (label && *(const uintptr_t *)label == fm_image + ROLE_LABEL_VTABLE) {
            METHOD(WidgetProperty, label, 0x80)(label, FOURCC('v','a','l','u'), &value);
        }
    }
    destroy_value(&value);
}

static void compare_slots(void *overview, RightSlot target, int32_t source_person) {
    if (person_index(source_person) && person_index(target.player) && source_person != target.player) {
        if (fm24_phase_compare_show(fm_image, overview, (uint32_t)source_person,
                                   (uint32_t)target.player, target.position, target.role_and_duty, false)) {
            comparison = (DragComparison){overview, target.handle, NULL};
            set_comparison_role_labels(overview, target.role_and_duty);
        }
    } else {
        close_comparison(overview);
    }
}

static bool right_label_event(void *widget, uint32_t id, Fm24CompareEvent *event) {
    switch (id) {
    case DRAG_START: case DRAG_END: case ENTER: case HOVER: case EXIT: case DROP:
        break;
    default:
        return original_label_event(widget, id, event);
    }
    if (!event) {
        return original_label_event(widget, id, event);
    }
    RightSlot target = read_slot(widget);
    if (!target.handle) {
        return original_label_event(widget, id, event);
    }
    void *overview = overview_for(widget);
    if (id == DRAG_START) {
        const int32_t person = synchronize(overview)
            ? fm24_phase_lineup_player(lineup, target.number) : NO_PLAYER;
        void *record = drag_record(event);
        if (!record || !person_index(person)) {
            set_event_boolean(event, START_ALLOWED, false);
            return true;
        }
        const bool handled = original_label_event(widget, id, event);
        Value value;
        NATIVE(Fm24ComparePropertyUInt, 0x431fcc8)(&value, RIGHT_TYPE);
        NATIVE(RecordSet, 0x4317874)(record, DRAG_TYPE, &value);
        destroy_value(&value);
        NATIVE(Fm24ComparePropertyInt, 0x431fbc4)(&value, person);
        NATIVE(RecordSet, 0x4317874)(record, RIGHT_PERSON, &value);
        destroy_value(&value);
        show_drop_targets(overview);
        return handled;
    }
    if (id == DRAG_END || id == EXIT) {
        close_comparison(overview);
        if (id == DRAG_END) {
            hide_drop_targets(overview);
        }
        return id == EXIT || original_label_event(widget, id, event);
    }
    if (id == DROP) {
        close_comparison(overview);
    }
    const void *record = drag_record(event);
    const uint32_t type = record ? property_tag(record_property(record, DRAG_TYPE)) : 0;
    const bool current = (type == RIGHT_TYPE || type == LEFT_TYPE) && synchronize(overview);
    const RightSlot origin = current && type == RIGHT_TYPE ? right_origin(target, record) : (RightSlot){0};
    const int32_t person = origin.handle ? fm24_phase_lineup_player(lineup, origin.number)
        : current && type == LEFT_TYPE ? left_origin(overview, record) : NO_PLAYER;
    const bool active = current && fm24_phase_lineup_has_position(lineup, target.number);
    const bool is_starter = current && fm24_phase_lineup_is_starter(lineup, person);
    const int existing = is_starter ? fm24_phase_lineup_position(lineup, person) : 0;
    const int vacancy = is_starter && !active && !existing
        ? nearest_vacancy(target) : 0;
    const bool allowed = is_starter && (active || existing || vacancy);
    if (current) {
        target.player = fm24_phase_lineup_player(lineup, target.number);
    }
    if (id == ENTER || id == HOVER) {
        set_event_boolean(event, VALID, allowed);
        if (allowed && id == ENTER) {
            compare_slots(overview, target, person);
        } else if (!allowed) {
            close_comparison(overview);
        }
        return true;
    }
    if (!allowed) {
        return false;
    }
    const bool changed = origin.handle
        ? fm24_phase_lineup_move(lineup, origin.number, person, target.number)
        : fm24_phase_lineup_copy(lineup, person, target.number, vacancy);
    if (changed) {
        refresh_right(overview, false);
    }
    return changed;
}

static bool supported_game(const struct mach_header_64 *header) {
    static const uint8_t supported_uuid[] = {
        0xd7, 0x10, 0xf6, 0xfa, 0x6a, 0xca, 0x32, 0xbb,
        0x99, 0xfe, 0x45, 0x1c, 0xee, 0x8d, 0xfa, 0x3d,
    };
    if (header->magic != MH_MAGIC_64 || header->cputype != CPU_TYPE_ARM64) {
        return false;
    }
    const struct load_command *command = (const struct load_command *)(header + 1);
    for (uint32_t index = 0; index < header->ncmds; ++index) {
        if (command->cmd == LC_UUID) {
            const struct uuid_command *uuid = (const struct uuid_command *)command;
            return memcmp(uuid->uuid, supported_uuid, sizeof(supported_uuid)) == 0;
        }
        command = (const struct load_command *)((const char *)command + command->cmdsize);
    }
    return false;
}

typedef struct {
    uintptr_t offset;
    uintptr_t expected;
    uintptr_t replacement;
} CallbackHook;

static bool install_callback_hooks(const CallbackHook *hooks, size_t count, const char *feature) {
    for (size_t index = 0; index < count; ++index) {
        const uintptr_t *entry = (const uintptr_t *)(fm_image + hooks[index].offset);
        if (*entry != fm_image + hooks[index].expected) {
            fprintf(stderr, "[FMPro] FM24 %s skipped: event callback address\n", feature);
            return false;
        }
    }
    size_t writable = 0;
    while (writable < count) {
        const mach_vm_address_t page = trunc_page(fm_image + hooks[writable].offset);
        if (mach_vm_protect(mach_task_self(), page, vm_page_size, false,
                            VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) != KERN_SUCCESS) {
            fprintf(stderr, "[FMPro] FM24 %s skipped: callback slot is read-only\n", feature);
            break;
        }
        ++writable;
    }
    if (writable == count) {
        for (size_t index = 0; index < count; ++index) {
            const CallbackHook hook = hooks[index];
            uintptr_t *entry = (uintptr_t *)(fm_image + hook.offset);
            *entry = hook.replacement;
        }
    }
    for (size_t index = 0; index < writable; ++index) {
        const mach_vm_address_t page = trunc_page(fm_image + hooks[index].offset);
        mach_vm_protect(mach_task_self(), page, vm_page_size, false, VM_PROT_READ);
    }
    return writable == count;
}

#define FMPRO_FM24_OVERVIEW_NATIVE
#include "fm24_overview_roles.h"
#include "fm24_training_roles_native.h"
#include "fm24_tactics_roles_native.h"
#include "fm24_team_instructions_native.h"
#include "fm24_progression_native.h"
#include "fm24_promises_native.h"
#include "fm24_single_tactic_native.h"
#include "fm24_staff_profile_native.h"

/* FM24 24.4.2 arm64. Check both address points before interpreting a
 * NON_PLAYER as PERSON. The second pair is a player/coach. Human managers,
 * construction vtables and the match tactic manager are not AI coaches. */
enum {
    AI_TEAM_VT = 0x5216ee8,
    AI_MANAGER_VT = 0x51dfdf0, AI_PERSON_VT = 0x51e1150,
    AI_PLAYER_MANAGER_VT = 0x51ebe68, AI_PLAYER_PERSON_VT = 0x51ed1c8,
};

static uint32_t native_team_manager_uid(const void *team, uint32_t *team_id) {
    unsigned char header[0x88], person[16];
    if (team_id) *team_id = 0;
    if (!fm_image || !phase_read_object(team, header, sizeof header) ||
        (uintptr_t)phase_ptr(header, 0) != fm_image + AI_TEAM_VT) return 0;
    if (team_id) *team_id = phase_u32(header, 8);

    /* Same two branches as progression_human_team / 0x3a87d2c. For a
     * delegated squad let FM resolve the acting manager, including vacancies. */
    const void *manager = phase_ptr(header, 0x80);
    if (header[0x28]) {
        if (phase_u32((void *)fm_image, 0x3a6868c) != 0xa9bd57f6) return 0;
        manager = NATIVE(ProgressionTeamManager, 0x3a6868c)(team);
    }
    uintptr_t vt;
    if (!phase_read_object(manager, &vt, sizeof vt)) return 0;
    uintptr_t expected;
    if (vt == fm_image + AI_MANAGER_VT) expected = fm_image + AI_PERSON_VT;
    else if (vt == fm_image + AI_PLAYER_MANAGER_VT) expected = fm_image + AI_PLAYER_PERSON_VT;
    else return 0;
    /* vtable[-4] is the verified virtual base adjustment for both layouts. */
    ptrdiff_t delta;
    memcpy(&delta, (const void *)(vt - 4 * sizeof delta), sizeof delta);
    if (delta != 0x228 || (uintptr_t)manager > UINTPTR_MAX - (uintptr_t)delta ||
        !phase_read_object((const void *)((uintptr_t)manager + delta), person, sizeof person) ||
        (uintptr_t)phase_ptr(person, 0) != expected) return 0;
    uint32_t uid = native_person_uid(person);
    return uid <= INT32_MAX ? uid : 0;
}

#include "fm24_prematch_briefing_native.h"
#include "fm24_role_views_native.h"

#include "fm24_phase_engine.h"

/* The native copy constructor retains the XI and all player references.
 * Cache only values: a recycled left owner can change in place, even on a
 * layout event without TACTIC_UPDATED. Never assign a snapshot index. */
typedef struct {
    Fm24BriefingXI xi;
    uint32_t manager_uid;
    int32_t index[FM24_AI_STARTERS];
} AiPreviewXI;

static bool ai_preview_xi(void *source, AiPreviewXI *live) {
    const void *formation = native_formation(source);
    if (!formation) return false;
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        const uint32_t pos = briefing_live_mask(phase_u32(formation, 0x38 + i * 0x48));
        const int32_t index = native_starter(source, i);
        if (!person_index(index) || (pos == 1) != (i == 0) || !briefing_position(pos)) return false;
        const uint32_t uid = native_player_uid(source, i);
        if (!uid || uid == UINT32_MAX) return false;
        for (int j = 0; j < i; ++j)
            if (live->xi.uid[j] == uid || live->index[j] == index || live->xi.position[j] == pos)
                return false;
        live->xi.position[i] = pos;
        live->xi.uid[i] = uid;
        live->index[i] = index;
    }
    return true;
}

static void *ai_preview_copy(void *source, const AiPreviewXI *live) {
    Fm24AiTactics phases;
    if (!briefing_resolve(live->manager_uid, &live->xi, &phases)) return NULL;
    const Fm24AiPhase *oop = &phases.out_of_possession;
    void *copy = briefing_copy(source, oop);
    if (!copy) return NULL;
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        if (native_starter(copy, i) != live->index[i] ||
            native_player_uid(copy, i) != live->xi.uid[i] || (oop->slots[i].position == 1) != (i == 0)) {
            METHOD(TacticReference, copy, 0x40)(copy);
            return NULL;
        }
    }
    const Fm24AiCounts n = briefing_counts(oop);
    for (int i = 0; i < FM24_AI_STARTERS; ++i) {
        const Fm24AiSlot *slot = &oop->slots[i];
        ai_right_roles[i] = pe_ai_role(slot->position, slot->role_key, n.centre, n.dms, n.strikers);
    }
    return copy;
}

static void bind_ai_right(void *right, void *source) {
    static AiPreviewXI previous;
    // Detach any previous editable role widgets, including a different overview.
    if (tactics_roles_pitches[1]) tactics_roles_forget_pitch(tactics_roles_pitches[1]);
    AiPreviewXI live = {.manager_uid = native_team_manager_uid(right_team, NULL)};
    const bool complete = ai_preview_xi(source, &live);
    if (!right_tactic || !complete || memcmp(&live, &previous, sizeof live)) {
        void *copy = complete ? ai_preview_copy(source, &live) : NULL;
        // The pitch owns its reference until the property is rebound. Drop
        // our old reference even for a partial XI and retry on the next layout.
        if (right_tactic) METHOD(TacticReference, right_tactic, 0x40)(right_tactic);
        right_tactic = copy;
        previous = live;
        memset(right_badges, 0, sizeof right_badges);
    }
    const bool binding = pitch_tactic(right) != right_tactic;
    if (binding && !briefing_bind(right, right_tactic)) return;
    if (right_tactic) refresh_right_native_cards(right, binding);
}

static bool engine_active(void) { return pe_original != 0; }

/* Holiday/Continue may never instantiate the tactics UI. Preserve the
 * matching roles alongside the detached board on incremental saves. */
static void engine_carry_roles(const char *source, const char *dest) {
    char path[PATH_MAX];
    if (!strcmp(source, dest) || !fm24_tactics_role_path(dest, path) || !access(path, F_OK)) return;
    Fm24TacticsRoleStore roles = {0};
    if (fm24_tactics_roles_load(source, &roles) && roles.count && !fm24_tactics_roles_save(dest, &roles))
        fputs("[FMPro] Could not carry phase roles to new save\n", stderr);
    fm24_tactics_role_dispose(&roles);
}

static void engine_prepare_history(void) {
    /* The community launcher uses a separate, versioned User Data folder. */
    const char *directory = getenv("FMPRO_REPLAY_DIR");
    if (directory && *directory == '/') {
        pe_replay_load(directory);
        return;
    }
    const char *home = getenv("HOME");
    if (!home || *home != '/') return;
    char path[PATH_MAX];
    int n = snprintf(path, sizeof path,
        "%s/Library/Application Support/Sports Interactive/Football Manager 2024/fmpro-replay-history", home);
    if (n > 0 && n < PATH_MAX) pe_replay_load(path);
}

static void engine_right_board(void) {
    if (inmatch_active || !pe_original || !right_editable || right_slot || !right_tactic ||
        !right_save_has_state || right_game != native_game() ||
        right_generation != native_game_generation(right_game)) return;
    void *formation = native_formation(right_tactic);
    PeBoard board = {.career = phase_u32(right_game, 0x90), .team = right_team_id};
    if (formation) {
        for (int i = 0; i < PE_XI; ++i) {
            board.uid[i] = native_player_uid(right_tactic, i);
            board.position[i] = phase_u32(formation, 0x38 + 0x48 * i);
        }
    }
    engine_prepare_history();
    pe_publish((PePtr)right_team, &board, &tactics_roles);
}

static void engine_reset_board(void) {
    im_forget_break();
    if (inmatch_active) inmatch_clear();
    if (!pe_original) return;
    pthread_mutex_lock(&right_save_lock);
    loaded_board.path[0] = '\0';
    pthread_mutex_unlock(&right_save_lock);
    pe_publish(NULL, NULL, NULL);
}

/* The single-tactic UI owns a detached OOP model, not manager tactic #1.
 * Load its keyed header even when Continue bypasses the tactics screen. */
static void engine_load_board(void) {
    if (!pe_original) return;
    PhasePtr team = career_team(career_human());
    /* The career owner survives Holiday even when the scoreline no longer
     * labels the club as under direct human control. */
    if (!team) return;
    Fm24PhaseSave save = {.career = phase_u32(native_game(), 0x90), .team = phase_u32(team, 8)};
    char path[PATH_MAX];
    if (!save.career || !resolve_local_save_path(save.path) || !fm24_phase_slot_path(&save, path)) return;
    FILE *file = fopen(path, "rb");
    if (pe_log) fprintf(pe_log, "load career=%u team=%u controlled=%d archive=%d\n",
                        save.career, save.team, human_team(team), !!file);
    if (!file) return;
    Fm24PhaseSlotHeader row;
    if (fm24_phase_slot_header(file, &save, &row) && fgetc(file) != EOF) {
        PeBoard board = {.career = save.career, .team = save.team};
        memcpy(board.uid, row.players, sizeof board.uid);
        memcpy(board.position, row.position, sizeof board.position);
        if (pe_valid_board(&board)) {
            pthread_mutex_lock(&right_save_lock);
            loaded_board = save;
            loaded_board_game = native_game();
            loaded_board_generation = native_game_generation(loaded_board_game);
            pthread_mutex_unlock(&right_save_lock);
            Fm24TacticsRoleStore roles = {0};
            fm24_tactics_roles_load(save.path, &roles);
            engine_prepare_history();
            pe_publish(team, &board, &roles);
            fm24_tactics_role_dispose(&roles);
        }
    }
    fclose(file);
}

#include "fm24_phase_inmatch_native.h"

extern void fm24_phase_engine_entry(void);
__attribute__((visibility("hidden")))
void fm24_phase_engine_solve(PePtr p, const void *ref, void *out, uint32_t phase,
                             uint32_t sel, uintptr_t lr) {
    pe_solve(p, ref, out, phase, sel, lr - fm_image - 4);
}

/* All six entry points use register arguments only. The decision entry
 * additionally consumes s0, while the pass scorer returns its score in w0. */
static uintptr_t pe_action[PE_SITES], pe_query_original;

static uintptr_t pe_decide(PePtr p, float step) {
    PeScope ctx;
    bool active = pe_enter(&ctx, p, PE_DECIDE, -1);
    uintptr_t result = ((uintptr_t (*)(PePtr, float))pe_action[PE_DECIDE])(p, step);
    if (active) pe_leave(&ctx);
    return result;
}

static uintptr_t pe_press(PePtr p) {
    PeScope ctx;
    bool active = pe_enter(&ctx, p, PE_PRESS, -1);
    uintptr_t result = ((uintptr_t (*)(PePtr))pe_action[PE_PRESS])(p);
    if (active) pe_leave(&ctx);
    return result;
}

static uintptr_t pe_two(int site, PePtr p, PePtr decision) {
    PeScope ctx;
    bool active = pe_enter(&ctx, p, site, -1);
    uintptr_t result = ((uintptr_t (*)(PePtr, PePtr))pe_action[site])(p, decision);
    if (active) pe_leave(&ctx);
    return result;
}

static uintptr_t pe_target(PePtr p, PePtr decision) { return pe_two(PE_TARGET, p, decision); }
static uintptr_t pe_advance(PePtr p, PePtr decision) { return pe_two(PE_ADVANCE, p, decision); }

static uintptr_t pe_bridge(PePtr p, PePtr decision, PePtr arg) {
    PeScope ctx;
    bool active = pe_enter(&ctx, p, PE_BRIDGE, -1);
    uintptr_t result = ((uintptr_t (*)(PePtr, PePtr, PePtr))pe_action[PE_BRIDGE])(p, decision, arg);
    if (active) pe_leave(&ctx);
    return result;
}

static uintptr_t pe_pass(PePtr passer, PePtr candidate, PePtr arg) {
    /* x0 is the passing player. x1+10 supplies the teammate inspected
     * at 46279a8 and 46282b8. Never borrow the opposing team's scope. */
    PeScope ctx;
    bool active = pe_enter(&ctx, passer, PE_PASS, 1);
    if (active && pe_log) {
        PePtr receiver = pe_ptr(candidate, 0x10);
        for (int i = 1; i < PE_XI; ++i)
            if (receiver && receiver == pe.slots[i].player &&
                (pe_u64(receiver, PE_C-8) & UINT64_C(0x488800028000))) ++pe.magnets;
    }
    uintptr_t result = ((uintptr_t (*)(PePtr, PePtr, PePtr))pe_action[PE_PASS])(passer, candidate, arg);
    if (active) pe_leave(&ctx);
    return result;
}

/* FM24 has already visited a different candidate in the holder's list
 * and computed the holder-to-goal distance at 465ed20. The earlier
 * angular and assignment vetoes, plus both cache paths, stay native. */
extern void fm24_phase_cover_entry(void);
__attribute__((visibility("hidden")))
unsigned fm24_phase_cover_stop(PePtr p, unsigned index, float goal) {
    if (!pe_scope || pe_scope->press_actor != p || pe_scope->phase ||
        !pe_enabled || !pe.ready || p[0x119a] != 1 || !(goal > 30.f)) return 0;
    unsigned s = p[0x6c4];
    if (!s || s >= PE_XI || pe.slots[s].player != p || pe_blocked(s) ||
        !(pe.oop[s] & 0xfc) || ((pe.match[0xa95] | pe.match[0xa96]) & 1) ||
        pe_ptr(pe.match,0xe368)) return 0;
    PePtr holder = pe_ptr(p,0x13b0), opp = pe_ptr(p,0x1d8);
    if (!pe_address(holder) || !pe_address(opp) || pe_ptr(holder,0x1d0) != opp ||
        pe_ptr(pe.match,0xcdf8) != opp || pe_ptr(holder,0x1c8) != pe.match ||
        index >= PE_XI || index >= pe_word(holder,0x12f8)) return 0;
    PePtr other = pe_ptr(holder,0x1290+8*index);
    /* The native loop already loaded this actor. Check the bound XI and
     * current target instead of guessing a second defender by proximity. */
    if (!pe_address(other) || other == p || other[0x6c4] >= PE_XI ||
        pe.slots[other[0x6c4]].player != other || pe_ptr(other,0x13b0) != holder) return 0;
    PePtr pitch = pe_ptr(pe.match,0xce58);
    unsigned dir = holder[0x1ec];
    if (!pe_address(pitch) || dir > 1 || p[0x1ec] != 1-dir ||
        pe_ptr(pe.match,0xce10) != (dir ? opp : pe.team)) return 0;
    float xy[2], centre[2], dist;
    memcpy(xy,p+0x180,sizeof xy);
    memcpy(centre,pitch+0x1b0+0x60*dir,sizeof centre);
    memcpy(&dist,p+0x1e8,sizeof dist);
    float dx = xy[0]-centre[0], dy = xy[1]-centre[1];
    bool stop = pe_cover_stop(pe.oop[s],p[0x119a],goal,sqrtf(dx*dx+dy*dy),
                              dist,pe_word(p,0x14fc));
    if (stop && pe_log) ++pe.cover_stops;
    return stop;
}

extern void fm24_phase_keeper_ip_offset_entry(void), fm24_phase_keeper_ip_scale_entry(void);

static bool pe_keeper_ip_active(PePtr p) {
    if (!pe_scope || !pe_scope->keeper || pe_scope->phase != 1 || !pe_enabled || !pe.ready ||
        !p || p != pe.slots[0].player || p[0x6c4] || p[0x1ec] > 1 ||
        !pe.match || pe_ptr(pe.match,0xe368) || ((pe.match[0xa95] | pe.match[0xa96]) & 1))
        return false;
    const PeSnapshot *v = &pe.states[1][0];
    return !v->manual && !pe.states[0][0].manual &&
           pe_keeper_ip_bpg(v->role.key, v->work.role_id, v->work.duty_id);
}

__attribute__((visibility("hidden")))
float fm24_phase_keeper_ip_offset(PePtr p, float distance, float native) {
    return pe_keeper_ip_active(p) && isfinite(distance) ? pe_keeper_ip_offset(native) : native;
}

__attribute__((visibility("hidden")))
float fm24_phase_keeper_ip_scale(PePtr p, float factor, float base, float native) {
    if (!pe_keeper_ip_active(p)) return native;
    if (pe_log) ++pe.bpg_scales;
    return pe_keeper_ip_scale(native, base, factor);
}

/* This branch moves the keeper from the native anchor along a native
 * direction. Adjust the scalar before the native distance and limits,
 * never the coordinates. Preserve situational increases for ordinary GK. */
extern void fm24_phase_keeper_entry(void);
__attribute__((visibility("hidden")))
float fm24_phase_keeper_scale(PePtr p, const void *ref, float native) {
    if (!pe_scope || !pe_scope->keeper || !pe_enabled || !pe.ready ||
        pe.slots[0].player != p || !ref || p[0x1ec] > 1 ||
        pe_ptr(pe.match,0xe368) || ((pe.match[0xa95] | pe.match[0xa96]) & 1))
        return native;
    const PeSnapshot *v = &pe.states[0][0];
    if (!v->role.key || v->manual || pe.states[1][0].manual ||
        (p[0x1ec] == 1) != (pe_ptr(pe.match,0xce10) == pe.team)) return native;
    float y;
    memcpy(&y,(const unsigned char *)ref+4,sizeof y);
    unsigned kind = !strcmp(v->role.key,"OPSweeperKeeper") ? 53 :
                    !strcmp(v->role.key,"OPLineKeeper") ? 54 : 0;
    unsigned line = pe.manager[0x1828];
    float result = pe_keeper_scale(kind,line,p[0x1ec] ? y : -y,native);
    if (pe_log && result != native) ++pe.keeper_scales;
    return result;
}

/* has_tc_instruction normally consults the manager's persistent role
 * vector. Only answer for the current scoped team and selected phase. */
extern void pe_query_entry(void);
__attribute__((visibility("hidden")))
bool fm24_phase_query(PePtr p, uint32_t k, const uint8_t *frame, uintptr_t lr) {
    if (pe_scope && !pe_scope->keeper && pe_enabled && pe.ready && k > 0 && k <= 35) {
        int s = p[0x6c4];
        if (s > 0 && s < PE_XI && pe.slots[s].player == p) {
            const PeSnapshot *v = &pe.states[pe_scope->phase][s];
            if (v->role.key) {
                const uintptr_t site = lr - fm_image - 4;
                bool answer = pe_attack_query(site, k, pe_scope->phase, v->source_role,
                                                    v->manual, v->pi, v->work.bits, v->work.c);
                if (!answer && k == 27 && site == 0x46cc0a8 && pe_scope->phase == 1 &&
                    pe_word(p, PE_C) == v->work.c) {
                    uint32_t temporary;
                    float reference;
                    memcpy(&temporary, frame + 0x98, sizeof temporary);
                    memcpy(&reference, frame + 0xa0, sizeof reference);
                    answer = pe_channel27(v->source_role, v->manual, v->pi, pe_u64(v->d, 0),
                                          v->work.c, temporary, reference, p[0x1ec]);
                    if (answer && pe_log) ++pe.channels;
                }
                if (pe_log) {
                    ++pe.pi_hits;
                    if (answer != !!(v->pi & PE_BIT(k))) ++pe.behavior_pi;
                }
                return answer;
            }
        }
    }
    return ((bool (*)(PePtr,uint32_t))pe_query_original)(p, k);
}

extern void fm24_phase_work_entry(void);
__attribute__((visibility("hidden")))
uint32_t fm24_phase_work(PePtr p, uint32_t work) {
    return pe_work_position(p, work, NATIVE(PeThird, 0x44dab44));
}

extern void fm24_phase_defence_entry(void);
__attribute__((visibility("hidden")))
uint32_t fm24_phase_defence_adjust(PePtr p, uint32_t work) {
    if (work == 4 || work == 8 || work == 0x20 || work == 0x40) {
        unsigned factor = pe_wing_decision(p, work, NATIVE(PeThird, 0x44dab44));
        if (factor && pe_log) ++pe.wings;
        return factor ? 1 + factor : 0;
    }
    if (!pe_line_decision(p, work, NATIVE(PeThird, 0x44dab44))) return false;
    if (pe_log) ++pe.behavior_line;
    return true;
}

extern void fm24_phase_outlet_entry(void);
__attribute__((visibility("hidden")))
uint32_t fm24_phase_outlet_adjust(PePtr p, uint32_t work, float anchor, uint32_t native) {
    uint32_t weight = pe_outlet_decision(p, work, anchor, native, NATIVE(PeThird, 0x44dab44));
    if (pe_log && weight != native) ++pe.behavior_outlet;
    return weight;
}

static void install_phase_engine(void) {
    if (!pe_configure()) return;
    pe_native = (PeNative){
        NATIVE(__typeof__(pe_native.generate), 0x4445ae4),
        NATIVE(__typeof__(pe_native.convert), 0x45ced24),
        NATIVE(__typeof__(pe_native.allowed), 0x4882f30),
        NATIVE(__typeof__(pe_native.decode), 0x46d6a20),
    };
    /* Only the first, PC-independent stack instruction is relocated. */
    const Fm24Arm64Hook hooks[] = {
        {{0x46c0eb8, 0xd10283ff}, (uintptr_t)fm24_phase_engine_entry, &pe_original, false},
        {{0x45e9f34, 0xd102c3ff}, (uintptr_t)pe_decide, &pe_action[PE_DECIDE], false},
        {{0x46b4148, 0xd102c3ff}, (uintptr_t)pe_target, &pe_action[PE_TARGET], false},
        {{0x465da58, 0xd10483ff}, (uintptr_t)pe_press, &pe_action[PE_PRESS], false},
        {{0x46272d0, 0x6db733ed}, (uintptr_t)pe_pass, &pe_action[PE_PASS], false},
        {{0x4675d10, 0xd10243ff}, (uintptr_t)pe_advance, &pe_action[PE_ADVANCE], false},
        {{0x467a9f0, 0xd10543ff}, (uintptr_t)pe_bridge, &pe_action[PE_BRIDGE], false},
        {{0x46c2b38, 0xbd4e4b21}, (uintptr_t)fm24_phase_keeper_ip_offset_entry, NULL, true},
        {{0x46c3718, 0xbd4e4b21}, (uintptr_t)fm24_phase_keeper_ip_offset_entry, NULL, true},
        {{0x46c3754, 0x1e200908}, (uintptr_t)fm24_phase_keeper_ip_scale_entry, NULL, true},
        {{0x46c3b98, 0xbd41ea80}, (uintptr_t)fm24_phase_keeper_entry, NULL, true},
        {{0x465ed20, 0x1e202020}, (uintptr_t)fm24_phase_cover_entry, NULL, true},
        {{0x45764ac, 0xd10103ff}, (uintptr_t)pe_query_entry, &pe_query_original, false},
        {{0x46cf5c0, 0xf9400368}, (uintptr_t)fm24_phase_work_entry, NULL, true},
        {{0x46cff2c, 0x721e0af5}, (uintptr_t)fm24_phase_defence_entry, NULL, true},
        {{0x46d0304, 0xf940ee89}, (uintptr_t)fm24_phase_outlet_entry, NULL, true},
    };
    const Fm24Arm64Guard guards[] = {
        {0x46c0ed8, 0xa9097bfd}, {0x46c0ef0, 0xaa0003f4},
        {0x46c2b30, 0x1e21c000}, {0x46c2b34, 0xf00022f9}, {0x46c2b3c, 0x1e213809},
        {0x46c2b44, 0xbd4e8d08}, {0x46c2e10, 0xbd4f0500}, {0x46c2e14, 0x14000250},
        {0x46c3714, 0x1e21c000}, {0x46c371c, 0x1e213809},
        {0x46c3750, 0x1e204c20}, {0x46c3758, 0xd00022e8}, {0x46c3768, 0x1e290900},
        {0x46c2c5c, 0x1e211809}, {0x46c3838, 0xf940e68a}, {0x46c3b9c, 0x1e200920},
        {0x465e79c, 0xf9494915}, {0x465e7a4, 0x54ffff00},
        {0x465ed24, 0x54ffd305}, {0x465efec, 0x52800000}, {0x465eff0, 0xf9400be8},
        {0x46c0ebc, 0x6d022beb}, {0x46c0ec0, 0x6d0323e9}, {0x46c0ec4, 0xa9046ffc},
        {0x45e9f38, 0x6d042beb}, {0x46b414c, 0x6d0423e9}, {0x465da5c, 0x6d083bef},
        {0x46272d4, 0x6d012beb}, {0x4675d14, 0x6d0133ed}, {0x467a9f4, 0x6d0b3bef},
        {0x45764b0, 0xa90157f6}, {0x4445ae4, 0xa9be4ff4}, {0x45ced24, 0xa9bc5ff8},
        {0x4882f30, 0xa9be4ff4}, {0x46d6a20, 0x12bf0008},
        {0x467cc14, 0x97fbe626}, {0x467cc24, 0x97fbe622},
        {0x46c99c8, 0xd105c3ff}, {0x46cc014, 0x394263e9}, {0x46cc060, 0xbd40a3e1},
        {0x46cc0a8, 0x97faa901}, {0x46cc0ac, 0x370001a0},
        {0x46cc098, 0x97faa905}, {0x46cc0b8, 0x97faa8fd},
        {0x46cf190, 0xb956fa89}, {0x46cf1a4, 0xb9574297}, {0x46cf5bc, 0x3dc01be7},
        {0x46cf5c4, 0x529cb989}, {0x46cfa20, 0x6a0c02ff}, {0x46d0804, 0x721b0aff},
        {0x46d09d8, 0x72120aff}, {0x46d0eac, 0x6a0802ff},
        {0x46cff28, 0xbd43494b}, {0x46cff30, 0x54000b41},
        {0x46cfee8, 0xd000228b}, {0x46cff34, 0x721b0aff}, {0x46d008c, 0x1e210861},
        {0x46d0090, 0x1e21084b}, {0x46d0094, 0x1e2b39ef}, {0x46d0098, 0xf940012a},
        {0x46d0300, 0x370001e9}, {0x46d0308, 0xbd440121},
        {0x44dab44, 0xd10103ff}, {0x44dab6c, 0x97fff88c}, {0x44d8d9c, 0xa9bd57f6},
    };
    size_t n = pe_enabled ? sizeof hooks / sizeof *hooks : 1;
    bool ok = fm24_arm64_install(fm_image, hooks, n, NULL, 0, guards, sizeof guards / sizeof *guards);
    if (pe_log) {
        fprintf(pe_log, "hook=46c0eb8 installed=%d enabled=%d sites=%zu\n", ok, pe_enabled, n);
        fflush(pe_log);
        atexit(pe_summary);
    }
}

static void install_player_overview_hooks(void) {
    const char *debug = getenv("FMPRO_OVERVIEW_DEBUG");
    overview_debug = debug && debug[0] == '1' && debug[1] == '\0';
    const uintptr_t *attributes = (const uintptr_t *)(fm_image + PLAYER_ATTRIBUTES_VTABLE);
    if (attributes[0x80 / 8] != fm_image + 0x76f9d8) {
        fputs("[FMPro] FM24 player overview roles skipped: attributes callback address\n", stderr);
        return;
    }
    const CallbackHook hooks[] = {
        {PLAYER_POSITIONS_VTABLE, 0x84045c, (uintptr_t)overview_positions_destroy},
        {PLAYER_POSITIONS_VTABLE + 0x08, 0x840460, (uintptr_t)overview_positions_delete},
        {PLAYER_POSITIONS_VTABLE + 0x30, 0x8171e4, (uintptr_t)overview_positions_event},
        {PLAYER_POSITIONS_VTABLE + 0x210, 0x8149bc, (uintptr_t)overview_positions_refresh},
        {PLAYER_OVERVIEW_VTABLE + 0x30, 0x80d600, (uintptr_t)overview_player_event},
        {PLAYER_ATTRIBUTES_VTABLE + 0x30, 0x76a270, (uintptr_t)overview_attributes_event},
        {PLAYER_ATTRIBUTES_VTABLE + 0x210, 0x76bc48, (uintptr_t)overview_attributes_refresh},
    };
    if (install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "player overview roles")) {
        fputs("[FMPro] FM24 player overview roles loaded\n", stderr);
    }
}

__attribute__((constructor)) static void install_right_slot_handler(void) {
    for (uint32_t index = 0; index < _dyld_image_count(); ++index) {
        const struct mach_header *header = _dyld_get_image_header(index);
        if (header && header->filetype == MH_EXECUTE &&
            supported_game((const struct mach_header_64 *)header)) {
            fm_image = (uintptr_t)header;
            break;
        }
    }
    if (!fm_image) {
        fputs("[FMPro] FM24 right tactics drag skipped: executable version\n", stderr);
        return;
    }
    original_label_event = NATIVE(WidgetEvent, 0x2e0e668);
    original_overview_event = NATIVE(WidgetEvent, 0x91a96c);
    original_left_card_event = NATIVE(WidgetEvent, 0x906210);
    original_left_pitch_event = NATIVE(WidgetEvent, 0x8d2674);
    original_left_pitch_base_event = NATIVE(WidgetEvent, 0x8d2c14);
    original_card_refresh = NATIVE(WidgetBoundRefresh, 0x901750);
    original_tactic_can_publish = NATIVE(TacticPredicate, 0x277644);
    original_tactic_is_match = NATIVE(TacticPredicate, 0x266890);
    const CallbackHook hooks[] = {
        {RIGHT_HANDLE_VTABLE + 0x30, 0x2e0e668, (uintptr_t)right_label_event},
        {OVERVIEW_VTABLE + 0x30, 0x91a96c, (uintptr_t)overview_event},
        {LEFT_CARD_VTABLE, 0x939360, (uintptr_t)native_card_destroy},
        {LEFT_CARD_VTABLE + 0x08, 0x939364, (uintptr_t)native_card_delete},
        {LEFT_CARD_VTABLE + 0x30, 0x906210, (uintptr_t)left_card_event},
        {LEFT_CARD_VTABLE + 0x210, 0x901750, (uintptr_t)native_card_refresh},
        {RATING_DIAL_VTABLE + 0x80, RATING_DIAL_SET_PROPERTY, (uintptr_t)native_rating_property},
        {LEFT_PITCH_VTABLE, 0x8ceea4, (uintptr_t)native_pitch_destroy},
        {LEFT_PITCH_VTABLE + 0x08, 0x8ceeb8, (uintptr_t)native_pitch_delete},
        {LEFT_PITCH_VTABLE + 0x30, 0x8d2674, (uintptr_t)left_pitch_event},
        {LEFT_PITCH_BASE_VTABLE, 0x8d3b34, (uintptr_t)native_pitch_base_destroy},
        {LEFT_PITCH_BASE_VTABLE + 0x08, 0x8d3b48, (uintptr_t)native_pitch_base_delete},
        {LEFT_PITCH_BASE_VTABLE + 0x30, 0x8d2c14, (uintptr_t)left_pitch_event},
        {TACTIC_VTABLE + 0x80, 0x266890, (uintptr_t)tactic_is_match},
        {TACTIC_VTABLE + 0x2d8, 0x277644, (uintptr_t)tactic_can_publish},
    };
    if (install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "right tactics drag")) {
        fputs("[FMPro] FM24 right tactics drag loaded\n", stderr);
    }
    install_player_overview_hooks();
    const CallbackHook profiles[] = {
        {0x4fd1860 + 0x210, 0x6ade58, (uintptr_t)staff_refresh},
    };
    install_callback_hooks(profiles, sizeof profiles / sizeof *profiles, "career profiles");
    install_tactics_role_hooks();
    install_role_views();
    install_team_instruction_hooks();
    install_training_role_hooks();
    install_progression_hooks();
    install_promises();
    install_single_tactic();
    install_phase_engine();
    install_inmatch();
    install_prematch_briefing();
}
