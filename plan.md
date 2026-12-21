# PATCH — Infinite Procedural Puzzle Game + Visual Turing-Complete Interpreter Plan

> Current state: 10 handcrafted levels of "edit the level's execution loop" (8 rule chips, 12 tile kinds),
> pure-C99 domain in `src/app.c`, Vulkan 1.3 renderer in `src/main.c`, procedural SFX in `src/sfx.c`.
> Goal: turn this prototype into the most adorable, deep, endlessly replayable logic-puzzle game:
> procedurally generated & solver-verified levels, a **fully Turing-complete visual programming
> interpreter** hidden inside a cozy patchwork world, endless puzzle families, and next-level tactile art.

---

## 1. One-Line Pitch

**PATCH** — a palm-sized patchwork critter named **Pip** lives in a stitched-together world where every
room is a tiny machine. You re-wire the room's **TICK LOOP** — drag fabric rule-patches, connect
glowing thread-wires, set counters, read/write tape — and each move you make runs one tick of your
program. Start by reordering 3 patches. End by writing real programs on a visual Turing-complete
loom. Every room is generated from a seed, guaranteed solvable, and gets cleverer as you climb.

---

## 2. Pillars

1. **"The rules are the puzzle."** Every level is solved by logic and program design, never reflexes.
   Each new chip/tag/tile must create a genuinely new *insight*, not just more icons.
2. **Infinite, never random noise.** Procedural levels are constructed + verified + scored. A bad
   generated level is a bug. No unwinnable states, no softlocks, instant undo/reset.
3. **Turing-complete, yet huggable.** A real interpreter with registers, memory tape, branches, calls
   and stack — wrapped in felt, buttons, yarn and a mascot. Simple enough for a child to drag; deep
   enough to write Fibonacci, sorting, and a Minsky machine.
4. **Cute and alive.** Plush materials, googly eyes, squash-and-stretch, stitched wires that pulse as
   they execute, adaptive cozy music. Failure is a gentle bounce; success is a tiny festival.
5. **Flow, not grind.** Instant next, <300 ms transitions, optional free hints, stars for elegance
   (turns / edits / program size), no timers, lives, energy or dark patterns.
6. **Depth by composition.** A small vocabulary of orthogonal chips composes into unbounded programs
   and puzzle types. Chapters teach one idea at a time.

---

## 3. Core Gameplay Loop

- Each room = a small grid (5×3 up to 12×8) + a vertical **LOOM** holding a program of fabric patches.
- A player move (WASD/arrows) sets the tick's input direction and **runs one tick** of the program:
  fetch → decode → execute from slot 0 until `HALT`, end-of-program, win/loss, or the step budget.
- Patches can be reordered, inserted, deleted, duplicated, and configured (register, immediate value,
  jump target, condition tag) at any time, even mid-solve. Branches are drawn as stitched thread-wires.
- Win/loss can be defined by the room type: reach `GOAL`, satisfy all output lamps, transform an input
  tape into the required output, survive N ticks, or hit a target state. `SPIKE` remains a hazard op.
- **Visible execution:** every tick animates a needle-bug instruction pointer hopping patch to patch,
  thread pulses along wires, registers click, the tape ribbon advances, tiles react. Speed control:
  step / 1× / 4× / instant. A trace panel lists what ran and why — the game is a friendly debugger.
- Undo/redo covers both grid and program edits (full snapshots, 256+ deep).

---

## 4. Chip Roster — Expanded & Categorized

Every chip is a fabric patch with a unique **color + silhouette + icon** (never color alone) and a
≤ 6-word description. ~40 chips total, unlocked across chapters; any level's vocabulary is a subset.

### 4.1 World / Motion chips (act on the board during a tick)

| Chip | Semantics | Chapter |
| --- | --- | --- |
| `MOVE` | Move player 1 tile in this tick's input direction (pushes boxes) | 0 |
| `BELT` | Move player/boxes 1 tile along conveyor arrows | 1 |
| `SPIKE` | Hazard check on player tile | 0 |
| `GOAL` | Win check on player tile | 0 |
| `DOOR` | Open doors while any plate is pressed | 1 |
| `CACHE` | Latch the next `DOOR` open once triggered | 2 |
| `WAIT` | End this tick's movement phase / no-op pass (lets state settle) | 3 |
| `SWAP` | Swap player with adjacent box or anchor | 4 |
| `PUSH` | Push all adjacent boxes 1 tile away | 5 |
| `PULL` | Pull the box in front of the player 1 tile | 5 |
| `ROTATE` | Rotate player facing 90° (clockwise; `ROTATE'` arg for CCW) | 4 |
| `TELEPORT` | Teleport between matching portal tiles | 4 |
| `PHASE` | Toggle ghost state (walk through boxes/walls) | 6 |
| `LAUNCH` | Spring-launch player/box 2 tiles in facing direction | 6 |
| `CLONE` | Spawn an echo that repeats the next world chip | 6 |
| `BURN` | Consume a spark/fuse tile or cut a lock | 7 |
| `TOGGLE` | Flip all toggle tiles (spikes/doors/lamps) | 7 |
| `FREEZE` | Skip the next `BELT`/hazard movement this tick | 7 |

