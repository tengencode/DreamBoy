# Milestone 19a — The NES Core on the PC — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task
> (inline, one task per new session — `CLAUDE.md`; never subagent-driven). Steps use checkbox (`- [ ]`) syntax for
> tracking.

**Goal:** A third emulator core, `nescore`, that plays NES games on the PC at US / Japanese (60.0988 Hz) and
European (50.0070 Hz) speed, proven by public test ROMs, behind the machine layer the PC tools already use — with
nothing changed for GBA, Game Boy and Game Boy Color.

**Architecture:** `core_nes/` is a plain-C library beside `core/` and `core_gb/` with a `nes_*` API shaped like
`gb_*`. The 6502 steps by CPU cycle: every memory access first advances the picture chip 3 dots (PAL: 16 dots every
5 cycles), the sound chip one cycle and the cartridge's counters (`nes_tick`). The picture chip works dot by dot (real
fetches, so MMC3 sees real A12 rises). No event scheduler. `machine/` learns `MACHINE_NES` and one new call,
`machine_fps`.

**Tech Stack:** C11 (clang, llvm-mingw on the PC), CMake + Ninja via `bash tools/dev.sh`, the in-house unit harness
(`tests/unit/test.h`), CTest, Python 3 for the fetch / check / palette / ROM-building scripts.

**Spec:** `docs/superpowers/specs/2026-12-10-milestone-19-nes-design.md` (§5, §10.1, §11, §12). Read it with this.
Model: the 17a plan `docs/superpowers/plans/2026-11-12-milestone-17a-gb-core.md` and `core_gb/`.

## Global Constraints

- Test-first; one commit per task; commit messages end with the Co-Authored-By trailer the session's attribution
  names.
- Invoke the `ponytail` skill before writing code; `ponytail-review` on each finished task's diff.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, status table, Next), check no document
  is stale; reply with the caveman skill. When a task is done and committed, start the next task in its own new
  session (`CLAUDE.md`).
- Public-safe: no commercial game titles or personal details in tracked files or commit messages; the user's NES
  games are "game E", "game F", "game G" and appear by name only in the gitignored `tests/games/games.local.txt` and
  `tests/bench/scenes.local.txt`; test data uses made-up names. `python tools/public_scan.py` says `clean` before
  each commit.
- No ROMs committed except our own hand-built test ROMs (`tools/build_nes_test_roms.py`). Downloads only through
  `tools/fetch_test_roms.py`, pinned by SHA-256 (download twice, compare, then pin — as for the Game Boy ROMs). The
  user OK'd every 19a download on 2026-12-10: no stop for them.
