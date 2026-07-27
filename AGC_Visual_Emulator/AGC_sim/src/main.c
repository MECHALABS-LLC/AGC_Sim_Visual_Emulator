#include <stdio.h>
#include <string.h>
#include <math.h>
#include "agc.h"
#include "asm.h"

Assembler *g_active_asm = NULL;

/* ============================================================
 * This is the ACTUAL sine/cosine subroutine from the Apollo 11
 * Lunar Module flight software, transcribed verbatim from
 * chrislgarry/Apollo-11, Luminary099/SINGLE_PRECISION_SUBROUTINES.agc
 * (page 1102) and Luminary099/FIXED_FIXED_CONSTANT_POOL.agc for the
 * constant values it depends on. Comments from the original are kept.
 * A small MAIN/driver block (clearly marked) is added at the bottom
 * so we have something to call and inspect -- that part is ours,
 * not NASA/MIT's.
 * ============================================================ */
static const char *REAL_AGC_EXCERPT =
"# ---- constants, verbatim values from FIXED_FIXED_CONSTANT_POOL.agc ----\n"
"NEG1/2\t\tOCT\t-20000\t\t# USED BY SIN ROUTINE\n"
"BIT14\t\tOCT\t20000\n"
"HALF\t\t=\tBIT14\n"
"LIMITS\t\t=\tNEG1/2\n"
"C5/2\t\tDEC\t.0363551\t#\t(OCTAL 01124)\n"
"C1/2\t\tDEC\t.7853134\t#\t(OCTAL 31103)\n"
"C3/2\t\tDEC\t-.3216147\t#\t(OCTAL 65552)\n"
"TEMK\t\tERASE\t\t\t# from ERASABLE_ASSIGNMENTS.agc\n"
"SQ\t\tERASE\t\t\t# from ERASABLE_ASSIGNMENTS.agc\n"
"\n"
"# ---- SINGLE_PRECISION_SUBROUTINES.agc, page 1102, verbatim ----\n"
"\t\tBLOCK\t02\n"
"# SINGLE PRECISION SINE AND COSINE\n"
"SPCOS\t\tAD\tHALF\t\t# ARGUMENTS SCALED AT PI\n"
"SPSIN\t\tTS\tTEMK\n"
"\t\tTCF\tSPT\n"
"\t\tCS\tTEMK\n"
"SPT\t\tDOUBLE\n"
"\t\tTS\tTEMK\n"
"\t\tTCF\tPOLLEY\n"
"\t\tXCH\tTEMK\n"
"\t\tINDEX\tTEMK\n"
"\t\tAD\tLIMITS\n"
"\t\tCOM\n"
"\t\tAD\tTEMK\n"
"\t\tTS\tTEMK\n"
"\t\tTCF\tPOLLEY\n"
"\t\tTCF\tARG90\n"
"POLLEY\t\tEXTEND\n"
"\t\tMP\tTEMK\n"
"\t\tTS\tSQ\n"
"\t\tEXTEND\n"
"\t\tMP\tC5/2\n"
"\t\tAD\tC3/2\n"
"\t\tEXTEND\n"
"\t\tMP\tSQ\n"
"\t\tAD\tC1/2\n"
"\t\tEXTEND\n"
"\t\tMP\tTEMK\n"
"\t\tDDOUBL\n"
"\t\tTS\tTEMK\n"
"\t\tTC\tQ\n"
"ARG90\t\tINDEX\tA\n"
"\t\tCS\tLIMITS\n"
"\t\tTC\tQ\t\t# RESULT SCALED AT 1\n"
"\n"
"# ---- everything below this line is OUR test driver, not NASA/MIT code ----\n"
"ARGVAL\t\tDEC\t-.1666667\t# --30 degrees, scaled as a fraction of PI radians\n"
"RESSIN\t\tERASE\n"
"RESCOS\t\tERASE\n"
"MAIN\t\tCA\tARGVAL\n"
"\t\tTC\tSPSIN\n"
"\t\tTS\tRESSIN\n"
"\t\tCA\tARGVAL\n"
"\t\tTC\tSPCOS\n"
"\t\tTS\tRESCOS\n"
"DONE\t\tTCF\tDONE\t\t# spin forever, like real AGC idle code would\n";

static void print_bar(void) { printf("--------------------------------------------------\n"); }

int main(int argc, char **argv) {
    bool trace = (argc > 1 && strcmp(argv[1], "-t") == 0);

    AGC cpu;
    Assembler as;
    agc_init(&cpu);
    /* Origins chosen to mirror the real fixed-fixed bank 02 area (04000 octal = 2048) */
    asm_init(&as, &cpu, 04000, 0100);
    g_active_asm = &as;
    cpu.trace = trace;

    printf("Assembling genuine Apollo 11 / LUMINARY099 excerpt (SINGLE_PRECISION_SUBROUTINES.agc)...\n");
    bool ok = asm_assemble(&as, "SINGLE_PRECISION_SUBROUTINES.agc (excerpt)", REAL_AGC_EXCERPT);
    if (!ok) {
        fprintf(stderr, "Assembly failed with %d error(s).\n", as.nerrors);
        return 1;
    }
    printf("Assembled OK. %d warning(s), %d error(s).\n", as.nwarnings, as.nerrors);

    int main_addr = asm_lookup(&as, "MAIN");
    if (main_addr < 0) { fprintf(stderr, "MAIN not found\n"); return 1; }

    cpu.Z = main_addr;
    printf("Starting execution at MAIN (address %04o octal)\n", main_addr);
    print_bar();
    agc_run(&cpu, 500);

    int addr_sin = asm_lookup(&as, "RESSIN");
    int addr_cos = asm_lookup(&as, "RESCOS");
    int word_sin = agc_read(&cpu, addr_sin);
    int word_cos = agc_read(&cpu, addr_cos);
    double sim_sin = agc_decode(word_sin);
    double sim_cos = agc_decode(word_cos);

    double angle_rad = -0.1666667 * M_PI;
    double ref_sin = sin(angle_rad);
    double ref_cos = cos(angle_rad);

    print_bar();
    printf("Executed %ld instruction cycles on the emulated AGC.\n", cpu.cycles);
    print_bar();
    printf("SPSIN(-30 deg): emulator = %+.5f   libm sin = %+.5f   (diff %.5f)\n",
           sim_sin, ref_sin, fabs(sim_sin - ref_sin));
    printf("SPCOS(-30 deg): emulator = %+.5f   libm cos = %+.5f   (diff %.5f)\n",
           sim_cos, ref_cos, fabs(sim_cos - ref_cos));
    print_bar();
    printf("This result was produced by running the ACTUAL polynomial-approximation\n"
           "sine/cosine routine transcribed from Apollo 11's LUMINARY099 flight\n"
           "software (page 1102), executing on our emulated one's-complement\n"
           "Block II CPU, not a reimplementation of sin()/cos() in C.\n");
    return 0;
}
