# Milestone 20 — Master System, Game Gear and SG-1000 — Design

**Date:** 2026-12-13
**Status:** **Approved by the user 2026-12-13** ("Approve all three"), after brainstorming with them the same day;
reviewed once by a builder-check agent, its points folded in (a broken file's message, the save sizes, the SG-1000's
RAM at $C000, tags naming several regions). With the approval the user also gave **the OK for the test-ROM and
homebrew downloads** (§13 step 2) and **the OK to publish 1.6.0** (§13 step 3). 20a's plan written 2026-12-13
(`docs/superpowers/plans/2026-12-13-milestone-20a-sms-core.md`, 15 tasks; no 240p Test Suite build exists for these
consoles, so the SMS Test Suite stands in for it). **20a done 2026-12-14** on branch `milestone-20` (Tasks 1–7 on 2026-12-13, 8–15 on 2026-12-14): the Z80 with ZEXDOC and ZEXALL passing, memory and the cartridge types, the machine layer, the picture chip (mode 4 with sprites, the TMS9918 modes, both TV systems), the sound chip, states / rewind / the save file, cheats and the RetroAchievements view, the viewer and the bench; FluBBa's VDP test and the SMS Test Suite locked (time-boxed results in PROGRESS.md), our own test ROMs, 7 homebrew games in the game check, the PC speed stand-in met (§10.1 below). 20b's plan written 2026-12-14 (`docs/superpowers/plans/2026-12-14-milestone-20b-sms-app.md`, 13 tasks: the native layer, the game list, the TV system row, buttons 1 / 2 and the `sms` / `gg` layouts, cheats, RetroAchievements, skins, the player kit, box art, the words and 1.6.0, Claude's emulator check and the reviews, the phone check, the release). 20b Tasks 1–13 (the native layer, the game list, the TV system row, buttons 1 / 2 and the layouts, cheats, RetroAchievements, skins, the player kit, box art, the words and the version, the full check with the reviews, no phone connected, the release) done 2026-12-17. **Done 2026-12-17: released as DreamBoy 1.6.0** (`milestone-20` merged into `main`, tag `v1.6.0`, on the user's OK). Open: §10.2's real-phone checks (no USB phone was connected; `docs/PROGRESS.md` Notes), the SG-1000 boards with extra RAM elsewhere than $8000 (§5.5), FM sound.
**Parent spec:** `docs/superpowers/specs/2026-09-24-gba-emulator-design.md` (§10 milestones).
**Roadmap:** milestone 18 spec §2 (`docs/superpowers/specs/2026-12-09-milestone-18-player-kit-design.md`): 18 the
player kit ✅ → 19 NES ✅ → **20 Master System / Game Gear** → 21 SNES → 22 the hack maker's kit → 23 link cable over
Wi-Fi.
**Model for adding a console:** milestone 19 (NES), `docs/superpowers/specs/2026-12-10-milestone-19-nes-design.md`, and
its plans (`docs/superpowers/plans/2026-12-10-milestone-19a-nes-core.md`,
`docs/superpowers/plans/2026-12-13-milestone-19a-nes-speed.md`, `docs/superpowers/plans/2026-12-13-milestone-19b-nes-app.md`).
**Previous work:** DreamBoy 1.5.0 (2026-12-13): GBA, Game Boy, Game Boy Color and NES games, with cheats,
RetroAchievements, Delta skins, box art, patch files, colour correction, screen filters, Turbo A / Turbo B and
screenshots.

---

## 1. Intent

DreamBoy plays **Sega's 8-bit consoles**: **Master System** (`.sms`), **Game Gear** (`.gg`) and **SG-1000** (`.sg`),
also inside a `.zip`, next to its GBA, Game Boy, Game Boy Color and NES games: the same game list, the same Continue /
pause menu / save states, and every extra that applies to these consoles. Released as **DreamBoy 1.6.0**.

**Why (the user, 2026-12-09, for milestones 18–23):** DreamBoy is public but little known. The goal is **new players
finding the app**: a one-stop shop with everything they need and want. The Master System and the Game Gear share one
design (a Z80 CPU, the same picture and sound chips), so one core adds two consoles; the SG-1000, Sega's first console,
comes almost free with them because the Master System's picture chip contains the SG-1000's screen modes.

