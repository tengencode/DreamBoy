# Milestone 19a — NES Speed (the §5.7 PC stand-in) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task
> (inline, in the one session the user's 2026-12-13 decision started; never subagent-driven). Steps use checkbox
> (`- [ ]`) syntax for tracking.

**Goal:** Every NES bench scene runs at least 1.5× the frames per second of the slowest GBA scene in the same quiet
`bench --runs 3`, with every picture, sound, test and state result unchanged.

**Architecture:** Today every CPU cycle runs 3 picture dots (PAL 3.2) and one sound cycle through `nes_tick`. The
picture chip and the sound chip become *lazy*: a CPU cycle only counts, and the two chips catch up in batches — before
the CPU touches one of their registers (or a cartridge register), at the end of a frame, and at **horizons**: the
first CPU cycle in which something the CPU can see without a register access may change (the VBlank flag and the NMI
line at line 241 dot 1, their clear at the pre-render line's dot 1, the frame's end at line 239 dot 340, the MMC3's
IRQ, the sound chip's frame counter and sample fetches). A horizon cycle runs exactly as today (dot, NMI look, dot,
dot, PAL dot, sound cycle). Then the batches get fast paths: lines in VBlank skipped in one step, a visible line's
background fetched and drawn a tile (8 dots) at a time with the per-batch constants hoisted, and the sound chip's
quiet cycles filtered in one tight loop.

**Tech Stack:** C11 (clang / llvm-mingw), `bash tools/dev.sh`, the unit harness, CTest, `gbabench` (+ `--profile`,
`tools/bench/profile_report.py`, llvm-symbolizer on a `-g` release build).

**Spec:** `docs/superpowers/specs/2026-12-10-milestone-19-nes-design.md` §5.7 (the stand-in), §5.3–§5.5 (the chips,
whose behaviour stays). Plan before it: `docs/superpowers/plans/2026-12-10-milestone-19a-nes-core.md` (Task 14
Step 3, ticked by this plan's last task if the target is met).

## Global Constraints

- **Output exact:** every CTest result, every `games.txt` / `games.local.txt` lock, every bench scene's picture and
  sound hash unchanged (the test-ROM suites — mmc3 IRQ timing, sprite 0 hit, `ppu_vbl_nmi`, `cpu_interrupts_v2`,
  `dmc_dma_during_read4`, the PAL suites — judge every task).
- The NES state format may change only if no released state breaks (none exist: 1.5.0 is unreleased); say so if it
  changes. Plan: it does not change (the new fields live outside the saved structs). GBA and Game Boy state formats
  unchanged byte for byte.
- GBA speed within its 97 % floors; `bash tools/dev.sh apk` still builds.
- Target (measured 2026-12-13, quiet PC, `bench --runs 3`): slowest GBA scene game B 1295.8 fps → **NES ≥ 1944 fps**
  on `nes_demo`, `nes_twin_dragons`, games E / F / G (now 997 / 1049 / 876 / 938 / 871). The target is re-derived from
  the same session's GBA numbers at the end.
- Branch `milestone-19`, this folder; commit only this task's files; never stash / reset / switch; no push.
- Public-safe: the user's games are "game E / F / G" only; `python tools/public_scan.py` says `clean` before each
  commit.
- Test-first; `ponytail` before code, `ponytail-review` on each diff; measure after every task and revert a step
  that does not pay. One commit per task, each updating `docs/PROGRESS.md` (Completed, status, Next, Last updated,
  Notes: the user's 2026-12-13 decision) and `CLAUDE.md`'s current-plan line. Ledger:
  `.superpowers/sdd/2026-12-13-milestone-19a-nes-speed/progress.md` (gitignored, `Ruling:` lines).
- **Stop rule:** if after Task 3 the target is still missed, stop and report the numbers and what is left (the user
  chooses between the phone and a lower stand-in).

## Review Focus

1. A test or tool that pokes `n->ppu` / `n->apu` / `n->cycles` between public calls: every public entry
   (`nes_tick`, `nes_bus_read` / `nes_bus_write`, `nes_cpu_step` through `nes_run_frame` / `nes_debug_step`,
   `nes_reset`, `nes_debug_press_reset`, a state load) starts from "everything caught up, horizon unknown" and every
   public exit leaves everything caught up — pinned by `nes_lazy_matches_lockstep` (Task 1).
2. MMC3 IRQ timing under batching (a counter that reaches 0 inside a batch would raise the IRQ in the CPU's past):
   the MMC3 horizon is `cycles + 1 + 3·(k − 1)` for the k-th clock that can raise it (clocks are ≥ 3 CPU cycles
   apart: A12 must stay low 3 cycles) — pinned by the `mmc3_irq_tests` / `mmc3_test_2` CTest suites and
   `nes_lazy_matches_lockstep_mmc3`.
3. The NMI edge: the line's rise and fall happen only at horizon dots or register accesses, so the per-cycle NMI look
   stays in the fast tick — pinned by `ppu_vbl_nmi` (10) and `cpu_interrupts_v2` (5).
4. A frame's last instruction: `frame_ready` must be set by the end of the instruction in which line 239's dot 340
   runs (frame boundaries move every hash otherwise) — pinned by every locked game and bench hash.
5. The sound chip's DMA and IRQs: the DMC's fetch request and the frame IRQ come only from horizon cycles; a
   register access catches the sound chip up first — pinned by `dmc_dma_during_read4`, `apu_test`,
   `apu_2005.07.30`, `pal_apu_tests`, every sound hash.

---

### Task 1: Lazy chips: catch-up and horizons

**Files:**
- Modify: `core_nes/src/nes_internal.h` (struct nes: `uint64_t sync_at, ppu_at, apu_at, ppu_clock; bool lockstep;`
  after `apu_lag`, outside every saved struct; declarations below), `core_nes/src/nes.c`, `core_nes/src/bus.c`,
  `core_nes/src/cpu.c` (rd / wr / dma use the CPU's own bus calls), `core_nes/src/ppu.c`, `core_nes/src/apu.c`,
  `core_nes/src/mappers.c` (`nes_mapper_ppu_addr` takes the cycle), `core_nes/src/nes_debug.c`,
  `core_nes/src/state.c` (a load starts from caught up)
- Test: `tests/unit/test_nes_lazy.c` (new)

**Interfaces:**
- Produces: `uint8_t nes_cpu_read(nes_t *n, uint16_t addr)` / `void nes_cpu_write(nes_t *n, uint16_t addr,
  uint8_t v)` (the CPU's lazy accesses; `nes_bus_read` / `nes_bus_write` stay the public, caught-up ones);
  `void nes_sync(nes_t *n)` (both chips caught up to `n->cycles`); `void nes_sync_enter(nes_t *n)` (marks
  "caught up, horizon unknown": `ppu_at = apu_at = cycles`, `sync_at = 0`); `void nes_ppu_run_to(nes_t *n,
  uint64_t cycle)`; `void nes_apu_run_to(nes_t *n, uint64_t cycle)`; `uint64_t nes_apu_horizon(const nes_t *n)`;
  `uint64_t nes_dots_through(const nes_t *n, uint64_t cycle)` (NTSC `3c`, PAL `3c + c/5`) and
  `uint64_t nes_cycle_of_dot(const nes_t *n, uint64_t dot)` (its inverse: the cycle whose dots include `dot`,
  1-based); `void nes_mapper_ppu_addr(nes_t *n, uint16_t addr, uint64_t cycle)`.

- [x] **Step 1: Write the failing tests** in `tests/unit/test_nes_lazy.c`:
  - `nes_dots_and_cycles`: NTSC `nes_dots_through(n, 4) == 12`, `nes_cycle_of_dot(n, 12) == 4`,
    `nes_cycle_of_dot(n, 13) == 5`; PAL `nes_dots_through(n, 5) == 16`, `nes_dots_through(n, 6) == 19`,
    `nes_cycle_of_dot(n, 16) == 5`, `nes_cycle_of_dot(n, 17) == 6`; and for every dot 1–400 on both systems
    `nes_dots_through(n, nes_cycle_of_dot(n, d) - 1) < d <= nes_dots_through(n, nes_cycle_of_dot(n, d))`.
  - `nes_lazy_matches_lockstep`: two machines boot the same NROM program (`nestu_boot`) that, in a loop, writes
    $2001 (rendering on and off), $2005 twice, $2006 twice, $2007, reads $2002 and $4015, writes $4000/$4003 (a
    pulse note) and $4017, runs the looping sample's DMA and the sprite DMA; machine B has `lockstep = true`. NTSC
    and PAL, 20 frames each with `nes_run_frame`; after every frame `nes_state_save` of both is byte-equal and
    `n->cycles` equal.
  - `nes_lazy_matches_lockstep_mmc3`: the same with an MMC3 cartridge (`nestu_rom(..., 4, ...)`) whose program sets
    $C000 = 20, writes $C001, $E001 (IRQ on) and acknowledges in its IRQ handler ($E000, $E001); 20 frames, states
    byte-equal.
  - `nes_public_calls_leave_chips_caught_up`: after `nes_debug_step`, `n->ppu_at == n->cycles &&
    n->apu_at == n->cycles`; after `nes_run_frame` the same.
  The unit tests' CMake glob picks the new file up.
- [x] **Step 2: Run** `bash tools/dev.sh unit nes_lazy` — expected: build fails (no `lockstep`, `nes_dots_through`).
- [x] **Step 3: Implement.**
  - `nes_tick_fast` (static inline in `nes_internal.h`): `if (++n->cycles >= n->sync_at) { nes_tick_slow(n);
    return; }` then the NMI look and the poll exactly as today. `nes_tick_slow`: `nes_ppu_run_to(n, cycles - 1)`,
    `nes_apu_run_to(n, cycles - 1)`, then today's body for this cycle (dot, NMI look, dot, dot, PAL dot,
    `nes_apu_cycle`), `ppu_at = apu_at = cycles`, `sync_at = lockstep ? 0 : min(PPU horizon, MMC3 horizon,
    nes_apu_horizon(n))`. Public `nes_tick` = `nes_sync_enter` + `nes_tick_fast` + `nes_sync`.
  - PPU horizon: the next of (239, 340), (241, 1), (pre-render, 1) at distance D dots from the next dot (assume the
    odd frame's skipped dot: use D, not D + 1, and at least 1) → `nes_cycle_of_dot(n, nes_dots_through(n, cycles) +
    D)`. MMC3 horizon (mapper 4 with `irq_on`): k = `counter == 0 || reload` ? (`latch == 0` ? 1 : `latch + 1`) :
    `counter`; horizon `cycles + 1 + 3·(k − 1)`.
  - **Sound horizon (as built — the plan's first version stopped every batch at the sound chip's next busy cycle,
    and at power-on every channel's period is 0, so batches were 1–3 cycles long and the lockstep tests could not
    see a missing horizon):** `uint64_t nes_apu_horizon(const nes_t *n)` = the next frame counter step (its IRQ),
    the next cycle while a `$4017` write waits, and, while a sample plays (`dmc_left && !dmc_dma`), the output unit's
    refill (`apu_at + timer + 1 + (bits − 1) · rate`, the counters taken as synced). Busy cycles run inside batches
    (`nes_apu_run_to`: busy cycles one by one, quiet runs together); `nes_apu_dmc_fill` first catches the sound
    chip up, then has the next cycle look again.
  - `nes_cpu_read` / `nes_cpu_write`: `nes_tick_fast`, then before a picture-register access `nes_ppu_run_to(n,
    cycles)`, before a sound-register access (`$4000-$4013`, `$4015`, `$4017`) `nes_apu_run_to(n, cycles)`, before a
    cartridge write at `$7FFD` and up `nes_ppu_run_to(n, cycles)`. **As built:** only an access that can move a
    horizon sets `sync_at = cycles + 1` — MMC3 with a `$2006` / `$2007` access or a cartridge write, and `$4010`,
    `$4012`, `$4013`, `$4015` (write), `$4017` (a game polling `$2002` made a slow cycle out of every 7th otherwise).
    Public `nes_bus_read` / `nes_bus_write` = `nes_sync_enter` + the CPU's call.
  - `nes_ppu_run_to`: runs `nes_dots_through(target) - nes_dots_through(ppu_at)` dots with `ppu_clock` counting
    each dot; a dot's cartridge address uses `nes_cycle_of_dot(n, ppu_clock)` (`$2006` / `$2007`: `n->cycles`).
  - Entries: `nes_run_frame` and `nes_debug_step` start with `nes_sync_enter` and end with `nes_sync` (which also
    settles the sound chip's quiet counters, `nes_apu_settle`, so a caller always reads current counters);
    `nes_reset` and `nes_debug_press_reset` around `nes_cpu_reset` likewise; a state load ends with
    `nes_sync_enter`.
- [x] **Step 4: Run** `bash tools/dev.sh unit nes_` (all pass), the CTest NES groups
  (`ctest -R "nes_|own_nes|machine"`), `bash tools/dev.sh bench --runs 3 --only <each NES scene>` (hashes `ok`);
  record the fps. Mutation check: without the PPU, MMC3 or sample horizon, `nes_lazy_matches_lockstep*` fail.
- [x] **Step 5: Commit** `nes: the picture and sound chips catch up lazily between events`.

### Task 2: Batch fast paths for the picture chip

**Files:**
- Modify: `core_nes/src/ppu.c`, `core_nes/src/nes_internal.h` (`uint16_t ppu_rgb[32]; bool ppu_rgb_stale;`),
  `core_nes/src/nes.c` (`nes_sync_enter` marks the colours stale)
- Test: `tests/unit/test_nes_lazy.c`

**Interfaces:**
- Consumes: `nes_ppu_run_to`, `ppu_clock`, `nes_cycle_of_dot` (Task 1).

- [x] **Step 1: Write the guard test:** `nes_lazy_matches_lockstep_sprites` (NTSC and PAL, 20 frames: CHR-RAM
  tiles, 64 sprites over every line with flips, priorities and palettes, sprite 0 over an opaque tile, a program
  that changes `$2001` (greyscale, the left-8-pixel masks) and `$2000` (8×8 / 8×16, the sprite table) at moving
  points, reads `$2002`, scrolls, and writes CHR-RAM and a palette entry through `$2006` / `$2007`). It passes on
  Task 1's code (batches dot by dot); it guards the fast paths — check it fails with the palette's stale mark
  removed (then undo).
- [x] **Step 2: Implement** in `nes_ppu_run_to`'s batch: (a) lines 240 to pre-render − 1 skipped in one step (no
  dot there does anything in a batch: their events are horizons); (b) a whole tile of a visible line (dots 8k + 1 to
  8k + 8, rendering on): the 8 background pixels from the shift registers at once (bits 15 − x to 8 − x after the
  first dot's shift and reload, spread into bytes by a multiply), each palette entry's final colour cached per
  batch (`ppu_rgb`, stale after `$2001` or a palette write), the sprite lookups skipped on a line without sprites
  (`spr_count == 0`), then the four fetches (each address at its own dot's cycle for MMC3), the 8
  sprite-evaluation dots, `step_x`, `step_y` at 256; (c) part of a tile, and the pre-render line's 1–256: the same
  work dot by dot without the per-dot dispatch (`tile_dots`); (d) dots 257–336 (sprite slots and the next line's
  first tiles) in one call; (e) a visible line with rendering off: the backdrop in one fill; (f) anything else one
  dot as before.
- [x] **Step 3: Run** the unit tests, the NES CTest groups and the bench; keep only the parts that pay (tried and
  dropped: the 8 sprite-evaluation dots after the tile's pixels instead of beside them — slower).
- [x] **Step 4: Commit** `nes: the picture chip runs whole tiles and skips VBlank lines in a batch`.

### Task 3: The rest of the profile, the checks, the documents

**Files:** `core_nes/src/apu.c` (inert channels, the quiet runs' filter in registers), `core_nes/src/bus.c` (ROM
reads first), `core_nes/src/nes_internal.h` (`uint8_t apu_inert;`), `tests/unit/test_nes_lazy.c`;
`docs/PROGRESS.md`, `CLAUDE.md`, both plans, the spec's status line.

- [x] **Step 1: Write the guard test** `nes_apu_quiet_runs_match_every_cycle` (NTSC and PAL, 200,000 cycles: a muted
  pulse at period 0, a playing pulse, a triangle held by its linear counter, the noise; lengths run out at
  different times): machine A runs normally, machine B has `apu_quiet = 0` before every cycle (every cycle a busy
  one); every 997 cycles A's sound chip, synced into a copy, equals B's byte for byte and the mixes are equal. Check
  it fails with the pulse's closed form off by one (then undo).
- [x] **Step 2: Implement:** (a) **inert channels** — a channel whose output cannot change until a write or a frame
  counter step (pulse or noise with length 0 or a muted pulse, triangle with length or linear counter 0) no longer
  ends a quiet run (`apu_inert`); `nes_apu_sync` advances it in closed form (timer reloads, a pulse's step back once
  per run-out, the noise's shift register shifted, a held triangle's step kept); (b) a quiet run's filters, box sum
  and sample count in registers (`quiet_output`, the same expressions term for term); (c) `nes_cpu_read` takes ROM
  reads (`$8000-$FFFF`) first, inline. Public `nes_tick` ends with `nes_sync` (tests read a silent channel's step
  after each cycle).
- [x] **Step 3: The full checks:** `bash tools/dev.sh unit` (0 failed, no `runtime error`), `bash tools/dev.sh test`
  (all pass), `bash tools/dev.sh games --check` (all ok), `bash tools/dev.sh bench --runs 3` on a quiet PC (every
  hash ok; GBA above its 97 % floors; NES ≥ 1.5× the slowest GBA scene), `bash tools/dev.sh apk`,
  `python tools/public_scan.py --history` clean.
- [x] **Step 4:** If the target is met: tick 19a's plan Task 14 Step 3 and the spec's §10.1 line; else apply the stop
  rule. Update the documents, check none is stale, run the final review over this plan's commits, commit
  `nes: speed - the sound chip's silent channels, ROM reads first; the 5.7 stand-in met`. **As built:** the final
  review (a fresh reviewer fuzzing lazy against lockstep and against `695cfe2`) found one exactness bug from Task 2:
  `tile_dots` read the nametable / CHR directly on a byte dot, but when `$2001` turns rendering on between a tile's
  address dot and its byte dot the bus still holds `v` (any address) — fixed test-first in this commit
  (`nes_lazy_matches_lockstep_rendering_switched_on`; `tile_dots` reads the bus through `fetch`, as `bg_fetch` does).