### 4.2 Control-flow chips (the interpreter core)

| Chip | Semantics | Chapter |
| --- | --- | --- |
| `SKIP` | Skip the next patch | 2 |
| `TWICE` | Execute the next patch twice | 2 |
| `NOP` | Do nothing (spacer / patch-slot padding) | 2 |
| `JMP target` | Set PC to slot `target` (thread-wire drawn to target) | 5 |
| `IF cond` | Skip next patch unless condition holds (`Z`, `NZ`, `PLATE`, `OPEN`, `BOX`, `WALL_AHEAD`, `ON_TARGET`) | 5 |
| `IFNOT cond` | Inverse of `IF` | 5 |
| `JZ r, target` | Jump if register `r == 0` | 5 |
| `JNZ r, target` | Jump if register `r != 0` | 5 |
| `LOOP n` | Repeat the next patch/block `n` times (block delimited by `ENDLOOP`) | 6 |
| `ENDLOOP` | Close a `LOOP` block | 6 |
| `CALL target` | Push return slot on call stack, jump to `target` | 8 |
| `RET` | Pop return slot into PC | 8 |
| `HALT` | Stop this tick immediately (program complete) | 5 |
| `LABEL` | Named anchor for wires/jumps (visual only, costs no step) | 5 |

### 4.3 Data / ALU chips (registers R0–R7, flags Z/N/C)

| Chip | Semantics | Chapter |
| --- | --- | --- |
| `SET r, imm` | `r = immediate` (0–15 stepper, or `r = other reg`) | 5 |
| `INC r` | `r += 1` | 5 |
| `DEC r` | `r -= 1` | 5 |
| `ADD r, s` | `r += s` | 6 |
| `SUB r, s` | `r -= s` | 6 |
| `CMP r, s` | Set flags from `r - s` (`Z`, `N`, `C`) | 6 |
| `AND/OR/XOR r, s` | Bitwise ops | 7 |
| `NOT r` | Bitwise invert | 7 |
| `SHL/SHR r, imm` | Shift register left/right by immediate | 7 |
| `COPY r, s` | `r = s` | 6 |
| `RAND r` | `r = deterministic PRNG(seed, tick)` (seeded, replayable) | 8 |
| `MUL r, s` | `r *= s` | 9 |
| `DIVMOD r, s` | `r = quotient`, `R7 = remainder` | 9 |

### 4.4 Memory / I/O chips

| Chip | Semantics | Chapter |
| --- | --- | --- |
| `READ r` | `r = value of tape cell under tape head` | 6 |
| `WRITE r` | Tape cell under head `= r` (mod 16) | 6 |
| `TL` / `TR` | Move tape head left/right (clamped or wrap per level) | 6 |
| `PEEK r, addr` | Read memory cell at immediate/register address | 8 |
| `POKE r, addr` | Write register to memory cell | 8 |
| `PUSH r` | Push register onto fabric stack | 8 |
| `POP r` | Pop stack into register | 8 |
| `SENSE r` | `r = live board fact` (plate mask, box count, tick number) | 7 |
| `OUT r` | Write register to output lamp/port | 7 |
| `IN r` | Read register from input port/switch | 7 |

### 4.5 Condition Tags (gate any patch)

| Tag | Gate |
| --- | --- |
| `IF PLATE` | Runs only while a plate is pressed |
| `IF OPEN` | Runs only while a door/latch is open |
| `IF BOX` | Runs only while the player is adjacent to / pushing a box |
| `IF ZERO` | Runs only if flag Z is set (or chosen register is 0) |
| `NOT` | Invert the following tag |
| `ONCE` | Fires only on the first tick/trigger |
| `AFTER` | Fires only if the previous patch executed this tick |
| `WHILE` | Repeats patch until its condition fails (max 4 per tick) |
| `SEALED` | Patch cannot be edited/deleted in this level (boss/constraint) |

### 4.6 Tile Families

- **Existing:** floor, wall, spike, goal, spike-goal, plate, door, conveyor ×4, box.
- **Movement:** portals (paired, color-coded), ice (slide until wall), one-way gates, springs.
- **State:** color keys/locks (2 colors max), toggle spikes/doors, breakable crates, sticky jam.
- **Data tiles (render values visibly):** tape ribbon (cells 0–15 shown as pips/colors), output lamps,
  input switches, numbered boxes, memory tiles, stack swatches.
