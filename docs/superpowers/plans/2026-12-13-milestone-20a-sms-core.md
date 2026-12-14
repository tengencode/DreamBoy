# Milestone 20a — The Master System, Game Gear and SG-1000 Core on the PC — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task
> (inline, one task per new session — `CLAUDE.md`; never subagent-driven). Steps use checkbox (`- [ ]`) syntax for
> tracking.

**Goal:** A fourth emulator core, `smscore`, that plays Master System (59.9227 Hz NTSC, 49.7015 Hz PAL), Game Gear
and SG-1000 games on the PC, proven by public test ROMs, our own test ROMs and free homebrew games, behind the machine
layer the PC tools already use — with nothing changed for GBA, Game Boy, Game Boy Color and NES.

**Architecture:** `core_sms/` is a plain-C library beside `core/`, `core_gb/` and `core_nes/` with an `sms_*` API
shaped like `nes_*`, one core for all three consoles (`sms_create(console)`). The Z80 runs whole instructions and
counts T-states; the picture chip (VDP), the sound chip (PSG) and the two interrupts are caught up to the CPU's cycle
count before every port access (`IN` / `OUT`) and at each line's end (`sms_sync`), so the V / H counters and the
interrupts are exact to the CPU cycle. The VDP draws a whole line at once from the registers and memory as they stand
when the line is drawn. No event scheduler. `machine/` learns `MACHINE_SMS`, `MACHINE_GG`, `MACHINE_SG` and
`machine_sms`.

**Tech Stack:** C11 (clang, llvm-mingw on the PC), CMake + Ninja via `bash tools/dev.sh`, the in-house unit harness
(`tests/unit/test.h`), CTest, Python 3 for the fetch / check / palette / ROM-building scripts.

**Spec:** `docs/superpowers/specs/2026-12-13-milestone-20-sms-gg-design.md` (§3–§5, §10.1, §11–§13). Read it with
this. Model: the 19a plans `docs/superpowers/plans/2026-12-10-milestone-19a-nes-core.md` and
`docs/superpowers/plans/2026-12-13-milestone-19a-nes-speed.md`, and `core_nes/` (the newest core, closest model).

## Global Constraints

- Test-first; one commit per task; commit messages end with the Co-Authored-By trailer the session's attribution
  names.
- Invoke the `ponytail` skill before writing code; `ponytail-review` on each finished task's diff.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, status table, Next, Last updated), check
  no document is stale; reply with the caveman skill. When a task is done and committed, start the next task in its
  own new session (`CLAUDE.md`).
- Public-safe: no commercial game titles or personal details in tracked files, code comments, CRC tables or commit
  messages; test data uses made-up names. `python tools/public_scan.py` says `clean` before each commit. These
  consoles have no user's own games (spec §2): only public test ROMs and free homebrew.
- No ROMs committed except our own hand-built test ROMs (`tools/build_sms_test_roms.py`). Downloads only through
  `tools/fetch_test_roms.py`, pinned by SHA-256 (download twice, compare, then pin — as for the NES ROMs). The user
  OK'd every download below on 2026-12-13 (spec §13 step 2): no stop for them.
- The core is written from public hardware documentation (SMS Power!'s development pages and technical documents —
  Charles MacDonald's VDP notes, the Z80 "Undocumented Z80 Documented" paper by Sean Young, the SN76489 notes —, the
  chips' data sheets, the test ROMs' own notes), not from other emulators' code. Each constant taken from a page names
  the page in a comment.
- `core_sms/` depends only on libc (+ `core_common/`); no OS, threads or files; heap only at create / load / rewind
  setup; never crashes or reads out of bounds on anything a game or a broken file does (the sanitizer build is the
  judge: `bash tools/dev.sh unit` runs it — **the harness does not fail on UBSan reports**: grep the log for
  `runtime error`).
- Picture BGR555 (`uint16_t`): Master System and SG-1000 **256×192**, Game Gear **160×144** (the visible window at
  x 48–207, y 24–167 of its 256×192 picture); a 224-line Master System picture shows its middle 192 lines (lines
  16–207). Sound stereo int16 at **32,768 Hz** (Master System and SG-1000 mono on both sides; the Game Gear's $06
  panning honoured). NTSC CPU **3,579,545 Hz**, 228 cycles × 262 lines = 59,736 a frame → **59.9227 Hz**; PAL
  **3,546,893 Hz**, 228 × 313 = 71,364 → **49.7015 Hz**. The Game Gear and the SG-1000 run NTSC only.
- No BIOS: the core starts each game the way the BIOS leaves the machine. No FM sound (the YM2413): the core answers
  like a console without the unit.
- **The other consoles must not change:** `bash tools/dev.sh test` keeps every existing test passing (unit 830,
  CTest 431 on 2026-12-13), `bash tools/dev.sh games --check` 47/47, `bash tools/dev.sh bench --check` ok; GBA PC
  speed within the 97 % floors in PROGRESS.md Notes, NES within 97 % of its last bench (2026-12-13: `nes_demo` 2163.4,
  Twin Dragons 2194.4, games E / F / G 2017.6 / 1849.9 / 2031.3 fps — measure again before a miss counts). The GBA,
  Game Boy and NES state formats do not change by one byte.
- `machine_kind_t` gets `MACHINE_SMS = 5`, `MACHINE_GG = 6`, `MACHINE_SG = 7` **at the end** (the numbers the app
  already uses stay).
- Build and test only through `bash tools/dev.sh <configure|build|unit|test|run|release|bench|games|view>`. The unit
  filter is a substring: `bash tools/dev.sh unit sms_` runs this core's tests (every test of this plan is named
  `sms_…`, `gg_…` or `sg_…`; `machine_…` for the machine layer). The full `unit` + `test` run takes about 25 minutes:
  run it in the background.
- Branch `milestone-20` (Task 1 creates it from `main`); 20a ends on it, unmerged — 20b continues there and merges into
  `main` with 1.6.0.

## Review Focus

1. **A file that lies about itself** (empty, 1 byte, 8 KiB − 1, exactly 8 KiB, 4 MiB + 1; a size not a multiple of
   16 KiB such as 40 KiB; 16 KiB + 512 (a copier header) and 512 bytes alone; a `.sms` file whose bytes happen to pass
   the Game Boy header's size and checksum test; a `TMR SEGA` header with a junk region nibble): refused with
   `SMS_ERR_ROM` or loaded with banks that wrap — never a read outside a buffer; the ending `.sms` wins over a Game
   Boy header without the Nintendo logo — Task 1 `sms_load_sizes`, Task 5 `machine_detect_sms_family`.
2. **Bank numbers beyond the ROM and a mapper picked wrong** (`$FFFF` = 0xFF on a 64 KiB game; the Codemasters
   registers written with 0xFF; a Sega-mapper game that switches its cartridge RAM on and then writes `$A000` must stay
   a Sega-mapper game; a write to `$A000` on a 32 KiB plain ROM): wraps to the ROM's size, the type never changes once
   picked — Task 4 `sms_mapper_banks_wrap`, `sms_korean_only_before_sega_writes`.
3. **A save state or save file from somewhere else** (another console of this core, another ROM, the other TV system,
   truncated at every chunk, the VDP address / code / CRAM latch / line counter / bank registers / PSG periods all
   0xFFFF; a save of 0, 1, 8 KiB − 1, 32 KiB + 1 bytes): refused with the machine unchanged, or made safe — Task 12.
4. **A game that never lets go** (the display off for 100 frames; interrupts never switched on; `DI` + `HALT`; Pause
   held down for 600 frames; a run of thousands of `EI`s, each holding interrupts off for one more instruction):
   `sms_run_frame` still returns once a frame with the frame's cycles (±1 instruction), sound keeps coming, holding
   Pause gives one NMI per press — Task 2 `sms_cpu_halt_frame_returns`, `sms_z80_ei_chain`, Task 6
   `sms_vdp_display_off_frames`, Task 4 `sms_pause_nmi_edge`.
5. **A file name that only looks European or Japanese** ("Europe Quest (USA).sms", "(USA, Europe)", "(Europe,
   Brazil)", "(Brazil)", "(Japan, USA)", "(Japan, Korea)", "Japan Story.gg", "[!]", lower-case tags, no tags, a NULL
   name): only a bracketed tag counts; PAL needs a European tag and no group naming the US, Japan or the World; Japan
   needs a group naming only Japan — Task 1 `sms_tv_from_name`, `sms_region_from_name`.

## The downloads (confirmed while planning, 2026-12-13; all free, none committed)

| What | URL | Size | Licence / note | Into |
|---|---|---|---|---|
| ZEXALL / ZEXDOC, Master System port v0.21 (Maxim; writes its text to the screen **and** to cartridge RAM) | `https://github.com/maxim-zhao/zexall-sms/releases/download/v0.21/ZEXALL-SMS-0.21.zip` | 52,991 | GPL-2.0 | `tests/roms/sms/zexall/` |
| FluBBa's SMS VDP Test 1.31 | `https://www.smspower.org/uploads/Homebrew/SMSVDPTest-SMS-1.31.zip` | 33,456 | free download, source included, no licence stated | `tests/roms/sms/vdptest/` |
| sverx's SMS Test Suite v0.38 (inspired by the 240p Test Suite; says it works on Game Gear too) | `https://github.com/sverx/SMSTestSuite/releases/download/v0.38/SMSTestSuite.sms` | 32,768 | free download, no licence stated | `tests/roms/sms/` |
| Waternet (Master System) | `https://github.com/joyrider3774/waternet/releases/download/v1.0/Waternet.Sega.Master.System.zip` | 4,422,919 | MIT | `tests/roms/homebrew/` |
| Waternet (Game Gear) | `https://github.com/joyrider3774/waternet/releases/download/v1.0/Waternet.Sega.Game.Gear.zip` | 4,955,162 | MIT | `tests/roms/homebrew/` |
| River Strike 0.10 (Master System) | `https://github.com/haroldo-ok/river-strike/releases/download/v0.10/river_strike.0.10.sms.zip` | 19,864 | MIT | `tests/roms/homebrew/` |
| Scorched SMS 1.1.0 (Master System) — kept as `scorched_(Europe).sms`, so every tool runs it at **50 Hz** | `https://github.com/haroldo-ok/scorched-sms/releases/download/v1.1.0/scorched-sms.v1.1.0.sms` | 49,152 | MIT | `tests/roms/homebrew/` |
| Tunnel (Game Gear) | `https://github.com/liamhays/tunnel/releases/download/v1.0/tunnel.gg` | 32,768 | GPL-3.0 | `tests/roms/homebrew/` |
| Cheril Perils Classic (SG-1000, NTSC build) | `https://raw.githubusercontent.com/mojontwins/loves_the_sg1000/a25be2647792f3ce03f4af26e124ca8cbefde7ac/examples/cheril_perils_ntsc.sg` | 49,152 | LGPL-3.0 (Mojon Twins) | `tests/roms/homebrew/` |
| Jet Paco (SG-1000, NTSC build) | `https://raw.githubusercontent.com/mojontwins/loves_the_sg1000/a25be2647792f3ce03f4af26e124ca8cbefde7ac/examples/jet_paco_ntsc.sg` | 49,152 | LGPL-3.0 (Mojon Twins) | `tests/roms/homebrew/` |

