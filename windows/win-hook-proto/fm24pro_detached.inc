/* Mac tactic_can_publish and tactic_is_match. These two virtual slots
 * belong only to CLIENT_TACTIC. MATCH_CLIENT_TACTIC has its own table.
 * The predicate may run in the middle of a native assignment. Defer all
 * reads of formation/people until the UI receives the update or drop. */
static bool ui_copy_assignment_exit(void *owner,uintptr_t caller) {
    return owner && caller==(uintptr_t)g_st.img.image+0x238c61 &&
           owner==atomic_load(&g_ui_oop_tactic);
}
static bool ui_copy_can_publish(void *owner) {
    InterlockedIncrement(&g_inflight);
    bool copy=owner && owner==atomic_load(&g_ui_oop_tactic);
    if(copy) atomic_store(&ui_copy_pending,true);
    bool ok=!copy && FN(0x231430,bool (*)(void *))(owner);
    InterlockedDecrement(&g_inflight);
    return ok;
}
static __attribute__((noinline)) bool ui_copy_is_match(void *owner) {
    InterlockedIncrement(&g_inflight);
    uintptr_t caller=(uintptr_t)__builtin_return_address(0);
    /* 238400 handles Pers/OPrs. The earlier 238c19 must still reach etup.
     * Only its final check at 238c5e guards the live TMsD selection. */
    bool match=ui_copy_assignment_exit(owner,caller) || FN(0x220a00,bool (*)(void *))(owner);
    InterlockedDecrement(&g_inflight);
    return match;
}
