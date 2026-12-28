#ifndef FM24PRO_FOCUS_H
#define FM24PRO_FOCUS_H
/* Mac training_focus_eligible/current_focus: rehabilitation comes only
 * from FM's per-player itpt list. Legacy ties follow catalogue order. */
static bool tf_eligible(bool gk,unsigned rehab,unsigned id) {
    if(id>=FM27_TRAINING_FOCUS_COUNT) return false;
    const Fm27TrainingFocus *f=fm27_training_focuses+id;
    unsigned type=gk?FM27_TRAINING_GK:FM27_TRAINING_OUTFIELD;
    return (f->eligibility&type) && (!(f->eligibility&FM27_TRAINING_REHAB) ||
        (f->fm24_focus_id>=0 && f->fm24_focus_id<5 && (rehab&(1u<<f->fm24_focus_id))));
}
static uint64_t tf_targets(bool gk,int id) {
    if(id<0 || id>=FM27_TRAINING_FOCUS_COUNT) return 0;
    const Fm27TrainingFocus *f=fm27_training_focuses+id;
    return gk?f->gk_display_targets:f->display_targets;
}
static int tf_resolve(bool gk,unsigned rehab,int native,uint64_t targets) {
    if(native<0) return -1;
    int best=-1,dist=48;
    for(int i=0;i<FM27_TRAINING_FOCUS_COUNT;i++) {
        if(!tf_eligible(gk,rehab,i) || fm27_training_focuses[i].fm24_focus_id!=native) continue;
        int d=__builtin_popcountll(targets^tf_targets(gk,i));
        if(d<dist) { best=i;dist=d; }
    }
    if(best<0 && gk) {
        if(native==22) return 29;
        if(native==25) return 32;
    }
    return best;
}
static Fm24TrainingHighlights tf_highlights(const Fm24TrainingPair *pair,Fm24TrainingHighlights legacy,
                                            bool gk,int focus) {
    const Fm27Role *role[2]={0};
    for(unsigned ph=0;ph<2;ph++) {
        Fm24TrainingValue v=pair->phase[ph];
        if(!v.position) continue;
        Fm24TrainingRole row={.phase=ph,.position=v.position,.training_index=v.training_index,
            .role_id=v.role_id,.role_mask=v.role_mask};
        role[ph]=fm24_training_role(&row);
    }
    Fm24TrainingHighlights h=fm24_training_highlights(role[0],role[1],tf_targets(gk,focus));
    if(!role[0]) {
        h.key|=legacy.key;
        h.preferable=(h.preferable|legacy.preferable)&~h.key;
    }
    return h;
}
#endif
