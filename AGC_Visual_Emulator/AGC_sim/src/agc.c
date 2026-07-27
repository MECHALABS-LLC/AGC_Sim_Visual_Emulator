#include <stdio.h>
#include <string.h>
#include <math.h>
#include "agc.h"
#include "asm.h"   /* for Instr / Assembler, used by the executor */

void agc_init(AGC *c) {
    memset(c, 0, sizeof(*c));
    c->interrupts_enabled = true;
}

/* ---------- one's-complement arithmetic (matches real AGC AU) ---------- */

int agc_negate(int word) {
    return (~word) & AGC_WORDMASK;
}

int agc_add(AGC *c, int wa, int wb, bool *overflow) {
    (void)c;
    int sum = (wa & AGC_WORDMASK) + (wb & AGC_WORDMASK);
    if (sum & 0x8000) {           /* carry out of bit 14: end-around carry */
        sum = (sum & AGC_WORDMASK) + 1;
    }
    sum &= AGC_WORDMASK;
    bool signA = (wa & AGC_SIGNBIT) != 0;
    bool signB = (wb & AGC_SIGNBIT) != 0;
    bool signR = (sum & AGC_SIGNBIT) != 0;
    if (overflow) *overflow = (signA == signB) && (signR != signA);
    return sum;
}

double agc_decode(int word) {
    word &= AGC_WORDMASK;
    int value = (word < AGC_SIGNBIT) ? word : (word - AGC_WORDMASK);
    return value / 16384.0;
}

int agc_encode(double v) {
    if (v > 0.999938964) v = 0.999938964;
    if (v < -0.999938964) v = -0.999938964;
    int count = (int)lround(fabs(v) * 16384.0);
    if (count > 16383) count = 16383;
    if (v < 0) return AGC_WORDMASK - count;
    return count;
}

/* ---------- memory: registers are memory-mapped exactly as in hardware ---------- */

extern Assembler *g_active_asm; /* set by main; executor needs the code/data store */

int agc_read(AGC *c, int addr) {
    switch (addr) {
        case 0: return c->A & AGC_WORDMASK;
        case 1: return c->L & AGC_WORDMASK;
        case 2: return c->Q & AGC_WORDMASK;
        case 3: return c->EB & AGC_WORDMASK;
        case 4: return c->FB & AGC_WORDMASK;
        case 5: return c->Z & AGC_WORDMASK;
        case 6: return c->BB & AGC_WORDMASK;
        default:
            if (g_active_asm && addr >= 0 && addr < MEMSIZE)
                return g_active_asm->prog[addr].operand & AGC_WORDMASK;
            return 0;
    }
}

void agc_write(AGC *c, int addr, int value) {
    value &= AGC_WORDMASK;
    switch (addr) {
        case 0: c->A = value; return;
        case 1: c->L = value; return;
        case 2: c->Q = value; return;
        case 3: c->EB = value; return;
        case 4: c->FB = value; return;
        case 5: c->Z = value; return;
        case 6: c->BB = value; return;
        default:
            if (g_active_asm && addr >= 0 && addr < MEMSIZE) {
                g_active_asm->prog[addr].op = OP_DATA;
                g_active_asm->prog[addr].operand = value;
                g_active_asm->is_code[addr] = false;
            }
            return;
    }
}

/* ---------- CPU execution ---------- */

static int resolve_operand(AGC *c, Instr *ins) {
    int addr = ins->operand;
    if (c->pending_index) {
        int idx = c->pending_index;
        c->pending_index = 0;
        addr = (addr + idx) & 0x1FFF; /* wrap within our flat demo space */
    }
    return addr;
}

