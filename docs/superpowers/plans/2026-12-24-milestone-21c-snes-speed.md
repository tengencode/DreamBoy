# Milestone 21c — SNES Speed on a Real Phone — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task
> (inline, never subagent-driven; **Tasks 2–9 in one session**, the user's decision 2026-12-24 ("All in one session")). Steps use checkbox
> (`- [ ]`) syntax for tracking.

**Status:** written 2026-12-24, **approved by the user 2026-12-24 ("Approve the plan", with speed judged on phone A)**. **All 9 tasks done 2026-12-24: 21c is done.** 21d Task 14 (the phone check) followed the same day.

**Goal:** every plain and DSP-1 bench scene runs at 3× and every Super FX and SA-1 scene at 2× its console's frame rate
on the phone's small core (floors 2× and 1.3×), with every picture, sound, test and state unchanged.

**Architecture:** the picture chip's line renderer takes 72–91 % of the time in the plain scenes, because it decides
everything again for each pixel. It is rewritten to work in runs: windows as spans, backgrounds by whole tile rows,
layers and colour math as loops over 256 pixels that the compiler turns into NEON. Then the Super FX's
per-instruction checks move out of its loop, and the two 65816 buses look up an access's time instead of deciding it.
Everything stays plain C; hand-written NEON comes only if the numbers still ask for it (Task 8).

**Tech Stack:** C11 (clang from the NDK, llvm-mingw on the PC), `bash tools/dev.sh`, the unit harness, CTest,
`gbabench` with Linux `perf_event_open` for CPU cycles, `tools/bench/profile_report.py`.

**Spec:** `docs/superpowers/specs/2026-12-17-milestone-21-snes-design.md` §5.10 (order of the work), §10.3 (the exit),
§12 ("another ARM phone, with the numbers then judged with the user"). Where 21c stands to 21d:
`docs/superpowers/plans/2026-12-21-milestone-21d-snes-app.md`, "How 21d stands to 21c", and its Task 14.

## The baseline (2026-12-24, phone A)

**Which phone.** Phone A was connected, not phone B; the user said "Use phone A". Its small cores are Cortex-A510
(Android 16), phone B's are Cortex-A55 at 1.77 GHz.

**What clock.** Under a bench load phone A holds its small cores at **1.459 GHz** (its own time log: 95 % of a run),
although `scaling_cur_freq` often says 2.016 GHz. Wall time also moves with other apps' work. So the measure is
**CPU cycles per emulated frame**, which repeats within 0.3 %, turned into a speed at 1.459 GHz.

**Is that fair to phone B?** The GBA code has had no speed work since phone B's numbers of milestone 7b, so it can be
compared. Phone A at 1.459 GHz gives game A 4.09×, B 3.72×, C 5.82×, D 3.34×, m7 6.58×, snd1 24.9×; phone B gave
4.65×, 3.52×, 6.41×, 3.37×, 5.90×, 24.33×. Phone A is 0.88–1.12 of phone B, 1.0 on average. So a scene that beats its
aim by **12 %** on phone A is expected to meet it on phone B too.

| Scene | Aim | Mcycles / frame | Speed now | Aim in Mcycles | Floor in Mcycles | Expected after this plan |
|---|---|---|---|---|---|---|
| snes_demo | 3× | 11.04 | 2.20× | 8.09 | 12.14 | ~5–6 |
| snes_dsp1 | 3× | 8.53 | 2.85× | 8.09 | 12.14 | ~6–7 |
| snes_gothicvania | 3× | 10.34 | 2.35× | 8.09 | 12.14 | ~5–6 |
| snes_bot_manager | 3× | 17.60 | **1.38×, under the floor** | 8.09 | 12.14 | ~6–7 |
| snes_pinkwall | 3× | 18.50 | **1.31×, under the floor** | 8.09 | 12.14 | ~6–7 |
| snes_240p_pal (50 Hz) | 3× | 19.12 | **1.53×, under the floor** | 9.73 | 14.59 | ~5.5–7 |
| snes_superfx | 2× | 9.99 | 2.43× | 12.14 | 18.67 | ~6–7 |
| snes_superfx_busy | 2× | 27.84 | **0.87×, under the floor** | 12.14 | 18.67 | **~14–18: over the floor, the aim is doubtful** |
| snes_sa1 | 2× | 14.23 | 1.71× | 12.14 | 18.67 | ~9–11 |
| snes_sa1_busy | 2× | 11.13 | 2.18× | 12.14 | 18.67 | ~7–8.5 |

"Expected" is an estimate from the profile below, not a measurement.

**The bench as it is (`phone-bench --runs 3`, wall time)** gave the same picture, about 3 % lower: 2.14, 2.75, 2.31,
1.35, 1.29, 1.51, 2.34, 0.85, 1.66, 2.13×. Every SNES, GBA, Game Boy and Sega hash was right on the phone.

**The same scenes with Task 1's bench** (`--runs 1 --cycles`, 2026-12-24, Mcycles / frame, every hash right): snes_demo 10.95,
snes_dsp1 8.55, snes_gothicvania 10.33, snes_bot_manager 17.35, snes_pinkwall 18.23, snes_240p_pal 18.82, snes_superfx 9.96,
snes_superfx_busy 28.08, snes_sa1 14.25, snes_sa1_busy 11.10. **Later tasks compare with these numbers.** They are up to 1.6 %
off the table above, whose throwaway bench was another build of the same code: with exactly the same number of
instructions, the cycles move by up to about 1.5 % with where the linker puts the code. So a change of 1–2 % in one scene can be the
layout alone; before keeping or reverting a step on so small a difference, look for a second sign (the scene's profile, or
several scenes moving the same way).

**The PC-to-phone ratio for plain C** (§10.3): 7.3–9.3, about 8.2 on average over the ten SNES scenes (PC on mains the
same day, phone at 1.459 GHz). §5.10's "about 9" was close.

**Where the time goes** (percent of each scene):

| | bot_manager | pinkwall | 240p_pal | demo | gothicvania | dsp1 | superfx | superfx_busy | sa1 | sa1_busy |
|---|---|---|---|---|---|---|---|---|---|---|
| Windows | 44.6 | 42.7 | 42.9 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| Backgrounds (with tile decoding) | 17.7 | 26.5 | 31.0 | 45.8 | 50.7 | 22.8 (mode 7) | 30.9 | 10.7 | 16.5 | 22.7 |
| Picking the front layer | 8.0 | 7.5 | 8.8 | 16.4 | 12.9 | 15.7 | 11.1 | 4.1 | 8.9 | 10.8 |
| Compose and colour math | 5.2 | 4.6 | 5.2 | 21.0 | 14.1 | 12.1 | 8.1 | 3.4 | 6.6 | 8.8 |
| Sprites | 2.8 | 2.3 | 3.2 | 3.1 | 5.0 | 4.6 | 0 | 0 | 2.7 | 4.1 |
| 65816 and its bus | 12.4 | 7.7 | 1.0 | 0.9 | 2.8 | 28.4 | 29.1 | 12.0 | 25.0 | 26.7 |
| Super FX | – | – | – | – | – | – | 9.1 | 66.0 | – | – |
| SA-1 | – | – | – | – | – | – | – | – | 31.0 | 15.5 |
| Sound (S-DSP and SPC700) | 7.7 | 7.4 | 6.9 | 10.9 | 12.2 | 11.0 | 8.6 | 3.3 | 6.2 | 8.2 |

**Other cores (same run, at 1.459 GHz).** Milestone 20's phone check is met: every Master System, Game Gear and
SG-1000 scene runs at 7.7× or more (4× needed). Milestone 19's is not quite: NES scenes run at 4.74× (nes_demo),
4.48× (Twin Dragons), 4.88× (game E), 4.97× (game G), but **game F at 3.50×** (4× needed). And the **sound hash of four
NES scenes differs on the phone** (Task 2). Game F is reported to the user after Task 2, which may change its number;
NES speed work is not part of this plan.

## Global Constraints

- **Output exact:** every CTest result, every `games.txt` lock, every bench scene's picture and sound hash unchanged on
  the PC, the phone emulator and the phone. Task 2 makes the phone's NES sound match the hashes that already stand.
- **States unchanged byte for byte** (`snes_fx_plain_states_unchanged` pins them). State chunks are whole structs
  (`snes_ppu_t`, `snes_gsu_t`, `snes_sa1_t` …): nothing new goes into them; new fields of `struct snes` stay outside the
  saved structs and follow from saved values.
- **Aim 3× / 2×, floor 2× / 1.3×** (spec §10.3), judged by the table's Mcycles. Below the floor at the end: ask the user.
- **A step stays only if it wins:** at least 2 % fewer cycles in one scene it is meant for, and no scene more than 1 %
  slower. Otherwise revert it and write the numbers down.
- **Other cores keep their floors:** GBA scenes at 97 % or more of this plan's baseline cycles on the phone, the others
  not slower by more than 3 %. Tasks 3–8 touch only `core_snes/`.
- **The phone is the user's own.** The bench may write only its own folder there (`tools/dev.sh`'s `PHONE_DIR`). No
  installing, updating or removing apps without the user's OK; `com.tengen.dreamboy` and its data stay untouched; no
  phone settings are changed. One bench at a time on a core.