- **Time:** fuse/spark, timed doors, tick counters.
- **Rule:** one clear silhouette + one particle behavior + one sound per tile; no shared silhouettes.

---

## 5. The Interpreter — Fully Turing-Complete VM

### 5.1 Execution Model (one tick = one program run)

```
tick(input_dir):
  board.begin_tick(input_dir)      # store input, reset transient flags, tick_parity ^= 1
  vm.pc = 0; vm.steps = 0; vm.stack_len = 0; vm.halted = false
  while not halted and pc < num_patches and steps < step_budget:
      patch = program[pc]
      if not tag_allows(patch, board, vm): pc += 1; continue
      pc = execute(patch, board, vm)     # default pc + 1; jumps/calls return target
      steps += 1
  if steps == step_budget: mark loop_overflow (soft fail, hint offered)
  board.end_tick()                 # check goal/output conditions, settle animations
```

- **Per-tick reset** (PC=0, call stack empty) keeps each tick self-contained and replay-friendly;
  loops live inside the tick via `JMP`/`LOOP`, or across ticks via room state (plates, tape, registers
  that persist unless `SET`). A per-level flag can make PC persist for "coroutine" bosses.
- **Registers:** 8 × 32-bit unsigned (`R0`–`R7`), wrap-around arithmetic, flags `Z/N/C`.
  Persist across ticks. In Sandbox "Theory mode", `mu_bignum` backs registers for truly unbounded values.
- **Memory tape:** per-room ribbon of 16–256 cells (4-bit or 8-bit values). Rendered as a scrolling
  fabric ribbon; head position is a visible needle. Persists across ticks.
- **Memory array:** optional room-addressed cells (`PEEK/POKE`) on top of the tape for advanced levels.
- **Call stack:** fixed 16 frames in-game (overflow = soft fail); visual stack of folded swatches.
- **Step budget:** 64–4096 steps/tick by level (default 512), displayed as "thread length"; overflow is
  a gentle "tangled thread" animation, not a hard crash. Sandbox allows 65,536 and instant-run.
- **Determinism:** no wall-clock, no hidden randomness; `RAND` uses `mu_pcg(seed, tick, step)`.
  Every tick produces a compact event log → replay, undo, solver, and tests share one truth.

### 5.2 Patch Encoding (POD, trivially copyable)

```c
typedef struct Patch {
    uint8_t op;      /* opcode id from k_ops[] table */
    uint8_t a;       /* register / arg / condition id */
    uint8_t b;       /* second register / immediate / target slot */
    uint8_t tag;     /* condition tag id, 0 = none */
    uint8_t flags;   /* per-patch bits: arg kind, sealed, etc. */
} Patch;

typedef struct Program {
    uint8_t num_patches;
    Patch   patches[PATCH_MAX_PROGRAM];  /* 32–64 slots */
} Program;

typedef struct VmState {
    uint32_t r[8];
    uint32_t pc;
    uint32_t flags;         /* Z, N, C bits */
    uint32_t steps;
    uint32_t tick;
    uint8_t  tape[PATCH_MAX_TAPE];
    uint8_t  tape_len, tape_head;
    uint8_t  stack[PATCH_MAX_STACK];
    uint8_t  sp;
    uint8_t  halted, overflow;
} VmState;
```

- Opcode semantics live in one `static const OpDef k_ops[]` table (name, category, arg schema, apply
  function) shared by gameplay, UI editor, solver, hint system, and tests. **Single source of truth.**
- Argument editing is tactile: click a patch → inline popover with chunky register buttons (`R0`–`R7`),
  value stepper, and a "pick target" mode that draws a thread to another patch slot.
- Jump wires are re-routed automatically; backward wires curve on the left, forward on the right, with
  arrow stitches and hover highlight. Invalid targets glow red and disable the Run state.

### 5.3 Turing Completeness (explicit)

The VM is **Turing-complete** because it can simulate a 2-counter Minsky machine, a known
Turing-complete model:

- **Encoding:** `R0`, `R1` are unbounded counters (32-bit in-game; `mu_bignum` in Theory mode).
  A Minsky program `{ INC(i); DECJZ(i, target); JMP target }` maps directly onto the VM subset:
  - `INC Ri` → `INC r`
  - `DECJZ(i, L)` → `DEC r; JZ r, L` (two patches, or the fused `DECJZ` macro chip)
  - `JMP L` → `JMP target`
  - Halt → `HALT`
- **Conditional branching** is provided by `JZ/JNZ/IF/IFNOT`; **unbounded storage** by registers
  (infinite in the abstract ISA; bignum in sandbox) and optionally the tape for a Turing-machine
  formulation (`TL/TR`, `READ/WRITE`, `IF ZERO`).