## 2. Decisions made with the user (2026-12-13)

- **Our own core** (decided 2026-12-09 for all three new consoles in the roadmap; ready-made cores were offered then
  and not chosen: Genesis Plus GX forbids commercial use, so it cannot go into a GPL app; Gearsystem is GPL but
  third-party).
- **Coverage B** ("B, SG-1000 included, FM later"): Master System and Game Gear, 60 Hz and 50 Hz, the common cartridge
  types (§5.5), **and the SG-1000**. Not chosen: A (no SG-1000); C (B plus the YM2413 FM sound chip that Japanese
  Master System games can use). **FM sound is a later follow-up**, not part of this milestone; every game that uses FM
  also plays with the normal sound chip, so nothing is unplayable without it.
- **One complete release, 1.6.0** ("A, one complete release"): playing, saves, save states, rewind, fast-forward and
  every extra that applies — cheats, RetroAchievements (with leaderboards), box art, the 1.4.0 player kit — in the
  first release. Not chosen: play first (1.6.0), extras later (1.7.0). Why: the extras' machinery covers four consoles
  already, and a new player should meet finished consoles.
- **No user's own games:** the user has none for these consoles ("No, use free homebrew"); free homebrew games and
  public test ROMs prove the core (§10.1).
- **Approach 1, one core, line by line** ("1, one core, line by line"; §9): one core `core_sms/` for all three
  consoles; the CPU stepped by whole instructions; the picture chip draws whole lines, timed to the CPU cycle within
  each line for its counters and interrupts.
- **Calls Claude stated during the brainstorm, not objected to:** 60 / 50 Hz picked automatically with the per-game TV
  system row, as on the NES (§5.6); the Japan / overseas region picked automatically from the file name, with no new
  setting (§5.6); the controls D-pad, 1, 2 and Start (on the Master System and the SG-1000, Start is the console's
  Pause button; §6.3); no Light Phaser, paddle, 3-D glasses or second player; picture sizes Master System and SG-1000
  256×192, Game Gear 160×144; the rare 224-line Master System mode shows its middle 192 lines (§5.3); no Delta skins
  (Delta has no skin type for these consoles; §7.3).

## 3. The parts

One release, built in two parts on one branch (`milestone-20`), each with its own plan:

| Part | What | Done when |
|---|---|---|
| **20a** | The core on the PC: `smscore`, proven by public test ROMs, our own test ROM and homebrew games; the machine layer learns three more consoles; the PC tools run them | §10.1 |
| **20b** | The core in the app, every screen and every extra; release 1.6.0 | §10.2 |

If 20b's plan grows past about 13 tasks, it may be split into two plans (20b-1 playing, 20b-2 the extras) — still one
release. *Claude's call.*

## 4. Goals, non-goals, anti-goals

**Goals**
1. One core, `smscore`, as careful as the other three: test-first, proven by public test ROMs and locked
   fingerprints, never crashing on anything a game or a broken file does.
2. One app, one list: a `.sms`, `.gg` or `.sg` file in the games folder (or alone inside a `.zip`) shows up next to
   the other games and opens the same way.
3. Everything the NES has works for these games in 1.6.0 (§7), except what these consoles or Delta lack (rumble, tilt,
   a clock, Delta skins, colour correction).
4. Master System and SG-1000 games at their own rates — **59.9227 Hz** (NTSC) or **49.7015 Hz** (PAL) — picked
   automatically, with a per-game override; Game Gear games at 59.9227 Hz.
5. **Nothing changes for GBA, Game Boy, Game Boy Color and NES games:** every existing test, fingerprint, locked game,
   save and save state keeps working; GBA speed stays within the milestone 13 floors (97 %), NES speed within 97 % of
   its last bench.
6. Fast on old phones: at least **4× real speed on phone B's small core** (§5.7 for the PC stand-in).
7. The public pages say what the app now plays (README, About, `PRODUCT.md`, the repo description and topics, the post
   drafts in `docs/RELEASE.md`).

**Non-goals**
- **FM sound** (the YM2413 / "FM Sound Unit"): a later follow-up of its own. The core answers the FM detection the way
  a console without the unit does, so games use their normal sound.
