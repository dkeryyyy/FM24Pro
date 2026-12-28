#ifndef FMPRO_FM24_TRAINING_ROLES_NATIVE_H
#define FMPRO_FM24_TRAINING_ROLES_NATIVE_H

#include "fm24_training_roles.h"
#include "fm27_training_catalog_data.h"

#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

enum {
    TEAM_TRAINING_PERSON_VTABLE = 0x501efa8,
    TRAINING_PANEL_VTABLE = 0x4fef830,
    TRAINING_INFO_VTABLE = 0x4feecb0,
    TRAINING_IP_POPUP_VTABLE = 0x5084b08,
    TRAINING_FOCUS_POPUP_VTABLE = 0x50853c0,
    TRAINING_GENERIC_POPUP_VTABLE = 0x5197ad8,
    TRAINING_MENU_SOURCE_VTABLE = 0x5181a30,
    TRAINING_SKIN = FOURCC('f','m','T','R'),
    TRAINING_INBOX = FOURCC('f','m','T','J'),
    TRAINING_OOP_POPUP = FOURCC('f','m','O','T'),
    TRAINING_IP_EVENT = FOURCC('i','P','c','h'),
    TRAINING_OOP_EVENT = FOURCC('f','m','O','c'),
    TRAINING_FOCUS_EVENT = FOURCC('i','t','c','h'),
    TRAINING_ROLE_MASK = FOURCC('i','t','r','m'),
    TRAINING_POSITION = FOURCC('p','o','s','n'),  // Also used by the native STR0 reset item.
    TRAINING_CHOICE = FOURCC('f','m','T','c'),
    TRAINING_CHOICE_UID = FOURCC('f','m','T','u'),
    TRAINING_RENDERED_SELECTION = FOURCC('f','m','T','s'),
    TRAINING_RENDERED_FILTER = FOURCC('f','m','T','f'),
    TRAINING_RENDERED_STARS = FOURCC('f','m','T','r'),
    TRAINING_CAPTION = FOURCC('f','m','T','x'),
    TRAINING_CHECKED = FOURCC('t','i','c','k'),
    TRAINING_TEXT = FOURCC('t','e','x','t'),
    TRAINING_ICON = FOURCC('i','c','o','n'),
    TRAINING_ICON_ALIGNMENT = FOURCC('i','c','a','l'),
    TRAINING_ICON_LIST = FOURCC('i','c','0','L'),
    TRAINING_ICON_TEXT = FOURCC('i','T','X','T'),
    TRAINING_ICON_TINT = FOURCC('r','r','e','p'),
    TRAINING_ICON_SELECTED_TINT = FOURCC('r','b','e','p'),
    TRAINING_ITEM_ID = FOURCC('i','d',' ',' '),
    TRAINING_TEAM_DETAIL_LINK = 0x2f0,   // sptp, populated by the squad list's desc event
    TRAINING_PAGE_INFO_LINK = 0x1c8,     // ptst, shared by the team and profile screens
    TRAINING_PAGE_ATTRIBUTES_LINK = 0x1e0, // aptt
    TRAINING_INFO_IP_LINK = 0x2e8,       // itpu
    TRAINING_INFO_FOCUS_LINK = 0x318,    // itat
    TRAINING_MENU_OFFSET = 0x4f8,
    TRAINING_IP_TEAM = 0x658,
    TRAINING_IP_PLAYERS = 0x670,
    TRAINING_IP_MASK = 0x688,
    TRAINING_IP_POSITION = 0x690,
    TRAINING_IP_PROPERTY_ROUTER = 0x6a0,
    TRAINING_IP_MODE = 0x6b4,
    TRAINING_IP_ACTIVE = 0x6b6,
    TRAINING_FOCUS_AVAILABLE = 0x640,
    TRAINING_FOCUS_PLAYERS = 0x628,
    TRAINING_FOCUS_CURRENT = 0x668,
    TRAINING_FOCUS_MODE = 0x66d,
    TRAINING_FOCUS_ACTIVE = 0x66f,
    TRAINING_FOCUS_PROPERTY_ROUTER = 0x678,
    TRAINING_PAGE_MASK = 0x318,
};

typedef struct TrainingMenuItem TrainingMenuItem;
struct TrainingMenuItem {
    uintptr_t vtable;
    Fm24CompareRecord properties;
    _Atomic uint32_t references;
};
_Static_assert(offsetof(TrainingMenuItem, references) == 0x20, "native menu item");

typedef struct {
    TrainingMenuItem **begin, **end;
} TrainingMenuChildren;

typedef struct {
    // Only a player_training_panel owns the attribute links and page mask.
    // The inbox binds its single player directly to itpu via PTif.
    void *page, *ip, *oop, *focus;
} TrainingView;

typedef struct {
    Fm24TrainingPlayer player;
    const unsigned char *game;
    void *native_player;
    uint32_t person_index;
    unsigned rehab;
    bool goalkeeper, focus_active;
} TrainingContext;

typedef void (*TrainingAppendItem)(TrainingMenuItem *, TrainingMenuItem **);
typedef TrainingMenuItem *(*TrainingMakeItem)(void *, const Value *, uint32_t);
typedef TrainingMenuItem *(*TrainingMakeSubmenu)(void *, uint32_t);
typedef void (*TrainingDeleteItem)(TrainingMenuItem *);
typedef bool (*TrainingWidgetLink)(void *, void *, bool);
typedef void (*TrainingRefresh)(void *, const Value *, const Value *);
typedef bool (*TrainingRoleWeight)(int8_t, uint64_t, int8_t, uint8_t *);
typedef int8_t (*TrainingAttribute)(int);
typedef bool (*TrainingFocusHasAttribute)(int8_t, int8_t);
typedef uint8_t (*TrainingValueUByte)(const Value *);
typedef uint32_t (*TrainingValueUInt)(const Value *);
typedef bool (*TrainingValueBool)(const Value *);
typedef bool (*TrainingValueEqual)(const Value *, const Value *);
typedef void (*TrainingCopyProperty)(Fm24CompareRecord *, uint32_t, const Value *);
typedef Value *(*TrainingValueAlignment)(Value *, const int32_t *);
typedef Value *(*TrainingValueColor)(Value *, const void *);
typedef bool (*TrainingApplyAction)(void *, bool, const uint32_t *);
typedef bool (*TrainingRouterConfigured)(const void *);
typedef void (*TrainingOpenMenu)(void *, bool);
typedef bool (*TrainingMouseUp)(void *, Fm24CompareEvent *);
typedef void *(*TrainingEventTypes)(void);
typedef uint32_t (*TrainingEventType)(void *, const Value *);
typedef void (*TrainingGameEvent)(void *, const void *);

static _Thread_local bool training_refreshing;
static pthread_mutex_t training_save_lock = PTHREAD_MUTEX_INITIALIZER;
static bool training_debug;
#define TRAINING_TRACE(...) do { \
    if (__builtin_expect(training_debug, false)) { \
        fprintf(stderr, "[FMPro training] " __VA_ARGS__); \
    } \
} while (0)

static uintptr_t training_vtable(const void *object) {
    return object ? *(const uintptr_t *)object - fm_image : 0;
}

static Fm24TrainingSnapshot training_snapshot = FM24_TRAINING_SNAPSHOT_INIT;

static inline Fm24TrainingSelection training_progression_selection(
        const unsigned char *game, const void *database, Fm24TrainingPlayer player) {
    const Fm24TrainingSnapshotScope scope = {game, database, native_game_generation(game)};
    return fm24_training_snapshot_get_scoped(&training_snapshot, player, scope);
}

static struct {
    const unsigned char *game, *save_context;
    const void *database;
    uint32_t generation, career;
    uint64_t save_revision;
    char native_path[PATH_MAX], path[PATH_MAX];
    time_t last_stat;
    Fm24TrainingReadCache sidecar;
    unsigned load_depth;
    bool snapshot_dirty, progression_checked;
} training_save;

static bool training_enter(void) {
    if (training_refreshing) {
        return false;
    }
    training_refreshing = true;
    return true;
}

static void *training_host_for(void *widget) {
    for (void *parent = widget; parent; parent = widget_parent(parent)) {
        if (overview_class(parent, TRAINING_PANEL_VTABLE) || widget_id(parent) == TRAINING_INBOX) {
            return parent;
        }
    }
    return NULL;
}

static void *training_widget_link(void *owner, size_t offset, TrainingWidgetLink resolve) {
    unsigned char *link = (unsigned char *)owner + offset;
    void *widget = NULL;
    if (resolve(link, owner, true)) {
        memcpy(&widget, link, sizeof widget);
    }
    return widget;
}

static bool training_view(void *host, TrainingView *view) {
    void *page = overview_class(host, TRAINING_PANEL_VTABLE) ? host : NULL;
    if (!page && (!host || widget_id(host) != TRAINING_INBOX)) {
        return false;
    }
    void *info = page ? training_widget_link(page, TRAINING_PAGE_INFO_LINK,
                                             NATIVE(TrainingWidgetLink, 0x2ec7cfc)) : host;
    if (page && !overview_class(info, TRAINING_INFO_VTABLE)) {
        TRAINING_TRACE("training_view: ptst link +0x1c8 vtable=0x%lx (page id=0x%08x)\n",
            training_vtable(info), widget_id(page));
        return false;
    }
    void *oop = find_descendant(info, TRAINING_OOP_POPUP);
    if (!overview_class(oop, TRAINING_GENERIC_POPUP_VTABLE)) {
        TRAINING_TRACE("training_view: fmOT vtable=0x%lx\n", training_vtable(oop));
        return false;
    }
    if (!find_descendant(info, TRAINING_SKIN)) {
        TRAINING_TRACE("training_view: fmTR marker missing\n");
        return false;
    }
    void *ip = page ? training_widget_link(info, TRAINING_INFO_IP_LINK,
                                           NATIVE(TrainingWidgetLink, 0x2ec8140)) : NULL;
    if (!overview_class(ip, TRAINING_IP_POPUP_VTABLE)) {
        ip = find_descendant(info, FOURCC('i','t','p','u'));
    }
    void *focus = find_descendant(info, FOURCC('i','t','a','t'));
    if (!overview_class(ip, TRAINING_IP_POPUP_VTABLE)) {
        TRAINING_TRACE("training_view: itpu vtable=0x%lx\n", training_vtable(ip));
        return false;
    }
    if (!overview_class(focus, TRAINING_FOCUS_POPUP_VTABLE)) {
        TRAINING_TRACE("training_view: itat vtable=0x%lx\n", training_vtable(focus));
        return false;
    }
    *view = (TrainingView){.page = page, .ip = ip, .oop = oop, .focus = focus};
    return true;
}

static int32_t training_single_player(const void *popup, size_t offset) {
    const Fm24CompareList *players = (const void *)((const unsigned char *)popup + offset);
    if (players->storage[1] - players->storage[0] != sizeof(void *)) {
        return -1;
    }
    return property_integer(NATIVE(ListAt, 0x431d518)(players, 0));
}

