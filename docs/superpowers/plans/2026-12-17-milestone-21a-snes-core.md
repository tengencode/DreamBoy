# Milestone 21a — The SNES Core on the PC (Plain and DSP-1 Cartridges) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task by task
> (inline, one task per new session — `CLAUDE.md`; never subagent-driven). Steps use checkbox (`- [ ]`) syntax for
> tracking.

**Goal:** A fifth emulator core, `snescore`, that plays plain and DSP-1 SNES cartridges on the PC at 60.0988 Hz (NTSC)
and 50.0070 Hz (PAL), proven by public test ROMs, our own test ROMs, free homebrew games and the user's games. It sits
behind the machine layer the PC tools already use, and nothing changes for GBA, Game Boy, Game Boy Color, NES, Master
System, Game Gear or SG-1000.

**Architecture:** `core_snes/` is a plain-C library beside the other cores, with an `snes_*` API shaped like `sms_*`.
Time is counted in master clocks (NTSC 21,477,272 Hz). The 65816 runs whole instructions and adds each access's 6, 8
or 12 clocks. Everything else is caught up to the CPU's clock where the CPU can see it (`snes_sync`): the picture
chip and HDMA before every `$21xx` access and at line events, the sound processor before every `$2140–$217F` access,
DSP-1 before its ports, and all of them at each line's end. No event scheduler. The picture is drawn line by line at
the line's display start, and the sound chip makes 32,000 samples a second, converted to 32,768. Both processors are
written once as **template headers** (`w65816.h`, `spc700.h`) that an includer instantiates with its own bus macros.
The main CPU, the SA-1 in 21b and the flat-memory test harnesses all use the same source. `machine/` learns
`MACHINE_SNES`, `machine_snes` and the X / Y buttons.

**Tech Stack:** C11 (clang, llvm-mingw on the PC), CMake + Ninja via `bash tools/dev.sh`, the in-house unit harness
(`tests/unit/test.h`), CTest, Python 3 for the fetch, check, table and ROM-building scripts.

**Spec:** `docs/superpowers/specs/2026-12-17-milestone-21-snes-design.md` (§2, §4, §5.1–§5.7, §5.10, §5.11, §9,
§10.1, §11–§13). Read it with this plan. Models: the 20a plan `docs/superpowers/plans/2026-12-13-milestone-20a-sms-core.md`
and `core_sms/` (the newest core and the closest model), the 19a plan and `core_nes/`.

## Global Constraints

- Test-first; one commit per task. Commit messages end with the Co-Authored-By trailer that the session's attribution
  names.
- Invoke the `ponytail` skill before writing code, and `ponytail-review` on each finished task's diff.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, the status table, Next, Last updated)
  and check that no document is stale. Reply in the caveman skill's style. When a task is done and committed, start
  the next task in its own new session (`CLAUDE.md`).
- **Public-safe:** no commercial game titles or personal details in tracked files, code comments, CRC tables, test
  names or commit messages. Test data uses made-up names, and the user's games are "game H", "game I" and so on.
  Several public test ROMs carry franchise words in their file names; those files are never fetched or named (the
  lists below leave them out). Run `python tools/public_scan.py` before each commit; it must say `clean`.
- **No ROMs committed** except our own hand-built test ROMs (`tools/build_snes_test_roms.py`). Downloads go only
  through `tools/fetch_test_roms.py`, pinned by SHA-256: download twice, compare, then pin, as for the other cores.
  The user OK'd every download in the table below on 2026-12-17 (spec §13 step 2), so they need no stop.
- **Written from public hardware documentation**, not from other emulators' code. The sources are the SNESdev wiki
  (`https://snes.nesdev.org/wiki/`, CC0: Timing, Memory map, ROM header, DMA, HDMA, Mode 7, S-SMP, SPC-700, S-DSP,
  BRR samples, DSP envelopes, DSP-1), nocash's fullsnes (`https://problemkaputt.de/fullsnes.htm`), anomie's documents,
  the WDC 65C816 data sheet, and the test ROMs' own notes. Each constant taken from a page names that page in a comment.
  The only exception is the S-DSP interpolation table's generating formula (Task 14; credited).
- `core_snes/` depends only on libc and `core_common/`. It uses no OS calls, threads or files, and allocates heap only
  at create, load and rewind setup. It never crashes or reads out of bounds on anything a game or a broken file does.
  The sanitizer build is the judge: `bash tools/dev.sh unit` runs it. **The harness does not fail on UBSan reports**,
  so grep the log for `runtime error`.
- **Picture:** BGR555 `uint16_t`, always **256×224** (spec §5.4). **Sound:** stereo int16 at **32,768 Hz**.
  **Clocks:** NTSC master **21,477,272 Hz**, 262 lines of 1,364 clocks, with the 1,360-clock short line (V = 240) in
  every other frame when interlace is off: 357,368 / 357,364 clocks a frame, **60.0988 Hz** on average. PAL
  **21,281,370 Hz**, 312 lines of 1,364 clocks (the long line exists only with interlace on): 425,568 clocks, **50.0070
  Hz**. The sound side runs at **1,024,000 Hz** (SPC700) and **32,000 Hz** (DSP samples), kept against the master clock
  in integers.
- **The other consoles must not change.** `bash tools/dev.sh test` keeps every existing test passing (on 2026-12-17:
  unit 957, CTest 476 + 2 slow), `bash tools/dev.sh games --check` gives 54/54 and `bash tools/dev.sh bench --check`
  gives ok. GBA PC speed stays within the 97 % floors in PROGRESS.md Notes, and the NES and Sega scenes within 97 % of
  a bench run in the same session before this milestone's first core change (Task 1 Step 7 records it). The other
  cores' state formats do not change by one byte.
- `machine_kind_t` gets `MACHINE_SNES = 8` **at the end** (the numbers the app already uses stay).
- Build and test only through `bash tools/dev.sh <configure|build|unit|test|run|release|bench|games|view>`. The unit
  filter is a substring: every test of this plan is named `snes_…` (`machine_…` for the machine layer), so
  `bash tools/dev.sh unit snes_` runs this core's tests. The full `unit` + `test` run takes 5–25 minutes: run it in the
  background.
- Branch `milestone-21` (Task 1 creates it from `main`). 21a ends on it unmerged; 21b, 21c and 21d continue there, and
  21d merges it into `main` with 1.7.0.
- **No speed gate in 21a** (spec §5.10). The bench numbers are recorded against the table (PC fps for 60 Hz games:
  plain and DSP-1 floor ≈ 1,080, aim ≈ 1,620). The code is written to be fast from the start: tile rows decoded
  whole, hidden layers skipped, sound made in batches, and `WAI` / `STP` / SMP `SLEEP` skipping to the next event.

## Review Focus

1. **A file that lies about itself:** sizes 0, 1, 32 KiB − 1, 8 MiB + 1 and 8 MiB + 513; 512 bytes alone; 32 KiB +
   512 (a copier header); sizes that are not a power of two (96 KiB, 478 KiB, 3 MiB, 6 MiB); a header with map byte
   0xFF, ROM-size byte 0xFF, RAM-size byte 0x0F, a reset vector of $0000 or pointing at zeros; every candidate header
   place past the file's end; a `.sfc` whose bytes pass the Game Boy header's size and checksum test. Each is refused
   with `SNES_ERR_ROM`, or loaded with mirrored banks and a RAM size clamped to 128 KiB, and nothing reads outside a
   buffer. The ending `.sfc` / `.smc` wins over a Game Boy or GBA header without its logo. Tests: Task 1
   `snes_load_sizes`, `snes_header_garbage`; Task 8 `machine_detect_snes`.
2. **Address arithmetic at its edges:** every bank $00–$FF at offsets $0000, $1FFF, $2000, $5FFF, $6000, $7FFF,
   $8000 and $FFFF in all four layouts, with cartridge RAM of 0, 2 KiB and 128 KiB; a DMA whose A-bus address runs
   off $FFFF (it wraps in its bank) with a byte count of 0 (= 65,536); an HDMA table running over a bank's end, and an
   indirect HDMA bank; the VRAM address at $7FFF with each remap mode; OAM past 544 bytes; CGRAM past 512 bytes;
   mode 7 coordinates at ±32,767 with each wrap mode; direct-page and stack wrapping in emulation mode. None of these
   gives a sanitizer report, and each reads the right byte. Tests: Task 5 `snes_map_every_bank`, Task 7
   `snes_ppu_port_wraps`, Task 9 `snes_dma_wraps`, `snes_hdma_table_wraps`, Task 12 `snes_mode7_extremes`.
3. **A save state or save file from somewhere else:** another ROM, the other TV system, truncated at every chunk
   boundary, one byte short, a chunk length changed; field values set to their largest (VRAM address 0xFFFF, the DMA
   and HDMA counters and table addresses, SMP timer targets and counters, DSP voice BRR addresses and envelope
   levels, the echo pointer and length, the converter's phase, the DSP-1 command state, `V` past the frame's last
   line). Each is refused with the machine unchanged, or made safe. Save files of 0, 1, 2 KiB − 1, odd lengths and
   256 KiB + 1 bytes are taken forgivingly. Tests: Task 15.
4. **A game that never lets go:** `STP`; `WAI` with every interrupt off; eight DMA channels of 65,536 bytes each
   (about 4.2 M master clocks, more than ten frames); HDMA on every line of every frame; an NMI handler that never
   reads `$4210`; an IRQ held low; forced blank for 600 frames; interlace switched on and off; the SMP's `SLEEP` and
   `STOP`. In each case `snes_run_frame` still returns once a frame at the frame's clocks (± one instruction), and sound
   keeps coming (silence where nothing plays). Tests: Task 6 `snes_frame_always_ends`, Task 9
   `snes_dma_longer_than_frame`, Task 13 `snes_smp_stop_frame_returns`.
5. **A name and a header that disagree about the TV system:** a valid header with country 0x02 named "Game (USA)" is
   PAL; country 0x01 named "Game (Europe)" is NTSC; country 0x10 (Brazil, 60 Hz) and 0x0D (Korea) are NTSC; 0x11
   (Australia) is PAL. An invalid header falls back to the NES rules for name tags: "(Europe)" is PAL, while "Europe
   Quest (USA)" and an untagged name are NTSC. `NULL` names are handled. Tests: Task 1 `snes_tv_auto_rules`.

## The downloads (confirmed while planning, 2026-12-17; all free, none committed)

Each was downloaded once while planning; the builder downloads each again and pins only when both copies match. The
SHA-256 values are the planning session's, for the builder to compare.

| What | Source (pinned) | Size | Licence / note | Into |
|---|---|---|---|---|
| gilyon's snes-tests v1.4 (`cputest-full.sfc`, `cputest-basic.sfc`, `spctest.sfc` and their `tests-*.txt`) | `https://github.com/gilyon/snes-tests/releases/download/v1.4/snes-tests.zip` | 332,030 (SHA-256 `c3a39e15a9f3789fe143e54dfa035c988204576eafacf97df8ff3546a917c5e9`) | MIT | `tests/roms/snes/gilyon/` |
| SingleStepTests 65816, a **sample**: the first 131,072 bytes of each of the 512 files `v1/XX.{e,n}.json` (HTTP Range; about 200–290 whole tests per file), converted; the four `MVN` / `MVP` files (`44`, `54`) whole, as one of their tests can pass 128 KiB (Task 3) | `https://raw.githubusercontent.com/SingleStepTests/65816/307c63f5673c8c6b861c52f71ddb89212a227480/v1/…` | 110,640,530 bytes fetched (of 2.76 GB) | MIT | `tests/roms/snes/sst/65816.txt` |
| SingleStepTests SPC700: all 256 files `v1/XX.json` (1,000 tests each), converted | the repository archive at commit `67d15f492b2740964abd4efd1229e0ec9c342228` | 16,130,858 (zip; pinned by its files' sums, not the zip's) | MIT | `tests/roms/snes/sst/spc700.txt` |
| undisbeliever's snes-test-roms release 20210217 (29 ROMs: INIDISP, HDMAEN, DMA-bug and HDMA-glitch tests) | `https://github.com/undisbeliever/snes-test-roms/releases/download/v20210217/snes-test-roms-20210217.zip` | 45,715 (`00945927bee494317663accaeb21d854b6cdfef674813e6c119877a8eeacb1c4`) | Zlib | `tests/roms/snes/undisbeliever/` |
| PeterLemon's SNES programs (the files listed in Task 8 Step 5, each with its reference `.png`) | `https://raw.githubusercontent.com/PeterLemon/SNES/350b394e86ec5d62f600b5cbf64cdce3721bb6ef/…` | ≈ 3 MiB | free to download, no licence stated | `tests/roms/snes/peterlemon/` |
| higan's snes-test-roms collection (GitHub mirror of `gitlab.com/higan/snes-test-roms`), the files listed in Task 8 Step 5: blargg's SPC tests (`spc_smp`, `spc_timer`, `spc_mem_access_times`, `spc_dsp6`) and his 65816 ADC/SBC tests, Sour's `op_timing_test_v2` / `dma_irq_test` / `timing_test`, the multiply / divide tests, byuu's `test_*` set | `https://raw.githubusercontent.com/peteward44/higan-snes-test-roms/8223a0807f2b467a9923bbe455917c51d10aa26e/…` | ≈ 4 MiB | free to download; blargg's and the others' state no licence | `tests/roms/snes/higan/` |
| The 240p Test Suite 1.03, NTSC and PAL builds (header country 01 / 02) | `https://downloads.sourceforge.net/project/testsuite240p/OldFiles/SNES_SFC/240pSuite-SNES-1.03.zip` and `…/240pSuite-SNES-PAL-1.03.zip` | 270,000 (`e503ae6ae740a217692ff395f3f31a5f89d365615a28c9644455acb1f0c651c0`) / 270,008 (`d9f42389f2f678f7979f818986a509dd34a6b8b66f2307264bcaa82d904d84f9`) | GPL-2.0 (Artemio Urbina) | `tests/roms/snes/240p/` |
| Gothicvania Cemetery (LoROM, 512 KiB) | `https://github.com/donth77/snes-homebrew/releases/download/v1.0.0/gothicvania.sfc` | 524,288 (`11d32045c69839309490676fe2dd46e3385806f79c8dad279c2d1f4ffa6027df`) | MIT | `tests/roms/homebrew/` |
| Castle Platformer v1.04 (LoROM FastROM, 128 KiB, in a zip) | `https://github.com/undisbeliever/castle_platformer/releases/download/v1.04/Castle.Platformer.v1.04.zip` | 39,237 (`e75da7af6f3a1bd10c21cf4324d0c4321271ce3b9ef3408b2dc2db9cb05f9159`) | MIT | `tests/roms/homebrew/` |
| Pink Wall (LoROM, 1 MiB) | `https://raw.githubusercontent.com/BrunoRNS/pinkwall-showcase/eec1b62f0b1f248b4119ced2cf4ec299ff1f3352/PinkWall.sfc` | 1,048,576 (`c25a17c65669fe1e42de535790ae2a03176e26b6b8432bfe568ffde824142ddc`) | GPL-3.0 | `tests/roms/homebrew/` |
| Bot Manager v1.1 (LoROM, battery RAM 8 KiB: the homebrew save test) | `https://github.com/waterys419/bot-manager/releases/download/v1.1/bot-manager.sfc` | 524,288 (`ccd2939364b9eb9c7498144b439e1ca7d08a5b904f614eeda5af76ae2c4dc637`) | MIT | `tests/roms/homebrew/` |
| nesdoug's SNES example 12 (LoROM FastROM, checksum left 0: a careless header) | `https://raw.githubusercontent.com/nesdoug/SNES_12/HEAD/SNES_12.sfc` (pin the commit: `gh api repos/nesdoug/SNES_12/commits --jq '.[0].sha'`) | 262,144 (`185b2096ef1055c9ed9ff78828bb24bad3d52f0511530f50cbbb18d1fbb25b34`) | MIT | `tests/roms/homebrew/` |

