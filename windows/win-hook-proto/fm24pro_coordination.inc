/* Eight scalar / conditional operations in the Epic movement and pressing
 * routines. The host calls neither the UI nor the allocator here. Mac's
 * source role, manual overrides and match timeline remain authoritative. */
typedef struct {
    struct {float lo; uint32_t upper[3];} x[16];
    uintptr_t r15,r14,r13,r12,rbx,rbp,rdi,rsi,r11,r10,r9,r8,rdx,rcx,rax,flags;
} EpRegisters;
_Static_assert(offsetof(EpRegisters,rax)==368 && sizeof(EpRegisters)==384,"Epic frame");
#ifdef EP_COORD_TEST
#define EP_MS __attribute__((ms_abi))
#define EP_THIRD test_third
#else
#define EP_MS
#define EP_THIRD FN(0x43f0fe0,PeThird)
#endif

/* 534ec86 loads holder->candidate[r12]. All three distance/cache
 * paths join at 534f2a7. Keep the angle vetoes and negative epilogue. */
static bool ep_cover_stop(PePtr p, unsigned index, float goal) {
    if (!pe_scope || pe_scope->press_actor != p || pe_scope->phase ||
        !pe_enabled || !pe.ready || p[0x119a] != 1 || !(goal > 30.f)) return 0;
    unsigned s = p[0x6bc];
    if (!s || s >= PE_XI || pe.slots[s].player != p || pe_blocked(s) ||
        !(pe.oop[s] & 0xfc) || ((pe.match[0xaa5] | pe.match[0xaa6]) & 1) ||
        pe_ptr(pe.match,0xe378)) return 0;
    PePtr holder = pe_ptr(p,0x13b0), opp = pe_ptr(p,0x1d8);
    if (!pe_address(holder) || !ep_frame_read(holder,0x1400) || !pe_address(opp) || pe_ptr(holder,0x1d0) != opp ||
        pe_ptr(pe.match,0xce08) != opp || pe_ptr(holder,0x1c8) != pe.match ||
        index >= PE_XI || index >= pe_word(holder,0x12f8)) return 0;
    PePtr other = pe_ptr(holder,0x1290+8*index);
    /* The native loop already loaded this actor. Check the bound XI and
     * current target instead of guessing a second defender by proximity. */
    if (!pe_address(other) || !ep_frame_read(other,0x1400) || other == p || other[0x6bc] >= PE_XI ||
        pe.slots[other[0x6bc]].player != other || pe_ptr(other,0x13b0) != holder) return 0;
    PePtr pitch = pe_ptr(pe.match,0xce68);
    unsigned dir = holder[0x1ec];
    if (!pe_address(pitch) || !ep_frame_read(pitch,0x218) || dir > 1 || p[0x1ec] != 1-dir ||
        pe_ptr(pe.match,0xce20) != (dir ? opp : pe.team)) return 0;
    float xy[2], centre[2], dist;
    memcpy(xy,p+0x180,sizeof xy);
    memcpy(centre,pitch+0x1b0+0x60*dir,sizeof centre);
    memcpy(&dist,p+0x1e8,sizeof dist);
    float dx = xy[0]-centre[0], dy = xy[1]-centre[1];
    bool stop = pe_cover_stop(pe.oop[s],p[0x119a],goal,sqrtf(dx*dx+dy*dy),
                              dist,pe_word(p,0x14fc));
    if (stop) ++pe.cover_stops;
    return stop;
}