- Cartridge types beyond §5.5 — among them the Korean 8 KiB "MSX-style" mappers, the multi-game boards, and the
  boards with their own extra chips. Such a game is refused with the existing "This cartridge type isn't supported
  yet." message where it can be recognised, and otherwise runs as plain Sega-mapper banking.
- The SC-3000 computer and its keyboard (`.sc` files), the Sega Card Catcher's quirks beyond plain ROM, the BIOS / boot
  ROMs of every model (no BIOS file is needed or used; the core starts each game the way the BIOS leaves the machine,
  as on Game Boy and NES).
- Game Gear games that run in **Master System mode** (a Master System game sold on a Game Gear cartridge): such a file
  is opened as a Master System game if its file ending says `.sms`; as a `.gg` file it runs as a Game Gear game and may
  look wrong. *Claude's call: rare, and the Master System version of the same file plays.*
- The Light Phaser, Paddle, Sports Pad, 3-D glasses, the Game Gear's link cable and TV tuner, a second player (the
  core reads both controller ports; the app drives only player 1, as on the other consoles).
- The 224- and 240-line Master System modes as full-height pictures (§5.3).
- Colour correction for these consoles (the 1.4.0 switch does nothing for them, as for NES and grey Game Boy games);
  palette choices.
- Pixel-by-pixel exactness for changes a game makes in the middle of a line (§9).
- ARM64 assembly for this core, unless goal 6 is missed.
- Renaming the Kotlin package, the `gba_` API or the folder `core/`.

**Anti-goals (a failure even if it works)**
- **Breaking the other consoles.** A GBA, Game Boy or NES regression is a failed milestone.
- **Fast but wrong:** shaking status bars from wrong line-interrupt timing, wrong music speed on PAL, wrong colours.
  Nothing ships until §10's lists pass.
- **A game that half-works silently:** unsupported cartridges and broken files get a clear message where they can be
  recognised, never a crash.
- **Borrowed code:** the core is written from public hardware documentation (SMS Power!'s technical documents, the
  chips' data sheets, the test ROMs' own notes), not from other emulators' code.

## 5. The core (20a)

### 5.1 Where it lives and its API
A new library `core_sms/` (`include/sms.h`, `include/sms_debug.h` for tests, `src/…`), CMake target `smscore`,
depending only on libc and `core_common/`, with the same layering rules as `core/`, `core_gb/` and `core_nes/` (no OS,
threads or files; pull-based; heap only at create / load / rewind setup).

`sms.h` mirrors `nes.h`: create (with the console: Master System, Game Gear or SG-1000) / destroy / load ROM / reset,
run one frame, framebuffer, audio read, set keys, title (none: the app keeps using the file name) and CRC-32,
cartridge RAM (+ dirty flag), state size / save / load, rewind configure / step back, RAM views (for achievements),
cheats, the TV system and the region (§5.6), and a debug header for tests.

Kept the same as the other cores, so the platform needs no second path:
- **Picture: BGR555** (`uint16_t`), so the same shader, filters and screenshots. **Master System and SG-1000: 256×192.**
  **Game Gear: 160×144**, the visible window of its 256×192 picture (the same size as Game Boy games). The Master
  System's left column, when a game blanks it, shows as the hardware shows it (the border colour), not cropped.
  Square pixels. *Claude's call.*
- **Sound:** stereo int16 at **32,768 Hz**, box-averaged from the sound chip's own rate as `core_gb` and `core_nes`
  do. The Master System and SG-1000 are mono (written to both channels); the Game Gear's stereo panning register
  ($06) is honoured.