- **Step budget is a resource limit, not an expressiveness limit** — exactly like a real CPU's finite
  memory/time. The *instruction set* places no bound on program length, tape length, or counter values.
- **Tests will prove it:** implement and run a binary-tape Turing machine (e.g. unary→binary,
  binary increment, 3-state busy beaver) and a Minsky 2-counter machine (e.g. `3n+1`/Collatz steps for
  small `n`, multiplication) in the VM test suite.

### 5.4 Sample Programs (used as tutorials, bosses, and VM golden tests)

```
; COUNTDOWN (R0 = 5 → 0)
0: SET R0, 5
1: DEC R0
2: JNZ R0, 1
3: HALT

; ADD R0 + R1 → R2   (destructive on R1)
0: SET R2, 0
1: JZ  R1, 5
2: INC R2
3: DEC R1
4: JMP 1
5: HALT

; FIBONACCI up to R4 = 13
0: SET R0, 0      ; a
1: SET R1, 1      ; b
2: SET R2, 0      ; temp
3: COPY R2, R0
4: ADD  R2, R1
5: COPY R0, R1
6: COPY R1, R2
7: INC  R3
8: CMP  R3, R4
9: IFNOT Z, 3      ; if R3 != R4 goto 3 (via wire)
10: HALT

; COPY TAPE (up to 8 cells): read, move right, write mirror buffer etc.
```

---

## 6. Puzzle Families (infinite variety)

The game is not one generator — it is a **family of generators**, each with its own verifier.
Every level declares its `PuzzleKind`; the engine, renderer, solver, and generator dispatch on it.

### 6.1 Route / World puzzles (the original PATCH)

Reorder/move/configure chips so each player move lands Pip safely on the goal. Solver = BFS over
`(board_state × program_state)`; generator = motif grammar + reverse construction + solver.
This stays the cozy backbone for early chapters and breather levels.

### 6.2 Program puzzles (write a loop that performs a task)

- **Tick tasks:** "Open the vault in ≤ 3 ticks", "Ring all 4 lamps in order", "Walk Pip to the
  goal using only control flow and a belt", "Count plates into R0 and open the door when R0 == 3".
- **Constraint twists:** limited patch slots, forbidden chips, `SEALED` patches, one-tick limit,
  no-undo, exact output sequence, "program must work for any input direction".
- **Verification:** the generator builds a reference solution, runs it against all test cases (board
  configurations/inputs), and stores it. Par = reference patch count / ticks; optional bounded
  synthesizer searches for shorter programs to compute true par.

### 6.3 Computation / I/O puzzles (input → output, generated)

- The room has an **input tape/switch bank** and **output lamps/tape**. A generated spec defines
  `f: input → output` (e.g. double, parity, increment, min/max, count bits, reverse, clamp, mask,
  compare, popcount, multiplication table, sorting 3 items).
- Generator picks a small reference program from a program grammar, generates random test vectors,
  computes expected outputs by running the reference, and gives the player a chip subset + patch
  budget. Multiple test cases are shown as tabs ("test 1/5") and all must pass.
- Reject if reference is shorter than `min_patches`, if a trivial `SET`/lookup solves it, or if the
  function is unlearnable from the shown cases (show enough cases to uniquely determine `f` within
  the allowed chip set, verified by bounded enumeration).
- **Boss examples:** binary counter, Fibonacci, multiply two 4-bit inputs, sort three tape cells,
  run-length encode a ribbon, a tiny stack machine.

### 6.4 Logic / Circuit puzzles

Combinational rooms where inputs are switches/plates and outputs are lamps. Chips act as gates
(`AND/OR/XOR/NOT`, `IF`, wires). Generator creates a random truth table (or target circuit from a
small gate library) and verifies with exhaustive input enumeration. Teaches the data chips painlessly.

### 6.5 Debugging puzzles

Show a nearly-working program with a seeded bug (wrong target, swapped registers, off-by-one,
missing `HALT`, wrong tag). Player fixes it in minimal edits. Generator = take a verified program,
apply a mutation that keeps it failing the tests, then verify the fixed solution exists and the
original passes all tests. Solver computes minimal edit distance for par.

### 6.6 Optimization puzzles

Give a working but bloated program (e.g. 10 patches / 40 steps). Goal: match the target behavior with
fewer patches/steps. Stars for hitting theoretical minimum (precomputed by bounded synthesis or
reference + superoptimizer for small programs).

### 6.7 Multi-room "Quilt" puzzles

Several rooms share one program: `CALL` into room-subroutines, or the same loop drives multiple rooms
with different inputs. Boss levels chain rooms ("the quilt must work for all four patches of fabric").
Verifier runs the program across all rooms/test vectors.

### 6.8 Sandbox — "The Loom"

