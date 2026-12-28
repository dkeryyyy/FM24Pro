#ifndef FM24PRO_PI_MEMORY_H
#define FM24PRO_PI_MEMORY_H
/* Windows reorders the contiguous indices. Use the same identity as
 * ep_find and pe_select_for. Preserve the stored slot in FMPRROL1. */
static bool ep_pi_same(Fm24TacticsRoleRecord key,const Fm24TacticsRoleRecord *r) {
    key.slot=r->slot;
    return fm24_tactics_role_same_key(&key,r);
}
static const Fm24TacticsRoleRecord *ep_pi_active(const Fm24TacticsRoleStore *s,Fm24TacticsRoleRecord key) {
    for(size_t i=0;i<s->count;i++) if(ep_pi_same(key,&s->rows[i])) return &s->rows[i];
    return NULL;
}
static size_t ep_pi_index(const Fm24TacticsRoleStore *s,Fm24TacticsRoleRecord key) {
    for(size_t i=0;i<s->history_count;i++) {
        const Fm24TacticsRoleRecord *r=&s->history[i].row;
        if(ep_pi_same(key,r) && key.role_id==r->role_id && key.role_mask==r->role_mask) return i;
    }
    return s->history_count;
}
static Fm24PiSelection ep_pi_default(const Fm24TacticsRoleStore *s,Fm24TacticsRoleRecord key,
                                      const Fm24TacticsRoleMenu *menu) {
    if(key.uid) {
        key.uid=0;
        const Fm24TacticsRoleRecord *r=ep_pi_active(s,key);
        if(r) return fm24_tactics_selection_default(menu,fm24_tactics_selection_override(s,menu,*r));
    }
    return fm24_tactics_selection_default(menu,(Fm24PiSelection){0});
}
static Fm24PiSelection ep_pi_recall(const Fm24TacticsRoleStore *s,Fm24TacticsRoleRecord key,
                                    const Fm24TacticsRoleMenu *menu,const Fm27PositionRole *candidate) {
    const Fm27Role *role=&fm27_roles[candidate->role_index];
    key.role_id=role->role_id;
    key.role_mask=role->role_mask;
    const Fm24TacticsRoleRecord *r=ep_pi_active(s,key);
    if(r && r->role_id==key.role_id && r->role_mask==key.role_mask)
        return (Fm24PiSelection){candidate,r->instructions,r->marking_target};
    size_t i=ep_pi_index(s,key);
    if(i<s->history_count && !s->history[i].inherited) {
        r=&s->history[i].row;
        return (Fm24PiSelection){candidate,r->instructions,r->marking_target};
    }
    if(!r || i<s->history_count) {
        Fm24PiSelection base=ep_pi_default(s,key,menu);
        if(base.role==candidate) return base;
    }
    return (Fm24PiSelection){.role=candidate};
}
/* Called on a private copy. Only live rows go to the sidecar and solver. */
static bool ep_pi_update(Fm24TacticsRoleStore *s,Fm24TacticsRoleRecord row,const Fm24TacticsRoleMenu *menu) {
    if(!fm24_tactics_role_record_valid(&row)) return false;
    const Fm24TacticsRoleRecord *old=ep_pi_active(s,row);
    if(old) row.slot=old->slot;
    Fm24PiSelection base=ep_pi_default(s,row,menu);
    if(!base.role) return false;
    const Fm27Role *def=&fm27_roles[base.role->role_index];
    bool implicit=row.role_id==def->role_id && row.role_mask==def->role_mask &&
        row.instructions==base.instructions && row.marking_target==base.marking_target;
    if(!old && implicit) return true;
    size_t i=ep_pi_index(s,row);
    bool inherit=false;
    if(i<s->history_count) {
        inherit=s->history[i].inherited && implicit;
        s->history[i]=s->history[--s->history_count];
    }
    bool switching=old ? old->role_id!=row.role_id || old->role_mask!=row.role_mask :
                         def->role_id!=row.role_id || def->role_mask!=row.role_mask;
    if(switching && (!old || old->instructions)) {
        if(s->history_count>=SIZE_MAX/sizeof *s->history) return false;
        Fm24PiMemory *h=realloc(s->history,(s->history_count+1)*sizeof *h);
        if(!h) return false;
        s->history=h;
        Fm24TacticsRoleRecord prior=old?*old:row;
        if(!old) {
            prior.role_id=def->role_id; prior.role_mask=def->role_mask;
            prior.instructions=base.instructions; prior.marking_target=base.marking_target;
        }
        h[s->history_count++]=(Fm24PiMemory){prior,!old};
    }
    return inherit?fm24_tactics_role_remove(s,row):fm24_tactics_role_put(s,row);
}
#endif