static bool training_context(const TrainingView *view, TrainingContext *context) {
    const unsigned char *ip = view->ip, *focus = view->focus;
    const unsigned char *game = native_game();
    if (!game) {
        TRAINING_TRACE("training_context: no active game\n");
        return false;
    }
    uint32_t team_ref;
    memcpy(&team_ref, ip + TRAINING_IP_TEAM, sizeof team_ref);
    const uint32_t team_index = team_ref & 0x7fffff;
    const void *team = person_index((int32_t)team_index)
        ? NATIVE(FindPerson, 0x350f908)((int32_t)team_index) : NULL;
    if (!team || !human_team(team)) {
        TRAINING_TRACE("training_context: Ttea=0x%08x %s\n", team_ref,
            team ? "is not human-controlled" : "does not resolve to a team");
        return false;
    }
    const int32_t index = training_single_player(ip, TRAINING_IP_PLAYERS);
    if (!person_index(index)) {
        TRAINING_TRACE("training_context: itpu +0x670 has no single valid player (index=%d)\n", index);
        return false;
    }
    const uint32_t reference = view->page ?
        overview_player_reference(NATIVE(BoundObject, 0x2d16b70)(view->page, 0)) : 0;
    if (reference && (reference & 0x7fffff) != (uint32_t)index) {
        TRAINING_TRACE("training_context: bound page reference=0x%08x, itpu index=%d\n", reference, index);
        return false;
    }
    void *person = NATIVE(FindPerson, 0x34c710c)(index);
    *context = (TrainingContext){.game = game, .person_index = (uint32_t)index};
    context->player.uid = native_person_uid(person);
    if (!context->player.uid) {
        TRAINING_TRACE("training_context: person index=%d has no UID\n", index);
        return false;
    }
    memcpy(&context->player.team, (const unsigned char *)team + 8, sizeof context->player.team);
    memcpy(&context->player.career, game + 0x90, sizeof context->player.career);
    context->native_player = METHOD(PersonPlayer, person, 0x6a8)(person);
    const int8_t *positions = overview_live_positions(context->native_player);
    context->goalkeeper = positions && positions[FM_POSITION_GK] >= 15;

    const int32_t focus_index = training_single_player(focus, TRAINING_FOCUS_PLAYERS);
    context->focus_active = focus[TRAINING_FOCUS_ACTIVE] && focus_index == index;
    if (!context->focus_active) {
        TRAINING_TRACE("training_context: itat +0x66f=%u, focus index=%d, position index=%d\n",
            focus[TRAINING_FOCUS_ACTIVE], focus_index, index);
    } else if (NATIVE(ValueIsList, 0x4320d00)((const Value *)(focus + TRAINING_FOCUS_AVAILABLE))) {
        // FM24's itpt list is already filtered for the player's rehabilitation state.
        const Fm24CompareList *available = NATIVE(ValueList, 0x43209e0)(
            (const Value *)(focus + TRAINING_FOCUS_AVAILABLE));
        const size_t count = (available->storage[1] - available->storage[0]) / sizeof(void *);
        for (size_t i = 0; i < count; ++i) {
            const int focus_id = NATIVE(OverviewValueByte, 0x4320848)(NATIVE(ListAt, 0x431d518)(available, i));
            if (focus_id >= 0 && focus_id < 5) {
                context->rehab |= 1U << focus_id;
            }
        }
    } else {
        TRAINING_TRACE("training_context: itat +0x640 itpt is not a List\n");
    }
    return true;
}

static bool training_same_world(const unsigned char *game, const void *database,
                                uint32_t generation, uint32_t career) {
    return training_save.game == game && training_save.database == database &&
        training_save.generation == generation && training_save.career == career;
}

static void training_reset_sidecar(const unsigned char *game, const void *database,
                                   uint32_t generation, uint32_t career) {
    const Fm24TrainingSnapshotScope scope = {game, database, generation};
    fm24_training_reset_cache(&training_save.sidecar);
    training_save.game = game;
    training_save.generation = generation;
    training_save.career = career;
    training_save.database = database;
    training_save.save_context = NULL;
    training_save.native_path[0] = '\0';
    training_save.path[0] = '\0';
    training_save.progression_checked = false;
    training_save.snapshot_dirty = !fm24_training_snapshot_publish_scoped(
        &training_snapshot, NULL, scope);
}

static const Fm24TrainingRoles *training_sidecar(const unsigned char *game, bool check_now) {
    if (training_save.load_depth) {
        return NULL;
    }
    const uint32_t generation = native_game_generation(game);
    const void *database = *(const void *const *)(fm_image + 0x5302518);
    const Fm24TrainingSnapshotScope scope = {game, database, generation};
    uint32_t career = 0;
    if (game) {
        memcpy(&career, game + 0x90, sizeof career);
    }
    if (!training_same_world(game, database, generation, career)) {
        training_reset_sidecar(game, database, generation, career);
    }
    const unsigned char *context = game ? NATIVE(ActiveSaveContext, 0x3490054)() : NULL;
    const unsigned char *string = context ? *(const unsigned char *const *)(context + 0x20) : NULL;
    const char *native_path = string ? (const char *)string + sizeof(uint32_t) : "";
    const uint64_t revision = atomic_load_explicit(&local_save_revision, memory_order_relaxed);
    const bool path_changed = training_save.save_context != context ||
        training_save.save_revision != revision ||
        strncmp(training_save.native_path, native_path, sizeof training_save.native_path) != 0;
    if (game && (path_changed || !training_save.path[0])) {
        char save_path[PATH_MAX], sidecar[PATH_MAX];
        if (resolve_local_save_path(save_path) && fm24_training_path(save_path, sidecar)) {
            if (strcmp(training_save.path, sidecar) != 0) {
                if (training_save.path[0] &&
                    !fm24_training_save_as(training_save.path, sidecar, career)) {
                    fputs("[FMPro] Could not copy individual training to the new save\n", stderr);
                    TRAINING_TRACE("training_sidecar: Save As copy failed\n");
                    return NULL;
                }
                fm24_training_reset_cache(&training_save.sidecar);
                strlcpy(training_save.path, sidecar, sizeof training_save.path);
                check_now = true;
            }
            training_save.save_context = context;
            training_save.save_revision = revision;
            strlcpy(training_save.native_path, native_path, sizeof training_save.native_path);
        } else {
            TRAINING_TRACE("training_sidecar: could not resolve sidecar path (context=%p, name=%s)\n",
                (const void *)context, native_path);
            return NULL;
        }
    }
    if (training_save.path[0]) {
        struct timespec now;
        const bool has_time = clock_gettime(CLOCK_MONOTONIC, &now) == 0;
        if (check_now || !has_time || now.tv_sec != training_save.last_stat) {
            if (has_time) {
                training_save.last_stat = now.tv_sec;
            }
            if (fm24_training_refresh_cache(training_save.path, &training_save.sidecar)) {
                training_save.snapshot_dirty = true;
                TRAINING_TRACE("training_sidecar: %s, rows=%zu (%s)\n",
                    training_save.sidecar.valid ? (training_save.sidecar.exists ? "loaded" : "empty, file absent") : "invalid",
                    training_save.sidecar.data.count, training_save.path);
            }
        }
    }
    const Fm24TrainingRoles *data = training_save.sidecar.valid ? &training_save.sidecar.data : NULL;
    if (training_save.snapshot_dirty &&
        fm24_training_snapshot_publish_scoped(&training_snapshot, data, scope)) {
        training_save.snapshot_dirty = false;
    }
    if (!data) {
        TRAINING_TRACE("training_sidecar: no valid cache (game=%p checked=%d exists=%d)\n",
            (const void *)game, training_save.sidecar.checked, training_save.sidecar.exists);
    }
    return data;
}

static void training_progression_prepare(const unsigned char *game, const void *database,
                                         uint32_t generation, uint32_t career) {
    if (!game || !database) {
        return;
    }
    pthread_mutex_lock(&training_save_lock);
    const bool needs_snapshot = !training_same_world(game, database, generation, career) ||
        (!training_save.progression_checked &&
         (!training_save.sidecar.checked || training_save.snapshot_dirty));
    if (!training_save.load_depth && needs_snapshot && game == native_game() &&
        database == *(const void *const *)(fm_image + 0x5302518) &&
        generation == native_game_generation(game)) {
        // Give the first batch one retry if LGOK could not resolve the path.
        // Later save-watch and UI notifications can finish an unresolved load.
        training_sidecar(game, true);
        training_save.progression_checked = true;
    }
    pthread_mutex_unlock(&training_save_lock);
}

typedef struct {
    bool has_ip, has_oop, has_focus;
    Fm24TrainingRole ip, oop;
    int focus;
    char path[PATH_MAX];
} TrainingPlayerState;

static bool training_load_state(const unsigned char *game, bool check_now,
                                Fm24TrainingPlayer player, TrainingPlayerState *out) {
    pthread_mutex_lock(&training_save_lock);
    const Fm24TrainingRoles *data = training_sidecar(game, check_now);
    const bool ok = data != NULL;
    if (ok && out) {
        *out = (TrainingPlayerState){.focus = FM24_TRAINING_FOCUS_NONE};
        const Fm24TrainingRole *ip = fm24_training_lookup(data, player, FM27_IN_POSSESSION);
        if (ip) {
            out->has_ip = true;
            out->ip = *ip;
        }
        const Fm24TrainingRole *oop = fm24_training_lookup(data, player, FM27_OUT_OF_POSSESSION);
        if (oop) {
            out->has_oop = true;
            out->oop = *oop;
        }
        out->has_focus = fm24_training_focus(data, player, &out->focus);
        strlcpy(out->path, training_save.path, sizeof out->path);
    }
    pthread_mutex_unlock(&training_save_lock);
    return ok;
}

static void training_local_save_changed(void) {
    pthread_mutex_lock(&training_save_lock);
    training_sidecar(native_game(), true);
    pthread_mutex_unlock(&training_save_lock);
}

static void training_game_event(void *receiver, const void *event) {
    uint32_t id;
    memcpy(&id, (const unsigned char *)event + 0xc, sizeof id);
    const bool loaded = id == FOURCC('L', 'G', 'O', 'K');
    if (loaded) {
        engine_reset_board();
        progression_save_loaded();
        pthread_mutex_lock(&training_save_lock);
        ++training_save.load_depth;
        // A reload can reuse a world and career. Clear its old path before
        // any UI refresh so the load cannot copy a sidecar as Save As would.
        training_reset_sidecar(NULL, NULL, 0, 0);
        pthread_mutex_unlock(&training_save_lock);
    }
    NATIVE(TrainingGameEvent, 0x210228)(receiver, event);
    if (loaded) {
        pthread_mutex_lock(&training_save_lock);
        const bool complete = --training_save.load_depth == 0;
        if (complete) training_sidecar(native_game(), true);
        pthread_mutex_unlock(&training_save_lock);
        if (complete) {
            lock_primary_on_load();
            engine_load_board();
        }
    }
}