**The 240p Test Suite:** no Master System or Game Gear build exists (Artemio's suite has none; pinobatch's mini ports
cover NES, Game Boy and GBA). sverx's SMS Test Suite is its counterpart for these consoles and stands in for it: run
as a Master System game and, with `--console gg`, as a Game Gear game; its screens are locked as fingerprints.

---

## File map

| Path | Holds |
|---|---|
| `core_sms/CMakeLists.txt` | target `smscore` (static), `-Wall -Wextra -Wno-unused-parameter`, IPO in Release (as `nescore`) |
| `core_sms/include/sms.h`, `sms_debug.h` | the public API; the test / tool API |
| `core_sms/src/sms_internal.h` | `struct sms` and every component struct; the timing table (NTSC / PAL rows) |
| `core_sms/src/sms.c` | create / load / reset / run_frame / keys / info, `sms_sync` (catch-up), the name rules |
| `core_sms/src/cart.c` | size checks, copier header, CRC, mapper detection, the Sega / Codemasters / Korean mappers, SG-1000 RAM, the save file |
| `core_sms/src/z80.c` | the Z80 interpreter, interrupts, NMI |
| `core_sms/src/bus.c` | the memory map, the port map of each console, controllers, region answers, the Game Gear's ports $00–$06 |
| `core_sms/src/vdp.c` | registers, ports, counters, interrupts, status |
| `core_sms/src/vdp_draw.c` | the line renderer: mode 4, the legacy modes, sprites, the Game Gear window |
| `core_sms/src/palette.c` | the TMS9918 and Master System legacy colours, written by `tools/gen_sms_palette.py` (do not edit by hand) |
| `core_sms/src/psg.c` | the SN76489, the Game Gear's stereo, the 32,768 Hz box average |
| `core_sms/src/state.c` | save states, rewind glue |
| `core_sms/src/cheats.c`, `ra_view.c` | Pro Action Replay, Game Genie and raw codes; the RetroAchievements memory view |
| `core_sms/src/sms_debug.c` | `sms_debug_*` |
| `tests/unit/test_sms_*.c`, `smstestutil.c/.h` | unit tests (the existing `unit_tests` executable links `smscore`) |
| `tests/sms_tests.json` | the test-ROM list for CTest (name, rom, mode, expectation, tv, console, slow) |
| `tools/gen_sms_palette.py` | the legacy-mode palettes (`--check` compares with `palette.c`) |
| `tools/build_sms_test_roms.py` | our own test ROMs from Z80 bytes → `tests/own_roms/sms_demo.sms`, `sms_codemasters.sms`, `sms_korean.sms`, `gg_demo.gg` |

## The public API (`core_sms/include/sms.h`) — fixed here, built up task by task

```c
typedef struct sms sms_t;
typedef enum { SMS_CONSOLE_SMS = 0, SMS_CONSOLE_GG = 1, SMS_CONSOLE_SG = 2 } sms_console_t;
typedef enum { SMS_OK = 0, SMS_ERR_ROM, SMS_ERR_NOMEM, SMS_ERR_STATE, SMS_ERR_CHEAT } sms_err_t;
enum { /* the same bits as GB_KEY_* / NES_KEY_*: A -> 2, B -> 1, Start -> Start (Game Gear) or Pause */
    SMS_KEY_2 = 1 << 0, SMS_KEY_1 = 1 << 1, /* bit 2 (Select) does nothing */ SMS_KEY_START = 1 << 3,
    SMS_KEY_RIGHT = 1 << 4, SMS_KEY_LEFT = 1 << 5, SMS_KEY_UP = 1 << 6, SMS_KEY_DOWN = 1 << 7 };
typedef enum { SMS_NTSC = 0, SMS_PAL = 1 } sms_tv_t;
typedef enum { SMS_REGION_OVERSEAS = 0, SMS_REGION_JAPAN = 1 } sms_region_t;
#define SMS_AUDIO_RATE 32768
#define SMS_NTSC_CPU_HZ 3579545
#define SMS_PAL_CPU_HZ 3546893
#define SMS_RAM_SIZE 0x2000   /* the 8 KiB system RAM (SG-1000: 1 KiB, mirrored) */
#define SMS_MAX_ROM (4u << 20)
#define SMS_MIN_ROM 0x2000

sms_t *sms_create(sms_console_t console);       /* NULL: no memory or an unknown console */
void sms_destroy(sms_t *s);
sms_console_t sms_console(const sms_t *s);
/* The TV system and the region for the next sms_load_rom / sms_reset (kept across both; NTSC / overseas until set).
 * The Game Gear and the SG-1000 stay NTSC whatever is set. */
void sms_set_tv(sms_t *s, sms_tv_t tv);
sms_tv_t sms_tv(const sms_t *s);
double sms_fps(const sms_t *s);                 /* 59.9227... or 49.7015... */
void sms_set_region(sms_t *s, sms_region_t r);
sms_region_t sms_region(const sms_t *s);
sms_tv_t sms_tv_auto(const char *name);         /* spec §5.6; name may be NULL */
sms_region_t sms_region_auto(const char *name);
sms_err_t sms_load_rom(sms_t *s, const uint8_t *rom, size_t size); /* copies; powers on; unchanged on an error */
void sms_reset(sms_t *s);                       /* power off and on */
void sms_run_frame(sms_t *s);                   /* see Task 6 */
void sms_set_keys(sms_t *s, uint8_t pressed);   /* player 1, SMS_KEY_* */
int sms_width(const sms_t *s);                  /* 256, or 160 (Game Gear) */
int sms_height(const sms_t *s);                 /* 192, or 144 (Game Gear) */
const uint16_t *sms_framebuffer(const sms_t *s);
size_t sms_audio_read(sms_t *s, int16_t *out, size_t max_frames);
uint32_t sms_rom_crc32(const sms_t *s);         /* of the whole file, a copier header included */
const uint8_t *sms_ram(const sms_t *s);

size_t sms_save_size(const sms_t *s);           /* 0 until the game switched its cartridge RAM on and wrote it */
size_t sms_save_write(const sms_t *s, uint8_t *buf, size_t cap);
void sms_save_read(sms_t *s, const uint8_t *data, size_t size); /* forgiving: what fits, the rest 0 */
int sms_save_dirty(sms_t *s);

typedef enum { SMS_CHEAT_AUTO, SMS_CHEAT_PAR, SMS_CHEAT_GAME_GENIE, SMS_CHEAT_RAW } sms_cheat_type_t;
sms_cheat_type_t sms_cheat_check(const char *text, sms_cheat_type_t type, int *bad_line);
sms_err_t sms_cheats_set(sms_t *s, const char *const *texts, const sms_cheat_type_t *types, size_t count);
uint32_t sms_ra_peek(const sms_t *s, uint32_t address, uint8_t *buffer, uint32_t count);

size_t sms_state_size(const sms_t *s);
size_t sms_state_save(const sms_t *s, void *buf, size_t cap);
sms_err_t sms_state_load(sms_t *s, const void *buf, size_t len);
sms_err_t sms_rewind_configure(sms_t *s, size_t budget_bytes, int interval_frames);
int sms_rewind_step_back(sms_t *s);
```

`sms_debug.h`: `enum { SMS_REG_AF, SMS_REG_BC, SMS_REG_DE, SMS_REG_HL, SMS_REG_IX, SMS_REG_IY, SMS_REG_SP,
SMS_REG_PC, SMS_REG_AF2, SMS_REG_BC2, SMS_REG_DE2, SMS_REG_HL2, SMS_REG_I, SMS_REG_R, SMS_REG_WZ, SMS_REG_IFF1,
SMS_REG_IFF2, SMS_REG_IM };` `uint16_t sms_debug_reg(const sms_t*, int)`, `void sms_debug_set_reg(sms_t*, int,
uint16_t)`, `uint8_t sms_debug_peek(const sms_t*, uint16_t addr)` (CPU space as mapped, no side effects),
`void sms_debug_step(sms_t*)` (one instruction, one interrupt entry, or one `HALT` cycle of 4 T-states),
`uint64_t sms_debug_cycles(const sms_t*)` (T-states since power-on), `void sms_debug_vdp_pos(const sms_t*, int *line,
int *cycle)` (the VDP's line 0–261 / 0–312 and the CPU cycle 0–227 within it), `uint64_t sms_debug_frames(const
sms_t*)`, `const uint8_t *sms_debug_vram(const sms_t*)` (16 KiB), `const uint8_t *sms_debug_cram(const sms_t*)`
(32 bytes, Game Gear 64), `uint8_t sms_debug_vdp_reg(const sms_t*, int)`, `uint8_t sms_debug_in(sms_t*, uint8_t
port)` / `void sms_debug_out(sms_t*, uint8_t port, uint8_t v)` (a port access at the current cycle, with its side
effects — for tests), `int sms_debug_mapper(const sms_t*)` (`SMS_MAPPER_SEGA`, `_CODEMASTERS`, `_KOREAN`, `_NONE`).

Machine layer additions (`machine.h`):

```c
typedef enum { MACHINE_NONE = 0, MACHINE_GBA, MACHINE_GB, MACHINE_GBC, MACHINE_NES, MACHINE_SMS, MACHINE_GG,
               MACHINE_SG } machine_kind_t;
