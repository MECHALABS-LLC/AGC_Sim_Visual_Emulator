#ifndef ASM_H
#define ASM_H

#include "agc.h"

#define MEMSIZE 8192      /* flat demo address space (see README for the
                             real bank-switched map vs. this simplification) */

typedef enum {
    OP_NONE=0, OP_TC, OP_TCF, OP_CCS, OP_CA, OP_CS, OP_AD, OP_ADS, OP_MASK,
    OP_XCH, OP_TS, OP_DXCH, OP_DCA, OP_DCS, OP_INDEX, OP_DOUBLE, OP_DDOUBL,
    OP_COM, OP_INCR, OP_AUG, OP_DIM, OP_NOOP, OP_RELINT, OP_INHINT,
    OP_EXTEND, OP_MP, OP_DV, OP_SU, OP_MSU, OP_BZF, OP_BZMF, OP_EDRUPT,
    OP_RESUME, OP_DATA /* raw data word, not executable */
} Opcode;

typedef struct {
    Opcode op;
    int operand;        /* resolved absolute address (or literal for DATA) */
    bool has_operand;
    int src_line;
    char mnemonic[8];    /* for tracing/errors */
    char label[32];
} Instr;

typedef struct {
    AGC *cpu;
    Instr prog[MEMSIZE];
    bool  is_code[MEMSIZE];
    bool  is_defined[MEMSIZE];
    int   next_erasable;   /* simple bump allocator for ERASE directive */
    int   next_fixed;      /* bump allocator for code/data placement */
    int   nlabels;
    int   nerrors;
    int   nwarnings;
} Assembler;

void asm_init(Assembler *as, AGC *cpu, int code_origin, int erasable_origin);

/* Assembles yaYUL-style AGC source text (the real syntax used in the
 * chrislgarry/Apollo-11 repository). Returns true on success. */
bool asm_assemble(Assembler *as, const char *filename, const char *text);

/* Look up a symbol's resolved address (e.g. an entry point to call). -1 if unknown. */
int asm_lookup(Assembler *as, const char *name);

#endif
