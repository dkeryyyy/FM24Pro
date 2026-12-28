#ifndef FM24PRO_MATCH_DRAFT_H
#define FM24PRO_MATCH_DRAFT_H
/* UI-thread state. Raw UI owners never enter the snapshot or the solver.
 * Mac phase_inmatch.h owns the event state machine and XI matching rules. */
typedef struct {
    Fm24MatchSnapshot live;
    Fm24MatchDraft draft;
    uint32_t career,team,tactic;
    bool valid;
} EpDraft;

static void md_dispose(EpDraft *m) {
    fm24_tactics_role_dispose(&m->live.roles);
    fm24_tactics_role_dispose(&m->draft.committed.roles);
    memset(m,0,sizeof *m);
}
typedef enum { MD_FAILED=-1, MD_UNCHANGED, MD_CHANGED } MdChange;

/* A failed write to the detached pitch must not advance the draft. */
static bool md_copy(EpDraft *dst,const EpDraft *src) {
    *dst=*src;
    dst->live.roles=(Fm24TacticsRoleStore){0};
    dst->draft.committed.roles=(Fm24TacticsRoleStore){0};
    if(im_copy_roles(&dst->live.roles,&src->live.roles) &&
       im_copy_roles(&dst->draft.committed.roles,&src->draft.committed.roles)) return true;
    md_dispose(dst);
    return false;
}
static void md_accept(EpDraft *dst,EpDraft *next) {
    md_dispose(dst);
    *dst=*next;
    *next=(EpDraft){0};
}
static bool md_begin(EpDraft *m,const PeBoard *b,const uint32_t left[11],uint32_t slot,
                     const Fm24TacticsRoleStore *stored) {
    if(!pe_validate_board(b,true) || b->uid[0]!=left[0] || !pe_same_xi(left,b->uid)) return false;
    EpDraft next={.career=b->career,.team=b->team,.tactic=slot,.valid=true};
    if(!im_lineup(left,left,b->uid,next.live.uid,&next.live.pairs) ||
       memcmp(next.live.uid,b->uid,sizeof b->uid)) return false;
    memcpy(next.live.position,b->position,sizeof b->position);
    memcpy(next.live.left,left,sizeof next.live.left);
    for(size_t j=0;j<stored->count;j++) {
        Fm24TacticsRoleRecord r=stored->rows[j];
        if(r.career!=b->career || r.team!=b->team || r.tactic!=slot) continue;
        if(!fm24_tactics_role_put(&next.live.roles,r)) goto fail;
    }
    if(!im_capture(&next.draft,&next.live)) goto fail;
    md_dispose(m);
    *m=next;
    return true;
fail:
    md_dispose(&next);
    return false;
}
static bool md_restore(EpDraft *m,bool undo) {
    if(!m->valid || !im_rollback(&m->draft,&m->live.roles,undo)) return false;
    Fm24TacticsRoleStore roles=m->live.roles;
    m->live=m->draft.committed;
    m->live.roles=roles;
    return true;
}
static MdChange md_lineup(EpDraft *m,const uint32_t left[11],const uint32_t masks[11]) {
    Fm24MatchSnapshot *s=&m->live;
    if(!m->valid || !pe_valid_xi(left,true)) return MD_FAILED;
    if(!memcmp(left,s->left,sizeof s->left)) return MD_UNCHANGED;
    PeBoard b={.team=m->team,.career=m->career};
    ImPairs pairs=s->pairs;
    if(!im_lineup(s->left,left,s->uid,b.uid,&pairs)) return MD_FAILED;
    memcpy(b.position,s->position,sizeof b.position);
    if(!pe_validate_board(&b,true) || !pe_same_xi(b.uid,left)) return MD_FAILED;
    uint32_t ip[11],oop[11];
    memcpy(ip,s->left,sizeof ip);
    memcpy(oop,s->uid,sizeof oop);
    for(int i=0;i<11;i++) {
        ImPair p=pairs.slot[i];
        if(!p.incoming || !p.departed) continue;
        if(!ip[i]) ip[i]=p.departed;
        if(!oop[p.right]) oop[p.right]=p.departed;
    }
    for(unsigned phase=0;phase<2;phase++) for(int i=0;i<11;i++) {
        Fm24TacticsRoleRecord key={.career=m->career,.team=m->team,.tactic=m->tactic,
            .phase=phase,.slot=i+1,.position=phase?s->position[i]:masks[i]};
        im_inherit_slot(&s->roles,key,phase?oop:ip,phase?b.uid:left);
    }
    s->pairs=pairs;
    memcpy(s->uid,b.uid,sizeof s->uid);
    memcpy(s->left,left,sizeof s->left);
    return MD_CHANGED;
}
static bool md_reorder(EpDraft *m,const PeBoard *b) {
    if(!m->valid || !pe_validate_board(b,true) || !pe_same_xi(b->uid,m->live.left) ||
       (!memcmp(m->live.uid,b->uid,sizeof b->uid) &&
        !memcmp(m->live.position,b->position,sizeof b->position))) return false;
    ImPairs pairs=m->live.pairs;
    uint32_t mapped[11];
    if(b->uid[0]!=m->live.left[0] ||
       !im_lineup(m->live.left,m->live.left,b->uid,mapped,&pairs) ||
       memcmp(mapped,b->uid,sizeof mapped)) return false;
    m->live.pairs=pairs;
    memcpy(m->live.uid,b->uid,sizeof b->uid);
    memcpy(m->live.position,b->position,sizeof b->position);
    im_edit(&m->draft);
    return true;
}
static bool md_publish(EpDraft *m,PePtr db) {
    if(!m->valid || !db || m->live.uid[0]!=m->live.left[0] || !pe_same_xi(m->live.uid,m->live.left)) return false;
    PeBoard b={.team=m->team,.career=m->career};
    memcpy(b.uid,m->live.uid,sizeof b.uid);
    memcpy(b.position,m->live.position,sizeof b.position);
    if(!pe_validate_board(&b,true)) return false;
    /* Both allocations must succeed before exposing the revision. The
     * career slot is kept in the editor; the engine receives local slot 0. */
    Fm24MatchDraft d={0};
    Fm24TacticsRoleStore rows={0};
    if(!im_capture(&d,&m->live)) return false;
    bool ok=im_copy_roles(&rows,&m->live.roles);
    if(ok) {
        for(size_t i=0;i<rows.count;i++) rows.rows[i].tactic=0;
        ok=pe_publish_board(db,&b,&rows,true);
    }
    fm24_tactics_role_dispose(&rows);
    if(!ok) { fm24_tactics_role_dispose(&d.committed.roles); return false; }
    fm24_tactics_role_dispose(&m->draft.committed.roles);
    m->draft=d;
    return true;
}
/* A red card or a substitution already on the pitch survives Undo.
 * Rebase a copy of the accepted model; never publish outstanding edits. */