struct sms;
struct sms *machine_sms(machine_t *m); /* NULL unless a Master System, Game Gear or SG-1000 machine */
```

`machine_detect` (spec §5.8): the existing content checks first — the NES magic, the GBA header, the Game Boy header —
**except that a file named `.sms`, `.gg` or `.sg` counts as GBA or Game Boy only when its logo's first bytes are there
too** (GBA `24 FF AE 51 69 9A A2 21` at 0x04, Game Boy `CE ED 66 66 CC 0D 00 0B` at 0x104; a real GBA or Game Boy
ROM always has them, while a 32 KiB SMS ROM whose byte 0x148 is 0 passes the plain Game Boy size and checksum test
about one time in 256); then the name:
`.gba`, `.gb` / `.gbc`, `.nes`, `.sms` → `MACHINE_SMS`, `.gg` → `MACHINE_GG`, `.sg` → `MACHINE_SG` (any case); then,
with no telling name, a `TMR SEGA` header at $7FF0, $3FF0 or $1FF0 whose region nibble (high nibble of the header's
last byte) is 3 or 4 → `MACHINE_SMS`, 5, 6 or 7 → `MACHINE_GG`. `machine_width` / `height` from `sms_width` / `height`;
`machine_fps` → `sms_fps`; `machine_title` `""`; `machine_set_keys` passes the low 8 bits; rumble, tilt, look and clock
do nothing / answer 0; `machine_cheat_check(MACHINE_SMS / GG / SG, …)` → `sms_cheat_check`. The TV system and region
are the caller's: `sms_set_tv(machine_sms(m), sms_tv_auto(name))` and `sms_set_region(…, sms_region_auto(name))`
before `machine_load_rom` (the tools do this; the app in 20b with the per-game override).

---

### Task 1: The library skeleton, loading a cartridge, the TV system and the region

**Files:** create `core_sms/CMakeLists.txt`, `core_sms/include/sms.h`, `core_sms/include/sms_debug.h`,
`core_sms/src/sms_internal.h`, `core_sms/src/sms.c`, `core_sms/src/cart.c`, `tests/unit/smstestutil.c/.h`,
`tests/unit/test_sms_load.c`, `test_sms_names.c`; modify root `CMakeLists.txt` (`add_subdirectory(core_sms)` after
`core_nes`, above the `GBA_BENCH_ONLY` branch), `tests/unit/CMakeLists.txt` (link `smscore`, include `core_sms/src`),
`platform/android/CMakeLists.txt` (`add_subdirectory` of `core_sms`, so the APK still builds once `machine` links it in
Task 5).

**Interfaces — produces:** `sms_create`, `sms_destroy`, `sms_console`, `sms_load_rom`, `sms_rom_crc32`,
`sms_set_tv` / `sms_tv` / `sms_fps` / `sms_tv_auto`, `sms_set_region` / `sms_region` / `sms_region_auto`,
`sms_width` / `sms_height`, `sms_debug_peek` (ROM only for now); internal: the ROM copy without a copier header
(`rom`, `rom_size`, `rom_mask` for the next power of two, banks wrapped with `%` when the size is not a power of two),
the timing table row `{ cpu_hz, lines, cycles_per_line = 228 }`. Test helper `uint8_t *smstu_rom(size_t kib, size_t
*size)` (a zeroed ROM, the byte at offset $2000 of every 16 KiB bank = its bank number; caller frees).

- [x] **Step 0:** `git checkout main && git pull --ff-only` (nothing to pull is fine) and
  `git checkout -b milestone-20`.
- [x] **Step 1: Failing tests** (`test_sms_load.c`)
  - `sms_load_sizes` (Review Focus 1): size 0, 1, 8 KiB − 1 and 4 MiB + 1 → `SMS_ERR_ROM`; 8 KiB, 32 KiB, 40 KiB,
    48 KiB, 4 MiB → `SMS_OK` for each console; a NULL ROM → `SMS_ERR_ROM`; on an error a loaded machine is unchanged
    (its next frame's hash equals an untouched twin's — from Task 6 on; here its CRC).
  - `sms_load_copier_header`: 16 KiB + 512 and 64 KiB + 512 → the first 512 bytes skipped (`sms_debug_peek(0)` =
    the byte at file offset 512); 512 bytes alone → `SMS_ERR_ROM` (under 8 KiB once skipped); 40 KiB (not 512 more
    than a multiple of 16 KiB) → nothing skipped.
  - `sms_crc_is_whole_file`: `sms_rom_crc32` equals a bitwise CRC-32 of every byte of the file, the copier header
    included (decided here: spec §5.5's builder's call — the whole file, as the game id and the patches use).
  - `sms_create_consoles`: each console reports itself; `sms_width` / `height` 256 × 192 (SMS, SG), 160 × 144 (GG);
    `sms_create(3)` → NULL.
- [x] **Step 2: Failing tests** (`test_sms_names.c`)
  - `sms_tv_from_name` (Review Focus 5) — the pinned list, case-insensitive, only inside `(…)` or `[…]`, groups split
    on commas: PAL for `(Europe)`, `(E)`, `(PAL)`, `(Australia)`, `(A)`, `(Germany)`, `(G)`, `(France)`, `(F)`,
    `(Spain)`, `(S)`, `(Italy)`, `(I)`, `(Sweden)`, `(Sw)`, `(Netherlands)`, `(Scandinavia)`, `(UK)`, `(Europe,
    Brazil)`, `(Europe, Australia)`; NTSC for `(USA)`, `(Japan)`, `(World)`, `(U)`, `(J)`, `(UE)`, `(USA, Europe)`,
    `(Brazil)`, `(B)`, `(Korea)`, `Europe Quest (USA)`, `Game [!]`, no tags, `NULL`. (The list is the NES one plus the
    Brazil rule: Brazil's own consoles are 60 Hz.)
  - `sms_region_from_name`: Japan for `(Japan)`, `(J)`, `[J]`, `(Jp)`; overseas for `(USA)`, `(Europe)`, `(World)`,
    `(Japan, USA)`, `(Japan, Europe)`, `(Japan, Korea)`, `(Korea)`, `Japan Story.gg`, no tags, `NULL` (a group naming
    any other region is an overseas release).
  - `sms_fps_values`: NTSC `sms_fps` within 0.0001 of 3579545 / 59736 (59.9227); PAL of 3546893 / 71364 (49.7015);
    a Game Gear or SG-1000 machine with `sms_set_tv(PAL)` → `sms_tv` NTSC, fps 59.9227.
- [x] **Step 3:** `bash tools/dev.sh unit sms_` → fails to build (no `sms.h`).
- [x] **Step 4: Implement.** Power-on memory all zero (decided here; stable tests). The timing table in
  `sms_internal.h` has both rows from now on.
- [x] **Step 5:** `bash tools/dev.sh unit sms_` → pass; `bash tools/dev.sh unit` → the old tests still pass.
- [x] **Step 6:** Commit `sms: the core's skeleton, loading a cartridge, the TV system and the region`.

### Task 2: The Z80 — the main, CB and ED tables, interrupts

**Files:** create `core_sms/src/z80.c`, `core_sms/src/bus.c` (a flat first map: ROM below $C000 through the Sega
mapper's power-on banks 0 / 1 / 2, 8 KiB RAM at $C000 mirrored to $FFFF; ports read $FF, writes ignored — Task 4 fills
both), `core_sms/src/sms_debug.c`, `tests/unit/test_sms_z80.c`, `test_sms_z80_alu.c`, `test_sms_z80_irq.c`; modify
`sms.c`, `sms_internal.h`, `smstestutil.c/.h`.

