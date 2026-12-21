# Milestone 21b — Super FX and SA-1 in the SNES Core (on the PC) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task by task
> (inline, one task per new session — `CLAUDE.md`; never subagent-driven). Steps use checkbox (`- [ ]`) syntax for
> tracking.

**Goal:** `snescore` plays Super FX (GSU) and SA-1 cartridges on the PC, proven by unit tests, PeterLemon's GSU
programs, VitorVilela7's SA-1 speed test, our own test ROMs and the user's games as far as they have come. Plain and
DSP-1 games, and every other console, behave exactly as at the end of 21a.

**Architecture:** Both chips hang off the existing catch-up model (21a: no scheduler). Each chip keeps its own master
clock and is **caught up to the CPU's clock** after every CPU step, before every CPU access to its registers or shared
memory, at each line's end and at the frame's end (spec §5.2). A waiting CPU (`WAI`, `STP`) runs the chip up to the next
line event and stops early at the clock the chip raises an IRQ for it. The **GSU** is a third interpreter
(`gsu.c`, `gsu_plot.c`) with its own decoder, code cache, ROM / RAM buffers and pixel caches. The **SA-1** is a second
instance of 21a's 65816 template (`w65816.h`) in `sa1.c`, on its own page table, with its registers, timer, maths,
bit reader, DMA and character conversion in `sa1_io.c` and `sa1_dma.c`. The chips' state is in chunks that exist only
when the cartridge has the chip (`GSU `, `SA1 `), so a plain game's state does not change by one byte.

**Tech Stack:** C11 (clang, llvm-mingw on the PC), CMake + Ninja via `bash tools/dev.sh`, the in-house unit harness
(`tests/unit/test.h`), CTest, Python 3 for the fetch and ROM-building scripts.

**Spec:** `docs/superpowers/specs/2026-12-17-milestone-21-snes-design.md` (§2, §4, §5.2, §5.6, §5.8, §5.9, §5.10,
§10.2, §11–§13). Read it with this plan. The model is 21a's plan, `docs/superpowers/plans/2026-12-17-milestone-21a-snes-core.md`
(Templates, the public API, the task shape), and the code it built, `core_snes/`. `docs/PROGRESS.md` holds 21a's
rulings per task: read Tasks 1, 2–3, 5, 6, 9, 15, 16, 17 and 18 before touching the files they name.

## Global Constraints

- Test-first; one commit per task. Commit messages end with the Co-Authored-By trailer that the session's attribution
  names.
- Invoke the `ponytail` skill before writing code, and `ponytail-review` on each finished task's diff.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, the status table, Next, Last updated)
  and check that no document is stale. Reply in the caveman skill's style. When a task is done and committed, start
  the next task in its own new session (`CLAUDE.md`).
- **Public-safe:** no commercial game titles or personal details in tracked files, code comments, CRC tables, test
  names or commit messages. The documentation names commercial games as examples (fullsnes's chip lists, the speed
  test's notes): never copy those names. The user's games are "game H", "game I" and so on. Run
  `python tools/public_scan.py` before each commit; it must say `clean`.
- **No ROMs committed** except our own hand-built test ROMs (`tools/build_snes_test_roms.py`). Downloads go only
  through `tools/fetch_test_roms.py`, pinned by SHA-256 after two matching downloads. **The user approved this plan
  and OK'd the downloads below on 2026-12-19** ("Approve, downloads OK"; they are §10.2's material, not §10.1's, which
  the user OK'd on 2026-12-17), so they need no stop.
- **Written from public hardware documentation**, never from other emulators' code (spec §4, anti-goals). The sources
  per chip are listed below ("Sources"). Each constant taken from a page names that page in a comment. Where the
  sources are silent or disagree, the plan decides (marked "decided here") and the task's PROGRESS entry records it.
- `core_snes/` depends only on libc and `core_common/`. It uses no OS calls, threads or files, and allocates heap only
  at create, load and rewind setup. It never crashes or reads out of bounds on anything a game or a broken file does.
  The sanitizer build is the judge: `bash tools/dev.sh unit` runs it. **The harness does not fail on UBSan reports**,
  so grep the log for `runtime error`.
- **Nothing changes for plain and DSP-1 cartridges.** Every 21a test passes unchanged (on 2026-12-19: unit 1122,
  CTest 588 + 10 slow, `games --check` 59 / 59, `bench --check` ok). Their states are byte for byte the same (Task 1
  pins a digest). The chip hooks cost a plain game one well-predicted branch per CPU step at most: the SNES scenes of
  `bench --runs 3` stay within 97 % of Task 1's baseline.
- **The other consoles must not change:** their tests, fingerprints, locked games and state formats; their bench
  scenes within 97 % of Task 1's baseline (taken on mains power, see Task 1).
- The chips run from the console's master clock (NTSC 21,477,272 Hz, PAL 21,281,370 Hz; decided here: the cartridge
  takes the console's clock, as the SA-1 pinout's master-clock pin shows). **GSU:** one GSU cycle = 2 master clocks at
  10.74 MHz (`CLSR` = 0), 1 at 21.48 MHz (`CLSR` = 1). **SA-1:** one cycle = 2 master clocks (10.74 MHz).
- Build and test only through `bash tools/dev.sh <configure|build|unit|test|run|release|bench|games|view>`. Every test
  of this plan is named `snes_gsu_…`, `snes_sa1_…` or `snes_fx_…`, so `bash tools/dev.sh unit snes_` runs them with
  21a's. The full `unit` + `test` run takes 5–25 minutes: run it in the background.
