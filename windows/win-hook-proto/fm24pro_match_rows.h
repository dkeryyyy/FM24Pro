#ifndef FM24PRO_MATCH_ROWS_H
#define FM24PRO_MATCH_ROWS_H
/* Only the already validated, separately owned right-hand tactic may
 * supply these scalar rows. No native object or pointer is copied back. */
typedef struct {
    unsigned row[11];
    unsigned char *person[11],*mask[11];
    int32_t old[11],wanted[11];
    uint32_t prior[11],position[11];
    bool applied;
} MdRows;

static void md_revert_rows(MdRows *x) {
    if(!x->applied) return;
    for(int i=0;i<11;i++) {
        if(x->old[i]!=x->wanted[i]) memcpy(x->person[i],&x->old[i],4);
        if(x->prior[i]!=x->position[i]) memcpy(x->mask[i],&x->prior[i],4);
    }
    x->applied=false;
}

static MdChange md_apply_rows(MdRows *x,bool (*put)(int32_t,int32_t)) {
    unsigned seen=0;
    for(int i=0;i<11;i++) {
        unsigned k=x->row[i];
        if(k>=26 || (seen&(1u<<k)) || !x->person[i] || !x->mask[i] ||
           memcmp(x->person[i],&x->old[i],4) || memcmp(x->mask[i],&x->prior[i],4))
            return MD_FAILED;
        seen|=1u<<k;
    }
    for(int i=0;i<11;i++) {
        if(x->prior[i]!=x->position[i]) {
            x->applied=true;
            memcpy(x->mask[i],&x->position[i],4);
        }
        if(x->wanted[i]!=x->old[i]) {
            x->applied=true;
            if(!put(x->row[i],x->wanted[i])) goto fail;
        }
    }
    for(int i=0;i<11;i++)
        if(memcmp(x->person[i],&x->wanted[i],4) || memcmp(x->mask[i],&x->position[i],4)) goto fail;
    return x->applied?MD_CHANGED:MD_UNCHANGED;
fail:
    md_revert_rows(x);
    return MD_FAILED;
}
#endif