static bool ep_keeper_open(PePtr a) {
    return pe_scope && pe_scope->keeper && pe_enabled && pe.ready && a &&
        a==pe.slots[0].player && !a[0x6bc] && a[0x1ec]<=1 && pe.match &&
        !pe_ptr(pe.match,0xe378) && !((pe.match[0xaa5]|pe.match[0xaa6])&1) &&
        !pe.states[1][0].manual && !pe.states[0][0].manual;
}
static bool ep_bpg(PePtr a) {
    if(!ep_keeper_open(a) || pe_scope->phase!=1) return false;
    const PeSnapshot *v=&pe.states[1][0];
    return pe_keeper_ip_bpg(v->role.key,v->work.role_id,v->work.duty_id);
}
static float ep_sweep(PePtr a,const void *ref,float value) {
    if(!ep_keeper_open(a) || !ref || (a[0x1ec]==1)!=(pe_ptr(pe.match,0xce20)==pe.team)) return value;
    const PeSnapshot *v=&pe.states[0][0];
    if(!v->role.key || pe_ptr(a,0x1e0)!=pe.manager || !pe.manager) return value;
    unsigned kind=!strcmp(v->role.key,"OPSweeperKeeper")?53:
                  !strcmp(v->role.key,"OPLineKeeper")?54:0;
    float y;
    memcpy(&y,(const uint8_t *)ref+4,4);
    /* 44bf401 reads the line byte, 44bf414..433 compute (40-line)/200. */
    return pe_keeper_scale(kind,pe.manager[0x1838],a[0x1ec]?y:-y,value);
}
static bool ep_field_open(PePtr a) {
    if(!pe_scope || pe_scope->solver!=a || pe_scope->phase || pe_scope->keeper ||
       !pe_enabled || !pe.ready || !a) return false;
    PePtr ball=pe_ptr(pe.match,0xd2b8);
    return pe_address(ball) && ep_frame_read(ball,0x1040) &&
           ep_frame_read(pe_ptr(pe.match,0xce68),0x290) && ep_frame_read(pe_ptr(ball,0x1038),1);
}
static bool ep_coord_value(unsigned op, EpRegisters *f) {
    PePtr a=(PePtr)f->r13;
    switch(op) {
    case 0: case 1: {
        float d=f->x[7].lo, offset=10.973f;
        if(ep_bpg(a) && isfinite(d)) offset=pe_keeper_ip_offset(offset);
        f->x[7].lo=d-offset;
        return offset!=10.973f;
    }
    case 2: {
        float factor=f->x[1].lo, base=f->x[6].lo, value=base*factor;
        f->x[6].lo=ep_bpg(a)?pe_keeper_ip_scale(value,base,factor):value;
        return f->x[6].lo!=value;
    }
    case 3: {
        float value=f->x[6].lo;
        f->x[6].lo=ep_sweep(a,(PePtr)f->r12,value);
        return f->x[6].lo!=value;
    }
    case 4: return ep_cover_stop((PePtr)f->rsi,(unsigned)f->r12,f->x[0].lo);
    }
    a=(PePtr)f->r15;
    if(!pe_scope || pe_scope->solver!=a) return false;
    if(op==5 && !pe.has_allocation) return false;
    if(op==7 && !(f->r13&0x7800)) return false;
    if(!ep_field_open(a)) return false;
    uint32_t work=(uint32_t)f->r13;
    if(op==5) {
        uint32_t pos=pe_work_position(a,work,EP_THIRD);
        if(pos==work) return false;
        f->r13=pos;
        return true;
    }
    if(op==6) {
        /* At 44cf0bd XMM11 is zero. The native block at 44cf116
         * multiplies XMM3 by XMM2 and reduces XMM9 by the product. */
        if(work==4 || work==8 || work==0x20 || work==0x40) {
            unsigned factor=pe_wing_decision(a,work,EP_THIRD);
            if(!factor) return false;
            f->x[11].lo=f->x[2].lo*(f->x[3].lo*(float)factor);
            f->x[9].lo-=f->x[11].lo;
            ++pe.wings;
            return true;
        }
        if(!(work&0x1fe0) || !pe_line_decision(a,work,EP_THIRD)) return false;
        ++pe.behavior_line;
        return true;
    }
    /* XMM15 is the clamped Y. EAX feeds clamp(0,20) and the two
     * complementary weights at 44cf52d..566. Preserve all other terms. */
    uint32_t w=pe_outlet_decision(a,work,f->x[15].lo,(uint32_t)f->rax,EP_THIRD);
    if(w==(uint32_t)f->rax) return false;
    f->rax=w;
    ++pe.behavior_outlet;
    return true;
}
static bool growth_operation(unsigned,EpRegisters *);
static EP_MS __attribute__((used,noinline)) int ep_coord_run(unsigned op, EpRegisters *f) {
#if !defined(EP_COORD_TEST) || defined(EP_GROWTH_TEST)
    if(op>=8) return growth_operation(op,f);
#endif
    bool changed=ep_coord_value(op,f);
#ifndef EP_COORD_TEST
    if(changed && pe_scope && pe.ready) {
        static _Thread_local unsigned seen[2][8];
        if(seen[pe_scope->side][op]++<2)
            diag("MATCH adjust op=%u side=%s phase=%s tick=%u",op,
                 pe_scope->side?"ai":"human",pe_scope->phase?"ip":"oop",pe.tick);
    }
#endif
    return changed;
}
#undef EP_THIRD
#undef EP_MS
/* These entries are reached by JMP inside a function with a 16-byte
 * aligned frame. No synthetic return addresses. Save even the volatile
 * registers and reserve the Win64 home area before the C call. */
