# Milestone 21 — SNES — Design

**Date:** 2026-12-17
**Status:** **Done 2026-12-24, released as DreamBoy 1.7.0 (`v1.7.0`).** **Approved by the user 2026-12-17** ("Approve, downloads OK"), after brainstorming with them the same day.
With the approval the user also gave **the OK for the test-ROM and homebrew downloads** (§13 step 2); publishing 1.7.0
needed their OK of its own (given 2026-12-24). **21a's plan:** `docs/superpowers/plans/2026-12-17-milestone-21a-snes-core.md` (written 2026-12-17, 18 tasks); building on branch `milestone-21` (**21a done 2026-12-19**, all 18 tasks). **21b's plan:** `docs/superpowers/plans/2026-12-19-milestone-21b-snes-chips.md` (written 2026-12-19, 13 tasks; **approved by the user 2026-12-19 with the OK for §10.2's downloads**; built on the same branch, **21b done 2026-12-21**, all 13 tasks: both chips are complete on the PC with their own test ROMs; §10.2's result is below it and in `docs/PROGRESS.md`, 21b Task 13). **21d's plan:** `docs/superpowers/plans/2026-12-21-milestone-21d-snes-app.md` (written 2026-12-21, 15 tasks, one plan — §3's split was not used; **approved by the user 2026-12-22**, Tasks 1–13 done 2026-12-23, Task 14 (the check on phone A) 2026-12-24; Task 15 (the release) 2026-12-24). **21c's plan:** `docs/superpowers/plans/2026-12-24-milestone-21c-snes-speed.md` (written 2026-12-24, 9 tasks, approved by the user 2026-12-24 ("Approve the plan", with speed judged on phone A); measured on phone A, which the user chose that day in place of phone B; **21c done 2026-12-24**, all 9 tasks, §10.3's result is below it). Reviewed once by a builder-check agent; its points are folded in (the PC-to-phone ratio, what
happens when a test game is missing, what DSP-1 may be built from, IPS patches and copier headers, the Super FX RAM
size, the width of the key path).
**Parent spec:** `docs/superpowers/specs/2026-09-24-gba-emulator-design.md` (§10 milestones, row 21).
**Roadmap:** milestone 18 spec §2 (`docs/superpowers/specs/2026-12-09-milestone-18-player-kit-design.md`): 18 the
player kit ✅ → 19 NES ✅ → 20 Master System / Game Gear / SG-1000 ✅ → **21 SNES** → 22 the hack maker's kit → 23 link
cable over Wi-Fi.
**Model for adding a console:** milestones 19 and 20, `docs/superpowers/specs/2026-12-10-milestone-19-nes-design.md`
and `docs/superpowers/specs/2026-12-13-milestone-20-sms-gg-design.md`, and their plans.
**Previous work:** DreamBoy 1.6.0 (2026-12-17): GBA, Game Boy, Game Boy Color, NES, Master System, Game Gear and
SG-1000 games, with cheats, RetroAchievements, Delta skins, box art, patch files, colour correction, screen filters,
turbo buttons and screenshots. (1.6.1, a box-art fix, is on `main` and not released.)

---

## 1. Intent

DreamBoy plays **SNES games** (`.sfc`, `.smc`, also inside a `.zip`) next to the games of its other consoles: the same
game list, the same Continue / pause menu / save states, and every extra that applies. Released as **DreamBoy 1.7.0**.

**Why (the user, 2026-12-09, for milestones 18–23):** DreamBoy is public but little known. The goal is **new players
finding the app**: a one-stop shop with everything they need and want. The SNES is the biggest draw of the roadmap, and
the biggest job: two processors that run side by side, a separate sound chip, eight screen modes with layers and
transparency, and cartridges that carry a processor of their own.

## 2. Decisions made with the user (2026-12-17)

- **Our own core** (decided 2026-12-09 for all three new consoles of the roadmap). Ready-made cores were offered then
  and not chosen: snes9x forbids commercial use, so it cannot go into a GPL app; bsnes and Mesen2 are allowed but built
  for accuracy and slow on cheap phones.
- **Cartridges: plain, DSP-1, Super FX and SA-1** ("Plain + DSP-1 + FX + SA-1"). Not chosen: plain + DSP-1 only (about
  45 games refused, some very famous); plain only; every chip (about ten more chips for around a dozen games, with
  almost no free test material).