- No pushes, no change to `main`, no downloads without the user's OK. Never two Gradle commands at once.
- Public-safe: no game titles, phone models, serials or personal paths; `python tools/public_scan.py` says `clean`
  before each commit.
- Test-first; `ponytail` before code, `ponytail-review` on each diff. One commit per task with the Co-Authored-By
  trailer, updating `docs/PROGRESS.md` (Completed with before / after Mcycles, status, Next, Last updated), this plan's
  boxes and `CLAUDE.md`'s current-plan line. Ledger: `.superpowers/sdd/2026-12-24-milestone-21c-snes-speed/progress.md`
  (gitignored).
- Run long suites in the background and independent checks side by side; never two builds in one build folder.

**ARM facts the plan leans on** (looked up 2026-12-24, not from memory). *Cortex-A55 Software Optimization Guide* (Arm
document EPM-128372): a load's result reaches the ALU after 2 cycles, an integer divide takes 3–12 (32-bit) and blocks,
most instruction pairs issue together. *Cortex-A510*, from LLVM's scheduling model
(`llvm/lib/Target/AArch64/AArch64SchedA510.td`): three instructions a cycle at most, loads 3 cycles, 32-bit divide 8 and
blocking, 128-bit integer NEON operations 3. What the plan takes from it: no division or modulo per pixel, fewer
dependent loads, byte-wide loops the compiler can vectorise. Not found for the A510: TBL / ZIP timings and the
mispredict penalty, so Task 8 decides by measuring.