static PePtr ep_coord_next[24] __attribute__((used));
#ifdef __APPLE__
#define EP_LOCAL "_"
#else
#define EP_LOCAL ""
#endif
#define EP_XMM(i,off) "movaps %xmm" #i "," #off "(%rsp)\n"
#define EP_XBACK(i,off) "movaps " #off "(%rsp),%xmm" #i "\n"
#define EP_ALL_X(M) M(0,32) M(1,48) M(2,64) M(3,80) M(4,96) M(5,112) M(6,128) M(7,144) \
    M(8,160) M(9,176) M(10,192) M(11,208) M(12,224) M(13,240) M(14,256) M(15,272)
#define EP_SAVE(k) "pushfq\npushq %rax\npushq %rcx\npushq %rdx\npushq %r8\npushq %r9\npushq %r10\npushq %r11\n" \
    "pushq %rsi\npushq %rdi\npushq %rbp\npushq %rbx\npushq %r12\npushq %r13\npushq %r14\npushq %r15\n" \
    "subq $288,%rsp\n" EP_ALL_X(EP_XMM) "leaq 32(%rsp),%rdx\nmovl $" #k ",%ecx\ncallq " EP_LOCAL "ep_coord_run\n"
#define EP_BACK EP_ALL_X(EP_XBACK) "addq $288,%rsp\npopq %r15\npopq %r14\npopq %r13\npopq %r12\n" \
    "popq %rbx\npopq %rbp\npopq %rdi\npopq %rsi\npopq %r11\npopq %r10\npopq %r9\npopq %r8\n" \
    "popq %rdx\npopq %rcx\npopq %rax\npopfq\n"
#define EP_RESUME(off) "jmpq *" EP_LOCAL "ep_coord_next+" #off "(%rip)\n"
#define EP_STUB(n,code) static __attribute__((used,naked,noinline)) void ep_step_##n(void){__asm__(code);}
EP_STUB(0,EP_SAVE(0) EP_BACK EP_RESUME(0))
EP_STUB(1,EP_SAVE(1) EP_BACK EP_RESUME(8))
EP_STUB(2,"maxss %xmm0,%xmm1\n" EP_SAVE(2) EP_BACK EP_RESUME(16))
EP_STUB(3,EP_SAVE(3) EP_BACK "mulss 0x1e8(%r13),%xmm6\n" EP_RESUME(24))
EP_STUB(4,EP_SAVE(4) "test %eax,%eax\njnz 1f\n" EP_BACK
    "mulss %xmm7,%xmm1\nucomiss %xmm1,%xmm0\n" EP_RESUME(32) "1:\n" EP_BACK EP_RESUME(64))
EP_STUB(5,EP_SAVE(5) EP_BACK "movq (%r14),%rdi\nmovl 0xaa4(%rdi),%r8d\n" EP_RESUME(40))
EP_STUB(6,EP_SAVE(6) "test %eax,%eax\njnz 1f\n" EP_BACK
    "testb $0x1c,%r13b\njnz 2f\n" EP_RESUME(48) "1:\n" EP_BACK "testl %r13d,%r13d\n2:\n" EP_RESUME(72))
EP_STUB(7,EP_SAVE(7) EP_BACK "movq 0x1d8(%r15),%rcx\n" EP_RESUME(56))
#if !defined(EP_COORD_TEST) || defined(EP_GROWTH_TEST)
/* Each bypass rejoins the same native frame at the consumer. */
EP_STUB(8,EP_SAVE(8) "test %eax,%eax\njnz 1f\n" EP_BACK
    "movq 8(%r13),%rax\nmovslq 4(%rax),%rax\n" EP_RESUME(80) "1:\n" EP_BACK EP_RESUME(144))
EP_STUB(9,EP_SAVE(9) "test %eax,%eax\njnz 1f\n" EP_BACK
    "movq 8(%rdi),%rax\nmovslq 4(%rax),%rax\n" EP_RESUME(88) "1:\n" EP_BACK EP_RESUME(152))
EP_STUB(10,EP_SAVE(10) EP_BACK "movsbl %al,%ebx\nxorps %xmm1,%xmm1\n" EP_RESUME(96))
EP_STUB(11,EP_SAVE(11) "test %eax,%eax\njnz 1f\n" EP_BACK
    "movq 0x618(%rbp),%rax\n" EP_RESUME(104) "1:\n" EP_BACK EP_RESUME(160))
