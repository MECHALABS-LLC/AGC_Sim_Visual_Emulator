/* agc.h -- Core types for the Apollo Guidance Computer (Block II) emulator.
 *
 * Word format: 15 bits, one's-complement, sign-magnitude style:
 *   bit14        = sign (0=positive, 1=negative)
 *   bits13..0    = 14-bit magnitude
 *   All-ones word (0x7FFF) = "minus zero", distinct from 0x0000 "plus zero".
 * This matches the real AGC arithmetic unit exactly.
 */
#ifndef AGC_H
#define AGC_H

#include <stdint.h>
#include <stdbool.h>

#define AGC_WORDMASK   0x7FFF
#define AGC_SIGNBIT    0x4000

/* ---- Real Block II memory map (addresses in octal in the docs) ----
 *  0000-0007 : special registers aliased into erasable bank 0 (A,L,Q,EB,FB,Z,BB, free)
 *  0000-0377 : erasable bank 0   (fixed)
 *  0400-0777 : erasable bank 1   (fixed)
 *  1000-1377 : erasable bank 2   (fixed)
 *  1400-1777 : erasable bank 3-7 (switched by EB register)
 *  2000-3777 : fixed-switched bank (selected by FB register)
 *  4000-5777 : fixed-fixed bank 02 (always present)
 *  6000-7777 : fixed-fixed bank 03 (always present)
 */
#define E_BANK_SIZE   0400   /* octal 0400 = 256 decimal words per bank */
#define F_BANK_SIZE   02000  /* octal 2000 = 1024 decimal words per bank */
#define NUM_E_SWITCHED 8     /* banks 3..7 area, sized generously */
#define NUM_F_SWITCHED 40    /* banks addressable via FB, sized generously */

typedef struct {
    /* Registers -- these are ALSO addressable as erasable memory 0..6,
     * exactly like the real hardware (address 0 = A, 1 = L, 2 = Q, etc.) */
    int A, L, Q, EB, FB, Z, BB;

    bool extend;      /* EXTEND prefix flag: next opcode uses extended instr set */
    bool overflow;    /* set by AD/DOUBLE/etc, tested & cleared by TS */
    bool interrupts_enabled;
    long cycles;

    int pending_index;   /* nonzero => INDEX modifier applies to the *next* instruction only */

    /* Memory */
    int erasable0[E_BANK_SIZE];
    int erasable1[E_BANK_SIZE];
    int erasable2[E_BANK_SIZE];
    int erasable_sw[NUM_E_SWITCHED][E_BANK_SIZE];
    int fixed_sw[NUM_F_SWITCHED][F_BANK_SIZE];
    int fixed02[F_BANK_SIZE];
    int fixed03[F_BANK_SIZE];

    bool halted;
    bool trace;
} AGC;

void agc_init(AGC *c);
int  agc_read(AGC *c, int addr);
void agc_write(AGC *c, int addr, int value);

/* one's-complement helpers */
int  agc_negate(int word);
int  agc_add(AGC *c, int wa, int wb, bool *overflow);
double agc_decode(int word);      /* word -> fraction in (-1, 1) */
int    agc_encode(double v);      /* fraction -> word (rounds, clamps) */

/* Execute a single already-assembled program until HLT/limit reached */
void agc_run(AGC *c, int max_cycles);
void agc_step(AGC *c);

#endif