- **The frame rate** through `machine_fps` (added in milestone 19): NTSC 3,579,545 Hz CPU clock, 228 CPU cycles a
  line, 262 lines → **59.9227 Hz**; PAL 3,546,893 Hz, 228 cycles, 313 lines → **49.7015 Hz**. The Game Gear and the
  SG-1000 have only the NTSC timing in this milestone (European SG-1000 releases are rare; the TV system row does not
  show for SG-1000 games unless the builder finds a reason. *Claude's call.*)

### 5.2 CPU and timing
The **Z80** as a plain interpreter: every documented opcode and the undocumented ones games and the test ROMs use
(the `CB` / `DD` / `FD` / `ED` / `DDCB` / `FDCB` tables, the halves of IX and IY, `SLL`, the undocumented X and Y flag
bits that ZEXALL checks, `MEMPTR` where `BIT n,(HL)` shows it), the R register, interrupt mode 1 (the picture chip's
interrupt), NMI (the Master System's Pause button), `EI`'s one-instruction delay, `HALT`. Cycle counts in T-states;
the Master System, Game Gear and SG-1000 add no wait states.

**Timing (approach 1):** the CPU runs whole instructions; the picture chip, the sound chip and the line / frame
interrupts are caught up to the CPU's cycle count before any port access (`IN` / `OUT`) and at each line's end, so
the V counter, H counter, the line interrupt and the frame interrupt are exact to the CPU cycle. An interrupt is
raised between instructions. No event scheduler (as in `core_gb` and `core_nes`).

### 5.3 Picture chip (VDP)
- **Mode 4** (Master System and Game Gear): background tiles with the scroll registers, the horizontal-scroll lock
  for the top two rows and the vertical-scroll lock for the right eight columns, per-tile priority and flips, the
  left-column blanking, 64 sprites with 8 per line (the overflow flag), sprite collision, the sprite shift and doubled
  (zoomed) sprites, the 32-colour palette (CRAM: 6-bit colours on the Master System, 12-bit on the Game Gear, written
  through the Game Gear's two-byte latch), the backdrop colour, display off.
- **The legacy TMS9918 modes** (SG-1000, and the few Master System games that use them): Graphics I, Graphics II, Text
  and Multicolor, with their 32 sprites, 4 per line, the fifth-sprite flag and collision. The SG-1000 has the TMS9918's
  fixed 16 colours; the Master System shows legacy modes through its own fixed palette. The colour values come from a
  script, `tools/gen_sms_palette.py`, as the NES palette did (*sources left to the builder*, named in the plan).
- **Counters and interrupts:** the V counter with its jumps (NTSC and PAL, 192-line mode), the H counter as latched by
  the TH line / read at port $7F, the line counter and its interrupt (register 10), the frame interrupt, the status
  flags and their clearing on read, the control port's two-byte latch and the read buffer.
- **Line by line:** a line is drawn from the registers and memory as they stand when the line is drawn; a game's
  change in the middle of a line shows from the next line. The exact cycle within a line at which the picture is
  taken is the builder's call, guided by the test ROMs.
- **The model:** the Master System II's picture chip (315-5246) for Master System games — the common one. Its 224-
  and 240-line modes are drawn by the core, but the picture the app gets stays 256×192: the **middle 192 lines** of a
  224-line picture are shown. *Claude's call: the app fixes a console's picture size when the game opens; only a
  handful of late European games use the taller mode.* The Game Gear's chip (with its 12-bit colours) for Game Gear
  games; the TMS9918 behaviour for SG-1000 games.

### 5.4 Sound (PSG)
The SN76489 family: three square-wave channels and the noise channel (periodic and white; the Sega variant's 16-bit
shift register and its taps for Master System and Game Gear, the TI variant's 15-bit one for SG-1000 — exact values
from SMS Power!'s documentation), the four volume levels' 2 dB steps, the latch / data write format, a period of 0
treated as the hardware does. The Game Gear's stereo register ($06). Clock: the CPU clock ÷ 16. Box-averaged to
32,768 Hz.

### 5.5 Cartridges
- **File format:** a plain ROM image. A 512-byte copier header (a file whose size is 512 more than a multiple of
  16 KiB) is skipped by the core. *Builder's call whether the game id then covers the header (§5.5, game id).*
- **Which console:** decided by the machine layer (§5.8), not the core.
- **Cartridge types:**
  - **Plain ROM** up to 48 KiB (no mapper).
  - **The Sega mapper** (registers $FFFC–$FFFF): 16 KiB banks in three slots, the first 1 KiB fixed, and the
    cartridge RAM (8 KiB or 16 KiB, two banks) mapped at $8000 when the game switches it on. Used by almost every
    Master System and Game Gear game.
  - **The Codemasters mapper** (registers at $0000, $4000, $8000; the 8 KiB on-cartridge RAM one board has at $A000).
  - **The Korean mapper** (one register at $A000).
  - **SG-1000 cartridges:** plain ROM up to 48 KiB, and the extra-RAM boards (2 KiB or 8 KiB of RAM at $2000–$3FFF or
    $8000–$BFFF, or 8 KiB in place of the system RAM at $C000 — the mappings rcheevos' SG-1000 memory map names). How the core knows a board has extra RAM (giving
    RAM wherever the ROM leaves a hole is one way) is the builder's call; no list of game names in the code.
    *Built (found by 20b's review, 2026-12-17): only plain ROM and the RAM at $8000 (for a ROM of 32 KiB or less). The
    $2000–$3FFF boards and the 8 KiB at $C000 are not there: 20a left them to a CRC table that no game in our checks
    needed. Such a game runs with 1 KiB of RAM and fails without a message; the README and the release notes say so.*
  - **How the core picks the type:** these cartridges carry no mapper number. Plain ROM by size (up to 48 KiB a write
    to the Codemasters registers changes nothing, since 20b's review); the Codemasters
    mapper by its header (the checksum block Codemasters games carry at $7FE0) or by a write to its registers; the
    Korean mapper by a write to $A000 before any Sega-mapper write; else the Sega mapper. The builder may use a short
    table of CRC-32s (numbers only, no names) for games the rules miss. *Builder's call, following SMS Power!'s
    mapper notes.*
- **Save:** the cartridge RAM when a game has used it (these headers have no battery flag): the save file exists once
  the game has switched the RAM on and written it, as a plain `.sav` holding the RAM (the format other emulators use,
  so saves move both ways; the app's save import, `SaveFiles.validSize`, accepts these sizes — up to 32 KiB). Loading is forgiving, as on Game Boy and NES: any length is copied as far as it fits, the
  rest filled with 0. Dirty flag as on the other cores. The SG-1000's extra RAM is work RAM, not saved.
- **A broken file:** an empty file, one under 8 KiB, or one over 4 MiB is refused with `SMS_ERR_ROM` (builder's name),
  which the app shows as the existing broken-file message. There is no load-time "unsupported cartridge" refusal for
  these consoles (§10.2 uses another console's file for that message). *Claude's call, after the builder check.*
- **Game id:** the CRC-32 of the whole file, as for the other consoles, so 1.4.0's patch matching works unchanged.
- Power-on RAM contents: *builder's call* (all zero, or the pattern the BIOS leaves), the same every time so tests are
  stable.

### 5.6 TV system and region
- **TV system (Master System only):** **Auto**, in this order: the file name's European tags — `(Europe)`, `(E)`,
  `(PAL)` and the other European and Brazilian-PAL country tags the No-Intro and GoodTools names use (the builder
  lists them; a test pins the list) — else NTSC. A tag naming several regions, such as `(USA, Europe)`, follows the
  NES rule. Brazil's own consoles are 60 Hz (PAL-M), so `(Brazil)` alone means
  NTSC. The per-game **Game settings** page shows the same **TV system: Auto / 60 Hz / 50 Hz** row the NES has, for
  Master System games. A save state remembers its TV system; loading one made under the other is refused, as on NES.
- **Region (Master System and Game Gear):** some games show other text or content on a Japanese console. **Auto, no
  setting:** `(Japan)`, `(J)` and the other Japanese tags in the file name mean a Japanese console; anything else an
  overseas console. The core answers the region checks a game can make (the Master System's I/O port control at
  $3F / $DD, the Game Gear's port $00) accordingly. *Claude's call; a Region row can be added later if players ask.*
- The core gets both from the machine layer before the ROM loads, as the NES's TV system (`nes_set_timing`'s twin,
  builder's name).

### 5.7 States, rewind, speed
- **Save states:** the scheme the other cores use (header + versioned chunks, atomic load, refused for another ROM)
  with its own magic. **Rewind:** the shared packed-difference ring in `core_common/`.
- **Speed:** measured with the bench tool. **20a's stand-in for the phone number:** on the PC every Master System,
  Game Gear and SG-1000 bench scene runs at least **1.5× the frames per second of the slowest GBA scene** in the same
  session (the rule milestone 19 used: that GBA scene runs 3.4× on phone B's small core). Phone B itself is measured in
  20b when it is connected over USB. Assembly only if a gate is missed.

### 5.8 The machine layer
`machine/` gains **`MACHINE_SMS`, `MACHINE_GG` and `MACHINE_SG`** (new ones last), all served by `smscore`; every
call forwards to `sms_*`; the TV system and region through `machine_sms()` (builder's name), as `machine_nes()` does.
GBA / Game Boy only things answer "this console doesn't have that", as today.

**Detection.** These files have no magic number at their start (an SG-1000 or Japanese Master System ROM has no
header at all), so for this family **the file ending decides**: `.sms` → Master System, `.gg` → Game Gear, `.sg` →
SG-1000 (any case). The content checks that exist today (NES, GBA, Game Boy) still run first, so a misnamed file of
those consoles still opens right. A file whose ending says nothing (inside a zip with an odd name, say) and that
carries the `TMR SEGA` header (at $7FF0, $3FF0 or $1FF0) is a Master System or Game Gear game by the header's region
nibble. *Claude's call.*

In 20a the PC tools run these games: `testrunner`, `gbabench`, the viewer, the frame hash and the game check.

## 6. The app — playing (20b)

### 6.1 Native layer
`emu_thread.c` and `jni_bridge.c` already go through `machine/` and ask `machine_fps`; they learn the three new kinds
and pass the TV system and region before the load. `libgbaemu.so` links the fourth core.

### 6.2 Finding and opening games
`.sms`, `.gg` and `.sg` join the folder scan, the zip reader, the first-start text and `Console.of` (the Kotlin twin of
`machine_detect`). `Console` gets **`SMS`** (256×192, mark "SMS"), **`GG`** (160×144, mark "GG") and **`SG`**
(256×192, mark "SG-1000"), none with shoulders, each with its RetroAchievements number, cheat types and family
(§6.3). Opening an unsupported or broken file shows the existing messages.

### 6.3 Picture and buttons
- The picture at each console's size everywhere it is shown: the game, the layout editor, state slots, the Continue
  card, the cartridge labels, screenshots (×4).
- **Buttons:** D-pad, **1**, **2**, **Start**, Turbo for each of 1 and 2 (1.4.0's Turbo A / Turbo B). Button 1 is the
  left one and plays the role of the other consoles' B; button 2 is the right one and plays A's role; Start is the
  Game Gear's Start and, on the Master System and SG-1000, the console's Pause button (an NMI on those consoles). The
  touch buttons are labelled 1 and 2. Keyboard and controller bindings are shared with the other consoles (B → 1,
  A → 2; Select, L and R do nothing).
- **Touch layouts: two new families**, each upright and sideways with its own defaults and its own editor entry:
  **`sms`** (Master System and SG-1000: a 4:3 picture) and **`gg`** (Game Gear: the Game Boy's picture shape, but
  1 / 2 / Start and no Select). Existing layouts are untouched. *Claude's call.*
- The 13 console skins colour these games too. Screen filters work as for the others. The colour correction switch
  does nothing for them.

### 6.4 The game list
The games carry their printed console mark on their label, like "GB" / "GBC" / "GBA" / "NES". How it looks:
impeccable's job, keeping to `DESIGN.md`.

### 6.5 Game settings
The TV system row for Master System games (§5.6). Nothing else new.

## 7. The app — the extras (20b, same release)

### 7.1 Cheats
The code forms libretro's `.cht` files for these consoles use — **Pro Action Replay** codes for Master System and Game
Gear, **Game Genie** codes for Game Gear (the 6- and 9-character forms, the 9-character one comparing before it
replaces), and **raw RAM codes** for all three — typed and imported, through `machine_cheat_check` /
`machine_cheats_set` with the core's own type numbers (0 = auto). The builder reads libretro's cheat folders for the
three consoles to confirm the forms before writing the reader. Game Genie patches the CPU's reads of cartridge space;
Action Replay and raw codes write RAM each frame. The empty cheat list names each console's kinds (builder's wording).

### 7.2 RetroAchievements
Master System is console **11**, Game Gear **15**, SG-1000 **33** (`rc_consoles.h`). The game is identified by the MD5
of the whole file (rcheevos' `rc_hash_buffer` for these consoles); our glue computes it as it does for the others, and
a test pins it. Memory exposed as rcheevos' `rc_memory_regions` for each console: Master System and Game Gear — 8 KiB
system RAM at $C000 as 0x0000–0x1FFF, then the cartridge RAM as one block from 0x2000 (up to 0x9FFF); SG-1000 — its
1 KiB system RAM at $C000 and the extra-RAM areas rcheevos lists. Achievements, the list, progress and challenge pills,
leaderboards and Hardcore all work as for the other consoles (Hardcore stays off by default until RetroAchievements
approves the app); in Hardcore, Load state, rewind and cheats are off as for the others.

### 7.3 Delta skins
None: Delta has no skin type for these consoles. The Skin page's imported-skin part does not show for the `sms` and
`gg` families (the built-in console skins still colour them). *Claude's call.*

### 7.4 Patches, turbo, filters, screenshots
1.4.0's player kit works for these games unchanged: `.ips` / `.ups` / `.bps` patches whose source is one of these
games become their own games (whole-file CRC, as for the other consoles), Turbo for 1 / 2, filters and the pause-menu
screenshot.

### 7.5 Box art
libretro's "Sega - Master System - Mark III", "Sega - Game Gear" and "Sega - SG-1000" lists, found by the game's CRC-32
(the builder checks the lists' CRC column, as was done for the NES). Downloaded only when the game list holds a game of
that console, as today.

## 8. Words and the release
- Text in the app, README, `PRODUCT.md`, About, the repo description and topics, and the post drafts say the app plays
  Master System, Game Gear and SG-1000 games too.
- Version **1.6.0** (`versionCode` + 1), released by `docs/RELEASE.md` — pushing and publishing only on the user's OK.
- Branch `milestone-20`, merged into `main` with `--no-ff` when 20b is done.

## 9. Approaches considered

**The core** (decided 2026-12-09): our own, not Gearsystem (GPL, allowed, but third-party) or Genesis Plus GX (no
commercial use, so not GPL-compatible).

**How the core is built** (the user's pick, 2026-12-13):
1. **One core for all three consoles, the CPU stepped by whole instructions, the picture chip drawn line by line and
   timed to the cycle within each line** — exact line interrupts and per-line scroll changes, which these games lean
   on; changes in the middle of a line show from the next line, which almost no game on these consoles relies on;
   about the size of the Game Boy core and fast. **Chosen.**
2. The same core with the picture chip drawn dot by dot, as on the NES — exact even mid-line, but about twice the
   picture work and slower, for almost nothing on these consoles (no sprite-0 tricks or mapper line counters).
3. Two cores: Master System / Game Gear, and a separate SG-1000 core with its own picture chip — duplicates the
   legacy screen modes the Master System's chip already has.
Not offered: a ready-made core (ruled out 2026-12-09); lazy catch-up from the start (the NES needed it for speed; the
Z80 here is light).

**Coverage** (the user's pick): A Master System + Game Gear; **B A + SG-1000 (chosen)**; C B + FM sound (FM later).

**Release shape** (the user's pick): **one complete release (chosen)**; play first, extras later.

## 10. Done when

### 10.1 Part 20a
- Unit tests for every piece (Z80 opcodes and flags, interrupts and NMI, each picture-chip register, the counters and
  both interrupts, mode 4 and the legacy modes, sprites and their limits, the sound chip's channels and noise, each
  cartridge type's banking and RAM, the detection rules, both TV systems and the regions, the palettes, state round
  trip, rewind, cheats, the RAM views).
- Public test ROMs (downloaded with the user's OK, pinned SHA-256 sums, never committed), all through `dev.sh test`.
  The builder confirms each one's licence and download and lists the final set in the plan; the candidates:
  - **ZEXDOC and ZEXALL** in their Master System ports (the Z80 instruction exercisers): every group passes.
  - **FluBBa's VDP test** and **the SMS Test Suite** (picture-chip timing, the counters, the interrupts, sprites):
    passed as far as a time-boxed task gets them, each result recorded.
  - **The 240p Test Suite** (Master System and Game Gear builds): its screens look right, locked as fingerprints.
- **Our own test ROM** (built by a script and committed, as for the other cores): the Codemasters and Korean mappers'
  banking, the Sega mapper's cartridge RAM and a save written and read back, the Game Gear's stereo register, the
  region answers.
- A handful of free homebrew games (free licences, pinned sums; at least two Master System, two Game Gear and one
  SG-1000 game, one of them running at 50 Hz) added to the game check and locked in (`dev.sh games --check`), next to
  the existing entries. They are also the bench's speed scenes for §5.7.
- The PC viewer plays a Master System game with sound at 59.9227 Hz and at 49.7015 Hz, a Game Gear game and an
  SG-1000 game; the bench reports all four cores.
- The speed stand-in of §5.7 met.
- Every GBA, Game Boy and NES test, fingerprint and locked game unchanged; GBA PC speed within the 97 % floors, NES
  within 97 % of its last bench.

**20a result (2026-12-14):** met, with these gaps recorded in PROGRESS.md: no 240p Test Suite build exists for these consoles (the SMS Test Suite stands in, run as Master System, as Game Gear and under PAL); FluBBa's VDP test passes all but four timing checks after its time-box (the line interrupt's H counter, two first-Master-System-only flag behaviours, the collision flag's pixel timing); the Waternet games are in the game check but not bench scenes (the bench reads plain ROM files, they come as zips); phone speed is 20b's.

### 10.2 Part 20b
- All tests pass (unit, CTest, Kotlin, on-device, `games --check`), with new ones for these consoles.
- **Claude's check on the phone emulator:** a `.sms`, a `.gg` and a `.sg` game next to the other consoles' games in
  one list, each opened; a save surviving closing the app; a state saved and loaded; rewound, fast-forwarded; a game at
  50 Hz and the TV system override; upright and sideways, light and dark; the `sms` and `gg` layouts in the editor;
  Pause on a Master System game; a cheat typed and an imported `.cht`; achievements with the pretend RetroAchievements
  server; box art; a patched game; Turbo 1; a filter; a screenshot; a zipped game; a broken file's message (an unsupported
  cartridge's message is the shared one, checked with an NES file of an unsupported type); a backup made and restored. impeccable finish review `ship` for the changed screens; `ponytail-review` of the whole
  branch, its findings fixed.
- **A real phone over USB, when one is connected:** speed on phone B's small core at least 4× for these games, GBA and
  NES speed there unchanged, and the checks still open from milestones 18 and 19 (`docs/PROGRESS.md` Notes). If no
  phone is connected, the PC stand-in (§5.7) stands, and the phone checks are written into `docs/PROGRESS.md` as still
  open.
- Release 1.6.0 built, checked and — on the user's OK — published.

## 11. Constraints
- Everything in `CLAUDE.md`: test-first, one commit per task, one task per new session, ponytail for code, impeccable +
  `DESIGN.md` for UI, documents updated every task, Claude runs every test itself, the public-safe rule (test data
  uses made-up names; commercial game titles never appear in tracked files, code comments or CRC tables).
- **No ROMs, BIOS or copyrighted test material committed.** Test ROMs and homebrew games are downloaded by
  `tools/fetch_test_roms.py` with pinned SHA-256 sums, **after the user's OK**; our own hand-made test ROM (built by a
  script) may be committed.
- No new third-party code; no new integrations or network calls (box art and RetroAchievements use the existing ones).
- The core is written from public hardware documentation, not from other emulators' code.

## 12. Left to the builder
- File layout inside `core_sms/`, the opcode decoder's shape, the cartridge interface, the state chunk list.
- The exact cycle within a line at which the picture is taken (§5.3), guided by the test ROMs.
- The palette script's sources (§5.3); the power-on RAM contents (§5.5); the copier-header rule's details.
- The lists of European and Japanese name tags (§5.6), pinned by tests.
- The cartridge-type detection details and any CRC-only table (§5.5).
- The cheat code forms after reading libretro's folders (§7.1).
- The final test-ROM list and which homebrew games go into the game check and the README screenshots.
- How the console marks, the `sms` / `gg` touch layouts' defaults and the 1 / 2 buttons look (impeccable).
- The order of tasks, and splitting 20b into two plans if it grows.

## 13. The user's steps
1. ✅ **Approve this spec** (2026-12-13).
2. ✅ **OK the downloads** (given 2026-12-13 with the approval): the Z80 exercisers' Master System ports, FluBBa's VDP test, the SMS Test Suite, the 240p Test
   Suite (Master System and Game Gear), and a handful of free homebrew games — all free to download, none committed.
3. ✅ **The OK to push and publish 1.6.0** (given 2026-12-13 with the approval, for when §10.2 is met).