- **One complete release, 1.7.0** ("One complete release"): every cartridge type above and every extra in the first
  SNES release. Not chosen: plain and DSP-1 first with Super FX and SA-1 in 1.8.0 (Claude's recommendation); playing
  first and extras later.
- **Speed: aim 3× real speed for plain games and 2× for Super FX and SA-1 games on phone B's small core; the release
  may ship from 2× and 1.3×** ("Keep goal, safe floor"). A speed part is planned from the start, with ARM64 code
  allowed; below the floor, Claude comes back to the user. Not chosen: 4× as for the other consoles; waiting for 3× /
  2× however long it takes; a lower aim. When the user chose, Claude had told them that C code runs about 13 times
  slower on that phone core than on the PC; the right number is about 9 (§5.10), so the goal is nearer than it looked
  then. Told the right number, the user approved the spec with the goal unchanged.
- **The picture chip line by line** ("Line by line"; §9): each line drawn in one go, so a game's change in the middle
  of a line shows from the next line and a handful of games may show a small glitch. Not chosen: splitting a line at
  mid-line changes; dot by dot.
- **The user gives their own games to test with** ("Yes, I'll add some"): wanted are two or three plain games, one each
  with DSP-1, Super FX and SA-1, and one European version. They go into the user's games folder (`GBA_GAMES`, default
  `~/Downloads`), needed when 21a reaches its game check (§13).