- The core is written from public hardware documentation (the NESdev wiki, the test ROMs' own notes), not from other
  emulators' code. The palette is computed by our own script.
- `core_nes/` depends only on libc (+ `core_common/`); no OS, threads or files; heap only at create / load / rewind
  setup; never crashes or reads out of bounds on anything a game or a broken file does (the sanitizer build is the
  judge: `bash tools/dev.sh unit` runs it).
- Picture 256×224 BGR555 (the NES's 256×240 with the top and bottom 8 lines cut, both timings); sound stereo int16 at
  32,768 Hz (the mono signal on both sides); NTSC CPU 1,789,773 Hz and 29,780.5 cycles a frame → 60.0988 Hz; PAL
  1,662,607 Hz and 33,247.5 cycles → 50.0070 Hz.
- Mappers 0, 1, 2, 3, 4, 7, 11, 30, 34, 66, 71; anything else is `NES_ERR_UNSUPPORTED_CART`
  (`MACHINE_ERR_UNSUPPORTED`).
- **The other consoles must not change:** `bash tools/dev.sh test` keeps every existing test passing (unit 663,
  CTest 282 on 2026-12-10), `bash tools/dev.sh games --check` 36/36, `bash tools/dev.sh bench --check` ok, GBA PC
  speed within the 97 % floors in PROGRESS.md Notes (measure again before a miss counts). The GBA and Game Boy state
  formats do not change by one byte.
- `machine_kind_t` gets `MACHINE_NES` **at the end** (the numbers the app already uses stay).
- Build and test only through `bash tools/dev.sh <configure|build|unit|test|run|bench|games|view>`. The unit filter is
  a substring: `bash tools/dev.sh unit nes_` runs the NES tests (and the few old ones whose names contain `nes_`).
- Branch `milestone-19` (Task 1 creates it from `main`); 19a ends on it, unmerged — 19b continues there and merges
  into `main` with 1.5.0.

## Review Focus

1. **A file that lies about itself** (PRG / CHR sizes in the header larger than the file, a NES 2.0 exponent size of
   gigabytes, the trainer bit on a file with no room for it, a 16-byte file, junk in bytes 12–15): loads or is
   refused without reading or writing outside a buffer — Task 1 `nes_load_header_lies`.
2. **Bank numbers beyond the ROM** (bank 255 selected on a 32 KiB game, MMC1's 512 KiB bit on a 128 KiB game, MMC3
   CHR bank 0xFF with 8 KiB of CHR-RAM, mapper 30's CHR-RAM bank 3 with 8 KiB): wraps to the ROM's size, never out of
   bounds — Task 9 `nes_mapper_banks_wrap`, Task 10 `nes_mmc3_banks_wrap`.
3. **A save state or save file from somewhere else** (another ROM, the other TV system, truncated, every bank / PPU
   address / OAM index / DMC address / buffer position at 0xFFFF; a save of 0, 1 or 3× the RAM's bytes): refused with
   the machine unchanged, or made safe — Task 12.
4. **A game that never lets go** (rendering off for 100 frames; NMI never switched on; the CPU jammed by a KIL
   opcode; an IRQ that is never acknowledged): `nes_run_frame` still returns once a frame with the frame's cycles,
   and sound keeps coming — Task 2 `nes_cpu_jam_frame_returns`, Task 4 `nes_ppu_rendering_off_frames`.
5. **A file name that only looks European** ("Europe Quest (USA).nes", "(USA, Europe)", "[!]", lower-case tags, no
   tags, a NULL name): only a bracketed region tag counts, and a group that also names the US, Japan or the World
   stays NTSC — Task 1 `nes_timing_from_name`.

## File map

| Path | Holds |
|---|---|
| `core_nes/CMakeLists.txt` | target `nescore` (static), `-Wall -Wextra -Wno-unused-parameter`, IPO in Release (as `gbcore`) |
| `core_nes/include/nes.h`, `nes_debug.h` | the public API; the test / tool API |
| `core_nes/src/nes_internal.h` | `struct nes` and every component struct; the region table (NTSC / PAL numbers in one row each) |
| `core_nes/src/nes.c` | create / load / reset / run_frame / keys / info, `nes_tick` |
| `core_nes/src/cart.c` | header reader, timing from the header and the name, PRG / CHR / RAM buffers, the save file |
| `core_nes/src/mappers.c` | the chips: one `switch` on the mapper number for writes, banks kept as pointers / offsets |
| `core_nes/src/cpu.c` | the 6502 interpreter, interrupts, OAM DMA |
| `core_nes/src/bus.c` | the CPU memory map, controller ports |
| `core_nes/src/ppu.c` | registers, dot timing, VBlank / NMI, scroll registers, background and sprite pipelines |
| `core_nes/src/palette.c` | the 512-entry BGR555 table, written by `tools/gen_nes_palette.py` (do not edit by hand) |
| `core_nes/src/apu.c` | the five channels, frame counter, DMC DMA, mixer, filters, the 32,768 Hz box average |
| `core_nes/src/state.c` | save states, rewind glue |
| `core_nes/src/cheats.c`, `ra_view.c` | Game Genie and raw codes; the RetroAchievements memory view |
| `core_nes/src/nes_debug.c` | `nes_debug_*` |
| `tests/unit/test_nes_*.c`, `nestestutil.c/.h` | unit tests (the existing `unit_tests` executable links `nescore`) |
| `tests/nes_tests.json` | the NES test-ROM list for CTest (name, rom, mode, expectation, tv) |
| `tools/gen_nes_palette.py` | the palette from the NTSC signal (`--check` compares with `palette.c`) |
| `tools/build_nes_test_roms.py` | our own NES test ROMs from bytes → `tests/own_roms/nes_demo.nes` |

## The public API (`core_nes/include/nes.h`) — fixed here, built up task by task

```c
typedef struct nes nes_t;
typedef enum { NES_OK = 0, NES_ERR_ROM, NES_ERR_UNSUPPORTED_CART, NES_ERR_NOMEM, NES_ERR_STATE, NES_ERR_CHEAT } nes_err_t;
enum { NES_KEY_A = 1 << 0, NES_KEY_B = 1 << 1, NES_KEY_SELECT = 1 << 2, NES_KEY_START = 1 << 3,
       NES_KEY_RIGHT = 1 << 4, NES_KEY_LEFT = 1 << 5, NES_KEY_UP = 1 << 6, NES_KEY_DOWN = 1 << 7 }; /* = GB_KEY_* */
typedef enum { NES_NTSC = 0, NES_PAL = 1 } nes_timing_t;
#define NES_WIDTH 256
#define NES_HEIGHT 224
#define NES_AUDIO_RATE 32768
#define NES_NTSC_CPU_HZ 1789773
#define NES_PAL_CPU_HZ 1662607
#define NES_RAM_SIZE 0x800

nes_t *nes_create(void);
void nes_destroy(nes_t *n);
/* The TV system for the next nes_load_rom / nes_reset (kept across both; NTSC until set). */
void nes_set_timing(nes_t *n, nes_timing_t t);
nes_timing_t nes_timing(const nes_t *n);
double nes_fps(const nes_t *n); /* CPU clock / cycles a frame: 60.0988... or 50.0070... */
/* Spec §5.6: the NES 2.0 timing field (multi-region and Dendy → NTSC); else the name's bracketed region tags; else
 * NTSC. name may be NULL; rom may be any bytes. */
nes_timing_t nes_timing_auto(const uint8_t *rom, size_t size, const char *name);
nes_err_t nes_load_rom(nes_t *n, const uint8_t *rom, size_t size); /* copies; powers on */
void nes_reset(nes_t *n);                       /* power off and on (the app's Restart) */
void nes_run_frame(nes_t *n);                   /* one frame of the chosen timing (see Task 4) */
void nes_set_keys(nes_t *n, uint8_t pressed);   /* player 1, NES_KEY_* */
const uint16_t *nes_framebuffer(const nes_t *n); /* 256x224 BGR555 */
size_t nes_audio_read(nes_t *n, int16_t *out, size_t max_frames);
uint32_t nes_rom_crc32(const nes_t *n);         /* of the whole file, header included (spec §5.5) */
const uint8_t *nes_ram(const nes_t *n);         /* the 2 KiB work RAM */

size_t nes_save_size(const nes_t *n);           /* 0: no battery; else all PRG-RAM (8 KiB usually) */
size_t nes_save_write(const nes_t *n, uint8_t *buf, size_t cap);
void nes_save_read(nes_t *n, const uint8_t *data, size_t size); /* forgiving: what fits, the rest 0 */
int nes_save_dirty(nes_t *n);

typedef enum { NES_CHEAT_AUTO, NES_CHEAT_GAME_GENIE, NES_CHEAT_RAW } nes_cheat_type_t;
nes_cheat_type_t nes_cheat_check(const char *text, nes_cheat_type_t type, int *bad_line);
nes_err_t nes_cheats_set(nes_t *n, const char *const *texts, const nes_cheat_type_t *types, size_t count);
uint32_t nes_ra_peek(const nes_t *n, uint32_t address, uint8_t *buffer, uint32_t count);

size_t nes_state_size(const nes_t *n);
size_t nes_state_save(const nes_t *n, void *buf, size_t cap);
nes_err_t nes_state_load(nes_t *n, const void *buf, size_t len);
nes_err_t nes_rewind_configure(nes_t *n, size_t budget_bytes, int interval_frames);
int nes_rewind_step_back(nes_t *n);
```

`nes_debug.h`: `enum { NES_REG_A, NES_REG_X, NES_REG_Y, NES_REG_P, NES_REG_S, NES_REG_PC };`
`uint16_t nes_debug_reg(const nes_t*, int)`, `void nes_debug_set_reg(nes_t*, int, uint16_t)`,
`uint8_t nes_debug_peek(const nes_t*, uint16_t addr)` (CPU space, no side effects; $2000–$401F read 0),
`uint8_t nes_debug_ppu_peek(const nes_t*, uint16_t addr)` (PPU space $0000–$3FFF, palette mirrors resolved),
`const uint8_t *nes_debug_oam(const nes_t*)` (256 bytes), `void nes_debug_step(nes_t*)` (one instruction, one
interrupt entry, or one cycle of a jammed CPU), `uint64_t nes_debug_cycles(const nes_t*)` (CPU cycles since power-on:
7 once the reset sequence ran), `void nes_debug_ppu_pos(const nes_t*, int *line, int *dot)` (line 0–239 visible,
241 VBlank start, 261 / PAL 311 the pre-render line), `uint64_t nes_debug_frames(const nes_t*)` (PPU frames
finished), `void nes_debug_press_reset(nes_t*)` (the console's reset button: CPU reset sequence, APU and PPU as the
NESdev wiki's "CPU power up state" page says for reset).

Machine layer additions (`machine.h`):

```c
typedef enum { MACHINE_NONE = 0, MACHINE_GBA, MACHINE_GB, MACHINE_GBC, MACHINE_NES } machine_kind_t;
struct nes;
struct nes *machine_nes(machine_t *m); /* NULL unless an NES machine */
double machine_fps(const machine_t *m); /* GBA / GB / GBC 59.7275 (16,777,216 / 280,896); NES nes_fps() */
```

`machine_detect`: the `NES\x1A` magic at offset 0 → `MACHINE_NES` (checked first); `.nes` (any case) as the name
tie-breaker. `machine_width` / `height` 256 / 224; `machine_title` `""`; `machine_set_keys` passes the low 8 bits;
rumble, tilt, look and clock calls do nothing / answer 0 for NES; `machine_cheat_check(MACHINE_NES, …)` →
`nes_cheat_check`. The timing is chosen by the caller: `nes_set_timing(machine_nes(m), nes_timing_auto(rom, size,
name))` before `machine_load_rom` (the tools do this; the app in 19b with the per-game override).

---

### Task 1: The library skeleton, the cartridge header, NROM, the TV system

**Files:** create `core_nes/CMakeLists.txt`, `core_nes/include/nes.h`, `core_nes/include/nes_debug.h`,
`core_nes/src/nes_internal.h`, `core_nes/src/nes.c`, `core_nes/src/cart.c`, `tests/unit/nestestutil.c/.h`,
`tests/unit/test_nes_cart_header.c`, `test_nes_timing.c`; modify root `CMakeLists.txt` (`add_subdirectory(core_nes)`
after `core_gb`, also in the `GBA_BENCH_ONLY` branch's reach — it is above the branch), `tests/unit/CMakeLists.txt`
(link `nescore`, include `core_nes/src`), `platform/android/CMakeLists.txt` (`add_subdirectory` of `core_nes`, so the
APK still builds once `machine` links it in Task 3).

**Interfaces — produces:** `nes_create`, `nes_destroy`, `nes_load_rom`, `nes_rom_crc32`, `nes_set_timing`,
`nes_timing`, `nes_fps`, `nes_timing_auto`; internal `cart_info_t` (mapper, submapper, prg_size, chr_size, chr_ram
size, prg_ram size, nvram size, mirroring `MIRROR_H / V / SINGLE0 / SINGLE1 / FOUR`, battery, trainer, nes2, timing
field); test helper `uint8_t *nestu_rom(size_t prg_kib, size_t chr_kib, int mapper, uint8_t flags6, size_t *size)`
(a zeroed iNES file: header right, each 8 KiB PRG / 1 KiB CHR bank's first byte = its bank number, reset vector
$8000; caller frees).

- [x] **Step 0:** `git checkout main && git pull --ff-only` (nothing to pull is fine) and
  `git checkout -b milestone-19`.
- [x] **Step 1: Failing tests** (`test_nes_cart_header.c`)
  - `nes_load_nrom`: `nestu_rom(32, 8, 0, 0, &len)` → `NES_OK`; `nestu_rom(16, 8, 0, 1, &len)` (vertical) → `NES_OK`.
  - `nes_load_rejects`: size 0, 15, 16 (header only), a wrong magic, PRG count 0 → `NES_ERR_ROM`; mapper 5, 9, 24,
    69, 85 → `NES_ERR_UNSUPPORTED_CART`; each of 0, 1, 2, 3, 4, 7, 11, 30, 34, 66, 71 → `NES_OK`.
  - `nes_load_nes2_fields`: a NES 2.0 header (byte 7 bits 2–3 = 2) with mapper bits 8–11 in byte 8 (mapper 256+ →
    unsupported), submapper in byte 8's high nibble, PRG-RAM / NVRAM shift counts (byte 10: 64 << n, 0 = none),
    CHR-RAM size (byte 11), the exponent-multiplier size form (byte 9 nibble 0xF) read right.
  - `nes_load_chr_ram`: CHR count 0 → 8 KiB CHR-RAM (iNES) or byte 11's size (NES 2.0); PRG-RAM 8 KiB when the header
    says nothing.
  - `nes_load_trainer`: flag 6 bit 2 → the 512 bytes after the header appear at $7000 (`nes_debug_peek`) and PRG
    starts 512 bytes later.
  - `nes_load_diskdude_junk`: an iNES header with non-zero bytes 12–15 and junk in byte 7's high nibble → that nibble
    is ignored (mapper = byte 6's nibble).
  - `nes_load_header_lies` (Review Focus 1): PRG count 255 on a 48 KiB file; NES 2.0 exponent size 2^63; trainer bit
    on a 528-byte file; a PRG size not a power of two (24 KiB) → `NES_ERR_ROM` or `NES_OK` with banks that wrap — no
    sanitizer error either way. Files over 16 MiB → `NES_ERR_ROM`.
  - `nes_crc_is_whole_file`: `nes_rom_crc32` equals a bitwise CRC-32 of all the file's bytes, header included.
  - `nes_nrom_map`: NROM-128 mirrors $8000–$BFFF at $C000; NROM-256 flat; PRG-RAM at $6000–$7FFF reads back.
- [x] **Step 2: Failing tests** (`test_nes_timing.c`)
  - `nes_timing_nes2`: NES 2.0 byte 12 = 0 → NTSC, 1 → PAL, 2 (multi-region) → NTSC, 3 (Dendy) → NTSC; the
    header wins over the name.
  - `nes_timing_from_name` (Review Focus 5) — the pinned list, case-insensitive, only inside `(…)` or `[…]`, groups
    split on commas: PAL for `(Europe)`, `(E)`, `(PAL)`, `(Australia)`, `(A)`, `(Germany)`, `(G)`, `(France)`, `(F)`,
    `(Spain)`, `(S)`, `(Italy)`, `(I)`, `(Sweden)`, `(Sw)`, `(Netherlands)`, `(Scandinavia)`, `(UK)`, `(Europe, Australia)`,
    `(Fr, De)` style language-only groups ignored; NTSC for `(USA)`, `(Japan)`, `(World)`, `(U)`, `(J)`, `(JU)`,
    `(UE)`, `(USA, Europe)`, `Europe Quest (USA)`, `Game [!]`, no tags, `NULL`.
  - `nes_fps_values`: NTSC `nes_fps` within 0.0001 of 1789773 / 29780.5; PAL of 1662607 / 33247.5.
- [x] **Step 3:** `bash tools/dev.sh unit nes_` → fails to build (no `nes.h`).
- [x] **Step 4: Implement.** PRG and CHR kept as given (not padded); every bank access masks with a mask built from
  the next power of two and wraps with `%` where the size is not a power of two. The region table in
  `nes_internal.h` (`cpu_hz`, `cycles_per_frame_x2`, `lines`, `dots_per_cycle_x5` = 15 / 16, …) has both rows from
  now on; later tasks only read it. Power-on memory: all zero (decided here; stable tests).
- [x] **Step 5:** `bash tools/dev.sh unit nes_` → pass; `bash tools/dev.sh unit` → the old tests still pass.
- [x] **Step 6:** Commit `nes: the core's skeleton, the cartridge header and the TV system`.

### Task 2: The CPU

**Files:** create `core_nes/src/cpu.c`, `core_nes/src/bus.c`, `core_nes/src/nes_debug.c`,
`tests/unit/test_nes_cpu.c`, `test_nes_cpu_alu.c`, `test_nes_cpu_irq.c`; modify `nes.c`, `nes_internal.h`,
`nestestutil.c/.h`.

**Interfaces — produces:** `nes_reset`, `nes_run_frame` (this task: until the frame's CPU cycles are used, from the
region table, the half cycle carried), `nes_debug_*` (all but the PPU ones); internal `void nes_tick(nes_t*)` (one
CPU cycle: called before every bus access and every internal cycle; here it only counts),
`uint8_t nes_bus_read(nes_t*, uint16_t)`, `void nes_bus_write(nes_t*, uint16_t, uint8_t)` (with the tick),
`nes_bus_peek` (without), `void nes_cpu_set_nmi(nes_t*, int level)`, `void nes_cpu_set_irq(nes_t*, int source_bit,
int level)` (IRQ is the OR of sources: frame counter, DMC, mapper). Memory in this task: RAM $0000–$07FF mirrored to
$1FFF, the cartridge ($4020–$FFFF through `cart.c`), open bus = the last value on the data bus. Test helper
`nes_t *nestu_boot(const uint8_t *code, size_t n)` (NROM-256 with `code` at $8000, reset vector $8000, NMI vector
$9000 and IRQ vector $9100 pointing at `RTI`, powered on).

- [x] **Step 1: Failing tests** — each runs opcodes with `nestu_boot` + `nes_debug_step`, checking registers and
  `nes_debug_cycles`:
  - `nes_cpu_power_on`: after power-on PC = reset vector, S = $FD, P reads $24 (I set, bit 5 set; B is no real
    flag), 7 cycles.
  - `nes_cpu_loads_stores`: every addressing mode of LDA / LDX / LDY / STA / STX / STY, zero-page wrap (`LDA $FF,X`
    stays in page 0), `(zp,X)` and `(zp),Y` pointer wrap at $FF, `JMP ($xxFF)` page bug.
  - `nes_cpu_alu_flags`: table-driven ADC / SBC (binary only: the D flag is kept but does nothing), AND / ORA / EOR,
    CMP / CPX / CPY, INC / DEC, ASL / LSR / ROL / ROR, BIT — exact N V Z C for boundary values (0x7F+1, 0x80−1, 0xFF+1,
    carry-in).
  - `nes_cpu_cycles_table`: every official opcode's cycles against a 256-entry table in the test, plus the +1 for a
    page cross on reads (not on writes / read-modify-writes) and branches +1 taken / +2 taken across a page.
  - `nes_cpu_unofficial`: the stable ones `instr_test-v5` checks — LAX, SAX, DCP, ISC, SLO, RLA, SRE, RRA, ANC, ALR,
    ARR, AXS (SBX), the NOP family (1, 2, 3 bytes; with their reads), SBC $EB — results, flags and cycles.
  - `nes_cpu_dummy_accesses`: read-modify-write instructions write the old value then the new (a counter in a test
    write hook sees two writes); indexed reads across a page do the dummy read at the wrong address first.
  - `nes_cpu_irq_nmi`: IRQ with I clear → 7 cycles, pushes P with B clear, vector $FFFE; NMI on a rising edge, vector
    $FFFA; interrupts polled before the last cycle of an instruction; CLI / SEI / PLP change I after the next poll
    (one instruction late); RTI changes it at once; a taken branch without page cross does not poll on its last
    cycle; an NMI during BRK's first cycles takes BRK's pushes with the NMI vector (hijack).
  - `nes_cpu_jam_frame_returns` (Review Focus 4): opcode $02 (KIL) → the CPU stops for good, `nes_run_frame` still
    returns three times with cycles advanced by the frames' cycles (29,780 or 29,781 each).
- [x] **Step 2:** run → fail.
- [x] **Step 3: Implement** a `switch` interpreter over the opcode (ponytail: no table generator), the addressing
  modes as small inline helpers so each access ticks exactly once, as the NESdev wiki's "6502 cycle times" tables
  list.
- [x] **Step 4:** `bash tools/dev.sh unit nes_` → pass.
- [x] **Step 5:** Commit `nes: the 6502 CPU`.

### Task 3: The machine layer, the test runner, nestest

**Files:** modify `machine/machine.h`, `machine/machine.c`, `machine/CMakeLists.txt` (link `nescore`),
`tests/unit/test_machine.c`, `tools/testrunner/main.c`, `tools/fetch_test_roms.py`, root `CMakeLists.txt` (read
`tests/nes_tests.json` into CTest `nes_<name>`); create `tests/nes_tests.json`.

**Interfaces — produces:** the machine additions above (`MACHINE_NES`, `machine_nes`, `machine_fps`). Test runner,
NES only:
- the TV system: `--tv auto|ntsc|pal` (default auto = `nes_timing_auto(rom, size, <the ROM path's file name>)`),
  set before the ROM loads, also into the fresh machine of `--state-at`.
- `--nes-log <file>`: nestest's automation mode — power on, set PC = $C000, step instructions and compare each log
  line's PC, A, X, Y, P, SP and CYC (and `PPU:line,dot` when the line has it, from Task 4 on); PASS when every line
  matched, else FAIL printing the line number, the log line and ours.
- `--nes-memtext <text>`: blargg's NES protocol — run until $6001–$6003 = DE B0 61; status at $6000: $80 running,
  $81 = press reset after 100 ms (6 frames; `nes_debug_press_reset`), any other = done; PASS when the status is 0 and
  the zero-terminated text from $6004 contains `<text>` (usually `Passed`), else FAIL printing the text. Time limit
  `--frames` (default 3600) → TIMEOUT.
- `--expect-hash` works on NES ROMs as on the others (for the older ROMs that only draw their result).
- NES-only options with a GBA / Game Boy ROM, and GBA / Game Boy-only options with an NES ROM, are a usage error.

`tests/nes_tests.json`: `{"tests":[{"name":"nestest","rom":"nes/other/nestest.nes","mode":"log","log":
"nes/other/nestest.log"}, {"name":"…","rom":"…","mode":"memtext","expect":"Passed","frames":2400},
{"name":"…","rom":"…","mode":"hash","hash":"…","frames":…, "tv":"pal"}]}` → CTest `nes_<name>`, skip code 77 when
the ROM is missing.

- [x] **Step 1: Failing unit tests** (`test_machine.c`): `machine_detect_nes` (the magic under a `.gba` name → NES; a
  file without the magic named `x.NES` → NES; a GB / GBA header file named `x.nes` → its content's console);
  `machine_nes_runs` (a `nestu_rom`: 256×224, a frame runs, title `""`, `machine_nes` non-NULL and `machine_gb` NULL);
  `machine_fps_each_console` (GBA and Game Boy 59.7275 ± 0.0001; NES NTSC 60.0988, PAL 50.0070 ± 0.0001 after
  `nes_set_timing` + load); `machine_nes_no_extras` (rumble / tilt 0, set_look / set_rtc harmless);
  `machine_kind_numbers_unchanged` (`MACHINE_GBA == 1`, `MACHINE_GB == 2`, `MACHINE_GBC == 3`, `MACHINE_NES == 4`).
- [x] **Step 2–3:** fail; implement (still a `switch`-style forward: a third pointer in `struct machine`).
- [x] **Step 4: Port the tools.** `bash tools/dev.sh test` → every existing CTest test passes unchanged.
  `bash tools/dev.sh apk` → the app still builds (it links `machine`).
- [x] **Step 5: Fetch.** Add to `tools/fetch_test_roms.py` (into `tests/roms/nes/`): the NES test-ROM collection
  `christopherpow/nes-test-roms` at a pinned commit (it holds blargg's ROMs and `other/nestest.nes`; check `nestest.log`
  is there with CYC and PPU columns, else take nestest and its log from the NESdev wiki's "Emulator tests" page link),
  pinned like `BLARGG_SHA256` (the sorted "path sha256" lines of the ROMs used). Run it.
- [x] **Step 6:** nestest in `nes_tests.json`; `bash tools/dev.sh test -R nes_` → nestest passes every line
  (official and unofficial opcodes; the PPU columns may be skipped until Task 4 — say so in PROGRESS.md). Every
  mismatch is a CPU bug: fix it test-first with superpowers:systematic-debugging.
- [x] **Step 7:** Commit `machine: the NES joins the machine layer; nestest passes`.

### Task 4: The picture chip — registers, timing, VBlank and NMI

**Files:** create `core_nes/src/ppu.c`, `tests/unit/test_nes_ppu_regs.c`, `test_nes_ppu_timing.c`; modify `bus.c`,
`nes.c`, `nes_internal.h`, `nes_debug.c`, `nes_tests.json`, testrunner (`--nes-log` PPU columns on).

**Interfaces — produces:** `void nes_ppu_dot(nes_t*)` (one dot; `nes_tick` calls it 3× — the PAL pattern comes in
Task 11), registers $2000–$2007 mirrored to $3FFF, $4014 OAM DMA, `nes_debug_ppu_pos`, `nes_debug_frames`,
`nes_debug_ppu_peek`, `nes_debug_oam`; the PPU address space: pattern tables through the cartridge
(`nes_cart_chr_read/write`), 2 KiB nametable RAM through the cartridge's mirroring, palette RAM 32 bytes with the
$3F10/$14/$18/$1C mirrors. **`nes_run_frame` from now on:** runs until the first instruction boundary at or after the
PPU reaching line 240, dot 0 (the picture finished; NMI comes in the next call, after the keys are set).

- [x] **Step 1: Failing register tests:** `$2000` sets `t` bits 10–11 and the NMI enable (enabling it during VBlank
  with the flag set fires an NMI at once); `$2001`; `$2002` read clears the VBlank flag and `w`, low 5 bits = open
  bus; `$2003` / `$2004` (reads during rendering return what the chip is fetching; writes outside rendering increment);
  `$2005` / `$2006` the `t` / `x` / `w` rules exactly as the NESdev wiki's "PPU scrolling" page lists them; `$2007`
  the read buffer (palette reads direct, the buffer gets the nametable byte under it), +1 or +32 per $2000 bit 2;
  open bus: the latch keeps the last value written to any register and decays to 0 after about 600 ms of not being
  refreshed (per bit — `ppu_open_bus` checks it); palette values are 6 bits, the top 2 from open bus; $4014 copies 256
  bytes from page XX to OAM starting at OAMADDR in 513 cycles, 514 when started on an odd CPU cycle.
- [x] **Step 2: Failing timing tests:** 341 dots × 262 lines; VBlank flag set at line 241 dot 1 and cleared at line
  261 dot 1 with sprite 0 hit and overflow; NMI edge timing; reading $2002 one dot before the flag is set reads clear
  and suppresses the NMI, on the dot or one after reads set and suppresses it (the `ppu_vbl_nmi` races); the odd-frame
  skipped dot (dot 339 → 0 of line 0 on odd frames with rendering on; never with rendering off);
  `nes_ppu_rendering_off_frames` (Review Focus 4): $2001 = 0 for 100 frames, then on — every `nes_run_frame` returns,
  frames counted one each, the dots over 60 frames = 60 × 89,342 (off) and 60 × 89,341.5 ± 8 (on); `nes_run_frame`
  ends at line 240.
- [x] **Step 3–4:** fail; implement (the copy points of `v` from `t` — dot 257 horizontal, dots 280–304 of the
  pre-render line vertical — and the coarse X / Y increments are written here, used by drawing in Task 5); pass.
- [x] **Step 5: ROM tests.** Add to `nes_tests.json` and make pass: `ppu_vbl_nmi` (all 10 singles; memtext),
  `instr_test-v5` singles (all 16; memtext), `instr_timing` (both; memtext), `cpu_dummy_writes` if the collection
  has it. Then, **time-boxed** (stop after two debugging rounds bring nothing; record each result in PROGRESS.md):
  `cpu_dummy_reads`, `ppu_open_bus`. A ROM that needs the sound chip (the APU frame counter) moves to Task 7's list —
  say so in PROGRESS.md. *Result (2026-12-11):* all 10 `ppu_vbl_nmi`, all 16 `instr_test-v5` singles, both
  `cpu_dummy_writes` ROMs and `ppu_open_bus` pass (CTest); `instr_timing` needs the APU length counter → Task 7;
  `cpu_dummy_reads` reports on screen only → read by eye once Task 5 draws.
- [x] **Step 6:** Commit `nes: the picture chip's registers, timing, VBlank and NMI`.

### Task 5: The picture — background and the palette

**Files:** create `core_nes/src/palette.c`, `tools/gen_nes_palette.py`, `tests/unit/test_nes_ppu_bg.c`,
`test_nes_palette.c`; modify `ppu.c`, `nestestutil.c/.h` (`nestu_px(n, x, y)` over the shown 256×224 picture,
`nestu_tile(n, table, index, const char *rows[8])` with digits '0'–'3' into CHR-RAM), root `CMakeLists.txt` (CTest
`nes_palette_table`: `python tools/gen_nes_palette.py --check`).

**Interfaces — produces:** `extern const uint16_t nes_palette[512]` (index = emphasis bits << 6 | colour);
`nes_framebuffer`.

- [x] **Step 1: Failing drawing tests** (pixel-exact scenes with CHR-RAM): the 8-dot fetch pipeline (nametable,
  attribute, low and high pattern bytes; the two 16-bit shift registers; the first two tiles of a line fetched at dots
  321–336 of the line before) so a scene with fine X = 0..7 shifts exactly; attribute quadrants; horizontal and
  vertical mirroring across the nametable seam; a mid-frame `$2005` / `$2006` write (written by the test between
  `nes_debug_step`s at a known line) changes the scroll from the next line — the split-screen case; the left-column
  mask ($2001 bit 1); background off → the backdrop colour ($3F00), or the colour at `v` when `v` points into the
  palette while rendering is off; greyscale (`& 0x30`); the cut: picture row 0 is NES line 8, row 223 is line 231.
- [x] **Step 2: Failing palette tests:** `nes_palette_fixed_points`: $0F, $1D, $2D-at-emphasis-0 (blacks / the darkest
  grey) → `0x0000` or within 1 step of it; $20 and $30 → white within 1 step (`0x7FFF`); $16 has R > G and R > B;
  $12 has B > R; $1A has G > R and G > B; emphasis bit 7 (blue) on $30 lowers R and G, not B; every entry ≤ 0x7FFF.
  `nes_palette_table` (CTest): the script regenerates `palette.c` byte for byte.
- [x] **Step 3:** `tools/gen_nes_palette.py` — from the NESdev wiki's "NTSC video" page: the signal's low / high
  levels for the four luma rows (as the page lists them, in volts), black at the page's black level, white at its
  white level, colour 0 / 13 as the page says, 12 hue phases of 30°, the square wave sampled 12 times per colour cycle
  and decoded to Y, I, Q (average for Y; × cos / sin at the hue for I and Q), then to RGB with the FCC YIQ matrix
  (R = Y + 0.956 I + 0.621 Q, G = Y − 0.272 I − 0.647 Q, B = Y − 1.106 I + 1.703 Q), clipped, gamma left as is,
  rounded to 5 bits; emphasis attenuates the signal by the page's factor (0.746) during the phases the emphasis bits
  select (the "PPU palettes" page). Each constant carries a comment naming its page. Writes `core_nes/src/palette.c`;
  `--check` exits 1 when the file differs.
- [x] **Step 4–5:** fail; implement; pass. Then the frame of the test-ROM collection's simplest drawing ROM (for
  example blargg's `ppu_tests` palette ROM or `full_palette`, whichever the pinned collection has): run, screenshot,
  look at it (Claude's own eye check: colours in the right hue order, no garbage), lock its hash in `nes_tests.json`
  (mode `hash`).
- [x] **Step 6:** Commit `nes: the background, dot by dot, and our own palette`.

### Task 6: The picture — sprites

**Files:** create `tests/unit/test_nes_ppu_sprites.c`; modify `ppu.c`, `nes_tests.json`.

**Interfaces — produces:** sprite evaluation and drawing; the sprite 0 hit and overflow flags in $2002.

- [x] **Step 1: Failing tests:** secondary OAM cleared at dots 1–64, evaluation at 65–256 (the first 8 sprites in OAM
  order on the next line), the hardware's overflow bug (after 8 found, `m` is incremented with `n` — the diagonal
  scan: a scene where the 9th sprite is missed and one where a false overflow is set, both as the NESdev wiki's
  "PPU sprite evaluation" page describes); sprite fetches at 257–320 (dummy fetches of tile $FF for empty slots —
  needed for MMC3's A12 in Task 10); 8×8 and 8×16 (bit 0 of the tile picks the table), X / Y flip, palettes 4–7,
  behind-background priority (a sprite behind a later sprite's opaque pixel still hides it: the "priority quirk"),
  the left-column sprite mask, Y = 239+ never shown, sprites on line 0 never (evaluation on the pre-render line finds
  none); sprite 0 hit: opaque on opaque, not at x = 255, not in masked columns, set at the right dot, kept until line
  261 dot 1.
- [x] **Step 2–3:** fail; implement; pass.
- [x] **Step 4: ROM tests:** `sprite_hit_tests_2005.10.05` (all 11) and `sprite_overflow_tests` (all 5): these older
  ROMs show their result on screen — run each, screenshot, read the result by eye (PASSED or the failing number), fix
  until all pass, then lock each hash in `nes_tests.json` (mode `hash`). `oam_read` / `oam_stress` if the collection
  has them (memtext; record).
- [x] **Step 5:** Commit `nes: sprites, sprite 0 hit and the overflow flag`.

### Task 7: Sound — the pulse, triangle and noise channels, the frame counter, the output

**Files:** create `core_nes/src/apu.c`, `tests/unit/test_nes_apu.c`; modify `bus.c`, `nes.c`, `nes_internal.h`,
`nes_tests.json`.

**Interfaces — produces:** `void nes_apu_cycle(nes_t*)` from `nes_tick`; registers $4000–$4013, $4015, $4017 (and the
$4017 frame IRQ into `nes_cpu_set_irq`); `nes_audio_read` (a buffer of at least 2 frames: 2048 stereo samples; older
samples dropped). The DMC registers exist (writes kept) but the channel plays in Task 8.

- [x] **Step 1: Failing tests:** pulse duty sequences (12.5 / 25 / 50 / 75 %), timer period (t + 1) × 2 CPU cycles,
  envelope (loop, constant volume), sweep (pulse 1 negates with ones' complement, pulse 2 with two's; muting when
  the target > $7FF or the period < 8, even with the sweep off), length counter table (the 32 values) and halt;
  triangle period t + 1 cycles, linear counter with its reload flag, silent at length 0 or linear 0 (holds its step, no
  pop), ultrasonic periods < 2 kept running (ponytail: as the hardware); noise LFSR 15-bit, mode 1 taps bit 6, the
  NTSC period table; frame counter: 4-step and 5-step at the cycles the NESdev wiki's "APU Frame Counter" page lists,
  the IRQ (4-step only, inhibit bit, cleared by reading $4015), the write delay (3 or 4 cycles by parity), the
  immediate quarter + half clock when writing $4017 with bit 7; $4015 read (length counters > 0, the frame IRQ, the
  DMC bits); the non-linear mixer by the page's formula (lookup tables built at create); the filters (high-pass 90 Hz,
  high-pass 440 Hz, low-pass 14 kHz, first-order, at the CPU rate) then the box average to 32,768 Hz (an error
  accumulator adding 32,768 per CPU cycle; a sample is due when it reaches the CPU clock): `nes_audio_samples_per_frame`
  — over 600 NTSC frames 600 × 32768 / 60.0988 ± 2 samples; left == right always; silence = 0 after the filters
  settle.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests:** `apu_test` singles 1–6 (memtext; 7–8 need the DMC: Task 8), and anything Task 4 moved
  here. **Time-boxed** as in 17a: the older blargg APU tests (`blargg_apu_2005.07.30`, screen or $00F0 results — check
  their readme) as far as two debugging rounds get them; record each in PROGRESS.md.
- [x] **Step 6:** Commit `nes: sound — pulse, triangle, noise, the frame counter and the mixer`.

### Task 8: Sound — the sample channel and its memory reads

**Files:** modify `apu.c`, `cpu.c` (the cycle stealing), `tests/unit/test_nes_apu.c` (new tests
`nes_dmc_*`), `nes_tests.json`.

**Interfaces — produces:** the DMC channel: the rate table (NTSC), the output unit (7-bit counter, ±2, clamped),
the sample reader (address wraps $FFFF → $8000, length 16 × L + 1, loop, the IRQ, $4011 direct load), the reads
through `nes_bus_read` that halt the CPU (4 cycles usually; 3 or 2 when they fall on an OAM DMA or a write, as the
NESdev wiki's "DMA" page says), and the repeated read of the register the CPU was reading ($2007, $4016) during the
halt.

- [x] **Step 1: Failing tests:** `nes_dmc_rates` (each of the 16 rates: bits clocked per cycles), `nes_dmc_irq`
  (end of sample with the IRQ bit; cleared by writing $4015 or clearing the bit), `nes_dmc_loop_and_wrap`,
  `nes_dmc_steals_cycles` (a loop of known length runs 4 cycles longer per sample byte read),
  `nes_dmc_during_oam_dma`, `nes_dmc_direct_load`.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests:** `apu_test` 7–8, `cpu_interrupts_v2` (all 5 singles; memtext) — the IRQ / NMI / BRK
  timing with the frame counter and DMC. **Time-boxed:** `dmc_dma_during_read4` (each sub-ROM; record), `sprdma_and_dmc_dma`
  if the collection has it (record).
- [x] **Step 6:** Commit `nes: the sample channel and its memory reads`.

### Task 9: The simple cartridge chips — MMC1, UxROM, CNROM, AxROM, 11, 30, 34, 66, 71

**Files:** create `core_nes/src/mappers.c`, `tests/unit/test_nes_mappers.c`, `test_nes_mmc1.c`; modify `cart.c`,
`bus.c`, `ppu.c` (CHR and nametable through the mapper), `fetch_test_roms.py` (Holy Mapperel), `nes_tests.json`.

**Interfaces — produces:** `void nes_mapper_write(nes_t*, uint16_t addr, uint8_t v)` (CPU writes $4020–$FFFF),
`void nes_mapper_reset(nes_t*)`, PRG banks as offsets into the PRG copy in 8 KiB units and CHR in 1 KiB units
(rebuilt from the registers by `nes_mapper_update(nes_t*)` — also after a state load), the mirroring as four
nametable page numbers (four-screen uses 2 extra KiB, allocated at load).

- [x] **Step 1: Failing tests** — ROMs from `nestu_rom`, each bank's first byte = its number:
  - `nes_mmc1_*`: the 5-write serial register (bit 7 resets it and sets PRG mode 3); a write on the cycle right after
    another write is ignored (the read-modify-write case: `INC $8000` sets one bit, not two); control: mirroring (one
    screen low / high, vertical, horizontal), PRG modes 0/1 (32 KiB), 2 (first fixed), 3 (last fixed), CHR 8 KiB / two
    4 KiB; PRG-RAM enable (bit 4 of the PRG register: 1 = off, reads open bus); SUROM (512 KiB PRG): CHR register bit 4
    picks the 256 KiB half, also for the fixed bank; SOROM / SXROM (16 / 32 KiB PRG-RAM from NES 2.0): CHR register
    bits 2–3 pick the 8 KiB RAM bank.
  - `nes_uxrom`, `nes_cnrom`, `nes_axrom` (32 KiB banks, single-screen by bit 4), `nes_mapper11` (PRG bits 0–1, CHR
    bits 4–7), `nes_mapper30` (PRG bits 0–4, 32 KiB CHR-RAM bank bits 5–6, bit 7 single-screen when the header asks
    for one-screen mirroring; writes at $8000–$BFFF only for flash games — ignored here, no saves), `nes_mapper34`
    (BNROM: 32 KiB PRG at $8000–$FFFF writes, CHR-RAM; NINA-001 when CHR-ROM > 8 KiB or submapper 1: $7FFD PRG,
    $7FFE / $7FFF two 4 KiB CHR, PRG-RAM still at $6000–$7FFC), `nes_mapper66` (PRG bits 4–5, CHR bits 0–1),
    `nes_mapper71` (PRG at $C000–$FFFF writes; submapper 1: $8000–$9FFF bit 4 = single-screen page).
  - Bus conflicts are not emulated (homebrew writes matching values); note it if Holy Mapperel reports one.
  - `nes_mapper_banks_wrap` (Review Focus 2): for each mapper, every register written with 0xFF and 0x00 on the
    smallest ROM it allows; read all of $6000–$FFFF and PPU $0000–$3FFF — no sanitizer error, bank numbers wrap.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests.** Fetch Holy Mapperel (tepples' mapper test, free licence; its release ROMs — one per
  mapper and board configuration — from the author's GitHub or the NESdev wiki link, pinned). Run every ROM for a
  mapper of this task, screenshot, read its results screen by eye, fix until all show pass, lock each hash
  (`nes_tests.json`, mode `hash`). Mappers with no Holy Mapperel ROM (likely 11, 30, 71) are covered by the unit tests
  and a homebrew game in Task 15 — record which. Also `instr_test-v5/all_instrs.nes` and `official_only.nes` (MMC1,
  memtext) and the `instr_misc` / `cpu_exec_space` ROMs if the collection has them.
- [x] **Step 6:** Commit `nes: cartridge chips MMC1, UxROM, CNROM, AxROM, 11, 30, 34, 66, 71`.

### Task 10: MMC3 and its line counter

**Files:** create `tests/unit/test_nes_mmc3.c`; modify `mappers.c`, `ppu.c` (every pattern fetch's address goes to
`nes_mapper_ppu_addr(nes_t*, uint16_t addr)`), `nes_tests.json`.

**Interfaces — produces:** MMC3 (mapper 4, and the MMC6 board: NES 2.0 submapper 1) — $8000 bank select (PRG mode,
CHR inversion), $8001 bank data (R0–R7; R0 / R1 2 KiB with bit 0 ignored), $A000 mirroring (ignored on four-screen
boards), $A001 PRG-RAM enable / write protect (MMC6: its own 1 KiB RAM at $7000–$7FFF, mirrored, with the two
half-enables), $C000 latch, $C001 reload, $E000 IRQ off + acknowledge, $E001 IRQ on; the counter clocked by A12
rising after A12 stayed low for at least 3 CPU cycles (the M2 filter); the "new" (Sharp) behaviour: reload when 0 or
on reload request, else decrement; IRQ when it is 0 after that and the IRQ is on.

- [x] **Step 1: Failing tests:** `nes_mmc3_banking` (both PRG modes: $8000 / $C000 swap with the second-to-last bank
  fixed; both CHR modes), `nes_mmc3_a12_filter` (a rise after 2 low cycles does not count, after 3 does),
  `nes_mmc3_counter` (reload value N → IRQ on the (N+1)th clock; reload 0 → IRQ every clock; $C001 forces a reload at
  the next clock; $E000 acknowledges and stops), `nes_mmc3_scanline_irq` (backgrounds at $0000 and sprites at $1000
  with rendering on: one clock per line at dot 260; with 8×16 sprites from both tables as the NESdev wiki's "MMC3"
  page says), `nes_mmc3_banks_wrap` (Review Focus 2: every register 0xFF on a 32 KiB PRG / 8 KiB CHR-RAM ROM).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests:** `mmc3_test_2` singles 1–5 (memtext) and 6 — `6-MMC3_alt` is for the older revision this
  core does not copy: record it as skipped; `mmc3_irq_tests` if the collection has them (record); Holy Mapperel's MMC3
  and MMC6 ROMs (by eye, lock the hashes).
- [x] **Step 6:** Commit `nes: MMC3 and its line counter`.

### Task 11: European (PAL) timing

**Files:** create `tests/unit/test_nes_pal.c`; modify `nes.c` (`nes_tick`: 16 dots every 5 cycles — 3, 3, 3, 3, 4),
`ppu.c` (312 lines; VBlank from line 241 to the pre-render line 311; no odd-frame skip), `apu.c` (the PAL noise and
DMC period tables and the PAL frame-counter step cycles from the NESdev wiki's APU pages), `nes_tests.json`,
`fetch_test_roms.py` if the PAL ROMs are not in the pinned collection.

**Interfaces — produces:** a PAL machine from `nes_set_timing(n, NES_PAL)` before the load (NTSC is unchanged by
this task: every NTSC test and hash stays the same).

- [x] **Step 1: Failing tests:** `nes_pal_frame_cycles` (over 60 frames 60 × 33,247.5 ± 8 cycles, 60 × 106,392 dots,
  `nes_fps` 50.0070), `nes_pal_vblank_lines` (flag set at line 241 dot 1, cleared at line 311 dot 1),
  `nes_pal_no_odd_skip`, `nes_pal_noise_dmc_tables` (each period against the page's PAL column),
  `nes_pal_frame_counter` (the PAL step cycles), `nes_pal_samples_per_frame` (600 frames → 600 × 32768 / 50.0070
  ± 2), `nes_ntsc_unchanged` (a scene's frame and audio hashes equal those recorded before this task).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests (`"tv": "pal"` in `nes_tests.json`; testrunner `--tv pal`):** the PAL builds that exist —
  blargg's `pal_apu_tests` (all; their readme says how they report: memtext or by eye then hash) and any PAL
  `ppu_vbl_nmi` / `cpu_interrupts` build the collection has. List each in PROGRESS.md with its result. Also Holy
  Mapperel's first ROM run under PAL (it should still pass: it is timing-independent).
- [x] **Step 6:** Commit `nes: European (PAL) timing`.

### Task 12: The save file, save states and rewind; our own test ROM

**Files:** create `core_nes/src/state.c`, `tests/unit/test_nes_save.c`, `test_nes_state.c`,
`tools/build_nes_test_roms.py`, `tests/own_roms/nes_demo.nes` (built by the script, committed); modify `cart.c`,
`nes.c`, `machine.c` (save calls for NES), `tests/expected_frames.json` (entry `own_nes_demo` → the `frame_` /
`state_` / `rewind_` CTest variants run it), root `CMakeLists.txt` (`own_nes_demo_pal_state`: the demo with `--tv pal
--state-at 100 --frames 200 --expect-hash …`).

**Interfaces — produces:** `nes_save_size / write / read / dirty`; `nes_state_*`, `nes_rewind_*` (the
`core_common` ring). State format: magic `"NESS"`, format version 1, ROM CRC-32, the timing, chunk count, then tagged
versioned chunks as `core_gb/src/state.c` does (one chunk per component struct; PRG-RAM, CHR-RAM, the extra
nametable RAM as their own chunks sized from the cartridge; never the ROM; never cheats).

- [x] **Step 1: Failing tests:**
  - `nes_save_battery_only` (no battery → size 0), `nes_save_round_trip`, `nes_save_dirty` (a write to $6000–$7FFF
    sets it; MMC1 / MMC3 RAM disabled → no write, no flag), `nes_save_read_any_length` (Review Focus 3: 0, 1,
    RAM − 1, RAM + 1, 3 × RAM under the sanitizer: what fits is copied, the rest 0).
  - `nes_state_round_trip` (save → load into a new machine → save: identical bytes; then 30 frames each: identical
    frame and audio hashes) for an NROM, an MMC1 and an MMC3 program, NTSC and PAL;
  - `nes_state_refuses` (Review Focus 3): wrong magic, a Game Boy state, another ROM's CRC, **the other TV system**,
    truncated at every chunk boundary, one byte short, a chunk length changed → `NES_ERR_STATE` and the next frame
    equals an untouched twin's; `machine_state_kind_mismatch` gains the NES pairs;
  - `nes_state_bad_values_safe`: bank offsets, `v` / `t`, OAMADDR, the secondary-OAM index, the DMC address and
    length, the sample buffer positions, the frame-counter step all set to 0xFFFF… → refused or masked, then 10 frames
    clean under the sanitizer;
  - `nes_rewind_steps_back` (as `test_gb_state.c` does).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: Our own ROM.** `tools/build_nes_test_roms.py` (6502 bytes with labels, as `build_gb_test_roms.py`
  does for the Game Boy): `nes_demo.nes` — NROM-128, 8 KiB CHR-ROM with a stripe tile and a block tile, battery;
  a background that scrolls one pixel a frame with a split (sprite 0 hit at line 32, then the scroll changes), one
  sprite moving, a pulse tone changing every second and a triangle bass, a counter in $6000 counting the seconds.
  Run it, look at the screenshot, inspect the sound with `tools/wav_probe.py` (pitch of the tone as computed from its
  period), lock `own_nes_demo` in `expected_frames.json` (picture and audio) and the PAL state test. `bash tools/dev.sh
  test` → the new `frame_` / `state_` / `rewind_own_nes_demo` pass; every old one unchanged.
- [x] **Step 6:** Commit `nes: the save file, save states and rewind; our own test ROM`.

### Task 13: Cheats and the RetroAchievements memory view

**Files:** create `core_nes/src/cheats.c`, `core_nes/src/ra_view.c`, `tests/unit/test_nes_cheats.c`,
`test_nes_ra.c`; modify `bus.c` (the read hook for $8000–$FFFF patches), `nes.c`, `machine.c`
(`machine_cheat_check` / `machine_cheats_set` for NES), testrunner (`--cheat` for NES files: `type: auto|gg|raw`).

**Interfaces — produces:** `nes_cheat_check`, `nes_cheats_set` (type numbers: 0 auto, 1 Game Genie, 2 raw — the
numbers 19b's `Console.cheatTypes` uses), `nes_ra_peek`.
- Game Genie: the letters `APZLGITYEOXUKSVN` = 0–15; 6 letters → address + value; 8 letters → address + compare +
  value; the bit shuffle exactly as the NESdev wiki's "Game Genie" page gives it. A code changes what the CPU reads
  at its address in $8000–$FFFF (with a compare: only while the ROM byte there equals it).
- Raw: `AAAA:VV` and `AAAA?CC:VV` (hex). Address < $8000: written at the end of every `nes_run_frame` (with a compare:
  only while the byte reads CC); only $0000–$1FFF (RAM and its mirrors) and $6000–$7FFF (PRG-RAM) — other addresses
  are a bad line. Address ≥ $8000: a read patch like Game Genie.
- A cheat is its codes as text, one per line or separated by `+` or spaces; at most 256 codes; `NES_ERR_CHEAT` leaves
  none on; loading another ROM drops them; never in a state.
- RetroAchievements: read rcheevos' memory regions for console 7 (`third_party/rcheevos/src/rcheevos/consoleinfo.c`,
  `_rc_memory_regions_nes`) and serve exactly that layout: system RAM and its mirrors, PRG-RAM at $6000–$7FFF, and
  whatever else the table maps that is readable without side effects; stop at the first address not served.

- [x] **Step 1: Failing tests:** `nes_gg_decode` (6- and 8-letter codes against values worked out by hand from the
  page's bit table — made-up codes, no game's), `nes_gg_patches_reads` (6: the read changes; 8: only while the ROM byte
  equals the compare), `nes_raw_writes_ram` (each frame; the compare form), `nes_raw_rom_patch`, `nes_cheat_check_lines`
  (bad line numbers, blank lines counted, auto picks per code), `nes_cheats_too_many`, `nes_cheats_not_in_state`;
  `nes_ra_peek_map` ($0000 and $0800 the same byte; $6000 = PRG-RAM[0]; the count stops at the first unserved
  address), `nes_ra_peek_no_side_effects` (a state saved before and after 1,000 peeks over the whole range: identical).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `nes: cheats and the RetroAchievements memory view`.

### Task 14: The viewer, the speed bench and the frame rate

**Files:** modify `tools/viewer/main.c`, `tools/bench/main.c`, `tests/bench/scenes.txt`, `tools/dev.sh` (help text:
`.nes`, `--tv`).

- [x] **Step 1:** `gbaview` opens an NES ROM through `machine_*` (window sized to 256×224 × scale; the TV system auto
  from the file name, `--tv ntsc|pal` to force it); the no-sound timer uses `machine_fps` (not `GBA_FPS`); the sound
  path is unchanged (32,768 Hz paces the game). Claude's own check: `bash tools/dev.sh view tests/own_roms/nes_demo.nes`
  shows the picture; a homebrew NES game from Task 15's list plays with sound; the same with `--tv pal` runs at 50 Hz
  (the window's frame counter / the test runner's `--wav` length: frames ÷ 50.0070 seconds).
- [x] **Step 2:** `gbabench` runs NES scenes through `machine_*`: the TV system from the ROM name, "× real time" from
  `machine_fps` (drop `GBA_FPS`; GBA and Game Boy numbers unchanged). Add two NES scenes to `tests/bench/scenes.txt`
  (`nes_demo` and one homebrew game from Task 15, fetched by then — else our demo alone until Task 15 adds the second).
- [x] **Step 3: The speed stand-in** (spec §5.7): `bash tools/dev.sh bench --runs 3` → every NES scene ≥ 1.5 × the
  slowest GBA scene's frames per second in the same run; GBA scenes within the 97 % floors. Record the numbers in
  PROGRESS.md. A miss: profile with what is already on the PC (ask before installing a profiler) and fix before
  going on.
  **Not met (2026-12-13):** an exact optimisation pass (every picture and sound hash unchanged) took `nes_demo` from
  540 to about 760 fps, about 1.0x the slowest GBA scene (game D) instead of 1.5x; the rest of the time is spread
  over the dot-by-dot picture chip the spec chose. Recorded in `docs/PROGRESS.md` (Next) as a decision for the user.
  **Met (2026-12-13)** after the speed task the user chose that day (plan
  `docs/superpowers/plans/2026-12-13-milestone-19a-nes-speed.md`: lazy picture and sound chips caught up at events,
  batch fast paths): quiet `bench --runs 3`, slowest GBA scene game B 1152.9 fps, NES 2163.4 / 2194.4 / 2017.6 /
  1849.9 / 2031.3 (`nes_demo`, Twin Dragons, games E / F / G) = 1.60–1.90×; every hash unchanged.
- [x] **Step 4:** Commit `tools: the viewer and the bench play NES games at their own frame rate`.

### Task 15: The game check — homebrew and the user's games; 19a exit

**Files:** modify `tools/game_check.py`, `tools/test_game_check.py`, `tests/games/games.txt`,
`tools/fetch_test_roms.py`, `tests/bench/scenes.txt`; gitignored only: `tests/games/games.local.txt`,
`tests/bench/scenes.local.txt`; docs.

- [x] **Step 1:** `game_check.py` accepts `.nes` (and a zip holding one; the member's name is kept so the TV system
  comes from it); L / R / CW / CCW are an error for an NES game (as for Game Boy); a new optional list field is not
  needed — the TV system comes from the name. Tool tests first (`python tools/test_game_check.py`).
- [x] **Step 2: Homebrew.** Pick 5–8 free homebrew NES games (free licences, release files with stable URLs, from the
  authors' GitHub pages or similar): at least one each on NROM, UxROM (or mapper 30), MMC1 and BNROM / 34 or MMC3 if
  homebrew on them is found, and one with a PAL build if one exists (if none is found, the user's games E and G cover
  PAL — record that). Pin them in `fetch_test_roms.py` (`HOMEBREW`: URL, size, SHA-256, downloaded twice) and list
  them in `tests/games/games.txt` with the standard button script. No commercial titles.
- [x] **Step 3: The user's games** (spec §10.1; PROGRESS.md Notes): copy game E, F and G from the private archive's
  NES folder into the games folder outside the repo (`$GBA_GAMES`, default `~/Downloads`) — never into this repo. Add
  them to `tests/games/games.local.txt` only (source `user`), each with a button script that gets past the title
  screen into play; game G twice: once played to an in-game save (its `.sav` written into `build/check/work/`), once
  started from that save, copied next to the game in the games folder (`save` field) — the contact sheet must show the
  saved progress. Add speed scenes for all three to `tests/bench/scenes.local.txt` (game E and G run PAL by their
  headers / names).
- [x] **Step 4:** `bash tools/dev.sh games` → look at every NES contact sheet (status bars steady across the
  pictures, no garbage lines, sprites where expected) and probe every sound file with `tools/wav_probe.py` (no
  silence or clipping; the length = frames ÷ the game's fps). Anything wrong is a core bug: fix it test-first. Then
  `games --lock` each new game; `games --check` → all pass (36 + the new ones).
- [x] **Step 5: Exit checks:** `bash tools/dev.sh test` (all), `games --check`, `bench --runs 3` (the 1.5× stand-in
  with games E, F, G as scenes, and the GBA floors), `python tools/public_scan.py --history` clean (the user's game
  names never entered a tracked file), `ponytail-review` of the whole branch diff, fix what it finds.
  2026-12-13: all pass but the 1.5x speed stand-in (Task 14 Step 3) — met the same day by the speed plan
  (`docs/superpowers/plans/2026-12-13-milestone-19a-nes-speed.md`).
- [x] **Step 6: Documents:** PROGRESS.md (19a done; a results table of every test-ROM group: passed / skipped /
  time-boxed and why; the speed numbers; Next = write 19b's plan), this plan's boxes, the spec's status line,
  `CLAUDE.md` key files, the parent spec §10 row 19, `docs/BUILDING.md` layout (`core_nes/`), `third_party/README.md`
  untouched. README is **not** changed yet (the app cannot play NES games until 19b).
- [x] **Step 7:** Commit `milestone 19a done: the NES core on the PC`. Stay on branch `milestone-19` (19b continues
  there; it merges into `main` with 1.5.0).

## Self-review notes

- Spec §5.1 → Tasks 1, 3, 4 (API, picture size, cut), 7 (sound path); §5.2 → Task 2 (+ the DMA cycles in Tasks 4
  and 8); §5.3 → Tasks 4–6 (+ the palette script in Task 5); §5.4 → Tasks 7–8; §5.5 → Tasks 1, 9, 10, 12; §5.6 →
  Task 1 (auto rule, name list pinned by `nes_timing_from_name`), Task 11 (PAL), Task 12 (a state keeps its timing);
  §5.7 → Tasks 12, 14; §5.8 → Task 3 (`MACHINE_NES`, `machine_fps`), Task 14 (bench, viewer). The app's uses of the
  frame rate (`emu_thread.c`, `SpeedMeter.kt`, `AudioTest`, `SessionTest`) and the TV system row are 19b.
- §10.1 → unit tests in every task; nestest Task 3; blargg's groups Tasks 4–10; Holy Mapperel Tasks 9–10; PAL
  Task 11; homebrew and the user's games Task 15; viewer / bench / stand-in Task 14; the other consoles unchanged in
  every task's checks.
- Not in 19a (spec): the RetroAchievements hash (MD5 without the header) and the headerless CRC for box art and
  patches — the app's glue in 19b; `nes_ra_peek` is the core's part and is here.
- The exact download URLs and sums are found and pinned when first fetched (Tasks 3, 9, 15), as in 17a; the user's
  OK for them is already given.
- Decided here (spec §12, builder's calls): power-on memory all zero; mapper writes as one `switch`; no bus conflicts;
  frame boundary at line 240 dot 0; MMC3 the newer behaviour; the European name tags in Task 1; raw-code address rule
  in Task 13.
