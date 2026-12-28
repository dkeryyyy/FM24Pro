#ifndef FM24_TRAINING_API_H
#define FM24_TRAINING_API_H
#include "../ui3/fm24_ratings.h"
#define FM24_TRAINING_API_VERSION 1u
enum {FM24_TRAIN_GROUPS=13,FM24_TRAIN_ITEMS=80}; /* includes clear item */
typedef struct {uint32_t career,team,uid;} Fm24Trainee;
typedef struct {
    uint32_t position;
    int32_t training_index; /* signed, zero/negative can be valid */
    uint64_t role_id,role_mask;
} Fm24TrainingValue; /* all zero means absent */
typedef struct {Fm24Trainee owner;Fm24TrainingValue phase[2];} Fm24TrainingPair;
typedef struct {
    Fm24Trainee owner;
    uint64_t view_id; /* distinct nonzero identity per form lifetime */
    uint64_t revision; /* nonzero. Change on any new snapshot, permissions or switch */
    bool goalkeeper,editable,ip_inherited;
    const Fm24Ratings *ratings;
    const Fm24Assessment *assessment;
    /* Optional IP position list in owner order. 0 means use the offline
       default groups. Incomplete lists trigger the Mac OOP fallback. */
    size_t positions;
    uint32_t order[FM24_TRAIN_GROUPS];
} Fm24TrainingInput;
typedef struct {
    Fm24TrainingValue value;
    uint32_t base;
    const char *key,*name_zh,*hint_zh;
    uint64_t key_targets,preferred_targets;
    Fm24RatingResult rating;
    bool checked,clear;
} Fm24TrainingItem;
typedef struct {
    uint32_t base;
    const char *label;
    size_t first,count;
    bool checked;
} Fm24TrainingGroup;
typedef struct {
    unsigned phase;
    size_t count,groups;
    Fm24TrainingItem items[FM24_TRAIN_ITEMS];
    Fm24TrainingGroup group[FM24_TRAIN_GROUPS];
    const char *caption; /* NULL when the host retains an inherited IP choice */
    bool fallback_order;
} Fm24Dropdown;
typedef struct {
    uint64_t serial,revision,view_id;
    Fm24Trainee owner;
    unsigned phase;
    size_t index,source; /* logical item identity, not just a row number */
} Fm24TrainingEvent;
typedef struct {
    Fm24Trainee owner;
    unsigned phase;
    Fm24TrainingValue prior,next;
} Fm24TrainingEdit;
typedef struct {
    uint64_t serial,revision,view_id;
    bool open,editable,ip_inherited;
    Fm24TrainingPair current;
    Fm24Dropdown menu[2];
} Fm24TrainingView;
typedef enum {FM24_TRAIN_OK,FM24_TRAIN_INVALID,FM24_TRAIN_STALE,FM24_TRAIN_DENIED,
              FM24_TRAIN_FAILED} Fm24TrainStatus;
/* Zero-initialize once. One serial owner, no reentry. Immutable UTF-8
 * labels have program lifetime. Input pointers are borrowed until return.
 * Open replaces both menus; closing invalidates all events. A successful
 * edit repaints both captions and consumes the old serial. Retain direct
 * access for inspection only. Callback publishes all or nothing.
 * next_revision comes from the caller and must exceed current revision. */
typedef bool (*Fm24TrainPublish)(void *,const Fm24TrainingEdit *);
Fm24TrainStatus fm24_train_open(Fm24TrainingView *,const Fm24TrainingInput *,const Fm24TrainingPair *);
void fm24_train_close(Fm24TrainingView *);
Fm24TrainingEvent fm24_train_event(const Fm24TrainingView *,unsigned phase,size_t index);
Fm24TrainStatus fm24_train_choose(Fm24TrainingView *,Fm24TrainingEvent,uint64_t next_revision,
                                 Fm24TrainPublish,void *);
/* Optional file adapter. Use a private, trusted UTF-8 filename. Not a
 * directory sandbox. Missing file = empty. Failure leaves prior output
 * and file intact. Writers using this adapter share the path.lock lock.
 * Only the changed phase is compared and replaced under lock. */
/* Focus -2 means no explicit choice. -1 means the user chose None. */
bool fm24_train_load_with_focus(const char *,Fm24Trainee,Fm24TrainingPair *,int *);
bool fm24_train_load(const char *,Fm24Trainee,Fm24TrainingPair *);
typedef struct {const char *path;} Fm24TrainingFile;
bool fm24_train_store(void *file,const Fm24TrainingEdit *);
/* Run apply once after staging and before publishing, under the same
 * per-file lock as the prior-value check. Reject the edit on false. */
bool fm24_train_store_apply(void *file,const Fm24TrainingEdit *,
                            bool (*apply)(void *),void *context);
#endif
