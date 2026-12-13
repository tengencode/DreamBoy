# Milestone 19 — NES — Design

**Date:** 2026-12-10
**Status:** **Approved by the user 2026-12-10** ("Approve"), after brainstorming with them the same day; reviewed once
by a builder-check agent, its points folded in (the game id, headerless patches, the RetroAchievements hash, the
user's own games). With the approval the user also gave **the OK for the test-ROM and homebrew downloads** (§13 step
1) and **the OK to publish 1.5.0** (§13 step 2). Plan: 19a `docs/superpowers/plans/2026-12-10-milestone-19a-nes-core.md` (written 2026-12-10, 15 tasks; all done 2026-12-13 — §10.1 met; §5.7's PC speed stand-in, first missed (NES 0.66–0.80× the slowest GBA scene), met the same day by the speed plan the user chose, `docs/superpowers/plans/2026-12-13-milestone-19a-nes-speed.md`: NES 1.60–1.90×, every result unchanged; the core's design §5 is kept — the picture and sound chips still work dot by dot and cycle by cycle, now caught up in batches between the events the CPU can see); 19b's plan `docs/superpowers/plans/2026-12-13-milestone-19b-nes-app.md` written 2026-12-13 (13 tasks, one plan — no split; all done 2026-12-13). **Done 2026-12-13: released as DreamBoy 1.5.0** (`milestone-19` merged into `main`, tag `v1.5.0`, on the user's OK). §10.2's real-phone checks were not run: no USB phone was connected; they stay open (`docs/PROGRESS.md` Notes).
**Parent spec:** `docs/superpowers/specs/2026-09-24-gba-emulator-design.md` (§10 milestones, row 19).
**Roadmap:** milestone 18 spec §2 (`docs/superpowers/specs/2026-12-09-milestone-18-player-kit-design.md`): 18 the
player kit ✅ → **19 NES** → 20 Master System / Game Gear → 21 SNES → 22 the hack maker's kit → 23 link cable over Wi-Fi.
**Model for adding a console:** milestone 17 (Game Boy), `docs/superpowers/specs/2026-11-12-milestone-17-game-boy-design.md`.
**Previous work:** DreamBoy 1.4.0 (2026-12-10): GBA, Game Boy and Game Boy Color games, with cheats, RetroAchievements,
Delta skins, rumble, tilt, patch files, colour correction, screen filters, Turbo A / Turbo B and screenshots.

---

## 1. Intent

DreamBoy plays **NES games** (`.nes`, also inside a `.zip`) next to its GBA, Game Boy and Game Boy Color games: the
same game list, the same Continue / pause menu / save states, and every extra the other consoles have. Released as
**DreamBoy 1.5.0**.