void agc_step(AGC *c) {
    if (c->halted) return;
    if (!g_active_asm) { c->halted = true; return; }
    if (c->Z < 0 || c->Z >= MEMSIZE) { c->halted = true; return; }

    Instr ins = g_active_asm->prog[c->Z];
    if (!g_active_asm->is_code[c->Z] && ins.op != OP_DATA) {
        /* fetching an undefined cell -- treat as NOOP-halt for safety */
        c->halted = true;
        return;
    }
    int here = c->Z;
    int next = c->Z + 1;
    bool was_extend = c->extend;
    c->extend = false; /* EXTEND applies to exactly one following instruction */

    int K = resolve_operand(c, &ins);

    if (c->trace) {
        fprintf(stderr, "%04o  %-6s %-8s  A=%06o(%+.5f) L=%06o Q=%04o OV=%d\n",
                here, ins.mnemonic, ins.has_operand ? ins.label : "",
                c->A, agc_decode(c->A), c->L, c->Q, c->overflow);
    }

    switch (ins.op) {
        case OP_TC: {
            /* Real Block II hardware special-cases K==2 (register Q's own
               address): "TC Q" is the standard subroutine-return idiom --
               it jumps to whatever address is *stored in* Q, rather than
               jumping to address 2 itself. Every other "TC K" jumps to the
               literal address K. Either way, Q is updated with the return
               address for the *next* call. */
            int target = (K == 2) ? agc_read(c, 2) : K;
            c->Q = next;
            next = target;
            break;
        }
        case OP_TCF: {
            next = K;
            break;
        }
        case OP_CCS: {
            int val = agc_read(c, K);
            int sval = (val < AGC_SIGNBIT) ? val : (val - AGC_WORDMASK);
            if (sval > 0) { c->A = val - 1; }
            else if (val == 0) { c->A = 0; next = next + 1; }
            else if (val == AGC_WORDMASK) { c->A = 0; next = next + 3; }
            else { /* negative, not -0 */
                int mag = AGC_WORDMASK - val; /* magnitude */
                c->A = (mag - 1) & AGC_WORDMASK;
                next = next + 2;
            }
            break;
        }
        case OP_CA: c->A = agc_read(c, K); break;
        case OP_CS: c->A = agc_negate(agc_read(c, K)); break;
        case OP_AD: {
            bool ov;
            c->A = agc_add(c, c->A, agc_read(c, K), &ov);
            c->overflow = ov;
            break;
        }
        case OP_ADS: {
            bool ov;
            int m = agc_read(c, K);
            int r = agc_add(c, m, c->A, &ov);
            agc_write(c, K, r);
            c->A = r;
            c->overflow = ov;
            break;
        }
        case OP_MASK: c->A = c->A & agc_read(c, K); break;
        case OP_XCH: { int t = agc_read(c, K); agc_write(c, K, c->A); c->A = t; break; }
        case OP_TS: {
            agc_write(c, K, c->A & AGC_WORDMASK);
            if (c->overflow) { next = next + 1; c->overflow = false; }
            break;
        }
        case OP_DXCH: {
            int tA = agc_read(c, K), tL = agc_read(c, K+1);
            agc_write(c, K, c->A); agc_write(c, K+1, c->L);
            c->A = tA; c->L = tL;
            break;
        }
        case OP_DCA: { c->L = agc_read(c, K+1); c->A = agc_read(c, K); break; }
        case OP_DCS: { c->L = agc_negate(agc_read(c, K+1)); c->A = agc_negate(agc_read(c, K)); break; }
        case OP_INDEX: c->pending_index = agc_read(c, K); break;
        case OP_DOUBLE: { bool ov; c->A = agc_add(c, c->A, c->A, &ov); c->overflow = ov; break; }
        case OP_DDOUBL: {
            bool ov1, ov2;
            c->L = agc_add(c, c->L, c->L, &ov1);
            c->A = agc_add(c, c->A, c->A, &ov2);
            if (ov1) c->A = agc_add(c, c->A, 1, &ov2); /* carry from L doubling, approx */
            c->overflow = ov2;
            break;
        }
        case OP_COM: c->A = agc_negate(c->A); break;
        case OP_INCR: { bool ov; agc_write(c, K, agc_add(c, agc_read(c,K), 1, &ov)); break; }
        case OP_AUG: {
            int v = agc_read(c, K);
            if (v == AGC_WORDMASK) { agc_write(c, K, 0); }
            else if (v & AGC_SIGNBIT) agc_write(c, K, v - 1);
            else agc_write(c, K, v + 1);
            break;
        }
        case OP_DIM: {
            int v = agc_read(c, K);
            if (v == 0 || v == AGC_WORDMASK) { /* stays */ }
            else if (v & AGC_SIGNBIT) agc_write(c, K, v + 1);
            else agc_write(c, K, v - 1);
            break;
        }
        case OP_NOOP: break;
        case OP_RELINT: c->interrupts_enabled = true; break;
        case OP_INHINT: c->interrupts_enabled = false; break;
        case OP_EXTEND: c->extend = true; break;
        case OP_MP: {
            double a = agc_decode(c->A), k = agc_decode(agc_read(c,K));
            double p = a * k;
            c->L = agc_encode((p * 16384.0 - floor(p*16384.0)) ); /* low-order remainder, approx */
            c->A = agc_encode(p);
            break;
        }
        case OP_DV: {
            double a = agc_decode(c->A), k = agc_decode(agc_read(c,K));
            double q = (k != 0.0) ? a / k : 0.0;
            c->L = c->A; /* remainder approximation */
            c->A = agc_encode(q);
            break;
        }
        case OP_SU: { bool ov; c->A = agc_add(c, c->A, agc_negate(agc_read(c,K)), &ov); c->overflow = ov; break; }
        case OP_MSU: { bool ov; c->A = agc_add(c, c->A, agc_negate(agc_read(c,K)), &ov); c->overflow = false; (void)ov; break; }
        case OP_BZF: if (c->A == 0 || c->A == AGC_WORDMASK) next = K; break;
        case OP_BZMF: if (c->A & AGC_SIGNBIT) next = K; break;
        case OP_EDRUPT: break;
        case OP_RESUME: break;
        case OP_DATA:
            /* executing a data word: real hardware would garbage-execute it;
               we treat it as an error/halt for safety in this simulator */
            fprintf(stderr, "*** attempted to execute a DATA word at %04o -- halting\n", here);
            c->halted = true;
            return;
        default:
            fprintf(stderr, "*** unknown opcode at %04o -- halting\n", here);
            c->halted = true;
            return;
    }

    (void)was_extend;
    c->Z = next;
    c->cycles++;
}

void agc_run(AGC *c, int max_cycles) {
    int n = 0;
    while (!c->halted && n < max_cycles) {
        agc_step(c);
        n++;
    }
}