## Review Focus

1. A window whose left edge is past its right edge (empty), both edges equal, or reaching 0 or 255, alone and inverted:
   exactly the old mask — pinned by `snes_fast_window_edges` (Task 3).
2. A game that changes scroll, palette, windows or the mode between lines (HDMA effects): each line uses the values of
   its own moment, so nothing worked out for one line may live on into the next — pinned by
   `snes_fast_line_by_line_changes` (Task 4).
3. Every fine scroll position, the wrap at the 64-tile map's end, flipped 16 × 16 tiles and offset-per-tile columns, where
   a whole-tile loop can slip by a pixel — pinned by `snes_fast_scroll_wrap` (Task 4).
4. The sub screen skipped when colour math does not need it: sprites must still set the range-over and time-over flags,
   and the hi-res modes must still blend both screens — pinned by `snes_fast_sub_screen_skip` (Task 5).
5. The CPU taking ROM or RAM away from a running Super FX program: it must stop at the same instruction as today —
   pinned by `snes_gsu_bus_taken_midway` (Task 6).

---

### Task 1: The bench counts CPU cycles

**Files:**
- Modify: `tools/bench/main.c` (usage text at the top, `usage()`, the option loop near line 454, `run_result_t`, the timed
  run near line 509, the result line), `docs/BUILDING.md` if it lists the bench's options.

**Interfaces:**
- Produces: `gbabench --cycles`: each result line ends with `   11.04 Mcycles/frame` (two decimals; the fewest of
  `--runs`), or `   - Mcycles/frame` where counting is not possible. `--only a,b,c` takes several names. Every later
  task measures with `bash tools/dev.sh phone-bench --runs 1 --cycles --only <scenes>`.

- [x] **Step 1:** `bash tools/dev.sh bench --runs 1 --cycles --only snes_demo,snes_dsp1`. Expected: the usage text, exit
  code 3 (the option does not exist).
- [x] **Step 2:** Implement. On Linux one `perf_event_open` counter for this thread: `PERF_TYPE_HARDWARE`,
  `PERF_COUNT_HW_CPU_CYCLES`, `exclude_kernel = 1`, `exclude_hv = 1`, `cpu = -1`, read before and after the timed `play`;
  scale by time enabled / time running. If opening fails, or on Windows, print `-`. An unknown name in `--only` keeps
  today's "no scene named" error and exit code.
- [x] **Step 3:** The same PC command prints two scenes, both hashes `ok`, `- Mcycles/frame`; `--only nosuch` still fails.
- [x] **Step 4:** On the phone, `bash tools/dev.sh phone-bench --runs 1 --cycles --only snes_demo,snes_pinkwall`. Expected:
  11.04 and 18.50 within 1 %. Run it twice; the two runs agree within 0.5 %.
  *Result: 10.95 (−0.8 %) and 18.23 (−1.5 %, outside the 1 %), both runs the same. The counting is right: a bench holding both
  counters gave the same number from each for the same run. The rest is code layout ("The baseline").*
- [x] **Step 5:** Commit `bench: count CPU cycles per frame`.

### Task 2: The NES sound is the same on the phone as on the PC

On the phone the sound hash of `nes_twin_dragons` and games E, F and G differs from the PC's. The core's sound filters use
`float`; on arm64 clang joins a multiply and an add into one instruction that rounds once instead of twice. A trial build
with `-ffp-contract=off` gave the right hash in all five NES scenes on the phone (2026-12-24).

**Files:** Modify `core_nes/CMakeLists.txt`.

- [x] **Step 1 (the failing check):** `bash tools/dev.sh phone-bench --runs 1 --cycles --only
  nes_demo,nes_twin_dragons,game_e,game_f,game_g`. Expected: `sound … DIFFERENT` four times (all but nes_demo). Note the
  cycles.
- [x] **Step 2:** Add `target_compile_options(nescore PRIVATE -ffp-contract=off)` with a one-line comment saying why.
- [x] **Step 3:** The same command: ten times `ok`. Cycles may not rise by more than 3 %.
- [x] **Step 4:** `bash tools/dev.sh unit nes_` passes; `bash tools/dev.sh bench --runs 3 --check --only
  nes_demo,nes_twin_dragons` on the PC: `ok`, within 3 % of 2,145 and 2,161 fps.
- [x] **Step 5:** Write game F's new speed (1,459 / Mcycles / 60.0988) against milestone 19's 4× into PROGRESS.md's "Phone
  checks still open". Still under 4×: tell the user in the task's report and ask whether they want NES work after 21c.
- [x] **Step 6:** Commit `nes: the sound is the same on arm64 as on the PC`.