**Interfaces — produces:** `sms_reset`, `sms_run_frame` (this task: until the frame's cycles from the timing table are
used — Task 6 changes the end point), `sms_debug_*` (registers, peek, step, cycles); internal
`int sms_z80_step(sms_t*)` (runs one instruction or interrupt entry, returns its T-states),
`void sms_z80_irq(sms_t*, int level)` (the VDP's /INT line, level-triggered), `void sms_z80_nmi(sms_t*)` (an edge),
`uint8_t sms_mem_read(sms_t*, uint16_t)`, `void sms_mem_write(sms_t*, uint16_t, uint8_t)`,
`uint8_t sms_port_in(sms_t*, uint8_t)`, `void sms_port_out(sms_t*, uint8_t, uint8_t)` (each port access passes the
cycle it happens at within the instruction, for Task 6's catch-up: `IN A,(n)` / `OUT (n),A` at T-state 11 of 11,
`IN r,(C)` / `OUT (C),r` at 12 of 12, the block I/O instructions at their I/O cycle — from the "Undocumented Z80
Documented" timing tables). Test helper `sms_t *smstu_boot(sms_console_t c, const uint8_t *code, size_t n)` (a 32 KiB
ROM: `JP $0100` at $0000, `EI; RETI` at $0038, `RETN` at $0066, `code` at $0100, powered on).

- [x] **Step 1: Failing tests** — each runs code with `smstu_boot` + `sms_debug_step`, checking registers and
  `sms_debug_cycles`:
  - `sms_z80_power_on`: after power-on PC = $0000, SP = $DFF0, IM 1, IFF1 = IFF2 = 0 and every other register as SMS
    Power!'s page on the state the BIOS leaves lists them (pin the page's values in the test, naming the page; a
    register it does not list is 0); `sms_debug_cycles` 0.
  - `sms_z80_loads`: every `LD` form of the main table (r,r'; r,n; r,(HL); (HL),r; A,(BC/DE/nn); 16-bit `LD`s; `PUSH` /
    `POP`; `EX` / `EXX` / `EX (SP),HL`), the ED `LD (nn),rr` / `LD rr,(nn)`, `LD A,I` / `LD A,R` (P/V = IFF2), `LD I,A`
    / `LD R,A`.
  - `sms_z80_alu_flags`: table-driven `ADD` / `ADC` / `SUB` / `SBC` / `AND` / `XOR` / `OR` / `CP` (8-bit), `INC` /
    `DEC`, `ADD HL,rr`, `ADC` / `SBC HL,rr`, `DAA` (every A × N × H × C from a table worked out from the paper's DAA
    rules), `CPL`, `NEG`, `SCF` / `CCF`, the rotates (`RLCA` … `RRA`, the CB rotates and shifts, `RLD` / `RRD`) — exact
    S Z H P/V N C **and the undocumented bits 3 and 5 (X, Y)** as the paper gives them (for `CP`: from the operand; for
    `SCF` / `CCF`: from A — the "normal Z80" ZEXALL 0.20 expects), for boundary values (0x7F+1, 0x80−1, 0xFF+1,
    carry-in).
  - `sms_z80_cb_bit`: `BIT n,r` (X / Y from r), `BIT n,(HL)` (X / Y from the high byte of WZ: `WZ` set by the
    instructions the paper lists — `LD A,(nn)`, `JP nn`, `CALL`, `ADD HL,rr`, `(IX+d)` forms …), `SET` / `RES` on r and
    (HL).
  - `sms_z80_block`: `LDI` / `LDD` / `LDIR` / `LDDR` (P/V = BC ≠ 0; X / Y from A + the byte moved, bits 3 and 1),
    `CPI` / `CPD` / `CPIR` / `CPDR` (X / Y from A − byte − H), `INI` … `OTDR` (flags as the paper's "block I/O"
    section; their ports from Task 4's map), 21 / 16 T-states for a repeat / the last.
  - `sms_z80_cycles_table`: every main, CB and ED opcode's T-states against tables in the test (conditional `JR` /
    `JP` / `CALL` / `RET` taken and not, `DJNZ`), the undocumented ED holes (`ED 00` … : 8 T-states, a NOP), the ED
    mirrors of `NEG` / `RETN` / `IM`.
  - `sms_z80_r_register`: R's low 7 bits +1 per opcode fetch (a CB or ED prefix counts twice), bit 7 kept from `LD R,A`.
  - `sms_z80_interrupts`: IM 1 → `RST $38` in 13 T-states with IFF1 = IFF2 = 0; IM 2 through `I` and the bus value
    $FF (19 T-states); IM 0 takes the bus value $FF as `RST $38` (13); `EI` takes effect after the next instruction
    (an interrupt pending during `EI; NOP` enters after the `NOP`, not before); `DI` at once; NMI → $0066 in 11
    T-states, IFF1 = 0, IFF2 kept; `RETN` copies IFF2 to IFF1; `RETI` (as `RETN`); `HALT` repeats 4-T-state NOPs (R
    counting) until an interrupt, which returns to the instruction after it.
  - `sms_cpu_halt_frame_returns` (Review Focus 4): `DI; HALT` → `sms_run_frame` returns three times, cycles advanced
    by 59,736 ± 0 each (`HALT` cycles divide the frame); an `EI; JR -3` loop with no interrupt source → the same.
  - `sms_z80_ei_chain` (Review Focus 4): 4,000 `EI`s then `NOP` with an interrupt pending (the test holds /INT low
    with the internal `sms_z80_irq(s, 1)`) → no entry until after the `NOP`; `sms_run_frame` returns once a frame meanwhile.
- [x] **Step 2:** run → fail.
- [x] **Step 3: Implement** a `switch` interpreter (ponytail: no table generator) with one helper per operand
  pattern; the flags from small lookup tables built at create (S Z P X Y of a byte); `WZ` kept as the paper says.
- [x] **Step 4:** `bash tools/dev.sh unit sms_` → pass.
- [x] **Step 5:** Commit `sms: the Z80 — the main, CB and ED tables, interrupts`.

### Task 3: The Z80 — the IX / IY tables and the undocumented rest

**Files:** modify `z80.c`; create `tests/unit/test_sms_z80_index.c`.

**Interfaces — produces:** the `DD` / `FD` tables (every main-table opcode with HL → IX / IY, H / L → IXH / IXL, (HL) →
(IX+d) with its +8 T-states (+5 for `LD (IX+d),n`); opcodes the prefix does not change run as the main table's, +4
T-states; a chain of prefixes: only the last counts, each +4 T-states, interrupts not taken between them), `DDCB` /
`FDCB` (the result also copied into the register the low 3 bits name, unless 6), `SLL` (CB 30–37: shift left, bit 0
set), `OUT (C),0` (ED 71), `IN (C)` (ED 70: flags only).