static void training_game_event_sink(void *receiver, const void *event) {
    training_game_event((unsigned char *)receiver - 0x4a8, event);
}

static void install_training_save_load_hooks(void) {
    const uint32_t *entry = (const uint32_t *)(fm_image + 0x210228);
    const uint32_t *event = (const uint32_t *)(fm_image + 0x210418);
    const uint32_t *thunk = (const uint32_t *)(fm_image + 0x211f1c);
    if (entry[0] != 0xa9bb6ffc || entry[9] != 0xb9400c28 ||
        event[0] != 0x5289e969 || event[1] != 0x72a988e9 || event[2] != 0x6b09011f ||
        event[3] != 0x540065c1 || thunk[0] != 0xd112a000 || thunk[1] != 0x17fff8c2) {
        fputs("[FMPro] FM24 training save-load callbacks skipped: instruction words\n", stderr);
        return;
    }
    const CallbackHook hooks[] = {
        {0x4f51558, 0x210228, (uintptr_t)training_game_event},
        {0x4f51618, 0x211f1c, (uintptr_t)training_game_event_sink},
    };
    install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "training save-load callbacks");
}

static uint32_t training_unsigned(const void *record, uint32_t key) {
    const Value *value = record_property(record, key);
    return value ? NATIVE(TrainingValueUInt, 0x432090c)(value) : 0;
}

static uint64_t training_mask(const void *record) {
    const Value *value = record_property(record, TRAINING_ROLE_MASK);
    return value ? NATIVE(ValueUInt64, 0x4320944)(value) : 0;
}

static void training_record_integer(Fm24CompareRecord *record, uint32_t key, uint32_t integer) {
    Value value;
    NATIVE(Fm24ComparePropertyUInt, 0x431fcc8)(&value, integer);
    NATIVE(RecordSet, 0x4317874)(record, key, &value);
    destroy_value(&value);
}

static void training_record_checked(TrainingMenuItem *item, bool checked) {
    const Value *current = record_property(&item->properties, TRAINING_CHECKED);
    if (current ? NATIVE(TrainingValueBool, 0x4320834)(current) == checked : !checked) {
        return;
    }
    Value value;
    NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, checked);
    NATIVE(RecordSet, 0x4317874)(&item->properties, TRAINING_CHECKED, &value);
    destroy_value(&value);
}

static TrainingMenuItem *training_root(void *popup) {
    TrainingMenuItem *root;
    memcpy(&root, (unsigned char *)popup + TRAINING_MENU_OFFSET, sizeof root);
    if (!root || root->vtable != fm_image + TRAINING_MENU_SOURCE_VTABLE) {
        TRAINING_TRACE("menu source: id=0x%08x +0x4f8 vtable=0x%lx\n", widget_id(popup), training_vtable(root));
        return NULL;
    }
    return root;
}

static bool training_submenu(const TrainingMenuItem *item) {
    return item && item->vtable == fm_image + TRAINING_MENU_SOURCE_VTABLE;
}

static TrainingMenuChildren *training_children(TrainingMenuItem *item) {
    return (void *)((unsigned char *)item + 0x38);
}

static void training_release_item(TrainingMenuItem *item) {
    if (atomic_fetch_sub_explicit(&item->references, 1, memory_order_acq_rel) == 1) {
        METHOD(TrainingDeleteItem, item, 0x08)(item);
    }
}

typedef struct {
    uint64_t mask;
    Fm24TrainingHighlights highlights;
} TrainingNativeRole;

static Fm24TrainingHighlights training_native_highlights(uint64_t mask) {
    static TrainingNativeRole cache[128];
    static size_t cached;
    for (size_t i = 0; i < cached; ++i) {
        if (cache[i].mask == mask) {
            return cache[i].highlights;
        }
    }
    Fm24TrainingHighlights highlights = {0};
    for (unsigned i = 0; i < FM24_OVERVIEW_ATTRIBUTE_COUNT; ++i) {
        const int attribute = NATIVE(TrainingAttribute, 0x48314a4)((int)i);
        uint8_t key = 0;
        if (NATIVE(TrainingRoleWeight, 0x4830580)((int8_t)attribute, mask, -1, &key)) {
            if (key) {
                highlights.key |= UINT64_C(1) << i;
            } else {
                highlights.preferable |= UINT64_C(1) << i;
            }
        }
    }
    if (cached < sizeof cache / sizeof *cache) {
        cache[cached++] = (TrainingNativeRole){mask, highlights};
    }
    return highlights;
}

static size_t training_native_roles(TrainingMenuItem *submenu, TrainingNativeRole *roles,
                                    size_t count, size_t capacity, unsigned depth) {
    TrainingMenuChildren *children = training_children(submenu);
    for (TrainingMenuItem **row = children->begin; row != children->end && count < capacity; ++row) {
        TrainingMenuItem *item = *row;
        if (training_submenu(item) && depth) {
            count = training_native_roles(item, roles, count, capacity, depth - 1);
        } else if (item && !training_submenu(item)) {
            const uint64_t mask = training_mask(&item->properties);
            if (!mask) {
                continue;
            }
            roles[count++] = (TrainingNativeRole){mask, training_native_highlights(mask)};
        }
    }
    return count;
}

typedef struct {
    OverviewRatings ratings;
    Fm27StarContext stars;
    OverviewPrimaryStars primary;
    unsigned reference[FM27_PHASE_COUNT];
    uint32_t person_index;
} TrainingRatings;

static TrainingRatings training_ratings(const TrainingContext *context) {
    TrainingRatings result = {.person_index = context->person_index};
    // The training menu rates multiple positions from this one live snapshot.
    overview_live_ratings(context->native_player, 0, &result.ratings);
    if (result.ratings.live_attributes) {
        const void *human = overview_active_human();
        const void *team = overview_viewer_team(human);
        const void *club = team ? overview_field_pointer(team, 0x30) : NULL;
        if (club) {
            result.stars = overview_star_context(&result.ratings, human, club);
            result.primary = overview_primary_stars(&result.ratings, team);
            for (unsigned phase = 0; phase < FM27_PHASE_COUNT; ++phase) {
                result.reference[phase] = fm27_role_reference(result.ratings.attributes,
                    result.ratings.positions, (Fm27RolePhase)phase);
            }
        }
    }
    return result;
}

static void training_rate_roles(Fm24TrainingMenuRole *rows, size_t count, const TrainingRatings *input) {
    const OverviewRatings *ratings = &input->ratings;
    if (!ratings->live_attributes) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        Fm24TrainingMenuRole *row = &rows[i];
        const uint32_t position = row->position;
        const int rating = overview_position_rating(ratings->positions, NULL, position);
        if (rating < 0 || rating > FM24_RATING_MAX) {
            continue;
        }
        const unsigned familiarity = (unsigned)rating;
        const Fm27RolePhase phase = row->role->phase;
        row->score = fm27_role_suitability(row->role, ratings->attributes, position,
                                          ratings->positions, familiarity);
        if (input->stars.baseline) {
            const unsigned star_familiarity = overview_star_familiarity(ratings, position);
            const unsigned ability = fm27_role_ability(row->role, row->score, familiarity,
                                                        input->reference[phase], ratings->current_ability);
            const OverviewPrimaryStars primary = input->primary;
            const unsigned score = phase == FM27_IN_POSSESSION ?
                ability * fm27_role_familiarity_multiplier(star_familiarity, true) :
                fm27_oop_star_score(ability, primary.actual, primary.scout, primary.position,
                                    position, familiarity, star_familiarity);
            row->stars = fm27_role_star_range(score, input->person_index, &input->stars);
        }
    }
    fm24_training_sort_menu_roles(rows, count);
}

static uint64_t training_nearest_mask(const Fm27Role *role, const TrainingNativeRole *native,
                                      size_t count) {
    const Fm24TrainingHighlights attributes = fm24_training_highlights(role, NULL, 0);
    uint64_t best = native[0].mask;
    uint64_t best_score = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint64_t score = fm24_training_similarity(attributes, native[i].highlights);
        if (score > best_score) {
            best = native[i].mask;
            best_score = score;
        }
    }
    return best;
}

static TrainingMenuItem *training_make_leaf(const char *label, uint32_t event, uint32_t token,
                                             uint32_t uid, bool checked) {
    void *storage = NATIVE(GameAllocate, 0x9100)(0x38);
    if (!storage) {
        return NULL;
    }
    Value value;
    NATIVE(ValueString, 0x431fe60)(&value, label);
    TrainingMenuItem *item = NATIVE(TrainingMakeItem, 0x2cd34f0)(
        storage, &value, FOURCC('f','t','0','0') + token);
    destroy_value(&value);
    atomic_store_explicit(&item->references, 1, memory_order_relaxed);
    training_record_integer(&item->properties, FOURCC('e','v','i','d'), event);
    training_record_integer(&item->properties, TRAINING_CHOICE, token);
    training_record_integer(&item->properties, TRAINING_CHOICE_UID, uid);
    training_record_checked(item, checked);
    return item;
}

static TrainingMenuItem *training_make_group(uint32_t id) {
    // Pair the native submenu allocator and constructor used by 0x2cd3ca8.
    void *storage = NATIVE(GameAllocate, 0x24f8)(0x60);
    if (!storage) {
        return NULL;
    }
    TrainingMenuItem *item = NATIVE(TrainingMakeSubmenu, 0x2cd3984)(storage, id);
    atomic_store_explicit(&item->references, 1, memory_order_relaxed);
    return item;
}

static void training_record_string(Fm24CompareRecord *record, uint32_t key, const char *text) {
    Value value;
    NATIVE(ValueString, 0x431fe60)(&value, text);
    NATIVE(RecordSet, 0x4317874)(record, key, &value);
    destroy_value(&value);
}

static void training_add_item(TrainingMenuItem *parent, TrainingMenuItem *item) {
    NATIVE(TrainingAppendItem, 0x2cd3dc4)(parent, &item);
    training_release_item(item);
}

static void training_replace_children(TrainingMenuItem *root, TrainingMenuItem **items, size_t count,
                                       bool complete) {
    if (complete) {
        NATIVE(WidgetRefresh, 0x2cd6048)(root);
    }
    for (size_t i = 0; i < count; ++i) {
        if (complete) {
            training_add_item(root, items[i]);
        } else {
            training_release_item(items[i]);
        }
    }
}

enum {
    TRAINING_ROLE_TOKENS = sizeof fm27_roles / sizeof *fm27_roles,
    TRAINING_CLEAR_OOP = TRAINING_ROLE_TOKENS + 1,
};

static uint32_t training_role_token(const Fm27Role *role) {
    return role ? (uint32_t)(role - fm27_roles) + 1 : 0;
}

static uint32_t training_star_codes(Fm27StarRange stars) {
    return ((uint32_t)stars.lower << 8) | stars.upper;
}