- Branch `milestone-21` (it exists; 21a's 18 tasks are on it). Do not cut a branch, do not touch `main`, do not push.
- **No speed gate in 21b** (spec §5.10). The bench numbers are recorded against the table: Super FX and SA-1 PC fps
  for 60 Hz games, floor ≈ 700, aim ≈ 1,080. Code is written to be fast from the start (the GSU decodes from a byte
  switch, the cache is a plain array, the SA-1 reuses the 65816 template inline), but nothing is made faster at the
  cost of a result: 21c does the speed work.

## Sources (public documentation only)

| Chip | Source | What it gives |
|---|---|---|
| Both | nocash's fullsnes, `https://problemkaputt.de/fullsnes.htm` — "SNES Cart GSU-n …" and "SNES Cart SA-1 …" chapters, "SNES Cartridge ROM Header" | memory maps, every register and bit, the GSU opcode table with clocks and flags, the pixel cache and PLOT addresses, the code cache, the SA-1's DMA, conversions, maths, bit reader, timer, protection |
| Super FX | SNESdev wiki, `https://snes.nesdev.org/wiki/Super_FX` (CC0; a stub: 14 registers, a 512-byte cache) and its references (Nintendo's *SNES Development Manual* Book II, chapter 2) | cross-check only |
| Super FX | superfamicom.org's "Super FX cycle times" and "Super FX flag clobber table" pages (linked from the wiki page; to be read by the task that needs them, Task 4 / Task 3) | per-opcode cycles from cache / ROM / RAM; which flags each opcode changes |
| Super FX | PeterLemon's GSU programs' own source (`CHIP/GSU/…/*_gsu.asm`, `GSU*.asm`, `LIB/SNES_GSU.INC`) | what each test expects on screen |
| SA-1 | VitorVilela7's *SNES SA-1 doc* v0.20 (`https://github.com/VitorVilela7/SNES-SA-1-doc`, `README.md`, 2019-04-21, a hardware investigation) | memory maps from both sides (BW-RAM 256 KiB, mirrors), bus widths and base speeds (ROM 16-bit at 5.37 MHz, I-RAM 10.74 MHz, BW-RAM 8-bit at 5.37 MHz) |
| SA-1 | VitorVilela7's *SNES Speed Test* `README.md` (`https://github.com/VitorVilela7/SnesSpeedTest`) | the measured SA-1 speeds by where each CPU runs: the basis of the waiting model (Task 7) |
| SA-1 | SNESdev wiki "SA-1 Pinout" and "ROM header" pages | the master-clock input; header bytes `$23` / `$3x` |

No page of other emulators' source is read, including the source links the wiki pages list. The planning session read
fullsnes's GSU and SA-1 chapters, the wiki pages and VitorVilela7's two READMEs; the facts this plan pins come from
them.

## Review Focus

1. **A coprocessor program that never lets go:** a GSU loop that never reaches `STOP` at 21 MHz; a GSU whose `R15`
   runs out of the cache into an unmapped bank, or whose `PBR` / `ROMBR` / `RAMBR` hold values past their banks
   (`$7F`, `$FF`); a GSU waiting for `RON` / `RAN` the CPU never sets; an SA-1 in `WAI` with every interrupt off, in
   `STP`, held in reset, or spinning on I-RAM; a CPU in `WAI` for a GSU IRQ that `CFGR` bit 7 masks. In each case
   `snes_run_frame` returns once a frame at the frame's clocks (± one instruction), sound keeps coming, and nothing
   reads outside a buffer. Tests: Task 2 `snes_gsu_never_stops`, `snes_gsu_bad_banks`, `snes_gsu_irq_masked_wai`;
   Task 7 `snes_sa1_stuck_frames_end`.
2. **Address arithmetic at its edges:** PLOT and RPIX at X / Y = 255 in every height and depth with `SCBR` = $FF
   (the screen past the RAM's end: masked by the RAM's size); Super FX RAM of 32 KiB, 64 KiB and 128 KiB through banks
   `$70–$71` and the `$6000–$7FFF` window; SA-1 `CXB–FXB` = $00–$FF with a 1 MiB ROM; `BMAPS` / `BMAP` = 31 / 127 with
   2 KiB of BW-RAM; the bitmap view at `$6F:FFFF` in both depths; SA-1 DMA of `DTC` = 0 and 65,535 bytes, a
   destination crossing I-RAM's 2 KiB end, a character conversion of 32 characters a line in 8 bpp; `VDA` at
   `$FFFFFF`. None gives a sanitizer report, and each reads or writes the byte the rule names. Tests: Task 5
   `snes_gsu_plot_edges`, Task 7 `snes_sa1_map_edges`, Task 8 `snes_sa1_bitmap_edges`, Task 9 `snes_sa1_bits_edges`, Task 10
   `snes_sa1_dma_edges`.
3. **A save state or save file from somewhere else:** a `GSU ` or `SA1 ` chunk truncated, one byte short, its version
   or length changed; its fields at their largest (the cache's valid bits and `CBR`, the pixel caches' fill counts and
   flags, the ROM buffer's ready clock, the chip's clock ahead of or far behind the machine's, an SA-1 65816 the chip
   cannot hold, DMA counters, the timer's counters past their range, the bit reader's position past 15, the maths
   unit's mode 3). Each is refused with the machine unchanged, or loaded and made safe (10 frames clean in the
   sanitizer build). A plain or DSP-1 game's state is byte for byte 21a's. Save files of 0, 1, 255 KiB, 256 KiB + 1
   bytes on a 256 KiB BW-RAM are taken forgivingly. Tests: Task 6 `snes_gsu_state_refuses`, `snes_gsu_state_bad_values_safe`;
   Task 11 `snes_sa1_state_refuses`, `snes_sa1_state_bad_values_safe`; Task 1 `snes_fx_plain_states_unchanged`.
4. **Two processors meeting at the wrong moment:** the CPU reads `SFR` or `R0` while the GSU is in the middle of an
   instruction; writes `R15` while `GO` is set (a restart); clears `GO` mid-program (an abort: `CBR` = 0, the cache
   emptied); reads ROM while the GSU owns it (the fixed vector bytes); the SA-1 and the CPU sending each other messages
   and IRQs in tight loops; the SA-1 raising an IRQ while the CPU has I set; the CPU's DMA reading BW-RAM while the
   SA-1 writes it; a write to `CXB` while the SA-1 runs from that bank. Each is deterministic (two runs, the same
   hashes) and the frame ends. Tests: Task 2 `snes_gsu_cpu_meets_running`, Task 8 `snes_sa1_pingpong`,
   `snes_sa1_irq_while_masked`, Task 10 `snes_sa1_dma_vs_cpu`.
5. **Plain cartridges pay nothing:** with a plain or DSP-1 cartridge the chip code is never entered (a debug counter
   stays 0), every 21a fingerprint and state is unchanged, and the bench's SNES scenes stay within 97 % of Task 1's
   baseline. Tests: Task 1 `snes_fx_plain_states_unchanged`, `snes_fx_plain_never_enters`; Task 13's bench.

## The downloads (OK'd by the user 2026-12-19; all free to download, none committed)

Listed while planning from the sources' public listings (GitHub's tree and release data); **not downloaded yet**. The
builder downloads each twice through `tools/fetch_test_roms.py`, compares, and pins the SHA-256 (per file for single
files; for a set, the SHA-256 of its sorted `<path> <sha256>` lines, as 21a pinned PeterLemon's set).

| What | Source (pinned) | Size | Licence / note | Into |
|---|---|---|---|---|
| PeterLemon's GSU programs: the 58 `.sfc` under `CHIP/GSU/` with their 58 reference `.png` — `GSUTest/{ADC,ADD,AND,ASR,BIC,CACHEINJECT,CMP,DEC,DIV2,FMULT,HIB,IBT,INC,IWT,LMULT,LOB,LSR,MERGE,MOVE,MOVES,MULT,NOT,OR,ROL,ROR,SBC,SEX,SUB,SWAP,UMULT,XOR}/GSU*.{sfc,png}` (31 programs) and `{2BPP,4BPP,8BPP}/{FillPoly,PlotLine,PlotPixel}/{256x128,256x160,256x192}/GSU*.{sfc,png}` (27 programs) | `https://raw.githubusercontent.com/PeterLemon/SNES/350b394e86ec5d62f600b5cbf64cdce3721bb6ef/CHIP/GSU/…` (the commit 21a pinned) | 2,056,645 bytes (116 files; each `.sfc` 32,768) | free to download, no licence stated (the same repository as 21a's PeterLemon set) | `tests/roms/snes/peterlemon/CHIP/GSU/` |
| VitorVilela7's SNES Speed Test v5.1 (SA-1 and CPU speed, an SA-1 LoROM homebrew) | `https://github.com/VitorVilela7/SnesSpeedTest/releases/download/v5.1/speed_test_v51.sfc` (repository at commit `475a1b87a35bfcbe1b96ddf5042c73bbd5ed297e`) | 65,536 bytes | free to download, no licence stated | `tests/roms/snes/sa1/` |

About 2.1 MB in all. **Not taken:** a GSU-2 port of a commercial game released as source (its content is a commercial
game's, and its name is a franchise word); SA-1 patch packs and acceleration patches (they patch commercial games, so
they need one); no free homebrew game using either chip was found. That is why both chips get busy scenes of our own
(spec §10.2), and why the user's Super FX and SA-1 games matter (spec §2, §13 step 3).

---

## File map

| Path | Holds |
|---|---|
| `core_snes/src/gsu.c` | the GSU: `snes_gsu_t`, its registers at `$3000–$32FF`, the decoder and every opcode, the prefixes and the delayed branch, the code cache, the ROM and RAM buffers, timing, `STOP` and its IRQ, the catch-up `snes_gsu_run` |
| `core_snes/src/gsu_plot.c` | `PLOT`, `RPIX`, `COLOR`, `GETC`, `CMODE`'s bits, the primary and secondary pixel caches and their flush, the tile address of every height and depth |
| `core_snes/src/sa1.c` | the SA-1 CPU: the 65816 template's second instance, its page table (`snes_sa1_map`), its access times and the waiting model, its vectors, the catch-up `snes_sa1_run`; the CPU side of BW-RAM and I-RAM |
| `core_snes/src/sa1_io.c` | the SA-1 registers `$2200–$23FF` from both sides: messages and interrupts, the timer, write protection, the bitmap view's depth, the maths unit, the variable-length bit reader |
| `core_snes/src/sa1_dma.c` | the SA-1's normal DMA and both character conversions |
| `core_snes/src/coproc.c` | the dispatch the rest of the core calls: `snes_coproc_run`, `snes_coproc_wait`, `snes_coproc_irq`; nothing for plain and DSP-1 cartridges |
| `core_snes/src/w65816.h` | gains the optional `W65_VEC` hook (Task 7) |
| `core_snes/src/cart.c`, `bus.c`, `cpu.c`, `timing.c`, `snes.c`, `state.c`, `cheats.c`, `ra_view.c`, `snes_internal.h`, `snes_debug.c`, `include/snes_debug.h` | the hooks below |
| `tests/unit/test_snes_gsu_*.c`, `test_snes_sa1_*.c`, `test_snes_fx_plain.c` | unit tests; `snestestutil.c/.h` gains the chip helpers |
| `tools/build_snes_test_roms.py` | + a GSU code builder; `tests/own_roms/snes_superfx.sfc`, `snes_sa1.sfc` (built, committed) |

### The hooks into 21a's code (decided here)

- **Which chip:** `s->coproc` (`uint8_t`: 0 none or DSP-1, 1 GSU, 2 SA-1), set at load from `s->cart.chip`. Every hook
  is `if (s->coproc) …`.
- **Page kinds** (`snes_internal.h`): `SNES_PG_GSU` (a Super FX ROM or RAM page the GSU owns now: CPU reads give the
  fixed vector bytes or open bus) and `SNES_PG_SA1` (BW-RAM seen from the CPU: catch-up and write protection first).
  Both go before `SNES_PG_ROM` in the enum, so `kind >= SNES_PG_RAM` still means "plain memory" (the numbers are
  internal; pages are rebuilt after every load and never stored). A change of `GO`, `RON`, `RAN`, `CXB–FXB`, `BMAPS`
  or `SBWE` calls `snes_bus_map(s)`, which asks the chip in `map_page`.
- **Registers:** `snes_reg_read` / `snes_reg_write` hand `$3000–$34FF` to the GSU and `$2200–$23FF`, `$3000–$37FF` to
  the SA-1 when the cartridge has the chip; `io_read` / `io_write` call `snes_coproc_run(s, s->clock)` first.
- **CPU** (`cpu.c`): `cpu_poll` adds `snes_coproc_irq(s)` to `irq_line`, seen by the same `cpu_sees` rule with the
  chip's own raise clock; `snes_cpu_run` calls `snes_coproc_run(s, s->clock)` after every step and DMA slice, and a
  stopped or waiting CPU skips to `snes_coproc_wait(s, next_event)` instead of `next_event`.
- **Lines and frames** (`timing.c`, `snes.c`): `new_line` and `snes_run_frame` catch the chip up, as they do the SMP.
- **DMA's A bus** (`dma.c`): `abus_read` / `abus_write` send `SNES_PG_SA1` pages to the SA-1's CPU-side functions (the
  character conversion type 1 is read that way) and read `SNES_PG_GSU` pages as open bus.
- **States** (`state.c`): chunks `GSU ` and `SA1 ` (`present()` by `s->coproc`), checked by `snes_gsu_state_ok` /
  `snes_sa1_state_ok`.
- **The memory view** (`ra_view.c`): `0x0A0000–0x0A07FF` the SA-1's I-RAM.

### Interfaces fixed here (`snes_debug.h` additions; internal names in `snes_internal.h`)

```c
/* snes_debug.h */
typedef struct {
    uint16_t r[16];          /* R0-R15 */
    uint16_t sfr;            /* Z 1, CY 2, S 3, OV 4, GO 5, R 6, ALT1 8, ALT2 9, IL 10, IH 11, B 12, IRQ 15 */
    uint16_t cbr;
    uint8_t pbr, rombr, rambr, cfgr, scbr, clsr, scmr, por, colr, vcr;
} snes_gsu_regs_t;
const snes_gsu_regs_t *snes_debug_gsu(const snes_t *s); /* NULL unless the cartridge has a Super FX */
uint64_t snes_debug_gsu_cycles(const snes_t *s);       /* GSU cycles run since power-on */
const w65816_regs_t *snes_debug_sa1(const snes_t *s);   /* NULL unless the cartridge has an SA-1 */
const uint8_t *snes_debug_iram(const snes_t *s);        /* 2 KiB; NULL unless SA-1 */
void snes_debug_chip_sync(snes_t *s);                   /* catch the cartridge's chip up to the CPU's clock */
uint64_t snes_debug_chip_entries(const snes_t *s);      /* times the chip code was entered (debug build) */

/* snes_internal.h */
void snes_coproc_reset(snes_t *s);
void snes_coproc_run(snes_t *s, uint64_t until);       /* the chip up to `until` master clocks; nothing without one */
uint64_t snes_coproc_wait(snes_t *s, uint64_t until);  /* the same, stopping at the clock it raises an IRQ for the
                                                          CPU; returns the clock reached */
bool snes_coproc_irq(const snes_t *s, uint64_t *at);   /* the chip's IRQ line to the CPU and when it rose */
void snes_gsu_run(snes_t *s, uint64_t until);
uint8_t snes_gsu_reg_read(snes_t *s, uint16_t off);    /* $3000-$34FF, caught up */
void snes_gsu_reg_write(snes_t *s, uint16_t off, uint8_t v);
uint8_t snes_gsu_vector_byte(uint32_t a);              /* a CPU ROM read while the GSU owns ROM */
bool snes_gsu_state_ok(const snes_t *s, const uint8_t *chunk);
void snes_sa1_run(snes_t *s, uint64_t until);
void snes_sa1_map(snes_t *s);                          /* the SA-1's page table */
uint8_t snes_sa1_cpu_read(snes_t *s, uint32_t a);      /* the CPU (or its DMA) on a SNES_PG_SA1 page */
void snes_sa1_cpu_write(snes_t *s, uint32_t a, uint8_t v);
uint8_t snes_sa1_reg_read(snes_t *s, uint16_t off);    /* $2200-$23FF, $3000-$37FF from the CPU, caught up */
void snes_sa1_reg_write(snes_t *s, uint16_t off, uint8_t v);
bool snes_sa1_state_ok(const snes_t *s, const uint8_t *chunk);
```

Test helpers (`snestestutil.h`): `uint8_t *snestu_fx_rom(size_t kib, uint8_t chip, int exp_ram, size_t *size)` (LoROM,
map $20, chip $13 / $14 / $15 / $1A, `$FFDA` = $33 and `$FFBD` = `exp_ram`, or no extended header when `exp_ram` < 0;
checksum pair right; reset vector $8010 → `STP`); `uint8_t *snestu_sa1_rom(size_t kib, uint8_t chip, uint8_t ram_byte,
size_t *size)` (map $23, chip $32 / $34 / $35, the same reset); `void snestu_gsu_exec(snes_t *s, uint8_t pbr, uint16_t pc,
int max_frames)` (the CPU side writes `SCMR` with `RON` | `RAN`, `PBR`, then `R15` low and high, and runs frames until
`GO` clears; fails the test after `max_frames`). GSU code goes into the ROM image before the load at the LoROM offset
of its address (`$00:8000 + x` → `x`).

---

### Task 1: The baseline on mains power; the header for both chips; the hooks, empty

**Files:** modify `core_snes/src/cart.c`, `snes_internal.h`, `snes.c`, `cpu.c`, `timing.c`, `bus.c`, `dma.c`,
`state.c`, `snes_debug.c`, `include/snes_debug.h`, `core_snes/CMakeLists.txt`; create `core_snes/src/coproc.c`,
`tests/unit/test_snes_fx_plain.c`; modify `tests/unit/test_snes_cart.c`, `snestestutil.c/.h`,
`tools/fetch_test_roms.py` (`fetch_snes_chips()`, run only after the user's OK).

**Interfaces — produces:** `s->coproc`, `snes_coproc_reset` / `run` / `wait` / `irq` (empty bodies for now: `wait`
returns `until`), the page kinds `SNES_PG_GSU` / `SNES_PG_SA1`, `snes_debug_chip_sync`, `snes_debug_chip_entries`, the
two `snestu_*_rom` helpers. The RAM sizes (decided here, from fullsnes "SNES Cart GSU-n Memory Map" and VitorVilela7's
doc): **Super FX** `1 KiB << $FFBD` clamped at **128 KiB** (banks `$70–$71`; 21a clamped at 512 KiB), 32 KiB without
an extended header; **SA-1** `1 KiB << $FFD8` clamped at **256 KiB**. The GSU generation from the chip byte: $13, $14
and $1A are the first generation (`VCR` = $01, no `MS0`), $15 the second (`VCR` = $04, `MS0` works). Both chips stay
`SNES_ERR_UNSUPPORTED_CART` until Tasks 2 and 7.

- [x] **Step 0:** `git status` (on `milestone-21`, clean). Check the power: `powershell -c "(Get-CimInstance
  Win32_Battery).BatteryStatus"` (2 = mains). On mains, with the phone emulator off: `bash tools/dev.sh bench --runs 3`
  and write every scene's fps in PROGRESS.md as **21b's baseline**. Compare the GBA, Game Boy, NES and Sega scenes
  with 21a Task 1's baseline (PROGRESS.md): this closes 21a's open check (its exit ran on battery). On battery: run
  it anyway, mark the numbers "battery", and leave the comparison open for Task 13.
- [x] **Step 1: The downloads** (OK'd by the user 2026-12-19): `fetch_snes_chips()` fetches the
  PeterLemon GSU set and the speed test as the table says, twice, compares, pins. Run it. Without the OK, skip this
  step and note it; Tasks 3, 5 and 12 then skip their ROM steps with a note.
- [x] **Step 2: Failing tests:** in `test_snes_cart.c`, `snes_ram_size` gains Super FX `$FFBD` = 7 → 128 KiB and 8 →
  128 KiB (clamped), SA-1 RAM byte 8 → 256 KiB and 9 → 256 KiB; `snes_gsu_generation` (chip $13 / $14 / $1A → first,
  $15 → second, through a new `snes_cart_info_t.gsu2` bool). In `test_snes_fx_plain.c`:
  `snes_fx_plain_states_unchanged` (`own_snes_demo`, `snes_hirom` and `snes_dsp1` from `tests/own_roms/`, each run
  100 frames: `snes_state_size` and the CRC-32 of `snes_state_save`'s bytes equal the values this step records from
  the 21a code before any change — run the test once on the untouched code, write the numbers in, then make the
  change), `snes_fx_plain_never_enters` (the same three ROMs, 300 frames: `snes_debug_chip_entries` = 0).
- [x] **Step 3:** `bash tools/dev.sh unit snes_` → the new size and generation tests fail; the two plain tests pass on
  the untouched code (they guard what follows).
- [x] **Step 4: Implement** the sizes, `gsu2`, `s->coproc`, `coproc.c` with empty bodies, the hooks of "The hooks into
  21a's code" wired to them, the page kinds. Pages, states and the CPU loop behave exactly as before for every
  cartridge.
- [x] **Step 5:** `bash tools/dev.sh unit` → all pass, no `runtime error`; `bash tools/dev.sh test` → 588 + 10 slow
  unchanged; `bash tools/dev.sh bench --runs 3 --check` → ok and the SNES scenes within 97 % of Step 0's numbers.
- [x] **Step 6:** Commit `snes: the chips' header rules and empty hooks; the 21b baseline`.

### Task 2: The GSU — memory map, registers, start and STOP, bus ownership, the catch-up

**Files:** create `core_snes/src/gsu.c`, `tests/unit/test_snes_gsu_bus.c`; modify `cart.c` (accept Super FX), `bus.c`
(`map_page` for Super FX boards), `coproc.c`, `snes.c` (reset), `snes_internal.h` (`snes_gsu_t`), `snes_debug.c`,
`test_snes_cart.c` (`snes_chips`: $13 / $14 / $15 / $1A now `SNES_OK`).

**Interfaces — produces:** `snes_gsu_t` (its first member a `snes_gsu_regs_t`, so `snes_debug_gsu` returns it; then
the chip's master clock `clock`, `irq_at`, the pipeline byte, the cache, the buffers, the pixel caches of Task 5),
`snes_gsu_run`, `snes_gsu_reg_read` / `write`, `snes_gsu_vector_byte`, `snestu_gsu_exec`.

From fullsnes "SNES Cart GSU-n Memory Map" and "… I/O Map" (the second generation's map is used for both, decided here:
fullsnes gives the first generation's RAM at `$70–$71` too and marks the oldest board's other banks as uncertain):
- **The CPU's view:** banks `$00–$3F` / `$80–$BF`: `$3000–$34FF` the GSU's registers, `$6000–$7FFF` the first 8 KiB
  of the RAM, `$8000–$FFFF` the ROM as LoROM (2 MiB at most, mirrored by size); banks `$40–$5F` / `$C0–$DF` the same
  ROM as 64 KiB banks; `$70–$71` / `$F0–$F1` the RAM, mirrored by its size. Nothing at `$78–$79` or the other banks.
- **The GSU's view:** `$00–$3F:$8000–$FFFF` the ROM as LoROM and `$00–$3F:$0000–$7FFF` its mirror; `$40–$5F` 64 KiB
  banks; `$70–$71` the RAM. `PBR` `$00–$5F` or `$70–$71`; `ROMBR` `$00–$5F`; `RAMBR` 1 bit. A bank outside them reads
  $FF (decided here).
- **Registers:** `R0–R15` at `$3000–$301F` (a write to an even address latches the low byte; to an odd one sets the
  high byte and writes the word; `$301F` also sets `GO`), `SFR` `$3030–$3031` (reading `$3031` clears `IRQ`; a write of
  `GO` = 0 stops the GSU, sets `CBR` = 0 and empties the cache), `BRAMR` `$3033` (stored, no effect), `PBR` `$3034`,
  `ROMBR` `$3036` (read), `CFGR` `$3037` (bit 5 `MS0`, bit 7 IRQ mask), `SCBR` `$3038`, `CLSR` `$3039` (bit 0), `SCMR`
  `$303A` (bits 0–1 colour depth, bits 2 and 5 the height, bit 3 `RAN`, bit 4 `RON`), `VCR` `$303B` (read), `RAMBR`
  `$303C` (read), `CBR` `$303E–$303F` (read), the cache `$3100–$32FF` (Task 4). Registers mirror within
  `$3000–$34FF` as fullsnes's map gives; unused addresses read open bus.
- **Bus ownership:** while `GO` = 1, `RON` = 1 gives the ROM to the GSU and `RAN` = 1 the RAM. Then the CPU's ROM pages
  become `SNES_PG_GSU`: a read returns `snes_gsu_vector_byte(a)` — by the address's low nibble, even addresses
  $0, $2, $6, $8, $C → $00, $4 → $04, $A → $08, $E → $0C, odd addresses $01 (fullsnes: the vectors read `$0100`,
  `$0104`, `$0108`, `$010C`). The CPU's RAM pages read open bus and ignore writes (decided here; fullsnes is silent).
  With `GO` = 0 the CPU has both buses whatever `RON` / `RAN` say (decided here). A GSU access to a bus it does not own
  waits: the GSU's clock moves to the catch-up target and nothing else happens until the bit is set.
- **Start and STOP:** a write to `$301F` sets `GO` and the GSU starts at `PBR:R15` with the prefixes clear; its clock
  starts at the CPU's clock. `STOP` (`$00`) clears `GO`, sets `SFR` bit 15 `IRQ` whether or not it is masked, and
  leaves `R15` at the `STOP` + 2. The IRQ line to the CPU is `IRQ` && !(`CFGR` bit 7), raised at the GSU's clock of the
  `STOP` (`irq_at`).
- **Opcodes in this task** (enough to run programs; the rest are Task 3's): `STOP`, `NOP`, `IBT`, `IWT`, `TO`, `WITH`,
  `FROM`, `ALT1–3`, the eleven branches and `JMP`, with the pipeline: the byte after a branch or a write to `R15` runs
  before the target (fullsnes "GSU Opcodes", delayed branch), and every opcode except a branch clears `B`, `ALT1`,
  `ALT2` and sets `Sreg` = `Dreg` = `R0`. Timing in this task: 1 cycle per byte fetched (Task 4 makes it exact).
- **The catch-up:** `snes_gsu_run(s, until)` runs whole GSU instructions while `GO` and its clock < `until`; while
  `GO` = 0 its clock follows the CPU's. Reads of `SFR` or any register first catch it up.

- [x] **Step 1: Failing tests** (`test_snes_gsu_bus.c`): `snes_gsu_cpu_map` (every bank `$00–$FF` at `$0000 $3000
  $6000 $7FFF $8000 $FFFF` for RAM 32 / 64 / 128 KiB and ROM 32 KiB / 1 MiB / 2 MiB, against a table written from the
  map above; no sanitizer report), `snes_gsu_regs` (the R latch rule, `SFR` bits that read back, `VCR` $01 / $04 by
  generation, `ROMBR` / `RAMBR` / `CBR` read-only), `snes_gsu_start_stop` (a program `IWT R1,#$1234; STOP` at
  `$00:8100`: `R1` = $1234, `GO` = 0, `IRQ` = 1, `R15` = the STOP's address + 2; reading `$3031` clears `IRQ`),
  `snes_gsu_delayed_branch` (`BRA` over an `IBT` that still runs; `IWT R15` with the next byte executed),
  `snes_gsu_ownership` (while running with `RON`: CPU reads of
  `$00:FFEA` / `$FFEB` / `$FFEE` / `$8004` give $08 / $01 / $0C / $04; with `RON` = 0 the ROM; RAM with `RAN`: open
  bus, writes ignored; after `STOP` both normal; DMA from ROM while owned reads open bus), `snes_gsu_irq_to_cpu` (the
  CPU in `WAI` with IRQs on wakes at the STOP's clock ± one GSU instruction, not at the next line event; masked by
  `CFGR` bit 7: no IRQ), `snes_gsu_irq_masked_wai` (Review Focus 1: that masked case with the CPU in `WAI` and no NMI:
  `snes_run_frame` still returns every frame), `snes_gsu_never_stops` (Review Focus 1: a `BRA` to itself at 21 MHz:
  600 frames each at the frame's clocks), `snes_gsu_bad_banks` (Review Focus 1: `PBR` = $7F and $FF written at `$3034`,
  `R15` running into a bank that does not exist: reads $FF, no sanitizer report, the frame ends; Task 3 adds `ROMB`
  $FF and an `LJMP` to bank $FF to it),
  `snes_gsu_cpu_meets_running` (Review Focus 4: the CPU reads `SFR` and `R0` while the GSU runs: the values the GSU
  has reached at that clock; a write of `R15` high while running restarts at the new address; `SFR` = 0 aborts:
  `CBR` = 0; two runs give the same `snes_state_save` bytes).
- [x] **Step 2:** `snes_chips` expects `SNES_OK` for $13 / $14 / $15 / $1A. Fail; implement; pass.
- [x] **Step 3:** `bash tools/dev.sh unit` → all pass, no `runtime error`; `snes_fx_plain_*` still pass.
- [x] **Step 4:** Commit `snes: the Super FX's memory map, registers, start, STOP and its IRQ`.

### Task 3: The GSU — every opcode, the ROM and RAM buffers; PeterLemon's GSU tests

**Files:** modify `gsu.c`; create `tests/unit/test_snes_gsu_ops.c`; modify `tests/snes_tests.json`.

**Interfaces — produces:** every opcode of fullsnes's "GSU Opcodes" table under no prefix, `ALT1`, `ALT2` and `ALT3`,
with the flags its table and superfamicom.org's flag clobber table give: `MOVE`, `MOVES`, `ADD` / `ADC` / `SUB` /
`SBC` / `CMP` (register and `#n`), `AND` / `BIC` / `OR` / `XOR` (register and `#n`), `NOT`, `LSR`, `ASR`, `ROL`, `ROR`,
`DIV2` (−1 → 0), `INC`, `DEC`, `SWAP`, `SEX`, `LOB`, `HIB`, `MERGE` (its four flag masks), `MULT` / `UMULT` (register
and `#n`), `FMULT`, `LMULT` (`R4` low word; `Dreg` = `R4` cases as fullsnes says), `LINK`, `LJMP` (sets `CBR` and
empties the cache: Task 4's cache honours it), `LOOP`, `LDW` / `LDB` / `STW` / `STB`, `LM` / `LMS` / `SM` / `SMS`,
`SBK` (the RAM address cache: the last `LM` / `LMS` address), `GETB` / `GETBH` / `GETBL` / `GETBS` / `GETC`, `ROMB`,
`RAMB`, `CACHE`; `ALT1` / `ALT2` ignored where the combination does not exist, `ALT3` falling back to `ALT1` then the
plain opcode, and with `B` set the `TO` / `FROM` bytes acting as `MOVE` / `MOVES` (all fullsnes). Word accesses to RAM
read and write the low byte at the address and the high byte at the address ^ 1 (fullsnes; decided here where it is
terse). **The ROM buffer:** any opcode that changes `R14` starts a read of `[ROMBR:R14]`; `GETxx` reads the buffer and
waits until it is filled; `SFR` bit 6 `R` is set while it fills. **The RAM buffer:** a store goes into a one-entry
buffer; the next store or a RAM read waits for it (Task 4 gives the clocks).

- [x] **Step 1: Failing tests** (`test_snes_gsu_ops.c`, each opcode run through `snestu_gsu_exec` with its result and
  the four flags against values worked out from fullsnes's definitions — signed and unsigned edges $0000, $7FFF,
  $8000, $FFFF): `snes_gsu_alu`, `snes_gsu_logic`, `snes_gsu_shifts` (`DIV2` of −1, `ROL` / `ROR` through carry),
  `snes_gsu_bytes` (`SWAP`, `SEX`, `LOB`, `HIB`, `MERGE` flags), `snes_gsu_mult` (`MULT` 8 × 8 signed, `UMULT`,
  `FMULT` and `LMULT` 16 × 16 incl. `Dreg` = `R4`), `snes_gsu_moves` (`MOVE`, `MOVES`' flags, `TO` / `FROM` with `B`),
  `snes_gsu_ram` (`LDW` / `STW` / `LDB` / `STB` / `LM` / `LMS` / `SM` / `SMS` / `SBK` in bank `$70` and `$71`, the
  word's `^ 1` rule, `RAMB`), `snes_gsu_rom_buffer` (`ROMB`; `IWT R14` then `GETB` / `GETBH` / `GETBL` / `GETBS` /
  `GETC`; a `ROMB` after the `R14` change returns the old bank's byte, as fullsnes says), `snes_gsu_link_loop`
  (`LINK #1–4`, `LOOP` counting `R12` to 0 with `R13` the target), `snes_gsu_ljmp` (`PBR`, `R15`, `CBR` = `R15` &
  $FFF0), `snes_gsu_alt_fallbacks` (an `ALT2` before an opcode without one runs the plain opcode; `ALT3` → `ALT1`),
  `snes_gsu_prefix_reset` (`TO R2; NOP; ADD R1` writes `R0`, not `R2`; `WITH R3` then a branch keeps `B` for the opcode
  after it; `FROM` / `TO` with `B` set act as `MOVE` / `MOVES`), and `snes_gsu_bad_banks` gains `ROMB` $FF and an `LJMP`
  to bank $FF.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: The ROM tests** (skip with a note when Task 1 Step 1 had no OK). Add PeterLemon's 31
  `GSUTest/*/GSU*.sfc` to `tests/snes_tests.json` and run each in the release build (`ctest --test-dir build/release
  -R snes_gsu`); compare each screenshot with its `.png` (`python tools/png_compare.py --levels 32`); read each
  program's `_gsu.asm` for what it checks. A difference is a GSU bug (superpowers:systematic-debugging, test-first),
  except `CACHEINJECT` (needs Task 4's cache: add it there). Lock each right one as `hash`. Record every result in
  PROGRESS.md.
- [x] **Step 6:** Commit `snes: every Super FX opcode, the ROM and RAM buffers; PeterLemon's GSU tests`.

### Task 4: The GSU — the code cache, both clock speeds, the cycle counts, both generations

**Files:** modify `gsu.c`; create `tests/unit/test_snes_gsu_cache.c`; modify `tests/snes_tests.json`.

**Interfaces — produces:** **the code cache** (fullsnes "GSU Code-Cache"): 512 bytes in 32 lines of 16, a valid bit a
line; code at `CBR … CBR + $1FF` is fetched from it once its line is loaded, a line loading as the GSU runs through it
(a jump into a half-loaded line finishes the line); `CACHE` and `LJMP` set `CBR` = `R15` & $FFF0 and empty it; a CPU
write of `GO` = 0 sets `CBR` = 0 and empties it; `STOP` keeps it (decided here where fullsnes says both); the CPU
reads and writes it at `$3100–$32FF` as `(address − $3100 + CBR) & $1FF`, and writing a line's last byte (`$3xxF`)
marks it valid, so code the CPU wrote runs from `R15` = `$0000–$01FF` with neither bus given. **Timing** (decided here
from fullsnes "GSU Opcodes", its "Misc" timing notes and superfamicom.org's cycle-times page; recorded in PROGRESS):
an opcode byte from the cache 1 cycle; from ROM or RAM 3 cycles at 10.74 MHz and 5 at 21.48 MHz per byte (fullsnes:
ROM reads 3 / 5 clocks a byte); a RAM data byte 3 / 5, a word 6 / 10; the ROM buffer's fill 3 / 5 cycles after `R14`
changes; the multiplies by fullsnes's pairs read as fast (`MS0` = 1) / slow (`MS0` = 0), decided here: `MULT` /
`UMULT` 1 / 2 cycles (register) and 2 / 3 (`#n`), `FMULT` 4 / 8, `LMULT` 5 / 9; `MS0` does nothing on the first generation;
at 21.48 MHz `MS0` is ignored (fullsnes: must be 0). **Both generations** (spec §5.8; fullsnes "GSU-n" differences):
the first ($13 / $14 / $1A) has `VCR` $01, no `MS0` and a 1 MiB ROM window (larger ROM mirrored); the second ($15)
`VCR` $04, `MS0`, 2 MiB. The first generation's documented hang on `STOP` right after a RAM write is not modelled
(games avoid it; decided here).

- [x] **Step 1: Failing tests** (`test_snes_gsu_cache.c`): `snes_gsu_cache_fill` (a loop run twice: the second time
  every fetch costs 1 cycle; `snes_debug_gsu_cycles` against the sum), `snes_gsu_cache_cpu_window` (the CPU writes 32
  bytes of code at `$3100`, the second line's last byte last; the GSU runs it with `RON` = `RAN` = 0), `snes_gsu_cache_cbr`
  (`CACHE` at `$C3A5` → `CBR` = `$C3A0`, the window mapping), `snes_gsu_cache_invalidate` (`LJMP`, `GO` = 0 by the CPU,
  and `STOP` keeping it), `snes_gsu_clock_speeds` (the same 100 `NOP`s from ROM: 300 cycles × 2 master clocks at
  `CLSR` 0, 500 × 1 at `CLSR` 1; from the cache 100 × 2 and 100 × 1; each ± the program's own start and `STOP`), `snes_gsu_ram_timing` (back-to-back `STW`s wait
  for the buffer), `snes_gsu_mult_speed` (`MS0` 0 / 1 on the second generation, no effect on the first),
  `snes_gsu_generations` (`VCR`; a 2 MiB ROM's bank `$20` reads its own bytes on the second and the bank-`$00` mirror
  on the first).
- [x] **Step 2–4:** fail; implement; pass. `snes_gsu_*` of Tasks 2–3 keep passing (their timing-free checks).
- [x] **Step 5:** add PeterLemon's `CACHEINJECT` (Task 3 Step 5's way); rerun the 31 `GSUTest` entries: unchanged.
- [x] **Step 6:** Commit `snes: the Super FX's code cache, clock speeds, cycle counts and both generations`.

### Task 5: The GSU — PLOT, RPIX and the pixel caches in every depth and height

**Files:** create `core_snes/src/gsu_plot.c`, `tests/unit/test_snes_gsu_plot.c`; modify `gsu.c`, `snes_internal.h`,
`tests/snes_tests.json`.

**Interfaces — produces** (fullsnes "GSU Bitmap / Pixel"): `COLOR` (`COLR` = `Sreg`, with `POR` bit 2 high nibble and
bit 3 freeze-high), `GETC` (the same from the ROM buffer), `CMODE` (`POR` = `Sreg` & $1F), `PLOT` (a pixel at `R1`,
`R2` in `COLR`, then `R1` += 1), `RPIX` (flushes both caches, then reads the pixel's colour into `Dreg`). **The tile
address** (`SCMR` bits 0–1: 0 = 2 bpp, 1 = 4 bpp, 3 = 8 bpp, 2 = 4 bpp (decided here: fullsnes calls it reserved);
the height `SCMR` bit 5 : bit 2 = 0 → 128, 1 → 160, 2 → 192, 3 → OBJ mode, and `POR` bit 4 forces OBJ mode): tile
number `(X / 8) × 16 + Y / 8` (128), `× 20` (160), `× 24` (192); OBJ mode `(Y / 128) × 512 + (X / 128) × 256 + ((Y / 8)
& 15) × 16 + ((X / 8) & 15)`; the row's address `tile × 16 / 32 / 64 + SCBR × 1,024 + (Y & 7) × 2` in RAM bank `$70`,
masked by the RAM's size, the bit planes in pairs at + 0, + 16, + 32, + 48 (X and Y are the low 8 bits of `R1` / `R2`).
**The pixel caches:** a primary cache of 8 pixels with 8 written flags, keyed by the 8-pixel row (X & $F8, Y); when
the key changes or all 8 flags are set it moves to the secondary cache, which is written to RAM (a partial row merged
with the bytes in RAM: read, then write); `RPIX` and a change of `SCMR` flush both. **Colour rules:** with `POR` bit 0
= 0 colour 0 is not drawn (in 2 / 4 bpp, or with freeze-high its low bits only) but `R1` still moves; dither (`POR`
bit 1, 2 and 4 bpp): when `(R1 ^ R2) & 1`, the high nibble is drawn. Each flushed byte costs a RAM byte's time
(Task 4); `RPIX` costs its flush and its reads.

- [x] **Step 1: Failing tests** (`test_snes_gsu_plot.c`; the expected RAM bytes come from a reference written in the
  test as the SNES's planar tile format — SNESdev wiki, "Tiles" — at the address formula above): `snes_gsu_plot_depths`
  (one pixel of each colour in 2 / 4 / 8 bpp), `snes_gsu_plot_heights` (a pixel at (255, 127 / 159 / 191) and at
  (200, 200) in OBJ mode lands in its tile), `snes_gsu_plot_cache_flush` (8 pixels of a row flushed as whole bytes; 3
  pixels merged with what RAM held; a change of row flushes), `snes_gsu_plot_transparent`, `snes_gsu_plot_dither`,
  `snes_gsu_color_modes` (`COLOR` / `GETC` with high nibble and freeze-high), `snes_gsu_rpix` (reads back each depth
  after a flush), `snes_gsu_plot_edges` (Review Focus 2: X / Y 255 in every height and depth with `SCBR` = $FF and RAM
  32 KiB: the write lands at the address masked by the RAM's size; no sanitizer report).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: The ROM tests:** PeterLemon's 27 `{2BPP,4BPP,8BPP}/{FillPoly,PlotLine,PlotPixel}/…` programs, each
  against its `.png` (`--levels 32`), fixed or recorded, locked as `hash` (time-boxed: stop after two debugging rounds
  bring nothing; record).
- [x] **Step 6:** Commit `snes: Super FX PLOT and RPIX with the pixel caches, every depth and height`.

### Task 6: The GSU — states, rewind, the save file, cheats and the memory view; our own Super FX ROM

**Files:** modify `state.c` (the `GSU ` chunk), `cheats.c`, `ra_view.c` (nothing new for the GSU: its RAM is the
cartridge RAM at `0x020000`), `gsu.c` (`snes_gsu_state_ok`); create `tests/unit/test_snes_gsu_state.c`; modify
`tools/build_snes_test_roms.py` (+ `tests/own_roms/snes_superfx.sfc`), `tests/expected_frames.json`
(`own_snes_superfx`), `tests/bench/scenes.txt` (`snes_superfx`, `snes_superfx_busy`), the root `CMakeLists.txt` (if a
CTest of its own is needed: `own_snes_superfx_save` as 21a's `own_snes_demo_save`).

**Interfaces — produces:** the chunk `GSU ` (all of `snes_gsu_t`), present only on a Super FX cartridge; the RAM is the
existing `SRAM` chunk (up to 128 KiB). `snes_gsu_state_ok` checks every bool, `CBR` & $F = 0, the cache's line index,
the pixel caches' counts ≤ 8, `PBR` / `ROMBR` / `RAMBR` / `SCMR` / `POR` in range, the pipeline state, the chip's clock
within one frame behind the machine's and never ahead, `irq_at` ≤ the machine's clock. **Cheats** (decided here; spec
§7.1 "changes what the processors read there"): on a Super FX cartridge a Pro Action Replay or raw code whose address
is in its RAM (`$70–$71`, `$F0–$F1`, the `$6000–$7FFF` window) is written every frame as WRAM codes are, so the GSU
reads it too; a ROM code patches the CPU's reads as in 21a, and the GSU's own ROM reads do not see it (recorded).
**Our own ROM** `snes_superfx.sfc` (`tools/build_snes_test_roms.py` gains a small `Gsu` code class with the opcodes it
needs, as its 65816 one): 128 KiB LoROM, map $20, chip $15 (battery), `$FFDA` = $33, `$FFBD` = 5 (32 KiB). Its CPU
sets up mode 1 with BG1 showing the GSU's screen (DMA from the RAM after each `STOP`); its GSU code runs from the
cache and from ROM and draws, one per second, the same test card in 2, 4 and 8 bpp at heights 128, 160, 192 and in OBJ
mode (a border, colour bars of every colour the depth has, a diagonal line, one transparent and one dithered square);
the battery RAM keeps a frame counter that the next boot shows. **The busy scene** (`snes_superfx_busy`: the same ROM
with a key held, decided here: `A`) keeps the GSU running every clock of every frame at 21.48 MHz (it clears and
redraws the screen in a loop that never waits), harder than most games; the bench report says it is not a game.

- [x] **Step 1: Failing tests** (`test_snes_gsu_state.c`): `snes_gsu_state_round_trip` (saved in the middle of a GSU
  program — `GO` set, the pixel cache half full, the ROM buffer filling, inside a delayed branch — loaded into a new
  machine and saved again: the same bytes; then 30 frames: the same picture and sound hashes), `snes_gsu_state_refuses`
  (Review Focus 3: truncated at the chunk, one byte short, its version changed, a plain game's state into a Super FX
  machine and back), `snes_gsu_state_bad_values_safe` (Review Focus 3's GSU fields at their largest: refused, or loaded
  and 10 frames clean), `snes_gsu_rewind` (rewind steps back across a `STOP`), `snes_gsu_save_file` (chip $15 with 32
  KiB: `snes_save_size` 32 KiB; chip $14: 0; the RAM written by the GSU sets the dirty flag), `snes_gsu_cheats`
  (a raw code at `$70:0010` is seen by a GSU `LM`; a Game Genie code on ROM changes the CPU's read, not the GSU's
  `GETB`).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: Our own ROM.** Build `snes_superfx.sfc`; run it and look at every test card (`--screenshot` at the frames
  each one shows), compare the 2 bpp card at height 128 with the same card PeterLemon's programs draw (a sanity check,
  not a lock), check the counter survives a save and reload. Lock `own_snes_superfx` (picture and sound: its
  `frame_` / `state_` / `rewind_` CTests prove states and rewind replay exactly with the chip running, spec §10.2).
  Add both bench scenes with their hashes; `bash tools/dev.sh bench --runs 3` → record their fps against §5.10 (floor
  ≈ 700, aim ≈ 1,080).
- [x] **Step 6:** Commit `snes: Super FX states, rewind, save, cheats; our own Super FX test ROM`.

### Task 7: The SA-1 — the second 65816, both memory maps, start-up, vectors, the waiting model

**Files:** create `core_snes/src/sa1.c`, `tests/unit/test_snes_sa1_bus.c`; modify `w65816.h` (`W65_VEC`), `cpu.c`
(the CPU's SNV / SIV), `cart.c` (accept SA-1), `bus.c` (`map_page` for SA-1 boards), `coproc.c`, `snes.c`,
`snes_internal.h` (`snes_sa1_t`), `snes_debug.c`, `test_snes_cart.c` (`snes_chips`: map $23 + $35 now `SNES_OK`).

**Interfaces — produces:** `snes_sa1_t` (its `w65816_regs_t cpu` first, then the 2 KiB I-RAM, its page table, its
master clock, every register of Tasks 8–10), `snes_sa1_run`, `snes_sa1_map`, `snes_sa1_cpu_read` / `write`,
`snes_sa1_reg_read` / `write` (Task 7 has `CCNT`, `CRV`, `CNV`, `CIV`, `SNV`, `SIV`, `SCNT` bits 4 and 6, `CXB–FXB`,
`BMAPS`, `BMAP`; Task 8 the rest of the interrupt and control registers). **The template hook:** `w65816.h` gains an
optional `W65_VEC(c, vector, value)` called after an interrupt entry's or reset's two vector reads (their bus cycles
unchanged), returning the address to jump to; when the includer does not define it, it is `value`. The main CPU
defines it only to apply `SCNT` bits 4 / 6 (NMI → `SNV`, IRQ → `SIV`) on an SA-1 cartridge; the SA-1 instance
replaces reset → `CRV`, NMI → `CNV`, IRQ → `CIV` (`BRK` / `COP` read the SA-1's ROM as usual; fullsnes "SA-1 I/O
Ports"). The flat test instance leaves it out, so SingleStepTests' 65816 run is unchanged.

From fullsnes "SNES Cart SA-1 Memory Map" and VitorVilela7's doc:
- **The CPU's view:** banks `$00–$3F` / `$80–$BF`: `$2200–$23FF` the SA-1's registers (writes; reads open bus except
  `$2300–$230E`), `$3000–$37FF` I-RAM, `$6000–$7FFF` the 8 KiB BW-RAM block `BMAPS` bits 0–4 names, `$8000–$FFFF` ROM
  as LoROM in four 1 MiB parts: `$00–$1F` `CXB`, `$20–$3F` `DXB`, `$80–$9F` `EXB`, `$A0–$BF` `FXB`; banks `$C0–$CF`,
  `$D0–$DF`, `$E0–$EF`, `$F0–$FF` the 1 MiB part `CXB` / `DXB` / `EXB` / `FXB` name as 64 KiB banks; `$40–$4F` BW-RAM
  (256 KiB, mirrored by its size). A bank register's bits 0–2 pick the 1 MiB part and bit 7 = 0 keeps the LoROM half
  on parts 0–3 (fullsnes: "bit 7 = 1 maps to LoROM and HiROM"); reset values $00, $01, $02, $03.
- **The SA-1's view:** the same, plus `$0000–$07FF` of banks `$00–$3F` / `$80–$BF` I-RAM, `$6000–$7FFF` the block
  `BMAP` bits 0–6 name (bit 7 = 1: from the bitmap view, Task 8), `$40–$4F` BW-RAM, `$60–$6F` the bitmap view (Task 8;
  fullsnes's banks, decided here over VitorVilela7's `$60–$7F`), `$2200–$23FF` its registers.
- **Start-up:** `CCNT` powers on $20, so the SA-1 is held in reset until the CPU clears bit 5; it then starts from
  `CRV`. Bit 6 holds it (wait) while set. Its clock follows the CPU's while held.
- **The waiting model** (spec §5.9, builder's call, decided here from VitorVilela7's speed-test table and notes): the
  SA-1's internal cycles and I-RAM accesses cost 2 master clocks, ROM 2 (its 16-bit bus at 5.37 MHz), BW-RAM 4. When
  the CPU "is on" the same memory, ROM costs 4, BW-RAM 8 and I-RAM 6. "The CPU is on" a memory when its program
  counter lies in it at the catch-up, or when its running DMA reads it (decided here: one look per catch-up, not per
  access). Against the speed test's table this gives every row within 8 % except two named ones (the jump penalty of
  its note 1, HDMA from ROM), which Task 12 records.
- **The catch-up:** `snes_sa1_run(s, until)` runs whole SA-1 instructions while its clock < `until`; `WAI` / `STP`
  move its clock to `until`. Every CPU access to I-RAM, BW-RAM or the SA-1's registers catches it up first
  (`SNES_PG_SA1` pages and the register hooks), so neither processor sees the other's writes late by more than one
  SA-1 instruction.

- [x] **Step 1: Failing tests** (`test_snes_sa1_bus.c`): `snes_sa1_cpu_map` and `snes_sa1_own_map` (every bank at
  `$0000 $07FF $2200 $3000 $37FF $6000 $8000 $FFFF` with ROM 1 / 4 / 8 MiB and BW-RAM 2 / 32 / 256 KiB, against a table
  from the map above), `snes_sa1_bank_switch` (`CXB` = 4 puts part 4 at `$00–$1F:$8000` and `$C0–$CF`; bit 7 = 0 keeps
  part 0's LoROM half; both CPUs see it at once), `snes_sa1_start` (held at power-on; started by clearing `CCNT` bit 5
  at `CRV`; bit 6 holds it), `snes_sa1_vectors` (the SA-1's NMI / IRQ go to `CNV` / `CIV`; the CPU's to `SNV` / `SIV`
  with `SCNT` bits 4 / 6, to its ROM vectors without; `BRK` on the SA-1 reads ROM), `snes_sa1_timing` (a loop of
  `NOP`s in I-RAM: 2 master clocks a cycle; `LDA` from BW-RAM 4; from ROM 2, and 4 while the CPU runs from ROM),
  `snes_sa1_map_edges` (Review Focus 2: `CXB–FXB` $00–$FF with a 1 MiB ROM, `BMAPS` 31 and `BMAP` 127 with 2 KiB of
  BW-RAM: masked, no sanitizer report), `snes_sa1_stuck_frames_end` (Review Focus 1: the SA-1 in `WAI` with everything
  off, in `STP`, held in reset, spinning on I-RAM: 600 frames each at the frame's clocks), `snes_w65_vec_default`
  (the flat instance's interrupt entry and reset take the vector as read: SingleStepTests' 65816 sample still 128,938
  pass, 3 skipped).
- [x] **Step 2–4:** fail; implement; pass. `bash tools/dev.sh unit snes_` → all, `snes_fx_plain_*` included.
- [x] **Step 5:** Commit `snes: the SA-1's 65816, memory maps, start-up, vectors and access times`.

### Task 8: The SA-1 — messages and interrupts, the timer, write protection, the bitmap view

**Files:** create `core_snes/src/sa1_io.c`, `tests/unit/test_snes_sa1_irq.c`; modify `sa1.c`, `snes_internal.h`.

**Interfaces — produces** (fullsnes "SA-1 I/O Ports", "SA-1 Interrupts", "SA-1 Timer", "SA-1 Memory Control"):
- **CPU → SA-1:** `CCNT` (`$2200`) bits 0–3 a message (read by the SA-1 in `CFR` `$2301` bits 0–3), bit 4 an NMI, bit 7
  an IRQ (`CFR` bits 4 / 7; enabled by `CIE` `$220A` bits 4 / 7; cleared by `CIC` `$220B`).
- **SA-1 → CPU:** `SCNT` (`$2209`) bits 0–3 a message (`SFR` `$2300` bits 0–3), bit 7 an IRQ (`SFR` bit 7; enabled by
  `SIE` `$2201` bit 7; cleared by `SIC` `$2202` bit 7), bits 4 / 6 the vector choice (Task 7); `SFR` bit 5 and `SIE` /
  `SIC` bit 5 the character conversion's IRQ (Task 10).
- **The SA-1's own IRQs:** the timer (`CFR` bit 6, `CIE` / `CIC` bit 6) and its DMA's end (`CFR` bit 5, Task 10).
- **The timer:** `TMC` `$2210` bit 0 H, bit 1 V, bit 7 linear; `CTR` `$2211` restarts it; `HCNT` / `VCNT`
  `$2212–$2215` 9-bit targets; `HCR` / `VCR` `$2302–$2305` (reading `$2302` latches both). HV mode counts the dots and
  lines of the console's own picture (one dot per 4 master clocks, dots 0–340, the TV system's lines; fullsnes);
  linear mode counts the same dots as one 18-bit number, H the low 9 bits and V the high 9, wrapping (decided here:
  fullsnes marks the linear clock unknown). The IRQ comes when the enabled counters reach their targets.
- **Write protection:** BW-RAM writes from the CPU need `SBWE` `$2226` bit 7 and from the SA-1 `CBWE` `$2227` bit 7,
  except outside the protected area, which `BWPA` `$2228` bits 0–3 size as `256 << N` bytes from the BW-RAM's start
  (power-on $FF: all; decided here: the area applies to both sides, fullsnes does not say which); I-RAM writes from
  the CPU need `SIWP` `$2229`'s bit for that 256-byte block, from the SA-1 `CIWP` `$222A`'s. A refused write changes
  nothing (and no dirty flag).
- **The bitmap view** (`BBF` `$223F` bit 7: 0 = 4 bpp, 1 = 2 bpp): the SA-1's banks `$60–$6F` see BW-RAM as one pixel
  per byte, pixel N at byte N / 2 (low nibble first) or N / 4 (low pair first) of BW-RAM; a write changes only that
  pixel's bits; `BMAP` bit 7 puts a block of this view at `$6000–$7FFF`.

- [x] **Step 1: Failing tests** (`test_snes_sa1_irq.c`): `snes_sa1_messages` (each way, all 16 values),
  `snes_sa1_irqs` (each source raises, is enabled, masked and cleared as above, both directions; the CPU's IRQ enters
  at the SA-1's raise clock ± one CPU instruction), `snes_sa1_nmi_to_sa1`, `snes_sa1_timer_hv` (an IRQ at H = 100 of
  every line, at V = 50, at both; `HCR` / `VCR` latched by reading `$2302`), `snes_sa1_timer_linear`,
  `snes_sa1_bw_protect` (`SBWE` / `CBWE` / `BWPA` sizes 0, 3, 15 from both sides), `snes_sa1_iram_protect` (`SIWP`
  / `CIWP` per block), `snes_sa1_bitmap_view` (2 and 4 bpp: writes and reads of pixels 0, 1, 2, 3 against the BW-RAM
  bytes), `snes_sa1_bitmap_edges` (Review Focus 2: `$6F:FFFF` in both depths with 2 KiB of BW-RAM: masked),
  `snes_sa1_pingpong` (Review Focus 4: the two CPUs pass a counter through messages and IRQs 10,000 times; the count
  and two runs' hashes agree), `snes_sa1_irq_while_masked` (Review Focus 4: the SA-1's IRQ with the CPU's I set: held
  until `CLI`, entered once).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: SA-1 messages, interrupts, timer, write protection and the bitmap view`.

### Task 9: The SA-1 — the maths unit and the variable-length bit reader

**Files:** modify `sa1_io.c`; create `tests/unit/test_snes_sa1_math.c`.

**Interfaces — produces** (fullsnes "SA-1 Arithmetic Maths", "SA-1 Variable-Length Bit Processing"): `MCNT` `$2250`
(multiply, divide, cumulative sum as fullsnes gives its bits), `MA` `$2251–$2252` (signed), `MB` `$2253–$2254` (signed
multiplier or unsigned divisor; writing `$2254` starts); `MR` `$2306–$230A`, `OF` `$230B` bit 7 (the sum's overflow
past 40 bits). Multiply: signed 16 × 16 → 32 bits. Divide: signed ÷ unsigned → a signed quotient in `MR` 0–1 and an
unsigned remainder in `MR` 2–3. By 0: quotient 0, remainder 0 (decided here where fullsnes's notes conflict).
Cumulative sum: each product added to a signed 40-bit total. Results are ready at once (decided here: fullsnes gives
5 / 6 cycles; a read inside them is not modelled). **The bit reader:** `VBD` `$2258` bits 0–3 the length (0 = 16),
bit 7 auto-increment; `VDA` `$2259–$225B` the ROM address (the SA-1's view; writing `$225B` loads); `VDP`
`$230C–$230D` 16 bits from the current bit; fixed mode advances by the length when `VBD` is written, auto mode when
`$230D` is read (fullsnes; it marks this unverified).

- [x] **Step 1: Failing tests** (`test_snes_sa1_math.c`): `snes_sa1_multiply` (signed edges: $8000 × $8000, $7FFF ×
  $8000, −1 × −1), `snes_sa1_divide` (signed dividend, unsigned divisor, by 0), `snes_sa1_sum` (1,000 products against
  a 64-bit reference truncated to 40 bits; `OF` set exactly when the reference leaves 40 bits), `snes_sa1_math_modes`
  (a mode change clears or keeps the sum as fullsnes says), `snes_sa1_bits_fixed` (a 96-bit pattern in ROM read in
  lengths 1–16), `snes_sa1_bits_auto`, `snes_sa1_bits_edges` (Review Focus 2: `VDA` = `$FFFFFF` with a 1 MiB ROM:
  reads by the SA-1's map, no sanitizer report).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: the SA-1's maths unit and variable-length bit reader`.

### Task 10: The SA-1 — DMA and both character conversions

**Files:** create `core_snes/src/sa1_dma.c`, `tests/unit/test_snes_sa1_dma.c`; modify `sa1_io.c`, `sa1.c`, `dma.c`
(the CPU's DMA reading the conversion), `snes_internal.h`.

**Interfaces — produces** (fullsnes "SA-1 DMA", "SA-1 Character Conversion"): `DCNT` `$2230` (bits 0–1 source: ROM,
BW-RAM, I-RAM; bit 2 destination: I-RAM, BW-RAM; bit 4 conversion type; bit 5 conversion on; bit 7 enable), `CDMA`
`$2231` (bits 0–1 depth 8 / 4 / 2 bpp, bits 2–4 characters a line 1–32, bit 7 ends type 1), `SDA` `$2232–$2234`, `DDA`
`$2235–$2237` (writing `$2236` starts a transfer to I-RAM, `$2237` one to BW-RAM), `DTC` `$2238–$2239`.
- **Normal DMA:** `DTC` bytes from source to destination (I-RAM addresses wrap at 2 KiB); 2 master clocks a byte ROM
  → I-RAM, 4 the others (fullsnes); the SA-1 CPU waits while it runs (decided here); the end sets `CFR` bit 5. `DTC` = 0
  moves nothing (decided here).
- **Type 1** (the CPU's DMA reads converted tiles): with conversion on and type 1, the SA-1 raises `SFR` bit 5 when
  ready; the CPU's DMA then reads the BW-RAM area at `SDA` and gets the bitmap there (`CDMA`'s depth, characters × 8
  pixels a line) as SNES planar tiles, a row of characters at a time through an I-RAM buffer at `DDA`, until `CDMA`
  bit 7 ends it. The byte for each address follows the SNES tile format (SNESdev wiki, "Tiles"), which the tests
  compute.
- **Type 2:** the SA-1 writes 8 pixels into `BRF` `$2240–$2247` (then `$2248–$224F`): each group of 8 becomes one
  tile row at `DDA` in I-RAM in the depth `CDMA` gives, rows advancing through the tile and the tiles one after
  another (fullsnes).

- [x] **Step 1: Failing tests** (`test_snes_sa1_dma.c`): `snes_sa1_dma_normal` (each source and destination, the
  clocks, the end IRQ), `snes_sa1_conv_type1` (bitmaps of 2 / 4 / 8 bpp and widths 1, 8 and 32 characters: the CPU's
  DMA to VRAM gives tiles equal to the planar reference), `snes_sa1_conv_type2` (each depth, two tiles), `snes_sa1_dma_edges`
  (Review Focus 2: `DTC` = 0 and 65,535, a destination crossing I-RAM's end, width 32 in 8 bpp: no sanitizer report),
  `snes_sa1_dma_vs_cpu` (Review Focus 4: the CPU's DMA reads BW-RAM while the SA-1 writes it: two runs, the same
  bytes).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: the SA-1's DMA and both character conversions`.

### Task 11: The SA-1 — states, rewind, the save file, cheats and the memory view

**Files:** modify `state.c` (the `SA1 ` chunk), `sa1.c` (`snes_sa1_state_ok`), `cheats.c`, `ra_view.c`; create
`tests/unit/test_snes_sa1_state.c`; modify `tests/unit/test_snes_ra.c`.

**Interfaces — produces:** the chunk `SA1 ` (all of `snes_sa1_t`: the CPU's registers, I-RAM, the registers, timer,
maths, bit reader, DMA, the clock), present only on an SA-1 cartridge; BW-RAM is the `SRAM` chunk (up to 256 KiB).
`snes_sa1_state_ok` checks the 65816 as 21a's `cpu_ok` does, every bool, the maths mode ≤ 2, the bit position ≤ 15,
the timer's counters in range, the DMA's counters and its phase, the clock within one frame behind the machine's and
never ahead. The page table is rebuilt after a load (`snes_sa1_map`), never taken from the file. **Save:** BW-RAM with a
battery (chip $32 / $35; $34 none, decided here from fullsnes's chip byte rule), up to 256 KiB, forgiving.
**Cheats** (as Task 6, decided here): a Pro Action Replay or raw code in BW-RAM (`$40–$4F`, the `$6000–$7FFF` window)
or I-RAM (`$00–$3F:$3000–$37FF`) is written every frame, so both CPUs read it; a ROM code patches the reads of both
CPUs (the SA-1's page table is marked as the CPU's is). **The memory view:** `0x0A0000–0x0A07FF` I-RAM (rcheevos'
console 3), `0x020000–` BW-RAM as the cartridge RAM.

- [x] **Step 1: Failing tests** (`test_snes_sa1_state.c`): `snes_sa1_state_round_trip` (saved with both CPUs running,
  the SA-1 mid-DMA and mid-conversion, the timer counting: load, save again: the same bytes; 30 frames: the same
  hashes), `snes_sa1_state_refuses` (Review Focus 3), `snes_sa1_state_bad_values_safe` (Review Focus 3: each field at
  its largest), `snes_sa1_rewind`, `snes_sa1_save_file` (chips $32 / $35 with RAM bytes 5 and 8 → 32 KiB / 256 KiB;
  $34 → 0; save files of 0, 1, 255 KiB, 256 KiB + 1 bytes forgiving), `snes_sa1_cheats` (a raw code at `$40:0100` seen
  by the SA-1; one at `$00:3010` by both; a Game Genie code on ROM changes both CPUs' reads); in `test_snes_ra.c`,
  `snes_ra_peek_map` gains I-RAM at `0x0A0000` on an SA-1 cartridge and still nothing there on a plain one.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: SA-1 states, rewind, save, cheats and its memory view`.

### Task 12: Our own SA-1 ROM; the speed test

**Files:** modify `tools/build_snes_test_roms.py` (+ `tests/own_roms/snes_sa1.sfc`), `tests/expected_frames.json`
(`own_snes_sa1`), `tests/snes_tests.json` (the speed test), `tests/bench/scenes.txt` (`snes_sa1`, `snes_sa1_busy`).

- [x] **Step 1: Our own ROM** `snes_sa1.sfc`: 1 MiB LoROM, map $23, chip $35, RAM byte 5 (32 KiB BW-RAM, battery). The
  CPU starts the SA-1 and shows a row of checks as sprites, green or red, as `snes_dsp1.sfc` does: (1) a message and
  an IRQ each way; (2) a bank switch (`CXB` = 4, a marker read by both CPUs); (3) a normal DMA ROM → I-RAM and a
  checksum of it; (4) the maths unit — a multiply, a divide, a 16-product sum — against values the builder works out;
  (5) the bit reader over a known pattern; (6) the timer's IRQ counted for 60 frames (60 × lines ± 1); (7) BW-RAM write
  protection refusing one write. Below them, a picture the SA-1 renders every frame into a BW-RAM bitmap and the CPU's
  DMA reads through character conversion type 1 (a rotating pattern), and one tile made by type 2. The battery
  BW-RAM keeps a boot counter. **The busy scene** (`snes_sa1_busy`: `A` held, decided here) has the SA-1 render and
  convert without waiting, every clock of every frame; the bench report says it is not a game.
- [x] **Step 2:** Run it and look: every check green, the picture turning smoothly, the tile right, the counter carried
  over a save and reload. Anything red is a bug in the chip (test-first) or in our ROM (fix the builder). Lock
  `own_snes_sa1` (picture and sound; its `state_` / `rewind_` CTests prove exact replay with both CPUs running).
- [x] **Step 3: The speed test** (skip with a note when Task 1 Step 1 had no OK): add `speed_test_v51.sfc` to
  `tests/snes_tests.json`, run it through its test pages with a `keys` script worked out from its screens, and read
  each row against its README's table. Rows within 8 % of the table count as right; the README's note 1 row (WRAM /
  ROM, our 10.74 MHz against its 10.06) and the HDMA-from-ROM row (not modelled) are recorded with the reason. Lock it
  as `hash` once read.
- [x] **Step 4:** Add both bench scenes with their hashes; `bash tools/dev.sh bench --runs 3` → record their fps
  against §5.10 (floor ≈ 700, aim ≈ 1,080).
- [x] **Step 5:** Commit `snes: our own SA-1 test ROM; the SA-1 speed test`.

### Task 13: The user's games, the bench on mains, the exit checks, the whole-branch review

**Files:** the gitignored `tests/games/games.local.txt` and `tests/bench/scenes.local.txt`; docs; any fix the checks
need (test-first).

- [ ] **Step 1: The user's games** (spec §2, §10.2): `ls "$GBA_GAMES"` (default `~/Downloads`) for `.sfc` / `.smc` /
  zips; use only games there (the folder the user agreed to; nothing found elsewhere on the PC). For each Super FX and
  SA-1 game (and any plain, DSP-1 or European one that has come since 21a): an entry in `games.local.txt` (names
  "game H", "game I" … in PROGRESS.md; real names only in that file), a button script past its title screen into play,
  one battery game through a save and a reload, a scene in `scenes.local.txt`. Contact sheets and sound by eye and
  `tools/wav_probe.py`; fixed test-first where wrong; locked with `games --lock`. **A missing game blocks nothing**
  (spec §2): PROGRESS.md names each cartridge type no real game has proven, for the user's decision before the release.
- [ ] **Step 2: The bench:** on mains power (Task 1 Step 0's check), with the phone emulator off,
  `bash tools/dev.sh bench --runs 3 --check` → ok. Record every scene against Task 1's baseline (every core within
  97 %; 21a's open comparison closed if Task 1 ran on battery) and the four chip scenes and any user game against
  §5.10's table.
- [ ] **Step 3: Exit checks:** `bash tools/dev.sh test` (all, the slow ones included), `bash tools/dev.sh unit` (no
  `runtime error`), `games --check`, `bash tools/dev.sh apk`, `python tools/public_scan.py --history` clean.
- [ ] **Step 4: The whole-branch review:** a fresh reviewer (an `Agent` with no context of this work) runs
  `ponytail-review` on the whole 21b diff (`git diff <Task 1's parent>..HEAD -- core_snes tools tests`) against this
  plan's Review Focus and the spec's §5.8, §5.9, §10.2. Every Critical or Important finding is fixed test-first in this
  task; minors are fixed or recorded with a reason.
- [ ] **Step 5: §10.2, point by point** in PROGRESS.md: unit tests for every opcode and unit of both chips;
  PeterLemon's GSU programs; our own ROMs (Super FX plotting in each depth; SA-1 messages, DMA conversions,
  arithmetic, bit reader, timer) locked; the user's Super FX and SA-1 games as far as they came; states and rewind
  exact with both chips running; bench scenes for both against §5.10; 21a's results unchanged.
- [ ] **Step 6: Documents:** PROGRESS.md (21b done; the test-ROM results by group; the speed numbers; the cartridge
  types proven by a real game; Next = 21c's plan if phone B is connected (`adb devices`), else 21d's plan — spec §3),
  this plan's boxes, the spec's status line and §10.2's result, `CLAUDE.md`'s key files, the parent spec's §10 row 21,
  `docs/BUILDING.md` if the layout lines name `core_snes/`'s files. README unchanged (the app cannot play these games
  until 21d).
- [ ] **Step 7:** Commit `milestone 21b done: Super FX and SA-1 in the SNES core on the PC`. Stay on `milestone-21`.

## Self-review notes

- **Spec coverage.** §5.8: the GSU as a third interpreter (Tasks 2–5), all opcodes with prefixes (2–3), the 512-byte
  cache (4), the pixel cache and PLOT in every depth and height (5), the ROM and RAM buffers (3, timed in 4), the bus
  ownership bits (2), both clock speeds (4), the stop interrupt (2), both generations (1, 4), its RAM saved with a
  battery (6). §5.9: the second 65816 from the same template (7), ROM bank switching (7), 2 KiB I-RAM (7), BW-RAM with
  its bitmap view and write protection (8, 11), messages and interrupts with replaceable vectors (7, 8), DMA with both
  character conversions (10), the maths unit (9), the bit reader (9), the timer (8), the waiting approximated (7, checked
  in 12). §5.6: the RAM sizes (1), the save up to 256 KiB (11). §5.10: states and rewind (6, 11), the bench against the
  table (6, 12, 13). §10.2: unit tests (every task), PeterLemon's GSU tests (3–5), our own ROMs (6, 12), the user's games
  (13), exact replay with the chips running (6, 11, the `state_` / `rewind_` fingerprints), bench scenes and busy scenes
  (6, 12), 21a unchanged (1's guards, every task's checks). §7.1 / §7.2's core side (cheats, the I-RAM view) are in
  Tasks 6 and 11; the app's side is 21d's.
- **Decided here (spec §12 and the sources' silences):** the second generation's map for both; ownership only while
  `GO`; open bus for owned RAM; the GSU's timing from fullsnes's 3 / 5 figures; the multiply pairs as fast / slow;
  `STOP` keeping the cache; depth 2 as 4 bpp; the first generation's `STOP` hang not modelled; the SA-1's waiting model
  and the "CPU is on" rule; banks `$60–$6F` for the bitmap view; `BWPA` for both sides; the linear timer; maths ready at
  once and divide by 0; the SA-1 waiting during its DMA; `DTC` = 0; cheats on chip RAM as frame writes, the GSU's ROM
  reads unpatched; the chips clocked from the console's master clock; the busy scenes' key.
- **Open from 21a, carried here:** the bench on mains power (Task 1 Step 0, again Task 13 Step 2); no real game has
  proven HiROM, ExLoROM, ExHiROM, DSP-1, battery RAM or European cartridges (Task 13 Step 1 adds any that came); the
  user's own SNES games are not in `~/Downloads` (only games there are used).
- **Not in 21b:** the app (21d), speed work (21c), the other chips (spec §4), mid-line exactness (spec §9).