*Result: ten hashes `ok` on the phone. Mcycles before → after: nes_demo 5.14 → 5.17, Twin Dragons 5.45 → 5.52, game E 6.00 → 6.07, game F 6.97 → 6.97, game G 5.92 → 5.95. Game F runs at 3.48×, under the 4×. The PC bench read about 7 % under the 2,145 / 2,161 fps, on battery; a build without the new option read the same in turns with it, so the option costs nothing there.*

### Task 3: Windows as spans

Expected: about −7.8 Mcycles in bot_manager, −7.9 in pinkwall and −8.2 in 240p_pal; the other scenes unchanged.

**Files:**
- Create: `tests/unit/test_snes_ppu_fast.c`
- Modify: `core_snes/src/ppu_draw.c:295-304`, `core_snes/src/snes_internal.h` (the `ppu_draw.c` block)

**Interfaces:**
- Produces: `void snes_window_line(const snes_ppu_t *p, uint8_t win[256]);` (bit i of `win[x]`: layer i's window covers x,
  5 the colour window; all zero when neither `(tmw | tsw) & 0x1F` nor `cgwsel & 0xF0` is set).
- Produces, in the test file, for Tasks 4, 5 and 8: `static void ref_draw_line(snes_t *s, int line)`, **a copy of today's
  whole `ppu_draw.c` renderer** with `ref_` names (mode 7 calls `snes_mode7_line`, which stays), and
  `static void random_ppu(snes_t *s)`: random VRAM (each word ANDed with a second random word, so that transparent pixels
  are common), CGRAM, OAM and every picture register; mosaic off three times in four; `setini`'s overscan, interlace and
  field random; brightness 15 half the time, forced blank never.

- [x] **Step 1:** Write the tests:

```c
/* The new renderer against the old one: 2,000 random machines, 4 random lines each. */
TEST(snes_fast_matches_reference) {
    /* per case: random_ppu(a); b = the same ppu, io and memory; snes_ppu_draw_line(a, line); ref_draw_line(b, line); */
    CHECK(!memcmp(a->fb, b->fb, sizeof a->fb));
    CHECK_EQ(a->ppu.range_over, b->ppu.range_over);
    CHECK_EQ(a->ppu.time_over, b->ppu.time_over);
}
/* All pairs of edges from {0, 1, 127, 254, 255} for both windows (625 cases), every sel nibble (16), every logic (4). */
TEST(snes_fast_window_edges) {
    CHECK(!memcmp(win, ref, 256)); /* snes_window_line against ref_in_window at each x, all six layers */
}
```

- [x] **Step 2:** `bash tools/dev.sh unit snes_fast_`. Expected: does not link, `snes_window_line` is missing. Add it with
  today's loop moved in: both tests pass. Then break one edge (`<=` to `<`), see both fail, and put it back.
- [x] **Step 3:** Rewrite `snes_window_line`: from x = 0, work out the six bits once with `in_window`, find the nearest
  change after x among `wh[0]`, `wh[1] + 1`, `wh[2]`, `wh[3] + 1` (256 if none), `memset` that run, go on from there. At most
  five runs a line.
- [x] **Step 4:** `bash tools/dev.sh unit snes_` passes.
- [x] **Step 5:** Measure on the phone: `--only snes_bot_manager,snes_pinkwall,snes_240p_pal,snes_demo`. Hashes `ok`; the first
  three at about 9.8, 10.6 and 10.9 Mcycles, all below their floor now.
- [x] **Step 6:** Commit `snes: windows as spans`.

*Result (phone A, hashes `ok`), Mcycles before → after: snes_bot_manager 17.35 → 9.32, snes_pinkwall 18.23 → 10.83, snes_240p_pal 18.82 → 10.79, snes_demo 10.95 → 11.04 (code layout; it has no windows). All three are above their floor now. Unit `snes_`: 263 pass.*

### Task 4: Backgrounds by whole tile rows

Expected: the background part falls to about a third: −3.3 Mcycles in demo, −3.5 in gothicvania, −3.2 in pinkwall, −3.9 in
240p_pal, −2 in bot_manager and superfx, −1.5 in sa1 and superfx_busy.

**Files:** Modify `core_snes/src/ppu_draw.c` (`tile_row`, `bg_line`, `obj_line`, `snes_ppu_draw_line`),
`tests/unit/test_snes_ppu_fast.c`.

