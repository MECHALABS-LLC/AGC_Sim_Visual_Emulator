#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "asm.h"

typedef struct { char name[32]; int value; bool is_addr; } Symbol;
#define MAXSYMS 4096
static Symbol g_syms[MAXSYMS];
static int g_nsyms = 0;

/* A handful of standard AGC named constants that normally live in
   FIXED_FIXED_CONSTANT_POOL.agc / the assembler's built-ins. We seed the
   common ones so real excerpts that reference them will resolve. */
static void seed_builtin_constants(void) {
    const char *bitnames[15];
    for (int i = 1; i <= 14; i++) {
        char nm[8]; snprintf(nm, sizeof(nm), "BIT%d", i);
        strncpy(g_syms[g_nsyms].name, nm, 31);
        g_syms[g_nsyms].value = 1 << (i-1);
        g_syms[g_nsyms].is_addr = false;
        g_nsyms++;
    }
    (void)bitnames;
    const char *regnames[] = {"A","L","Q","EB","FB","Z","BB"};
    for (int i = 0; i < 7; i++) {
        strncpy(g_syms[g_nsyms].name, regnames[i], 31);
        g_syms[g_nsyms].value = i;
        g_syms[g_nsyms].is_addr = true;
        g_nsyms++;
    }
}

static Symbol *find_symbol(const char *name) {
    for (int i = 0; i < g_nsyms; i++)
        if (strcmp(g_syms[i].name, name) == 0) return &g_syms[i];
    return NULL;
}

static Symbol *define_symbol(const char *name, int value, bool is_addr) {
    Symbol *s = find_symbol(name);
    if (!s) {
        s = &g_syms[g_nsyms++];
        strncpy(s->name, name, 31);
        s->name[31]=0;
    }
    s->value = value;
    s->is_addr = is_addr;
    return s;
}

int asm_lookup(Assembler *as, const char *name) {
    (void)as;
    Symbol *s = find_symbol(name);
    return s ? s->value : -1;
}

void asm_init(Assembler *as, AGC *cpu, int code_origin, int erasable_origin) {
    memset(as, 0, sizeof(*as));
    as->cpu = cpu;
    as->next_fixed = code_origin;
    as->next_erasable = erasable_origin;
    g_nsyms = 0;
    seed_builtin_constants();
}

typedef struct { const char *mn; Opcode op; bool needs_operand; } OpDef;
static const OpDef OPTABLE[] = {
    {"TC", OP_TC, true}, {"TCF", OP_TCF, true}, {"CCS", OP_CCS, true},
    {"CA", OP_CA, true}, {"CS", OP_CS, true}, {"AD", OP_AD, true},
    {"ADS", OP_ADS, true}, {"MASK", OP_MASK, true}, {"MSK", OP_MASK, true},
    {"XCH", OP_XCH, true}, {"TS", OP_TS, true}, {"DXCH", OP_DXCH, true},
    {"DCA", OP_DCA, true}, {"DCS", OP_DCS, true}, {"INDEX", OP_INDEX, true},
    {"DOUBLE", OP_DOUBLE, false}, {"DDOUBL", OP_DDOUBL, false},
    {"COM", OP_COM, false}, {"INCR", OP_INCR, true}, {"AUG", OP_AUG, true},
    {"DIM", OP_DIM, true}, {"NOOP", OP_NOOP, false}, {"RELINT", OP_RELINT, false},
    {"INHINT", OP_INHINT, false}, {"EXTEND", OP_EXTEND, false},
    {"MP", OP_MP, true}, {"DV", OP_DV, true}, {"SU", OP_SU, true},
    {"MSU", OP_MSU, true}, {"BZF", OP_BZF, true}, {"BZMF", OP_BZMF, true},
    {"EDRUPT", OP_EDRUPT, false}, {"RESUME", OP_RESUME, false},
    {NULL, OP_NONE, false}
};

static const OpDef *find_op(const char *mn) {
    for (int i = 0; OPTABLE[i].mn; i++)
        if (strcasecmp(OPTABLE[i].mn, mn) == 0) return &OPTABLE[i];
    return NULL;
}

