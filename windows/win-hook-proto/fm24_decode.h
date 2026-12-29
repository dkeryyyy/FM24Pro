/* fm24_decode.h — x86-64 instruction decoder with relocation metadata.
 * Shared by fm24pro_bridge.c (trampoline) and the host-side test.
 * Self-contained: no Windows or engine dependencies.
 *
 * Covers legacy prefixes, REX, 0F/0F38/0F3A maps, 2/3-byte VEX, ModRM/SIB/
 * disp, opcode immediates, moffs, string/push/pop forms, and the branch /
 * RIP-relative operands needed for trampoline relocation. Opcodes that are
 * not recognised return 0 so the caller can degrade safely.
 */
#ifndef FM24_DECODE_H
#define FM24_DECODE_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef struct {
    int len;                 /* instruction length, 0 on error */
    bool rip_relative;       /* has a RIP-relative disp32 operand */
    int rip_disp_pos;        /* file offset of that disp32        */
    uint64_t rip_target;     /* absolute target of the disp32     */
    bool branch_rel;         /* rel32/rel8 branch (call/jmp/jcc)  */
    int branch_pos;          /* offset of the rel operand         */
    int branch_rel_len;      /* 4 or 1                            */
    uint64_t branch_target;  /* absolute branch target            */
} Fm24Insn;

/* x86 displacement fields need not be four-byte aligned. */
static int32_t fm24_disp32(const uint8_t *p) {
    int32_t value;
    memcpy(&value, p, sizeof value);
    return value;
}

/* Decode one instruction at `code` (virtual address `va`). Fills *out.
 * Returns the instruction length, or 0 when the encoding is not recognised. */