static void training_icon_append(Fm24CompareList *list, const char *path) {
    Fm24CompareRecord record;
    Value value;
    NATIVE(RecordInit, 0x4316534)(&record);
    training_record_string(&record, TRAINING_ICON, path);
    NATIVE(ValueMoveRecord, 0x4320490)(&value, &record);
    NATIVE(Fm24CompareListAppend, 0x431d808)(list, &value);
    destroy_value(&value);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&record);
}

static void training_role_stars(Fm24CompareRecord *record, Fm27StarRange stars, bool checked) {
    // Stock 0xeea6a8 decodes paNS and uses its upper byte as the single strip's asset number.
    char path[64];
    snprintf(path, sizeof path, "icons/custom/role rating/stars/%u", (unsigned)stars.upper);
    Fm24CompareList icons;
    NATIVE(Fm24CompareListInit, 0x431d21c)(&icons);
    training_icon_append(&icons, path);
    if (checked) {
        training_icon_append(&icons, "icons/16px/tick");
    }
    const int32_t alignment = 4;
    Value value;
    NATIVE(TrainingValueAlignment, 0x4321970)(&value, &alignment);
    NATIVE(RecordSet, 0x4317874)(record, TRAINING_ICON_ALIGNMENT, &value);
    destroy_value(&value);
    NATIVE(Fm24ComparePropertyList, 0x431ff38)(&value, &icons);
    NATIVE(RecordSet, 0x4317874)(record, TRAINING_ICON_LIST, &value);
    destroy_value(&value);
    NATIVE(Fm24CompareListDestroy, 0x431d2dc)(&icons);
    training_record_integer(record, TRAINING_RENDERED_STARS, training_star_codes(stars));
}

static TrainingMenuItem *training_make_role(const Fm24TrainingMenuRole *row, uint32_t event,
                                            uint32_t uid, bool checked, uint64_t native_mask) {
    const Fm27Role *role = row->role;
    TrainingMenuItem *item = training_make_leaf(role->name.chinese, event, training_role_token(role),
                                                uid, checked && !row->stars.upper);
    if (!item) {
        return NULL;
    }
    training_record_integer(&item->properties, TRAINING_POSITION, row->position);
    if (row->stars.upper) {
        training_role_stars(&item->properties, row->stars, checked);
        training_record_integer(&item->properties, TRAINING_RENDERED_SELECTION, checked);
    }
    if (event == TRAINING_IP_EVENT) {
        Value value;
        NATIVE(Fm24ComparePropertyUInt64, 0x431fd2c)(&value, native_mask);
        NATIVE(RecordSet, 0x4317874)(&item->properties, TRAINING_ROLE_MASK, &value);
        destroy_value(&value);
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&value, true);
        NATIVE(RecordSet, 0x4317874)(&item->properties, FOURCC('d','i','t','i'), &value);
        destroy_value(&value);
    }
    return item;
}

static bool training_selected(const Fm24TrainingRole *choice, const Fm27Role *role, uint32_t position) {
    return choice && choice->position == position && choice->role_id == role->role_id;
}

static bool training_role_row_matches(const TrainingMenuItem *item, const Fm24TrainingMenuRole *row,
                                      uint32_t uid, bool checked) {
    if (!item || training_submenu(item)) {
        return false;
    }
    const Fm24CompareRecord *record = &item->properties;
    if (training_unsigned(record, TRAINING_CHOICE) != training_role_token(row->role) ||
        training_unsigned(record, TRAINING_CHOICE_UID) != uid ||
        training_unsigned(record, TRAINING_POSITION) != row->position ||
        training_unsigned(record, TRAINING_RENDERED_STARS) != training_star_codes(row->stars)) {
        return false;
    }
    if (row->stars.upper) {
        return training_unsigned(record, TRAINING_RENDERED_SELECTION) == (uint32_t)checked;
    }
    const Value *tick = record_property(record, TRAINING_CHECKED);
    return (tick && NATIVE(TrainingValueBool, 0x4320834)(tick)) == checked;
}

static size_t training_ip_roles(uint32_t position, Fm24TrainingMenuRole rows[FM27_ROLE_MENU_MAX],
                                const TrainingRatings *ratings) {
    const Fm27RolePosition *slot;
    const Fm27RoleMenu *menu = fm24_training_menu(FM27_IN_POSSESSION, position, &slot);
    if (!menu) {
        return 0;
    }
    for (size_t i = 0; i < menu->count; ++i) {
        rows[i] = (Fm24TrainingMenuRole){
            .role = &fm27_roles[slot->candidates[menu->rows[i]].role_index], .position = position,
        };
    }
    training_rate_roles(rows, menu->count, ratings);
    return menu->count;
}

static size_t training_make_ip_roles(TrainingMenuItem **replacement, const Fm24TrainingMenuRole *rows,
                                    size_t count, TrainingMenuItem *const *old, size_t old_count,
                                    uint32_t uid, const Fm24TrainingRole *selected) {
    TrainingNativeRole native[64];
    size_t native_count = 0;
    for (size_t i = 0; i < old_count && native_count < sizeof native / sizeof *native; ++i) {
        TrainingMenuItem *item = old[i];
        if (training_submenu(item)) {
            native_count = training_native_roles(item, native, native_count, sizeof native / sizeof *native, 1);
        } else if (item) {
            const uint64_t mask = training_mask(&item->properties);
            if (mask) {
                native[native_count++] = (TrainingNativeRole){mask, training_native_highlights(mask)};
            }
        }
    }
    if (!native_count) {
        return 0;
    }
    size_t built = 0;
    for (; built < count; ++built) {
        const Fm24TrainingMenuRole *role = &rows[built];
        uint64_t mask = 0;
        // A later suitability or selection update must preserve the original native bridge.
        for (size_t i = 0; i < old_count; ++i) {
            if (old[i] && training_unsigned(&old[i]->properties, TRAINING_CHOICE) == training_role_token(role->role)) {
                mask = training_mask(&old[i]->properties);
                break;
            }
        }
        if (!mask) {
            mask = training_nearest_mask(role->role, native, native_count);
        }
        replacement[built] = training_make_role(role, TRAINING_IP_EVENT, uid,
                                               training_selected(selected, role->role, role->position), mask);
        if (!replacement[built]) {
            break;
        }
    }
    return built;
}

static void training_rewrite_ip_position(TrainingMenuItem *group, uint32_t position, uint32_t uid,
                                         const Fm24TrainingRole *selected, const TrainingRatings *ratings) {
    Fm24TrainingMenuRole roles[FM27_ROLE_MENU_MAX];
    const size_t count = training_ip_roles(position, roles, ratings);
    if (!count) {
        return;
    }
    const TrainingMenuChildren *children = training_children(group);
    const size_t old_count = children->begin ? (size_t)(children->end - children->begin) : 0;
    size_t matched = 0;
    while (matched < count && matched < old_count &&
           training_role_row_matches(children->begin[matched], &roles[matched], uid,
                                     training_selected(selected, roles[matched].role, position))) {
        ++matched;
    }
    if (matched == count && matched == old_count) {
        return;
    }
    TrainingMenuItem *replacement[FM27_ROLE_MENU_MAX];
    const size_t built = training_make_ip_roles(replacement, roles, count, children->begin, old_count, uid, selected);
    training_replace_children(group, replacement, built, built == count);
    if (built == count && selected && !record_property(&group->properties, TRAINING_ICON)) {
        training_record_checked(group, selected->position == position);
    }
    TRAINING_TRACE("itpu: uid=%u position=0x%08x roles=%zu/%zu top_stars=%u\n",
        uid, position, built, count, roles[0].stars.upper);
}

static bool training_gk_ip_item(const TrainingMenuItem *item) {
    if (!item) {
        return false;
    }
    return training_submenu(item) ? training_unsigned(&item->properties, TRAINING_ITEM_ID) == 1 :
        training_unsigned(&item->properties, TRAINING_POSITION) == 1 && training_mask(&item->properties);
}

static void training_rewrite_ip_goalkeeper(TrainingMenuItem *root, uint32_t uid,
                                           const Fm24TrainingRole *selected, const TrainingRatings *ratings) {
    Fm24TrainingMenuRole roles[FM27_ROLE_MENU_MAX];
    const size_t count = training_ip_roles(1, roles, ratings);
    const TrainingMenuChildren *children = training_children(root);
    TrainingMenuItem *native[FM27_ROLE_MENU_MAX];
    size_t found = 0, matched = 0;
    for (TrainingMenuItem **it = children->begin; it != children->end; ++it) {
        if (training_gk_ip_item(*it)) {
            if (found == sizeof native / sizeof *native) {
                return;
            }
            native[found] = *it;
            if (found < count && training_role_row_matches(*it, &roles[found], uid,
                                                           training_selected(selected, roles[found].role, 1))) {
                ++matched;
            }
            ++found;
        }
    }
    if (!found || !count || (found == count && matched == count)) {
        return;
    }
    // The native GK group is the only position group. Preserve its stock clear row and separators.
    TrainingMenuItem *replacement[FM27_ROLE_MENU_MAX + 4];
    const size_t old_count = children->begin ? (size_t)(children->end - children->begin) : 0;
    if (old_count - found + count > sizeof replacement / sizeof *replacement) {
        return;
    }
    TrainingMenuItem *gk[FM27_ROLE_MENU_MAX];
    const size_t built = training_make_ip_roles(gk, roles, count, native, found, uid, selected);
    if (built != count) {
        training_replace_children(root, gk, built, false);
    } else {
        size_t rows = 0;
        for (TrainingMenuItem **it = children->begin; it != children->end; ++it) {
            TrainingMenuItem *item = *it;
            if (item == native[0]) {
                memcpy(replacement + rows, gk, count * sizeof *gk);
                rows += count;
            } else if (item && !training_gk_ip_item(item)) {
                atomic_fetch_add_explicit(&item->references, 1, memory_order_relaxed);
                replacement[rows++] = item;
            }
        }
        training_replace_children(root, replacement, rows, true);
    }
    TRAINING_TRACE("itpu: uid=%u goalkeeper roles=%zu/%zu top_stars=%u\n",
        uid, built, count, roles[0].stars.upper);
}

static void training_rewrite_ip_menu(TrainingMenuItem *root, const TrainingContext *context,
                                     const Fm24TrainingRole *selected, uint64_t native_mask,
                                     const TrainingRatings *ratings) {
    if (!root) {
        TRAINING_TRACE("itpu: missing menu source at +0x4f8\n");
        return;
    }
    const uint32_t uid = context->player.uid;
    const TrainingMenuChildren *children = training_children(root);
    for (TrainingMenuItem **row = children->begin; row != children->end; ++row) {
        if (!*row) {
            continue;
        }
        const uint32_t position = training_unsigned(&(*row)->properties, TRAINING_ITEM_ID);
        if (!context->goalkeeper && position && training_submenu(*row)) {
            training_rewrite_ip_position(*row, position, uid, selected, ratings);
        } else if (position == FOURCC('S','T','R','0')) {
            training_record_checked(*row, !selected && !native_mask);
        }
    }
    if (context->goalkeeper) {
        training_rewrite_ip_goalkeeper(root, uid, selected, ratings);
    }
}