- [x] **Step 1: Failing tests:** `sms_z80_ix_iy` (every `DD` / `FD` form against the HL form's result, with a
  displacement −128, −1, 0, +127 and an index at $FFFF wrapping), `sms_z80_ixh_ixl` (the undocumented halves, `LD
  IXH,IYL` is not one — `DD` then `FD` = the `FD` form), `sms_z80_ddcb` (every `DDCB d op`, the register copy,
  `BIT n,(IX+d)` X / Y from the address's high byte, 23 / 20 T-states), `sms_z80_sll`, `sms_z80_prefix_chains`
  (`DD DD FD 21 34 12` loads IY; R +3; no interrupt between the prefixes), `sms_z80_ed_io_undocumented`.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `sms: the Z80 — the IX / IY tables and the undocumented opcodes`.

### Task 4: Memory, the ports, the cartridge types, the controllers and the region

**Files:** modify `cart.c`, `bus.c`, `sms_internal.h`, `sms.c` (keys, Pause), `sms_debug.c`; create
`tests/unit/test_sms_mappers.c`, `test_sms_ports.c`.

**Interfaces — produces:** the three memory maps and port maps (from SMS Power!'s "Memory map", "Port map" and "I/O
port control" pages and the Game Gear's "GG ports" notes); `sms_set_keys`; the save-file calls `sms_save_size` /
`write` / `read` / `dirty`; `sms_debug_mapper`, `sms_debug_in` / `out`; `sms_ram`.

- **Master System / Game Gear memory:** $0000–$BFFF the cartridge, $C000–$DFFF RAM mirrored at $E000–$FFFF; the
  mapper registers are written through to RAM too.
- **Sega mapper** (the default): `$FFFD` / `$FFFE` / `$FFFF` = slot 0 (its first 1 KiB fixed to bank 0) / 1 / 2,
  power-on 0 / 1 / 2; `$FFFC` bit 3 maps cartridge RAM at $8000–$BFFF, bit 2 picks its 16 KiB half, bits 0–1 and 4
  kept and ignored. The cartridge RAM is 32 KiB allocated at load; `sms_save_size` = 0 until bit 3 was on and a write
  landed, then 8 KiB if every write so far fell in the first 8 KiB of the first half, 16 KiB if in the first half,
  else 32 KiB (decided here: these games have no header flag; the file holds what the game used). A ROM of 48 KiB or
  less runs the same way (its banks wrap), which is the plain-ROM case.
- **Codemasters mapper:** picked at load when the header at $7FE0 checksums (the word at $7FE6 plus the word at $7FE8
  = $10000, and $7FE6 ≠ 0 — SMS Power!'s "Codemasters" mapper page), or by the first cartridge write to $0000, $4000
  or $8000 before any Sega-mapper write; registers at $0000 / $4000 / $8000 for slots 0 / 1 / 2 (power-on 0 / 1 / 0),
  bit 7 of the $4000 register maps 8 KiB of cartridge RAM at $A000–$BFFF (the same save rules).
- **Korean mapper:** picked by a write to $A000 that comes before any write to $FFFC–$FFFF **and** while no cartridge
  RAM is mapped; `$A000` = slot 2's bank; slots 0 / 1 fixed to banks 0 / 1. Once a type is picked it never changes.
- **SG-1000:** no mapper; 1 KiB RAM at $C000 mirrored through $FFFF; a ROM of 32 KiB or less gets 8 KiB of work RAM
  at $8000–$BFFF (mirrored), which covers the boards with 2 or 8 KiB there; the boards with RAM at $2000–$3FFF or
  8 KiB at $C000 come from a CRC-only table `sg_ram_boards[]` (numbers only, no names), empty until a game in the game
  check needs it (record any entry in PROGRESS.md). Not saved (spec §5.5).
- **Ports.** Master System: $00–$3F even `$3E` memory control (kept, ignored: no BIOS), odd `$3F` I/O control; $40–$7F
  even V counter / odd H counter on reads, the PSG on writes; $80–$BF even VDP data, odd VDP control; $C0–$FF even
  `$DC`, odd `$DD`. Game Gear: the same, plus $00 (bit 7 Start, 0 = pressed; bit 6 region, 1 = overseas; bit 5 0 =
  NTSC), $01–$05 the link port's idle values from the page ($7F, $FF, $00, $FF, $00), $06 the stereo register
  (write-only; Task 10 uses it). SG-1000: $40–$7F the PSG (writes), $80–$BF the VDP, $C0–$FF the controllers; other
  reads $FF. The VDP's ports land in stubs until Task 6 (reads 0, writes kept).
- **Controllers:** `$DC` bits 0–5 = up, down, left, right, 1, 2 (0 = pressed), bits 6–7 player 2's up / down
  (released); `$DD` bits 0–3 player 2 (released), bit 4 the reset button (released), bit 5 1, bits 6–7 the TH lines.
- **Pause:** `SMS_KEY_START` on a Master System or SG-1000 raises an NMI on the press (not while held); on a Game Gear
  it is port $00 bit 7.
- **Region (spec §5.6):** overseas — `$DD` bits 6–7 read back the TH output levels written to `$3F` (bits 5 and 7)
  when the matching direction bits (1 and 3) make them outputs; Japan — they do not follow the writes, read as SMS
  Power!'s "Region detection" page says a Japanese console reads them (pin the page's values in the test). Game Gear
  — port $00 bit 6. **No FM unit:** port $F2 behaves as any other even port in $C0–$FF (it reads `$DC`).

- [x] **Step 1: Failing tests:**
  - `sms_sega_mapper_banks` (each slot, the fixed first 1 KiB of slot 0, the RAM halves at $8000, RAM written through
    the mapper registers' mirror at $DFFC–$DFFF reads back), `sms_mapper_banks_wrap` (Review Focus 2: every register
    0x00 / 0xFF on a 32 KiB, a 40 KiB and a 64 KiB ROM; read all of $0000–$FFFF — no sanitizer error),
    `sms_codemasters_by_header`, `sms_codemasters_by_write`, `sms_codemasters_ram`, `sms_korean_mapper`,
    `sms_korean_only_before_sega_writes` (Review Focus 2: RAM on, then `$A000` written → still Sega, the RAM holds the
    byte), `sg_memory_map` (1 KiB mirror at $C000 / $C400 / $FC00; RAM at $8000 for a 32 KiB ROM, ROM there for 48 KiB).
  - `sms_save_rules`: no RAM use → size 0; a write to $8000 with RAM on → 8 KiB, dirty set once; a write at $A000 →
    16 KiB; in the second half → 32 KiB; `sms_save_read` of 0, 1, 8 KiB − 1, 32 KiB + 1 bytes (Review Focus 3) → what
    fits, the rest 0, size as written back; ROM writes with RAM off land nowhere and set nothing.
  - `sms_ports_map` (each console: every port range above, through `sms_debug_in` / `out`), `sms_controllers`
    (`sms_set_keys` → `$DC` bits; Select does nothing), `sms_pause_nmi_edge` (Review Focus 4: held 600 frames → one NMI;
    released and pressed → a second), `gg_start_port`, `sms_region_answers` (overseas / Japan, Master System and Game
    Gear), `sms_no_fm_unit` (writes 0–7 to $F2, each read returns `$DC`'s value).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `sms: memory, ports, the cartridge types, controllers and the region`.

### Task 5: The machine layer, the test runner, ZEXDOC and ZEXALL

**Files:** modify `machine/machine.h`, `machine/machine.c`, `machine/CMakeLists.txt` (link `smscore`),
`tests/unit/test_machine.c`, `tools/testrunner/main.c`, `tools/testrunner/CMakeLists.txt` if needed,
`tools/fetch_test_roms.py`, root `CMakeLists.txt` (read `tests/sms_tests.json` into CTest `sms_<name>`),
`tools/dev.sh` (`test` also runs the slow tests in `build/release`); create `tests/sms_tests.json`.

**Interfaces — produces:** the machine additions above. Test runner, for these consoles:
- `--tv auto|ntsc|pal` (as for NES; auto = `sms_tv_auto(<the ROM path's file name>)`), `--region auto|japan|overseas`
  (auto = `sms_region_auto(name)`), `--console sms|gg|sg` (overrides the detected console: runs an `.sms` test ROM as a
  Game Gear game), all set before the ROM loads and into the fresh machine of `--state-at`.
- `--sms-sramtext <text>`: run until the cartridge RAM (`sms_save_write`) holds `<text>` as plain ASCII; PASS when it
  does and the RAM's text has no `expected` (ZEXALL's failure line is `CRC:xxxxxxxx expected yyyyyyyy`), else FAIL
  printing the failing lines; `--frames` (default 3600) → TIMEOUT printing the text so far.
- `--expect-hash`, `--wav`, `--screenshot`, `--keys`, `--save`, `--cheat` (from Task 13) work on these ROMs as on the
  others. NES-only, Game Boy-only and GBA-only options with these ROMs, and these options with others, are a usage
  error.

`tests/sms_tests.json`: `{"tests":[{"name":"zexdoc","rom":"zexall/zexdoc.sms","mode":"sramtext","expect":"Tests
complete","frames":2000000,"slow":true}, {"name":"…","rom":"…","mode":"hash","hash":"…","frames":…,"console":"gg",
"tv":"pal"}]}` → CTest `sms_<name>`, skip code 77 when the ROM is missing; `"slow": true` → CTest label `slow` and
`TIMEOUT 3600`. **`dev.sh test`** runs `ctest --test-dir build/host -LE slow "$@"` and then, when it passed,
`build_release && ctest --test-dir build/release -L slow "$@"` (the Debug + sanitizer build is about 10× too slow for
the exercisers' several billion T-states). Say this in `dev.sh`'s help.

- [x] **Step 1: Failing unit tests** (`test_machine.c`): `machine_detect_sms_family` (Review Focus 1: `.sms` / `.gg` /
  `.sg` in any case; an `NES\x1A` file named `x.sms` → NES; a real-shaped Game Boy file (logo + checksum) named
  `x.gg` → Game Boy; a `.sms` file that passes the Game Boy size + checksum test but has no logo → SMS; a nameless
  file with `TMR SEGA` at $7FF0 and region nibble 4 → SMS, 6 → GG, 1 → NONE; at $3FF0 and $1FF0 likewise; a nameless
  file with no header → NONE); `machine_sms_runs` (each kind: its size, a frame runs, title `""`, `machine_sms`
  non-NULL, the other cores' NULL); `machine_fps_each_console` gains SMS NTSC 59.9227, PAL 49.7015, GG and SG
  59.9227 (± 0.0001); `machine_sms_no_extras`; `machine_kind_numbers_unchanged` gains `MACHINE_SMS == 5`,
  `MACHINE_GG == 6`, `MACHINE_SG == 7`; `machine_state_kind_mismatch` gains a Master System state into a Game Gear
  machine (refused).
- [x] **Step 2–3:** fail; implement (`struct machine` gets a fourth pointer).
- [x] **Step 4: Port the tools.** `bash tools/dev.sh test` → every existing CTest test passes unchanged.
  `bash tools/dev.sh apk` → the app still builds (it links `machine`).
- [x] **Step 5: Fetch.** Add to `tools/fetch_test_roms.py` (`fetch_sms()`, into `tests/roms/sms/`): the ZEXALL-SMS
  zip (its `.sms` files into `zexall/`), the VDP test zip (its `.sms` into `vdptest/`), `SMSTestSuite.sms` — the URLs
  and sizes in the table above, each pinned by SHA-256 after two matching downloads. Update the module's docstring. Run
  it.
- [x] **Step 6:** `zexdoc` and `zexall` in `sms_tests.json` (check the zip's file names). They need the VDP only to
  the point of not hanging (their text also goes to cartridge RAM); if they wait on a frame interrupt that Task 6
  brings, mark them in PROGRESS.md and finish this step after Task 6. `ctest --test-dir build/release -R sms_zex` →
  every group `OK` in both. Every failing group is a CPU bug: fix it test-first with superpowers:systematic-debugging.
  Record the frames each took in `sms_tests.json`'s `frames` (rounded up by 25 %) and the run times in PROGRESS.md.
- [x] **Step 7:** Commit `machine: the Master System, Game Gear and SG-1000 join the machine layer; ZEXALL passes`.

### Task 6: The picture chip — registers, counters and interrupts

**Files:** create `core_sms/src/vdp.c`, `tests/unit/test_sms_vdp_regs.c`, `test_sms_vdp_timing.c`; modify `bus.c`,
`sms.c` (`sms_sync`), `sms_internal.h`, `sms_debug.c`.

**Interfaces — produces:** `void sms_sync(sms_t*)` (catches the VDP and, from Task 10, the PSG up to the CPU's cycle;
called before every port access and at each line's end), `void sms_vdp_line_end(sms_t*)` (the per-line work: the
counters, the interrupts, from Task 7 the drawing), the VDP's ports, `sms_debug_vdp_pos`, `sms_debug_frames`,
`sms_debug_vram`, `sms_debug_cram`, `sms_debug_vdp_reg`. **`sms_run_frame` from now on:** runs until the first
instruction boundary at or after the VDP reaching line 192 (the picture finished; the frame interrupt comes in the
next call, after the keys are set).

All numbers from Charles MacDonald's VDP notes (SMS Power!'s "Sega Master System VDP documentation"), the 315-5246
(Master System II) behaviour:
- **Control port:** the two-byte latch (first byte → address low; second → address high 6 bits + code 2 bits; code 0
  reads VRAM into the read buffer and increments, 1 VRAM write, 2 register write (the low 4 bits of the second byte
  name the register), 3 CRAM write); reading the status or the data port clears the latch; a first byte also writes
  the address's low byte at once.
- **Data port:** writes go to VRAM or CRAM by the code (and refill the read buffer with the written byte), the address
  +1 wrapping at 16 KiB; reads return the buffer, then refill it from VRAM. CRAM 32 bytes (6 bits each); on the Game
  Gear 64 bytes written through the even-address latch (an even address keeps the byte, an odd one writes both).
- **Status** (`$BF` read): bit 7 the frame interrupt flag, bit 6 sprite overflow, bit 5 sprite collision, the rest
  0 (Master System); reading clears bits 7–5 and the line interrupt's pending flag.
- **Registers:** 0 (bit 4 line interrupts on, bit 5 left column blank, bit 6 top-2-rows scroll lock, bit 7 right-8-
  columns lock, bit 3 sprite shift, bit 1 + register 1's bits 3 / 4 the mode: 4, 224-line, 240-line, or a legacy
  mode), 1 (bit 6 display on, bit 5 frame interrupts on, bit 1 8×16 sprites, bit 0 zoom), 2 (name table), 3 / 4 (legacy
  colour / pattern tables), 5 (sprite table), 6 (sprite patterns), 7 (backdrop), 8 (X scroll), 9 (Y scroll), 10 (line
  counter). Power-on values as SMS Power!'s "BIOS state" page lists, else 0.
- **V counter** (`$7E`): line by line, with the jumps — NTSC 192 lines `00–DA, D5–FF`; NTSC 224 `00–EA, E5–FF`; PAL 192
  `00–F2, BA–FF`; PAL 224 `00–FF, 00–02, CA–FF`; PAL 240 `00–FF, 00–0A, D2–FF` (NTSC 240 is not a real mode: it
  counts as 192). It changes at the line's cycle the notes give.
- **H counter** (`$7F`): the value latched when TH changes through `$3F` (342 pixels a line shown as 0x00–0x93 then
  0xE9–0xFF), else the last latched value.
- **Line interrupt:** a down-counter reloaded from register 10 on every line outside the active area (and the line
  after it), decremented on each active line and the first line after; at underflow it reloads and sets the pending
  flag. **Frame interrupt:** the flag set on line 193 ($C1) of the 192-line mode (225 for 224, 241 for 240). /INT =
  (frame flag and register 1 bit 5) or (line flag and register 0 bit 4), level-triggered into `sms_z80_irq`.
- **The SG-1000 (TMS9918)** has the same ports with the TMS rules: status bit 7 frame flag, bit 6 the fifth-sprite
  flag with bits 0–4 its number, bit 5 collision; no line counter; no H counter; registers 0–7 only.

- [x] **Step 1: Failing register tests:** `sms_vdp_control_latch` (each code; reading status between the bytes resets
  it), `sms_vdp_read_buffer`, `sms_vdp_vram_wrap`, `sms_vdp_cram_sms` (6-bit; the address wraps at 32),
  `gg_vdp_cram_latch` (an odd write alone with no even before writes the latch's old byte; 12-bit values read back
  from `sms_debug_cram`), `sms_vdp_status_clears`, `sms_vdp_register_write`, `sg_vdp_status_bits`.
- [x] **Step 2: Failing timing tests:** `sms_vdp_frame_lines` (NTSC 262 × 228, PAL 313 × 228, `sms_debug_vdp_pos`
  after `sms_run_frame` = line 192 ± 1 instruction), `sms_vdp_vcounter_jumps` (every mode above, NTSC and PAL: the
  sequence read with `IN A,($7E)` at a known cycle of each line), `sms_vdp_hcounter_latch`, `sms_vdp_line_irq` (register
  10 = 0 → every line; 31 → lines 31, 63, …; reloaded in the blank area; changing register 10 mid-frame takes effect at
  the next reload), `sms_vdp_frame_irq` (the flag at line 193's cycle; the CPU enters at the first instruction boundary
  after, `EI` delay honoured), `sms_vdp_irq_level` (switching register 1 bit 5 on with the flag set raises /INT at
  once; reading status drops it), `sms_vdp_display_off_frames` (Review Focus 4: display off for 100 frames, then on —
  every `sms_run_frame` returns, one frame each, 59,736 cycles ± 1 instruction), `sms_vdp_port_access_synced` (a
  status read whose I/O cycle falls one CPU cycle before the frame flag's cycle sees it clear, one at that cycle sees
  it set: the catch-up is exact).
- [x] **Step 3–4:** fail; implement; pass.
- [x] **Step 5:** if Task 5 Step 6 waited for this task, finish it now (both exercisers pass).
- [x] **Step 6:** Commit `sms: the picture chip's registers, counters and interrupts`.

### Task 7: The picture — mode 4 backgrounds, the palettes, the Game Gear window

**Files:** create `core_sms/src/vdp_draw.c`, `tests/unit/test_sms_vdp_bg.c`; modify `vdp.c`, `smstestutil.c/.h`
(`smstu_px(s, x, y)` over the shown picture, `smstu_tile(s, index, const char *rows[8])` with hex digits '0'–'f'
into VRAM, `smstu_name(s, col, row, uint16_t entry)`).

**Interfaces — produces:** `void sms_vdp_draw_line(sms_t*, int line)` (called from `sms_vdp_line_end` for active
lines, from the registers and memory at that moment); `sms_framebuffer`. Colours: Master System `bgr555(r, g, b)` from
2-bit channels as 0, 10, 21, 31; Game Gear 4-bit channels `x * 31 / 15` rounded to nearest.

- [x] **Step 1: Failing drawing tests** (pixel-exact scenes): a 32×28 name table of 2-byte entries (pattern 9 bits,
  H / V flip, palette select, priority) at register 2's address (bits 1–3); X scroll (register 8: the picture moves
  right as the value grows; the column shift and the fine pixel shift) and Y scroll (mod 224 rows in the 192-line mode); the top-2-rows
  X-scroll lock (rows 0–1 unscrolled), the right-8-columns Y-scroll lock; the left column blank (register 0 bit 5:
  the backdrop colour from the sprite palette); display off → backdrop (register 7, sprite palette); a scroll change
  written between `sms_debug_step`s at a known line shows from the next line (the split-screen case); the 224-line mode
  draws 224 lines and the shown picture is lines 16–207; `gg_window` (the 160×144 picture is x 48–207, y 24–167;
  12-bit colours); per-tile priority recorded for Task 8.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** run `SMSTestSuite.sms` (release build, `--screenshot` after 300 frames) and look at its first
  screen (Claude's eye check: text readable, colours plausible); no hash yet (sprites come next).
- [x] **Step 6:** Commit `sms: mode 4 backgrounds, the palettes and the Game Gear window`.

### Task 8: The picture — mode 4 sprites; FluBBa's VDP test and the SMS Test Suite

**Files:** create `tests/unit/test_sms_vdp_sprites.c`; modify `vdp_draw.c`, `vdp.c`, `sms_tests.json`.

**Interfaces — produces:** mode 4 sprites in `sms_vdp_draw_line`; the overflow and collision flags (set at the line
their sprites are drawn, as the notes say).

- [x] **Step 1: Failing tests:** 64 sprites (Y at the table's start, X / pattern pairs at +128), Y = $D0 ends the list
  in the 192-line mode only; a sprite on line Y + 1 … Y + 8 (16 for 8×16, where bit 0 of the pattern is ignored);
  register 6 bit 2 picks the pattern half; the first 8 per line drawn, the 9th sets overflow (status bit 6) and is not
  drawn; collision (bit 5) when two opaque sprite pixels meet; register 0 bit 3 shifts every sprite 8 pixels left;
  zoom (register 1 bit 0) doubles every sprite both ways (the 315-5246 does all of them); sprites under the left blank
  column hidden; background priority tiles cover sprites only where the tile's pixel is not colour 0; a sprite at
  Y = $D0 in the 224-line mode is drawn; the Game Gear's sprites clipped to its window like the background.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests (time-boxed:** stop after two debugging rounds bring nothing; record each result in
  PROGRESS.md). FluBBa's VDP test: its readme says what each screen checks — run each part (`--keys` to step through
  its menu), screenshot, read the results by eye, fix what is fixable, lock each screen's hash in `sms_tests.json`
  (mode `hash`). The SMS Test Suite as Master System and as Game Gear (`"console": "gg"`): its video screens (by eye:
  the drop-shadow / striped-sprite / grid screens right), locked the same way. Record in PROGRESS.md a table of each
  screen: right / wrong and why.
- [x] **Step 6:** Commit `sms: mode 4 sprites; the VDP test and the SMS Test Suite`.

### Task 9: The legacy TMS9918 modes and their palettes

**Files:** create `core_sms/src/palette.c`, `tools/gen_sms_palette.py`, `tests/unit/test_sms_vdp_legacy.c`,
`test_sms_palette.c`; modify `vdp_draw.c`, `vdp.c`, root `CMakeLists.txt` (CTest `sms_palette_table`:
`python tools/gen_sms_palette.py --check`).

**Interfaces — produces:** `extern const uint16_t sms_tms_palette[16]` (the SG-1000's TMS9918 colours, BGR555) and
`extern const uint16_t sms_legacy_palette[16]` (the colours a Master System shows legacy modes in).

- [x] **Step 1: Failing drawing tests:** Graphics I (32×24 names, the 32-entry colour table by groups of 8 patterns),
  Graphics II (the pattern and colour tables split in three by screen thirds, with register 3 / 4's masks), Text
  (40×24 of 6-pixel cells, colours from register 7, an 8-pixel border each side), Multicolor (4×4 blocks); 32 sprites
  (Y = $D0 ends the list), 8×8 / 16×16 by register 1 bit 1, magnified by bit 0; 4 per line, the fifth sets status bit 6
  and its number in bits 0–4; the early-clock bit (shift 32 left); collision; colour 0 transparent, the backdrop from
  register 7. The same scenes on a Master System use `sms_legacy_palette`.
- [x] **Step 2: Failing palette tests:** `sms_palette_fixed_points` — TMS colour 0 and 1 black (`0x0000`), 15 white
  (`0x7FFF`) within 1 step; 2 (medium green) G > R and G > B; 4 (dark blue) B > R and B > G; 6 (dark red) R > G and
  R > B; 14 grey with R = G = B ± 1; every entry ≤ 0x7FFF; `sms_legacy_palette` entries are each one of the 64 mode-4
  colours. `sms_palette_table` (CTest): the script regenerates `palette.c` byte for byte.
- [x] **Step 3:** `tools/gen_sms_palette.py` — the TMS9918 colours from Texas Instruments' TMS9918A / TMS9928A /
  TMS9929A data manual (its table of each colour's luminance Y and colour-difference R−Y and B−Y voltages): normalised
  so colour 1 (black) is 0 and colour 15 (white) is 1, then R = Y + (R−Y), B = Y + (B−Y), G = (Y − 0.299 R − 0.114 B)
  / 0.587, clipped, rounded to 5 bits; the Master System's legacy colours from SMS Power!'s VDP page (the fixed 6-bit
  colour each of the 16 TMS colours maps to), through the mode-4 conversion. Each constant carries a comment naming its
  source. Writes `core_sms/src/palette.c`; `--check` exits 1 when the file differs.
- [x] **Step 4–5:** fail; implement; pass. Then run the two SG-1000 homebrew games (fetched in Task 15 — fetch them now
  if not yet: add their two `HOMEBREW` entries in this task) for 600 frames with a Start press and look at the
  screenshots (Claude's eye check: title screen readable, colours in the TMS hue order).
- [x] **Step 6:** Commit `sms: the TMS9918 modes and our own legacy palettes`.

### Task 10: Sound — the SN76489 and the Game Gear's stereo

**Files:** create `core_sms/src/psg.c`, `tests/unit/test_sms_psg.c`; modify `bus.c`, `sms.c` (`sms_sync` runs the
PSG), `sms_internal.h`.

**Interfaces — produces:** `void sms_psg_write(sms_t*, uint8_t v)`, `void sms_psg_run(sms_t*, uint32_t cycles)` (from
`sms_sync`), the Game Gear's `$06`, `sms_audio_read` (a buffer of at least 2 frames: 2,048 stereo samples; older ones
dropped).

From SMS Power!'s "SN76489" page:
- Latch / data writes: a byte with bit 7 set latches the channel (bits 5–6) and type (bit 4: volume) and writes the low
  4 bits; a byte with bit 7 clear writes the high 6 bits of a tone period (or the low bits again for volume / noise);
  a noise-register write resets the shift register.
- Tone channels: a 10-bit period counted at the CPU clock ÷ 16; the output flips when the counter reaches 0; a period
  of 0 acts as 1 on the Sega chip (Master System, Game Gear), as 0x400 on the TI chip (SG-1000) — the page's notes.
- Noise: rate 0–2 = ÷ 16 / 32 / 64 periods, 3 = tone 2's period; periodic (bit 2 = 0) or white; the Sega chip's
  16-bit shift register with taps at bits 0 and 3, reset to 0x8000; the TI chip's 15-bit register with taps at bits 0
  and 1, reset to 0x4000 (the page's values — pin them in the test).
- Volume: 4 bits, 2 dB a step, 15 = off (a table built at create: 32767 / 4 per channel × 10^(−step / 10)).
- Master System / SG-1000: the sum on both sides; Game Gear: `$06` bit n (n = 0–3) puts channel n on the right, bit
  n + 4 on the left (power-on $FF).
- The output box-averaged to 32,768 Hz (an error accumulator adding 32,768 per PSG clock; a sample due when it
  reaches the PSG clock).

- [x] **Step 1: Failing tests:** `sms_psg_latch_data`, `sms_psg_tone_period` (period N → a square of N × 32 CPU
  cycles a cycle), `sms_psg_period_zero` (Sega vs TI), `sms_psg_noise_lfsr` (the first 32 output bits of each chip's
  white and periodic noise against sequences worked out by hand from the taps), `sms_psg_noise_tone2_rate`,
  `sms_psg_volume_table` (each step 2 dB ± 0.05), `gg_stereo_register` (channel 0 right only → left = 0),
  `sms_audio_samples_per_frame` (600 NTSC frames → 600 × 32768 / 59.9227 ± 2 samples; PAL 600 × 32768 / 49.7015 ± 2),
  `sms_audio_mono_equal_sides`, silence = 0.
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** the SMS Test Suite's sound screens (by ear is impossible: `--wav`, then `python tools/wav_probe.py`
  on the file — the tone test's pitch as its screen names it, the volume test's levels stepping); record.
- [x] **Step 6:** Commit `sms: the SN76489 sound chip and the Game Gear's stereo`.

### Task 11: The other TV system and the other modes, end to end

**Files:** create `tests/unit/test_sms_pal.c`; modify `vdp.c`, `vdp_draw.c`, `sms.c`, `sms_tests.json`.

**Interfaces — produces:** nothing new in the API: a PAL machine from `sms_set_tv(s, SMS_PAL)` before the load; the
224- and 240-line modes through the whole frame (Task 6 has their counters, Task 7 their drawing).

- [x] **Step 1: Failing tests:** `sms_pal_frame_cycles` (60 frames × 71,364 cycles ± 1 instruction; 313 lines),
  `sms_pal_frame_irq_line` (the same line 193 / 225 / 241 rule), `sms_pal_240_mode` (240 lines drawn, the shown
  picture lines 24–215 — decided here, the middle 192 as for 224), `sms_ntsc_unchanged` (a scene's frame and audio
  hashes equal those recorded before this task), `sms_mode_switch_mid_frame` (192 → 224 at line 100: the counters and
  the next frame follow, no out-of-bounds line under the sanitizer).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: ROM tests (`"tv": "pal"`):** the SMS Test Suite's system screen under PAL (it reports the TV system it
  detects: by eye, then hash); the VDP test's counter screens under PAL if it has any (record).
- [x] **Step 6:** Commit `sms: European (PAL) timing and the taller modes, end to end`.

### Task 12: The save file, save states and rewind; our own test ROMs

**Files:** create `core_sms/src/state.c`, `tests/unit/test_sms_state.c`, `tools/build_sms_test_roms.py`,
`tests/own_roms/sms_demo.sms`, `sms_codemasters.sms`, `sms_korean.sms`, `gg_demo.gg` (built by the script, committed);
modify `sms.c`, `machine.c` (the save calls), `tests/expected_frames.json` (entries `own_sms_demo`, `own_gg_demo`,
`own_sms_codemasters`, `own_sms_korean` → the `frame_` / `state_` / `rewind_` CTest variants run them), root
`CMakeLists.txt` (`own_sms_demo_pal_state`: `--tv pal --state-at 100 --frames 200 --expect-hash …`;
`own_sms_demo_japan`: `--region japan --frames 200 --expect-hash …`; `own_sms_demo_save`: run 300 frames with
`--save` into a temporary file, then again from it — the second run's picture shows the counter carried on).

**Interfaces — produces:** `sms_state_*`, `sms_rewind_*` (the `core_common` ring, as `core_nes/src/state.c` uses it).
State format: magic `"SMSS"`, format version 1, the console, ROM CRC-32, the TV system, the region, chunk count, then
tagged versioned chunks as `core_nes/src/state.c` does (one per component struct; the system RAM, VRAM, CRAM and the
cartridge RAM as their own chunks sized from the machine; never the ROM; never cheats).

- [x] **Step 1: Failing tests:**
  - `sms_state_round_trip` (save → load into a new machine → save: identical bytes; then 30 frames each: identical
    frame and audio hashes) for a Sega-mapper, a Codemasters and a Korean program, Master System NTSC and PAL, Game
    Gear and SG-1000;
  - `sms_state_refuses` (Review Focus 3): wrong magic, an NES state, another ROM's CRC, another console of this core,
    **the other TV system**, truncated at every chunk boundary, one byte short, a chunk length changed →
    `SMS_ERR_STATE` and the next frame equals an untouched twin's;
  - `sms_state_bad_values_safe`: the VDP address, code and latch, the CRAM latch, the line counter, the bank registers,
    the PSG periods and the shift register, the buffer positions all set to 0xFFFF… → refused or masked, then 10
    frames clean under the sanitizer;
  - `sms_rewind_steps_back` (as `test_nes_state.c` does);
  - `sms_save_survives_reset` (the cartridge RAM is the save: `sms_reset` keeps it, `sms_load_rom` of another ROM
    clears it).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5: Our own ROMs.** `tools/build_sms_test_roms.py` (Z80 machine code with labels — a small `Code` class as
  `build_nes_test_roms.py` has: `op`, `abs` for 16-bit addresses, `rel` for `JR` / `DJNZ`; no assembler). Each ROM
  ends with a `TMR SEGA` header (region nibble 4, or 7 for the Game Gear one).
  - `sms_demo.sms` — 64 KiB, Sega mapper: mode 4; a still bar on the top 32 lines and a background below that
    scrolls one pixel a frame (the split from a line interrupt at line 31 writing register 8); one sprite moving; a
    PSG tone changing every 60 frames over a periodic-noise tick; banks 1–3 paged into slot 2 in turn, each bank's
    colour byte drawn in a corner (wrong bank → wrong colour); cartridge RAM on, a seconds counter at $8000 (the save);
    the region read through `$3F` / `$DD` drawn as a coloured block (overseas / Japan differ).
  - `sms_codemasters.sms` / `sms_korean.sms` — 64 KiB each, the Codemasters header / a `$A000` write first; each pages
    banks 1–3 through its mapper's registers, compares the bank-number bytes, writes the Codemasters RAM at $A000, and
    shows a green backdrop when everything matched, red with the failing step's number in tiles otherwise.
  - `gg_demo.gg` — 32 KiB: a 12-bit colour ramp across the window; a tone panned left, right, then both through `$06`
    (one second each); the region and Start bits of port $00 shown as blocks.
  Run each, look at the screenshots (green backdrops; the GG ramp smooth), check the demo sounds with
  `tools/wav_probe.py` (the tone's pitch from its period; for `gg_demo` the left / right energy per second), lock them
  in `expected_frames.json` (picture and audio) and the three CTests above. `bash tools/dev.sh test` → the new
  `frame_` / `state_` / `rewind_own_*` pass; every old one unchanged.
- [x] **Step 6:** Commit `sms: save states, rewind and the save file; our own test ROMs`.

### Task 13: Cheats and the RetroAchievements memory view

**Files:** create `core_sms/src/cheats.c`, `core_sms/src/ra_view.c`, `tests/unit/test_sms_cheats.c`,
`test_sms_ra.c`; modify `bus.c` (the read hook for cartridge space), `sms.c`, `machine.c` (`machine_cheat_check` /
`machine_cheats_set`), testrunner (`--cheat` for these files: `type: auto|par|gg|raw`).

**Interfaces — produces:** `sms_cheat_check`, `sms_cheats_set` (type numbers 0 auto, 1 Pro Action Replay, 2 Game
Genie, 3 raw — the numbers 20b's `Console.cheatTypes` uses), `sms_ra_peek`. The forms, as libretro's cheat folders
for the three consoles use them (read while planning: `Sega - Master System - Mark III`, `Sega - Game Gear`,
`Sega - SG-1000`):
- **Pro Action Replay** (all three): `00AA-AAVV` — 8 hex digits with a hyphen after the fourth; the first two are 00;
  address `AAAA`, value `VV`, written to RAM at the end of every `sms_run_frame` (addresses $C000–$FFFF, and the mapped
  cartridge RAM at $8000–$BFFF; others a bad line).
- **Game Genie** (Game Gear; read also on the others, harmless): `XXX-XXX` and `XXX-XXX-XXX` — the Game Boy Game
  Genie's encoding: ABC-DEF-GHI → value `AB`, address `(F << 12 | C << 8 | D << 4 | E) ^ 0xF000`, compare `GI`
  rotated right by 2 then `^ 0xBA` (H is not used); it changes what the CPU reads at the address in $0000–$BFFF (the
  9-character form only while the byte there equals the compare).
- **Raw** (all three): `AAAA:VV` and `AAAA?CC:VV` (hex), as on NES: below $C000 a read patch, else a RAM write each
  frame (the compare form: only while the byte reads CC).
- A cheat is its codes as text, one per line or separated by `+` or spaces; at most 256 codes; `SMS_ERR_CHEAT` leaves
  none on; loading another ROM drops them; never in a state.
- **RetroAchievements** (`third_party/rcheevos/src/rcheevos/consoleinfo.c`): Master System (11) and Game Gear (15) —
  0x0000–0x1FFF the system RAM ($C000), 0x2000–0x9FFF the cartridge RAM as one block (32 KiB); SG-1000 (33) —
  0x0000–0x03FF the system RAM, 0x0400–0x1FFF the rest of an 8 KiB RAM at $C000 when the board has it, 0x2000–0x3FFF
  RAM at $2000, 0x4000–0x5FFF RAM at $8000 — each only when the machine has that RAM; it stops at the first address not
  served.

- [x] **Step 1: Failing tests:** `sms_par_decode`, `sms_par_writes_ram`, `gg_genie_decode` (6- and 9-character codes
  against values worked out by hand from the rule above — made-up codes, no game's), `gg_genie_patches_reads`
  (the compare form only while the ROM byte equals it; through a mapper bank switch), `sms_raw_codes`,
  `sms_cheat_check_lines` (bad line numbers, blank lines counted, auto picks per code), `sms_cheats_too_many`,
  `sms_cheats_not_in_state`; `sms_ra_peek_map` (each console; 0x0000 = $C000; 0x2000 = cartridge RAM[0] only when the
  game has RAM; SG-1000 0x0400 stops on a 1 KiB machine), `sms_ra_peek_no_side_effects` (a state saved before and after
  1,000 peeks over the whole range: identical).
- [x] **Step 2–4:** fail; implement; pass. `own_sms_demo_cheat` CTest (a made-up raw code freezing the demo's counter
  at $8000 … through `--cheat tests/own_roms/sms_demo_cheat.txt`, hash locked).
- [x] **Step 5:** Commit `sms: cheats and the RetroAchievements memory view`.

### Task 14: The viewer, the speed bench and the speed stand-in

**Files:** modify `tools/viewer/main.c`, `tools/bench/main.c`, `tests/bench/scenes.txt`, `tools/dev.sh` (help text:
`.sms` / `.gg` / `.sg`, `--region`, `--console`).

- [ ] **Step 1:** `gbaview` opens these ROMs through `machine_*` (window sized to the console's picture × 3), the TV
  system and region from the file name like the test runner, `--tv`, `--region`, `--console` to force them; the
  no-sound timer already uses `machine_fps`. Claude's own check: `bash tools/dev.sh view tests/own_roms/sms_demo.sms`
  shows the picture; Waternet (Master System) plays with sound at 59.9227 Hz; `scorched_(Europe).sms` runs at 50 Hz
  (the window's frame counter; or the test runner's `--wav` length = frames ÷ 49.7015 seconds); Tunnel (Game Gear) and
  Cheril Perils (SG-1000) play.
- [ ] **Step 2:** `gbabench` runs these scenes through `machine_*`: the TV system and region from the ROM name, "×
  real time" from `machine_fps`. Add scenes to `tests/bench/scenes.txt`: `sms_demo`, `sms_waternet`,
  `sms_scorched_pal` (`homebrew/scorched_(Europe).sms`), `gg_tunnel`, `gg_waternet`, `sg_cheril_perils` — the
  homebrew ones once Task 15's downloads are in (fetch them now if not yet: their `HOMEBREW` entries move into this
  task).
- [ ] **Step 3: The speed stand-in** (spec §5.7): on a quiet PC (the phone emulator off) `bash tools/dev.sh bench
  --runs 3` → every Master System, Game Gear and SG-1000 scene ≥ **1.5 × the slowest GBA scene's** frames per second in
  the same run; GBA scenes within the 97 % floors; NES scenes within 97 % of their last bench. Record the numbers in
  PROGRESS.md. A miss: profile with `gbabench --profile` and `tools/bench/profile_report.py` (ask before installing
  anything) and fix before going on — every hash unchanged.
- [ ] **Step 4:** Commit `tools: the viewer and the bench play Master System, Game Gear and SG-1000 games`.

### Task 15: The game check — homebrew; 20a exit

**Files:** modify `tools/game_check.py`, `tools/test_game_check.py`, `tests/games/games.txt`,
`tools/fetch_test_roms.py`, `tests/bench/scenes.txt`; docs.

- [ ] **Step 1:** `game_check.py` accepts `.sms`, `.gg` and `.sg` (and a zip holding one; extra non-game files in the
  zip are fine, two game files are not); these games keep their own file name in the run (`run_file_name`), so the TV
  system and region come from it; L / R / CW / CCW are refused for them as for Game Boy games; contact sheets keep the
  console's shape (160×144 for the Game Gear). Tool tests first (`python tools/test_game_check.py`).
- [ ] **Step 2: Homebrew.** Pin in `fetch_test_roms.py`'s `HOMEBREW` (URL, size, SHA-256, downloaded twice) every
  homebrew game of the table above not pinned yet — local names `Waternet.Sega.Master.System.zip`,
  `Waternet.Sega.Game.Gear.zip`, `river_strike.0.10.sms.zip`, `scorched_(Europe).sms`, `tunnel.gg`,
  `cheril_perils_ntsc.sg`, `jet_paco_ntsc.sg` — with a comment naming each licence (MIT, GPL-3.0, LGPL-3.0). List them
  in `tests/games/games.txt` (`sms_waternet`, `sms_river_strike`, `sms_scorched_pal`, `gg_waternet`, `gg_tunnel`,
  `sg_cheril_perils`, `sg_jet_paco`) with the standard button script (`200-5400/40:A,900-5400/700:START,…` as the NES
  entries; check that START does not keep a Master System game paused: it is the Pause button there — use button 1 / 2
  to start those games). No commercial titles.
- [ ] **Step 3:** `bash tools/dev.sh games` → look at every new contact sheet (status bars steady, no garbage lines,
  sprites where expected; Game Gear pictures 160×144) and probe every sound file with `tools/wav_probe.py` (no silence
  or clipping; the length = frames ÷ the game's fps; Scorched at 49.7015). Anything wrong is a core bug: fix it
  test-first. Then `games --lock` each new game; `games --check` → all pass (47 + 7).
- [ ] **Step 4: Exit checks:** `bash tools/dev.sh test` (all, the slow exercisers included), `games --check`, `bench
  --runs 3` (the 1.5× stand-in, the GBA floors, NES within 97 %), `bash tools/dev.sh apk`, `python
  tools/public_scan.py --history` clean, `ponytail-review` of the whole branch diff, fix what it finds.
- [ ] **Step 5: Documents:** PROGRESS.md (20a done; a results table of every test-ROM group: passed / time-boxed and
  why; the speed numbers; Next = write 20b's plan), this plan's boxes, the spec's status line and §10.1, `CLAUDE.md` key
  files, the parent spec §10 row 20, `docs/BUILDING.md` layout (`core_sms/`), `third_party/README.md` untouched. README
  is **not** changed yet (the app cannot play these games until 20b).
- [ ] **Step 6:** Commit `milestone 20a done: the Master System, Game Gear and SG-1000 core on the PC`. Stay on branch
  `milestone-20` (20b continues there; it merges into `main` with 1.6.0).

## Self-review notes

- Spec §5.1 → Tasks 1 (API, sizes, CRC), 5 (machine layer), 7 (picture sizes, the GG window), 10 (sound path); §5.2 →
  Tasks 2–3 (+ the port-access cycles for Task 6's catch-up); §5.3 → Tasks 6–9, 11 (+ the palette script in Task 9);
  §5.4 → Task 10; §5.5 → Tasks 1 (sizes, copier header, game id), 4 (types, RAM, save rules, SG-1000 RAM), 12 (save
  file round trips); §5.6 → Task 1 (the name rules, pinned lists), Task 4 (the region answers), Task 11 (PAL), Task 12
  (a state keeps its TV system); §5.7 → Tasks 12, 14; §5.8 → Task 5 (kinds, detection, `machine_sms`), Task 14 (bench,
  viewer), Task 15 (game check). The app's side (the TV system row, `Console`, layouts, the RA hash, box art) is 20b.
- §10.1 → unit tests in every task; ZEXDOC / ZEXALL Task 5; FluBBa's VDP test and the SMS Test Suite Tasks 8, 10, 11;
  the 240p Test Suite: none exists for these consoles — the SMS Test Suite stands in (the downloads table); our own
  test ROMs Task 12 (Codemasters, Korean, the Sega mapper's RAM and a save, the GG stereo register, the region
  answers); homebrew (3 Master System — one at 50 Hz —, 2 Game Gear, 2 SG-1000) Task 15 and the bench Task 14; the
  viewer at both rates Task 14; the other consoles unchanged in every task's checks.
- Decided here (spec §12, builder's calls): power-on memory all zero, registers as SMS Power!'s BIOS-state page; the
  game id covers the copier header; the save size from what the game used (8 / 16 / 32 KiB); Korean only before any
  Sega-mapper write and with RAM off; SG-1000 extra RAM by ROM size plus a CRC-only table; the 240-line mode shows lines
  24–215; the frame ends at line 192; `dev.sh test` runs the slow exercisers in `build/release`; the cheat type
  numbers 0–3; the name tag lists in Task 1.
- Not in 20a (spec): the RetroAchievements MD5 glue and the box-art lists (20b); the TV system row and the region
  in the app (20b).