static bool md_rebase(EpDraft *m,PePtr db,const uint32_t masks[11],const uint32_t accepted[11]) {
    if(!m->valid || m->draft.applying || m->draft.cancelling || m->draft.await_close) return false;
    if(!m->draft.dirty && !memcmp(accepted,m->live.left,sizeof m->live.left)) return md_publish(m,db);
    EpDraft base={.valid=true,.career=m->career,.team=m->team,.tactic=m->tactic,
                  .live=m->draft.committed};
    base.live.roles=(Fm24TacticsRoleStore){0};
    if(!im_copy_roles(&base.live.roles,&m->draft.committed.roles)) return false;
    bool ok=md_lineup(&base,accepted,masks)==MD_CHANGED && md_publish(&base,db);
    if(ok) {
        fm24_tactics_role_dispose(&m->draft.committed.roles);
        m->draft.committed=base.draft.committed;
        base.draft.committed.roles=(Fm24TacticsRoleStore){0};
    }
    md_dispose(&base);
    return ok;
}

/* Only a confirmed dismissal can be accepted independently of other
 * pending commands. Never treat an intermediate empty row as a red card. */
static bool md_dismissals(const EpDraft *m,const uint32_t hidden[11],uint32_t accepted[11]) {
    memcpy(accepted,m->draft.committed.left,sizeof m->live.left);
    bool changed=false;
    for(int i=1;i<11;i++) {
        if(m->live.left[i] || !hidden[i] || im_index(m->live.left,hidden[i])>=0) continue;
        int k=im_index(accepted,hidden[i]);
        if(k>0) { accepted[k]=0; changed=true; }
    }
    return changed;
}
#endif