/* directives that we recognize but which do not themselves place a word */
static bool is_ignored_directive(const char *mn) {
    static const char *ign[] = {"BLOCK","BANK","SETLOC","COUNT*","COUNT",
        "SUBRO","EBANK=","MEMORY","EQUALS","CHECK=","SBANK=", NULL};
    for (int i = 0; ign[i]; i++) if (strcasecmp(ign[i], mn) == 0) return true;
    return false;
}

typedef struct { char label[32]; char op[16]; char operand[32]; bool has_label; bool has_operand; } Line;

static void strip_comment(char *s) {
    char *h = strchr(s, '#');
    if (h) *h = 0;
}
static void rstrip(char *s) {
    int n = strlen(s);
    while (n > 0 && (s[n-1]=='\n'||s[n-1]=='\r'||s[n-1]==' '||s[n-1]=='\t')) s[--n] = 0;
}

/* Parse one physical line into (optional label, opcode, optional operand).
   Real yaYUL source: label starts in column 1 (no leading whitespace);
   if the line starts with whitespace, there is no label. */
static bool parse_line(const char *raw, Line *out) {
    memset(out, 0, sizeof(*out));
    char buf[512];
    strncpy(buf, raw, sizeof(buf)-1);
    buf[sizeof(buf)-1]=0;
    strip_comment(buf);
    rstrip(buf);
    if (buf[0] == 0) return false;

    bool has_leading_ws = (buf[0]==' ' || buf[0]=='\t');
    char *p = buf;
    char tokens[4][64];
    int ntok = 0;
    while (*p && ntok < 4) {
        while (*p==' '||*p=='\t') p++;
        if (!*p) break;
        char *start = p;
        while (*p && *p!=' ' && *p!='\t') p++;
        int len = (int)(p - start);
        if (len > 63) len = 63;
        strncpy(tokens[ntok], start, len);
        tokens[ntok][len]=0;
        ntok++;
    }
    if (ntok == 0) return false;

    int idx = 0;
    if (!has_leading_ws) {
        strncpy(out->label, tokens[0], 31);
        out->has_label = true;
        idx = 1;
    }
    if (idx >= ntok) { /* label-only line (e.g. plain fall-through label) */
        return out->has_label;
    }
    strncpy(out->op, tokens[idx], 15);
    idx++;
    if (idx < ntok) {
        strncpy(out->operand, tokens[idx], 31);
        out->has_operand = true;
    }
    return true;
}

/* Evaluate an OCT/DEC style numeric literal or a `=` expression operand */
static bool parse_number(const char *tok, bool as_octal, double *out) {
    char *end;
    if (as_octal) {
        long v = strtol(tok, &end, 8);
        if (*end) return false;
        *out = (double)v;
    } else {
        double v = strtod(tok, &end);
        if (*end) return false;
        *out = v;
    }
    return true;
}