static bool training_same_menu(TrainingMenuItem *root, uint32_t uid, uint32_t selection, uint32_t filter) {
    const TrainingMenuChildren *children = training_children(root);
    return children->begin != children->end && *children->begin &&
        training_unsigned(&(*children->begin)->properties, TRAINING_CHOICE) &&
        training_unsigned(&root->properties, TRAINING_CHOICE_UID) == uid &&
        training_unsigned(&root->properties, TRAINING_RENDERED_SELECTION) == selection &&
        training_unsigned(&root->properties, TRAINING_RENDERED_FILTER) == filter;
}

static void training_mark_menu(TrainingMenuItem *root, uint32_t uid, uint32_t selection, uint32_t filter) {
    training_record_integer(&root->properties, TRAINING_CHOICE_UID, uid);
    training_record_integer(&root->properties, TRAINING_RENDERED_SELECTION, selection);
    training_record_integer(&root->properties, TRAINING_RENDERED_FILTER, filter);
}

typedef struct {
    TrainingMenuItem *source;
    uint32_t position;
    const char *fallback;
    unsigned base;
} TrainingPositionRow;

// Used only if the native player position list has not been bound yet.
static const char *const training_position_fallback[FM27_BASE_POSITION_COUNT - 1] = {
    "后卫 (右)", "后卫 (左)", "后卫 (中)", "边翼卫 (右)", "边翼卫 (左)", "防守型中场",
    "中场 (右)", "中场 (左)", "中场 (中)", "进攻型中场 (右)", "进攻型中场 (左)",
    "进攻型中场 (中)", "前锋 (中)",
};

static size_t training_position_rows(TrainingMenuItem *ip, TrainingPositionRow *positions, size_t *stock_count) {
    TrainingMenuItem *by_base[FM27_BASE_POSITION_COUNT] = {0};
    size_t count = 0;
    if (ip) {
        const TrainingMenuChildren *children = training_children(ip);
        for (TrainingMenuItem **row = children->begin; row != children->end; ++row) {
            if (!training_submenu(*row) || !record_property(&(*row)->properties, TRAINING_TEXT)) {
                continue;
            }
            const uint32_t position = training_unsigned(&(*row)->properties, TRAINING_ITEM_ID);
            const Fm27RolePosition *slot;
            if (!fm24_training_menu(FM27_OUT_OF_POSSESSION, position, &slot) ||
                !slot->base_index || by_base[slot->base_index]) {
                continue;
            }
            by_base[slot->base_index] = *row;
            positions[count++] = (TrainingPositionRow){.source = *row, .position = position, .base = slot->base_index};
        }
    }
    *stock_count = count;
    if (count != FM27_BASE_POSITION_COUNT - 1) {
        count = 0;
        for (size_t i = 0; i < sizeof training_position_fallback / sizeof *training_position_fallback; ++i) {
            const uint32_t position = 4U << i;
            const Fm27RolePosition *slot = fm27_role_position(FM27_OUT_OF_POSSESSION, position);
            if (slot) {
                positions[count++] = (TrainingPositionRow){by_base[slot->base_index], position,
                    training_position_fallback[i], slot->base_index};
            }
        }
    }
    return count;
}

static const uint32_t training_position_display[] = {
    TRAINING_TEXT, TRAINING_ICON_TEXT, TRAINING_ICON_TINT, TRAINING_ICON_ALIGNMENT,
};

static bool training_group_display_matches(const TrainingMenuItem *group, const TrainingPositionRow *row,
                                            bool checked) {
    const Fm24CompareRecord *target = &group->properties;
    if (!row->source) {
        return !training_unsigned(target, TRAINING_POSITION);
    }
    if (training_unsigned(target, TRAINING_POSITION) != row->position) {
        return false;
    }
    const Fm24CompareRecord *source = &row->source->properties;
    const Value *target_icon = record_property(target, TRAINING_ICON);
    const Value *source_icon = record_property(source, TRAINING_ICON);
    if (!!target_icon != !!source_icon ||
        (source_icon && !checked && !record_property(source, TRAINING_ICON_SELECTED_TINT) &&
         !NATIVE(TrainingValueEqual, 0x4320eec)(target_icon, source_icon))) {
        return false;
    }
    for (size_t i = 0; i < sizeof training_position_display / sizeof *training_position_display; ++i) {
        const uint32_t key = training_position_display[i];
        const Value *a = record_property(target, key), *b = record_property(source, key);
        if (a != b && (!a || !b || !NATIVE(TrainingValueEqual, 0x4320eec)(a, b))) {
            return false;
        }
    }
    return true;
}

static void training_group_display(TrainingMenuItem *group, const TrainingPositionRow *row, bool checked) {
    Fm24CompareRecord *target = &group->properties;
    if (!row->source) {
        training_record_string(target, TRAINING_TEXT, row->fallback);
        training_record_checked(group, checked);
        return;
    }
    const Fm24CompareRecord *source = &row->source->properties;
    training_record_integer(target, TRAINING_POSITION, row->position);
    // Copy Values including refcounted native strings, without retaining the IP group or its children.
    for (size_t i = 0; i < sizeof training_position_display / sizeof *training_position_display; ++i) {
        const uint32_t key = training_position_display[i];
        const Value *value = record_property(source, key);
        if (value) {
            NATIVE(TrainingCopyProperty, 0x4317570)(target, key, value);
        }
    }
    const Value *icon = record_property(source, TRAINING_ICON);
    if (!icon) {
        training_record_checked(group, checked);
    } else if (checked || record_property(source, TRAINING_ICON_SELECTED_TINT)) {
        const bool familiar = record_property(source, TRAINING_ICON_TEXT) != NULL;
        const char *path = checked ?
            (familiar ? "icons/custom/training/ticked circle" : "icons/custom/training/ticked empty") :
            (familiar ? "icons/custom/training/circle" : "icons/custom/training/empty");
        training_record_string(target, TRAINING_ICON, path);
        if (checked) {
            // Stock 0xeea28c–0xeea304 uses this palette Color for a selected position's tick.
            Value value;
            NATIVE(TrainingValueColor, 0x431ff04)(&value, (const void *)(fm_image + 0x5301360));
            NATIVE(RecordSet, 0x4317874)(target, TRAINING_ICON_SELECTED_TINT, &value);
            destroy_value(&value);
        }
    } else {
        NATIVE(TrainingCopyProperty, 0x4317570)(target, TRAINING_ICON, icon);
    }
}

static uint32_t training_oop_group_id(unsigned base) {
    return FOURCC('f','m','p','0') + base;
}

typedef struct {
    Fm24TrainingMenuRole roles[TRAINING_ROLE_TOKENS];
    size_t count;
} TrainingOopRoles;

static bool training_oop_rows_match(TrainingMenuItem *const *items, size_t count, const TrainingOopRoles *roles,
                                    uint32_t uid, const Fm24TrainingRole *selected) {
    if (count != roles->count) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        const Fm24TrainingMenuRole *row = &roles->roles[i];
        if (!training_role_row_matches(items[i], row, uid, selected && selected->role_id == row->role->role_id)) {
            return false;
        }
    }
    return true;
}

static bool training_same_oop_menu(TrainingMenuItem *root, uint32_t uid, uint32_t selection, uint32_t filter,
                                    const TrainingPositionRow *positions, size_t count,
                                    const TrainingOopRoles *roles, const Fm24TrainingRole *selected,
                                    const Fm27RolePosition *selection_slot) {
    if (!training_same_menu(root, uid, selection, filter)) {
        return false;
    }
    const TrainingMenuChildren *children = training_children(root);
    const size_t rows = (size_t)(children->end - children->begin);
    if (!count) {
        return training_oop_rows_match(children->begin + 1, rows - 1, roles, uid, selected);
    }
    if (rows != count + 1) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        TrainingMenuItem *group = children->begin[i + 1];
        const bool checked = selection_slot && selection_slot->base_index == positions[i].base;
        if (!training_submenu(group) ||
            training_unsigned(&group->properties, TRAINING_ITEM_ID) != training_oop_group_id(positions[i].base) ||
            !training_group_display_matches(group, &positions[i], checked)) {
            return false;
        }
        const TrainingMenuChildren *items = training_children(group);
        const size_t size = items->begin ? (size_t)(items->end - items->begin) : 0;
        if (!training_oop_rows_match(items->begin, size, &roles[i], uid, checked ? selected : NULL)) {
            return false;
        }
    }
    return true;
}

static bool training_fill_oop_group(TrainingMenuItem *group, const TrainingOopRoles *roles,
                                    uint32_t uid, const Fm24TrainingRole *selected) {
    for (size_t i = 0; i < roles->count; ++i) {
        const Fm24TrainingMenuRole *row = &roles->roles[i];
        TrainingMenuItem *item = training_make_role(row, TRAINING_OOP_EVENT, uid,
            selected && selected->role_id == row->role->role_id, 0);
        if (!item) {
            return false;
        }
        training_add_item(group, item);
    }
    return true;
}

static void training_rewrite_oop_menu(TrainingMenuItem *root, TrainingMenuItem *ip, const TrainingContext *context,
                                      const Fm24TrainingRole *selected, const Fm27Role *role,
                                      const TrainingRatings *ratings) {
    const uint32_t uid = context->player.uid;
    const uint32_t selection = training_role_token(role);
    const uint32_t filter = (selected ? selected->position << 1 : 0) | context->goalkeeper;
    if (!root) {
        TRAINING_TRACE("fmOT: missing menu source at +0x4f8\n");
        return;
    }
    TrainingPositionRow positions[FM27_BASE_POSITION_COUNT - 1] = {0};
    size_t stock = 0, groups = 0;
    TrainingOopRoles roles[FM27_BASE_POSITION_COUNT - 1];
    if (context->goalkeeper) {
        const Fm27RolePosition *slot = fm27_role_position(FM27_OUT_OF_POSSESSION, 1);
        roles[0].count = slot ? slot->candidate_count : 0;
        for (size_t i = 0; i < roles[0].count; ++i) {
            roles[0].roles[i] = (Fm24TrainingMenuRole){
                .role = &fm27_roles[slot->candidates[i].role_index], .position = slot->position_mask,
            };
        }
        training_rate_roles(roles[0].roles, roles[0].count, ratings);
    } else {
        groups = training_position_rows(ip, positions, &stock);
        for (size_t i = 0; i < groups; ++i) {
            roles[i].count = fm24_training_oop_menu_roles(positions[i].base, roles[i].roles);
            training_rate_roles(roles[i].roles, roles[i].count, ratings);
        }
    }
    const Fm27RolePosition *selection_slot = selected ?
        fm27_role_position(FM27_OUT_OF_POSSESSION, selected->position) : NULL;
    if (training_same_oop_menu(root, uid, selection, filter, positions, groups, roles, selected, selection_slot)) {
        return;
    }
    TrainingMenuItem *items[FM27_BASE_POSITION_COUNT];
    items[0] = training_make_leaf("无（不安排无球角色）", TRAINING_OOP_EVENT, TRAINING_CLEAR_OOP, uid, !selected);
    if (!items[0]) {
        TRAINING_TRACE("fmOT: could not allocate the clear row\n");
        return;
    }
    size_t count = 1;
    bool complete = true;
    if (context->goalkeeper) {
        for (size_t i = 0; i < roles[0].count; ++i) {
            const Fm24TrainingMenuRole *row = &roles[0].roles[i];
            TrainingMenuItem *item = training_make_role(row, TRAINING_OOP_EVENT, uid,
                training_selected(selected, row->role, row->position), 0);
            if (!item) {
                break;
            }
            items[count++] = item;
        }
        complete = roles[0].count && count == 1 + roles[0].count;
    } else {
        for (size_t i = 0; i < groups; ++i) {
            const TrainingPositionRow *position = &positions[i];
            TrainingMenuItem *group = training_make_group(training_oop_group_id(position->base));
            if (!group) {
                complete = false;
                break;
            }
            items[count++] = group;
            const bool checked = selection_slot && selection_slot->base_index == position->base;
            training_group_display(group, position, checked);
            if (!training_fill_oop_group(group, &roles[i], uid, checked ? selected : NULL)) {
                complete = false;
                break;
            }
            TRAINING_TRACE("fmOT: uid=%u position=0x%08x native=%d roles=%zu top_stars=%u\n",
                uid, position->position, position->source != NULL, roles[i].count,
                roles[i].count ? roles[i].roles[0].stars.upper : 0);
        }
    }
    training_replace_children(root, items, count, complete);
    TRAINING_TRACE("fmOT: uid=%u goalkeeper=%d root_rows=%zu stock_positions=%zu stars=%d complete=%d\n",
        uid, context->goalkeeper, count, stock, ratings->stars.baseline != 0, complete);
    if (complete) {
        training_mark_menu(root, uid, selection, filter);
    }
}