Free-play room with all unlocked chips, no win condition, save/load/share programs as seed strings,
live values, breakpoints, step/slow-mo, tape editor, achievements for fun programs (draw a pattern
on lamps, blink in sync with music, implement a sorting network, a quine-ish self-printing ribbon).

---

## 7. Procedural Generation (all families)

### 7.1 Pipeline

```
seed + chapter + level_index + generator_version
  ─► PRNG (mu_pcg, splitmix-seeded)
  ─► LevelRecipe (biome vocabulary, target difficulty band D, puzzle kind, constraints)
  ─► construct candidate:
        A. Motif grammar (rooms assembled from chapter motif library)
        B. Reverse construction from a random intended program + solution trace
        C. Constrained random fill on a skeleton
  ─► decorate (boxes, red herrings, optional features, cosmetic seed details)
  ─► verify (family-specific solver / test-vector runner / exhaustive truth table)
  ─► score difficulty + fun; reject trivial/repetitive; mutate or re-roll
  ─► fallback verified level for the band if budget expires
```

- **Deterministic** per seed; generator version embedded so old seeds/dailies stay reproducible.
- **Budgets:** typical 8 ms, hard cap 40 ms; pre-generate next 2 levels on a worker thread
  (`mu_task_scheduler` / `mu_job_board`), publish result at frame boundary, zero locks in gameplay.
- **Anti-repetition:** hash the solution signature + structural skeleton; reject matches from the last
  20 levels. Decorations (palette, props, mascot hat, background pattern) vary per seed.
- **Difficulty score:** weighted mix of solution length, number of distinct constructs required
  (edits/branches/registers/tape ops), state-space log size, distractor count, insight depth, minus
  directness. Bands rise per chapter with breather levels (15% below band), review every 8th level,
  and a boss every 12th. Programming puzzles add: required opcode count, loop depth, test-case count.
- **Solver:** BFS/A* on packed `(board × vm-state)` keys for route/world puzzles; bounded program
  synthesis (enumerate programs up to N patches over the allowed op subset, prune by test vectors)
  for computation/debug/optimization puzzles; exhaustive enumeration for logic puzzles.
- **Fun filters:** reject if solvable in ≤ 2 trivial actions, if one chip dominates, if >60% of moves
  are forced walking, or if the required insight is already tested by the previous level.

### 7.2 Infinite Modes

- **Endless Quilt:** infinite climb, chosen biome, D rises with occasional spikes/mini-bosses;
  score = levels + stars.
- **Daily Pattern:** fixed public seed, 5 mixed-family levels across bands, shareable result string.
- **Custom Seed:** short code (`PATCH-7F3K-2`), any family/chapter, shareable.
- **Remix mutators:** double-speed belts, no-cache, extra red herrings, mystery chip (reveals after
  first use), mirrored controls, sealed patch, tiny program limit, "all inputs random".
- **Challenge gauntlets:** Blitz (timed, optional), No-Undo, One-Chip, Minimalist, Turing Tuesdays
  (weekly hard computation puzzle).

---

## 8. Structure & Progression

### 8.1 Chapters (10 biomes, each ~24 levels + boss)

| Ch. | Biome | New idea | Mood |
| --- | --- | --- | --- |
| 0 | **The Thimble** | base chips, reorder, undo, `MOVE/SPIKE/GOAL` | warm linen, morning sun |
| 1 | **Button Meadow** | `DOOR`, belts, boxes, `TWICE`, `SKIP` | pastel green, felt flowers |
| 2 | **Spool Harbor** | `CACHE`, `NOP`, plates, conveyor routing | teal yarn, lanterns |
| 3 | **Velvet Vault** | `WAIT`, keys/locks, toggles | plum & gold stitches |
| 4 | **Ribbon Peaks** | `SWAP`, portals, ice, one-way, `ROTATE` | icy blue, aurora |
| 5 | **Pin Cushion** | control flow: `JMP`, `IF/IFNOT`, `JZ/JNZ`, `HALT`, tags | coral, pins & thread |
| 6 | **Loom Labs** | registers, ALU, `LOOP/ENDLOOP`, tape `READ/WRITE/TL/TR`, program puzzles | indigo, glowing loom |
| 7 | **The Archive** | `PEEK/POKE`, stack `PUSH/POP`, `CALL/RET`, `SENSE/IN/OUT` | parchment & brass buttons |
| 8 | **Clockwork Quilt** | multi-room `CALL` quilts, timed doors, `MUL/DIVMOD`, shifts, bitwise | copper gears, midnight blue |
| 9 | **Star Loom** | mastery: optimization, debugging, `FUSE`, busy-beaver-style bosses, Theory mode | night sky patchwork |

- Chapter 0–1 tutorial levels stay handcrafted (adapt existing 10, expand to ~18) so every base chip is
  taught with a single clean "aha". From Ch.2 the generator takes over with curated teaching beats.