EP_STUB(12,"movq -0x30(%rbp),%rcx\nmovq -0x28(%rbp),%rax\n" EP_SAVE(12)
    "test %eax,%eax\njnz 1f\n" EP_BACK EP_RESUME(112) "1:\n" EP_BACK EP_RESUME(168))
EP_STUB(13,"movzbl -8(%rbp),%eax\nmovzbl %bl,%r12d\n" EP_SAVE(13) EP_BACK EP_RESUME(120))
EP_STUB(14,"movl -8(%rbp),%eax\n" EP_SAVE(14) EP_BACK "cmpb %bl,%al\n" EP_RESUME(128))
EP_STUB(15,"movl -4(%rbp),%esi\n" EP_SAVE(15) "test %eax,%eax\njnz 1f\n"
    EP_BACK "cmpb %al,-8(%rbp)\n" EP_RESUME(136) "1:\n" EP_BACK "cmpb %al,%sil\n" EP_RESUME(176))
#endif
#undef EP_STUB
#undef EP_RESUME
#undef EP_BACK
#undef EP_SAVE
#undef EP_ALL_X
#undef EP_XBACK
#undef EP_XMM
#undef EP_LOCAL

#ifndef EP_COORD_TEST
typedef struct {
    uint32_t site,len;
    void (*step)(void);
    uint8_t original[10],installed[10];
    bool armed;
} EpCoord;
static EpCoord ep_steps[]={
    {0x44bf2ab,8,ep_step_0,{0xf3,0x0f,0x5c,0x3d,0x6d,0xe1,0x55,0x01}},
    {0x44c0f7d,8,ep_step_1,{0xf3,0x0f,0x5c,0x3d,0x9b,0xc4,0x55,0x01}},
    {0x44c0fb3,8,ep_step_2,{0xf3,0x0f,0x5f,0xc8,0xf3,0x0f,0x59,0xf1}},
    {0x44c2cec,9,ep_step_3,{0xf3,0x41,0x0f,0x59,0xb5,0xe8,0x01,0x00,0x00}},
    {0x534f2af,7,ep_step_4,{0xf3,0x0f,0x59,0xcf,0x0f,0x2e,0xc1}},
    {0x44ce57b,10,ep_step_5,{0x49,0x8b,0x3e,0x44,0x8b,0x87,0xa4,0x0a,0x00,0x00}},
    {0x44cf0bd,6,ep_step_6,{0x41,0xf6,0xc5,0x1c,0x75,0x60}},
    {0x44cf4a9,7,ep_step_7,{0x49,0x8b,0x8f,0xd8,0x01,0x00,0x00}},
};
static bool ep_coord_change(EpCoord *s,bool on) {
    PePtr p=g_st.img.image+s->site;
    if(s->armed==on) return true;
    if(memcmp(p,on?s->original:s->installed,s->len)) return false;
    DWORD old;
    if(!VirtualProtect(p,s->len,PAGE_EXECUTE_READWRITE,&old)) return false;
    memcpy(p,on?s->installed:s->original,s->len);
    s->armed=on;
    BOOL flushed=FlushInstructionCache(GetCurrentProcess(),p,s->len);
    return VirtualProtect(p,s->len,old,&old) && flushed;
}
static bool ep_coord_remove(void) {
    bool ok=true;
    for(unsigned i=0;i<8;i++) if(!ep_coord_change(ep_steps+i,false)) ok=false;
    return ok;
}
static bool ep_coord_install(void) {
    for(unsigned i=0;i<8;i++) {
        EpCoord *s=&ep_steps[i];
        PePtr p=g_st.img.image+s->site;
        if(!ui_full_rva_prologue_ok(s->site,s->original,s->len)) return false;
        ep_coord_next[i]=p+s->len;
    }
    ep_coord_next[8]=g_st.img.image+0x5351b2d;
    ep_coord_next[9]=g_st.img.image+0x44cf123;
    if(!ui_full_rva_prologue_ok(0x1b86b5b,(const uint8_t[]){0x8b,0x88,0xe8,0x09,0x00,0x00,0x48,0x8b,0x86,0x38,0x01,0x00,0x00,0x3b,0x88,0x18,0x23,0x00,0x00,0x0f},20)) return false;
    if(!ui_full_rva_prologue_ok(0x1b86c23,(const uint8_t[]){0x48,0x8b,0x86,0x38,0x01,0x00,0x00,0x40,0x88,0xb8,0x1e,0x23,0x00,0x00,0x48,0x8b,0x86,0x38,0x01,0x00},20)) return false;
    if(!ui_full_rva_prologue_ok(0x1b86c3f,(const uint8_t[]){0x8b,0x89,0xe8,0x09,0x00,0x00,0x89,0x88,0x18,0x23,0x00,0x00,0x89,0xf8,0x48,0x83,0xc4,0x38,0x5f,0x5e},20)) return false;
    /* 43f0fe0 samples the ball history at +0x9e8, then compares Y
     * to signed half-length minus length/3 according to the attacker. */
    if(!ui_full_rva_prologue_ok(0x43f0fe0,(const uint8_t[]){0x56,0x57,0x48,0x83,0xec,0x38,0x48,0x89,0xd6,0x48,0x89,0xcf,0x48,0xc7,0x44,0x24,0x20,0x00,0x00,0x00},20)) return false;
    if(!ui_full_rva_prologue_ok(0x43f1007,(const uint8_t[]){0xe8,0x04,0xe0,0xff,0xff,0x48,0x8b,0x87,0x10,0x0d,0x00,0x00,0x48,0x8b,0x88,0x68,0xce,0x00,0x00,0xf3},20)) return false;
    if(!ui_full_rva_prologue_ok(0x43f1022,(const uint8_t[]){0xf3,0x0f,0x5e,0x05,0xb6,0x01,0x37,0x01,0xf3,0x0f,0x58,0x81,0x8c,0x02,0x00,0x00,0x48,0x39,0xb0,0x20},20)) return false;
    if(!ui_full_rva_prologue_ok(0x43ef010,(const uint8_t[]){0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x38,0x4d,0x89,0xc6,0x48,0x8b,0x81,0x10,0x0d,0x00,0x00,0x8b},20)) return false;
    if(!ui_full_rva_prologue_ok(0x5351b2d,(const uint8_t[]){0xc6,0x86,0x87,0x14,0x00,0x00,0x00,0x31,0xdb,0x89,0xd8,0x0f,0x28,0xb4,0x24,0xa0,0x00,0x00,0x00,0x0f},20)) return false;
    if(!ui_full_rva_prologue_ok(0x44cf123,(const uint8_t[]){0x48,0x8b,0x8f,0x78,0xe3,0x00,0x00,0x48,0x85,0xc9,0x0f,0x84,0xfb,0x00,0x00,0x00,0x80,0xb9,0xb1,0x0d},20)) return false;
    if(!ui_full_rva_prologue_ok(0x534ec86,(const uint8_t[]){0x4a,0x8b,0x9c,0xe1,0x90,0x12,0x00,0x00,0x48,0x39,0xf3,0x74,0xdd,0x80,0xbb,0x9a,0x11,0x00,0x00,0x00},20)) return false;
    if(!ui_full_rva_prologue_ok(0x534f2b6,(const uint8_t[]){0x0f,0x86,0xb4,0xf9,0xff,0xff,0x66,0x83,0xfd,0x4b,0x0f,0x8f,0xaa,0xf9,0xff,0xff,0x48,0x8b,0x8e,0xd0},20)) return false;
    if(!ui_full_rva_prologue_ok(0x44cf52d,(const uint8_t[]){0x31,0xd2,0x85,0xc0,0x0f,0x4f,0xd0,0x83,0xfa,0x14,0xb9,0x14,0x00,0x00,0x00,0x0f,0x4d,0xd1,0x0f,0x57},20)) return false;
    if(!ui_full_rva_prologue_ok(0x44bf401,(const uint8_t[]){0x8b,0x89,0x38,0x18,0x00,0x00,0x84,0xc9,0xba,0x0b,0x00,0x00,0x00,0x0f,0x45,0xd1,0x0f,0xbe,0xca,0xba},20)) return false;
    for(unsigned i=0;i<8;i++) {
        EpCoord *s=&ep_steps[i];
        PePtr addr=g_st.img.image+s->site, relay=alloc_near_relay(addr,(void *)s->step);
        if(!relay) return false;
        int64_t d=(int64_t)(uintptr_t)relay-(int64_t)(uintptr_t)(addr+5);
        if(d<INT32_MIN || d>INT32_MAX) return false;
        int32_t offset=(int32_t)d;
        memset(s->installed,0x90,s->len);
        s->installed[0]=0xe9;
        memcpy(s->installed+1,&offset,4);
    }
    for(unsigned i=0;i<8;i++) if(!ep_coord_change(ep_steps+i,true)) return false;
    diag("MATCH coordination=8/8 third=43f0fe0 press=534de90");
    return true;
}
#endif