static bool training_focus_eligible(const TrainingContext *context, unsigned id) {
    if (id >= FM27_TRAINING_FOCUS_COUNT) {
        return false;
    }
    const Fm27TrainingFocus *focus = &fm27_training_focuses[id];
    const unsigned player_type = context->goalkeeper ? FM27_TRAINING_GK : FM27_TRAINING_OUTFIELD;
    return (focus->eligibility & player_type) &&
        (!(focus->eligibility & FM27_TRAINING_REHAB) ||
         (focus->fm24_focus_id >= 0 && focus->fm24_focus_id < 5 &&
          (context->rehab & (1U << focus->fm24_focus_id))));
}

static uint64_t training_focus_targets(int id, bool goalkeeper) {
    if (id < 0 || id >= FM27_TRAINING_FOCUS_COUNT) {
        return 0;
    }
    const Fm27TrainingFocus *focus = &fm27_training_focuses[id];
    return goalkeeper ? focus->gk_display_targets : focus->display_targets;
}

static uint64_t training_native_focus_targets(int id) {
    static uint64_t rows[UINT8_MAX + 1];
    static bool cached[UINT8_MAX + 1];
    const uint8_t index = (uint8_t)id;
    if (id != -1 && !cached[index]) {
        for (int attribute = 15; attribute <= 68; ++attribute) {
            if (NATIVE(TrainingFocusHasAttribute, 0x1fd1310)((int8_t)id, (int8_t)attribute)) {
                const int display = NATIVE(TrainingAttribute, 0x4831474)(attribute);
                if (display >= 0 && display < FM24_OVERVIEW_ATTRIBUTE_COUNT) {
                    rows[index] |= UINT64_C(1) << display;
                }
            }
        }
        cached[index] = true;
    }
    return rows[index];
}

static int training_current_focus(const TrainingPlayerState *state, const TrainingContext *context,
                                  int native_focus) {
    if (state->has_focus) {
        return state->focus;
    }
    if (native_focus == -1) {
        return -1;
    }
    // A legacy save retains its best matching FM27 caption until an explicit choice.
    const uint64_t native_targets = training_native_focus_targets(native_focus);
    int best = -1, distance = FM24_OVERVIEW_ATTRIBUTE_COUNT + 1;
    for (int id = 0; id < FM27_TRAINING_FOCUS_COUNT; ++id) {
        if (fm27_training_focuses[id].fm24_focus_id == native_focus && training_focus_eligible(context, (unsigned)id)) {
            const int difference = __builtin_popcountll(native_targets ^ training_focus_targets(id, context->goalkeeper));
            if (difference < distance) {
                best = id;
                distance = difference;
            }
        }
    }
    if (best < 0 && context->goalkeeper) {
        // FM24 has separate GK positioning and long-distribution focuses.
        if (native_focus == 22) {
            return 29;
        }
        if (native_focus == 25) {
            return 32;
        }
    }
    return best;
}

static void training_rewrite_focus_menu(TrainingMenuItem *root, const TrainingContext *context, int selected) {
    const uint32_t uid = context->player.uid;
    const uint32_t selection = (uint32_t)(selected + 2);
    const uint32_t filter = (context->rehab << 1) | context->goalkeeper;
    if (!root) {
        TRAINING_TRACE("itat: missing menu source at +0x4f8\n");
        return;
    }
    if (training_same_menu(root, uid, selection, filter)) {
        return;
    }
    TrainingMenuItem *items[1 + FM27_TRAINING_FOCUS_COUNT];
    items[0] = training_make_leaf("无", TRAINING_FOCUS_EVENT, 1, uid, selected == -1);
    if (!items[0]) {
        TRAINING_TRACE("itat: could not allocate the clear row\n");
        return;
    }
    size_t count = 1;
    bool complete = true;
    for (size_t i = 0; i < FM27_TRAINING_FOCUS_COUNT; ++i) {
        const unsigned id = fm27_training_focus_order[i];
        if (!training_focus_eligible(context, id)) {
            continue;
        }
        TrainingMenuItem *item = training_make_leaf(fm27_training_focuses[id].chinese,
                                                    TRAINING_FOCUS_EVENT, id + 2, uid, selected == (int)id);
        if (!item) {
            complete = false;
            break;
        }
        items[count++] = item;
    }
    training_replace_children(root, items, count, complete);
    TRAINING_TRACE("itat: uid=%u goalkeeper=%d rehab=0x%x rows=%zu complete=%d\n",
        uid, context->goalkeeper, context->rehab, count, complete);
    if (complete) {
        training_mark_menu(root, uid, selection, filter);
    }
}

static bool training_attribute_overlay(void *attributes, Fm24TrainingHighlights highlights) {
    uint8_t key[FM24_OVERVIEW_ATTRIBUTE_COUNT], preferable[FM24_OVERVIEW_ATTRIBUTE_COUNT];
    size_t keys = 0, preferables = 0;
    for (uint8_t i = 0; i < FM24_OVERVIEW_ATTRIBUTE_COUNT; ++i) {
        const uint64_t bit = UINT64_C(1) << i;
        if (highlights.key & bit) {
            key[keys++] = i;
        } else if (highlights.preferable & bit) {
            preferable[preferables++] = i;
        }
    }
    const Value *native = (const Value *)((const unsigned char *)attributes + NATIVE_HIGHLIGHT_VALUE_OFFSET);
    const void *current = property_record(native);
    if (overview_highlight_list_matches(current, NATIVE_HIGHLIGHT_REQUIRED, key, keys) &&
        overview_highlight_list_matches(current, NATIVE_HIGHLIGHT_PREFERRED, preferable, preferables)) {
        return true;
    }
    Fm24CompareRecord record;
    NATIVE(RecordInit, 0x4316534)(&record);
    overview_highlight_list(&record, NATIVE_HIGHLIGHT_REQUIRED, key, keys);
    overview_highlight_list(&record, NATIVE_HIGHLIGHT_PREFERRED, preferable, preferables);
    Value value;
    NATIVE(ValueMoveRecord, 0x4320490)(&value, &record);
    const bool applied = METHOD(WidgetProperty, attributes, 0x80)(
        attributes, OVERVIEW_HIGHLIGHTS, &value);
    destroy_value(&value);
    NATIVE(Fm24CompareRecordDestroy, 0x43165f4)(&record);
    return applied;
}

static void *training_attributes(void *page) {
    void *attributes = training_widget_link(page, TRAINING_PAGE_ATTRIBUTES_LINK,
                                            NATIVE(TrainingWidgetLink, 0x2ec8140));
    if (!overview_class(attributes, PLAYER_ATTRIBUTES_VTABLE)) {
        attributes = find_descendant(page, FOURCC('a','p','t','t'));
    }
    if (!overview_class(attributes, PLAYER_ATTRIBUTES_VTABLE)) {
        attributes = find_descendant(page, OVERVIEW_ATTRIBUTES);
    }
    if (!overview_class(attributes, PLAYER_ATTRIBUTES_VTABLE)) {
        TRAINING_TRACE("training_attributes: page=0x%08x unresolved (last vtable=0x%lx)\n",
            widget_id(page), training_vtable(attributes));
        return NULL;
    }
    return attributes;
}

static void tactics_role_text_if_changed(void *button, uint32_t key, const char *text);

static void training_caption(void *popup, const char *name, uint32_t token) {
    // A stock menu rebuild copies the root record (including fmTx) but writes
    // the FM24 role/duty back to the button. Only the button knows its text.
    tactics_role_text_if_changed(popup, TRAINING_TEXT, name);
    tactics_role_text_if_changed(popup, FOURCC('h','i','n','t'), name);
    TrainingMenuItem *root = training_root(popup);
    if (root && training_unsigned(&root->properties, TRAINING_CAPTION) != token) {
        training_record_integer(&root->properties, TRAINING_CAPTION, token);
    }
}

static void training_rebuild_stock_menu(void *popup, uintptr_t builder) {
    if (training_root(popup)) {
        NATIVE(WidgetRefresh, 0x2e661f4)(popup);
        NATIVE(WidgetRefresh, builder)(popup);
    }
}

static uint64_t training_page_role_mask(const TrainingView *view) {
    uint64_t mask;
    memcpy(&mask, (const unsigned char *)view->ip + TRAINING_IP_MASK, sizeof mask);
    return mask;
}