Total about 135 MiB, well under the 510 MB the spec allowed. The 65816 data is a sample because 200 or more cases per
opcode and mode cover every addressing path; the remaining 2.7 GB would add time, not coverage. **Not taken:**
the full 65816 repository; Space Rescue Squad and River City Quest (their game content is not under a free licence);
tepples' "Telling LYs?" (it tests input timing inside a frame, which our frame-step input cannot do by design);
VitorVilela7's speed test (SA-1, 21b). **PeterLemon's GSU tests** come with 21b.

---

## File map

| Path | Holds |
|---|---|
| `core_snes/CMakeLists.txt` | target `snescore` (static), `-Wall -Wextra -Wno-unused-parameter`, IPO in Release (as `smscore`) |
| `core_snes/include/snes.h`, `snes_debug.h` | the public API; the test and tool API |
| `core_snes/src/snes_internal.h` | `struct snes` and every component struct; the timing rows |
| `core_snes/src/snes.c` | create / load / reset / run_frame / keys / info; `snes_sync` (the catch-up); the TV system rules |
| `core_snes/src/cart.c` | sizes, copier header, CRC, mirroring padding, header scoring, layouts, chips, RAM sizes, the DSP-2/3/4 CRC table, the save file |
| `core_snes/include/w65816_regs.h`, `spc700_regs.h` | `w65816_regs_t` and `spc700_regs_t`, shared by every instance and by `snes_debug.h` |
| `core_snes/src/w65816.h` | **the 65816 as a template** (see "Templates" below): all opcodes, both modes, interrupt entry |
| `core_snes/src/cpu.c` | the main CPU instance: the bus with access speeds, NMI / IRQ lines, `WAI` / `STP` |
| `core_snes/src/bus.c` | the memory map of each layout, WRAM and `$2180–$2183`, the `$42xx` / `$43xx` registers, multiply / divide, joypads, open bus |
| `core_snes/src/timing.c` | lines, frames, H / V counters, the line events (refresh, HDMA point, draw point, IRQ, NMI, auto-joypad) |
| `core_snes/src/dma.c` | DMA (resumable) and HDMA |
| `core_snes/src/ppu.c` | the picture chip's registers, memory ports, latches, status, the mode 7 multiplier |
| `core_snes/src/ppu_draw.c` | the line renderer: backgrounds, sprites, windows, colour math, the 256-wide output |
| `core_snes/src/ppu_mode7.c` | mode 7 and EXTBG |
| `core_snes/src/spc700.h` | **the SPC700 as a template** |
| `core_snes/src/apu.c` | the SMP instance: 64 KiB of sound RAM, the timers, the ports, the start-up program, the catch-up |
| `core_snes/src/ipl.c` | our own 64-byte start-up program, hand-assembled with a comment per instruction |
| `core_snes/src/dsp.c` | the S-DSP: voices, BRR, interpolation, envelopes, noise, pitch modulation, echo, output |
| `core_snes/src/gauss.c` | the 512 interpolation weights, written by `tools/gen_snes_gauss.py` (do not edit by hand) |
| `core_snes/src/resample.c` | 32,000 → 32,768 Hz |
| `core_snes/src/dsp1.c`, `dsp1_tables.c` | the DSP-1 commands and ports; its tables, written by `tools/gen_snes_dsp1_tables.py` |
| `core_snes/src/state.c`, `cheats.c`, `ra_view.c`, `snes_debug.c` | save states and rewind; cheats; the RetroAchievements view; `snes_debug_*` |
| `tests/unit/test_snes_*.c`, `snestestutil.c/.h` | unit tests (`unit_tests` links `snescore`); `w65816_flat.c`, `spc700_flat.c`: the flat-memory instances for the single-step data |
| `tests/snes_tests.json` | the test-ROM list for CTest (name, rom, mode, expect / hash, frames, keys, tv, text_base, slow) |
| `tools/build_snes_test_roms.py` | our own test ROMs → `tests/own_roms/snes_demo.sfc`, `snes_hirom.sfc`, `snes_hires.sfc`, `snes_dsp1.sfc` |
| `tools/gen_snes_gauss.py`, `tools/gen_snes_dsp1_tables.py` | the generated tables (`--check` compares them with the C file) |

### Templates (spec §12: how one 65816 source serves the CPU and the SA-1)

`w65816.h` has no include guard. The includer defines these macros before it and `#undef`s them after:
`W65_FN(name)` (the prefix of the functions made, e.g. `snes_cpu_##name`), `W65_CTX` (the context type),
`W65_REGS(c)` (an lvalue `w65816_regs_t`), `W65_READ(c, addr24)` (one bus read; the includer counts its time),
`W65_WRITE(c, addr24, v)`, `W65_IDLE(c)` (one internal cycle) and `W65_POLL(c)` (called where the chip samples its
interrupt lines, before an instruction's last cycle; it may be empty). It produces `static int W65_FN(step)(W65_CTX *c)`
(one instruction or one interrupt entry; returns the bus and idle cycles it used) and `static void W65_FN(reset)(W65_CTX*)`;
interrupts enter inside `step` from the `nmi_edge` / `irq_line` the includer sets (Task 3's ruling: no separate
`interrupt` function). `spc700.h` follows the same pattern with
`SPC_FN`, `SPC_CTX`, `SPC_REGS`, `SPC_READ`, `SPC_WRITE` and `SPC_IDLE`, and makes `SPC_FN(step)` and
`SPC_FN(reset)`. The functions are `static`, so each instance is compiled into its own file and inlined there: `cpu.c`
and `tests/unit/w65816_flat.c` now, `sa1.c` in 21b.

```c
typedef struct {              /* include/w65816_regs.h */
    uint16_t a, x, y, s, d, pc;
    uint8_t pbr, dbr, p;      /* p: N V M X D I Z C */
    bool e;                   /* emulation mode */
    bool wai, stp;            /* waiting for an interrupt; stopped until reset */
    bool nmi_edge, irq_line;  /* set by the includer */
    bool irq_delayed;         /* the instruction just run was CLI / SEI / PLP / REP / SEP whose I change waits one instruction */
} w65816_regs_t;
```

## The public API (`core_snes/include/snes.h`): fixed here, built up task by task

```c
typedef struct snes snes_t;
typedef enum { SNES_OK = 0, SNES_ERR_ROM, SNES_ERR_UNSUPPORTED_CART, SNES_ERR_NOMEM, SNES_ERR_STATE,
               SNES_ERR_CHEAT } snes_err_t;
enum { /* the GBA_KEY_* bits where they exist, so machine_set_keys passes them through; X and Y above the app's bits */
    SNES_KEY_A = 1 << 0, SNES_KEY_B = 1 << 1, SNES_KEY_SELECT = 1 << 2, SNES_KEY_START = 1 << 3,
    SNES_KEY_RIGHT = 1 << 4, SNES_KEY_LEFT = 1 << 5, SNES_KEY_UP = 1 << 6, SNES_KEY_DOWN = 1 << 7,
    SNES_KEY_R = 1 << 8, SNES_KEY_L = 1 << 9, SNES_KEY_X = 1 << 14, SNES_KEY_Y = 1 << 15 };
typedef enum { SNES_NTSC = 0, SNES_PAL = 1 } snes_tv_t;
#define SNES_WIDTH 256
#define SNES_HEIGHT 224
#define SNES_AUDIO_RATE 32768
#define SNES_NTSC_MASTER_HZ 21477272
#define SNES_PAL_MASTER_HZ 21281370
#define SNES_MIN_ROM 0x8000u
#define SNES_MAX_ROM (8u << 20)

snes_t *snes_create(void);                       /* NULL: no memory */
void snes_destroy(snes_t *s);
void snes_set_tv(snes_t *s, snes_tv_t tv);       /* for the next load / reset; NTSC until set */
snes_tv_t snes_tv(const snes_t *s);
double snes_fps(const snes_t *s);                /* 21477272 / 357366 or 21281370 / 425568 */
/* Spec §5.11: the valid header's country byte (PAL: 0x02-0x0C and 0x11; NTSC: anything else); with no valid
 * header, the NES's European name tags (the same list and rules as nes_timing_auto's name part); else NTSC. */
snes_tv_t snes_tv_auto(const uint8_t *rom, size_t size, const char *name);
bool snes_header_valid(const uint8_t *rom, size_t size); /* machine_detect: checksum pair and map byte right */
snes_err_t snes_load_rom(snes_t *s, const uint8_t *rom, size_t size); /* copies; powers on; unchanged on an error */
void snes_reset(snes_t *s);                      /* power off and on; nothing without a game */
void snes_run_frame(snes_t *s);                  /* see Task 6 */
void snes_set_keys(snes_t *s, uint16_t pressed); /* player 1, SNES_KEY_*; port 2 is a pad with nothing pressed */
const uint16_t *snes_framebuffer(const snes_t *s);
size_t snes_audio_read(snes_t *s, int16_t *out, size_t max_frames);
uint32_t snes_rom_crc32(const snes_t *s);        /* of the whole file, a copier header included */
const char *snes_title(const snes_t *s);         /* the header's title, trailing spaces trimmed (the app uses the file name) */
const uint8_t *snes_wram(const snes_t *s);       /* 128 KiB */

size_t snes_save_size(const snes_t *s);          /* the cartridge RAM when it has a battery, else 0 */
size_t snes_save_write(const snes_t *s, uint8_t *buf, size_t cap);
void snes_save_read(snes_t *s, const uint8_t *data, size_t size); /* forgiving: what fits, the rest 0xFF */
int snes_save_dirty(snes_t *s);

typedef enum { SNES_CHEAT_AUTO = 0, SNES_CHEAT_PAR = 1, SNES_CHEAT_GAME_GENIE = 2, SNES_CHEAT_RAW = 3 } snes_cheat_type_t;
snes_cheat_type_t snes_cheat_check(const char *text, snes_cheat_type_t type, int *bad_line);
snes_err_t snes_cheats_set(snes_t *s, const char *const *texts, const snes_cheat_type_t *types, size_t count);
uint32_t snes_ra_peek(const snes_t *s, uint32_t address, uint8_t *buffer, uint32_t count);

size_t snes_state_size(const snes_t *s);
size_t snes_state_save(const snes_t *s, void *buf, size_t cap);
snes_err_t snes_state_load(snes_t *s, const void *buf, size_t len);
snes_err_t snes_rewind_configure(snes_t *s, size_t budget_bytes, int interval_frames);
int snes_rewind_step_back(snes_t *s);
```

`snes_debug.h` (tests and tools): `snes_debug_cpu(const snes_t*)` → `const w65816_regs_t*`,
`snes_debug_set_cpu(snes_t*, const w65816_regs_t*)`, `uint8_t snes_debug_peek(const snes_t*, uint32_t addr24)` (the
CPU's view, no side effects), `void snes_debug_step(snes_t*)` (one CPU instruction, interrupt entry or `WAI`
wake-up check, with its catch-up), `uint64_t snes_debug_clock(const snes_t*)` (master clocks since power-on),
`void snes_debug_pos(const snes_t*, int *v, int *hclock)`, `uint64_t snes_debug_frames(const snes_t*)`,
`uint8_t snes_debug_read(snes_t*, uint32_t addr24)` / `void snes_debug_write(snes_t*, uint32_t, uint8_t)` (a bus
access now, with its side effects), `const uint8_t *snes_debug_vram / cgram / oam / aram / dsp_regs(const snes_t*)`,
`const spc700_regs_t *snes_debug_smp(const snes_t*)`, `const snes_cart_info_t *snes_debug_cart(const snes_t*)`,
`bool snes_cart_parse(const uint8_t *rom, size_t size, snes_cart_info_t *out)` (pure; `rom` without a copier header).

```c
typedef enum { SNES_MAP_LOROM, SNES_MAP_HIROM, SNES_MAP_EXLOROM, SNES_MAP_EXHIROM } snes_map_t;
typedef enum { SNES_CHIP_NONE, SNES_CHIP_DSP1, SNES_CHIP_SUPERFX, SNES_CHIP_SA1, SNES_CHIP_OTHER } snes_chip_t;
typedef struct {
    snes_map_t map; snes_chip_t chip;
    bool fastrom, battery, pair_ok;  /* pair_ok: checksum ^ complement == 0xFFFF */
    uint32_t header_at;              /* in the file without its copier header */
    uint32_t ram_size;               /* bytes, 0..128 KiB (21b: up to 512 KiB for Super FX, 256 KiB SA-1) */
    uint8_t country;
    char title[22];
} snes_cart_info_t;
```

Machine layer additions (`machine.h`): `MACHINE_SNES` after `MACHINE_SG`; `struct snes *machine_snes(machine_t*)`;
`machine_set_keys` passes bits 14–15 to the SNES only (`& 0xC3FF`), and `& 0x3FF` to the GBA (unchanged for the
others: they take the low 8 bits). `machine_detect`: the existing content checks first, but for a file named `.sfc` /
`.smc` the GBA and Game Boy checks count only with their logo (as for the Sega endings); then the endings (`.sfc`,
`.smc` → `MACHINE_SNES`); then the Sega header; then, nameless, `snes_header_valid`. `machine_width` / `height` 256 ×
224; `machine_fps` → `snes_fps`; `machine_title` `""` (the app uses the file name); rumble, tilt and look do nothing;
`machine_cheat_check(MACHINE_SNES, …)` → `snes_cheat_check`. The TV system is the caller's:
`snes_set_tv(machine_snes(m), snes_tv_auto(rom, size, name))` before `machine_load_rom`.

---

### Task 1: The library skeleton, the cartridge, the TV system

**Files:** create `core_snes/CMakeLists.txt`, `core_snes/include/snes.h`, `snes_debug.h`, `core_snes/src/snes_internal.h`,
`snes.c`, `cart.c`, `snes_debug.c`, `tests/unit/snestestutil.c/.h`, `tests/unit/test_snes_cart.c`, `test_snes_tv.c`;
modify the root `CMakeLists.txt` (`add_subdirectory(core_snes)` after `core_sms`), `tests/unit/CMakeLists.txt` (link
`snescore`, include `core_snes/src`), `platform/android/CMakeLists.txt` (`add_subdirectory` of `core_snes`, so the APK
still builds once `machine` links it in Task 8), `.gitignore` (`*.sfc`, `*.smc`, `!tests/own_roms/*.sfc`).

**Interfaces — produces:** `snes_create` / `destroy` / `load_rom` (cartridge part only: `reset` is empty until Task 5),
`snes_rom_crc32`, `snes_title`, `snes_set_tv` / `snes_tv` / `snes_fps` / `snes_tv_auto`, `snes_header_valid`,
`snes_cart_parse`, `snes_debug_cart`; internal: `s->rom` (the file without a copier header, **padded to the next power
of two by the boards' mirroring rule**, so `rom[addr & rom_mask]` is always in bounds), `rom_mask`, `s->sram` (sized
from the header, filled with 0xFF), `sram_mask`. Test helper `uint8_t *snestu_rom(snes_map_t map, size_t kib, uint8_t
chip, uint8_t ram_byte, size_t *size)`: a ROM with a valid header at its layout's place (map byte, sizes, checksum
pair, reset vector $8000 → `STP`), and the byte at offset $0000 of every 32 KiB (LoROM / ExLoROM) or 64 KiB (HiROM /
ExHiROM) bank set to its bank number. The caller frees it.