- Each chapter opens with a wordless, skippable comic panel starring Pip.
- **Boss examples:** Ch.5 "The Gatekeeper" (branching puzzle), Ch.6 "Fib-o'-Lantern" (compute
  Fibonacci on lamps), Ch.7 "Stacked!" (stack-based reverse), Ch.8 "Four Corners Quilt" (one program,
  four rooms), Ch.9 "The Busy Beaver" (optimize ticks/patches, multiple tiers).

### 8.2 Stars & Rewards

- ★ Clear the level.
- ★★ Meet par ticks **or** par program edits (or par patch count for computation puzzles) **or** no undo.
- ★★★ Meet par ticks **and** par edits/patches, no hints.
- Stars unlock: soft chapter gates (~40%), Pip outfits (hats, scarves, button eyes, thimble helmet),
  room themes, and Logic Garden decorations.
- No paywalls, timers, consumables, ads, or loss streaks.

### 8.3 Meta Systems

- **Stitchbook:** every chip/tag/tile with a plain-language card and an interactive mini-demo you can
  poke freely.
- **Logic Garden / Quilt Map:** each cleared level embroiders a square on the world quilt; the map
  visibly fills in as you play.
- **Hints (free, from the solver):**
  1. Nudge: highlights suspicious patches/tiles.
  2. Insight: one sentence of logic ("what runs *after* `MOVE`?").
  3. Reveal: animates the next optimal edit/patch; player still performs it.
- **Ghost / Optimal replay:** after clearing, watch the reference/optimal solution at 2×.
- **Records:** best ticks/edits/patches per level; local and per-seed.
- **Accessibility:** colorblind-safe palette + icon-first chips, adjustable tick speed, reduced
  motion, remappable keys, left-handed layout, text size, SFX/music sliders, screen-reader text log
  of the tick trace, high-contrast mode, dyslexia-friendly font option.

---

## 9. Aesthetics — "Most Cool" Art Direction

### 9.1 Art Direction: Handmade Plush Cosmos

- **Material palette:** felt, linen, cross-stitch, yarn, brass buttons, safety pins, embroidery hoops,
  thimbles, thread spools. Everything looks soft, touchable, and slightly imperfect.
- **Pip the mascot:** palm-sized patchwork critter, yarn tuft, mismatched button eyes, needle tail.
  Blinks, fidgets, watches the cursor, leans when pushing, deflates into stuffing on spikes (pops
  back on undo), jumps with confetti thread on win. Outfits change per chapter/star unlocks.
- **The Loom (program UI):** vertical wooden embroidery frame; patches pinned in slots; glowing
  thread-wires with stitched arrowheads; a needle-bug instruction pointer; register buttons on a
  spool rack that physically depress; tape as a scrolling fabric ribbon; call stack as folded swatches.
- **Biome dioramas:** layered parallax felt hills, dangling threads, button suns/moons, drifting
  lint/fireflies/petals/snow per biome, soft ambient day/night palettes. Each biome has a signature
  material and light color (warm linen → neon-indigo loom → midnight aurora).
- **Tactile UI:** chunky springy buttons, stitched borders, paper tags, gentle wobble on press,
  satisfying popovers for patch arguments, page-seam transitions between rooms.
- **Procedural cute art:** all SDF/procedural for v1 (no asset pipeline); optional `mu_atlas` for
  hand-drawn sprite packs later. Palette + decorations seeded per level for freshness.

### 9.2 Juice Checklist

- Patch drag: lift, wobble, snap, stitch-zip sound; thread-wire stretches like yarn and settles.
- Execution: needle hops patch→patch, each patch pulses, thread pulses light along wires, affected
  tile flashes with a micro-icon explaining the effect; registers click, tape spool spins.
- Moves: hop squash/stretch, dust puffs, bump wobble, box friction slide, belt whoosh, door clack,
  latch clink + glow, spring pop, goal bloom.
- Big moments: micro-shake on spike, brief hit-stop on win, slow-mo on final goal tick, confetti,
  music swell. Idle charm: Pip reacts to long pauses, ambient particles drift.
- Readability first: input animations ≤ 120 ms, reduced-motion mode, juice never hides grid/values.

### 9.3 Audio (adaptive, procedural)

- Extend `src/sfx.c` into a small synth engine via `mu_audio` (miniaudio): marimba/kalimba blips per
  opcode class, pitch ladder along the tick step (loops literally play melodies), plucks for swaps,
  foley for cloth/buttons/spools, tiny bells for wins.
- Cozy adaptive music: 2–3 layers (pad, pluck arpeggio, light percussion) fade in with streak/solve
  progress; per-biome instrument sets; never punishing (no ticking clocks). Separate SFX/music volume.
- `mu_noise_math`/`mu_pcg` seed subtle musical variations per level; all deterministic.

