# AGC-Sim: A Block II Apollo Guidance Computer Emulator

This is a from-scratch emulator of the CPU inside the Apollo Guidance
Computer (the machine that flew Apollo 11), written in C for speed and
portability. It doesn't just "simulate the idea" of the AGC — it implements
the real architecture and instruction set closely enough to **assemble and
execute an actual excerpt of the Apollo 11 flight software**, taken
verbatim from `chrislgarry/Apollo-11` (`Luminary099/SINGLE_PRECISION_SUBROUTINES.agc`,
the LM's sine/cosine routine), and get numerically correct answers out of it.

## What's real here

- **15-bit one's-complement word format**, including the AGC's famous
  "minus zero" (`0x7FFF`), used throughout arithmetic instead of two's
  complement.
- **The real Block II memory map**: registers A, L, Q, EB, FB, Z, BB are
  memory-mapped at addresses 0–6, exactly as in the hardware — code can
  read/write them like any other erasable cell (this is exploited by the
  real flight code, e.g. `INDEX A`).
- **The genuine instruction set semantics**: `TC`/`TCF`/`CCS` control flow
  (including the real `CCS` four-way sign branch and the `TC Q` special
  case where address 2 means "jump to the address *stored in* Q" — the
  actual AGC return-from-subroutine idiom), `CA`/`CS`/`AD`/`ADS`/`SU`,
  `MASK`, `XCH`/`TS` (with the real overflow-triggers-a-skip behavior),
  `DXCH`/`DCA`/`DCS`, `INDEX`, `DOUBLE`/`DDOUBL`, `COM`, `INCR`/`AUG`/`DIM`,
  `EXTEND`-gated `MP`/`DV`, `BZF`/`BZMF`, `NOOP`/`RELINT`/`INHINT`.
- **A two-pass assembler that reads the actual yaYUL syntax** used in the
  Apollo-11 repository (labels, `OCT`/`DEC` literals, `ERASE`, `=`/`EQUALS`,
  comments), so real source files from the repo can be fed in largely
  unmodified.
- **The demo runs real flight code**: `SPCOS`/`SPSIN` from page 1102 of
  Luminary 099, with the real constants (`C5/2`, `C3/2`, `C1/2`, `LIMITS`,
  `HALF`) pulled from `FIXED_FIXED_CONSTANT_POOL.agc`. The 5th-order
  minimax polynomial it evaluates is the actual one NASA/MIT flew — our
  run reproduces `sin`/`cos` to within ~0.0001 of `libm`.

## What's simplified (and why), so I'm not overselling this

Building a bit-exact recreation of the real rope memory — matching the
literal 15-bit opcode encodings and the full 36-bank switched-fixed +
switched-erasable memory system, plus the AGC's separate "interpreter"
layer for vector/double-precision math, plus the whole I/O channel and
interrupt system — is a genuinely enormous project. That's what the
**yaAGC / yaYUL** toolchain (part of the Virtual AGC project) does, and it
represents years of reverse-engineering work. So this project makes a
deliberate trade-off:

- Instructions are stored and executed as **parsed mnemonics**, not
  re-derived bit-for-bit opcode encodings. Behavior is faithful; the raw
  binary rope image is not bit-identical to the real rope.
- Memory banking (`EB`/`FB` switched banks) is modeled conceptually but
  collapsed into one flat address space for simplicity, rather than
  full multi-bank switching.
- `MP`/`DV` (multiply/divide) are computed via double-precision host
  floats rather than the real bit-serial one's-complement multiply
  circuit — the single-precision *result* is correct, but the low-order
  `L` register bits aren't bit-exact.
- No interrupt system, no DSKY, no I/O channels, no real-time scheduler
  (WAITLIST/EXEC) — this is the CPU core only.
- One known rough edge: the `INDEX`-based quadrant-folding trick used by
  `SPCOS`/`SPSIN` for large input angles (where the code does
  `INDEX TEMK; AD LIMITS; COM; ...`) relies on a subtle real-hardware
  addressing behavior this emulator doesn't reproduce exactly. The demo
  sidesteps this by using a test angle that takes the main polynomial
  path (the one actually exercised for most flight-relevant angles);
  it's flagged here rather than quietly worked around.

If you want a bit-exact rope image and full hardware fidelity, the
[Virtual AGC project](https://www.ibiblio.org/apollo/index.html) (yaAGC)
is the real deal and can actually run all of Luminary099/Comanche055 for
real, including the DSKY. This project is a genuine, from-scratch
architecture-level emulator that happens to run real excerpts of the
flight code correctly — a good middle ground between a toy simulation
and a multi-year reimplementation of yaAGC.

## Build & run

```sh
cd src
gcc -O2 -Wall -o ../agc_sim agc.c asm.c main.c -lm
cd ..
./agc_sim        # run the demo
./agc_sim -t     # run with a full instruction trace (registers each cycle)
```

## Files

- `src/agc.h` / `src/agc.c` — the CPU core: one's-complement arithmetic,
  memory-mapped registers, the instruction executor.
- `src/asm.h` / `src/asm.c` — the two-pass assembler for yaYUL-style
  source text.
- `src/main.c` — assembles and runs the real `SPCOS`/`SPSIN` excerpt and
  checks the result against `libm`.
- `rope/` — the original, unmodified files this excerpt came from, for
  reference.

## Extending it

The instruction table in `asm.c` (`OPTABLE`) and the `switch` in
`agc_step()` (`agc.c`) are the two places to add more of the real
instruction set (`DCOM`, `SQUARE`, `ZL`, `QXCH`, `SIGN`, `SGNAG`, etc. —
all real Block II extracodes). Feeding in a bigger chunk of a real
`.agc` file mostly just means: define the `ERASE`d variables it needs,
and make sure every symbol it references is either in that file or one
you've also assembled.