Decided here (spec §12): the **header scoring**. At each place inside the file (LoROM $7FC0, HiROM $FFC0, ExHiROM
$40FFC0 and ExLoROM $407FC0; check both against the SNESdev wiki's "Memory map" and "ROM header" pages), the score is
the sum of: +4 when checksum ^ complement == $FFFF; +2 when the map byte's low nibble fits the place (LoROM 0 or 2,
HiROM 1, ExHiROM 5, ExLoROM 0 or 2 in a file over 4 MiB); +1 when the ROM-size byte is 8–13 and 1 KiB << it is at
least the file's size; +2 when the reset vector (+$3C in the header block) is ≥ $8000; +1 when the reset target's first
byte is one of `78 18 5C C2 E2 4C 9C A9 20 22 4B 8B` (SEI, CLC, JML, REP, SEP, JMP, STZ, LDA#, JSR, JSL, PHK, PHB);
+1 when all 21 title bytes are printable ASCII or 0. The highest score wins. On a tie the order is LoROM, HiROM,
ExHiROM, ExLoROM. A 32 KiB file can only be LoROM. **Mirroring:** a size that is not a power of two is split into the
largest power of two plus the rest, and the rest is repeated until the next power of two, recursively (SNESdev wiki,
"ROM header", ROM and RAM sizes). **Chips:** from the `$FFD6` byte, a low nibble of 0–2 means none / RAM / RAM +
battery; 3–6 means a coprocessor with the high nibble choosing which: 0 is DSP, 1 is Super FX (`SNES_CHIP_SUPERFX`,
answered `SNES_ERR_UNSUPPORTED_CART` until 21b), and anything else is other. Map byte $x3 with chip $3x is SA-1
(likewise until 21b). Battery is the low nibble 2, 5 or 6. **The DSP-2 / -3 / -4 table** (CRC-32 of the file
without a copier header, numbers only, read from the No-Intro list while planning): `0x7A1BA194`, `0xAA79FA33`
(DSP-2); `0x4DC3D903` (DSP-3); `0xB9B9DF06`, `0x493FDB13`, `0xA20BE998` (DSP-4). Those are refused as unsupported.
**RAM size:** 1 KiB << byte `$FFD8` (0 = none, clamped at 128 KiB). For Super FX boards it comes from the extended
header's `$FFBD` when `$FFDA` is $33, else 32 KiB (spec §5.6; tested now, used in 21b).

- [x] **Step 0:** `git checkout main && git pull --ff-only` (nothing to pull is fine) and `git checkout -b milestone-21`.
- [x] **Step 1: Failing tests** (`test_snes_cart.c`):
  - `snes_load_sizes` (Review Focus 1): 0, 1, 32 KiB − 1, 512, 8 MiB + 1 and 8 MiB + 513 → `SNES_ERR_ROM`; 32 KiB,
    96 KiB, 478 KiB, 3 MiB, 4 MiB, 6 MiB and 8 MiB → `SNES_OK`; a NULL ROM → `SNES_ERR_ROM`. On an error a loaded
    machine is unchanged (its CRC and its RAM).
  - `snes_copier_header`: 32 KiB + 512 and 1 MiB + 512 → the first 512 bytes skipped (`snes_debug_cart`'s
    `header_at` is the same as without them); 33 KiB (not 512 more than a multiple of 8 KiB) → nothing skipped;
    `snes_rom_crc32` is a bitwise CRC-32 of every byte of the file, header included.
  - `snes_mirroring`: a 96 KiB ROM's 128 KiB image reads `[0–64K, 64–96K, 64–96K]`; 3 MiB → its last MiB twice; 6 MiB →
    the 2 MiB part twice; 478 KiB → reads match the rule at every 2 KiB step.
  - `snes_header_scoring`: each of the four layouts made by `snestu_rom` is found; the same with the checksum pair
    zeroed (careless homebrew: PeterLemon's ROMs) is still found by map byte + reset vector; a LoROM file whose
    HiROM place holds text is LoROM; `fastrom` from map bit 4.
  - `snes_header_garbage` (Review Focus 1): map 0xFF, ROM-size 0xFF, RAM-size 0x0F, reset $0000 → loads as LoROM
    with RAM clamped at 128 KiB, no sanitizer report.
  - `snes_chips`: chip bytes 00 / 01 / 02 → none (RAM, battery as listed); 03 / 05 → DSP-1; 13 / 14 / 15 / 1A → Super
    FX (`SNES_ERR_UNSUPPORTED_CART` for now, `chip` reported); map 23 + chip 35 → SA-1 (likewise); 43, 55, F3, F5,
    F6, F9 → `SNES_ERR_UNSUPPORTED_CART`; a DSP header whose headerless CRC is in the table → `SNES_ERR_UNSUPPORTED_CART`
    (the test builds a file to that CRC by fixing four free bytes; no game's bytes).
  - `snes_ram_size`: RAM bytes 0 / 1 / 3 / 5 / 7 → 0 / 2 / 8 / 32 / 128 KiB; Super FX with `$FFDA` = $33 and `$FFBD`
    = 5 → 32 KiB, 6 → 64 KiB; with no extended header → 32 KiB.
- [x] **Step 2: Failing tests** (`test_snes_tv.c`): `snes_tv_auto_rules` (Review Focus 5, the list above);
  `snes_fps_values` (NTSC within 1e-6 of 21477272 / 357366, PAL of 21281370 / 425568); `snes_title_trimmed`.
- [x] **Step 3:** `bash tools/dev.sh unit snes_` → fails to build.
- [x] **Step 4: Implement.** Power-on memory: WRAM and sound RAM filled with a fixed pattern (decided here: WRAM all
  $55, sound RAM all $00, VRAM / CGRAM / OAM all $00), the same every time (spec §5.2).
- [x] **Step 5:** `bash tools/dev.sh unit snes_` → pass; `bash tools/dev.sh unit` → the old tests still pass.
- [x] **Step 6:** `bash tools/dev.sh apk` → the app still builds.
- [x] **Step 7:** On a quiet PC (the phone emulator off), run `bash tools/dev.sh bench --runs 3` and write the numbers in
  PROGRESS.md as this milestone's baseline (Global Constraints).
- [x] **Step 8:** Commit `snes: the core's skeleton, the cartridge header and the TV system`.

### Task 2: The 65816 — registers, addressing modes and the data opcodes

**Files:** create `core_snes/include/w65816_regs.h`, `core_snes/src/w65816.h`, `tests/unit/w65816_flat.c/.h` (a 16 MiB flat-memory
instance: `w65flat_t`, `w65flat_step`, `w65flat_reset`, plus a log of each bus cycle's address and kind, for tests),
`tests/unit/test_snes_w65_data.c`.

**Interfaces — produces:** the template header (above) with every opcode except branches, jumps, calls / returns,
`BRK` / `COP` / `RTI`, `MVN` / `MVP`, `WAI` / `STP`, `XCE` and interrupt entry (Task 3). That is: loads, stores,
`STZ`, the ALU (`ADC` `SBC` binary and **decimal** in 8 and 16 bits, `AND` `ORA` `EOR` `CMP` `CPX` `CPY` `BIT` incl.
immediate `BIT`'s Z-only rule), shifts and rotates on A and memory, `INC` / `DEC` everywhere, `TSB` / `TRB`,
transfers (`TAX` … `TCD` `TDC` `TCS` `TSC` `TXY` `TYX` `XBA`), flag ops (`REP` `SEP` `CLC` …, `X`=1 clearing XH / YH),
pushes and pulls (`PHA` … `PHD` `PLD` `PHB` `PLB` `PHK` `PHP` `PLP`, `PEA` `PEI` `PER`), `NOP`, `WDM`. Every
addressing mode: immediate, absolute, absolute long, direct, direct indexed, (dp), [dp], (dp,X), (dp),Y, [dp],Y,
stack-relative, (sr,S),Y, abs,X / abs,Y / long,X, with the **page-crossing and D-low ≠ 0 extra cycles** and the
emulation-mode **direct-page wrapping** rules (gilyon's README and the WDC data sheet; the `(dp,X)` quirk in emulation
mode with D low ≠ 0 as that README states).

- [x] **Step 1: Failing tests:** `snes_w65_loads_stores` (each mode, 8 / 16 bit, bank crossing of abs,X into the next
  bank, long,X wrapping at $FFFFFF), `snes_w65_adc_sbc_binary` (V and C at the boundaries), `snes_w65_decimal`
  (8- and 16-bit `ADC` / `SBC` with D = 1 against values worked out from 6502.org's decimal-mode appendix A, which
  gilyon's README cites, including invalid BCD digits), `snes_w65_logic_shifts`, `snes_w65_transfers` (`TCS` in
  emulation keeps S high = $01; `X` = 1 drops XH / YH), `snes_w65_stack` (emulation-mode stack wraps in page 1 except
  for the instructions the data sheet lists, `PLB` at S = $1FF reading $200 as gilyon's README says),
  `snes_w65_cycles_data` (every opcode of this task, each M / X combination, against the data sheet's cycle table:
  base + 1 for 16-bit M or X, + 1 for D low ≠ 0, + 1 for an index crossing a page or X = 0 on writes), `snes_w65_dp_wrap`.
- [x] **Step 2–4:** fail; implement a `switch` interpreter with one helper per addressing mode (ponytail: no table
  generator); pass.
- [x] **Step 5:** Commit `snes: the 65816 — registers, addressing modes and the data opcodes`.

### Task 3: The 65816 — control flow, interrupts, block moves; the single-step data

**Files:** modify `w65816.h`, `w65816_flat.c`; create `tests/unit/test_snes_w65_control.c`, `test_snes_sst.c` (shared
with Task 4); modify `tools/fetch_test_roms.py` (`fetch_snes_sst()`), `tests/unit/CMakeLists.txt`
(`SNES_SST_DIR="${PROJECT_SOURCE_DIR}/tests/roms/snes/sst"`).

**Interfaces — produces:** the rest of the opcodes: `BRA` `BRL` and the eight conditional branches (+1 taken, +1
emulation-mode page cross), `JMP` all forms incl. `(abs)` / `(abs,X)` / `[abs]`, `JML`, `JSR` (both), `JSL`, `RTS`,
`RTL`, `RTI` (native pulls PBR), `BRK` and `COP` (native vectors $FFE6 / $FFE4, emulation $FFFE / $FFF4; D flag
cleared; PBR = 0), `XCE` (to emulation: M = X = 1, S high = $01), `MVN` / `MVP` (**one byte per step**, PC stays on
the instruction until A = $FFFF, so an interrupt can break in between), `WAI` (sets `wai`; a step with `wai` and no
pending line costs nothing and returns 0), `STP`. Interrupt entry inside `step`, from `nmi_edge` / `irq_line`: NMI $FFEA /
$FFFA, IRQ $FFEE / $FFFE, `WAI` released by any pending NMI or IRQ (an IRQ with I = 1 releases without entry).

**The single-step format** (the converter writes it; decided here, as built in Task 3): one test per line, hex
numbers, the source's name first with its spaces as `_`. 65816:
`name e pc s p a x y dbr d pbr ; addr=val … | e pc s p a x y dbr d pbr ; addr=val … | cycles`. SPC700:
`name pc a x y sp psw ; addr=val … | pc a x y sp psw ; addr=val … | cycles`. `cycles` is the number of entries in the
source's `cycles` list that are bus cycles (`WAI` and `STP` end with an entry with every signal line off: the chip
halted, not counted). The converter keeps only whole tests (it cuts the ranged download at the last complete one).

- [x] **Step 1: Failing tests:** `snes_w65_branches`, `snes_w65_jumps_calls` (bank wrap of `JSR` / `RTS` within the
  bank, `JSL` / `RTL` across banks), `snes_w65_brk_cop_rti` (both modes), `snes_w65_xce`, `snes_w65_mvn_mvp`
  (lengths 1, 2 and $10000; source and destination banks; X and Y wrap at 8-bit index), `snes_w65_mvn_interruptible`
  (an NMI raised between two bytes enters, returns, and the move continues to the same end state), `snes_w65_wai`
  (NMI and IRQ wake it; IRQ with I = 1 wakes without entry), `snes_w65_stp`, `snes_w65_irq_delay` (`CLI` then a
  pending IRQ: entry after the next instruction; `SEI` with a pending IRQ: none), `snes_w65_cycles_control`.
- [x] **Step 2: The single-step data.** In `fetch_test_roms.py`, `fetch_snes_sst()` fetches the 512 ranged 65816
  files (`Range: bytes=0-131071`, commit above) and the SPC700 archive, converts both to the format above, and pins
  them as the NES ROMs are pinned: one SHA-256 of the sorted `<file> <sha256 of the bytes fetched>` lines per set,
  after two matching downloads. Update the module docstring. Run it.
- [x] **Step 3: Failing test** `snes_sst_65816` (in `test_snes_sst.c`): for every line, set the flat machine's
  registers and memory, step **until the instruction is done** (`MVN` / `MVP`: until PC moves off it, at most 70,000
  steps), and compare the registers, every listed memory byte and the total cycle count. The order of accesses inside
  an instruction is not compared (spec §10.1). Print the first 20 failures with their names. The test skips (passes
  with a printed note) when the file is missing. It must not take more than 60 s under the sanitizer; if it does, run
  every fourth line in the Debug build and all of them in `build/release` (a CTest `snes_sst_65816_full` labelled
  `slow`).
- [x] **Step 4:** fail; implement; `bash tools/dev.sh unit snes_` → every test passes, `snes_sst_65816` 100 %. Every
  failing case is a CPU bug (superpowers:systematic-debugging). The source's notes may name cases where its model
  differs from the SNES; those cases may be listed in the test's skip list with the note quoted.
- [x] **Step 5:** Commit `snes: the 65816 — control flow, interrupts and block moves; the single-step tests pass`.

### Task 4: The SPC700

**Files:** create `core_snes/src/spc700.h` (template), `core_snes/include/spc700_regs.h` (`spc700_regs_t { uint16_t pc;
uint8_t a, x, y, sp, psw; bool sleep, stop; }`), `tests/unit/spc700_flat.c/.h`, `tests/unit/test_snes_spc700.c`; modify `test_snes_sst.c`.

**Interfaces — produces:** all 256 opcodes (fullsnes "SNES APU SPC700 CPU" chapters and the SNESdev wiki "SPC-700"
page): `MOV` in every form (incl. `MOV dp,dp` without a read of the destination and the `MOV (X)+` forms), the ALU with
the H flag, `ADDW` / `SUBW` / `CMPW` / `INCW` / `DECW` (H from bit 11), `MUL`, `DIV` (the documented overflow
behaviour), `DAA` / `DAS`, the bit ops (`SET1` `CLR1` `TSET1` `TCLR1` `AND1` `OR1` `EOR1` `NOT1` `MOV1`), branches incl.
`CBNE` / `DBNZ` / `BBS` / `BBC`, `CALL` `PCALL` `TCALL` `BRK` `RET` `RETI`, the P flag (direct page at $0100), `SLEEP`
and `STOP` (stay stopped until reset, as Task 13 tests), and each opcode's cycles (the step returns them).

- [x] **Step 1: Failing tests:** `snes_spc_mov_forms`, `snes_spc_alu_flags`, `snes_spc_word_ops`, `snes_spc_mul_div`
  (the DIV results for Y ≥ X as the documents give them, against a table worked out from their formula),
  `snes_spc_daa_das`, `snes_spc_bits`, `snes_spc_branches`, `snes_spc_calls`, `snes_spc_p_flag`, `snes_spc_cycles`
  (every opcode, taken and not), `snes_sst_spc700` (every converted line: registers, memory and cycle count; skips
  when the file is missing).
- [x] **Step 2–4:** fail; implement; pass, `snes_sst_spc700` at 100 %.
- [x] **Step 5:** Commit `snes: the SPC700 interpreter; the single-step tests pass`.

### Task 5: The memory map and access speeds

**Files:** create `core_snes/src/cpu.c`, `bus.c`, `tests/unit/test_snes_bus.c`; modify `snes.c` (reset, a first
`snes_run_frame` that runs a frame's clocks), `snes_internal.h`, `snes_debug.c`, `snestestutil.c/.h`.

**Interfaces — produces:** `uint8_t snes_bus_read(snes_t*, uint32_t a)`, `void snes_bus_write(snes_t*, uint32_t a,
uint8_t v)` (each adds its master clocks to `s->clock` before the access is seen: 6, 8 or 12 as the SNESdev wiki
"Timing" page lists: `$00–$3F` / `$80–$BF` `$0000–$1FFF` 8, `$2000–$3FFF` 6, `$4000–$41FF` 12, `$4200–$5FFF` 6,
`$6000–$FFFF` 8; `$40–$7F` 8; `$80–$BF:$8000–$FFFF` and `$C0–$FF` 6 when `MEMSEL` bit 0 is set, else 8; internal
cycles 6), `uint8_t snes_bus_peek(const snes_t*, uint32_t)`; `snes_reset` (the CPU from the reset vector, emulation
mode); `snes_debug_step`, `snes_debug_read` / `write` / `peek`, `snes_debug_clock`. The cartridge map of each layout
from the SNESdev wiki "Memory map" page and fullsnes "SNES Cart LoROM / HiROM Mapping": LoROM banks `$00–$7D` /
`$80–$FF` `$8000–$FFFF`, and `$40–$6F` / `$C0–$EF` `$0000–$7FFF` mirror for ROMs over 2 MiB; LoROM RAM at
`$70–$7D` / `$F0–$FF` `$0000–$7FFF`. HiROM `$00–$3F` / `$80–$BF` `$8000–$FFFF` and `$40–$7D` / `$C0–$FF` whole banks,
RAM at `$20–$3F` / `$A0–$BF` `$6000–$7FFF`. ExHiROM: banks `$C0–$FF` the first 4 MiB, `$40–$7D` the rest, RAM at
`$80–$BF:$6000–$7FFF`. ExLoROM as the wiki gives it. Cartridge RAM is mirrored by its size, and nothing outside the
cartridge's ROM or RAM drives the bus. WRAM is 128 KiB at `$7E–$7F`, its first 8 KiB mirrored at `$00–$3F` / `$80–$BF`
`$0000–$1FFF`; the port `$2180` with its 17-bit address `$2181–$2183`. **Open bus**
(spec §5.2): a read nothing drives returns the last byte the CPU's bus carried (`s->mdr`), and so do the unused bits
of the registers that have them. The `$21xx` / `$42xx` / `$43xx` registers land in stubs until Tasks 6, 7 and 9.

- [x] **Step 1: Failing tests:** `snes_map_every_bank` (Review Focus 2: each layout with RAM 0 / 2 KiB / 128 KiB,
  every bank at the offsets listed; the bank-number bytes of `snestu_rom` read where the layout puts them; no sanitizer
  report), `snes_wram_mirrors_port` (`$2180` with the address auto-incrementing and wrapping at 128 KiB),
  `snes_access_speeds` (one instruction of each region against `snes_debug_clock`, with and without `MEMSEL`),
  `snes_open_bus` (a read of an unmapped `$5000` after `LDA $1234` returns the last byte fetched), `snes_reset_state`
  (emulation mode, I set, D clear, PC from $FFFC, S = $01FF).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: the memory map of the four layouts and the access speeds`.

### Task 6: Timing — lines and frames, interrupts, joypads, multiply and divide

**Files:** create `core_snes/src/timing.c`, `tests/unit/test_snes_timing.c`, `test_snes_io.c`; modify `bus.c`, `cpu.c`,
`snes.c`, `snes_internal.h`, `snes_debug.c`.

**Interfaces — produces:** `void snes_sync(snes_t*)` (runs every line event up to `s->clock`; the CPU calls it when
`s->clock >= s->next_event`, before every `$21xx` / `$40xx` / `$42xx` access, and the other units add theirs in later
tasks); `snes_run_frame`, which from now on runs until the first instruction boundary at or after the start of
VBlank (V = 225, or 240 with overscan). It also returns when the frame's clocks have run out whatever the game does
(Review Focus 4), as `sms_run_frame` does after 20a's fix. Also `snes_set_keys` and `snes_debug_pos` /
`snes_debug_frames`.

The line events (master clocks within a line; from the SNESdev wiki "Timing" page and fullsnes "SNES Timings",
checked against the test ROMs in Task 8): **refresh** at clock 538, the CPU stopped for 40 clocks (an instruction that
spans it is extended); **H counter** = clock / 4 with the four 5-clock dots of a normal line as the wiki gives them;
**H / V IRQ** (`NMITIMEN` bits 4–5, `HTIME` / `VTIME`) raised when the dot is reached, entered at the next instruction
boundary, flag in `TIMEUP` cleared by reading it; **NMI** at V = 225 (or 240) dot 0.5, flag in `RDNMI` bit 7 cleared by
the read, entered at the next boundary if `NMITIMEN` bit 7; **HVBJOY** bits for VBlank and HBlank at their dots;
**auto-joypad** (`NMITIMEN` bit 0) from V = 225 dot 32.5 for 4,224 clocks with HVBJOY bit 0 busy, filling
`$4218–$421F` (port 2 reads a pad with nothing pressed); **`$4016` / `$4017`** serial reads after the latch, 1s after
16 bits; **multiply** `$4202` / `$4203` → `$4216/7` after 8 CPU cycles and **divide** `$4204–$4206` → `$4214/5`,
`$4216/7` after 16, with the intermediate values the muldiv test ROMs check; **`WRIO` / `RDIO`** (`$4201` bit 7 latches
the counters on a 1 → 0 edge); `MEMSEL`. **`WAI`** jumps `s->clock` to the next event when no interrupt is pending,
and **`STP`** to the frame's end.

- [x] **Step 1: Failing timing tests:** `snes_frame_clocks` (NTSC 357,368 then 357,364 clocks a frame, the short line
  at V = 240 every other frame; PAL 425,568; ± one instruction), `snes_hcounter` (H / V read through the `$2137` latch
  at known clocks, the 5-clock dots), `snes_refresh_pause`, `snes_nmi_timing` (the `RDNMI` flag at its clock; a read
  one CPU cycle before sees 0, one at it sees 1), `snes_irq_htime_vtime` (each of the three modes, `TIMEUP` clearing),
  `snes_irq_level_held` (an unacknowledged IRQ re-enters after `RTI` when I clears), `snes_frame_always_ends`
  (Review Focus 4: `STP`; `WAI` with everything off; an NMI handler that never reads `$4210`; forced blank 600 frames →
  each `snes_run_frame` returns once, at VBlank, with the frame's clocks ± one instruction).
- [x] **Step 2: Failing I/O tests:** `snes_auto_joypad` (keys set before `snes_run_frame` are in `$4218` after the
  frame's NMI; HVBJOY bit 0 busy for its time; X and Y in the right bits), `snes_manual_joypad` (16 reads, then 1s;
  port 2 empty), `snes_mul_div` (results and the intermediate reads after 1…8 and 1…16 cycles as the muldiv test ROMs'
  notes state; division by 0 → $FFFF quotient, dividend remainder), `snes_wrio_latch`.
- [x] **Step 3–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: lines, frames, interrupts, joypads, multiply and divide`.

### Task 7: The picture chip — registers and memory ports

**Files:** create `core_snes/src/ppu.c`, `tests/unit/test_snes_ppu_regs.c`; modify `bus.c`, `snes.c`, `snes_internal.h`,
`snes_debug.c`.

**Interfaces — produces:** `void snes_ppu_write(snes_t*, uint8_t reg, uint8_t v)` / `uint8_t snes_ppu_read(snes_t*,
uint8_t reg)` for `$2100–$213F` (the caller syncs first); `snes_debug_vram` / `cgram` / `oam`. From the SNESdev wiki
and fullsnes PPU pages: `INIDISP` (forced blank, brightness), `OBSEL`, `OAMADD` with the priority-rotation bit and the
**OAM reload at VBlank start**, `OAMDATA` (the low-table write latch, the 32-byte high table, the 544-byte wrap),
`BGMODE`, `MOSAIC`, `BGnSC`, `BG12NBA` / `BG34NBA`, the **BGnHOFS / VOFS** shared write latches (the documented
`(v << 8) | (prev & ~7) | (old >> 8 & 7)` H rule), `M7HOFS` / `M7VOFS` (their own latch), `VMAIN` (step 1 / 32 / 128,
the address **remapping** modes 1–3, increment on low or high byte), `VMADD`, `VMDATA` and the **VRAM read buffer**
(prefetch on address write), `M7SEL`, `M7A–M7D` / `M7X` / `M7Y` (the shared mode 7 latch), `CGADD` / `CGDATA` (the
word latch, the CGRAM read's high bit open bus), `W12SEL` … `WOBJLOG`, `TM` / `TS` / `TMW` / `TSW`, `CGWSEL`,
`CGADSUB`, `COLDATA`, `SETINI` (overscan, interlace, OBJ interlace, pseudo hi-res, EXTBG), `MPYL/M/H` (the mode 7
multiplier, M7A × high byte of M7B), `SLHV` and the `$213C` / `$213D` counter reads with their flip-flops, `STAT77`
(sprite overflow flags, PPU1 version 1) and `STAT78` (the latch flag, field, **PAL bit 4**, PPU2 version 3, cleared
read flip-flops). Writes to VRAM, OAM and CGRAM go through outside forced blank and VBlank too (decided here: games
rely on HBlank writes; the exact refusal during active display is not modelled).

- [x] **Step 1: Failing tests:** `snes_ppu_vram_ports` (each step and remap mode, low / high increment, the prefetch
  buffer), `snes_ppu_oam_ports` (the low-table latch, high table, the reload at VBlank), `snes_ppu_cgram_ports`,
  `snes_ppu_scroll_latch`, `snes_ppu_mode7_latch_multiplier`, `snes_ppu_counters_latch` (`SLHV`, `$4201` bit 7, the
  flip-flops, `STAT78`'s latch flag), `snes_ppu_stat78_pal` (bit 4 set only on a PAL machine), `snes_ppu_port_wraps`
  (Review Focus 2: VRAM address $7FFF in each remap mode, OAM index 543 → 0, CGRAM 511 → 0; no sanitizer report).
- [x] **Step 2–4:** fail; implement; pass.
- [x] **Step 5:** Commit `snes: the picture chip's registers and memory ports`.

### Task 8: The machine layer, the test runner and the CPU test ROMs

**Files:** modify `machine/machine.h`, `machine/machine.c`, `machine/CMakeLists.txt` (link `snescore`),
`tests/unit/test_machine.c`, `tools/common/key_script.h/.c`, `tools/testrunner/main.c`, `tools/bench/main.c` (the
key mask only), `tools/viewer/main.c` (the key mask only), `tools/fetch_test_roms.py`, the root `CMakeLists.txt` (read
`tests/snes_tests.json` into CTest `snes_<name>`, as for `sms_tests.json`), `tools/dev.sh` (help text); create
`tests/snes_tests.json`.

**Interfaces — produces:** the machine additions above. **The key script widens:** `key_event_t.keys` and
`key_script_at` become `uint32_t`; `KEY_CW` / `KEY_CCW` / `KEY_TILT_*` move to bits 16–21, and the names `X` (bit 14)
and `Y` (bit 15) are added. `set_input` and the bench pass `keys & 0xC3FF` to `machine_set_keys`. Every existing
script means what it did, so every existing CTest test and bench hash stays the same. Test runner, for SNES ROMs:
`--tv auto|ntsc|pal` (auto = `snes_tv_auto(rom, size, <file name>)`, also for `--state-at`'s new machine) and
**`--snes-screentext <text>`** with `--text-base <n>` (default 0). The second option reads BG1's 32×32 tilemap at
`BG1SC`'s address, takes each entry's tile number + n as an ASCII character (non-printable → space, rows joined with
`\n`), and runs until the text contains `<text>`: PASS unless the text also contains `fail` in any case, then FAIL
printing the text. Otherwise TIMEOUT after `--frames` (default 3600), printing the text so far. `--keys`, `--wav`,
`--screenshot`, `--expect-hash`, `--expect-audio-hash`, `--save`, `--state-at`, `--rewind-at`, `--write-state`,
`--load-state` and (from Task 17) `--cheat` work for SNES ROMs. NES-only, Sega-only, Game Boy-only and GBA-only
options with an SNES ROM are a usage error. `tests/snes_tests.json`: `{"tests": [{"name", "rom", "mode":
"screentext"|"hash", "expect", "text_base", "hash", "audio", "frames", "keys", "tv", "slow"}]}` → CTest `snes_<name>`,
skip code 77 when the ROM is missing; `"slow": true` → label `slow`, `TIMEOUT 3600`.

- [x] **Step 1: Failing unit tests** (`test_machine.c`): `machine_detect_snes` (Review Focus 1: `.sfc` / `.smc` in any
  case; a nameless file with a valid LoROM or HiROM header → SNES; with the checksum pair broken → NONE; an `NES\x1A`
  file named `x.sfc` → NES; a real-shaped Game Boy file named `x.smc` → Game Boy; a `.sfc` that passes the Game Boy
  size + checksum test without the logo → SNES; a `.gba` file with a valid SNES-looking header → GBA as before),
  `machine_snes_runs` (size 256 × 224, a frame runs, `machine_snes` non-NULL, the others NULL), `machine_fps_each_console`
  gains SNES NTSC 60.0988 and PAL 50.0070, `machine_kind_numbers_unchanged` gains `MACHINE_SNES == 8`,
  `machine_snes_keys` (X and Y reach the SNES; a GBA machine given bits 14–15 behaves as without them),
  `machine_state_kind_mismatch` gains an SNES state into a Master System machine; `key_script_xy_and_sensors` (the
  names `X` / `Y`, and `CW` / `TILT_LEFT` still work at their new bits).
- [x] **Step 2–3:** fail; implement (`struct machine` gets a fifth pointer).
- [x] **Step 4: Port the tools.** `bash tools/dev.sh test` → every existing CTest test passes unchanged;
  `bash tools/dev.sh bench --check` → ok; `bash tools/dev.sh apk` → the app still builds.
- [x] **Step 5: Fetch.** `fetch_snes()` in `fetch_test_roms.py` (into `tests/roms/snes/`): gilyon's zip (its three `.sfc`
  and three `tests*.txt`); undisbeliever's zip (its 29 `.sfc`); the 240p zips (`240pSuite.sfc`, `240pSuite-PAL.sfc`);
  **PeterLemon** at the pinned commit, each `.sfc` with its `.png`, into folders by their path:
  `CPUTest/CPU/{ADC,AND,ASL,BIT,BRA,CMP,DEC,EOR,INC,JMP,LDR,LSR,MOV,MSC,ORA,PHL,PSR,RET,ROL,ROR,SBC,STR,TRN}/CPU*.sfc`,
  `CPUTest/SPC700/{ADC,AND,DEC,EOR,INC,ORA,SBC}/SPC700*.sfc`, `BANK/{HiROMFastROM,HiROMSlowROM,LoROMFastROM,LoROMSlowROM,WRAM}/BANK*.sfc`,
  `HelloWorld/HelloWorld.sfc`, `INPUT/ControllerLatency/ControllerLatency.sfc`, the PPU `BGMAP` set (`8x8/2BPP/8x8BG{1,2,3,4}Map2BPP32x328PAL`,
  `8x8/4BPP/8x8BGMap4BPP32x328PAL`, `8x8/8BPP/{32x32,32x64,64x32,64x64}/8x8BGMap8BPP*`, `8x8/8BPP/TileFlip/8x8BGMapTileFlip`),
  `PPU/HDMA/{RedSpaceHDMA,RedSpace9BitHDMA,RedSpaceIndirectHDMA,Mode7HDMA,WaveHDMA,HiColor64PerTileRow,HiColor128PerTileRow,HiColor64PerTileRowPseudoHiRes}`,
  `PPU/Mode7/{RotZoom,Perspective}`, `PPU/Mosaic/{Mode3/MosaicMode3,Mode5/MosaicMode5}`, `PPU/Rings`,
  `PPU/Window/{WindowHDMA,WindowMultiHDMA}`, `PPU/GreenSpace`, `PPU/Interlace/{InterlaceFont,InterlaceScroll}`,
  `PlotLine/Mode7/PlotLineMode7`, `PlotPixel/Mode7/PlotPixelMode7`, `Compress/LZ77/LZ77WRAMGFX/LZ77WRAMGFX`,
  `SPC700/{PlayNoise,PitchMod,PlayBRRSample,Twinkle,ItaloTest}` (no `TEST/` subfolders, no file whose name carries a
  franchise word); **higan's collection** at the pinned commit: `blargg-spc-6/{spc_smp,spc_timer,spc_mem_access_times,spc_dsp6}.sfc`,
  `jonasquinn-test-roms/snes_adc_sbc/{test_adc,test_adc_16,test_sbc,test_sbc_16}.smc`,
  `jonasquinn-test-roms/muldiv_tests/{mul_behavior,div_behavior,mul_timing,div_timing}.smc`,
  `jonasquinn-test-roms/test_math/test_math.sfc`, `jonasquinn-test-roms/snestest_082506/{test_dma,test_hdma,test_irq,test_nmi,test_oam,test_vram,test_dot_timing}.smc`,
  `jonasquinn-test-roms/test_dmavalid_v01/test_dmavalid.smc`, `jonasquinn-test-roms/test_hdmasync/test_hdmasync.smc`,
  `jonasquinn-test-roms/test_hdma/test_hdmatiming.smc`, `Sour/SnesTests/{op_timing_test/op_timing_test_v2,dma_irq_test/dma_irq_test,timing_test/timing_test}.sfc`,
  `Motive-test-ROMs/{SplitScreen,HblankEmuTest}.sfc`, `93143-hblank-dma-vram/{hvdma.sfc,hvdma_max.sfc,expected-output.jpg}`.
  PeterLemon and higan files are pinned as sets (sorted `<path> <sha256>` lines). Several `.smc` files carry copier
  headers: that is part of what they test. Run it.
- [x] **Step 6: The CPU test ROMs** in `snes_tests.json` and run (release build, `ctest --test-dir build/release -R snes_`):
  gilyon's `cputest-basic.sfc` and `cputest-full.sfc` (`screentext` "Success"; their "Press A for next tests"
  pages need a `keys` script, worked out from the screens), PeterLemon's 23 `CPU*.sfc` (`screentext` with the right
  `text_base`, or `hash` after comparing the screenshot with its `.png` by `tools/png_compare.py`), blargg's four
  ADC / SBC ROMs, `mul_behavior` / `div_behavior` / `mul_timing` / `div_timing` / `test_math`, and Sour's
  `op_timing_test_v2` (each line on its screen as the ROM's source says it should read: hash once right). Each
  failing group is a CPU or timing bug: fix it test-first. These ROMs need the PPU's drawing of mode 0 / 1 text,
  which Task 10 brings. Until then, `screentext` reads VRAM directly. A `hash` entry whose picture is not drawn yet is
  added in Task 10 and noted in PROGRESS.md. Record each result in PROGRESS.md.
- [x] **Step 7:** Commit `machine: the SNES joins the machine layer; the CPU test ROMs pass`.

### Task 9: DMA and HDMA

**Files:** create `core_snes/src/dma.c`, `tests/unit/test_snes_dma.c`; modify `bus.c`, `timing.c`, `snes.c`,
`snes_internal.h`, `snes_tests.json`.

**Interfaces — produces:** the `$43x0–$43xA` registers (readable, the unused `$43xB` / `$43xF` byte), `MDMAEN`
(`$420B`), `HDMAEN` (`$420C`). From the SNESdev wiki "DMA" and "HDMA" pages: **DMA** starts after the write cycle,
with 8 clocks of overhead per channel, 8 clocks a byte, all transfer modes 0–7 (the B-bus patterns), A-bus step +1 /
−1 / fixed, **A-bus address wrapping inside its bank**, a count of 0 = 65,536, channels in order 0 → 7, and the
alignment to a whole CPU cycle before and after (fullsnes "SNES DMA Timings"). DMA is **resumable**: it runs byte by
byte in `snes_dma_run(s, until)`, and the frame loop calls it instead of the CPU while one is active. A frame can
therefore end in the middle of a long DMA (Review Focus 4), and the line events (HDMA, IRQ flags, drawing) happen
during it. **HDMA**: set-up at V = 0 (the table address, the line counter, the indirect address; 18 clocks + 8 per
channel, 16 for indirect), a transfer at each line's HDMA point (8 clocks + 8 a byte, + 16 to load an indirect
address), the repeat bit, indirect tables with their bank, the termination by a 0 line count, the channels' do-transfer
flags, **an HDMA cutting into a running DMA** (the DMA pauses and resumes) and a channel used by both (the HDMA wins
and the DMA channel stops, as the wiki says). **The HDMA point** is decided here: clock 1,104 of lines 0–224 (or 0–239);
undisbeliever's and byuu's HDMA tests may move it within ±16 clocks.

- [ ] **Step 1: Failing tests:** `snes_dma_modes` (each mode to `$2118/9`, `$2122`, `$2104`, WRAM through `$2180`, and
  B → A), `snes_dma_timing` (`snes_debug_clock` before / after = overhead + bytes × 8 + alignment), `snes_dma_wraps`
  (Review Focus 2: A-bus at $FFFF wraps to $0000 of the same bank; count 0), `snes_dma_longer_than_frame` (Review
  Focus 4: eight channels × 65,536 bytes; `snes_run_frame` returns at each frame end and the DMA finishes in the
  frame its clocks reach, the CPU's next instruction after it), `snes_hdma_direct` (a table writing `BG1HOFS` per line:
  each line's value read back by the test at that line's HDMA point), `snes_hdma_indirect`, `snes_hdma_repeat`,
  `snes_hdma_table_wraps` (Review Focus 2), `snes_hdma_init_each_frame`, `snes_hdma_cuts_dma`, `snes_hdma_enable_midframe`.
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5: ROM tests:** Sour's `dma_irq_test` (its README's expected table; hash once it reads exactly so),
  `timing_test`, byuu's `test_dma` / `test_hdma` / `test_dmavalid` / `test_hdmasync` / `test_hdmatiming` (by their
  on-screen verdicts). Time-boxed: stop after two debugging rounds bring nothing. Record each in PROGRESS.md; lock the
  right ones as `hash` once the picture is drawn (Task 10).
- [ ] **Step 6:** Commit `snes: DMA and HDMA`.

### Task 10: The picture — backgrounds, line by line

**Files:** create `core_snes/src/ppu_draw.c`, `tests/unit/test_snes_ppu_bg.c`; modify `ppu.c`, `timing.c` (the draw
point), `snestestutil.c/.h` (`snestu_px(s, x, y)`, `snestu_tile(s, bpp, index, rows)`, `snestu_map(s, bg, col, row,
entry)`).

**Interfaces — produces:** `void snes_ppu_draw_line(snes_t*, int line)` called at the line's **draw point** (decided
here: clock 88, dot 22, the left edge of the picture, so the registers stand as they are after the previous line's HDMA
and any HBlank writes; spec §5.4); `snes_framebuffer`. A write to any `$21xx` register first catches the drawing up
to the CPU's clock (`snes_sync`), so a change made in the middle of a line shows from the next line (spec §9).
Backgrounds per the SNESdev wiki and fullsnes PPU pages: **modes 0–6** with their layer counts and depths (2 / 4 / 8
bpp), 8×8 and 16×16 tiles per layer, 32 / 64 screen sizes, H / V flip, palette selection (mode 0's per-layer palette
bases), the priority order of each mode, **mode 1's BG3 priority bit**, **offset-per-tile** (modes 2, 4, 6: the BG3
table at its column, mode 4's single-value form), **mosaic** (per-layer enable, the vertical counter's start at the
frame or the register write), **direct colour** (8 bpp with `CGWSEL` bit 0), modes 5 / 6's 16-pixel-wide tiles. Tile
rows are decoded whole, 8 pixels at a time, into line buffers of colour index + priority per layer. A layer that is
neither on the main nor the sub screen is skipped.

- [ ] **Step 1: Failing drawing tests** (pixel-exact scenes built in VRAM / CGRAM through the ports): each mode's layers
  and depths, `snes_ppu_bg_priorities` (each mode's order with tile priorities, mode 1's BG3 bit), `snes_ppu_bg_scroll`
  (H / V scroll, 64-wide maps, wrap at 1,024), `snes_ppu_bg_16x16`, `snes_ppu_offset_per_tile` (modes 2, 4, 6),
  `snes_ppu_mosaic`, `snes_ppu_direct_colour`, `snes_ppu_line_split` (a scroll write between `snes_debug_step`s in the
  middle of line 100 shows from line 101; an HDMA-written scroll shows on its own line), `snes_ppu_layers_off_skipped`
  (with every layer off the line costs no tile decoding: a counter in the debug build).
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5:** Run the text-based ROMs of Task 8 that waited for drawing, and lock their hashes. Then run
  PeterLemon's `HelloWorld` and the `BGMAP` set and compare each screenshot with its `.png`
  (`python tools/png_compare.py`). A difference is either fixed or recorded with its reason.
- [ ] **Step 6:** Commit `snes: the backgrounds of modes 0-6, line by line`.

### Task 11: The picture — sprites, windows, colour math and the 256-wide output

**Files:** create `tests/unit/test_snes_ppu_obj.c`, `test_snes_ppu_math.c`; modify `ppu_draw.c`, `ppu.c`.

**Interfaces — produces:** **sprites**: 128 entries, the eight `OBSEL` size pairs, X with its 9th bit (−256…255), Y
wrap, flips, the name select gap, the four priorities interleaved with the layers per mode, palettes 4–7 only for
colour math, **32 sprites and 34 tiles a line** with both `STAT77` flags (range over and time over, set on the line
they happen), the first-sprite rotation (`OAMADD` bit 15), OBJ interlace; **windows**: two windows per layer, invert,
the four logic modes, main / sub masks (`TMW` / `TSW`), the colour window for clipping and math (`CGWSEL` bits 4–7);
**colour math**: add / subtract, half (not on clipped-to-black pixels as fullsnes says), sub screen or fixed colour,
per-layer enable incl. the backdrop and sprite palettes 4–7 only; **the display**: forced blank (black), brightness 0–15
(the documented multiply), and the **256-wide output** (spec §5.4). Modes 5 and 6 and pseudo hi-res (`SETINI` bit 3)
average each pair of half-pixels (sub screen on the left, main on the right) per 5-bit channel, rounding down
(decided here). **Interlace** shows its own field at 224 lines: in modes 5 / 6 with interlace, line y shows BG row
2y + field. **The 239-line mode** shows lines 8–231 of 1–239 (decided here: 7 dropped above, 8 below).

- [ ] **Step 1: Failing tests:** `snes_obj_sizes`, `snes_obj_x_wrap_and_9th_bit`, `snes_obj_priorities`,
  `snes_obj_range_time_over` (33 sprites → the 33rd dropped and range-over set; 35 tiles → time-over), `snes_obj_rotation`,
  `snes_window_logic` (each of OR / AND / XOR / XNOR, inverts, both screens), `snes_colour_math` (add, subtract, half,
  fixed colour, the backdrop, sprite palettes 0–3 excluded, clipping regions), `snes_brightness`, `snes_forced_blank`,
  `snes_hires_blend` (mode 5 text and pseudo hi-res: each output pixel = the floor average of its two halves),
  `snes_interlace_field`, `snes_overscan_239_middle`.
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5:** Commit `snes: sprites, windows, colour math, brightness and the 256-wide picture`.

### Task 12: Mode 7; the picture test ROMs

**Files:** create `core_snes/src/ppu_mode7.c`, `tests/unit/test_snes_mode7.c`; modify `ppu_draw.c`, `snes_tests.json`.

**Interfaces — produces:** mode 7 (SNESdev wiki "Mode 7"): the matrix with the 13-bit signed offsets and the centre,
the per-line start values (computed once a line from the registers as they stand at the draw point), H / V flip
(`M7SEL` bits 0–1), the wrap modes (repeat, transparent outside, tile 0 outside), **EXTBG** (BG2 from the colour's
bit 7 as priority), direct colour in mode 7, and mosaic.

- [ ] **Step 1: Failing tests:** `snes_mode7_identity` (scale 1 → the tile map as drawn), `snes_mode7_rotation` (90°
  turns pixel-exact), `snes_mode7_wrap_modes`, `snes_mode7_extbg`, `snes_mode7_extremes` (Review Focus 2: matrix
  values ±32,767 and offsets ±4,095 for every wrap mode; no sanitizer report), `snes_mode7_hdma_per_line` (an HDMA
  table changing M7A each line shows per line).
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5: ROM tests (time-boxed:** stop after two debugging rounds bring nothing; record each result in PROGRESS.md).
  PeterLemon's PPU set (HDMA, Mode7, Mosaic, Rings, Window, GreenSpace, Interlace, PlotLine / PlotPixel, LZ77,
  BANK, ControllerLatency): run each, compare with its `.png`, fix what is fixable, lock each as `hash`.
  undisbeliever's 29 ROMs: read each one's purpose in its source (the repository's `src/`), judge the screenshot, and
  lock those that look as the source says the hardware looks. Those that need mid-line exactness or a model-specific
  glitch (the INIDISP early-read and S-CPU-A DMA-bug sets) are recorded as skipped, with the reason, as the spec
  allows. The 240p Test Suite, NTSC and PAL (`"tv": "auto"`: the header picks), menu and the pattern screens through
  `keys` scripts: by eye, then `hash`. Motive's `SplitScreen` / `HblankEmuTest` and 93143's `hvdma` (compared with
  its `expected-output.jpg` by eye): recorded, locked only if right. Record a table in PROGRESS.md of each screen:
  right or wrong, and why.
- [ ] **Step 6:** Commit `snes: mode 7; the picture test ROMs`.

### Task 13: The sound processor — SMP, timers, ports, our start-up program

**Files:** create `core_snes/src/apu.c`, `ipl.c`, `tests/unit/test_snes_apu.c`; modify `bus.c` (`$2140–$217F`),
`snes.c` (the catch-up), `snes_internal.h`, `snes_debug.c`, `snes_tests.json`.

**Interfaces — produces:** `void snes_apu_run(snes_t*)` (catches the SMP up to the CPU's master clock: an integer
accumulator adds 1,024,000 per master clock elapsed and runs SMP cycles while it is ≥ the master rate, so nothing
drifts; whole SMP instructions, the overshoot carried as debt); called before every `$2140–$217F` access, at each
line's end and at the frame's end. The SMP instance of `spc700.h` with its bus (fullsnes "SNES APU Memory and I/O
Map", the SNESdev wiki "S-SMP"): 64 KiB of sound RAM; `$F0` TEST (only the documented normal value modelled; others
recorded), `$F1` CONTROL (timer enables and resets, port clears, IPL on / off), `$F2` / `$F3` the DSP's address and
data (Task 14 fills the DSP; until then a 128-byte register file), `$F4–$F7` the four ports (each side reads the
other's writes), `$F8` / `$F9` RAM, `$FA–$FC` timer targets, `$FD–$FF` 4-bit counters cleared by reading; timers 0–1
at 8 kHz, timer 2 at 64 kHz, a target of 0 = 256; the IPL region `$FFC0–$FFFF` reads **our 64 bytes** while
CONTROL bit 7 is set. `SLEEP` and `STOP` skip to the frame's end. **Our start-up program** (spec §5.5), hand-assembled
in `ipl.c` from the documented behaviour (fullsnes "SNES APU Main CPU Communication Port" / the SNESdev wiki
"S-SMP" boot protocol): stack at $EF, zero page `$00–$EF` cleared, `$AA` / `$BB` in ports 0 / 1, the `$CC` start,
the block-transfer handshake with the echoed counter, a non-zero port-1 value meaning "next block", zero meaning
"jump to the address in ports 2 / 3", and the reset vector `$FFFE` = `$FFC0`. If 64 bytes cannot do all of that, the
routine is answered in C at `$FFC0` (spec §5.5, Claude's call), and PROGRESS.md says so.

- [ ] **Step 1: Failing tests:** `snes_apu_ports` (each side sees the other's writes after the catch-up),
  `snes_apu_clock_ratio` (after 10 s of master clocks, exactly ⌊M × 1,024,000 / master⌋ SMP cycles have run ± one
  instruction, NTSC and PAL), `snes_apu_timers` (each rate, target 0, the counters' 4-bit wrap and read-clear),
  `snes_apu_control` (port clears, the IPL switch), `snes_ipl_handshake` (the CPU side through `snes_debug_write` /
  `read` uploads a 300-byte program in two blocks and starts it; the program writes a marker to a port),
  `snes_ipl_rerun` (a program jumping back to `$FFC0` gets a second upload), `snes_ipl_own_bytes` (exactly 64 bytes,
  and our SHA-256 differs from nothing: a comment says it was written anew), `snes_smp_stop_frame_returns` (Review
  Focus 4: `STOP` → frames still return, sound silent).
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5: ROM tests:** gilyon's `spctest.sfc` (`screentext` "Success"), PeterLemon's seven `SPC700*.sfc`, and
  blargg's `spc_smp`, `spc_timer`, `spc_mem_access_times` (read each screen's verdict; lock as `hash` once right;
  time-boxed, recorded). These are the proof that our start-up program uploads real programs.
- [ ] **Step 6:** Commit `snes: the sound processor, its timers and ports, and our own start-up program`.

### Task 14: The S-DSP and the sound path

**Files:** create `core_snes/src/dsp.c`, `gauss.c`, `resample.c`, `tools/gen_snes_gauss.py`,
`tests/unit/test_snes_dsp.c`, `test_snes_resample.c`; modify `apu.c`, `snes.c` (`snes_audio_read`), the root
`CMakeLists.txt` (CTest `snes_gauss_table`: `python tools/gen_snes_gauss.py --check`), `third_party/README.md`,
`snes_tests.json`.

**Interfaces — produces:** the S-DSP sample by sample, one sample per 32 SMP cycles, run in batches up to the SMP's
clock (SNESdev wiki "S-DSP", "BRR samples", "DSP envelopes", fullsnes "SNES APU DSP" chapters): eight voices; **BRR**
decoding with the four filters, the ranges (13–15 as documented), loop and end flags, `ENDX`; **pitch** (14 bits, the
4,096 step), **pitch modulation** from the previous voice's output; the **4-point Gaussian interpolation** with the 512
weights and the documented order of 16-bit clamping; **ADSR** (attack, decay, sustain level and rate) and **GAIN**
(direct, the linear and bent increase, linear and exponential decrease) with the 32-entry rate table and its counter
offsets; **key on / key off** with their 5-sample delay and the 2-sample-pairs timing the wiki gives; **noise** (15-bit
LFSR at the rate table's rate); **mute** and **soft reset** (`FLG`); **echo** with `ESA`, `EDL` (16 ms units, 0 = 4
bytes), its buffer written into sound RAM (unless `FLG` bit 5), the 8-tap FIR with its overflow rules, `EFB` and the
two volumes; **main volumes** with their clamping. **The weights** come from `tools/gen_snes_gauss.py`, decided while
planning. It uses a closed-form formula published in the ares emulator's source (ISC licence; `ares/sfc/dsp/gaussian.cpp`:
a sine window with two cosine terms, normalised so each phase's four weights sum to 2,048). Run in the planning session,
it reproduced **all 512 values** of the table that fullsnes documents ("4-Point Gaussian Interpolation"). The script
names both and writes `core_snes/src/gauss.c` (do not edit). `--check` exits 1 when the file differs. The formula is
listed in `third_party/README.md` as data from another project, with its ISC licence (spec §5.5).

**The conversion to 32,768 Hz** (spec §5.1, builder's call, decided here): 32,000 / 32,768 = 125 / 128 exactly, so each
output sample advances the input by 125 / 128 of a sample with an integer phase in 128ths. Each sample is a **4-point
cubic Hermite (Catmull-Rom) interpolation** whose 128 phase weight sets are computed **in integers** at create (Q14),
so the PC and the phone give the same bits. The output is clamped to int16 and kept in a 2-frame buffer
(`snes_audio_read`; older samples dropped, as in the other cores). The buffer is part of a state.

- [ ] **Step 1: Failing tests:** `snes_dsp_brr_filters` (each filter and range against values worked out from the
  documented formula, with the clamp and the 15-bit wrap), `snes_dsp_brr_loop_end` (`ENDX`, the loop address from the
  directory), `snes_dsp_pitch` (a voice at pitch $1000 plays its samples 1:1: 32,000 samples a second), `snes_dsp_gauss`
  (the generated table's four weights for phases 0, 128 and 255 against fullsnes's listed values; interpolation of a
  constant gives the constant ± 1), `snes_dsp_adsr` (each phase's step and rate against the rate table: the sample
  count to reach the sustain level), `snes_dsp_gain_modes`, `snes_dsp_kon_koff_timing`, `snes_dsp_noise_lfsr` (the first
  32 outputs against a sequence worked out by hand from the taps), `snes_dsp_pitch_mod`, `snes_dsp_echo` (an impulse
  through EDL = 1 comes back after 512 samples × EFB; the FIR with one tap at $7F; writes land in sound RAM at ESA;
  `FLG` bit 5 stops them), `snes_dsp_mute_reset`, `snes_gauss_table` (CTest). `test_snes_resample.c`:
  `snes_resample_ratio` (60 NTSC frames → 32,768 / 60.0988 × 60 ± 2 samples; PAL likewise), `snes_resample_tone` (a
  1 kHz sine at 32 kHz comes out at 1 kHz ± 0.5 Hz by zero crossings, amplitude within 0.2 dB; a 10 kHz sine within
  1.5 dB; nothing above −50 dB at any other frequency in a 4,096-point DFT: "no tone audibly dulled or doubled"),
  `snes_resample_integer_only` (the weights are equal to a stored table of 128 × 4 numbers: the same on every machine),
  `snes_audio_silence_zero`.
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5: ROM tests:** blargg's `spc_dsp6` (each listed test's verdict on screen; time-boxed; recorded),
  PeterLemon's five `SPC700/*` sound demos (`--wav`, then `python tools/wav_probe.py`: pitch, no silence or clipping;
  `audio` hash locked), the 240p suite's sound screens (its sound test by `--wav`). Record.
- [ ] **Step 6:** Commit `snes: the S-DSP and the sound path at 32,768 Hz`.

### Task 15: The save file, save states and rewind; the European TV system end to end; our own test ROMs

**Files:** create `core_snes/src/state.c`, `tests/unit/test_snes_state.c`, `tools/build_snes_test_roms.py`,
`tests/own_roms/snes_demo.sfc`, `snes_hirom.sfc`, `snes_hires.sfc` (built by the script, committed); modify `snes.c`,
`cart.c` (the save file), `machine.c` (the save calls), `tests/expected_frames.json` (entries `own_snes_demo`,
`own_snes_hirom`, `own_snes_hires` → the `frame_` / `state_` / `rewind_` CTest variants), the root `CMakeLists.txt`
(`own_snes_demo_pal_state`: `--tv pal --state-at 100 --frames 200 --expect-hash … --expect-audio-hash …`;
`own_snes_demo_save`: twice on one save file through a `tests/snes_save_twice.cmake` like the Sega one).

**Interfaces — produces:** `snes_save_*` (the battery RAM only; `snes_save_size` = its size; loading forgiving: what
fits, the rest $FF; the dirty flag set by RAM writes), `snes_state_*`, `snes_rewind_*` (the `core_common` ring, as
`core_sms/src/state.c` uses it). **State format** (spec §12, decided here): magic `"SNES"`, format version 1, ROM
CRC-32, the TV system, chunk count, then tagged versioned chunks as `core_sms/src/state.c` does: `CPU ` (the CPU
registers and the `$42xx` state), `TIME` (the line position, the event flags, refresh), `DMA ` (eight channels and the
running DMA's place), `PPU ` (registers and latches), `VRAM` (64 KiB), `CGRM`, `OAM `, `WRAM` (128 KiB), `SMP ` (its
registers, timers, ports, the clock accumulator), `ARAM` (64 KiB), `DSP ` (registers, voices, echo state, the
converter's phase and history), `PICT`, `SND ` (unread sound), `MISC`. **Chunks for the cartridge are present only
when it has them**: `SRAM` (sized from the cartridge), `DSP1` (Task 16), and in 21b `GSU ` / `SA1 `. Adding a chip
therefore never changes a plain game's states. Every value that picks a place in memory, indexes a table or keeps a
loop going is checked (`values_ok`), as in the Sega core.

- [ ] **Step 1: Failing tests:** `snes_save_rules` (no battery → 0; battery 2 KiB / 8 KiB / 32 KiB / 128 KiB → that
  size; `snes_save_read` of 0, 1, 2 KiB − 1, an odd length and 256 KiB + 1 bytes → what fits, the rest $FF; dirty once
  per write burst), `snes_save_survives_reset` (`snes_reset` keeps it; another ROM clears it), `snes_state_round_trip`
  (save → load into a new machine → save: identical bytes; then 30 frames: identical frame and audio hashes, LoROM and
  HiROM, NTSC and PAL, in the middle of a DMA and of an HDMA frame), `snes_state_refuses` (Review Focus 3: wrong magic,
  a Sega state, another ROM's CRC, the other TV system, truncated at every chunk boundary, one byte short, a chunk
  length changed → `SNES_ERR_STATE` and the next frame equals an untouched twin's), `snes_state_bad_values_safe`
  (Review Focus 3's list set to their largest → refused or masked, then 10 frames clean under the sanitizer),
  `snes_rewind_steps_back` (as `test_sms_state.c`), `snes_pal_end_to_end` (a PAL machine: 312 lines, 425,568 clocks,
  `STAT78` bit 4, `snes_fps` 50.0070, 60 frames of sound = 32,768 / 50.0070 × 60 ± 2 samples).
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5: Our own ROMs.** `tools/build_snes_test_roms.py`: 65816 machine code with labels (a small `Code` class
  as `build_sms_test_roms.py` has: `op`, `abs16`, `long24`, `rel8`, `rel16`; no assembler), SPC700 bytes for the sound
  program the same way, the header written by one function (map byte, chip byte, sizes, country 01, checksum pair).
  - `snes_demo.sfc` — 64 KiB LoROM SlowROM, chip $02, RAM byte 1 (2 KiB, battery): mode 1, a still BG1 bar on the top
    32 lines, BG2 scrolling one pixel a frame below it through an HDMA `BG2HOFS` table (the split), a sprite moving
    along a path, a colour-math gradient (HDMA on `COLDATA`); a seconds counter in the battery RAM drawn as tiles (the
    save); `STAT78` bit 4 drawn as a block (NTSC / PAL differ); the sound piece is uploaded through the start-up
    program: a BRR square note on voice 0 with ADSR, a noise tick on voice 1, echo on, the note chosen by the counter.
  - `snes_hirom.sfc` — 512 KiB HiROM FastROM (map $31): every 64 KiB bank's marker read through `$C0–$FF`,
    `$40–$7D` and the `$00–$3F:$8000` mirror, FastROM switched on and the speed checked with the H counter (a
    known loop's dot count). Green backdrop when everything matched, red with the failing step's number in tiles
    otherwise.
  - `snes_hires.sfc` — 32 KiB LoROM: mode 5 text on the left half, pseudo hi-res stripes on the right (the
    transparency use), interlace off.
  Run each and look at the screenshots: the demo moving with its split steady, the HiROM one green, the hi-res text
  readable and the stripes blended. Check the demo's sound with `tools/wav_probe.py` (the note's pitch from its BRR
  and pitch value; the noise ticks; the echo tail). Lock them in `expected_frames.json` (picture and audio) and in the
  two CTests above. `bash tools/dev.sh test` → the new `frame_` / `state_` / `rewind_own_snes_*` pass, and every old
  one is unchanged.
- [ ] **Step 6:** Commit `snes: save states, rewind and the save file; our own test ROMs`.

### Task 16: DSP-1

**Files:** create `core_snes/src/dsp1.c`, `dsp1_tables.c`, `tools/gen_snes_dsp1_tables.py`, `tests/unit/test_snes_dsp1.c`;
modify `cart.c` (accept DSP-1 cartridges), `bus.c` (its mapping), `state.c` (the `DSP1` chunk), the root
`CMakeLists.txt` (CTest `snes_dsp1_tables`: `--check`), `tools/build_snes_test_roms.py` (+ `tests/own_roms/snes_dsp1.sfc`),
`tests/expected_frames.json` (`own_snes_dsp1`).

**What it is built from** (spec §5.7; read for the method and the rounding, the code written anew): the SNESdev wiki
"DSP-1" page (CC0: ports, data types, the multiply, inverse, triangle, radius, range, distance, rotate and polar
commands with their equations); fullsnes "SNES Cart DSP-n/ST010/ST011" chapters (the command list 00h–2Fh, the
mappings, the handshake, the 28h fix in 1B); Nintendo's *SNES Development Manual* Book II, chapter 3-5, "Description
of DSP1 Commands" (archive.org's text copy: the projection, raster, attitude and coordinate commands' inputs, outputs
and figures); and the DSP-1 write-up by the Snes9x DSP team (Overload, Neviksti, The Dumper), page "DSP1/1A/1B" at
`users.tpg.com.au/advlink/dsp/dsp1.html` (offline since; the Internet Archive's copy of 2023-05-11), which explains each
command with C-like code and its rounding. **One behaviour, 1B** (spec §5.7): command 28h as fixed.

**Interfaces — produces:** the **ports** by board (fullsnes "DSP Mapping"; decided here): LoROM up to 1 MiB → DR
`$30–$3F` / `$B0–$BF` `$8000–$BFFF`, SR `$C000–$FFFF`, plus `$20–$2F` when the cartridge has RAM; LoROM over 1 MiB →
DR `$60–$6F` / `$E0–$EF` `$0000–$3FFF`, SR `$4000–$7FFF`; HiROM → DR `$00–$1F` / `$80–$9F` `$6000–$6FFF`, SR
`$7000–$7FFF`. **The handshake:** SR bit 7 (RQM) is 1 whenever the chip waits for a byte or has one; 16-bit values
travel low byte first; after a command's last output DR holds $80 (fullsnes). Commands complete at once. **The
commands** 00h–2Fh of the list (multiply 00h / 20h, inverse 10h, attitude A–C 01h / 11h / 21h, projection parameter
02h, object → global 03h / 13h / 23h, trigonometric 04h, 3D angle rotation 14h, object projection 06h, vector size
08h, size comparison 18h / 38h, absolute value 28h, raster 0Ah with its line-by-line continuation, inner products
0Bh / 1Bh / 2Bh, 2D / 3D rotation 0Ch / 1Ch, global → object 0Dh / 1Dh / 2Dh, screen-point 0Eh, memory test 0Fh, data
ROM transfer 1Fh as zeros, version 2Fh = $0101). **The tables** (sine and cosine over the 16-bit angle, the reciprocal
seed and the square-root seed the commands need) come from `tools/gen_snes_dsp1_tables.py`, computed from their formulas
in Python with stated rounding. The output is integers only, so the PC and the phone agree. Nothing is copied from the
chip.

- [ ] **Step 1: Failing tests** (expected values from the write-ups' worked examples and from the mathematics; the
  tolerance is stated in each test, decided here: ±1 LSB for multiply / triangle / rotate, ±2 for inverse, distance and
  the projection outputs; being equal to the chip in every last bit is not claimed): `snes_dsp1_multiply` (00h / 20h,
  rounding as documented), `snes_dsp1_inverse` (mantissa / exponent pairs incl. 0 and ±1), `snes_dsp1_triangle`,
  `snes_dsp1_radius_range_distance`, `snes_dsp1_rotate_polar`, `snes_dsp1_attitude_and_transforms` (a known rotation
  matrix; object → global → object returns the input ± 2), `snes_dsp1_projection_raster` (the projection of a flat floor
  seen from a known height: raster 0Ah's A / B / C / D for three lines against the perspective formula), `snes_dsp1_handshake`
  (bytes in, RQM, the $80 after the last output, an unknown command answered as the write-ups say), `snes_dsp1_ports_by_board`
  (each of the three mappings; nothing at the others), `snes_dsp1_state` (a state saved in the middle of a raster
  continuation resumes exactly), `snes_dsp1_tables` (CTest).
- [ ] **Step 2–4:** fail; implement; pass.
- [ ] **Step 5: Our own DSP-1 ROM** `snes_dsp1.sfc` (32 KiB LoROM, chip $03): calls multiply, inverse and triangle and
  shows the results as hex tiles beside the expected ones (green when they agree within the tolerance), and draws a mode
  7 floor whose matrix comes from command 0Ah each line through an HDMA table rebuilt every frame while the camera turns.
  Look at it: a steady, smoothly turning floor, the table green. Lock it (`own_snes_dsp1`). **The user's DSP-1 game**
  (if it has come) is checked in Task 18. If the picture cannot be made right, stop and ask the user (spec §5.7: GPL
  reference code credited, or DSP-1 refused in 1.7.0).
- [ ] **Step 6:** Commit `snes: DSP-1 from its documentation, with our own tables`.

### Task 17: Cheats and the RetroAchievements memory view

**Files:** create `core_snes/src/cheats.c`, `ra_view.c`, `tests/unit/test_snes_cheats.c`, `test_snes_ra.c`; modify
`bus.c` (the read hook for cartridge space), `snes.c`, `machine.c` (`machine_cheat_check` / `machine_cheats_set`), the
test runner (`--cheat` for SNES: `type: auto|par|gg|raw`), `tests/own_roms/snes_demo_cheat.txt`, the root
`CMakeLists.txt` (`own_snes_demo_cheat`).

**Interfaces — produces:** `snes_cheat_check`, `snes_cheats_set` (type numbers 0 auto, 1 Pro Action Replay, 2 Game
Genie, 3 raw: the numbers 21d's `Console.cheatTypes` uses), `snes_ra_peek`. The forms (spec §7.1; libretro's SNES
`.cht` files use the first two):
- **Pro Action Replay** `AAAAAAVV` (eight hex digits): an address in WRAM (`$7E0000–$7FFFFF` and its `$00–$3F` /
  `$80–$BF` `$0000–$1FFF` mirrors) is written at the end of every `snes_run_frame`; anywhere else it patches what the
  CPU reads there.
- **Game Genie** `XXXX-XXXX`: the SNES Game Genie's encoding (its character set `DF4709156BC8A23E` → hex, then the
  documented bit transposition into a 24-bit address and a value; source: the Game Genie's published code format, as
  fullsnes "SNES Cheat Devices - Game Genie" gives it), always a read patch.
- **Raw** `AAAAAA:VV` and `AAAAAA?CC:VV` (hex): WRAM → a write each frame (the compare form: only while the byte reads
  CC), else a read patch (the compare form: only while the ROM byte is CC).
- Codes with placeholders (`??`, `XX`) are a bad line (21d skips them with the existing note). A cheat is its codes as
  text, one per line or separated by `+` or spaces; at most 256 codes. `SNES_ERR_CHEAT` leaves none on; loading
  another ROM drops them; they are never in a state. The read hook costs nothing while no read patch is on.
- **RetroAchievements** (`third_party/rcheevos/src/rcheevos/consoleinfo.c`, console 3, read while planning):
  `0x000000–0x01FFFF` WRAM, `0x020000–0x09FFFF` the cartridge RAM (as far as it goes), `0x0A0000–0x0A07FF` the SA-1's
  I-RAM (21b; nothing in 21a). It stops at the first address not served.

- [ ] **Step 1: Failing tests:** `snes_par_decode`, `snes_par_writes_wram`, `snes_genie_decode` (made-up codes against
  values worked out by hand from the rule, no game's), `snes_genie_patches_reads` (through each layout's mirror of the
  address), `snes_raw_codes`, `snes_cheat_check_lines` (bad line numbers, blank lines counted, auto picks per code,
  placeholders refused), `snes_cheats_too_many`, `snes_cheats_not_in_state`, `snes_ra_peek_map` (WRAM at 0; the
  cartridge RAM at 0x020000 only as far as it exists; nothing at 0x0A0000 in 21a), `snes_ra_peek_no_side_effects` (a
  state saved before and after 1,000 peeks over the whole range: identical).
- [ ] **Step 2–4:** fail; implement; pass. Then add the `own_snes_demo_cheat` CTest: a made-up raw code holds the demo's
  counter in its RAM through `--cheat tests/own_roms/snes_demo_cheat.txt`, and the hashes are locked.
- [ ] **Step 5:** Commit `snes: cheats and the RetroAchievements memory view`.

### Task 18: The viewer, the bench, the game check; homebrew and the user's games; 21a exit

**Files:** modify `tools/viewer/main.c`, `tools/bench/main.c`, `tests/bench/scenes.txt`, `tools/game_check.py`,
`tools/test_game_check.py`, `tests/games/games.txt`, `tools/fetch_test_roms.py` (`HOMEBREW`), `tools/dev.sh` (help
text: `.sfc` / `.smc`); the gitignored `tests/games/games.local.txt` and `tests/bench/scenes.local.txt` for the user's
games; docs.

- [ ] **Step 1: The viewer** opens SNES games through `machine_*` (window 256 × 224 × 3), with the TV system from
  `snes_tv_auto` and `--tv` to force it. X is the `D` key and Y the `C` key (decided here: free keys next to Z / X / A / S).
  Claude's own check: `bash tools/dev.sh view tests/own_roms/snes_demo.sfc` shows the picture with sound at 60.0988 Hz;
  `240pSuite-PAL.sfc` runs at 50 Hz (the window's frame counter, or `--wav` length = frames ÷ 50.0070 s); Gothicvania
  and Castle Platformer play.
- [ ] **Step 2: Homebrew.** Pin in `fetch_test_roms.py`'s `HOMEBREW` (URL, size, SHA-256; downloaded twice) the five
  games of the table: `gothicvania.sfc`, `Castle.Platformer.v1.04.zip`, `PinkWall.sfc`, `bot-manager.sfc`,
  `SNES_12.sfc`, with a comment naming each licence (MIT, MIT, GPL-3.0, MIT, MIT).
- [ ] **Step 3: The game check** accepts `.sfc` / `.smc` (and a zip holding one). SNES games keep their own file name in
  the run (add them to `OWN_NAME_ENDINGS`: the header decides first, the name when the header is invalid). The
  buttons `X` and `Y` are accepted for SNES games and refused for the others; L and R are allowed for SNES games.
  Contact sheets keep 256 × 224. Tool tests first (`python tools/test_game_check.py`). Then list the homebrew in
  `tests/games/games.txt` (`snes_gothicvania`, `snes_castle`, `snes_pinkwall`, `snes_bot_manager`,
  `snes_example12`) with the standard button script (`200-5400/40:A,900-5400/700:START,…`, Y and X taps added), and
  `snes_bot_manager_save`, which starts from the save file its first run wrote.
- [ ] **Step 4: The user's games** (spec §2, §10.1): `ls "$GBA_GAMES"` (default `~/Downloads`) for `.sfc` / `.smc` /
  zips. For each plain, DSP-1 and European game there: an entry in the gitignored `tests/games/games.local.txt` (names
  "game H", "game I", … in PROGRESS.md; the real names only in that file), a button script that gets past its title
  screen into play, one battery game through a save and a reload, a scene in the gitignored `scenes.local.txt`.
  Contact sheets and sound checked by eye and `wav_probe.py`; fixed test-first where wrong; locked. **A missing game
  blocks nothing** (spec §2): PROGRESS.md names each cartridge type that no real game has proven yet, for the user's
  decision before the release.
- [ ] **Step 5:** `bash tools/dev.sh games` → look at every new contact sheet (status bars steady, no garbage lines,
  sprites where expected, the split screens still) and probe every sound file (no silence or clipping; the length =
  frames ÷ the game's fps). Anything wrong is a core bug: fix it test-first. Then `games --lock` each new game;
  `games --check` → all pass (54 + the new ones).
- [ ] **Step 6: The bench.** `gbabench` runs SNES scenes through `machine_*` (the TV system from `snes_tv_auto`; ×
  real time from `machine_fps`). Add to `tests/bench/scenes.txt`: `snes_demo` (own), `snes_dsp1` (own; the DSP-1
  scene), `snes_gothicvania`, `snes_castle`, `snes_pinkwall`, `snes_240p_pal` (`snes/240p/240pSuite-PAL.sfc`), with
  their hashes. On a quiet PC: `bash tools/dev.sh bench --runs 3` → record every SNES scene's fps in PROGRESS.md
  **against spec §5.10's table** (plain and DSP-1: floor ≈ 1,080, aim ≈ 1,620 PC fps for 60 Hz games; PAL scenes
  scaled by 50.0070 / 60.0988). This is no gate (21c judges on the phone). Also check: GBA within its 97 % floors and
  the other cores within 97 % of Task 1 Step 7's numbers.
- [ ] **Step 7: Exit checks:** `bash tools/dev.sh test` (all, the slow ones included), `games --check`,
  `bench --check`, `bash tools/dev.sh apk`, `python tools/public_scan.py --history` clean, and `ponytail-review` of the
  whole branch diff with its findings fixed. Go through §10.1's list point by point and write the result of each in
  PROGRESS.md.
- [ ] **Step 8: Documents:** PROGRESS.md (21a done; a results table of every test-ROM group: passed / time-boxed and
  why; the speed numbers against §5.10; the cartridge types proven by a real game; Next = write 21b's plan), this
  plan's boxes, the spec's status line and §10.1, `CLAUDE.md`'s key files, the parent spec's §10 row 21,
  `docs/BUILDING.md`'s layout (`core_snes/`), and `third_party/README.md` (the Gaussian formula, from Task 14). README
  is **not** changed yet: the app cannot play these games until 21d.
- [ ] **Step 9:** Commit `milestone 21a done: the SNES core on the PC for plain and DSP-1 cartridges`. Stay on branch
  `milestone-21`: 21b continues there.

## Self-review notes

- **Spec coverage.** §5.1: Tasks 1 (API, sizes, CRC, title), 8 (machine), 11 (the 256×224 output) and 14 (the
  32,768 Hz conversion, decided here). §5.2: Tasks 2–3 (the 65816), 5 (access speeds, open bus, power-on pattern),
  6 (refresh, interrupts, timers, joypad flags, multiply / divide) and 9 (DMA / HDMA with their own tests). §5.3: Task 6.
  §5.4: Tasks 7, 10, 11 and 12. §5.5: Tasks 4, 13 and 14 (our own start-up program; the interpolation table's source
  found and checked while planning). §5.6: Tasks 1 (format, layouts by scoring, mirroring, chips, the CRC-only table,
  RAM sizes incl. Super FX's byte) and 15 (save). §5.7: Task 16 (sources named). §5.10: Tasks 15 (states, rewind) and
  18 (bench vs the table). §5.11: Task 8 (`MACHINE_SNES`, X / Y bits 14–15 through the machine, detection, the TV
  system Auto in Task 1) and Task 18 (viewer, bench, game check). The app's side (`emu_set_keys`, `turbo.c`,
  `jni_bridge.c`, `KeyMap`, the Turbo X / Y bits, the RetroAchievements MD5, box art, IPS / UPS / BPS headers) is 21d's.
  Super FX and SA-1 are 21b's: Task 1 already reads their chip bytes and RAM size and refuses them until then; the
  65816 template and the cartridge-dependent state chunks leave room for both.
- **§10.1:** the unit tests are in every task. gilyon's ROMs: Tasks 8 and 13. SingleStepTests: Tasks 3 and 4.
  undisbeliever: Task 12. PeterLemon: Tasks 8, 10, 12, 13 and 14. blargg: Tasks 8 (ADC / SBC), 13 and 14. The 240p
  suite: Tasks 12 and 14. Our own ROMs (layouts' banking: HiROM ROM + unit tests for the four layouts; a save written
  and read back; the double-width blending; a DSP-1 picture; a sound piece): Tasks 15 and 16. Homebrew and the user's
  games: Task 18. The viewer at both rates and the bench: Task 18. The other consoles unchanged: every task's checks.
- **Decided here (spec §12, builder's calls):** the file layout, the template headers for both processors, the memory
  map's shape (functions per layout over a padded ROM image), the state chunk list (cartridge chunks only when
  present), the draw point (clock 88) and the HDMA point (clock 1,104), the header scoring and the CRC-only table,
  the conversion method (integer Catmull-Rom at 125 / 128), the interpolation table's source (a closed formula that
  reproduces the documented table exactly; ISC), the DSP-1 tables (our script from formulas), the X / Y bits (14, 15)
  and the tools' key-script bits (16–21), the viewer keys, the power-on pattern, the 239-line crop, the hi-res
  averaging rounding, the DSP-1 test tolerances, the final test-ROM list and the homebrew in the game check.
- **Not in 21a:** the app (21d), Super FX and SA-1 (21b), speed work beyond writing fast code (21c), mid-line
  exactness (spec §9).
