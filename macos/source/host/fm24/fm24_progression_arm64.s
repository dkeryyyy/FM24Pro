// Mid-function adapters for the verified FM24 ARM64 progression instructions.
// Each site calls its adapter with BL through an island that uses x16. The
// native functions have already spilled LR, and x16 is dead at these sites.

.text
.p2align 2

.set frame_size, 0x2a0
.set saved_x9, 0x48
.set saved_lr, 0x98
.set saved_s0, 0xa0

.macro save_progression_state
    sub     sp, sp, #frame_size
    stp     x0, x1, [sp, #0x00]
    stp     x2, x3, [sp, #0x10]
    stp     x4, x5, [sp, #0x20]
    stp     x6, x7, [sp, #0x30]
    stp     x8, x9, [sp, #0x40]
    stp     x10, x11, [sp, #0x50]
    stp     x12, x13, [sp, #0x60]
    stp     x14, x15, [sp, #0x70]
    mrs     x16, nzcv
    stp     x17, x16, [sp, #0x80]
    stp     x29, x30, [sp, #0x90]
    add     x29, sp, #0x90

    stp     q0, q1, [sp, #0xa0]
    stp     q2, q3, [sp, #0xc0]
    stp     q4, q5, [sp, #0xe0]
    stp     q6, q7, [sp, #0x100]
    stp     q8, q9, [sp, #0x120]
    stp     q10, q11, [sp, #0x140]
    stp     q12, q13, [sp, #0x160]
    stp     q14, q15, [sp, #0x180]
    stp     q16, q17, [sp, #0x1a0]
    stp     q18, q19, [sp, #0x1c0]
    stp     q20, q21, [sp, #0x1e0]
    stp     q22, q23, [sp, #0x200]
    stp     q24, q25, [sp, #0x220]
    stp     q26, q27, [sp, #0x240]
    stp     q28, q29, [sp, #0x260]
    stp     q30, q31, [sp, #0x280]
.endmacro

.macro restore_progression_state
    ldp     q0, q1, [sp, #0xa0]
    ldp     q2, q3, [sp, #0xc0]
    ldp     q4, q5, [sp, #0xe0]
    ldp     q6, q7, [sp, #0x100]
    ldp     q8, q9, [sp, #0x120]
    ldp     q10, q11, [sp, #0x140]
    ldp     q12, q13, [sp, #0x160]
    ldp     q14, q15, [sp, #0x180]
    ldp     q16, q17, [sp, #0x1a0]
    ldp     q18, q19, [sp, #0x1c0]
    ldp     q20, q21, [sp, #0x1e0]
    ldp     q22, q23, [sp, #0x200]
    ldp     q24, q25, [sp, #0x220]
    ldp     q26, q27, [sp, #0x240]
    ldp     q28, q29, [sp, #0x260]
    ldp     q30, q31, [sp, #0x280]

    ldp     x0, x1, [sp, #0x00]
    ldp     x2, x3, [sp, #0x10]
    ldp     x4, x5, [sp, #0x20]
    ldp     x6, x7, [sp, #0x30]
    ldp     x8, x9, [sp, #0x40]
    ldp     x10, x11, [sp, #0x50]
    ldp     x12, x13, [sp, #0x60]
    ldp     x14, x15, [sp, #0x70]
    ldp     x17, x16, [sp, #0x80]
    msr     nzcv, x16
    ldp     x29, x30, [sp, #0x90]
    add     sp, sp, #frame_size
.endmacro

// 0x1d6ac00: use the compiled union count and multiplier. Skip the target
// recount and replay the straight-line 0x1d6acb4..0x1d6acf8 setup. Without a
// context, continue to the original branch destination at 0x1d6ac2c.
.globl _fm24_progression_arm_union_shim
.private_extern _fm24_progression_arm_union_shim
_fm24_progression_arm_union_shim:
    save_progression_state
    bl      _fm24_progression_arm_union
    cmn     x0, #1
    b.eq    Lunion_native
    mov     w21, w0
    fmov    s0, #1.0
    lsr     x1, x0, #32
    fmov    s1, w1
    stp     q0, q1, [sp, #saved_s0]
    ldr     x1, [sp, #saved_lr]
    add     x1, x1, #0x10c      // 0x1d6ac04 -> 0x1d6ad10
    str     x1, [sp, #saved_lr]
    restore_progression_state
    mov     w23, #0x45          // Loop exit processed attributes 0 through 68.
    str     w28, [sp, #0x68]
    str     w26, [sp, #0x74]
    mov     x28, #0
    str     wzr, [sp, #0x60]
    str     wzr, [sp, #0xd0]
    str     xzr, [sp, #0x188]
    mov     w20, #0
    str     wzr, [sp, #0x128]
    ldr     w8, [sp, #0xc8]
    cmp     w8, #5
    ldr     w8, [sp, #0x84]
    ccmp    w8, #7, #4, gt
    cset    w8, gt
    str     w8, [sp, #0x1c]
    ldr     w8, [sp, #0x178]
    sxth    w8, w8
    mov     w9, #0xf
    sub     w9, w9, w21
    sxtb    w10, w21
    ret
Lunion_native:
    restore_progression_state
    add     x30, x30, #0x28     // 0x1d6ac04 -> 0x1d6ac2c
    ret

.p2align 2
// 0x1d6acf8: the baseline trace captures the native recount without changing
// its result or any of the following arithmetic.
.globl _fm24_progression_arm_observe_union_shim
.private_extern _fm24_progression_arm_observe_union_shim
_fm24_progression_arm_observe_union_shim:
    save_progression_state
    mov     w0, w21
    bl      _fm24_progression_arm_observe_union
    restore_progression_state
    sub     w9, w9, w21
    ret

.p2align 2
// 0x1d6b530: a selected FM27 focus supplies its own representative attribute.
// This bypasses the native vector's construction and destruction as a pair.
.globl _fm24_progression_arm_focus_rep_shim
.private_extern _fm24_progression_arm_focus_rep_shim
_fm24_progression_arm_focus_rep_shim:
    save_progression_state
    mov     w0, w26
    bl      _fm24_progression_arm_focus_rep
    tbnz    w0, #31, Lfocus_native
    sxtw    x23, w0
    ldr     x1, [sp, #saved_lr]
    add     x1, x1, #0x88       // 0x1d6b534 -> 0x1d6b5bc
    str     x1, [sp, #saved_lr]
Lfocus_native:
    restore_progression_state
    ldr     x8, [sp, #0x158]
    ret

.p2align 2
// 0x1d6bbbc: replace the assembled coefficient and bonus before the native
// multiply, truncation, floor and clamping of the resulting candidate gain.
.globl _fm24_progression_arm_gain_shim
.private_extern _fm24_progression_arm_gain_shim
_fm24_progression_arm_gain_shim:
    cbnz    w20, Lgain_target
    cbz     w24, Lgain_resume
Lgain_target:
    save_progression_state
    mov     w0, w9
    mov     w1, w26
    mov     w2, w20
    mov     w3, w24
    ldr     w4, [sp, #(frame_size + 0xf4)]
    mov     x5, x19
    bl      _fm24_progression_arm_gain
    lsr     x1, x0, #32
    str     w1, [sp, #saved_s0]
    uxtw    x0, w0
    str     x0, [sp, #saved_x9]
    restore_progression_state
Lgain_resume:
    sxtb    w11, w8
    ret

.p2align 2
// 0x3af4de8: the native specialized path has selected a negative debt. The
// effective FM27 focus decides which debts enter the unchanged duration gate.
.globl _fm24_progression_arm_rehab_target_shim
.private_extern _fm24_progression_arm_rehab_target_shim
_fm24_progression_arm_rehab_target_shim:
    save_progression_state
    ldurb   w0, [x24, #-2]
    ldr     x1, [sp, #(frame_size + 0x08)]
    mov     w2, w19
    bl      _fm24_progression_arm_rehab_target
    tbnz    w0, #31, Lrehab_target_native
    ldr     x1, [sp, #saved_lr]
    cbz     w0, Lrehab_target_skip
    sub     x1, x1, #0x9c       // 0x3af4dec -> 0x3af4d50
    b       Lrehab_target_resume
Lrehab_target_skip:
    sub     x1, x1, #0xc4       // 0x3af4dec -> 0x3af4d28
Lrehab_target_resume:
    str     x1, [sp, #saved_lr]
Lrehab_target_native:
    restore_progression_state
    ldp     x9, x8, [sp, #0x18]
    ret

.p2align 2
// 0x3af4e9c: adjust the sampled recovery budget after the native eligibility
// and duration checks. Native code still caps the result at the injury debt.
.globl _fm24_progression_arm_rehab_shim
.private_extern _fm24_progression_arm_rehab_shim
_fm24_progression_arm_rehab_shim:
    save_progression_state
    ldr     w0, [sp, #(frame_size + 0x10)]
    ldurb   w1, [x24, #-2]
    ldr     x2, [sp, #(frame_size + 0x08)]
    mov     w3, w19
    bl      _fm24_progression_arm_rehab
    uxtw    x0, w0
    str     x0, [sp, #saved_x9]
    restore_progression_state
    ret

// 0x46c0eb8 has five integer arguments and writes through x2. Preserve
// the complete SIMD file around the C wrapper, including the upper lanes.
.text
.p2align 2
// Capture the caller's SP before any C prologue. The native query has
// two arguments. Tail-call, preserving the original return address.
.globl _pe_query_entry
.private_extern _pe_query_entry
_pe_query_entry:
    mov     x2, sp
    mov     x3, x30
    b       _fm24_phase_query

.globl _fm24_phase_engine_entry
.private_extern _fm24_phase_engine_entry
_fm24_phase_engine_entry:
    save_progression_state
    mov     x5, x30
    bl      _fm24_phase_engine_solve
    restore_progression_state
    ret

// 46c2b38 / 46c3718. Replay LDR before saving so q1's high lanes
// stay cleared. Native FSUB still consumes the original distance in s0.
.globl _fm24_phase_keeper_ip_offset_entry
.private_extern _fm24_phase_keeper_ip_offset_entry
_fm24_phase_keeper_ip_offset_entry:
    ldr     s1, [x25, #0xe48]
    save_progression_state
    mov     x0, x20
    bl      _fm24_phase_keeper_ip_offset
    str     s0, [sp, #0xb0]
    restore_progression_state
    ret

// 46c3754. Pass factor, original base and replayed product in s0..s2.
.globl _fm24_phase_keeper_ip_scale_entry
.private_extern _fm24_phase_keeper_ip_scale_entry
_fm24_phase_keeper_ip_scale_entry:
    save_progression_state
    mov     x0, x20
    fmov    s1, s8
    fmul    s8, s8, s0
    str     q8, [sp, #0x120]
    fmov    s2, s8
    bl      _fm24_phase_keeper_ip_scale
    str     s0, [sp, #0x120]
    restore_progression_state
    ret

// 46cf5c0. x20 is the solver actor. Only w23 is the working position,
// consumed by the remaining local tests. No player or manager field write.
.globl _fm24_phase_work_entry
.private_extern _fm24_phase_work_entry
_fm24_phase_work_entry:
    save_progression_state
    mov     x0, x20
    mov     w1, w23
    bl      _fm24_phase_work
    mov     w23, w0
    restore_progression_state
    ldr     x8, [x27]
    ret

// 46cff2c. Preserve the native w21 mask on both paths. Only the immediate
// b.ne may take the defender path for an eligible midfield actor.
.globl _fm24_phase_defence_entry
.private_extern _fm24_phase_defence_entry
_fm24_phase_defence_entry:
    ands    w21, w23, #0x1c
    b.eq    Lphase_midfield
    tst     w23, #0xc
    b.eq    Lphase_line_native
    // x20 is the solver's player. w21 is recomputed before resuming.
    ldr     w21, [x20, #0x16f8]
    tst     w21, #0x60
    b.eq    Lphase_line_native
    b       Lphase_adjust
Lphase_midfield:
    tst     w23, #0x1fe0
    b.eq    Lphase_line_native
Lphase_adjust:
    save_progression_state
    mov     x0, x20
    mov     w1, w23
    bl      _fm24_phase_defence_adjust
    cmp     w0, #1
    b.eq    Lphase_line_drop
    b.hi    Lphase_wing
    restore_progression_state
Lphase_line_native:
    ands    w21, w23, #0x1c
    ret
// Return codes 2/3 select factor 1/2. Keep the fullback work mask,
// lateral path, native s3 scaling and s2 amplitude. Only update the
// two scalar outputs of 46d008c..46d0094 in the saved register file.
Lphase_wing:
    sub     w0, w0, #1
    ucvtf   s0, w0
    ldr     s1, [sp, #0xd0]
    fmul    s0, s1, s0
    ldr     s1, [sp, #0xc0]
    fmul    s0, s1, s0
    ldr     s1, [sp, #0x190]
    fsub    s1, s1, s0
    str     s0, [sp, #0x150]
    str     s1, [sp, #0x190]
    restore_progression_state
    // Skip the original factor even when 47391bc retained the WB.
    and     w21, w23, #0x1c
    tst     w23, w23
    ret
Lphase_line_drop:
    restore_progression_state
    tst     w23, w23
    ret

// 46d0304: keep w8 unless this OOP solver supplies a new weight.
// Restore the full vector file and original flags before resuming.
.globl _fm24_phase_outlet_entry
.private_extern _fm24_phase_outlet_entry
_fm24_phase_outlet_entry:
    save_progression_state
    mov     x0, x20
    mov     w1, w23
    fmov    s0, s7
    mov     w2, w8
    bl      _fm24_phase_outlet_adjust
    str     w0, [sp, #0x40]
    restore_progression_state
    ldr     x9, [x20, #0x1d8]
    ret

// 465ed20 is reached only inside the native candidate loop. Resume
// at the original FCMP branch or use its existing negative exit at
// 465efec, including native memoization and the regular epilogue.
.globl _fm24_phase_cover_entry
.private_extern _fm24_phase_cover_entry
_fm24_phase_cover_entry:
    save_progression_state
    mov     x0, x19
    mov     w1, w28
    bl      _fm24_phase_cover_stop
    cbz     w0, Lphase_cover_resume
    ldr     x9, [sp, #saved_lr]
    add     x9, x9, #0x2c8
    str     x9, [sp, #saved_lr]
Lphase_cover_resume:
    restore_progression_state
    fcmp    s1, s0
    ret

// Keeper-only displacement. x21 is the reference used at 46c37f0.
// Replace only s9 and reproduce the native load of oriented distance.
.globl _fm24_phase_keeper_entry
.private_extern _fm24_phase_keeper_entry
_fm24_phase_keeper_entry:
    save_progression_state
    mov     x0, x20
    mov     x1, x21
    fmov    s0, s9
    bl      _fm24_phase_keeper_scale
    str     s0, [sp, #0x130]
    restore_progression_state
    ldr     s0, [x20, #0x1e8]
    ret

// Position promises. Each site is a BL in a frame with LR already saved.
// x16 is dead. The native string result address is already in x19 (status
// saves it at sp+8). Preserve x8 too, including the displaced writes to it.
// The title replaces a BL to the string move, never relocate that BL.
.globl _fm24_promise_title_entry
.private_extern _fm24_promise_title_entry
_fm24_promise_title_entry:
    mov     w2, w23
    mov     x3, x22
    b       _fm24_promise_title

// At 1a32ce4 x24 is the offer (panel+1b0), manager at offer+1d0.
// Supply LTC and reuse the position-only parameter and cleanup path.
.globl _fm24_promise_detail_entry
.private_extern _fm24_promise_detail_entry
_fm24_promise_detail_entry:
    cbz     x24, Lpromise_detail_original
    save_progression_state
    mov     w0, w27
    ldr     x1, [x24, #0x1d0]
    mov     w2, w22
    mov     w3, #0
    bl      _fm24_promise_text
    cbz     w0, Lpromise_detail_pass
    str     x0, [sp, #8]
    ldr     x9, [sp, #saved_lr]
    add     x10, x9, #0x4c8     // 1a331b0
    add     x9, x9, #0x858      // 1a33540 (no position)
    cmp     w22, #0
    csel    x9, x10, x9, gt
    str     x9, [sp, #saved_lr]
    restore_progression_state
    ret
Lpromise_detail_pass:
    restore_progression_state
Lpromise_detail_original:
    mov     x0, x26
    ret

.globl _fm24_promise_summary_entry
.private_extern _fm24_promise_summary_entry
_fm24_promise_summary_entry:
    save_progression_state
    mov     w0, w28
    mov     x1, x20
    mov     w2, w26
    mov     w3, #1
    bl      _fm24_promise_text
    cbz     w0, Lpromise_summary_pass
    str     x0, [sp, #8]
    ldr     x9, [sp, #saved_lr]
    sub     x10, x9, #0x304     // 1a28ad0
    sub     x9, x9, #0x1fc      // 1a28bd8 (no position)
    cmp     w26, #0
    csel    x9, x10, x9, gt
    str     x9, [sp, #saved_lr]
    restore_progression_state
    mov     w25, w26            // position, not the role index
    ret
Lpromise_summary_pass:
    restore_progression_state
    mov     w8, #0xa915
    ret

.globl _fm24_promise_target_entry
.private_extern _fm24_promise_target_entry
_fm24_promise_target_entry:
    save_progression_state
    mov     w0, w28
    mov     x1, x20
    mov     w2, w25
    mov     w3, #2
    bl      _fm24_promise_text
    cbz     w0, Lpromise_target_pass
    str     x0, [sp, #8]
    ldr     x9, [sp, #saved_lr]
    add     x10, x9, #0x458     // 1a2a598
    add     x9, x9, #0x608      // 1a2a748 (no position)
    cmp     w25, #0
    csel    x9, x10, x9, gt
    str     x9, [sp, #saved_lr]
    restore_progression_state
    mov     w22, w25
    ret
Lpromise_target_pass:
    restore_progression_state
    sxtb    x8, w22
    ret

// 1a2ac1c is shared. Select the position wording by flags only. The
// promise type in w26, the progress grade and the dates stay untouched.
.globl _fm24_promise_status_entry
.private_extern _fm24_promise_status_entry
_fm24_promise_status_entry:
    save_progression_state
    mov     w0, w26
    ldr     x9, [sp, #0x90]
    ldur    x1, [x9, #-0x60]   // saved x6 / MPmg
    bl      _fm24_promise_status
    cbz     w0, Lpromise_status_pass
    restore_progression_state
    cmp     w26, #208
    ret
Lpromise_status_pass:
    restore_progression_state
    cmp     w26, #0x18
    ret

// 1a4db48: the continuation still uses the real promise in x22, the
// original notification flag in x21 and FM's own lifecycle and morale calls.
.globl _fm24_promise_reason_entry
.private_extern _fm24_promise_reason_entry
_fm24_promise_reason_entry:
    save_progression_state
    bl      _fm24_promise_reason
    cbz     w0, Lpromise_reason_pass
    str     x0, [sp, #0x10]
    ldr     x9, [sp, #saved_lr]
    add     x9, x9, #0xec       // 1a4dc38
    str     x9, [sp, #saved_lr]
    restore_progression_state
    ret
Lpromise_reason_pass:
    restore_progression_state
    ldr     w25, [x2, #0x44]
    ret