- **If a wanted game does not come** (*Claude's call, after the builder check*): it blocks no part; our own test programs
  and the public ones stand in. Before the release Claude names each cartridge type that no real game has proven, and
  the user chooses between waiting and releasing with a line about it in the release notes.
- **The plan as played back** ("Write the spec"): the four parts (§3); 50 Hz picked automatically with the TV system
  row; the picture 256×224 with the double-width modes blended down to it (offered and not chosen: keeping them 512
  wide); a touch layout of its own with X, Y, L and R, and turbo for all four face buttons; the list of extras (§7);
  and what is left out (§4, non-goals).

## 3. The parts

One release, built in four parts on one branch (`milestone-21`), each with its own plan:

| Part | What | Done when |
|---|---|---|
| **21a** | The core on the PC for plain and DSP-1 cartridges: `snescore`, proven by public test ROMs, our own test ROMs, homebrew games and the user's games; the machine layer learns the console; the PC tools run it | §10.1 |
| **21b** | Super FX and SA-1 on the PC | §10.2 |
| **21c** | Speed: measured on phone B's small core over USB, then made faster until the aim is met or the user is asked | §10.3 |
| **21d** | The core in the app, every screen and every extra; release 1.7.0 | §10.4 |

21c needs phone B connected. If it is not connected when 21b is done, 21d goes ahead and 21c is done before the
release. If 21d's plan grows past about 13 tasks it may be split into two plans (21d-1 playing, 21d-2 the extras),
still one release. *Claude's call.*

## 4. Goals, non-goals, anti-goals

**Goals**
1. One SNES core, `snescore`, as careful as the others: test-first, proven by public test ROMs and locked fingerprints,
   never crashing on anything a game or a broken file does.
2. One app, one list: a `.sfc` or `.smc` file in the games folder (or alone inside a `.zip`) shows up next to the other
   games and opens the same way. No extra file is ever asked for (§5.5, §5.7).
3. Every extra the other consoles have works for SNES games in 1.7.0 (§7), except what the console or the app has no
   use for (rumble, tilt, colour correction).
4. US and Japanese games at **60.0988 Hz**, European games at **50.0070 Hz**, picked automatically, with a per-game
   override.
5. **Nothing changes for the other consoles' games:** every existing test, fingerprint, locked game, save and save
   state keeps working; GBA speed stays within the milestone 13 floors (97 %), the other cores within 97 % of their
   last bench.
6. Fast on old phones: §2's aim and floor (§5.10).
7. The public pages say what the app now plays (README, About, `PRODUCT.md`, the repo description and topics, the post
   drafts in `docs/RELEASE.md`).

**Non-goals**
- **The other extra chips:** DSP-2, DSP-3, DSP-4, S-DD1, SPC7110, CX4, OBC1, ST010 / ST011, ST018, the S-RTC clock. Such
  a game is refused with the existing "This cartridge type isn't supported yet." message.
- The Satellaview and Sufami Turbo add-ons, the Super Game Boy, the MSU-1 (streamed music for hacks), the Nintendo
  Power cartridges, the arcade boards.
- The mouse, the light guns, the multi-player adapter and a second player (the core reads both controller ports; the
  app drives only player 1, as on the other consoles).
- The double-width (512-pixel) and interlaced modes at their full size (§5.4).
- Exactness for changes a game makes in the middle of a line (§9), and for the order of memory accesses inside one
  instruction or one sound sample.
- Colour correction for SNES games (the 1.4.0 switch does nothing for them, as for the NES); a choice of sound filters.
- Overclocking any of the processors to remove a game's own slowdown.
- `.swc`, `.fig` and split multi-part dumps.
- Renaming the Kotlin package, the `gba_` API or the folder `core/`.

**Anti-goals (a failure even if it works)**
- **Breaking the other consoles.**
- **Fast but wrong:** a speed-up that changes a picture or a sound sample (the fingerprints decide), wrong music speed,
  broken transparency, shaking split screens. Nothing ships until §10's lists pass.
- **A game that half-works silently:** unsupported chips and broken files get a clear message where they can be
  recognised, never a black screen.
- **Borrowed code or copyrighted chip contents:** the core is written from public hardware documentation (the SNESdev
  wiki, the anomie and fullsnes documents, the test ROMs' notes), not from other emulators' code; the sound
  processor's start-up program and DSP-1's firmware and data tables are not copied (§5.5, §5.7).

## 5. The core (21a, 21b)

### 5.1 Where it lives and its API
A new library `core_snes/` (`include/snes.h`, `include/snes_debug.h` for tests, `src/…`), CMake target `snescore`,
depending only on libc and `core_common/`, with the same layering rules as the other cores (no OS, threads or files;
pull-based; heap only at create / load / rewind setup).

`snes.h` mirrors `sms.h` and `nes.h`: create / destroy / load ROM / reset, run one frame, framebuffer, audio read, set
keys, the TV system, the frame rate, CRC-32, the save file (+ dirty flag), state size / save / load, rewind configure /
step back, the RetroAchievements view, cheats, and a debug header for tests. The header's title exists but the app
keeps using the file name, as for the NES.

Kept the same as the other cores, so the platform needs no second path:
- **Picture: BGR555, always 256×224** (the NES's size), after the brightness register. Square pixels. §5.4 says how the
  larger modes fit.
- **Sound:** stereo int16 at **32,768 Hz**. The console's sound chip makes 32,000 samples a second, so the core converts
  up by 1.024 with an interpolation good enough that no tone is audibly dulled or doubled (*the method is the builder's
  call*; the box average of the other cores does not fit an upward conversion).
- **The frame rate** through `machine_fps`: NTSC 21,477,272 Hz master clock, 262 lines of 1,364 clocks with one short
  line every other frame → **60.0988 Hz**; PAL 21,281,370 Hz, 312 lines → **50.0070 Hz**.

### 5.2 CPU, memory and timing
- **The 65816** (inside the 5A22) as a plain interpreter: all 256 opcodes in native and emulation mode, 8- and 16-bit
  registers, decimal mode, the direct-page and bank wrapping rules, `WAI`, `STP`, `BRK`, `COP`, block moves that an
  interrupt can break.
- **Time is counted in master clocks:** every access costs 6, 8 or 12 clocks by address and the FastROM setting;
  internal cycles cost 6; the memory refresh pause of each line is counted.
- **The CPU runs whole instructions.** The other units are caught up to its clock before the CPU can see them: the
  sound processor before any access to its four ports, the picture counters at a register read, a cartridge chip
  before any access to its registers or shared memory, and all of them at each line's end. No event scheduler, as in
  the three other cores of our own after the GBA.
- **Interrupts and timers:** NMI and the H / V IRQ, raised between instructions at the right clock; the VBlank, HBlank
  and automatic joypad-reading flags with their times; the multiply and divide registers.
- **DMA and HDMA:** all eight channels and transfer modes, the CPU stopped for the bytes' time; HDMA per line, its
  set-up at the frame's start, indirect tables, and its meeting a running DMA. Line-by-line effects lean on this, so it
  gets its own tests.
- Open bus where games or tests look at it. Power-on memory contents: a fixed pattern, the same every time.

### 5.3 What a frame is
`snes_run_frame` runs until the first instruction boundary at or after the end of the visible picture (the start of
VBlank), as `sms_run_frame` does, so a key set before a call is seen by the joypad reading that follows.

### 5.4 Picture chip (PPU)
- All eight background modes: 2-, 4- and 8-bit tiles, 8×8 and 16×16, all screen sizes, the tile priorities and mode 1's
  raised layer 3, offset-per-tile (modes 2, 4, 6), mosaic, direct colour, **mode 7** with its matrix, wrapping and fill
  rules and the second layer (EXTBG).
- 128 sprites in all size pairs, 32 sprites and 34 tiles a line with both overflow flags, the first-sprite rotation.
- Windows with their logic, main and subscreen, colour math with the fixed colour, half and clipping, forced blank,
  brightness.
- The memory ports with their address steps and remapping, the read buffers, the H / V counter latch, the status
  registers with the TV system bit, the mode 7 multiplier result.
- **Line by line:** a line is drawn from the registers and memory as they stand when the line starts to be shown, after
  the HDMA writes of the line before.
- **The picture is always 256×224:**
  - *Double-width modes* (5 and 6, and the pseudo-hi-res switch): each pair of half-pixels is averaged into one. That is
    also what a TV of the time showed for games that use the switch for transparency; small text in those modes looks
    slightly softer.
  - *Interlace:* each frame shows its own field at 224 lines.
  - *The 239-line mode:* the middle 224 lines are shown.

### 5.5 Sound (SPC700 and S-DSP)
- **The SPC700** as a second interpreter: all 256 opcodes, its 64 KiB of memory, the three timers, the four ports; run
  in whole instructions, caught up as §5.2 says, its clock (1.024 MHz) kept against the master clock in integers so
  nothing drifts.
- **The start-up program:** the real chip holds a 64-byte program that is copyrighted. We write **our own 64 bytes** for
  the same place with the same documented behaviour: it clears the same memory, answers the same ready values, takes
  the same block-upload handshake and jumps the same way, because games jump back into it at its first address. If our
  own bytes cannot satisfy a game that depends on the original's exact layout, the routine may be answered in C at that
  address. *Claude's call.*
- **The S-DSP, sample by sample:** eight voices with BRR decoding, the four-point interpolation, both envelope kinds,
  pitch modulation, noise, echo with its filter written into sound memory, key on / off timing in samples, mute, the
  end flags. The interpolation table's 512 values are part of the chip; they come from a script with its source named,
  as the palettes do (*the builder finds a documented formula or a source whose licence allows it*, listed in
  `third_party/README.md` if it is data from another project).

### 5.6 Cartridges
- **File format:** a plain ROM image of 32 KiB to 8 MiB. A 512-byte copier header (the size is 512 more than a multiple
  of 8 KiB, rcheevos' rule) is skipped by the core. Anything else is refused as a broken file (`SNES_ERR_ROM`, builder's
  name).
- **Layouts:** **LoROM, HiROM, ExHiROM and ExLoROM**, picked by scoring the internal header at its possible places
  (checksum pair, map byte, sizes, reset vector), since many hacks and homebrew have careless headers. ROM sizes that
  are not a power of two are mirrored as the boards do it.
- **Chips** by the header's map and chip bytes: none, RAM, battery, **DSP-1**, **Super FX**, **SA-1**; anything else is
  `SNES_ERR_UNSUPPORTED_CART`. The games with DSP-2, -3 and -4 carry the same chip bytes as DSP-1, so they are told apart
  by a short table of CRC-32s (numbers only, no names) and refused.
- **RAM size:** the header's size byte; for Super FX boards the expansion-RAM byte of the extended header, and 32 KiB
  when a cartridge has no extended header. The header reader covers this from 21a on.
- **Save:** that RAM when the cartridge has a battery (2 KiB to 128 KiB, up to 256 KiB on SA-1 boards), as a
  plain `.sav`; other emulators' `.srm` files are the same bytes, so saves move both ways. Loading is forgiving, as on the other consoles.
  The app's accepted import sizes (`SaveFiles.SIZES`) and the native save buffers gain the sizes they lack.
- **Game id:** the CRC-32 of the whole file, as for the other consoles. The CRC without a copier header is computed
  where it is needed: box art and patches (§7.4, §7.5).

### 5.7 DSP-1
The chip is a small processor with a copyrighted program. The core answers its **commands** in C from their public
documentation (the 3D projection, rotation, vector, multiply, inverse and triangle commands), with the chip's
fixed-point rounding where it is documented, its register handshake and its mappings on LoROM and HiROM boards. No
firmware file is needed, used or asked for. The sine and inverse tables are computed by our own script from their
formulas, not copied from the chip. One behaviour (the last revision, 1B) serves all DSP-1 games. *Claude's call.*

**What it may be built from** (*Claude's call, after the builder check*): published reverse-engineering write-ups of the
chip, also where they explain an algorithm with code. They are read for the method and the rounding; the code is written
anew, and the sources are named in the plan. Unit tests take their expected values from the write-ups' examples and from
the mathematics, with a stated tolerance; being equal to the real chip in every last bit is not claimed. Proof is the
user's DSP-1 game and our own test picture looking right and steady. If that cannot be reached, Claude asks the user:
use reference code under a GPL-compatible licence, credited in `third_party/README.md`, or refuse DSP-1 cartridges in
1.7.0. *Built in 21a Task 16 (2026-12-18)* from the SNESdev wiki, fullsnes and the commands' geometry: the Snes9x DSP
team's write-up and Nintendo's manual could not be read from the build session (their archive copies were out of
reach), so the projection, attitude and angle-rotation conventions are ours until a real DSP-1 game checks them
(PROGRESS.md, Task 16's rulings).

### 5.8 Super FX (21b)
The GSU as a third interpreter: all opcodes with their prefixes, the 512-byte instruction cache, the pixel cache and
the plot commands in all colour depths and screen heights, the ROM and RAM buffers, the bus ownership bits, both clock
speeds, the stop interrupt, both chip generations; its shared RAM (saved where the cartridge has a battery).

### 5.9 SA-1 (21b)
The second 65816 at 10.74 MHz, using the same interpreter source as the main CPU; the ROM bank switching, the 2 KiB of
internal RAM and the battery RAM with its bitmap view and write protection, the messages and interrupts between both
processors with their replaceable vectors, the DMA with both character conversions, the arithmetic unit, the
variable-length bit reader and the timer. The waiting when both processors use the same memory is approximated
(*builder's call*, as it is documented).

### 5.10 States, rewind, speed
- **Save states:** the scheme the other cores use (header + versioned chunks, atomic load, refused for another ROM or
  another TV system) with its own magic. **Rewind:** the shared packed-difference ring in `core_common/`.
- **Speed.** Phone B's small core is the judge: aim **3×** (plain, DSP-1) and **2×** (Super FX, SA-1) of each game's own
  frame rate, floor **2×** and **1.3×**, every bench scene.
- **The PC estimate until then.** Milestones 19 and 20 compared a core with the slowest GBA scene on the PC. That is too
  kind to a core in C: the GBA's phone number is made with ARM64 assembly, which the PC does not run. The fair ratio
  comes from the same C code on both: **about 9 times slower on phone B's small core than on the PC** (7.7–8.9 in
  milestone 7a's table; 8.1–9.8 for 7b's C-only phone build against the PC bench of 2026-12-13. The "about 13" in the
  17a notes mixed two versions of the code). By it, in PC frames per second for 60 Hz games:

  | | Floor | Aim |
  |---|---|---|
  | Plain and DSP-1 | 2× ≈ 1,080 | 3× ≈ 1,620 |
  | Super FX and SA-1 | 1.3× ≈ 700 | 2× ≈ 1,080 |

  For scale: the NES core makes 1,850–2,230 and the GBA core 1,150–2,140 in games. 21a and 21b
  record their numbers against this table and are written to be fast from the start (tile rows decoded whole, hidden layers skipped, sound in batches, the waiting loops of both
  processors recognised only where no result changes), but have no speed gate of their own.
- **21c** first measures on the phone (all cores, which also settles the real ratio and the open phone checks of
  milestones 18 to 20), then speeds up what the profile shows: better C first, then NEON for the picture and the sound,
  then ARM64 assembly. Each step is kept only if it measures as a win on phone B and every fingerprint stays the same on
  the PC, the emulator and the phone, with the fast pieces on and off, as in milestone 7b.

### 5.11 The machine layer
`machine/` gains **`MACHINE_SNES`** (last in the list); every call forwards to `snes_*`; the TV system through
`machine_snes()`.

- **Keys:** two new console buttons, **X and Y**. Bits 0–9 stay as they are; bits 10–13 are the app's own (fast-forward,
  rewind, Turbo A, Turbo B) and stored key bindings are named by bit, so nothing existing moves: X and Y take new bits
  above them (14 and 15 fit `machine_set_keys`' 16 bits), Turbo X and Turbo Y two more that only the app sees. That is
  past 16 bits, so the app's path (`emu_set_keys`, `turbo.c`, `jni_bridge.c`, `KeyMap`) widens, and the cut to the Game
  Boy's eight buttons for every console but the GBA (`emu_thread.c`) learns the SNES. *Builder's call in the details.*
- **Detection:** the content checks that exist (NES, GBA, Game Boy) run first, and for a file named `.sfc` / `.smc` the
  GBA and Game Boy ones only with their logo, as for the Sega files. Then the ending decides. A file whose ending says
  nothing is an SNES game if its internal header's checksum pair and map byte are right. *Claude's call.*
- **TV system Auto:** the country byte of the internal header when that header is valid; else the European name tags the
  NES uses; else NTSC.

In 21a the PC tools run SNES games: `testrunner`, `gbabench`, the viewer, the frame hash and the game check.

## 6. The app — playing (21d)

### 6.1 Native layer
`emu_thread.c` and `jni_bridge.c` go through `machine/`; they learn the new kind, pass the TV system before the load and
the two new buttons. `libgbaemu.so` links the fifth core.

### 6.2 Finding and opening games
`.sfc` and `.smc` join the folder scan, the zip reader, the first-start text and `Console.of` (the Kotlin twin of
`machine_detect`). `Console` gets **`SNES`** (256×224, shoulders, X and Y, mark "SNES", family `"snes"`). Unsupported and
broken files show the existing messages.

### 6.3 Picture and buttons
- The picture is 256×224 everywhere it is shown: the game, the layout editor, state slots, the Continue card, the
  cartridge labels, screenshots (1024×896).
- **Buttons:** D-pad, A, B, X, Y, L, R, Select, Start, and **Turbo A, B, X and Y**, as milestone 18's spec planned.
- **Touch layout: a new family, `snes`**, upright and sideways with its own defaults and its own editor entry. The four
  face buttons sit in the console's diamond: X top, Y left, A right, B bottom. Existing layouts are untouched.
- **Keyboard and controller:** X, Y, Turbo X and Turbo Y join the key table. A controller's X and Y buttons are their
  defaults, by name, as A and B are today; the turbos are unbound; the keyboard defaults are the builder's call among the
  free keys. A key the player has already given to something else stays with it. For the other consoles' games X and Y do
  nothing.
- The 13 console skins colour SNES games too. Screen filters work as for the others.

### 6.4 The game list and game settings
SNES games carry their printed console mark like the others. Game settings gets the **TV system: Auto / 60 Hz / 50 Hz**
row the NES has. How the mark, the layout and the buttons look: impeccable's job, keeping to `DESIGN.md`.

## 7. The app — the extras (21d, same release)

### 7.1 Cheats
**Game Genie** (`XXXX-XXXX`), **Pro Action Replay** (eight hex digits, `AAAAAAVV`) and **raw codes** (`AAAAAA:VV`,
`AAAAAA?CC:VV`), typed and imported from libretro's SNES `.cht` files, whose codes are the first two forms. Through
`machine_cheat_check` / `machine_cheats_set` with the core's own type numbers (0 = auto). A code in work RAM is written
each frame; one in the cartridge's space changes what the processors read there. The codes with placeholders
(`??`, `XX`) that some files hold are skipped with the existing note. The empty cheat list names the console's kinds.

### 7.2 RetroAchievements
SNES is console **3**. The game is identified by the MD5 of the file without a copier header (`rc_hash_snes`); our glue
computes it and a test pins it. Memory as rcheevos' `rc_memory_regions` for console 3: the 128 KiB work RAM at 0, the
cartridge RAM from 0x020000, the SA-1's internal RAM at 0x0A0000. Achievements, the list, progress and challenge pills,
leaderboards and Hardcore work as for the other consoles (Hardcore stays off by default until RetroAchievements approves
the app).

### 7.3 Delta skins
Imported `.deltaskin` files with `gameTypeIdentifier` **`com.rileytestut.delta.game.snes`** are accepted as skins for the
SNES family, one active skin per family as today; their inputs add `x`, `y`, `l` and `r`. The message for another
console's skin names SNES too.

### 7.4 Patches, turbo, filters, screenshots
1.4.0's player kit works for SNES games. Two additions for patches, because SNES dumps exist with and without a
512-byte copier header and patches were made for both:
- **UPS and BPS** carry their source's size and checksum: a patch also matches a game **without** its copier header, as
  1.5.0 does for the NES's header; the header is put back in front of the result. A patch whose source is the game
  **with** a header, when the player's file has none, matches when the checksum fits a header of 512 zeros; otherwise it
  is refused as today.
- **IPS** carries no check, and one made for the other kind of file lands 512 bytes off and breaks the game without a
  word. So the patch's own page (Game settings of the patched game) gets a row **Patch made for: Auto / A file without a
  header / A file with a header**. Auto looks for evidence: a patch record that writes a correct checksum pair into the
  internal header in exactly one of the two forms; else a result whose real sum equals its header's in exactly one form;
  else the plain form. If Auto was wrong, the player changes the row. Another choice makes
  it another game with its own save. It is kept with the patch's list entry, not with
  the game id, because the id is the patched game's CRC. *Claude's call, after the builder check; the wording is the
  builder's.*

### 7.5 Box art
libretro's "Nintendo - Super Nintendo Entertainment System" list, found by the CRC-32 without a copier header.
Downloaded only when the game list holds an SNES game, as today.

## 8. Words and the release
- Text in the app, README, `PRODUCT.md`, About, the repo description and topics, and the post drafts say the app plays
  SNES games, and the release notes name the chips that work and say that the rarer ones do not.
- A cartridge type proven only by test programs is named in the release notes (§2: the user decides before the release).
- Version **1.7.0** (`versionCode` + 1), released by `docs/RELEASE.md` — pushing and publishing only on the user's OK.
- Branch `milestone-21`, merged into `main` with `--no-ff` when 21d is done.

## 9. Approaches considered

**The core** (decided 2026-12-09): our own; not snes9x (no commercial use, so not GPL-compatible), bsnes or Mesen2
(allowed, slow on cheap phones).

**How the core is built** (the user's pick, 2026-12-17):
1. **Processors by whole instructions, catching up with each other where they meet; the picture line by line; the sound
   sample by sample** — the fastest and simplest; exact for line-by-line effects, which is what SNES games use; a change
   in the middle of a line shows from the next line, so a handful of games may show a small glitch. **Chosen.**
2. The same, with a line split where a game changes the picture in the middle of it — fixes most of those glitches and
   costs time only in games that do it, for more code and tests in the picture chip. It can be added later on top of 1.
3. The picture dot by dot, as on the NES — the most exact, several times the picture work; very likely too slow for the
   goal, as the NES first was.

**Cartridges, release shape, speed goal:** §2 has the options and the picks.

**Not offered:** running the sound processor on a second thread (results could differ from run to run, which breaks the
fingerprints, states and rewind).

## 10. Done when

### 10.1 Part 21a — plain and DSP-1 cartridges
- Unit tests for every piece: 65816 and SPC700 opcodes, flags, modes and cycle counts; access speeds; interrupts; DMA
  and HDMA; each picture-chip register, the eight modes, sprites and their limits, windows, colour math, mode 7; the
  blending of §5.4; each sound-chip voice feature, echo and the conversion to 32,768 Hz; our start-up program; the header
  scoring and the four layouts; the DSP-1 commands; both TV systems; state round trip, rewind, cheats, the
  RetroAchievements view; detection.
- Public test ROMs and test data (downloaded with the user's OK, pinned SHA-256 sums, never committed), all through
  `dev.sh test`. The builder confirms each one's source and licence and lists the final set in the plan. The candidates:
  - **gilyon's snes-tests** (MIT): every test of both processors passes.
  - **SingleStepTests** for the SPC700 (MIT, about 16 MB) and the 65816 (MIT, about 490 MB as a repository; a sample of
    each opcode is enough): results and cycle totals match; the order of accesses inside an instruction is not compared.
  - **undisbeliever's snes-test-roms** (Zlib): the hardware tests for DMA, HDMA and the picture chip look right, locked as
    fingerprints; those that need mid-line exactness are recorded and skipped.
  - **PeterLemon's SNES programs** (free to download, no licence stated): the CPU, SPC700 and picture demos, locked as
    fingerprints.
  - **blargg's SPC700 and S-DSP tests**, if a trustworthy download is found: as far as a time-boxed task gets them, each
    result recorded.
  - **The 240p Test Suite**'s SNES build: its screens look right, locked.
- **Our own test ROMs** (built by a script and committed, as for the other cores): the layouts' banking, a save written
  and read back, the double-width blending, a DSP-1 picture, a sound piece.
- A handful of free homebrew games (free licences, pinned sums) in the game check and locked, next to the existing
  entries.
- **The user's own plain, DSP-1 and European games**, as far as they have come (§2) ("game H", "game I" and so on in every tracked file), each played by
  a button script past its title screen into play, one of them through a save and reload, checked by eye and ear, then
  locked. Names and paths only in the gitignored `tests/games/games.local.txt` and `tests/bench/scenes.local.txt`.
- The PC viewer plays an SNES game with sound at both rates; the bench reports the new core's scenes; the numbers are
  recorded against §5.10's table.
- Every other console's tests, fingerprints and locked games unchanged; speeds within goal 5.

**Result (21a, 2026-12-19):** every point above is met (PROGRESS.md, 21a Task 18's entry, point by point), except the user's own games, of which none had come: no real game has proven HiROM, ExLoROM, ExHiROM, DSP-1, battery RAM or European cartridges yet. Speeds were recorded against §5.10 on battery power and the other cores' comparison waits for a run on mains power.

### 10.2 Part 21b — Super FX and SA-1
- Unit tests for every opcode and unit of both chips.
- PeterLemon's GSU test programs (every opcode group) pass; our own test ROMs for both chips (Super FX plotting in each
  depth; SA-1 messages, DMA conversions, arithmetic, bit reader, timer) locked as fingerprints.
- The user's Super FX and SA-1 games, as far as they have come (§2), played, checked and locked as in 21a. States and rewind replay exactly with both
  chips running.
- Bench scenes for both, recorded against §5.10's table; 21a's results unchanged. A chip without a real game gets a scene
  of our own that keeps the chip busy all the time, which is harder than most games; the report says it is not a game.
- **Result (2026-12-21): met**, except that none of the user's Super FX or SA-1 games has come (none was in the Downloads folder), so no real game has proven either chip: `docs/PROGRESS.md`, 21b Task 13, goes through each point. PC speed on mains power: `snes_superfx` 1,079 fps, `snes_superfx_busy` 390, `snes_sa1` 828, `snes_sa1_busy` 1,046.

### 10.3 Part 21c — speed
- Every core's scenes measured on phone B's small core, and the PC-to-phone ratio for plain C recorded.
  *(2026-12-24: measured on phone A by the user's choice; ratio 7.3–9.3, about 8.2 on average; how phone A compares with
  phone B is in 21c's plan, "The baseline".)*
- The aim met: 3× for plain and DSP-1 scenes, 2× for Super FX and SA-1 scenes. Or, from the floor (2× / 1.3×) up, the
  profile shows no further step worth its work: then the reached numbers are reported and the release may ship. Below the
  floor: the user is asked.
- Every fingerprint the same on the PC, the emulator and phone B, with the fast pieces on and off.
- The phone checks still open from milestones 18 to 20 (`docs/PROGRESS.md` Notes) run in the same session.

*Result (2026-12-24, phone A): met.* snes_demo 2.22 → 6.49×, snes_dsp1 2.84 → 3.65×, snes_gothicvania 2.35 → 6.16×, snes_bot_manager 1.40 → 4.80×, snes_pinkwall 1.33 → 4.91×, snes_240p_pal 1.55 → 7.56×, snes_superfx 2.44 → 4.34×, snes_superfx_busy 0.86 → 1.67×, snes_sa1 1.70 → 2.36×, snes_sa1_busy 2.19 → 3.38×. Nine scenes meet their aim; snes_superfx_busy is
over its floor (1.3×), and the profile shows no further step worth its work short of a recompiler. Every fingerprint is the same on
the PC, the emulator and phone A; there are no hand-written fast pieces to switch off. The ratio for plain C is now 7.5–9.1, about 8.1 on average.
Game F (NES) runs at 3.48×, under milestone 19's 4×: the user was asked and wants no NES speed work now (2026-12-24). One bench run on phone B stays open.

### 10.4 Part 21d — the app and the release
- All tests pass (unit, CTest, Kotlin, on-device, `games --check`), with new ones for SNES.
- **Claude's check on the phone emulator:** an SNES game next to the other consoles' games in one list, opened; a save
  surviving closing the app; a state saved and loaded; rewound, fast-forwarded; a game at 50 Hz and the TV system
  override; upright and sideways, light and dark; the layout in the editor; X, Y, L, R and all four turbos by touch,
  keyboard and controller keys; old key bindings kept after the update; a typed cheat and an imported `.cht`;
  achievements with the pretend RetroAchievements server; an imported SNES Delta skin; box art; a patched game from each
  patch kind, with and without a copier header; a filter; a screenshot; a zipped game; a double-width screen; the
  unsupported-chip message; a Super FX and an SA-1 program; a backup made and restored. impeccable finish review `ship`
  for the changed screens; `ponytail-review` of the whole branch, its findings fixed.
- **Phone B over USB:** the installed release's "Show speed" while playing one game (or, without one, our test program)
  of each cartridge type; the app's
  other consoles still open and play.
- §10.3 met. Release 1.7.0 built, checked and — on the user's OK — published.

*Phone check (2026-12-24): met, on phone A by the user's choice.* "Show speed" at fast-forward's Max: plain 24–33×, HiROM 33–35×, European 42–44×, DSP-1 21×, Super FX 22–23×
(8.6× in the scene where it never stops), SA-1 11×, all with our test programs or homebrew; the other consoles open and play. No real game has proven Super FX, SA-1, DSP-1, HiROM,
ExLoROM, ExHiROM, battery RAM or European cartridges: the user chose to release with a note about it (§2).

*Release (2026-12-24): met.* 1.7.0 was built, checked (the update from 1.6.1 and from 1.6.0 on the phone emulator keeps games, saves, states and a changed controller button) and, on the user's
"Yes, release it", published as `v1.7.0`. With it §10.4 and milestone 21 are done; the numbers are in `docs/PROGRESS.md`, 21d Task 15.

## 11. Constraints
- Everything in `CLAUDE.md`: test-first, one commit per task, one task per new session, ponytail for code, impeccable +
  `DESIGN.md` for UI, documents updated every task, Claude runs every test itself, the public-safe rule (test data uses
  made-up names; commercial game titles never appear in tracked files, code comments or CRC tables).
- **No ROMs, firmware or copyrighted test material committed.** Downloads by `tools/fetch_test_roms.py` with pinned
  SHA-256 sums, **after the user's OK**; our own test ROMs (built by a script) may be committed.
- No new third-party code; no new integrations or network calls (box art and RetroAchievements use the existing ones).
- The phone emulator is x86_64, so ARM64 code can only be tested and measured on a real phone: 21c cannot be finished
  without phone B (or another ARM phone, with the numbers then judged with the user).
- Ask before installing anything on a phone.

## 12. Left to the builder
- File layout inside `core_snes/`, the opcode decoders' shape (and how one 65816 source serves both the CPU and the
  SA-1), the memory map's shape, the state chunk list.
- The exact clock within a line at which the picture is taken and HDMA runs, guided by the test ROMs.
- The sound conversion (§5.1), the interpolation table's source (§5.5), the DSP-1 tables' script (§5.7).
- The header scoring's details and the CRC-only table (§5.6); the new key bits and keyboard defaults (§5.11, §6.3).
- The final test-ROM list and which homebrew games go into the game check and the README screenshots.
- How the console mark, the touch layout's defaults and the new buttons look (impeccable).
- The order of tasks, and splitting 21d into two plans if it grows.

## 13. The user's steps
1. ✅ **Approve this spec** (2026-12-17).
2. ✅ **OK the downloads** (given 2026-12-17 with the approval): the test material of §10.1 (about 510 MB at most, nearly all of it the 65816 single-step data)
   and a handful of free homebrew games — all free to download, none committed.
   ✅ **OK 21b's downloads** (given 2026-12-19 with the approval of 21b's plan, "Approve, downloads OK"): §10.2's material in the 21b plan's table — PeterLemon's GSU programs and
   VitorVilela7's SA-1 speed test, about 2.1 MB, free to download, none committed.
3. **Put their own SNES games into the Downloads folder** (§2), before 21a's game check; the Super FX and SA-1 ones
   before 21b's.
4. ✅ **Connect a phone over USB** for 21c, and again for the release check (phone A, 2026-12-24).
5. ✅ **The OK to push and publish 1.7.0** (given 2026-12-24, "Yes, release it").