static void training_present(const TrainingView *view, const TrainingContext *context,
                             const TrainingPlayerState *state) {
    const Fm24TrainingRole *ip = state->has_ip ? &state->ip : NULL;
    const Fm24TrainingRole *oop = state->has_oop ? &state->oop : NULL;
    const Fm27Role *ip_role = ip ? fm24_training_role(ip) : NULL;
    const Fm27Role *oop_role = oop ? fm24_training_role(oop) : NULL;
    const int native_focus = ((const int8_t *)view->focus)[TRAINING_FOCUS_CURRENT];
    const int focus = training_current_focus(state, context, native_focus);
    const uint64_t native_mask = training_page_role_mask(view);
    TRAINING_TRACE("training_present: page=0x%08x uid=%u itpu=%u fmOT=%u itat=%d (native=%d)\n",
        view->page ? widget_id(view->page) : TRAINING_INBOX, context->player.uid,
        training_role_token(ip_role), training_role_token(oop_role),
        focus, native_focus);
    TrainingMenuItem *ip_root = training_root(view->ip);
    if (!ip_role && ip_root && training_unsigned(&ip_root->properties, TRAINING_CAPTION)) {
        training_record_integer(&ip_root->properties, TRAINING_CAPTION, 0);
        training_rebuild_stock_menu(view->ip, 0xee88b4);
    }
    void *attributes = view->page ? training_attributes(view->page) : NULL;
    if (attributes) {
        Fm24TrainingHighlights highlights = fm24_training_highlights(
            ip_role, oop_role, training_focus_targets(focus, context->goalkeeper));
        if (!ip_role && native_mask) {
            const Fm24TrainingHighlights legacy = training_native_highlights(native_mask);
            highlights.key |= legacy.key;
            highlights.preferable |= legacy.preferable & ~highlights.key;
        }
        const bool applied = training_attribute_overlay(attributes, highlights);
        TRAINING_TRACE("training_present: uid=%u hiat=%d hiaR=0x%llx hiaP=0x%llx\n", context->player.uid,
            applied, (unsigned long long)highlights.key, (unsigned long long)highlights.preferable);
    } else if (view->page) {
        TRAINING_TRACE("training_present: aptt/patt attributes unavailable (uid=%u)\n", context->player.uid);
    }
    const TrainingRatings ratings = training_ratings(context);
    ip_root = training_root(view->ip);
    training_rewrite_ip_menu(ip_root, context, ip, native_mask, &ratings);
    training_rewrite_oop_menu(training_root(view->oop), ip_root, context, oop, oop_role, &ratings);
    if (context->focus_active) {
        training_rewrite_focus_menu(training_root(view->focus), context, focus);
    }
    // Reconcile captions last, after native menu and attribute refreshes.
    if (ip_role) {
        training_caption(view->ip, ip_role->name.chinese, training_role_token(ip_role) + 1);
    }
    training_caption(view->oop, oop_role ? oop_role->name.chinese : "无", training_role_token(oop_role) + 1);
    if (context->focus_active) {
        training_caption(view->focus, focus >= 0 ? fm27_training_focuses[focus].chinese : "无",
                         (uint32_t)(focus + 2));
    }
}

static void training_set_oop_enabled(void *popup, bool enabled) {
    Value disabled;
    NATIVE(ValueDefault, 0x431f7d4)(&disabled);
    const uint32_t key = FOURCC('d','i','s','a');
    const bool currently_disabled = METHOD(WidgetGetProperty, popup, 0x88)(popup, key, &disabled) &&
        NATIVE(TrainingValueBool, 0x4320834)(&disabled);
    destroy_value(&disabled);
    if (enabled == currently_disabled) {
        NATIVE(Fm24ComparePropertyBool, 0x431faf8)(&disabled, !enabled);
        METHOD(WidgetProperty, popup, 0x80)(popup, key, &disabled);
        destroy_value(&disabled);
    }
}

static bool training_oop_editable(const TrainingView *view) {
    return view->page || ((const unsigned char *)view->ip)[TRAINING_IP_ACTIVE];
}

static void training_sync(void *host, bool check_sidecar) {
    TrainingView view;
    TrainingContext context;
    if (!training_view(host, &view)) {
        return;
    }
    if (training_context(&view, &context)) {
        TrainingPlayerState state;
        if (training_load_state(context.game, check_sidecar, context.player, &state)) {
            training_set_oop_enabled(view.oop, training_oop_editable(&view));
            training_present(&view, &context, &state);
            return;
        }
        TRAINING_TRACE("training_present: sidecar unavailable\n");
    }
    training_set_oop_enabled(view.oop, false);
    training_caption(view.oop, "无", 1);
}

typedef struct {
    unsigned char *popup;
    uint32_t position, event_type;
    uint64_t mask;
} TrainingIPAction;

static bool training_dispatch_ip(void *opaque) {
    const TrainingIPAction *action = opaque;
    unsigned char *popup = action->popup;
    uint64_t old_mask;
    uint32_t old_position;
    const unsigned char old_mode = popup[TRAINING_IP_MODE];
    // A configured ScEl route applies through the stock event handler.
    if (NATIVE(TrainingRouterConfigured, 0x2cc50d4)(popup + TRAINING_IP_PROPERTY_ROUTER)) {
        TRAINING_TRACE("selection itpu: ScEl uses a routed stock action\n");
        return false;
    }
    memcpy(&old_mask, popup + TRAINING_IP_MASK, sizeof old_mask);
    memcpy(&old_position, popup + TRAINING_IP_POSITION, sizeof old_position);
    memcpy(popup + TRAINING_IP_MASK, &action->mask, sizeof action->mask);
    memcpy(popup + TRAINING_IP_POSITION, &action->position, sizeof action->position);
    popup[TRAINING_IP_MODE] = true;
    const bool dispatched = NATIVE(TrainingApplyAction, 0xeeb300)(popup, true, &action->event_type);
    if (!dispatched) {
        memcpy(popup + TRAINING_IP_MASK, &old_mask, sizeof old_mask);
        memcpy(popup + TRAINING_IP_POSITION, &old_position, sizeof old_position);
        popup[TRAINING_IP_MODE] = old_mode;
    }
    return dispatched;
}

typedef struct {
    int8_t *popup;
    int8_t focus;
    uint32_t event_type;
} TrainingFocusAction;

static bool training_dispatch_focus(void *opaque) {
    const TrainingFocusAction *action = opaque;
    if (NATIVE(TrainingRouterConfigured, 0x2cc50d4)(action->popup + TRAINING_FOCUS_PROPERTY_ROUTER)) {
        TRAINING_TRACE("selection itat: ScEl uses a routed stock action\n");
        return false;
    }
    const int8_t previous = action->popup[TRAINING_FOCUS_CURRENT];
    if (previous == action->focus) {
        return true;
    }
    action->popup[TRAINING_FOCUS_CURRENT] = action->focus;
    // FM24 derives the itch mode from lsdt; singleton targets are handled separately.
    const bool mode = action->popup[TRAINING_FOCUS_MODE] != 0;
    if (!NATIVE(TrainingApplyAction, 0xef0100)(action->popup, mode, &action->event_type)) {
        action->popup[TRAINING_FOCUS_CURRENT] = previous;
        return false;
    }
    return true;
}

static uint32_t training_action_type(const Fm24CompareEvent *event) {
    const Value *date = NATIVE(RecordGet, 0x4317d70)(event, FOURCC('n','e','T','D'));
    return NATIVE(TrainingEventType, 0x419c048)(NATIVE(TrainingEventTypes, 0x419bcf0)(), date);
}

static bool training_pick_role(const TrainingContext *context, Fm27RolePhase phase, uint32_t token,
                                uint32_t position, Fm24TrainingRole *row) {
    if (!token || token > TRAINING_ROLE_TOKENS) {
        return false;
    }
    const Fm27Role *role = &fm27_roles[token - 1];
    if (role->phase != phase) {
        return false;
    }
    *row = (Fm24TrainingRole){
        .player = context->player, .phase = phase, .position = position, .role_id = role->role_id,
        .role_mask = role->role_mask, .training_index = role->training_role_index,
    };
    return fm24_training_valid(row);
}

static bool training_commit_ip(const TrainingView *view, const TrainingContext *context,
                               const TrainingPlayerState *state, Fm24CompareEvent *event, uint32_t token) {
    const uint32_t position = training_unsigned(event, TRAINING_POSITION);
    const uint64_t mask = training_mask(event);
    Fm24TrainingRole row;
    if (token ? (!mask || !training_pick_role(context, FM27_IN_POSSESSION, token, position, &row)) :
        (position || mask || !record_property(event, TRAINING_POSITION) || !record_property(event, TRAINING_ROLE_MASK) ||
         !state->has_ip)) {
        return false;
    }
    if (!((const unsigned char *)view->ip)[TRAINING_IP_ACTIVE]) {
        TRAINING_TRACE("selection itpu: widget is not editable (+0x6b6)\n");
        return false;
    }
    TrainingIPAction action = {view->ip, position, training_action_type(event), mask};
    if (!fm24_training_phase_action(state->path, context->player, FM27_IN_POSSESSION,
                                    token ? &row : NULL, training_dispatch_ip, &action)) {
        fputs("[FMPro] Could not apply and publish in-possession training\n", stderr);
        return true;
    }
    if (view->page) {
        memcpy((unsigned char *)view->page + TRAINING_PAGE_MASK, &mask, sizeof mask);
    }
    training_rebuild_stock_menu(view->ip, 0xee88b4);
    TRAINING_TRACE("selection itpu: uid=%u position=0x%08x token=%u committed\n",
        context->player.uid, position, token);
    return true;
}

static bool training_commit_oop(const TrainingContext *context, const TrainingPlayerState *state,
                                const Fm24CompareEvent *event, uint32_t token) {
    Fm24TrainingRole row;
    if (token != TRAINING_CLEAR_OOP) {
        const uint32_t position = training_unsigned(event, TRAINING_POSITION);
        if (!training_pick_role(context, FM27_OUT_OF_POSSESSION, token, position, &row) ||
            (fm27_role_position(FM27_OUT_OF_POSSESSION, position)->base_index == 0) != context->goalkeeper) {
            return false;
        }
    }
    if (!fm24_training_phase_action(state->path, context->player, FM27_OUT_OF_POSSESSION,
                                    token == TRAINING_CLEAR_OOP ? NULL : &row, NULL, NULL)) {
        fputs("[FMPro] Could not publish out-of-possession training\n", stderr);
        return true;
    }
    TRAINING_TRACE("selection fmOT: uid=%u token=%u committed\n", context->player.uid, token);
    return true;
}

static bool training_commit_focus(const TrainingView *view, const TrainingContext *context,
                                  const TrainingPlayerState *state, const Fm24CompareEvent *event, uint32_t token) {
    if (!context->focus_active || !token || token > FM27_TRAINING_FOCUS_COUNT + 1) {
        TRAINING_TRACE("selection itat: invalid editability or token (active=%d token=%u)\n",
            context->focus_active, token);
        return false;
    }
    const int focus = (int)token - 2;
    if (focus != -1 && !training_focus_eligible(context, (unsigned)focus)) {
        TRAINING_TRACE("selection itat: focus %d is unavailable for player %u\n", focus, context->player.uid);
        return false;
    }
    const int8_t native = focus < 0 ? -1 : fm27_training_focuses[focus].fm24_focus_id;
    TrainingFocusAction action = {view->focus, native, training_action_type(event)};
    if (!fm24_training_focus_action(state->path, context->player, focus, training_dispatch_focus, &action)) {
        fputs("[FMPro] Could not apply and publish additional training focus\n", stderr);
        return true;
    }
    training_rebuild_stock_menu(view->focus, 0xeeece0);
    TRAINING_TRACE("selection itat: uid=%u focus=%d stock focus=%d committed\n",
        context->player.uid, focus, native);
    return true;
}