**Why (the user, 2026-12-09, for milestones 18–23):** DreamBoy is public but little known. The goal is **new players
finding the app**: a one-stop shop with everything they need and want. The NES is the smallest new console with a huge
library, a big homebrew scene and a big ROM-hack and fan-translation scene (which 1.4.0's patch files already serve).

## 2. Decisions made with the user (2026-12-10)

- **Our own core** (decided 2026-12-09 for all three new consoles; ready-made GPL cores such as Nestopia UE and FCEUX
  were offered and not chosen).
- **One complete release, 1.5.0** ("One complete release"): playing, saves, save states, rewind and fast-forward
  **and** the extras — cheats, RetroAchievements (with leaderboards), imported Delta skins, box art — all in the first
  NES release. Not chosen: play first, extras in a later release (as Game Boy did in 1.1.0 → 1.3.0). Why: the extras'
  machinery now exists for three consoles, so for NES it is mostly wiring, and a new player should meet a finished
  console.
- **Game coverage B** ("B: common + PAL"): the common cartridge chips (§5.5) **and European (PAL, 50 Hz) timing**, so
  European versions play at their true speed. Not chosen: A (US / Japan timing only: European games would run about
  20 % fast); C (B plus the Japanese chips with extra sound — Konami VRC6 / VRC7, Namco 163, Sunsoft 5B, MMC5 — which
  many fan translations need; it can be its own follow-up).
- **Cycle-stepped core with a dot-by-dot picture chip** ("Yes, write the spec"): exact enough for split screens, the
  sprite-0 trick and MMC3 line counting, which NES games lean on. Not chosen: a line renderer with workarounds (the
  Game Boy core's picture approach) or a lazy picture chip (§9).

## 3. The parts

One release, built in two parts on one branch, each with its own plan:

| Part | What | Done when |
|---|---|---|
| **19a** | The core on the PC: `nescore`, proven by public test ROMs; the machine layer learns a third console and a frame rate per console; the PC tools run NES games | §10.1 |
| **19b** | The core in the app, every screen and every extra; release 1.5.0 | §10.2 |

If 19b's plan grows past about 13 tasks, it may be split into two plans (19b-1 playing, 19b-2 the extras) — still one
release. *Claude's call.*

## 4. Goals, non-goals, anti-goals

**Goals**
1. An NES core, `nescore`, as careful as the other two: test-first, proven by public test ROMs and locked
   fingerprints, never crashing on anything a game or a broken file does.
2. One app, one list: a `.nes` file in the games folder (or alone inside a `.zip`) shows up next to the other games
   and opens the same way.
3. Everything the Game Boy has works for NES games in 1.5.0 (§7), except what the NES itself lacks (rumble, tilt,
   a clock, colour correction).
4. US / Japanese games at 60.0988 Hz, European games at 50.0070 Hz, each picked automatically, with a per-game override.
5. **Nothing changes for GBA, Game Boy and Game Boy Color games:** every existing test, fingerprint, locked game, save
   and save state keeps working; GBA speed stays within the milestone 13 floors (97 %).
6. Fast on old phones: at least **4× real speed on phone B's small core** (the project's usual aim; §5.8).
7. The public pages say what the app now plays (README, About, `PRODUCT.md`, the repo description and topics, the post
   drafts in `docs/RELEASE.md`).

**Non-goals**
- Cartridge chips beyond §5.5 — among them MMC2 / MMC4, MMC5, Konami VRC2 / VRC4 / VRC6 / VRC7, Namco 163, Sunsoft
  FME-7 / 5B, and every chip with extra sound channels. Such a game is refused with the existing "This cartridge type
  isn't supported yet." message.
- The Famicom Disk System (it needs a BIOS file), the Zapper light gun, the Power Pad, the Four Score / four players,
  the Famicom microphone, Vs. System and PlayChoice-10 boards, the "Dendy" timing.
- A second player (the core reads both controller ports; the app drives only player 1, as on the other consoles).
- Palette choices or palette-file import (one built-in palette, §5.3); colour correction for NES games (the palette is
  the look).
- Pixel-by-pixel exactness beyond what the test ROMs in §10.1 check; NES 2.0 header fields beyond mapper, submapper,
  sizes, mirroring, battery, trainer and timing.
- ARM64 assembly for this core, unless goal 6 is missed.
- Renaming the Kotlin package, the `gba_` API or the folder `core/`.

**Anti-goals (a failure even if it works)**
- **Breaking the other consoles.** A GBA or Game Boy regression is a failed milestone.
- **Fast but wrong:** shaking status bars, broken split screens, wrong music speed in common games. Nothing ships until
  §10's lists pass.
- **A game that half-works silently:** unsupported chips and broken files get a clear message, never a black screen.
- **A borrowed palette or borrowed code:** the core is written from public hardware documentation (the NESdev wiki and
  the test ROMs' own notes), not from other emulators' code; the palette is computed by our own script (§5.3).

## 5. The core (19a)

### 5.1 Where it lives and its API
A new library `core_nes/` (`include/nes.h`, `include/nes_debug.h` for tests, `src/…`), CMake target `nescore`,
depending only on libc, with the same layering rules as `core/` and `core_gb/` (no OS, threads or files;
pull-based; heap only at create / load / rewind setup).

`nes.h` mirrors `gb.h`: create / destroy / load ROM / reset, run one frame, framebuffer, audio read, set keys, title
(none in an NES header: the machine layer gives an empty title and the app keeps using the file name) and CRC-32,
cartridge RAM (+ dirty flag), state size / save / load, rewind configure / step back, RAM views (for achievements),
cheats, the timing choice (§5.6), and a debug header for tests.

Kept the same as the other cores, so the platform needs no second path:
- **Picture:** **BGR555** (`uint16_t`), so the same shader, filters and screenshots. Size **256×224**: the NES draws
  256×240, and the top and bottom 8 lines (hidden by most TVs and full of scroll garbage in many games) are cropped, for
  both timings. Square pixels (the picture's shape is 8:7). *Claude's call.*
- **Sound:** stereo int16 at **32,768 Hz** (mono from the console, written to both channels), resampled inside the
  core with a box average over each output sample, as `core_gb` does.

Not the same — the new thing this milestone pays for: **the frame rate.** NTSC: 1,789,773 Hz CPU clock,
29,780.5 CPU cycles a frame → **60.0988 Hz**. PAL: 1,662,607 Hz, 33,247.5 cycles → **50.0070 Hz**. `nes_run_frame`
runs exactly one frame of the chosen timing (the half cycle alternates, as on hardware with rendering on).

### 5.2 CPU and timing
The 6502 (the NES's 2A03 / 2A07: no decimal mode) as a plain interpreter: all 151 official opcodes and the stable
unofficial ones the test ROMs check (`instr_test-v5`), the dummy reads and writes, the interrupt timing (NMI / IRQ
polling on the last cycle, the branch and CLI / SEI / PLP delays, the NMI hijacking a BRK).

**Timing by CPU cycle:** every memory access advances the picture chip 3 dots (PAL: 3.2, done as 16 dots every 5
cycles), the sound chip one CPU cycle and the cartridge's IRQ counters — the scheme `core_gb` uses with machine
cycles. Sprite DMA ($4014) takes its 513 / 514 cycles; the sound chip's sample DMA steals its cycles. No event
scheduler.
**Since the speed task (2026-12-13, the user's decision "Speed task first", when §5.7's stand-in was missed):** the
picture and sound chips are lazy. A CPU cycle only counts and does the CPU's NMI look and interrupt poll; the chips
run the same dots and cycles in the same order, in batches: before the CPU touches their registers or a cartridge
register, at the end of every public call, and at the next cycle in which the CPU could see a change without a
register access (the frame's end, VBlank set and clear, the MMC3's next possible IRQ, the sound chip's frame counter
steps, a waiting $4017 write, a playing sample's next byte), which runs whole as before. Inside a batch they take
fast paths (whole tiles, VBlank lines skipped, silent sound channels advanced in closed form). Every result equals
stepping every cycle (tests compare a lazy machine with a lockstep one); still no event scheduler. Plan:
`docs/superpowers/plans/2026-12-13-milestone-19a-nes-speed.md`.

### 5.3 Picture chip (PPU)
**Dot by dot:** the background fetches (nametable, attribute, two pattern bytes per tile, 8-dot pipeline), the
sprite evaluation for the next line (8 sprites, the hardware's overflow-flag bug), sprite 0 hit, the scroll registers
($2005 / $2006, the internal `v` / `t` / `x` / `w` registers and their copy points), the read buffer at $2007, the
open-bus behaviour the tests check, the odd-frame skipped dot (NTSC with rendering on; not on PAL), VBlank / NMI timing
including the races the `ppu_vbl_nmi` tests check, the left-column masks, greyscale and colour emphasis.

The address lines the cartridge sees are driven by the fetches, so MMC3's line counter clocks off real A12 rises.
OAM, palette RAM (with its mirrors), 2 KiB of nametable RAM with the cartridge's mirroring (horizontal, vertical,
single-screen, four-screen when the cartridge has the extra RAM).

**Colours.** The PPU outputs one of 64 colours × 8 emphasis combinations. A script, `tools/gen_nes_palette.py`,
computes the 512 BGR555 values from the NTSC video signal (the levels and phases documented on the NESdev wiki,
decoded to RGB with a standard YIQ matrix) and writes a C table into `core_nes/src/`. The same table serves PAL games
(the PAL console's own colour quirks are a non-goal). Exact constants: *left to the builder*, with sources named in
the plan.

### 5.4 Sound (APU)
The two pulse channels (duty, envelope, sweep with its ones'-complement difference on pulse 1, length counter), the
triangle (linear counter), noise (both modes; NTSC and PAL period tables), the DMC (sample DMA, its IRQ, the
direct-load register), the frame counter (4- and 5-step, its IRQ and the write-delay quirks `apu_test` checks), the
non-linear mixer (the documented formula or its lookup tables), and the console's output filters (two high-pass and
one low-pass, as documented) before the box average to 32,768 Hz.

### 5.5 Cartridges
- **File format:** iNES and NES 2.0 headers (`NES\x1A`). Used: mapper and submapper, PRG-ROM / CHR-ROM sizes, CHR-RAM
  when there is no CHR-ROM (8 KiB, or the NES 2.0 size), PRG-RAM size (8 KiB when the header says nothing), mirroring,
  battery, a 512-byte trainer (loaded at $7000), the timing field (§5.6). An old iNES header with junk in bytes 12–15
  (signed by a tool) has its upper mapper nibble ignored, as the NESdev wiki advises. A file whose sizes do not fit:
  `NES_ERR_ROM`.
- **Chips (mapper numbers):** **0** NROM, **1** MMC1 (including the 512 KiB SUROM and the SOROM / SXROM RAM banking),
  **2** UxROM, **3** CNROM, **4** MMC3 (and the MMC6 board it covers), **7** AxROM, and the ones homebrew and a few
  unlicensed games use: **11** Color Dreams, **30** UNROM 512 (its flash saves are not kept: plain banking only),
  **34** BNROM / NINA-001, **66** GxROM, **71** Camerica / Codemasters. Anything else: `NES_ERR_UNSUPPORTED_CART`.
- **Save:** only a cartridge with the battery bit. The file is the PRG-RAM as a plain `.sav` (8 KiB usually), the
  format other emulators use, so saves move both ways. Loading is forgiving, as on Game Boy: any length is copied as
  far as it fits, the rest filled with 0. Dirty flag as on the other cores.
- **Game id:** the CRC-32 of the **whole file**, as for the other consoles, so 1.4.0's patch matching (which compares a
  UPS / BPS patch's source CRC with the game id) works for patches made against headered `.nes` files unchanged. The
  CRC of the file **without its 16-byte header** (the "headerless CRC") is computed where it is needed: box art
  (§7.5) and patches made against headerless ROMs (§7.4). *Claude's call, after the builder check: a headerless id
  would have broken patch matching.*
- Power-on RAM contents: *builder's call* (all zero, or the common pattern), the same every time so tests are stable.

### 5.6 Which timing a game runs at
**Auto**, in this order: the NES 2.0 timing field when the header is NES 2.0; else the file name — `(Europe)`, `(E)`,
`(PAL)` and the other European country tags the No-Intro and GoodNES names use (the builder lists them; a test pins
the list); else NTSC. The NES 2.0 "multi-region" value and "Dendy" run as NTSC.

The core gets the timing from the machine layer before the ROM loads (`nes_set_timing`, builder's name). The
per-game **Game settings** page gets one row, **TV system: Auto / 60 Hz (US, Japan) / 50 Hz (Europe)**, with Auto
showing what was detected, as the GBA's save type does. A save state remembers its timing; loading one made under the
other timing is refused like a state for another game.

### 5.7 States, rewind, speed
- **Save states:** the scheme the other cores use (header + versioned chunks, atomic load, refused for another ROM)
  with its own magic. **Rewind:** the shared packed-difference ring in `core_common/`.
- **Speed:** measured with the bench tool, as in 17a. **19a's stand-in for the phone number:** on the PC every NES bench
  scene runs at least **1.5× the frames per second of the slowest GBA scene** in the same session (that GBA scene runs
  3.4× on phone B's small core, and NES and GBA frames last almost the same time, so this leaves a margin over 4×).
  Phone B itself is measured in 19b when it is connected over USB. Assembly only if a gate is missed.

### 5.8 The machine layer
`machine/` gains **`MACHINE_NES`**: detection by content first (the `NES\x1A` magic; nothing else claims those four
bytes), `.nes` as the tie-breaker; every call forwards to `nes_*`; NES-only things (the timing choice) through
`machine_nes()` or one new call. GBA / Game Boy only things (tilt, rumble, the look of grey games, the clock) answer
"this console doesn't have that", as today.

**One new call: `machine_fps(m)`** (builder's name), the console's frame rate as a double. Everything that assumes
59.7275 asks it instead: the Android no-sound pacing (`emu_thread.c`), `SpeedMeter.kt`, the bench, the viewer's timer,
and the frame-rate tests (`AudioTest`, `SessionTest`). The sound path needs no change: the game is paced by its
32,768 Hz sound, so a 60.0988 Hz game simply makes 545 samples a frame instead of 549, and a 50 Hz game 655.

In 19a the PC tools run NES games: `testrunner`, `gbabench`, the viewer, the frame hash and the game check.

## 6. The app — playing (19b)

### 6.1 Native layer
`emu_thread.c` and `jni_bridge.c` already go through `machine/`; they learn the frame rate (§5.8) and the NES timing
setting. `libgbaemu.so` links the third core.

### 6.2 Finding and opening games
`.nes` joins the folder scan, the zip reader, the first-start text and `Console.of` (the Kotlin twin of
`machine_detect`). `Console` gets **`NES`** (picture 256×224, no shoulders, mark "NES", family `"nes"`). Opening an
unsupported or broken file shows the existing messages.

### 6.3 Picture and buttons
- The picture is 256×224 everywhere it is shown: the game, the layout editor, state slots, the Continue card, the
  cartridge labels, screenshots (1024 × 896 at 4×).
- **Buttons:** D-pad, A, B, Select, Start, Turbo A, Turbo B (1.4.0). The touch layout gets a **third family, NES**,
  upright and sideways, with its own defaults and its own editor entry; existing layouts are untouched. Keyboard and
  controller bindings are shared (L / R do nothing).
- The 13 console skins colour NES games too. Screen filters (LCD grid, scanlines) work as for the others. The colour
  correction switch does nothing for NES games (like grey Game Boy games).

### 6.4 The game list
NES games carry the printed console mark on their label, like "GB" / "GBC" / "GBA". How it looks: impeccable's job,
keeping to `DESIGN.md`.

### 6.5 Game settings
The TV system row (§5.6). Nothing else for NES games in 1.5.0.

## 7. The app — the extras (19b, same release)

### 7.1 Cheats
- **Game Genie** codes, 6 and 8 letters (the 8-letter form compares before it replaces), and **raw codes**
  `AAAA:VV` and `AAAA?CC:VV` (hex address, compare, value) — the forms libretro's NES `.cht` files use. Typed codes and
  imported `.cht` files both work, through `machine_cheat_check` / `machine_cheats_set` with the NES core's own type
  numbers (0 = auto). The empty cheat list names "Game Genie or raw codes" (builder's wording).
- Codes patch the CPU's reads of cartridge space (Game Genie) or write RAM each frame (raw codes without a compare
  read at $0000–$07FF / $6000–$7FFF; the exact rule from the NESdev wiki, builder's call).

### 7.2 RetroAchievements
NES is RetroAchievements console **7**. The game is identified by rcheevos' NES hash: the MD5 of the file without its
16-byte iNES header. Our glue computes it, as it does the GBA and Game Boy hashes (`third_party/rcheevos.cmake`
leaves rcheevos' own file hashing out on purpose, and it stays out); the builder reads rcheevos' `rc_hash_nes` to
match it exactly (trainer included or not) and pins it with a test. *Claude's call, after the builder check.* Memory exposed in RetroAchievements' NES map: $0000–$07FF system
RAM (and its mirrors to $1FFF) and $6000–$7FFF cartridge RAM; the exact map comes from rcheevos' `rc_memory_regions`
for console 7. Achievements, the list, progress and challenge pills, leaderboards and Hardcore all work as for the
other consoles (Hardcore stays off by default until RetroAchievements approves the app). In Hardcore, Load state,
rewind and cheats are off exactly as for the other consoles.

### 7.3 Delta skins
Imported `.deltaskin` files with `gameTypeIdentifier` **`com.rileytestut.delta.game.nes`** are accepted as skins for
the NES family (one active skin per family, as 1.3.0 does for Game Boy). Their inputs: d-pad, a, b, select, start,
menu, fast-forward, quick save / load — the existing set.

### 7.4 Patches, turbo, filters, screenshots
1.4.0's player kit works for NES games: `.ips` / `.ups` / `.bps` patches whose source is a `.nes` game become their
own games, Turbo A / B, filters and the pause-menu screenshot.

One addition for patches: many newer NES UPS / BPS patches are made against **headerless** ROMs (the No-Intro form),
so their source CRC and size never match a headered `.nes` file. For an NES game, patch matching (`PatchMatch.kt`) and
the source check (`Patch.kt`) also accept a patch whose source matches the game **without its 16-byte header**; such
a patch is applied to the headerless bytes and the original header is put back in front of the result. IPS patches
need nothing new (they carry no source check; one made for a headerless ROM is off by 16 bytes, as in every
emulator). *Claude's call, after the builder check.*

### 7.5 Box art
libretro's "Nintendo - Nintendo Entertainment System" list, found by the headerless CRC-32 (§5.5) and, failing that,
the whole file's CRC (the builder checks which one the list uses; looking up both is cheap). Downloaded only when the list holds an NES game, as today.

## 8. Words and the release
- Text in the app, README, `PRODUCT.md`, About, the repo description and topics, and the post drafts say the app plays
  NES, Game Boy, Game Boy Color and Game Boy Advance games.
- Version **1.5.0** (`versionCode` + 1), released by `docs/RELEASE.md` — pushing and publishing only on the user's OK.
- Branch `milestone-19`, merged into `main` with `--no-ff` when 19b is done.

## 9. Approaches considered

**The core** (decided 2026-12-09): our own, not Nestopia UE or FCEUX (GPL, allowed, but third-party and not chosen).

**Timing inside the core** (the user's pick, 2026-12-10)
1. **CPU-cycle stepping with a dot-by-dot picture chip** — exact for split screens, sprite 0 and MMC3; passes the
   public test ROMs; about 5.4 million dots a second, light next to a GBA. **Chosen.**
2. A line renderer with workarounds (the Game Boy core's picture approach) — simpler and faster; mid-line effects and
   MMC3 timing only approximated, so shaking status bars in popular games.
3. A lazy picture chip that catches up only when the game looks — as fast as 2 and as exact as 1, but it must predict
   NMI, IRQ and sprite-0 timing; much more complex, not worth it at the NES's cost. (Taken later on top of 1, not instead
   of it, when 1 alone missed §5.7's speed: see §5.2's 2026-12-13 note.)

**Game coverage** (the user's pick, 2026-12-10): A common chips, NTSC only; **B common chips + PAL (chosen)**; C B +
the Japanese sound chips.

**Release shape** (the user's pick, 2026-12-10): **one complete release (chosen)**; play first, extras later.

**The frame rate** (Claude's call): **a per-console frame rate from the machine layer, sound kept at 32,768 Hz
(chosen)** — the sound path already paces the game, so only the few places that hard-code 59.7275 change. Not chosen:
a per-console sound rate (touches the resampler and rate control for nothing), or running NES games at 59.7275 Hz
(about 0.6 % slow on NTSC, 19 % fast on PAL).

## 10. Done when

### 10.1 Part 19a
- Unit tests for every piece (CPU opcodes and flags, interrupts, each PPU register and the scroll copy points, sprite
  evaluation, each sound channel and the frame counter, each mapper's banking and mirroring, MMC3's counter, the header
  reader, both timings, the palette table, state round trip, rewind, cheats).
- Public test ROMs (downloaded with the user's OK, pinned SHA-256 sums, never committed), all through `dev.sh test`:
  - **nestest:** the CPU log matches the published log line by line (official and unofficial opcodes).
  - **blargg:** `instr_test-v5` (all 16), `instr_timing`, `cpu_interrupts_v2`, `ppu_vbl_nmi`, `sprite_hit_tests`,
    `sprite_overflow_tests`, `apu_test`, `mmc3_test_2` pass; where a sub-test is for another MMC3 revision, it is
    recorded and skipped. `cpu_dummy_reads`, `ppu_open_bus` and `dmc_dma_during_read4` as far as a time-boxed task gets
    them (each result recorded).
  - **Holy Mapperel** (tepples' mapper test ROMs, free licence) for every supported mapper in §5.5.
  - **PAL:** the PAL builds of the timing tests that exist (for example blargg's PAL APU tests) pass under 50 Hz
    timing; the builder lists which.
- A handful of free homebrew NES games (free licences, pinned sums; at least one per supported mapper family that
  homebrew uses, one PAL-tagged) added to the game check and locked in (`dev.sh games --check`), next to the existing
  GBA and Game Boy entries.
- **The user's own NES games** (given 2026-12-10, in a folder outside this repository): **game E** (MMC3, a PAL
  version), **game F** (MMC1, NTSC) and **game G** (MMC1 with a battery save, a PAL version) — all three on supported
  chips, two of them European. They go into the gitignored `tests/games/games.local.txt` and
  `tests/bench/scenes.local.txt` only, read from their folder through `dev.sh`'s games folder setting (`GBA_GAMES`);
  the files are never copied into the repository, and their names and path never appear in a tracked file. Each is
  played by a button script past its title screen into play (game G also through a save and reload), checked by eye
  once (status bar steady, music at the right speed), then locked (`dev.sh games --lock`). They are the speed scenes
  for §5.7's stand-in.
- The PC viewer plays an NES game with sound at 60.0988 Hz and a PAL one at 50.0070 Hz; the bench reports all three
  cores.
- The speed stand-in of §5.7 met.
- Every GBA and Game Boy test, fingerprint and locked game unchanged; GBA PC speed within the 97 % floors.

### 10.2 Part 19b
- All tests pass (unit, CTest, Kotlin, on-device, `games --check`), with new ones for NES.
- **Claude's check on the phone emulator:** an `.nes` game next to `.gb`, `.gbc` and `.gba` games in one list, opened,
  saved and the save surviving closing the app; a state saved and loaded; rewound, fast-forwarded; a PAL game at
  50 Hz and the TV system override; upright and sideways, light and dark; the NES layout in the editor; a Game Genie
  code and an imported `.cht`; achievements with the pretend RetroAchievements server; an imported NES Delta skin;
  box art; a patched NES game from a headered patch and one from a headerless UPS or BPS patch; Turbo A; a filter; a screenshot; a zipped game; an unsupported cartridge's message; a
  backup made and restored. impeccable finish review `ship` for the changed screens; ponytail-review of the whole
  branch, its findings fixed.
- **A real phone over USB, when one is connected:** NES speed on phone B's small core at least 4×, GBA speed there
  unchanged, and the 1.4.0 checks still open from milestone 18. If no phone is connected, the PC stand-in (§5.7)
  stands, and the phone checks are written into `docs/PROGRESS.md` as still open.
- Release 1.5.0 built, checked and — on the user's OK — published.

## 11. Constraints
- Everything in `CLAUDE.md`: test-first, one commit per task, one task per new session, ponytail for code, impeccable +
  `DESIGN.md` for UI, documents updated every task, Claude runs every test itself, the public-safe rule (test data
  uses made-up names; commercial game names never appear in tracked files — "game A" and so on).
- **No ROMs, BIOS or copyrighted test material committed.** Test ROMs and homebrew games are downloaded by
  `tools/fetch_test_roms.py` with pinned SHA-256 sums, **after the user's OK**; our own hand-made test ROMs (built by
  a script, as for the other cores) may be committed.
- No new third-party code; no new integrations or network calls (box art and RetroAchievements use the existing ones).
- The core is written from public hardware documentation (the NESdev wiki, the test ROMs' notes), not from other
  emulators' code.

## 12. Left to the builder
- File layout inside `core_nes/`, the opcode decoder's shape, the mapper interface (a table of function pointers or a
  switch), the state chunk list.
- The palette script's exact constants and sources (§5.3); the power-on RAM contents (§5.5).
- The list of European name tags (§5.6), pinned by a test.
- Which homebrew games go into the game check, and which become README screenshots.
- How the console mark, the NES touch layout's defaults and the TV system row look (impeccable).
- The order of tasks, and splitting 19b into two plans if it grows.

## 13. The user's steps
0. ✅ Their own NES games given (2026-12-10; §10.1).
1. ✅ **OK the downloads** (given 2026-12-10 with the approval): nestest and its log, blargg's NES test ROMs, Holy
   Mapperel, and a handful of free homebrew NES games — all free to download, none committed.
2. ✅ The OK to push and publish 1.5.0 (given 2026-12-10 with the approval, for when §10.2 is met).