### 9.4 Rendering Plan

- Keep Vulkan 1.3 + `fg.h` + pulled geometry (`ARENA_DEVICE` + BDA) pipeline.
- Add SDF sprite/primitive batch (extend existing draw list or reuse `mu_draw2d`): rounded rects,
  circles, capsules, arcs, stitched dashed lines, googly eyes, felt-grain shader, soft SDF shadows,
  thread-glow bloom, confetti/particle instancing, per-biome post (grain, vignette, gentle color
  grade, optional tilt-shift blur on menus).
- 60 fps at 1080p, < 1 s startup, < 40 ms worst-case generation, instant next-level.

---

## 10. Technical Architecture (C99, data-oriented, `mu_lib`)

### 10.1 Module Layout

```
src/app.h/.c        App state, input glue, layout
src/vm.h/.c         VM + ISA table + tick execution + event log + trace (pure C99, shared by all)
src/board.h/.c      Grid, bitboards, tile behaviors, state pack/unpack for solver keys
src/rules.h/.c      Chip/tag/tile definitions and dispatch (wraps vm + board ops)
src/solver.h/.c     Route BFS/A*, bounded program synthesis, logic enumeration, hint extraction
src/gen.h/.c        Seeded generator: recipes, motifs, reverse construction, scoring, fallback
src/puzzles.h/.c    Puzzle kinds, win conditions, test-vector runner, verifiers
src/chapters.h/.c   Biomes, unlock vocabulary, tutorial list
src/progress.h/.c   Versioned save/load, stars, records, cosmetics, daily results
src/main.c          Vulkan render + UI + input + audio glue
src/sfx.c           Synth SFX + adaptive music
shaders/*.slang     Post/grain/stitch/particle/glow shaders
tests/              Pure-C99 unit, VM conformance, property tests
```

**Rule:** gameplay, solver, hints, UI validation, and tests all use the *same* `vm.c`/`rules.c`.
No duplicate semantics. Rendering never mutates simulation state.

### 10.2 Data-Oriented Details

- Fixed-capacity grids (max 12×8): `uint8_t tiles[]` + `uint64_t` bitboards (walls, spikes, goals,
  plates, doors, portals, lamps) for fast queries and packed solver keys.
- Opcode table `static const OpDef k_ops[]`; VM state is POD (≈ 400 B), trivially copyable/snapshotable.
- Solver keys = packed `(board bits × vm bits)` 1–2 × `uint64_t`; visited set via `mu_swiss_map` or
  open-addressing; frontier via `mu_small_vec`/`mu_array`; scratch via `mu_frame_allocator` /
  `mu_vm_arena`; zero per-node `malloc`.
- RNG via `mu_pcg`; background pre-generation via `mu_task_scheduler`/`mu_job_board`; save via
  `mu_save` (versioned, < 64 KB); audio via `mu_audio`; easing via `mu_easing`; bignum theory mode via
  `mu_bignum`; optional atlas via `mu_atlas`.

### 10.3 Testing Strategy (`make test`, ASan/UBSan)

- **VM conformance:** golden tests for every opcode, flag, tag, overflow/budget behavior, call stack
  limits; random program fuzzing under step budget (no crashes/UB).
- **Turing-completeness proofs as tests:** binary-tape TM (increment/unary→binary), Minsky 2-counter
  machine (multiply / Collatz for small n) implemented as PATCH programs run on the VM.
- **Solver correctness:** vs brute force on small boards/programs; optimality on the 10 original
  levels; program-synthesis verifier checks all test vectors.
- **Generator properties (1,000 seeds/chapter):** always solvable, par matches, difficulty in band,
  deterministic, deduped, grid bounds safe, no unreachable cells, valid jump targets.
- **Puzzle verifiers:** test-vector runner rejects wrong outputs, accepts reference solution; logic
  truth-table exhaustive checks; debug puzzles fail before fix and pass after.
- **Regression:** save/load round-trip + migration, replay determinism, screenshot smoke per biome.

### 10.4 Performance Budgets

| Item | Target |
| --- | --- |
| Generation + verification (typical) | ≤ 8 ms |
| Generation hard cap | ≤ 40 ms (fallback level) |
| Solver node budget | 30k–150k (route); 1k–50k candidate programs (synthesis) |
| VM tick | < 50 µs at 512 steps (interpreter in C99) |
| Frame time | 16.6 ms @ 1080p, 60 fps |
| Startup | < 1 s to interactive menu |

---

## 11. Build Order (milestones)

**M0 — VM & shared engine foundation**
- Extract `board.c` + `vm.c` + `rules.c` from `app.c`; make chip table data-driven; keep existing
  10 levels green; add packed state, event log, trace model, deterministic RNG.

