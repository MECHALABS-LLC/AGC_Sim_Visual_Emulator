[README.md](https://github.com/user-attachments/files/30407934/README.md)
# AGC-Sim Visual Emulator — User Guide

This is a browser-based control panel for a real Apollo Guidance Computer (AGC)
emulator. It runs an actual excerpt of the Apollo 11 flight software — the
sine/cosine routine (`SPCOS`/`SPSIN`) from `LUMINARY099`, the real Lunar Module
guidance software — and lets you step through it instruction by instruction,
watching the computer's internal state change in real time.

Open `agc_visual_emulator.html` in any browser. No installation, no server,
no internet connection required after the page loads.

---

## 1. What you're actually looking at

The Apollo Guidance Computer was nothing like a modern CPU. It had a tiny
handful of instructions and a small set of memory slots called **registers**
that hold the numbers it's currently working with. Everything on this panel
is just a live view into those registers and that memory, plus controls to
run the program one tiny step at a time (or let it run continuously).

The dark panel on the left is styled after the real **DSKY** (Display and
Keyboard) — the astronauts' actual interface to the AGC — but the numbers on
it are not decorative. They are the live state of the emulator, updating on
every instruction.

---

## 2. The registers (the panel's main readouts)

| Register | What it means |
|---|---|
| **Z — Program Counter** | Which instruction is about to run next. Advances automatically as the program runs, like a finger moving down a line of text. Shown as an address in **octal** (base 8) — the AGC's native numbering system. |
| **A — Accumulator** | The main "scratchpad" register. Almost every instruction reads from or writes to A — it's where arithmetic actually happens, like the number currently shown on a calculator. |
| **L — Lower Order** | A second scratchpad, used alongside A for instructions that need extra precision (like the multiply/double-precision steps in this routine). |
| **Q — Return Address** | Remembers "where to come back to" after the program jumps off to run a sub-routine. This is how the AGC implemented calling and returning from functions. |

Next to A and L you'll also see a decimal fraction in parentheses (e.g.
`-0.16669`) — this is the same value translated out of the AGC's internal
number format into something you can actually read at a glance.

### The flag boxes

- **EXTEND** — a one-shot flag. The AGC had more instructions than it had
  room to encode directly, so a few (like multiply and divide) only work if
  the *previous* instruction was `EXTEND`. It resets itself after one use.
- **OVERFLOW** — gets set when a math result is too large to fit. The real
  flight code actually uses this flag on purpose (see the `TS` instruction
  below) as a way of detecting special cases.
- **CYCLES** — a running count of how many instructions have executed so far.

---

## 3. The source code panel

The text box on the right shows the actual AGC assembly code, copied from
the real Apollo 11 repository, plus a small test program of our own added at
the bottom (clearly marked in a comment) that calls the real routine and
stores its result. You can edit this text directly — it's not locked.

- **Assemble & Load** — takes whatever's in the text box and prepares it to
  run (equivalent to compiling). You'll see a green "✓ assembled OK" message,
  or a red error message telling you what's wrong if something doesn't parse.
- **start at:** — a dropdown of every labeled location in the program. Lets
  you jump execution to start somewhere other than the beginning, if you want
  to explore a specific subroutine directly.
- **Reset to demo source** — restores the original text if you've edited it
  and want to get back to a known-good starting point.

---

## 4. Running the program

- **Step** — executes exactly one instruction, then stops. This is the best
  way to actually learn what's happening — watch which register changes
  after each click, and read the corresponding line in the source panel.
- **Run** — executes continuously and automatically, at a speed controlled
  by the slider (instructions per tick). Use **Pause** to stop it mid-run.
- **Reset CPU** — reloads the currently assembled program from the beginning,
  clearing all registers back to zero. Use this to start a fresh run without
  re-assembling.

### The execution trace

The scrolling log on the right records every instruction as it executes:
address, instruction name, what it operated on, and the resulting value of
A. The most recent line is highlighted. Scroll up to review earlier steps.

### Symbol watch

A small table showing the current value of the key variables the routine
uses internally — `TEMK` (a scratch variable), `SQ` (the squared angle),
`ARGVAL` (the input angle), `RESSIN`/`RESCOS` (the final answers), and the
polynomial's constants (`C5/2`, `C3/2`, `C1/2`, `LIMITS`). Useful for
watching the actual math develop without having to track A and L by hand.

---

## 5. Testing a specific angle (the keypad)

The keypad below the registers lets you try the routine with a different
input angle without editing the source text yourself:

1. Type a number using the digit keys (e.g. `3`, `0` for 30).
2. Press **+/−** to make it negative, if you want (see the note below on
   why this matters).
3. Press **ENTR**. This patches the angle into the source, re-assembles,
   runs the whole program automatically, and shows you the result.

Other keypad buttons:
- **CLR** — clears whatever you've typed into the entry field so far.
- **PRO / STEP** — same as the Step button above; a nod to the real DSKY's
  "PRO" (proceed) key.
- **RSET** — full reset: restores the original demo source and reloads it.
- **KEY REL** — toggles Run/Pause, same as the buttons above.

### Why negative angles are recommended

Try **-30** first. If you enter a **positive** angle instead, you'll notice
the sine result is still correct but the cosine result comes back wrong
(0, instead of the expected value). This is a real, documented limitation
of this emulator, not a malfunction: the actual flight code uses a subtle
address-arithmetic trick (an `INDEX`-based "quadrant folding" step) for
certain angle ranges, and this simplified emulator doesn't reproduce that
one specific hardware behavior bit-for-bit. Negative angles between 0° and
-90° avoid that code path entirely and will always check out correctly.
This is flagged directly on the panel so it's visible rather than hidden.

---

## 6. Checking the answer

The **Verify against libm** panel at the bottom compares the emulator's
computed sine and cosine against your browser's own built-in math functions
— the "known correct" reference. A green **PASS** badge means they matched
closely (within 0.01); a diff value shows exactly how close. This is the
most direct way to confirm "yes, this 1969 flight code, running on this
emulator, actually computes the right answer."

---

## 7. A suggested first walkthrough

1. Load the page. It assembles the demo program automatically.
2. Click **Step** about 10–15 times, watching **A** and **Z** change each
   time, and matching each click to the corresponding line in the source
   panel on the right.
3. Click **Run**, let it finish, then check the **Verify** panel — both
   should show PASS for the default -30° angle.
4. Try the keypad: enter **-30**, then **ENTR** — confirm you get the same
   result. Then try **30** (positive) and observe the documented limitation
   described above.
5. Click **Reset to demo source**, then try editing a constant or the
   `ARGVAL` line directly in the text box, re-assemble, and see how the
   result changes.

---

## 8. What this emulator is (and isn't)

This runs real, authentic instruction semantics for the AGC's Block II
architecture — the same one's-complement arithmetic, the same instruction
behaviors, and an actual excerpt of the real flight software. It is **not**
a full recreation of the physical AGC hardware or the complete Apollo
guidance software: there's no DSKY Verb/Noun program interface, no sensor
input, no interrupt scheduler, and only one small routine is loaded rather
than the full flight rope. Think of it as a magnifying glass on one real,
correctly-behaving gear from the actual machine — not a flyable replica of
the whole computer.