static bool training_commit(void *popup, uint32_t event_id, Fm24CompareEvent *event, uint32_t token) {
    TrainingView view;
    TrainingContext context;
    void *host = training_host_for(popup);
    if (!training_view(host, &view) || !training_context(&view, &context)) {
        return false;
    }
    if (token && training_unsigned(event, TRAINING_CHOICE_UID) != context.player.uid) {
        TRAINING_TRACE("selection: stale uid=%u, expected=%u (event=0x%08x token=%u)\n",
            training_unsigned(event, TRAINING_CHOICE_UID), context.player.uid, event_id, token);
        return false;
    }
    TrainingPlayerState state;
    if (!training_load_state(context.game, true, context.player, &state)) {
        return false;
    }
    bool handled = false;
    if (popup == view.ip && event_id == TRAINING_IP_EVENT) {
        handled = training_commit_ip(&view, &context, &state, event, token);
    } else if (popup == view.oop && event_id == TRAINING_OOP_EVENT && token && training_oop_editable(&view)) {
        handled = training_commit_oop(&context, &state, event, token);
    } else if (popup == view.focus && event_id == TRAINING_FOCUS_EVENT && token) {
        handled = training_commit_focus(&view, &context, &state, event, token);
    }
    if (handled) {
        training_sync(host, true);
    }
    TRAINING_TRACE("selection: uid=%u event=0x%08x token=%u handled=%d\n",
        context.player.uid, event_id, token, handled);
    return handled;
}

static void training_page_refresh(void *page, const Value *object, const Value *changed) {
    const bool refresh = training_enter();
    NATIVE(TrainingRefresh, 0x850a9c)(page, object, changed);
    if (refresh) {
        training_sync(page, false);
        training_refreshing = false;
    }
}

static void training_info_refresh(void *info, const Value *object, const Value *changed) {
    const bool refresh = training_enter();
    NATIVE(TrainingRefresh, 0x83a930)(info, object, changed);
    if (refresh) {
        training_sync(training_host_for(info), false);
        training_refreshing = false;
    }
}

static bool training_team_event(void *team, uint32_t event, Fm24CompareEvent *payload) {
    const bool handled = NATIVE(WidgetEvent, 0xa9e4dc)(team, event, payload);
    if (event == FOURCC('d','e','s','c') && training_enter()) {
        // The stock team handler has rebound the detail child to the newly selected squad row.
        void *page = training_widget_link(team, TRAINING_TEAM_DETAIL_LINK, NATIVE(TrainingWidgetLink, 0x2ec8140));
        training_sync(page, false);
        training_refreshing = false;
    }
    return handled;
}

static bool training_page_event(void *page, uint32_t event, Fm24CompareEvent *payload) {
    const bool refresh = (event == TRAINING_FOCUS_EVENT || event == TRAINING_IP_EVENT) && training_enter();
    const bool handled = NATIVE(WidgetEvent, 0x84f7f0)(page, event, payload);
    if (refresh) {
        training_sync(page, false);
        training_refreshing = false;
    }
    return handled;
}

static bool training_popup_property(void *popup, uint32_t key, const Value *value, WidgetProperty original) {
    const bool refresh = key == DISPLAY_VALUE && training_enter();
    const bool handled = original(popup, key, value);
    if (refresh) {
        training_sync(training_host_for(popup), false);
        training_refreshing = false;
    }
    return handled;
}

static bool training_ip_property(void *popup, uint32_t key, const Value *value) {
    return training_popup_property(popup, key, value, NATIVE(WidgetProperty, 0xee7f9c));
}

static bool training_focus_property(void *popup, uint32_t key, const Value *value) {
    return training_popup_property(popup, key, value, NATIVE(WidgetProperty, 0xeee634));
}

static bool training_popup_event(void *popup, uint32_t event, Fm24CompareEvent *payload,
                                 WidgetEvent original, uint32_t selection_event, size_t compact_offset) {
    // These +0x30 paths retain the root themselves. OPN? and clci route to the
    // virtual opening or mouse-up methods, which are hooked below.
    uint32_t key = 0;
    if (event == FOURCC('k','e','y','d') && payload) {
        const Value *value = NATIVE(RecordGet, 0x4317d70)(payload, FOURCC('k','e','y',' '));
        key = NATIVE(TrainingValueUByte, 0x4320870)(value);
    }
    const bool opens_menu = event == FOURCC('n','v','r','g') || event == FOURCC('n','v','l','f') ||
        event == FOURCC('s','c','s','r') || key == 0x26 || key == 0x28;
    const bool layout = event == FOURCC('l','a','y','o');
    const bool item_selected = event == FOURCC('i','m','s','t');
    const bool selection = event == selection_event && payload;
    const uint32_t token = selection ? training_unsigned(payload, TRAINING_CHOICE) : 0;
    if (opens_menu) {
        if (training_enter()) {
            training_sync(training_host_for(popup), true);
            training_refreshing = false;
        }
        // Keyboard advancement can dispatch the selection within this call.
        return original(popup, event, payload);
    }
    if (!((layout && compact_offset) || selection || item_selected) || !training_enter()) {
        return token || original(popup, event, payload);
    }
    if (selection && (training_commit(popup, event, payload, token) || token)) {
        training_refreshing = false;
        return true;
    }
    const bool compact = compact_offset && ((const unsigned char *)popup)[compact_offset];
    const bool handled = original(popup, event, payload);
    if (layout && compact_offset && compact != (((const unsigned char *)popup)[compact_offset] != 0)) {
        TrainingMenuItem *root = training_root(popup);
        if (root) {
            training_record_integer(&root->properties, TRAINING_RENDERED_FILTER, UINT32_MAX);
        }
        training_sync(training_host_for(popup), false);
    } else if (item_selected || selection) {
        // MENU emits imst after the select-event; POPUP_BUTTON can update text here.
        training_sync(training_host_for(popup), false);
    }
    training_refreshing = false;
    return handled;
}

static bool training_ip_event(void *popup, uint32_t event, Fm24CompareEvent *payload) {
    return training_popup_event(popup, event, payload, NATIVE(WidgetEvent, 0xeeab50), TRAINING_IP_EVENT, 0x6b5);
}

static bool training_focus_event(void *popup, uint32_t event, Fm24CompareEvent *payload) {
    return training_popup_event(popup, event, payload, NATIVE(WidgetEvent, 0xeef8ec), TRAINING_FOCUS_EVENT, 0x66e);
}

static bool training_oop_event(void *popup, uint32_t event, Fm24CompareEvent *payload) {
    const WidgetEvent original = NATIVE(WidgetEvent, 0x2e62980);
    if (widget_id(popup) != TRAINING_OOP_POPUP) {
        return original(popup, event, payload);
    }
    if (!training_host_for(popup) && event == TRAINING_OOP_EVENT) {
        return true;
    }
    return training_popup_event(popup, event, payload, original, TRAINING_OOP_EVENT, 0);
}

static bool training_popup_is_control(void *popup) {
    const uint32_t id = widget_id(popup);
    return id == TRAINING_OOP_POPUP || id == FOURCC('i','t','p','u') || id == FOURCC('i','t','a','t');
}

static void training_open_menu(void *popup, bool alternate) {
    if (training_popup_is_control(popup) && training_enter()) {
        TRAINING_TRACE("opening: id=0x%08x via +0x220\n", widget_id(popup));
        training_sync(training_host_for(popup), true);
        training_refreshing = false;
    }
    NATIVE(TrainingOpenMenu, 0x2e65754)(popup, alternate);
}

static bool training_mouse_up(void *popup, Fm24CompareEvent *event) {
    // The coBt branch at 0x2e63e28 takes the root without calling +0x220.
    if (((const unsigned char *)popup)[0x557] && training_popup_is_control(popup) && training_enter()) {
        TRAINING_TRACE("opening: id=0x%08x via +0x170 coBt path\n", widget_id(popup));
        training_sync(training_host_for(popup), true);
        training_refreshing = false;
    }
    return NATIVE(TrainingMouseUp, 0x2e63d8c)(popup, event);
}

static void install_training_role_hooks(void) {
    const char *debug = getenv("FMPRO_TRAINING_DEBUG");
    training_debug = debug && strcmp(debug, "1") == 0;
    watch_local_save();
    install_training_save_load_hooks();
    if (*(const uintptr_t *)(fm_image + TRAINING_INFO_VTABLE + 0x80) != fm_image + 0x83a6f4 ||
        *(const uintptr_t *)(fm_image + PLAYER_ATTRIBUTES_VTABLE + 0x80) != fm_image + 0x76f9d8) {
        fputs("[FMPro] FM24 individual training skipped: widget callback address\n", stderr);
        return;
    }
    const CallbackHook hooks[] = {
        {TEAM_TRAINING_PERSON_VTABLE + 0x30, 0xa9e4dc, (uintptr_t)training_team_event},
        {TRAINING_PANEL_VTABLE + 0x30, 0x84f7f0, (uintptr_t)training_page_event},
        {TRAINING_PANEL_VTABLE + 0x210, 0x850a9c, (uintptr_t)training_page_refresh},
        {TRAINING_INFO_VTABLE + 0x210, 0x83a930, (uintptr_t)training_info_refresh},
        {TRAINING_IP_POPUP_VTABLE + 0x30, 0xeeab50, (uintptr_t)training_ip_event},
        {TRAINING_IP_POPUP_VTABLE + 0x80, 0xee7f9c, (uintptr_t)training_ip_property},
        {TRAINING_IP_POPUP_VTABLE + 0x170, 0x2e63d8c, (uintptr_t)training_mouse_up},
        {TRAINING_IP_POPUP_VTABLE + 0x220, 0x2e65754, (uintptr_t)training_open_menu},
        {TRAINING_FOCUS_POPUP_VTABLE + 0x30, 0xeef8ec, (uintptr_t)training_focus_event},
        {TRAINING_FOCUS_POPUP_VTABLE + 0x80, 0xeee634, (uintptr_t)training_focus_property},
        {TRAINING_FOCUS_POPUP_VTABLE + 0x170, 0x2e63d8c, (uintptr_t)training_mouse_up},
        {TRAINING_FOCUS_POPUP_VTABLE + 0x220, 0x2e65754, (uintptr_t)training_open_menu},
        {TRAINING_GENERIC_POPUP_VTABLE + 0x30, 0x2e62980, (uintptr_t)training_oop_event},
        {TRAINING_GENERIC_POPUP_VTABLE + 0x170, 0x2e63d8c, (uintptr_t)training_mouse_up},
        {TRAINING_GENERIC_POPUP_VTABLE + 0x220, 0x2e65754, (uintptr_t)training_open_menu},
    };
    if (install_callback_hooks(hooks, sizeof hooks / sizeof *hooks, "individual training roles")) {
        fputs("[FMPro] FM24 individual training roles loaded\n", stderr);
    }
}

#undef TRAINING_TRACE
#endif