static int decode_insn(const uint8_t *code, uint64_t va, Fm24Insn *out) {
    memset(out, 0, sizeof *out);
    int i = 0;
    uint32_t rex = 0;
    bool have66 = false, have67 = false;

    /* ---- legacy prefixes ---- */
    for (;;) {
        uint8_t c = code[i];
        if (c == 0x66) { have66 = true; i++; }
        else if (c == 0x67) { have67 = true; i++; }
        else if (c == 0xF2 || c == 0xF3 || c == 0xF0) { i++; }
        else if (c == 0x2E || c == 0x36 || c == 0x3E || c == 0x26 ||
                 c == 0x64 || c == 0x65) { i++; }
        else break;
        if (i > 15) return 0;
    }
    /* ---- VEX ---- */
    bool vex = false;
    if (code[i] == 0xC5) {
        /* 2-byte VEX (C5 byte2): no imm; modrm follows unless it is a
         * legacy-compatible opcode. Treat as VEX: length = 2 + modrm part. */
        vex = true; i += 2;
    } else if (code[i] == 0xC4) {
        vex = true; i += 3;
    }
    /* ---- REX ---- */
    if (!vex) {
        while (code[i] >= 0x40 && code[i] <= 0x4F) { rex = code[i]; i++; }
    }
    if (i >= 64) return 0;

    /* ---- VEX: consume opcode byte (+ map byte); no immediates except a
     * few group forms we do not special-case. ModRM handled below. ---- */
    if (vex) {
        i++; /* opcode byte (VEX maps 0F/0F38/0F3A implicitly) */
        if (i >= 64) return 0;
        /* VEX instructions always carry a ModRM byte (except a handful of
         * legacy-alias forms); decode it without immediates. */
        uint8_t modrm = code[i]; i++;
        uint8_t mod = modrm >> 6, rm = modrm & 7;
        if (mod != 3) {
            if (rm == 4) {
                uint8_t sib = code[i]; i++;
                uint8_t base = sib & 7;
                if (mod == 0 && base == 5) {
                    out->rip_relative = true; out->rip_disp_pos = i;
                    out->rip_target = va + i + 4 + fm24_disp32(code + i);
                    i += 4;
                } else if (mod == 0) i += 1;
                else if (mod == 1) i += 1;
                else i += 4;
            } else {
                if (mod == 0 && rm == 5) {
                    out->rip_relative = true; out->rip_disp_pos = i;
                    out->rip_target = va + i + 4 + fm24_disp32(code + i);
                    i += 4;
                } else if (mod == 0) i += 1;
                else if (mod == 1) i += 1;
                else i += 4;
            }
        }
        out->len = i;
        return i;
    }

    uint8_t op = code[i];
    int map = 0; /* 0 = primary, 1 = 0F, 2 = 0F38, 3 = 0F3A */
    if (op == 0x0F) {
        i++;
        uint8_t op2 = code[i];
        if (op2 == 0x38) { map = 2; i++; }
        else if (op2 == 0x3A) { map = 3; i++; }
        else { map = 1; }
        i++;
        op = code[i - 1];
        if (i > 64) return 0;
    }

    bool has_modrm = false, imm8 = false, imm16 = false, imm32 = false, imm64 = false;

    if (map == 0) {
        switch (op) {
        /* ADD/OR/ADC/SBB/AND/SUB/XOR/CMP family (reg,r/m) */
        case 0x00: case 0x01: case 0x02: case 0x03:
        case 0x08: case 0x09: case 0x0A: case 0x0B:
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x18: case 0x19: case 0x1A: case 0x1B:
        case 0x20: case 0x21: case 0x22: case 0x23:
        case 0x28: case 0x29: case 0x2A: case 0x2B:
        case 0x30: case 0x31: case 0x32: case 0x33:
        case 0x38: case 0x39: case 0x3A: case 0x3B:
            has_modrm = true; break;
        /* test r/m, imm */
        case 0xA8: imm8 = true; break;                 /* test AL, imm8 */
        case 0xA9: imm32 = have66 ? (imm16 = true, true) : true; break; /* test eAX, imm */
        case 0xF6: case 0xF7:
            has_modrm = true;
            { /* F6/F7: /0 /1 use imm8 */
                uint8_t reg = (code[i + 1] >> 3) & 7;
                if (reg == 0 || reg == 1) imm8 = true;
            }
            break;
        /* AL / eAX accumulator immediate forms (no ModRM) */
        case 0x04: case 0x0C: case 0x14: case 0x1C:
        case 0x24: case 0x2C: case 0x34: case 0x3C:
            imm8 = true; break;
        case 0x05: case 0x0D: case 0x15: case 0x1D:
        case 0x25: case 0x2D: case 0x35: case 0x3D:
            imm32 = have66 ? (imm16 = true, true) : true; break;
        /* mov r/m, imm */
        case 0xC6: has_modrm = true; imm8 = true; break;
        case 0xC7: has_modrm = true; imm32 = true; break;
        /* group1 shift/arith imm */
        case 0x80: case 0x82: case 0x83: has_modrm = true; imm8 = true; break;
        case 0x81: has_modrm = true; imm32 = true; break;
        /* ENTER imm16, imm8 */
        case 0xC8: imm16 = true; imm8 = true; break;
        /* x87 integer/FP opcodes D8-DF (ModRM-based) */
        case 0xD8: case 0xD9: case 0xDA: case 0xDB:
        case 0xDC: case 0xDD: case 0xDE: case 0xDF:
            has_modrm = true; break;
        /* shift by imm (group2) */
        case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3:
            has_modrm = true;
            if (op == 0xC0 || op == 0xC1) imm8 = true;
            break;
        /* imul r, r/m, imm */
        case 0x6B: has_modrm = true; imm8 = true; break;
        case 0x69: has_modrm = true; imm32 = true; break;
        case 0x6A: imm8 = true; break;
        case 0x6C: case 0x6D: case 0x6E: case 0x6F:
            has_modrm = true; break;  /* ins/outs have no modrm but are rare */
        /* push/pop r64 */
        case 0x50: case 0x51: case 0x52: case 0x53:
        case 0x54: case 0x55: case 0x56: case 0x57:
        case 0x58: case 0x59: case 0x5A: case 0x5B:
        case 0x5C: case 0x5D: case 0x5E: case 0x5F:
            return i + 1;
        /* push imm */
        case 0x68: imm32 = true; break;
        /* mov r8, imm8 (REX+B) */
        case 0xB0: case 0xB1: case 0xB2: case 0xB3:
        case 0xB4: case 0xB5: case 0xB6: case 0xB7:
            imm8 = true; break;
        /* mov r, imm (opcode-broad) */
        case 0xB8: case 0xB9: case 0xBA: case 0xBB:
        case 0xBC: case 0xBD: case 0xBE: case 0xBF:
            imm32 = have66 ? (imm16 = true, true) : true; break;
        /* moffs */
        case 0xA0: case 0xA2: imm64 = true; break;
        case 0xA1: case 0xA3: imm64 = true; break;
        /* string ops (no imm, no modrm) */
        case 0xA4: case 0xA5: case 0xA6: case 0xA7:
        case 0xAA: case 0xAB: case 0xAC: case 0xAD:
        case 0xAE: case 0xAF:
            return i + 1;
        /* invalid/legacy segment push-pop (1 byte in 64-bit) */
        case 0x06: case 0x07: case 0x0E: case 0x16: case 0x17:
        case 0x1E: case 0x1F: case 0x60: case 0x61: case 0x62: case 0x63:
            if (op == 0x63) has_modrm = true; /* movsxd */
            else return i + 1;
            break;
        /* xchg r, r (opcode+reg) and nop */
        case 0x90: return i + 1;
        case 0x91: case 0x92: case 0x93: case 0x94: case 0x95:
        case 0x96: case 0x97: case 0x98: case 0x99:
        case 0x9C: case 0x9D: case 0x9E: case 0x9F:
        case 0xEC: case 0xED: case 0xEE: case 0xEF:
        case 0xCF: case 0xF4: case 0xF5:
        case 0x2F: case 0x37: case 0x3F:   /* DAS / AAA / AAS */
        case 0xCB: case 0xCE: case 0xF1:   /* retf / into / int1 */
        case 0x9A: case 0xEA:              /* call/jmp far (rare in 64-bit) */
            return i + 1;
        case 0xE4: case 0xE5: case 0xE6: case 0xE7:
            imm8 = true; break;              /* in/out imm8 */
        case 0xC3: return i + 1;             /* ret */
        case 0xC2: case 0xCA: imm16 = true; break;  /* ret imm16 */
        case 0xC9: case 0xD4: case 0xD5: case 0xD6: case 0xD7:
        case 0xF8: case 0xF9: case 0xFA: case 0xFB:
        case 0xFC: case 0xFD: case 0xCC: case 0xCD:
            if (op == 0xCD) imm8 = true;
            else return i + 1;
            break;
        case 0x8F: has_modrm = true; break;  /* pop r/m */
        case 0xFF: has_modrm = true; break;  /* group5 (inc/dec/call/jmp/push) */
        case 0xFE: has_modrm = true; break;  /* group4 */
        case 0x8D: has_modrm = true; break;  /* lea */
        case 0x84: case 0x85: case 0x86: case 0x87:
        case 0x88: case 0x89: case 0x8A: case 0x8B:
        case 0x8C: case 0x8E:
            has_modrm = true; break;
        /* jcc rel8 / jrcxz */
        default:
            if (op >= 0x70 && op <= 0x7F) {
                out->branch_rel = true; out->branch_pos = i + 1;
                out->branch_rel_len = 1;
                out->branch_target = va + i + 2 + (int8_t)code[i + 1];
                return i + 2;
            }
            if (op == 0xE0 || op == 0xE1 || op == 0xE2 || op == 0xE3) {
                out->branch_rel = true; out->branch_pos = i + 1;
                out->branch_rel_len = 1;
                out->branch_target = va + i + 2 + (int8_t)code[i + 1];
                return i + 2;
            }
            if (op == 0xE8 || op == 0xE9) {
                out->branch_rel = true; out->branch_pos = i + 1;
                out->branch_rel_len = 4;
                out->branch_target = va + i + 5 + fm24_disp32(code + i + 1);
                return i + 5;
            }
            if (op == 0xEB) {
                out->branch_rel = true; out->branch_pos = i + 1;
                out->branch_rel_len = 1;
                out->branch_target = va + i + 2 + (int8_t)code[i + 1];
                return i + 2;
            }
            return 0; /* unrecognised */
        }
    } else {
        /* ---- 0F / 0F38 / 0F3A maps ---- */
        if (op >= 0x80 && op <= 0x8F) {
            /* `i` already points at the rel32 (the 0F+op bytes were
             * consumed above), so the next instruction is at va+i+4. */
            out->branch_rel = true; out->branch_pos = i;
            out->branch_rel_len = 4;
            out->branch_target = va + i + 4 + fm24_disp32(code + i);
            return i + 4;
        }
        /* 0F 00-0F 01, 0F 0D (path), 0F 18-0F 1F, 0F AE: modrm, group imm */
        if ((op >= 0x00 && op <= 0x01) || op == 0x0D ||
            (op >= 0x18 && op <= 0x1F) || op == 0xAE ||
            (op >= 0xBA && op <= 0xBF) || (op >= 0xC7 && op <= 0xCF)) {
            has_modrm = true;
            uint8_t reg = (code[i + 1] >> 3) & 7;
            if (op == 0xBA && (reg == 4 || reg == 5 || reg == 6 || reg == 7)) imm8 = true;
            if (op == 0xC7 && (reg == 3 || reg == 4 || reg == 5 || reg == 6 || reg == 7)) {
                /* cmpxchg8b/16b group + vpor etc: no imm for most; conservative */
            }
            if (op == 0x0D) { /* prefetch / pathstart: no imm */ }
        }
        /* 0F 05 (syscall), 0F 06/07/08/09, 0F 30-0F 34, 0F 77-0F 7F,
         * 0F 8E-0F 9F already handled, 0F B1-B6 lock/cmpxchg: no modrm/imm
         * or modrm-only. Default: modrm-only for the vast majority of SSE. */
        if (op == 0x05 || (op >= 0x06 && op <= 0x09) ||
            (op >= 0x30 && op <= 0x34) || (op >= 0x77 && op <= 0x7F) ||
            op == 0xB2 || op == 0xB3 || op == 0xB4 || op == 0xB5 ||
            op == 0xB6 || op == 0xB7 || op == 0xC5 || op == 0xC6) {
            /* some carry modrm; treat as modrm-only unless known no-modrm */
            if (op == 0x05 || (op >= 0x30 && op <= 0x34) ||
                (op >= 0x77 && op <= 0x7F) || op == 0xC5 || op == 0xC6) {
                /* rd/wrmsr, xgetbv, rdtsc, emms, frcinr? — no modrm */
                return i + 1;
            }
            has_modrm = true;
        } else {
            /* everything else in the 0F maps: modrm-only (SSE/integer) */
            has_modrm = true;
        }
    }

    /* ---- ModRM + SIB + disp ---- */
    if (has_modrm) {
        uint8_t modrm = code[i]; i++;
        uint8_t mod = modrm >> 6;
        uint8_t rm = modrm & 7;
        bool rex_b = (rex & 1) != 0;
        if (mod != 3) {
            if (rm == 4 && !rex_b) {
                uint8_t sib = code[i]; i++;
                uint8_t base = sib & 7;
                if (mod == 0 && base == 5) {
                    out->rip_relative = true; out->rip_disp_pos = i;
                    out->rip_target = va + i + 4 + fm24_disp32(code + i);
                    i += 4;
                } else if (mod == 0) i += 1;
                else if (mod == 1) i += 1;
                else if (mod == 2) i += 4;
            } else {
                if (mod == 0 && rm == 5) {
                    out->rip_relative = true; out->rip_disp_pos = i;
                    out->rip_target = va + i + 4 + fm24_disp32(code + i);
                    i += 4;
                } else if (mod == 0) i += 1;
                else if (mod == 1) i += 1;
                else if (mod == 2) i += 4;
            }
        }
    }
    /* ---- immediates ---- */
    if (imm8) i += 1;
    if (imm16) i += 2;
    if (imm32) i += (have66 ? 2 : 4);
    if (imm64) i += (have67 ? 2 : 8);

    out->len = i;
    return i;
}

#endif /* FM24_DECODE_H */