bool asm_assemble(Assembler *as, const char *filename, const char *text) {
    char *copy = strdup(text);
    char *saveptr = NULL;
    char *line = strtok_r(copy, "\n", &saveptr);

    /* -------- PASS 1: assign addresses to every label -------- */
    int fixed_pc = as->next_fixed;
    int erasable_pc = as->next_erasable;
    int lineno = 0;
    while (line) {
        lineno++;
        Line L;
        if (parse_line(line, &L)) {
            if (strcasecmp(L.op, "ERASE") == 0) {
                if (L.has_label) define_symbol(L.label, erasable_pc, true);
                erasable_pc++;
            } else if (strcasecmp(L.op, "=") == 0 || strcasecmp(L.op,"EQUALS")==0) {
                /* handled in pass 2 once all other addresses are known;
                   still need a placeholder now so forward refs don't explode */
                if (L.has_label) define_symbol(L.label, 0, false);
            } else if (strcasecmp(L.op, "OCT")==0 || strcasecmp(L.op,"DEC")==0 ||
                       strcasecmp(L.op,"2DEC")==0 || strcasecmp(L.op,"DEC*")==0) {
                if (L.has_label) define_symbol(L.label, fixed_pc, true);
                fixed_pc++;
            } else if (is_ignored_directive(L.op)) {
                /* no word emitted */
                if (L.has_label) define_symbol(L.label, fixed_pc, true);
            } else if (L.op[0] == 0) {
                if (L.has_label) define_symbol(L.label, fixed_pc, true);
            } else if (find_op(L.op)) {
                if (L.has_label) define_symbol(L.label, fixed_pc, true);
                fixed_pc++;
            } else {
                /* unknown directive: warn, skip, don't consume a word */
                fprintf(stderr, "warning: %s:%d: unrecognized directive '%s' (ignored)\n",
                        filename, lineno, L.op);
                as->nwarnings++;
                if (L.has_label) define_symbol(L.label, fixed_pc, true);
            }
        }
        line = strtok_r(NULL, "\n", &saveptr);
    }

    /* -------- PASS 2: resolve `=` expressions, then encode -------- */
    free(copy);
    copy = strdup(text);
    saveptr = NULL;
    line = strtok_r(copy, "\n", &saveptr);
    fixed_pc = as->next_fixed;
    erasable_pc = as->next_erasable;
    lineno = 0;
    while (line) {
        lineno++;
        Line L;
        if (parse_line(line, &L)) {
            if (strcasecmp(L.op, "=") == 0 || strcasecmp(L.op,"EQUALS")==0) {
                if (L.has_operand) {
                    Symbol *ref = find_symbol(L.operand);
                    double numval;
                    if (ref) {
                        define_symbol(L.label, ref->value, ref->is_addr);
                    } else if (parse_number(L.operand, true, &numval)) {
                        define_symbol(L.label, (int)numval, false);
                    } else {
                        fprintf(stderr, "error: %s:%d: undefined symbol '%s' in EQUALS\n",
                                filename, lineno, L.operand);
                        as->nerrors++;
                    }
                }
            } else if (strcasecmp(L.op, "ERASE") == 0) {
                as->is_code[erasable_pc] = false;
                as->is_defined[erasable_pc] = true;
                erasable_pc++;
            } else if (strcasecmp(L.op, "OCT")==0) {
                double v;
                if (!L.has_operand || !parse_number(L.operand, true, &v)) {
                    fprintf(stderr, "error: %s:%d: bad OCT operand\n", filename, lineno);
                    as->nerrors++; v = 0;
                }
                int word = ((long)v) & AGC_WORDMASK;
                as->prog[fixed_pc].op = OP_DATA;
                as->prog[fixed_pc].operand = word;
                as->is_code[fixed_pc] = false;
                as->is_defined[fixed_pc] = true;
                fixed_pc++;
            } else if (strcasecmp(L.op,"DEC")==0 || strcasecmp(L.op,"DEC*")==0) {
                double v = 0;
                if (L.has_operand) parse_number(L.operand, false, &v);
                int word = agc_encode(v);
                as->prog[fixed_pc].op = OP_DATA;
                as->prog[fixed_pc].operand = word;
                as->is_code[fixed_pc] = false;
                as->is_defined[fixed_pc] = true;
                fixed_pc++;
            } else if (is_ignored_directive(L.op) || L.op[0]==0) {
                /* nothing to encode */
            } else {
                const OpDef *od = find_op(L.op);
                if (od) {
                    Instr *ins = &as->prog[fixed_pc];
                    ins->op = od->op;
                    strncpy(ins->mnemonic, od->mn, 7);
                    ins->src_line = lineno;
                    ins->has_operand = od->needs_operand;
                    if (od->needs_operand) {
                        if (!L.has_operand) {
                            fprintf(stderr, "error: %s:%d: %s requires an operand\n",
                                    filename, lineno, od->mn);
                            as->nerrors++;
                        } else {
                            strncpy(ins->label, L.operand, 31);
                            Symbol *s = find_symbol(L.operand);
                            double numval;
                            if (s) ins->operand = s->value;
                            else if (parse_number(L.operand, true, &numval)) ins->operand = (int)numval;
                            else {
                                fprintf(stderr, "error: %s:%d: undefined symbol '%s'\n",
                                        filename, lineno, L.operand);
                                as->nerrors++;
                                ins->operand = 0;
                            }
                        }
                    }
                    as->is_code[fixed_pc] = true;
                    as->is_defined[fixed_pc] = true;
                    fixed_pc++;
                }
                /* unrecognized directive already warned about in pass 1 */
            }
        }
        line = strtok_r(NULL, "\n", &saveptr);
    }
    free(copy);
    as->next_fixed = fixed_pc;
    as->next_erasable = erasable_pc;
    return as->nerrors == 0;
}