**Interfaces:**
- Consumes: `ref_draw_line`, `random_ppu` (Task 3).
- Produces: `tile_row` with the same result for `out[8]`; `bg_line` and `obj_line` take `const uint16_t pal[256]` (the
  line's 15-bit palette) in place of reading CGRAM.

- [x] **Step 1:** Add the tests; they pass on the old code:

```c
/* Modes 0-4, tiles 8 x 8 and 16 x 16, both flips, map sizes 0-3: hofs 0-1023 with vofs = hofs * 7 & 0x3FF, one line each. */
TEST(snes_fast_scroll_wrap) { CHECK(!memcmp(row_new, row_ref, 512)); }
/* One machine, lines 1-224 in order; before every line one random register or CGRAM / VRAM word changes in both. */
TEST(snes_fast_line_by_line_changes) { CHECK(!memcmp(a->fb, b->fb, sizeof a->fb)); }
```

- [x] **Step 2:** `tile_row` without the bit loops: a plane byte `b` becomes eight pixel bytes with
  `x = (b * 0x0101010101010101u) & 0x0102040810204080u; x = ((x + 0x7F7F7F7F7F7F7F7Fu) >> 7) & 0x0101010101010101u`
  (byte 0 is the left pixel on a little-endian machine, which every target is), shifted left by its plane number and ORed;
  `memcpy` the result to `out`. Keep the debug counter `tile_rows`.
- [x] **Step 3:** At the start of a drawn line, decode CGRAM into a local `uint16_t pal[256]` (one loop, `& 0x7FFF`) and pass it
  on. It is local to the line on purpose (Review Focus 2).
- [x] **Step 4:** In `bg_line`, when `msize == 1` and the mode is not 5 or 6: loop over tiles, not pixels. The first tile starts
  at `-(hofs & 7)`; per tile work out the map entry, tile and row once (offset-per-tile columns start exactly at these
  borders, because an offset keeps `hofs`'s low three bits), then write up to eight ranks and colours. An all-zero row only
  clears its ranks. Mosaic and modes 5 / 6 keep today's per-pixel loop.
- [x] **Step 5:** `bash tools/dev.sh unit snes_` passes (`snes_fast_*`, and `test_snes_ppu_bg.c`'s count of tile rows).
- [x] **Step 6:** Measure on the phone: all ten SNES scenes. Hashes `ok`; write the table into the ledger.
- [x] **Step 7:** Commit `snes: backgrounds by whole tile rows`.

*Result (phone A, hashes `ok`), Mcycles before → after: snes_demo 11.04 → 6.81, snes_dsp1 8.55 → 8.64, snes_gothicvania 10.33 → 6.18, snes_bot_manager 9.32 → 7.01, snes_pinkwall 10.83 → 6.80, snes_240p_pal 10.79 → 6.01, snes_superfx 9.96 → 7.76, snes_superfx_busy 28.08 → 25.76, snes_sa1 14.25 → 12.38, snes_sa1_busy 11.10 → 9.28 (a mode 7 scene: +1 %, code layout). `tile_row` turns the 8 × 8 bits of a row over their diagonal, the same dozen operations for every depth, in place of Step 2's multiply per plane, and returns the eight pixels in a `uint64_t` instead of `out[8]`. A row equal to the one before it is not decoded again: faster (snes_demo 7.47 → 6.81), and the debug build's row counter, which is part of the pinned states there, stays as it was.*

### Task 5: Layers and colour math over whole lines

Expected: −2.7 Mcycles in demo, −1.7 in gothicvania and dsp1, −1.3 to −1.8 in the three window scenes, −1.5 in sa1 and
superfx_busy. After it every plain and DSP-1 scene should meet its aim.

**Files:** Modify `core_snes/src/ppu_draw.c` (`screen`, `colour_math`, the end of `snes_ppu_draw_line`),
`tests/unit/test_snes_ppu_fast.c`.

**Interfaces:**
- Consumes: Tasks 3 and 4.
- Produces: `static void screen(const layer_t *const l[5], uint8_t on, uint8_t masked, const uint8_t win[256],
  uint16_t backdrop, uint8_t src[256], uint16_t col[256])`: the front layer's number and its colour.

- [x] **Step 1:** Add the test; it passes on the old code:

```c
/* 40 sprites on one line with TS = $10, TM = $00 and no colour math: the flags; then modes 5 and 6 and SETINI bit 3 with
 * CGADSUB = 0: the blend of both screens. New against reference, and the flags against true. */
TEST(snes_fast_sub_screen_skip) {
    CHECK(a->ppu.range_over && a->ppu.time_over);
    CHECK(!memcmp(a->fb, b->fb, sizeof a->fb));
}
```

- [x] **Step 2:** Turn `screen`'s loops round: per layer that is on, one loop over the 256 pixels that keeps the best rank, its
  source and its colour with selects and no branches, so that clang vectorises it.
- [x] **Step 3:** Skip the sub screen (its `screen` call and the `ls` background lines) unless the line needs it: hi-res or
  pseudo-hi-res, or `(cgwsel & 2) && (cgadsub & 0x3F)` with the math region not "nowhere". `obj_line` always runs when the
  sprites are on either screen.
- [x] **Step 4:** Compose: when the line has no clipping (`cgwsel >> 6 == 0`), no math (`!(cgadsub & 0x3F)` or region 3) and no
  hi-res, copy `col`. Otherwise one loop with masks in place of branches: `colour_math` on 16-bit lanes, clip, half and
  source tests as masks.
- [x] **Step 5:** Check that both loops became vector code: build `core_snes/src/ppu_draw.c`'s arm64 object with
  `-Rpass=loop-vectorize -Rpass-missed=loop-vectorize` (its command from `ninja -t commands`). A loop that is missed gets
  rewritten until it is taken, or the reason goes into the ledger.
- [x] **Step 6:** `bash tools/dev.sh unit snes_` passes; measure all ten SNES scenes on the phone, hashes `ok`.
- [x] **Step 7:** Commit `snes: layers and colour math over whole lines`.

*Result (phone A, hashes `ok`), Mcycles before → after: snes_demo 6.81 → 3.84, snes_dsp1 8.64 → 6.76, snes_gothicvania 6.18 → 3.97, snes_bot_manager 7.01 → 5.33, snes_pinkwall 6.80 → 5.07, snes_240p_pal 6.01 → 3.87, snes_superfx 7.76 → 5.89, snes_superfx_busy 25.76 → 23.95, snes_sa1 12.38 → 10.51, snes_sa1_busy 9.28 → 7.31. Every plain and DSP-1 scene meets its aim, also with the 12 % to spare. The first version was slower in snes_demo (7.28) and snes_gothicvania (6.83), because neither loop became vector code; `restrict` and loads that depend on no choice made both 16 pixels wide. `snes_ppu_layers_off_skipped` expected a sub screen that nothing shows to be decoded; it now expects it to be skipped, and decoded once colour math uses it.*

### Task 6: The Super FX's loop without its per-instruction checks

`snes_superfx_busy` spends 18.4 Mcycles a frame in the chip. After Tasks 4 and 5 about 24.5 are left in all; the floor needs
18.67, the aim 12.14. Expected here: −6 to −8, so about 16–18: above the floor, and short of the aim.

**Files:** Modify `core_snes/src/gsu.c` (`fetch`, `code_bus`, `data_bus`, `step`, `snes_gsu_run`),
`core_snes/src/gsu_plot.c` (`snes_gsu_pixel_flush`), `tests/unit/test_snes_gsu_bus.c`, `tests/unit/test_snes_gsu_plot.c`.

- [x] **Step 1:** Add the tests; they pass on the old code. Take the pinned numbers from the old code before any change:

```c
/* A cached loop that loads and stores RAM; after each of 64 different run lengths the CPU clears SCMR's RAN, then RON,
 * runs on 1,000 clocks, and gives them back. */
TEST(snes_gsu_bus_taken_midway) {
    CHECK_EQ(crc, PINNED_CRC); /* R0-R15, SFR, clock, cycles and the RAM after each of the three moments, all 64 cases */
}
/* Every depth and all 256 px_flags values with random pixels over random RAM. */
TEST(snes_gsu_flush_matches_bitwise) { CHECK(!memcmp(ram_new, ram_ref, size)); } /* ref_: today's loop, copied */
```

- [x] **Step 2:** In `snes_gsu_run`, test the buses only when SCMR lacks RON or RAN. Only the CPU writes SCMR, and the run ends
  before it can. With both granted `code_bus` and `data_bus` are not called at all. Test, measure
  (`--only snes_superfx,snes_superfx_busy`), keep or revert.
- [x] **Step 3:** `step` takes `mem`, `mc` and `fast` as parameters and is inlined twice, for CLSR 0 and 1, so that they are
  constants in the loop (only the CPU writes CLSR and CFGR). Test, measure, keep or revert.
- [x] **Step 4:** One `switch (op)` over the 256 opcodes in place of `switch (op >> 4)` with tests inside, and the prefix state
  (`F_PREFIX`, `sreg`, `dreg`) reset only when one of them is set. Test, measure, keep or revert.
- [x] **Step 5:** `snes_gsu_pixel_flush`: gather each plane's byte from the eight pixels with a 64-bit multiply in place of the
  bit loop. Test, measure, keep or revert.
- [x] **Step 6:** `bash tools/dev.sh unit snes_gsu_` and `unit snes_fx_` pass; the CTest Super FX programs pass
  (`ctest --test-dir build/host -R "gsu|superfx|GSU"` lists 62 tests).
- [x] **Step 7:** `bash tools/dev.sh phone-profile snes_superfx_busy`: write the new profile down.
- [x] **Step 8:** Commit `snes: the Super FX's loop without per-instruction checks`.

*Result (phone A, hashes `ok`), snes_superfx_busy Mcycles after each step: 23.95 before; Step 2 19.90; Step 3 18.40; Step 4 15.45 (one switch over the opcode byte, and the prefixes, flags, pipeline, R15 and clock in local variables); Step 5 14.60 (the planes by the bit-matrix turn `tile_row` uses, `snes_turn_bits`, in place of a multiply). snes_superfx: 5.89 → 5.62. All steps kept; over the floor (18.67), short of the aim (12.14). A sixth try, telling the compiler that the switch covers every byte, gave −0.7 % and was taken out again. A third test, `snes_gsu_random_programs`, runs random bytes as programs against a digest pinned on the old code. New profile of snes_superfx_busy: run loop 49 %, `PLOT` 9 %, the CPU's bus reads 7 %, the 65816 5 %, the pixel cache to the RAM 4 %, backgrounds 4 %, S-DSP 4 %, code bytes from ROM 3 %.*

### Task 7: The 65816 buses look their access times up

Expected: −0.3 to −0.6 Mcycles in the scenes with a busy CPU (dsp1, superfx, superfx_busy, sa1, sa1_busy) and −1 to −1.5 in
sa1 from the chip's own bus.

**Files:** Modify `core_snes/src/snes_internal.h` (`struct snes`, beside `page`), `core_snes/src/bus.c` (`speed`,
`snes_bus_read`, `snes_bus_write`), `core_snes/src/snes.c` (creation), `core_snes/src/sa1.c` (`access_time`, `cpu_rd`, `cpu_wr`,
`look`), `tests/unit/test_snes_bus.c`.

**Interfaces:**
- Produces: `uint8_t cost[2][2048];` in `struct snes`, outside every saved struct, filled once at creation:
  `cost[memsel][a >> 13]` is the access's master clocks, or 0 for the pages $4000–$5FFF of the system banks, which hold two
  speeds and still ask `speed()`. It depends on nothing else, so it can never be stale. `sa1_cost` becomes
  `const uint8_t *sa1_cost`, a pointer to one of the constant rows below.

- [x] **Step 1:** Write the test; it fails to compile until `cost` exists:

```c
/* Both MEMSEL values, every page, offsets 0, 1, 0x1FF, 0x200 and 0x1FFF in it: the clocks one read takes against the
 * table of SNESdev wiki "Timing", written out here by bank and offset. Then the same after a state load that changes MEMSEL. */
TEST(snes_bus_cost_table) { CHECK_EQ(s->clock - before, expected_speed(bank, off, memsel)); }
```

- [x] **Step 2:** Fill the table and use it in `snes_bus_read` and `snes_bus_write`. Test, measure
  (`--only snes_dsp1,snes_superfx,snes_superfx_busy,snes_sa1,snes_sa1_busy`), keep or revert.
- [x] **Step 3:** SA-1: `look()` picks one of five constant rows (nothing, ROM, BW-RAM, I-RAM, and the CPU stopped, which equals
  "nothing") in place of a `memset` and writes at every catch-up. Test, measure, keep or revert.
- [x] **Step 4:** SA-1: `cpu_rd` and `cpu_wr` find the page once for both the time and the data. Test, measure, keep or revert.
- [x] **Step 5:** `bash tools/dev.sh unit snes_` passes, `snes_sa1_timing` and the state tests among them.
- [x] **Step 6:** Commit `snes: the 65816 buses look their access times up`.

*Result: nothing kept, by the 2 % rule. Mcycles on phone A (hashes `ok`) before / Step 2 as written / Step 2 with the two times inside `snes_page_t` / Step 3 / Steps 3 and 4: snes_dsp1 6.68 / 6.85 / 6.71 / 6.66 / 6.80, snes_superfx 5.62 / 5.80 / 5.69 / – / –, snes_superfx_busy 14.60 / 15.03 / 14.96 / – / –, snes_sa1 10.35 / 10.53 / 10.38 / 10.30 / 10.23, snes_sa1_busy 7.22 / 7.48 / 7.25 / 7.23 / 7.26. The table costs one or two more loads that wait for each other at every access, where `speed()` is a few compares the processor guesses right. Steps 3 and 4 together gave snes_sa1 −1.2 %, under the 2 % a step has to bring. What stays is the timing part of Step 1's test, as `snes_bus_time_of_every_page` (it does not need the table; seen to fail with a wrong speed in `speed()`).*

### Task 8: Only if the numbers ask for it — hand-written NEON for the picture

**Do this task only if** a plain or DSP-1 scene is above 7.2 Mcycles (240p_pal: 8.7), or an SA-1 scene above 10.8, which is the
aim less the 12 % that phone B may differ. Otherwise tick it as "not needed", with the numbers, and go on.

**Files:** Create `core_snes/arch/arm64/ppu_neon.c` and `ppu_neon.h`; modify `core_snes/CMakeLists.txt` (the switch as in
`core/CMakeLists.txt:15-19`: on for arm64, off with `GBA_FORCE_GENERIC`), `core_snes/src/ppu_draw.c`.

- [x] **Step 1:** Profile the scene over its line with `bash tools/dev.sh phone-profile <scene>`. The candidate is the picture
  function with the largest share among `tile_row`, `screen`, the compose loop and `snes_mode7_line`. If the largest is under
  10 % of the scene, stop: no further step is worth its work (§10.3); write that down.
- [x] **Step 2:** Write that one function with intrinsics; the C version stays as its twin. `snes_fast_matches_reference` must pass
  on the phone with it on and off: `bash tools/dev.sh phone-unit snes_`, then `GENERIC=1 bash tools/dev.sh phone-unit snes_`.
- [x] **Step 3:** Measure, keep or revert; repeat from Step 1 until no scene is over its line or Step 1 stops.
- [x] **Step 4:** Commit `snes: NEON for the picture`.

*Not needed (2026-12-24). Mcycles on phone A: snes_demo 3.75, snes_dsp1 6.82, snes_gothicvania 3.99, snes_bot_manager 5.13, snes_pinkwall 4.92, snes_240p_pal 3.86, snes_superfx 5.60, snes_superfx_busy 14.71, snes_sa1 10.40, snes_sa1_busy 7.23. The slowest plain or DSP-1 scene is at 6.82 (line 7.2), snes_240p_pal at 3.86 (line 8.7), the slowest SA-1 scene at 10.40 (line 10.8). Its steps are ticked as decided, not as done: no NEON file was written.*

### Task 9: 21c's exit

- [x] **Step 1:** On the phone, side by side where they do not share a core or a build folder: `phone-bench --runs 3 --cycles
  --check` over all scenes (every hash `ok`), `phone-unit` (all pass), and, if Task 8 was done, both again with `GENERIC=1`.
- [x] **Step 2:** On the PC: the full `bash tools/dev.sh test` in the background, `games --check`, `bench --runs 3 --check`,
  `jvmtest`; then `androidtest` on the phone emulator, for `FingerprintTest`'s hashes. No failures, and no
  `runtime error` in the unit log.
- [x] **Step 3:** Judge against the baseline table:
  - every aim met: §10.3 is met;
  - a scene between floor and aim (`snes_superfx_busy` is expected here): name the profile's largest remaining item and why it
    is or is not worth a step. §10.3 then allows the release;
  - a scene under its floor: ask the user and stop.
- [x] **Step 4:** The phone checks open from milestones 18 to 20 (PROGRESS.md Notes): record the speed ones as done on phone A.
  "Within 3 % of the last phone B numbers" cannot be judged on phone A: it stays open, and so does one run of this bench on
  phone B when it is next connected. The checks that need an app installed belong to 21d's Task 14, on the user's OK.
- [x] **Step 5:** A whole-branch review of 21c's commits by a fresh reviewer (`ponytail-review` rules: right, safe, tested, no line
  too many), its findings fixed test-first.
- [x] **Step 6:** Documents: PROGRESS.md (the final table, the PC-to-phone ratio), the spec's status line and §10.3's result, 21d's
  Task 14 (21c done), `CLAUDE.md`. Commit `milestone 21c done: the SNES core's speed on the phone`. Next: 21d Task 14.

*Result (2026-12-24).* The ten scenes on phone A, before (Task 1's bench) and after, at 1.459 GHz:

| Scene | Before (Mcycles) | After (Mcycles) | Before | After | Aim | Floor | |
|---|---|---|---|---|---|---|---|
| snes_demo | 10.95 | 3.74 | 2.22× | **6.49×** | 3× | 2× | aim met |
| snes_dsp1 | 8.55 | 6.66 | 2.84× | **3.65×** | 3× | 2× | aim met |
| snes_gothicvania | 10.33 | 3.94 | 2.35× | **6.16×** | 3× | 2× | aim met |
| snes_bot_manager | 17.35 | 5.06 | 1.40× | **4.80×** | 3× | 2× | aim met |
| snes_pinkwall | 18.23 | 4.94 | 1.33× | **4.91×** | 3× | 2× | aim met |
| snes_240p_pal | 18.82 | 3.86 | 1.55× | **7.56×** | 3× | 2× | aim met |
| snes_superfx | 9.96 | 5.60 | 2.44× | **4.34×** | 2× | 1.3× | aim met |
| snes_superfx_busy | 28.08 | 14.56 | 0.86× | **1.67×** | 2× | 1.3× | over the floor, under the aim |
| snes_sa1 | 14.25 | 10.30 | 1.70× | **2.36×** | 2× | 1.3× | aim met |
| snes_sa1_busy | 11.10 | 7.18 | 2.19× | **3.38×** | 2× | 1.3× | aim met |

*Step 1:* every picture and sound hash right on the phone (29 scenes, all cores, three runs); the GBA scenes kept 98.7 % or more of their baseline speed
and the NES scenes 98.3 % or more; the Sega scenes run at 7.7× or more. `phone-unit` failed four tests at first, none of them for the
core: three open our own test ROMs by a path of the PC, one of these and a fourth read a counter only debug builds have. Fixed in the
tests and in `phone-unit`: 1223 tests, 0 failed. Task 8 was not needed, so there is no `GENERIC=1` run.
*Step 2:* PC CTest 656 and the 10 slow ones, `games --check`, `bench --runs 3 --check`: all pass, no `runtime error`; Kotlin 521;
on-device 241 on the phone emulator.
*Step 3:* nine scenes meet their aim. snes_superfx_busy is between floor and aim: what is left is the interpreter loop itself (49 % of the scene; next are `PLOT` 9 % and the CPU's bus 7 %), which has no per-instruction checks left to take out; only a recompiler for the Super FX would bring a large gain, and that is a project of its own which the plan leaves out. No further step is worth its work, so §10.3 is met.
*Step 4:* PROGRESS.md Notes, "Phone checks".
*Step 5:* a fresh reviewer: no Critical and no Important finding, two Minor ones (PROGRESS.md, 21c Task 9). Its own comparison of the old and
new code (216,000 random lines, about 166 million Super FX cycles) found no difference.

## What this plan leaves out

- **The sound chips** (3–12 % of a scene) and **sprites** (0–5 %): even halved they give less than any task here.
- **A faster 65816 decoder** (one copy per register width) and **a recompiler for the Super FX**: large changes; the first is
  not needed for the aim, the second only if the user wants `snes_superfx_busy` at 2×.
- **NES speed** for game F (see the baseline).
- **Real SNES games:** none of the user's own has been in the games folder so far, so the bench scenes are homebrew and our own
  test programs. A commercial game may be heavier than any of them.