**M1 — Solver + route generator v1 (existing 8 chips)**
- BFS/A* solver with packed keys, budgets, par/edits/signature; tests vs brute force.
- Hybrid generator (motif grammar + reverse construction), difficulty scoring, dedupe, fallback;
  Endless mode hook + seed display; 1,000-seed property tests.

**M2 — Structure, progression, juice**
- Chapters 0–3, world quilt map, stars, versioned save, unlocks; 3-tier hints; optimal replay.
- Pip + procedural SDF art pass, patch/wire/execution animations, particles, biome palettes; audio
  pass 1 (new SFX + loop melody).

**M3 — Expanded world chips & tiles**
- Ch.4–5 world mechanics (`SWAP`, portals, ice, one-way, `ROTATE`, keys, toggles, `WAIT`, etc.);
  extend generator motifs + solver; Stitchbook demos.

**M4 — Full interpreter & programming puzzles**
- Implement control flow, registers, ALU, tape, tags, call stack, trace/step debugger, patch arg
  editor, thread-wires, `SEALED`/constraints.
- Ch.6–9 mechanics + puzzle families: computation/IO generator, logic/circuit, debugging,
  optimization, multi-room quilts; bounded program synthesizer for par/hints; TM/Minsky VM tests.
- Sandbox "The Loom".

**M5 — Infinite modes & polish**
- Daily Pattern, Custom Seed, Remix mutators, challenge gauntlets; Logic Garden, cosmetics, records,
  accessibility; audio pass 2 (adaptive layers, per-biome instruments); post-processing shaders,
  reduced motion; performance pass + full test sweep.

**M6 — Extras**
- In-game editor + shareable seed strings with solver validation; local challenge packs; weekly
  "Turing Tuesdays"; optional hand-drawn art pack via `mu_atlas`; localization.

---

## 12. Key Risks & Mitigations

| Risk | Mitigation |
| --- | --- |
| Generated levels boring/unsolvable/trivial | Verifier per family + fun filters + difficulty band + fallback pool + 1,000-seed property tests |
| Program synthesis too slow for par/hints | Tiny programs only (≤6–8 patches), pruned by test vectors, node budgets, precomputed reference par fallback |
| Interpreter complexity overwhelms players | Chapters teach one construct at a time, plain-language tooltips, Stitchbook interactive demos, visible step debugger, optional "simple mode" hiding unused chips |
| Generation hitches on "Next" | Pre-generate 2 levels on worker thread; 8 ms budget; fallback pool |
| Solver state explosion with registers/tape | Route puzzles use chapter-scoped vocabulary; computation puzzles verified by test vectors, not full state search; step/tape bounds per level |
| Juice hurts readability/accessibility | ≤ 120 ms input animations, reduced motion, icon+shape+color coding, adjustable speed, trace text log |
| Save/seed breakage across updates | Versioned save + generator version embedded in seeds; pinned old generator paths or archived level snapshots |
| Scope creep | Milestones each independently playable; M1 already delivers infinite levels with current chips |

---

## 13. Definition of "Most Advanced & Awesome"

- [ ] Every generated level is solver/test-vector verified, deterministic, deduped, difficulty-banded.
- [ ] A real Turing-complete interpreter (registers, ALU, tape, branches, stack, calls, tags) proven
      by TM + Minsky machine tests, wrapped in a drag-and-drop tactile UI with visible execution.
- [ ] 40+ chips/tags/tiles composing into genuine logical depth, taught one per chapter across 10 biomes.
- [ ] Infinite modes: Endless, Daily, Custom Seed, Remix, sandbox, weekly challenge — shareable seeds.
- [ ] Procedural cute art with mascot Pip, plush materials, thread-wire execution, juicy feedback.
- [ ] Adaptive cozy music + procedural foley; separate volume controls; accessible & colorblind-safe.
- [ ] Stars reward elegance; free hints teach; no timers, lives, energy, or dark patterns.
- [ ] 60 fps, < 1 s startup, instant next, < 40 ms worst-case generation.
- [ ] Pure-C99 domain with ASan/UBSan VM conformance, solver, generator property tests; screenshot smoke.
- [ ] Reuses `mu_lib`: `mu_pcg`, `mu_swiss_map`/`mu_bitset`, `mu_small_vec`, `mu_frame_allocator`,
      `mu_task_scheduler`, `mu_save`, `mu_audio`, `mu_easing`, `mu_noise_math`, `mu_bignum`, `mu_atlas`.

---

## 14. Immediate Next Step (when implementation starts)

Start with **M0 + M1**: extract the shared board + VM/rules engine (with the existing 8 chips modeled
as opcodes in the table), then build the solver and a seed→verified route generator. That vertical
slice turns the prototype into an infinite game and makes every later chip, puzzle family, and
interpreter feature pure data + handlers on the same VM.
