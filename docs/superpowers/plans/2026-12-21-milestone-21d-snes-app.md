# Milestone 21d — SNES games in the app, every extra, release 1.7.0 — Implementation Plan

> **For agentic workers:** execute with superpowers:executing-plans, **one task per session** (`CLAUDE.md`: every
> task starts in its own new session, which first reads `CLAUDE.md`, `docs/PROGRESS.md`, the spec, this plan and the
> code the task touches); never subagent-driven. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** DreamBoy opens `.sfc` and `.smc` games (also alone inside a `.zip`) from the same game list as its other
consoles' games, with everything that applies — saves, states, rewind, fast-forward, the TV system setting, touch
buttons with X, Y, L and R in a layout of their own, four turbo buttons, cheats, RetroAchievements, Delta skins, box
art and the 1.4.0 player kit with patches for files with and without a copier header — and ships as DreamBoy 1.7.0.

**Architecture:** 21a and 21b left the core (`core_snes/`) behind `machine/` (`MACHINE_SNES` 8, `machine_snes()`),
already linked into `libgbaemu.so`, and `machine_set_keys` already passes X and Y (bits 14–15) to an SNES machine. The
Android C layer goes through `machine_*` since 19b, so the native work is: one more console number, the TV system
before the load, the key path widened past 16 bits (Turbo X and Turbo Y at bits 16–17), and the RetroAchievements
hash and memory view. The picture is 256×224, the NES's size, so no frame shape, texture or screenshot size is new.
Kotlin gains `Console.SNES` (family `"snes"`); the places that know about consoles grow one branch each (the compiler
finds every `when`). New in kind, not only in number: two more console buttons and two more turbo buttons through
`KeyMap`, `TouchLayout`, the layout editor, the key table and Delta skins; and patches that must cope with the
512-byte copier header, including a per-patch "Patch made for" choice for IPS.

**Tech Stack:** C11 (NDK 27.2, CMake) in `platform/android/` and `platform/ra/`; Kotlin 2.2 + Jetpack Compose in
`app/`; PC unit tests (`tests/unit/`), JVM tests (`app/src/test`), on-device tests (`app/src/androidTest`); the
impeccable skill for UI; `bash tools/dev.sh <unit|test|jvmtest|apk|install|androidtest|games|bench|phone-bench|apk-release>`.

**Spec:** `docs/superpowers/specs/2026-12-17-milestone-21-snes-design.md` (§3, §4 goals 2–7, §5.6's save sizes and
game id, §5.10's floor, §5.11's keys and detection, §6, §7, §8, §10.3, §10.4, §11, §12, §13). How the core works and
what 21a and 21b left open: `docs/PROGRESS.md` (Completed "Milestone 21a" and "Milestone 21b", Next, Notes). The
models: `docs/superpowers/plans/2026-12-14-milestone-20b-sms-app.md` and
`docs/superpowers/plans/2026-12-13-milestone-19b-nes-app.md`, with their PROGRESS.md entries (what went wrong there is
in "Review Focus" below).

## How 21d stands to 21c (speed on phone B)

21c is its own part with its own plan (spec §3, §5.10, §10.3); it needs phone B over USB and is **not** in this plan.
Spec §3: "If it is not connected when 21b is done, 21d goes ahead and 21c is done before the release."
**Since 2026-12-24:** 21c has its plan (`docs/superpowers/plans/2026-12-24-milestone-21c-snes-speed.md`), measured on **phone A**, which the
user chose that day. Where this plan says phone B for 21c and Task 14, read phone A. **21c is done (2026-12-24) and §10.3 is met; Task 14 was done the same day.**

- **Tasks 1–13 need no phone.** They run on the PC and the phone emulator, one after another, without waiting.
- **Before every task, `adb devices`.** If phone B is listed: finish the task in hand, then tell the user and start
  21c in its own session (measure first with `bash tools/dev.sh phone-bench --runs 3`, then write 21c's plan); 21d
  goes on after it. 21c may change `core_snes/`; 21d does not, so the two do not collide in files, but they must not
  run at the same time in this checkout.
- **Task 14 is the gate (passed 2026-12-24, on phone A).** It waited for: 21c done (§10.3 met — the aim, or from the floor of 2× plain and
  1.3× Super FX / SA-1 up with no further step worth its work) and §10.4's phone check. Below the floor, **the user is
  asked** (spec §2). Without a phone when Task 13 is done, the work stops there and says so: nothing is released on
  the PC estimate alone, unless the user decides that.
- **Task 15 (the release) waits for Task 14 and for the user's word.** (Done 2026-12-24.)
- For scale (PC, mains power, 2026-12-20): `snes_superfx_busy` 389.6 fps is under §5.10's PC floor of about 700; the
  plain game scenes sit near their floor of about 1,080. That is 21c's work, not a 21d task.

## What needs the user

| What | When | Kind |
|---|---|---|
| Approve this plan | before Task 1 | approval |
| Their own SNES games in `~/Downloads` (spec §13 step 3) | any time before Task 14 | optional; without them Task 14 names each cartridge type no real game has proven and the user chooses: wait, or release with a line in the notes (spec §2) |
| Connect a phone over USB | for 21c and Task 14 | ✅ phone A, 2026-12-24 (spec §13 step 4) |
| OK to install on the phone | Task 14 | ✅ given 2026-12-24 for phone A ("Yes, back up first") |
| Speed below the floor | Task 14, if it happens | did not happen (2026-12-24) |
| The laptop on mains power for one `bench --runs 3 --check` | Task 13 (else it stays open and Task 14 asks again) | the user's step; 21b Task 13 left it open |
| OK to restart the phone emulator | only if it hangs | asked at that moment (`CLAUDE.md`) |
| 1.6.1 | Task 15 | settled: released first, on 2026-12-24 (`v1.6.1`), so 1.7.0's notes need not name its fix |
| The 20-topic limit on GitHub (`snes`, `snes-emulator` need two old topics dropped) | Task 15 | ✅ decided 2026-12-24: `gameboy-advance-emulator` and `gbc-emulator` dropped, as this plan proposed |
| OK to push, tag and publish 1.7.0 | Task 15 | ✅ "Yes, release it", 2026-12-24 (spec §13 step 5) |

**Downloads and installs: none are planned.** Every test file is made from our own ROMs in `tests/own_roms/` or is
21a's already-fetched material in `tests/roms/`. The test Delta skin is made from `tests/skins/Standard.deltaskin`.
The app's own run-time fetches (libretro's SNES list and cheat folder) are the existing calls with one more list name;
a `HEAD` request is not a download; Task 6 Step 0 reads a sample of libretro's SNES `.cht` files (a few hundred bytes
each, what the app fetches at run time), as 20b's Task 5 did — approving this plan covers it. If a task finds it
needs anything else from the internet, it stops and asks.

## Global Constraints

- Branch **`milestone-21`** (21a's and 21b's; pushed 2026-12-24); merged into `main` with `--no-ff` in Task 15 (2026-12-24). Push,
  tag, release and `gh repo edit` only on the user's word at that moment.
- Test-first; one commit per task; commit messages end with the Co-Authored-By trailer the session's attribution
  names. `ponytail` before code, `ponytail-review` on each finished task's diff; **every new or changed piece of UI
  goes through the impeccable skill**, keeping to `DESIGN.md` and `PRODUCT.md` (each task below says which pieces).
- **No core changes** in `core/`, `core_gb/`, `core_nes/`, `core_sms/`, `core_snes/`, `core_common/` (except a fix a
  review finds, then test-first, with every fingerprint and lock unchanged); `machine/` only if a task proves it needs
  a call it lacks (then test-first in `tests/unit/test_machine.c`). Every fingerprint, test-ROM result, `games --check`
  (59 / 59) and `bench --check` hash stays identical.
- **Nothing changes for the other consoles' games** (spec goal 5, anti-goal 1): every existing test keeps passing
  (2026-12-21: unit 1215, CTest 656 + 10 slow, `games --check` 59 / 59, JVM 443, on-device 195 — but see Task 1: the
  on-device `FingerprintTest`, `StateTest` and `RewindTest` expect 44 entries while `tests/expected_frames.json` holds
  50 since 21a and 21b added six `own_snes_*` entries); a settings file, key-binding store, game list, layout file,
  game-settings store and backup written by 1.6.x read as before (and, where written back without a change for SNES,
  byte-identical); existing saves and states keep loading.
- Console number: `EMU_CONSOLE_SNES = 7` = `NativeBridge.CONSOLE_SNES` = `Console.SNES.native` = `MACHINE_SNES - 1`.
  TV system numbers: `snes_tv_t` (0 NTSC, 1 PAL) = `GameSettings.TV_NTSC` / `TV_PAL`; `-1` = auto.
- Picture BGR555 256×224 (spec §5.1); sound 32,768 Hz; frame rates only from `machine_fps` (60.0988 NTSC, 50.0070
  PAL), never a constant in the app.
- **Key bits** (spec §5.11): 0–9 the GBA's, 10–13 the app's (fast-forward, rewind, Turbo A, Turbo B) — all unchanged;
  **14 = X, 15 = Y** (`SNES_KEY_X` / `SNES_KEY_Y`, what `machine_set_keys` already passes); **16 = Turbo X, 17 = Turbo
  Y**, which only the app's C layer sees. Stored key bindings are named by bit (`kbd.<bit>` / `pad.<bit>`), so none
  moves.
- **Public-safe:** no commercial game titles, phone models or personal details in tracked files or commit messages;
  test files are made up or our own (`tests/own_roms/snes_demo.sfc`, `snes_hirom.sfc`, `snes_hires.sfc`,
  `snes_dsp1.sfc`, `snes_superfx.sfc`, `snes_sa1.sfc`) or 21a's homebrew in `tests/roms/homebrew/` (never committed).
  `python tools/public_scan.py` says `clean` before each commit, `--history` before any push.
- UI text: sentence case, buttons start with a verb, no "…", "&", "please", "!" (`UiTextTest`). Touch targets ≥ 48 dp.
- Build and test only through `bash tools/dev.sh …` (Git Bash); never two Gradle commands at once; the full
  `unit` + `test` (5–25 min) runs in the background; grep a unit log for `runtime error` (the harness does not fail on
  UBSan reports). A full `androidtest` takes 5–11 minutes and Android's Watchdog can kill the emulator's system
  server: wait for a load below 1.5 (`adb shell uptime`) and rerun. Restart the phone emulator
  freely (user decision 2026-12-24); ask the user before installing on a phone; drive the emulator by element text (uiautomator dump), never blind coordinates. Claude
  runs every check — **no user check** in this plan.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, status row 21, Next = the next task
  and its first command, Last updated), check no document is stale (`CLAUDE.md`'s list); reply with the caveman
  skill; then start the next task in its own new session.

## Decisions settled here (spec §12 and the builder's calls)

- **One plan, 15 tasks.** Spec §3 allows a split past about 13 (21d-1 playing, 21d-2 the extras). Not split: both
  halves would share the branch and the release, the first would end with nothing to ship, and the two tasks over 13
  come from giving the key path (Task 5) and the IPS choice (Task 10) tasks of their own, so that a reviewer can
  reject one without its neighbour.
- **Console:** `Console.SNES(native = 7, 256, 224, hasShoulders = true, mark = "SNES")`, `raId` 3, family `"snes"`,
  `familyName` "SNES", new `hasXY` (true for SNES only). `Console.FAMILIES = listOf("gba", "gb", "nes", "sms", "gg",
  "snes")`.
- **Detection in Kotlin** is `machine_detect`'s twin again: `.sfc` / `.smc` endings (any case); under those endings a
  GBA or Game Boy header counts only with its logo (today's `sega` flag becomes `needsLogo`, as the C side renamed
  it); a name that decides nothing (`quest.bin`, also alone in a zip through "Open one game") is an SNES game when
  `Console.snesHeader(rom)` holds — the Kotlin twin of `snes_header_valid` (`core_snes/src/cart.c`: a copier header
  skipped when `size % 8192 == 512`, then the best-scored internal header at `$7FC0` / `$FFC0` / `$40FFC0` with a
  right checksum pair and a map byte that fits its place). The test cases are `tests/unit/test_machine.c`'s
  `machine_detect_snes` ones, byte for byte.
- **The update trap of 20b's review, for SNES:** 1.6.x's "Open one game" tried any file as a GBA game and kept it as
  one. `Library.load`'s repair (an outside entry marked GBA whose file name says another console) is widened from
  Sega names to SNES names.
- **The TV system** reaches the core through 19b's "next game" statics (`setGameOverrides(saveType, clock, tv)`,
  `setGameName(name)`): `emu_create`, for a `machine_snes` machine, calls `snes_set_tv(s, tv == EMU_AUTO ?
  snes_tv_auto(rom, size, name) : tv)` before `machine_load_rom`. `emu_tv` answers `snes_tv` for it. What Auto chose is
  remembered as for the NES (`GameSettings.rememberTv`); the TV row is offered for NES, SMS and SNES.
- **Keys in C:** `emu_set_keys(emu_t *, uint32_t)`; `turbo.h` gains `TURBO_X_BIT (1u << 16)`, `TURBO_Y_BIT (1u <<
  17)`; `turbo_apply` returns `uint32_t`, keeps the console's buttons `0xC3FF` and turns the four turbo bits into A,
  B, X, Y presses on the shared counter; `jni_bridge.c`'s `setKeys` passes `pressed & (0xC3FF | the four turbo
  bits)`; `emu_thread.c`'s cut per console becomes: SNES `0xC3FF`, GBA `0x3FF`, every other console `0xFF` (so X, Y
  and the shoulders never show in another console's `emu_keys_seen`). `key_latch` is already `unsigned`.
- **Keys in Kotlin:** `KeyMap.X = 1 shl 14`, `Y = 1 shl 15`, `TURBO_X = 1 shl 16`, `TURBO_Y = 1 shl 17`;
  `KeyMap.CONSOLE_BUTTONS = 0xC3FF` beside `GBA_BUTTONS`; `MainActivity`'s `setKeys` call passes `CONSOLE_BUTTONS or`
  the four turbo bits. Defaults: keyboard **X = `D`, Y = `C`** (the PC viewer's keys; both free), controller **X =
  `KEYCODE_BUTTON_X`, Y = `KEYCODE_BUTTON_Y`**; Turbo X and Turbo Y unbound. **A key the player already gave to
  another button stays with it** (spec §6.3): `KeyBindings.key(bit, device)` answers `NONE` for a button with nothing
  stored whose default key is stored for another button.
- **Touch layout:** `LayoutItem` gains `X("x", "X")`, `Y("y", "Y")`, `TURBO_X("turbo_x", "Turbo X")`,
  `TURBO_Y("turbo_y", "Turbo Y")`, shown only where `console.hasXY`. The four face buttons sit in the console's
  diamond — X top, Y left, A right, B bottom — upright and sideways; L and R as on the GBA layout. With Turbo buttons
  on, an SNES layout shows four turbo buttons. Where the defaults sit, and how four turbo buttons fit without
  covering the picture sideways, is impeccable's call (spec §12); the tests pin only that every default box is inside
  the screen, none overlaps another and none is under 48 dp. `LayoutStore` keys `snes_upright` / `snes_sideways`,
  written only once edited.
- **Skins:** the 13 built-in skins colour SNES games (X and Y take the A / B colours). **Delta skins:**
  `DeltaSkin.SNES = "com.rileytestut.delta.game.snes"` → family `"snes"`; inputs `x` → `KeyMap.X`, `y` → `KeyMap.Y`
  (added to the input table for every skin; in a skin of a console without them they press nothing, as L / R do
  today). `Settings.skinImportSnes`, key `touch_skin_import_snes`. `SkinProblem.OTHER_CONSOLE` reads "This skin is for
  another console. Only SNES, NES, Game Boy, Game Boy Color and GBA skins work." (`DeltaSkinTest.problems` then uses
  `com.rileytestut.delta.game.n64` as the other console).
- **Cheats:** `SNES_CHEAT_TYPES = listOf("Auto", "Pro Action Replay", "Game Genie", "Raw")` (`snes_cheat_type_t`,
  indices = type numbers); `cheatKinds` "Pro Action Replay, Game Genie or raw".
- **RetroAchievements:** console 3. `ra_game_hash` for `RA_CONSOLE_SNES 7`: the MD5 of the file without a copier
  header, by the rule in `third_party/rcheevos/src/rhash/hash.c`'s `rc_hash_snes` (Task 7 reads it and pins it);
  `emu_thread.c`'s `memory_of` serves `snes_ra_peek` (work RAM at 0, cartridge RAM from 0x020000, SA-1 I-RAM at
  0x0A0000 — `_rc_memory_regions_snes` in `consoleinfo.c`).
- **The headerless id:** `GameId.bare(rom, console: Console? = null)` — as today for an NES file; for
  `console == Console.SNES` and `rom.size % 8192 == 512`, the CRC of everything after the first 512 bytes; else null.
  Box art and Find cheats online try the headerless id first for a headered SNES file (libretro's list holds
  headerless dumps), then the whole-file id. The game id (save file, states, settings) stays the whole-file CRC
  (spec §5.6): the same game with and without a copier header is two list entries with two saves.
- **Box art and cheat lists:** `SYSTEMS[SNES] = "Nintendo%20-%20Super%20Nintendo%20Entertainment%20System"`, files
  `names-snes.tsv`, `cheat-files-snes.txt`. Task 6 Step 0 checks the `.dat`'s size by `HEAD` against `MAX_LIST`
  (5 MiB) and raises the cap only if it must.
- **Saves:** `SaveFiles.SIZES` gains 2048, 4096 and 262144 (spec §5.6: 2 KiB to 128 KiB, 256 KiB on SA-1 boards).
- **UPS and BPS with a copier header** (spec §7.4), `Patch.apply(source, patch, kind, console: Console? = null,
  made: Int = MADE_AUTO)`: when the whole file's CRC is not the patch's source CRC, for an SNES source — (a) the file
  has a copier header and its headerless CRC fits: the bytes after the header are patched and the header put back in
  front; (b) the file has none and the CRC of 512 zero bytes followed by the file fits: that is patched, the target
  CRC checked, and the first 512 bytes dropped again. So the result has a copier header exactly when the player's file
  has one. Otherwise refused as today. `Patch.fits(source, sourceId, console)` accepts the same three ids;
  `PatchMatch.fill`'s headerless pass covers SNES games beside NES ones.
- **IPS and the copier header** (spec §7.4): `const val MADE_AUTO = 0`, `MADE_BARE = 1` (a file without a header),
  `MADE_HEADERED = 2`. `Patch.ipsMadeFor(source, patch): Int` gives Auto's answer, `MADE_BARE` or `MADE_HEADERED`:
  (1) a patch record that writes a checksum pair whose two words add up to `0xFFFF` at the internal header's place
  (`$7FDC`, `$FFDC` or `$40FFDC`) in exactly one of the two forms (as written, or 512 bytes further on); (2) else both
  results are made and the one whose real byte sum equals its header's checksum, if exactly one does; (3) else the
  plain form — the kind of file the player has. Applied the other way round, the patch goes over the body (header
  kept) or over 512 zeros + the file (the zeros dropped again). The choice lives in `GameEntry.made` (JSON `"made"`,
  written only when not Auto, so a 1.6.x list writes back unchanged) of the patch's list entry; the row **"Patch made
  for"** — "Auto", "A file without a header", "A file with a header" — sits in Game settings of an SNES IPS patch
  cartridge, with a help line naming what Auto chose. Changing it changes the patched bytes and so the game's id: it
  is another game with its own save, and the help line says so (impeccable words it).
- **The version:** `versionCode = 9`, `versionName = "1.7.0"` (the branch holds 1.6.1's `versionCode = 8`).
- **Test files on the phone emulator** (made by a scratchpad script from `tests/own_roms/`; never committed), in the
  debug app's games folder `Documents/DreamBoyDemo`: `Super Demo.sfc` (`snes_demo.sfc`); `Super Demo (Europe).sfc`
  (the same with the header's country byte `$02` and the checksum pair made right again: the PAL block green);
  `Super Headered.smc` (512 zero bytes + `snes_demo.sfc`); `Super Hires.sfc`, `Super FX.sfc`, `Super SA1.sfc`,
  `Super DSP.sfc`, `Super HiROM.sfc` (the other own ROMs); `Super Zip.zip` (holding `snes_demo.sfc`); `Broken.sfc`
  (4 KiB of zeros); `Unsupported (made up).sfc` (`snes_demo.sfc` with the chip byte of a chip the core lacks — the
  value comes from `core_snes/src/cart.c`'s refusal rule — and the checksum pair made right); patches that change one
  colour byte of the demo (found in `tools/build_snes_test_roms.py`): `Super Hack.ips` (made against the headerless
  file, with a record rewriting the checksum pair), `Super Hack Headered.ips` (the same, made against the headered
  file), `Super Plus.ups` and `Super Plus.bps` (made against the headerless file), `Super Plus Headered.bps` (made
  against the headered one); `Demo Super.cht` (a made-up libretro `.cht` with a Pro Action Replay code and a Game
  Genie code; the raw code `700000:2A` of `tests/own_roms/snes_demo_cheat.txt` is typed); `Demo SNES.deltaskin`
  (`tests/skins/Standard.deltaskin` with the SNES type and two of its areas turned into `x` and `y`); plus 21a's
  homebrew `gothicvania.sfc` and `Castle.Platformer.v1.04.zip` from `tests/roms/homebrew/`.
- **What `snes_demo.sfc` shows** (`tools/build_snes_test_roms.py`): the PAL block at map row 5, column 12 (green on
  PAL, red on NTSC); the seconds counter of its 2 KiB battery RAM as eight blocks. On-device tests read those pixels
  (confirm the exact positions against a frame before asserting). No own ROM draws the pressed buttons; the
  on-device key tests use `NativeBridge.debugKeysSeen()`, and the core's reading of the pad is pinned on the PC
  (`machine_snes_keys`).

## Review Focus

1. **A 1.6.x player's files after the update:** a controller's X or Y button (or the `D` / `C` key) already bound to
   another button stays there, and SNES X / Y then show "—"; a `layout.json` without `snes_*` keys and a settings
   store without `touch_skin_import_snes` read as before and write back unchanged; an `.sfc` once opened through "Open
   one game" (kept as a GBA game) becomes an SNES game → Task 5 (`aKeyAlreadyGivenAwayStaysWhereItIs`,
   `aKeyStoreFrom16xReadsAsBefore`), Task 4 (`aLayoutFileFrom16xReadsAndWritesUnchanged`), Task 8
   (`aSettingsFileFrom16xReadsAsBefore`), Task 2 (`anSnesFileOnceOpenedAsGbaBecomesSnes`).
2. **The same game with and without a copier header** (`.smc` dumps often have one): both open and play; both get the
   same RetroAchievements hash, the same box and the same cheat list; a file whose size is 512 over a multiple of
   8 KiB but is another console's is never cut → Task 7 (`ra_snes_hash_skips_a_copier_header`), Task 11
   (`aHeaderedSnesGameIsFoundByItsHeaderlessCrc`), Task 2 (`bareIsOnlyForNesAndSnesFiles`), Task 1
   (`aHeaderedGameLoadsAndPlaysTheSame`).
3. **X, Y and the turbo bits with another console's game:** holding X, Y, Turbo X or Turbo Y in a GBA, NES or Sega
   game presses nothing; app bits never reach any core; going from an SNES game to a GBA game with X held leaves no
   stuck button → Task 1 (`turbo_x_and_y_reach_only_their_buttons`, `turbo_bits_never_reach_the_game` widened,
   `otherConsolesNeverSeeXOrY`).
4. **A save state that does not belong:** one from the other TV system (the override changed after saving;
   Continue's own state), or from another cartridge type — refused with the normal message, Continue starts the game
   instead, the game runs on → Task 3 (`aStateFromTheOtherTvSystemIsRefused`), Task 1 (`statesAreRefusedAcrossConsoles`).
5. **An IPS patch made for the other kind of file:** Auto reads the evidence; where there is none and the result is
   wrong, the row puts it right; the original file and its save are never touched; a record past the end of the
   file, or a headered form applied to a file under 512 bytes, is refused and not a crash → Task 10
   (`autoReadsTheChecksumRecord`, `autoFallsBackToTheSums`, `withNoEvidenceAutoIsThePlainForm`,
   `theOtherChoiceIsAnotherGame`, `aRecordPastTheEndIsRefusedInEitherForm`).

Also carried from the models' entries: a signed-in player's crash when `memory_of` had no branch for a new console
(20b Task 6) → Task 1 leaves a `shortcut:` that answers nothing for an SNES game until Task 7, with a test; the
imported-skin `else` fallback that gave a new family the Game Boy's skin and then cleared it (20b Task 7) → Task 2
adds the `"snes"` branch answering 0 until Task 8; card text cut at font 1.3× (20b Task 11) → Task 13's check.

## File map

| Area | Files |
|---|---|
| Native | `platform/android/emu_thread.c/.h`, `jni_bridge.c`, `turbo.c/.h`, `fit_rect.h` (comment); `platform/ra/ra.c/.h`; tests `tests/unit/test_platform.c`, `tests/unit/test_ra.c` |
| Kotlin core | `Console.kt`, `NativeBridge.kt`, `RomFile.kt`, `Library.kt`, `FolderScan.kt`, `GameId.kt`, `SaveFiles.kt`, `GameSettings.kt`, `KeyMap.kt`, `KeyBindings.kt`, `MainActivity.kt` |
| Kotlin UI | `Screens.kt`, `SettingsScreens.kt`, `TouchLayout.kt`, `TouchControlsView.kt`, `LayoutStore.kt`, `LayoutEditor.kt`, `Settings.kt`, `DeltaSkin.kt`, `DeltaSkinView.kt`, `GamePak.kt` (only if the mark needs room) |
| Extras | `Patch.kt`, `PatchMatch.kt`, `GameBytes.kt`, `BoxArtHelper.kt`, `ChtFile.kt` (only if a libretro SNES line does not read) |
| Build | `app/build.gradle.kts` (test assets `own_roms/*.sfc`; the version) |
| Tests | JVM: `ConsoleTest`, `RomFileTest`, `LibraryTest`, `GameIdTest`, `SaveFilesTest`, `GameSettingsTest`, `KeyMapTest`, `KeyBindingsTest`, `LayoutStoreTest`, `TouchLayoutTest`, `SettingsTest`, `DeltaSkinTest`, `SkinFilesTest`, `ChtFileTest`, `BoxArtHelperTest`, `AchievementsTest`, `PatchTest`, `PatchMatchTest`, `GameBytesTest`, `UiTextTest`; on-device: new `SnesDeviceTest`, `FingerprintTest`, `StateTest`, `RewindTest`, `KeyTest`, `LibraryDeviceTest`, `ScreensTest`, `ScreenshotDeviceTest`, `AchievementsDeviceTest` |
| Words | `README.md`, `PRODUCT.md`, `PRIVACY.md`, `DESIGN.md` (through the documenter), `docs/RELEASE.md`, `docs/BUILDING.md`, `AboutScreens.kt` |

---

### Task 1: The native layer runs SNES games

**Files:** modify `platform/android/emu_thread.c/.h`, `turbo.c/.h`, `jni_bridge.c` (`load_game`'s console range,
`setKeys`), `fit_rect.h` (comment: 256×224 is the NES's and the SNES's); `NativeBridge.kt`; `app/build.gradle.kts`
(`copyTestRoms` includes `own_roms/*.sfc`); tests `tests/unit/test_platform.c`, create
`app/src/androidTest/java/com/tengen/gbaemu/SnesDeviceTest.kt`, modify `FingerprintTest.kt`, `StateTest.kt`,
`RewindTest.kt` (50 entries), `KeyTest.kt`.

**Interfaces — produces (C):**
- `enum { …, EMU_CONSOLE_SG = 6, EMU_CONSOLE_SNES = 7 };` `emu_create` maps `EMU_CONSOLE_GBA..EMU_CONSOLE_SNES` to
  `o.console + 1`; the TV system before the load as "Decisions settled here"; `MACHINE_ERR_ROM` → the error a broken
  file gives today, `MACHINE_ERR_UNSUPPORTED` → `EMU_ERR_UNSUPPORTED`.
- `int emu_tv(const emu_t *e)` — also `snes_tv` for an SNES game.
- `void emu_set_keys(emu_t *e, uint32_t pressed);` `#define TURBO_X_BIT (1u << 16)`, `TURBO_Y_BIT (1u << 17)`;
  `uint32_t turbo_apply(turbo_t *t, unsigned keys);` the per-console cut in `run_frame` (SNES `0xC3FF`, GBA `0x3FF`,
  others `0xFF`).
- `memory_of`: an SNES machine answers a view that serves nothing (`shortcut:` until Task 7) — never the Game Boy's.

**(Kotlin, `NativeBridge`):** `CONSOLE_SNES = 7`; the doc comments of `fps`, `tvSystem`, `setGameName`,
`setGameOverrides`, `setKeys` name the SNES and the new bits.

- [x] **Step 1: Failing PC tests** in `test_platform.c`: `turbo_x_and_y_reach_only_their_buttons` (`TURBO_X_BIT` held
  at speed 2: bit 14 on frames 0–1, off 2–3; `TURBO_Y_BIT` → bit 15; all four held: bits 0, 1, 14, 15 together on
  the same frames), `turbo_keeps_plain_x_and_y` (`turbo_apply(&t, 0xC000) == 0xC000`), `turbo_bits_never_reach_the_game`
  widened (bits 10–13 and 16–17 never in the result), `pacer_snes_rates` (NTSC `21477272.0 / 357366.0` and PAL
  `21281370.0 / 425568.0`: after 600 frames the deadline within 1 ns of `600 × 1e9 / fps`; these are the NES's rates,
  so it may pass at once — record it).
- [x] **Step 2:** `bash tools/dev.sh unit turbo` — the two new turbo tests fail.
- [x] **Step 3:** Implement the C side and `NativeBridge` as above.
- [x] **Step 4:** `bash tools/dev.sh unit` passes (no `runtime error` in the log).
- [x] **Step 5: Failing on-device tests** in `SnesDeviceTest` *(2026-12-22: written and run before Step 3's C code, so they were seen to fail; the four new `KeyMap` constants of Task 4 went in here)* (ROMs from `TestRoms.rom("../own_roms/snes_demo.sfc")`
  and the other own ROMs; variants built from the bytes inside the test):
  `anSnesGameLoadsWithItsOwnPicture` (`loadGame(…, CONSOLE_SNES)`: `console() == 7`, 256 × 224,
  `frameBgr555()!!.size == 57344`); `itRunsAtItsOwnSpeedWithSound` (5 s after a warm-up: frames within 3 % of
  `NativeBridge.fps() × 5`, `fps()` within 0.001 of 60.0988; audio stats show sound played);
  `withoutSoundTheClockPacesAtItsSpeed`; `aEuropeanHeaderRunsAt50Hz` (the demo with country byte `$02` and a right
  checksum pair: `tvSystem() == 1`, `fps()` ≈ 50.0070, the PAL block green; with `setGameOverrides(-1, -1, 0)`:
  NTSC and the block red); `aHeaderedGameLoadsAndPlaysTheSame` (512 zeros + the demo: after 120 frames the same
  picture as the plain file — Review Focus 2); `xAndYAndTheShouldersReachAnSnesGame` (`setKeys(X or Y or L or R or
  A)` → `debugKeysSeen()` holds all five); `turboXPressesX` (as `KeyTest.turboAReachesTheGameAsA`: `KeyMap`'s bit 16
  held, `debugKeysSeen()` sampled each frame holds bit 14 in some frames and not in others, never bit 16);
  `otherConsolesNeverSeeXOrY` (the GBA, NES and Master System demos with bits 14–17 held: `debugKeysSeen() and
  0x3C000 == 0`; an NES game still gets no L / R — Review Focus 3); `anSnesGameSavesToItsFileAndFindsItAgain` (the
  demo with a save path: after 120 frames and `stop()` a `.sav` of 2048 bytes; reloaded, `debugSaveRam()` holds the
  same bytes); `aPausedSnesGameSavesAndLoadsItsMoment`; `anSnesGameRewinds`; `statesAreRefusedAcrossConsoles` (an NES
  state into the demo, the demo's state into `snes_hirom.sfc`: refused, the game runs on — Review Focus 4);
  `theChipCartridgesRun` (`snes_dsp1.sfc`, `snes_superfx.sfc`, `snes_sa1.sfc`: each loads, 300 frames advance, the
  picture is not one colour); `theNextGameHasItsOwnPictureAndSpeed` (the PAL demo, then `gg_demo`, then the NES
  demo, then a GBA ROM: each its own size, `fps()` and `tvSystem()`); `aBrokenSnesFileIsRefused` (4 KiB of zeros as
  `CONSOLE_SNES`: not 0, not `ERR_UNSUPPORTED`; `console() == -1`); `anUnsupportedChipIsRefusedWithItsOwnError`
  (the demo with an unsupported chip byte: `ERR_UNSUPPORTED`); `aSignedInPlayersSnesGameDoesNotCrash` (the pretend
  server signed in, an SNES game loaded and run 60 frames — the `memory_of` guard). `FingerprintTest`, `StateTest`,
  `RewindTest`: 50 entries (the six `own_snes_*` ones replay to their hashes on the phone emulator too).
- [x] **Step 6:** `bash tools/dev.sh androidtest` passes, new and old; `bash tools/dev.sh jvmtest` passes;
  `bash tools/dev.sh test` in the background: 656 + 10 slow, unchanged.
- [x] **Step 7:** Commit `android: the native layer runs SNES games`.

### Task 2: SNES games in the list, and opening them

**Files:** modify `Console.kt`, `RomFile.kt`, `Library.kt`, `FolderScan.kt`, `GameId.kt`, `SaveFiles.kt`,
`MainActivity.kt` (the callers of `GameId.bare` pass the console), `Screens.kt` (the first-start / empty-folder text;
the game sheet's Game settings row; `SNES_CHEAT_TYPES` beside `SMS_CHEAT_TYPES`), `Settings.kt` (`skinImportFor` /
`withImported`: `"snes"` answers 0 and changes nothing until Task 8; `colourMode(…, SNES) == COLOUR_NONE`), and every
other exhaustive `when` over `Console` the compiler names (a new branch does what the NES one does where nothing
SNES-specific exists yet; `BoxArtHelper.run` and Find cheats online skip SNES games — `shortcut:` until Tasks 6 and
11); tests `ConsoleTest`, `RomFileTest`, `LibraryTest`, `GameIdTest`, `SaveFilesTest`, `SettingsTest`, `UiTextTest`,
on-device `ScreensTest`, `LibraryDeviceTest`. The first-start text through impeccable (wording only).

**Interfaces — produces:**
- `Console.SNES` and `hasXY`, `FAMILIES`, `ofFamily("snes")`, `ofName` (`.sfc`, `.smc`), `Console.snesHeader(rom:
  ByteArray): Boolean`, `Console.of` as "Decisions settled here". *(2026-12-22: private, tested through `Console.of`; it checks four places, `$407FC0` too, as `cart.c` does)*
- `RomFile.GAME_ENDINGS` gains `".sfc", ".smc"`; `Library.nameOf` strips them; `FolderScan` lists them.
- `GameId.bare(rom: ByteArray, console: Console? = null): String?`.
- `SaveFiles.validSize(2048)`, `(4096)`, `(262144)` true.

- [x] **Step 1: Failing JVM tests.** `ConsoleTest`: `snesEndingsMakeSnesGames` (`x.sfc`, `X.SMC`),
  `snesEndingsNeedTheLogoToBeAnotherConsole` (a valid Game Boy header without the logo named `x.sfc` → SNES; with the
  logo → GB; the same for GBA), `theSnesHeaderDecidesAnOddName` (LoROM and HiROM made-up images with a right checksum
  pair named `x.bin` → SNES; the same with 512 zeros in front → SNES; a wrong pair → null — the byte cases of
  `machine_detect_snes`), `snesHasItsOwnFamily` (family, `raId` 3, 256 × 224, shoulders, `hasXY`, four cheat types),
  `familiesAreKnown` (six). `GameIdTest`: `aHeaderedSnesFilesBareIdIsTheRest`, `bareIsOnlyForNesAndSnesFiles` (a GBA
  file of `n × 8192 + 512` bytes: null; an SNES file without the extra 512: null — Review Focus 2). `RomFileTest`:
  `aZipHoldingAnSfcGameIsRead`. `LibraryTest`: `snesFilesAreListedAndNamed`, `anSnesFileOnceOpenedAsGbaBecomesSnes`
  (a 1.6.x list with an outside entry `quest.sfc` marked GBA → loaded as SNES, named "quest" — Review Focus 1).
  `SaveFilesTest`: `snesSaveSizesAreValid` (2048 … 262144). `SettingsTest`: `snesGamesAreNotColourCorrected`,
  `theSnesFamilyGetsNoImportedSkinYet` (with a Game Boy skin chosen, `skinImportFor("snes") == 0`). On-device
  `ScreensTest`: `anSnesGamesSheetOffersGameSettings`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement; the first-start and empty-folder texts name `.sfc` and `.smc` beside the others
  (impeccable may shorten the sentence, keeping every ending).
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes. On-device `LibraryDeviceTest.snesGamesFromTheFolderAreListedAndOpen`
  (`snes_demo.sfc`, a headered copy named `.smc` and a zip holding the demo: listed, opened, `console == SNES`).
  `bash tools/dev.sh androidtest` passes.
- [x] **Step 5:** Commit `app: SNES games in the game list`.

### Task 3: The TV system setting for SNES games

**Files:** modify `GameSettings.kt` (comment: the numbers are also `snes_tv_t`'s), `SettingsScreens.kt`
(`GameSettingsDialog`: the TV row for NES, SMS and SNES), `MainActivity.kt` only if the compiler asks; tests
`GameSettingsTest`, `ScreensTest`, on-device `SnesDeviceTest`. Through impeccable (the existing row, no new
component; its help line must still be true for SNES games).

- [x] **Step 1: Failing tests.** On-device `ScreensTest.anSnesGamesSettingsShowTheTvSystem` (the dialog with
  `Console.SNES` shows "TV system" with "Auto", "60 Hz", "50 Hz" and no "Save type"; picking "50 Hz" calls
  `onChange` with `tv = 1`). `GameSettingsTest.aStoreFrom16xReadsAsBefore` (may pass at once — record it).
- [x] **Step 2:** `bash tools/dev.sh androidtest` — it fails.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** On-device `SnesDeviceTest.aStateFromTheOtherTvSystemIsRefused` (a state saved at NTSC, the demo
  reloaded with the PAL override: `loadState` refused, `console()` still 7, frames still advance — Review Focus 4),
  `autoIsRemembered` (the PAL-header demo on Auto: `GameSettings.detectedTv(id) == 1`). `jvmtest`, `androidtest` pass.
- [x] **Step 5:** Commit `app: the TV system setting for SNES games`.

### Task 4: The SNES touch buttons, the `snes` layout, the console mark

**Files:** modify `TouchLayout.kt` (`LayoutItem.X`, `Y`, `TURBO_X`, `TURBO_Y`; the `snes` defaults upright and
sideways; shown only where `console.hasXY`), `TouchControlsView.kt` (X and Y drawn as A and B are; the turbo ring on
all four turbo buttons), `KeyMap.kt` (only the four bit constants here; the bindings are Task 5's), `LayoutStore.kt`,
`LayoutEditor.kt`, `SettingsScreens.kt` (Touch buttons page: rows "Edit SNES upright layout" / "Edit SNES sideways
layout", "For SNES games"; the Turbo switch's help names all four buttons), `MainActivity.kt`
(`openLayoutEditor(sideways, "snes")`), `Screens.kt` / `GamePak.kt` only if "SNES" needs room; tests
`LayoutStoreTest`, `TouchLayoutTest`, `UiTextTest`, on-device `ScreensTest`. **Through impeccable:** the diamond and
where L, R, Select, Start, rewind and fast-forward sit round it; the four turbo buttons; the editor's rows and item
names; how "SNES" sits on the label, the Continue card and the pick-the-original list.

**Interfaces — produces:** `LayoutStore.Layouts(…, snesUpright, snesSideways)`; `of(sideways, "snes")` /
`with(sideways, edits, "snes")`; JSON keys `snes_upright` / `snes_sideways`, written only once edited.
`TouchLayout.buttonsAt` answers `KeyMap.X` / `Y` / `TURBO_X` / `TURBO_Y` for the new items.

- [x] **Step 1: Failing tests.** `LayoutStoreTest`: `aLayoutFileFrom16xReadsAndWritesUnchanged` (a `layout.json` as
  1.6.x writes it, with GBA, Game Boy, NES, `sms` and `gg` edits → `toJson(fromJson(it)) == it` — Review Focus 1),
  `theSnesLayoutIsItsOwn` (an `snes` edit changes no other family; round trip). `TouchLayoutTest`:
  `snesDefaultsFitAndHaveEveryButton` (upright 1080 × 2400 @ 2.625 and 720 × 1280 @ 2.0, sideways 2400 × 1080 @ 2.625
  and 1280 × 720 @ 2.0, turbo off and on: items A, B, X, Y, L, R, Select, Start, D-pad, rewind, fast-forward — and
  the four turbo ones when on —, every default box inside the screen, no two overlapping, none under 48 dp; the
  picture upright full width and `width × 224 / 256` high), `theFaceButtonsAreTheConsolesDiamond` (X's centre above
  A's and B's, Y's left of them, A's right of X's and B's, B's below — upright and sideways),
  `otherConsolesHaveNoXOrY` (GBA, GB, NES, SMS, GG: no X, Y, Turbo X, Turbo Y item with turbo on),
  `theOtherConsolesDefaultsAreUnchanged` (each other family's default boxes equal the values before this task, pinned
  from a run on the untouched code). On-device `ScreensTest`: `theTouchPageHasAnSnesLayoutRow`
  (calls `onEditLayout(…, "snes")`), `theLayoutFollowsTheSnesGamesFamily` (an SNES game shows the `snes` layout's
  edited X position; then an NES game its own).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable. (2026-12-22: `KeyMap.TURBOS`, `KeyMap.CONSOLE_BUTTONS` and
  `MainActivity.sendKeys`'s mask came here from Task 5: without them the touch X and Y do not reach the game. The
  48 dp floor holds for the face and turbo buttons; the others keep the other consoles' sizes.)
- [x] **Step 4:** `jvmtest`, `androidtest` pass. On the phone emulator (`dev.sh install`), light and dark, upright and
  sideways, turbo off and on: `Super Demo.sfc` plays with its layout; the editor moves and sizes X and a turbo
  button and writes only `snes_*`; a GBA and an NES game's layouts are unchanged; screenshots
  `.impeccable/review/21d-t4-*` (gitignored).
- [x] **Step 5:** Commit `app: SNES touch buttons with their own layout, and the SNES mark`.

### Task 5: X, Y and their turbos on the keyboard and controller

**Files:** modify `KeyMap.kt` (`CONSOLE_BUTTONS`; `bindings` gains X, Y, Turbo X, Turbo Y after Turbo B, with the
defaults of "Decisions settled here"), `KeyBindings.kt` (the given-away rule), `MainActivity.kt` (the `setKeys` mask),
`SettingsScreens.kt` (`KeyTable`: four more rows; its help says X and Y are for SNES games; the first column's
heading, which reads "GBA" — an older fault the 20b design review named — becomes a word that fits every console);
tests `KeyMapTest`, `KeyBindingsTest`, `UiTextTest`, on-device `KeyTest`, `ScreensTest`. **Through impeccable:** the
key table's new rows, heading and help line.

**Interfaces — consumes:** `KeyMap.X` / `Y` / `TURBO_X` / `TURBO_Y` (Task 4), the native bits (Task 1).

- [x] **Step 1: Failing tests.** `KeyMapTest`: `xAndYHaveTheirDefaults` (`KEYCODE_D` → `X`, `KEYCODE_C` → `Y`,
  `KEYCODE_BUTTON_X` → `X`, `KEYCODE_BUTTON_Y` → `Y`), `theTurbosOfXAndYAreUnbound`, `everyOldDefaultIsUnchanged`
  (the 14 bindings of 1.6.x, key for key), `theBitsAreTheCoresAndTheAppsOwn` (`X == 0x4000`, `Y == 0x8000`,
  `TURBO_X == 0x10000`, `TURBO_Y == 0x20000`, `CONSOLE_BUTTONS == 0xC3FF`). `KeyBindingsTest`:
  `aKeyStoreFrom16xReadsAsBefore` (a store with 1.6.x's names: every old button's key unchanged; X and Y at their
  defaults), `aKeyAlreadyGivenAwayStaysWhereItIs` (a store where `KEYCODE_BUTTON_X` presses Fast-forward and
  `KEYCODE_D` presses L: after `use()` both still press those, and `key(KeyMap.X, …) == NONE` on both devices —
  Review Focus 1), `assigningXMovesTheKeyAsForAnyButton`, `resetGivesXAndYTheirDefaults`. On-device `KeyTest`:
  `theDKeyReachesAnSnesGameAsX` (a key event for `KEYCODE_D` with the demo running: `debugKeysSeen()` holds bit 14),
  `xDoesNothingInAGbaGame`. `ScreensTest.theKeyTableListsXAndYAndTheirTurbos`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `jvmtest`, `androidtest` pass. On the emulator: `adb shell input keyevent --duration 500
  KEYCODE_D` in `Super Demo.sfc` (a held key; PROGRESS.md Notes, "Holding a key on the phone emulator"); the key
  table at font 1.0× and 1.3×, light and dark; a controller key through `adb shell input keyevent
  KEYCODE_BUTTON_X`; screenshots `.impeccable/review/21d-t5-*`.
- [x] **Step 5:** Commit `app: X, Y and their turbo buttons on the keyboard and controller`.

### Task 6: Cheats for SNES games

**Files:** modify `BoxArtHelper.kt` (`SYSTEMS` / `NAMES_FILE` / `CHEAT_FILES` gain SNES; `run` still skips SNES
games until Task 11), `MainActivity.kt` (Find cheats online for SNES games, by the headerless id first), `ChtFile.kt`
only if a libretro SNES line does not read, `jni_bridge.c` only if `checkCheat` does not use the loaded game's
console; tests `ChtFileTest`, `BoxArtHelperTest`, on-device `SnesDeviceTest`. The empty cheat list's sentence through
impeccable (wording only: it comes from `cheatKinds`).

- [x] **Step 0:** `HEAD` libretro's SNES `.dat` (its size against `MAX_LIST`) and its `cht/` folder listing (against
  `MAX_LISTING`); read the code lines of a sample of its `.cht` files (`gh api
  repos/libretro/libretro-database/contents/cht/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System`) and confirm
  they are the forms 21a Task 17 reads (`XXXX-XXXX`, `AAAAAAVV`, joined with `+`; placeholders skipped). Note the
  result in `docs/PROGRESS.md`. A form the core does not read is a core change: stop and say so. *(2026-12-23: done, no missing form;
  the contents listing is cut at 1,000 files, so the app asks for the folder's git tree, for every console.)*
- [x] **Step 1: Failing tests.** JVM: `BoxArtHelperTest.theSnesCheatFolderUrl`; `ChtFileTest.anSnesChtFileMerges` (a
  made-up `.cht` with a Pro Action Replay cheat `"7E0010FF"`, a Game Genie one `"9CBD-DDDD"`, two codes joined with
  `+`, and one with a placeholder `"7E0010XX"`: three added, the fourth counted as unreadable). On-device
  `SnesDeviceTest`: `aRawCodeHoldsTheBatteryRam` (`setCheats(["700000:2A"], [3])`, 200 frames: `debugSaveRam()!![0]
  == 0x2A`), `aProActionReplayCodeHoldsWorkRam`, `cheatsAreReadAsTheLoadedGamesConsoleReadsThem`
  (`checkCheat("9CBD-DDDD", 0)` reads as Game Genie (2) in the demo and is refused in a GBA game;
  `"7E0010FF"` reads as Pro Action Replay (1)), `cheatsSurviveAStateLoad`. *(2026-12-23: the raw code changes what the game reads, so the demo
  shows $2A and its byte holds $2B: the tests check both.)*
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail (the core is behind the generic bridge, so
  the on-device ones may pass at once: record it).
- [x] **Step 3:** Implement.
- [x] **Step 4:** `jvmtest`, `androidtest` pass. On the emulator: the demo's empty cheat panel reads "No cheats yet.
  Add Pro Action Replay, Game Genie or raw codes."; the typed raw code freezes the demo's counter; `Demo Super.cht`
  imports two cheats; Find cheats online answers for an SNES game.
- [x] **Step 5:** Commit `app: Pro Action Replay, Game Genie and raw cheats for SNES games`.

### Task 7: RetroAchievements for SNES games

**Files:** modify `platform/ra/ra.c/.h` (`RA_CONSOLE_SNES 7`; `ra_game_hash`), `platform/android/emu_thread.c`
(`memory_of`: `snes_ra_peek`; Task 1's `shortcut:` goes), `ra_fake.c` only if console 3 needs it, `MainActivity.kt`
only if the console number does not reach `ra.loadGame` / `FakeRaServer.console` as for the NES; tests
`tests/unit/test_ra.c`, `AchievementsTest.kt`, on-device `AchievementsDeviceTest.kt`. No UI changes.

- [x] **Step 0:** read `rc_hash_snes` in `third_party/rcheevos/src/rhash/hash.c` and write its header rule into
  `ra.h`'s comment word for word in meaning (which sizes count as carrying a 512-byte header).
- [x] **Step 1: Failing tests.** `test_ra.c`: `ra_snes_hash_skips_a_copier_header` (console 7: a made-up 64 KiB file
  → the MD5 of all of it; the same with 512 bytes in front → the same hash; a file of `64 KiB + 100` → the whole
  file; consoles 0–6 with the headered bytes → unchanged from today — Review Focus 2),
  `ra_snes_set_unlocks_from_work_ram` (the pretend server with console 3: a made-up achievement on work RAM byte
  0x0010 of an SNES machine fed through `snes_ra_peek`), `ra_snes_cartridge_ram_is_served` (address 0x020000 answers
  before the game wrote it), `ra_snes_iram_is_served_for_an_sa1_cartridge` (0x0A0000 with `snes_sa1.sfc`; nothing
  there for the plain demo). `AchievementsTest.theSnesConsoleReachesTheNativeSide` (7). On-device
  `AchievementsDeviceTest`: `anSnesGameLoadsASetAndUnlocks` (`ConsoleId` 3), `hardcoreLimitsApplyToSnesGames` (state
  loading, rewind and cheats refused).
- [x] **Step 2:** `bash tools/dev.sh unit ra_`, `jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement.
- [x] **Step 4:** `unit`, `jvmtest`, `androidtest` pass. `bash tools/dev.sh bench --runs 3 --ra 300` in the
  background: every hash ok; record the SNES scenes with 300 achievements beside their plain numbers (no gate here;
  21c judges speed), and the GBA scenes stay above their 97 % floors. *(2026-12-23: done; `gbabench --ra` first needed the SNES view.)*
- [x] **Step 5:** Commit `RetroAchievements for SNES games`.

### Task 8: Skins for SNES games — the built-in ones and imported Delta skins

**Files:** modify `DeltaSkin.kt` (the SNES type; inputs `x`, `y`; the other-console message), `DeltaSkinView.kt` only
if a pressed X / Y area is not darkened by the existing rule, `Settings.kt` (`skinImportSnes`; `skinImportFor` /
`withImported` / `withBuiltIn` / `withoutImported` cover it; Task 2's "answers 0" goes), `SettingsScreens.kt` (the
Skin page's chosen SNES skin and its help; the Touch buttons skin summary names the SNES once any family has an
imported skin), `MainActivity.kt` only if the missing-skin pass over `Console.FAMILIES` needs it; tests
`DeltaSkinTest`, `SettingsTest`, `SkinFilesTest`, `ScreensTest`, `UiTextTest`. **Through impeccable:** the Skin page
with a fourth imported family, its summary line and help.

- [x] **Step 1: Failing tests.** `DeltaSkinTest`: `anSnesSkinIsTheSnesFamilys` (the type in any case),
  `xAndYPressTheirButtonsInAnSnesSkin` (items with inputs `x`, `y`, `l`, `r` → `KeyMap.X`, `Y`, `L`, `R`),
  `xAndYPressNothingInAGbaSkin`, `problems()` with the n64 type as the other console and the new message.
  `SettingsTest`: `aSettingsFileFrom16xReadsAsBefore` (no SNES key → 0; the GBA, Game Boy and NES choices unchanged —
  Review Focus 1), `eachFamilyKeepsItsOwnSkin` gains SNES, `aMissingSnesSkinClearsOnlyItsOwnFamily`,
  `segaFamiliesStillNeverGetAnImportedSkin`. `SkinFilesTest.anSnesSkinIsOnlyTheSnesFamilys`. On-device
  `ScreensTest.theSkinPageShowsTheChosenSnesSkin` (its "SNES" mark).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `jvmtest`, `androidtest` pass. On the emulator: each of three built-in skins colours `Super
  Demo.sfc`; `Demo SNES.deltaskin` imports, is chosen, and a homebrew SNES game plays in it (its X and Y areas act
  in the game; Menu, fast-forward, quick save and load work); a GBA game keeps its own skin; screenshots
  `.impeccable/review/21d-t8-*`.
- [x] **Step 5:** Commit `app: Delta skins for SNES games`.

### Task 9: UPS and BPS patches for SNES files with and without a copier header

**Files:** modify `Patch.kt` (`fits`, `apply` for UPS / BPS as "Decisions settled here"), `PatchMatch.kt` (the
headerless pass covers SNES games; a patch made for the headered form is tried against 512 zeros + a headerless
game), `GameBytes.kt` (passes the console), `MainActivity.kt` (`useOriginal`, `patchPicked`, `fillPatches` pass the
console); tests `PatchTest`, `PatchMatchTest`, `GameBytesTest`. No UI changes.

**Interfaces — produces:**
- `fun Patch.fits(source: ByteArray, sourceId: String, console: Console? = null): Boolean`
- `fun Patch.apply(source: ByteArray, patch: ByteArray, kind: PatchKind, console: Console? = null, made: Int =
  MADE_AUTO): ByteArray` (`made` is used by Task 10; UPS and BPS ignore it).
- `PatchMatch.fill(games, readId, sourceOf, bareIdOf, zeroHeaderIdOf: (GameEntry) -> String? = { null })` — the
  last one the CRC of 512 zeros + the game, asked only for headerless SNES games and only while a UPS / BPS is
  unmatched.

- [x] **Step 1: Failing tests** (a made-up SNES image of 64 KiB built in the test, and the same with 512 bytes in
  front). `PatchTest`: `aHeaderlessUpsAppliesToAHeaderedSnesGame` (the result keeps the 512 bytes and has the patched
  byte 512 further on), `aHeaderlessBpsAppliesToAHeaderedSnesGame`, `aHeaderedBpsAppliesToAHeaderlessSnesGame` (made
  against 512 zeros + the image: the result has no header and the patched byte at its place),
  `aHeaderedPatchWithAnotherHeadersBytesIsRefused` (made against a header of non-zero bytes, applied to the
  headerless file → `WRONG_GAME`), `aMatchingWholeFileStillAppliesAsBefore` (both kinds of file with a patch made for
  exactly that file), `copierHeaderMatchingIsOnlyForSnesGames` (the same bytes as console GBA → `WRONG_GAME`),
  `fitsAcceptsTheThreeIds`, `thePatchedResultOverTheSizeLimitIsRefused`. `PatchMatchTest`:
  `aHeaderlessUpsFindsItsHeaderedSnesOriginal`, `aHeaderedBpsFindsItsHeaderlessSnesOriginal`,
  `theExtraIdsAreReadOnlyForSnesAndNesGamesAndOnlyWhenUnmatched`. `GameBytesTest.aPatchedSnesCartridgeOpensPatched`
  (the result's id differs; the original array unchanged). Every existing `PatchTest` case passes unchanged.
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 3:** Implement.
- [x] **Step 4:** `jvmtest`, `androidtest` pass. On the emulator: `Super Plus.ups` and `Super Plus.bps` find both
  `Super Demo.sfc` and `Super Headered.smc` (the list shows which original each took; "Play with a patch" on the
  other works too); `Super Plus Headered.bps` opens over the headerless demo; each opens with its colour change and
  keeps its own save; the demo's own save is byte for byte unchanged.
- [x] **Step 5:** Commit `app: UPS and BPS patches for SNES files with and without a copier header`.

### Task 10: IPS patches and the copier header — "Patch made for"

**Files:** modify `Patch.kt` (`MADE_*`, `ipsMadeFor`, `apply`'s IPS path), `Library.kt` (`GameEntry.made`, JSON
`"made"` written only when not Auto), `GameBytes.kt` (passes the entry's `made`), `SettingsScreens.kt`
(`GameSettingsDialog`: the row for an SNES IPS patch cartridge, beside its TV row), `Screens.kt` (the game sheet
offers Game settings for it), `MainActivity.kt` (the dialog's `onChange` stores `made` in the list entry and
refreshes the entry's id); tests `PatchTest`, `LibraryTest`, `GameBytesTest`, `UiTextTest`, on-device `ScreensTest`.
**Through impeccable:** the row, its three choices, the help line (what Auto chose; that another choice is another
game with its own save) — the wording is the builder's (spec §7.4).

**Interfaces — consumes:** Task 9's `Patch.apply(…, console, made)`.
**Produces:** `fun Patch.ipsMadeFor(source: ByteArray, patch: ByteArray): Int`; `GameEntry(…, made: Int = 0)`.

- [x] **Step 1: Failing tests** (made-up LoROM and HiROM images with right checksum pairs). `PatchTest`:
  `autoReadsTheChecksumRecord` (an IPS with a record writing a right pair at `$7FDC` → `MADE_BARE`; the same record
  512 further on → `MADE_HEADERED`; HiROM's `$FFDC` likewise), `autoFallsBackToTheSums` (no pair record; a patch that
  changes two bytes so the sum stays right in one form only → that form), `withNoEvidenceAutoIsThePlainForm` (a
  one-byte patch that breaks the sum either way: `MADE_BARE` for a headerless file, `MADE_HEADERED` for a headered
  one), `aBarePatchOnAHeaderedFileKeepsTheHeader`, `aHeaderedPatchOnABareFileDropsTheZeros`,
  `theOtherChoiceIsAnotherGame` (`apply` with `MADE_BARE` and with `MADE_HEADERED` over one file: two different
  results, two ids; the source array unchanged), `aRecordPastTheEndIsRefusedInEitherForm`,
  `aHeaderedFormOnATinyFileIsRefused` (Review Focus 5) (2026-12-23: "past the end" is past the end of the patch file; an IPS may make its game longer), `ipsForOtherConsolesIgnoresTheChoice` (a GBA source with any
  `made`: today's result). `LibraryTest`: `aGameListFrom16xReadsAndWritesUnchanged`, `madeIsKeptWithThePatchsEntry`.
  On-device `ScreensTest`: `anSnesIpsPatchsSettingsShowWhatItWasMadeFor` (the three choices; picking the second calls
  `onChange` with `MADE_BARE`), `otherPatchesHaveNoSuchRow` (an SNES UPS cartridge, a GBA IPS cartridge).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `jvmtest`, `androidtest` pass. On the emulator: `Super Hack.ips` over `Super Headered.smc` and
  `Super Hack Headered.ips` over `Super Demo.sfc` both open right on Auto (the help line names what Auto chose);
  switching the row on one of them gives a wrong-looking game with a save of its own, and switching back brings the
  first save back; light and dark, font 1.3×; screenshots `.impeccable/review/21d-t10-*`.
- [x] **Step 5:** Commit `app: IPS patches for SNES files with and without a copier header`.

### Task 11: Box art for SNES games

**Files:** modify `BoxArtHelper.kt` (`run` stops skipping SNES games; `find` for SNES: its own list, by the
headerless id first for a headered file, then the whole-file id; the box kept under the whole-file id), (2026-12-23: the code tries the whole file's id first, as for NES games; the answer is the same)
`MainActivity.kt` (`currentBare` for an SNES game); tests `BoxArtHelperTest`. No UI changes.

- [x] **Step 1: Failing tests** (a made-up `.dat` text with two games): `snesGamesUseTheSnesList` (the names and box
  URLs under `Nintendo%20-%20Super%20Nintendo%20Entertainment%20System`), `aHeaderedSnesGameIsFoundByItsHeaderlessCrc`
  (Review Focus 2), `aHeaderlessSnesGameIsFoundByItsWholeCrc`, `anSnesGameIsNotLookedUpInTheNesList`,
  `theSnesListIsFetchedOnlyWithAnSnesGameInTheList`, `cachedListsOf16xStillWork`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 3:** Implement.
- [x] **Step 4:** `jvmtest` passes. On the emulator with box art on: `files/boxart/names-snes.tsv` downloads; each
  test game shows its box or is recorded as none (`boxart.json`); "Choose box art" and "Remove box art" work on an
  SNES cartridge. If libretro's picture server is down again (as on 2026-12-17), record it; 1.6.1's fix keeps a 404
  from an outage from sticking.
- [x] **Step 5:** Commit `app: box art for SNES games`.

### Task 12: The words and the version

**Files:** `app/build.gradle.kts` (`versionCode = 9`, `versionName = "1.7.0"`), `AboutScreens.kt` (the one-line
description names the SNES), `README.md` (first line; the every-game list: `.sfc` / `.smc`, what SNES games have and
lack — no rumble, tilt, clock or colour correction; one player; the cartridge chips that work, the rarer ones
refused with a message; 50 / 60 Hz by itself or under Game settings; X, Y, L, R and the four turbo buttons; cheats;
Delta skins; patches for files with and without a copier header; the picture's double-width modes shown at 256;
the trademark line), `PRODUCT.md` (users, purpose, positioning, capabilities, the 1.7.0 line), `PRIVACY.md` (the SNES
RetroAchievements fingerprint is of the file without a copier header; libretro's SNES lists; the date),
`docs/BUILDING.md` (`core_snes/` in the app since 1.7.0), `docs/RELEASE.md` (§4's description and topics — see "What
needs the user"; §5's post drafts and a new "Release notes and a short post for 1.7.0 (the SNES)"); tests
`AboutTextTest`, `UiTextTest`, on-device `ScreensTest.aboutShowsTheNameVersionAndLinks`. **Through impeccable**
(clarify): the About line and every changed sentence in the app.

- [x] **Step 1:** Update the tests that pin the About line and the version; `bash tools/dev.sh jvmtest`,
  `androidtest` — they fail.
- [x] **Step 2:** Write the words. The 1.7.0 notes (spec §8): what is new in plain words; **the cartridge chips that
  work** (plain cartridges, DSP-1, Super FX, SA-1) and that the rarer ones are refused with a message; the 50 / 60 Hz
  choice; the buttons and turbo; the copier-header help for patches; what the picture does with the double-width
  modes; and a placeholder paragraph, marked for Task 14, for **each cartridge type proven only by test programs**
  (today: Super FX, SA-1, DSP-1, HiROM, ExLoROM, ExHiROM, battery RAM, European games) and for the measured speed.
- [x] **Step 3:** `jvmtest`, `androidtest` pass; `python tools/public_scan.py` clean.
- [x] **Step 4:** Commit `1.7.0: the words and the version`.

### Task 13: Claude's check on the phone emulator, all tests, the reviews

- [x] **Step 1:** Back up the debug app's `files/` and `shared_prefs/` first and put them back after. `bash
  tools/dev.sh install`; push the test files ("Decisions settled here") beside the other consoles' demos. By element
  text, screenshots into `.impeccable/review/21d-t13-*` — **spec §10.4's list, item by item:** an SNES game next to
  the other consoles' games in one list, opened; a save surviving closing the app (force-stop); a state saved and
  loaded; rewound; fast-forwarded; `Super Demo (Europe).sfc` at 50 Hz ("Show speed" ≈ 50 fps) and the TV system
  override to 60 Hz; upright and sideways, light and dark, font 1.3×; the `snes` layout in the editor; X, Y, L, R and
  all four turbos by touch, by keyboard keys and by controller key codes (`adb shell input keyevent`); **old key
  bindings kept after the update** (install the released 1.6.0 APK's debug twin or set the stores by hand as 1.6.x
  writes them, bind a controller's X to Fast-forward, update, check it is still Fast-forward and SNES X shows "—");
  a typed cheat and `Demo Super.cht` imported; achievements and a Leaderboards page with the pretend server
  (`files/ra-fake`); `Demo SNES.deltaskin` imported and played; box art; a patched game from each patch kind, with
  and without a copier header (Tasks 9 and 10's files); a screen filter; a screenshot from the pause menu (1024 × 896
  in `Pictures/DreamBoy`); `Super Zip.zip`; the double-width screen (`Super Hires.sfc`: the text readable, the
  stripes blended); `Unsupported (made up).sfc`'s message ("This cartridge type isn't supported yet.") and
  `Broken.sfc`'s ("Not a game this app can play."); `Super FX.sfc` and `Super SA1.sfc` playing, and `Super DSP.sfc`
  and `Super HiROM.sfc`; a homebrew game played by hand for a minute with sound; a backup made, an SNES save, state,
  `snes` layout edit, TV setting, cheat and the patch's "made for" choice deleted, then restored. Fix what is found,
  test-first.
- [x] **Step 2:** impeccable finish review (a fresh reviewer) of the changed screens — the TV row for SNES games, the
  `snes` layout upright and sideways with turbo on, its editor, the mark, the key table, the Skin page, the "Patch
  made for" row, the first-start text, About → `ship`, or fix and repeat; `DESIGN.md` + `.impeccable/design.json`
  through the documenter (the description, the mark list, the X / Y buttons and four turbo buttons).
- [x] **Step 3:** `ponytail-review` of the whole branch by a fresh reviewer (`git diff main...HEAD`: 21a's and 21b's
  core were reviewed at their exits; this review's weight is on 21d's app and native diff, `146b0a7..HEAD`, read with
  the connected code, against this plan's Review Focus and spec §6–§8). Fix what it finds (a core fix keeps every
  fingerprint and lock unchanged).
  *(Ruling, 2026-12-23: the review ran while Task 11's tests did, over `146b0a7..22fc87a`; Task 12's words, the
  fixes and the dark-mode fix from Step 1 were not read by a second reviewer, their tests hold them.)*
- [x] **Step 4:** All tests on a calm emulator (`adb shell uptime` first): `unit`, `test` (background), `jvmtest`,
  `androidtest`, `games --check`, and — **on mains power on a quiet machine** (21b Task 13's open point; check the
  power status first and, on battery, ask the user to plug in or record it as still open for Task 14) —
  `bash tools/dev.sh bench --runs 3 --check`: every hash ok, the GBA scenes above their 97 % floors, the other cores
  within 97 % of the 21b baseline, `snes_dsp1` at 97 % or above, clean numbers for the four chip scenes. Record the
  counts and numbers in `docs/PROGRESS.md`.
- [x] **Step 5:** Commit `milestone 21d: Claude's check on the emulator, the reviews`.

### Task 14: Phone B — the speed gate and the real-phone check

**Waits for a phone over USB** (phone A since 2026-12-24). Nothing in this task runs on the PC estimate.
**Done 2026-12-24 on phone A** (21c was done the same day, §10.3 met; numbers in its plan, Task 9).

- [x] **Step 1:** `adb devices`. **No phone connected:** write into `docs/PROGRESS.md` (Next and Notes) that 21d
  stands at Task 14 and what it waits for — phone B over USB for 21c and this task — commit `milestone 21d: waiting
  for phone B`, tell the user, and **stop**. Do not go to Task 15.
- [x] **Step 2 (phone B connected, 21c not done):** 21c first, in its own session with its own plan (spec §10.3:
  every core measured, the PC-to-phone ratio recorded, the SNES scenes made faster until the aim or the floor rule,
  every fingerprint the same with the fast pieces on and off, and the phone checks open from milestones 18 to 20).
  Come back here when 21c's exit says §10.3 is met, or the user has decided on numbers below the floor.
- [x] **Step 3 (21c done):** if 21c changed `core_snes/`, run Task 13 Step 4's tests again. Then **ask the user
  before installing anything on the phone**; on their OK install the release build over what is there (`adb install
  -r`, data kept) and check spec §10.4's phone list: "Show speed" while playing one game of each cartridge type —
  the user's own games where they have come, else our test programs (`snes_demo`, `snes_dsp1`, `snes_superfx`,
  `snes_sa1`, a homebrew game) — at or above 2× (plain, DSP-1) and 1.3× (Super FX, SA-1) through fast-forward's Max;
  the picture and sound right at normal speed; a GBA, a Game Boy, an NES and a Sega game still open and play.
  *(Done 2026-12-24 on phone A with the user's OK: 1.7.0 over 1.3.0, data kept. Every speed is far over its floor; the
  table and the tests that were run or taken over are in `docs/PROGRESS.md`, 21d Task 14.)*
- [x] **Step 4:** **The user's decisions before the release** (ask once, with the facts): each cartridge type no real
  game has proven (look in `~/Downloads` again for `.sfc` / `.smc` files; if some have come, play, check and lock
  them first as 21a's Task 18 did, names only in the gitignored local files) — wait, or release with the line in the
  notes; and, if any speed is under the floor, what to do. Write the answers into the 1.7.0 notes' placeholder
  paragraph (Task 12) and `docs/PROGRESS.md`.
  *(2026-12-24: no SNES game in `~/Downloads`. The user chose "Release with a note". No speed is under its floor.)*
- [x] **Step 5:** Commit `milestone 21d: the phone check`.

### Task 15: The release

**Waits for Task 14 and for the user's word.** **Done 2026-12-24: DreamBoy 1.7.0 is released (`v1.7.0`).**

- [x] **Step 1:** `bash tools/dev.sh apk-release` (the user's key, `docs/RELEASE.md` §3); check the APK as for 1.6.0
  (§3 steps 4–5: package, `versionCode` 9, `versionName` 1.7.0, not debuggable, the user's certificate; the public
  scan of the APK's files); the update test on the phone emulator (the released 1.6.0 APK, an `.sfc` opened with
  "Open one game", a controller's X bound to another button, then 1.7.0 over it with the data kept: the card says
  SNES, the game plays, the binding is kept, the other consoles' games and saves open; the release app removed
  again); `python tools/public_scan.py --history` says `clean`.
  *(Done 2026-12-24. Ruling: 1.6.1 has been released since this was written, so the update was tried from 1.6.1 and from
  1.6.0; both passed. Results in `docs/PROGRESS.md`, 21d Task 15.)*
- [x] **Step 2:** **Stop for the user's word**, with the one open decision of "What needs the user" (the two topics to drop;
  1.6.1 was released first, on 2026-12-24). `main` has one commit the branch lacks, `docs: DreamBoy 1.6.1 is released`;
  the branch says the same in its own documents, so on a conflict keep the branch's side. Then `git checkout main && git merge --no-ff refs/heads/milestone-21`, the
  history scan again, tag `v1.7.0`, `git push origin main` and `git push origin v1.7.0`, `gh release create v1.7.0`
  with the APK and the 1.7.0 notes from `docs/RELEASE.md` §5, `gh repo edit` with §4's description and topics.
  *(Done 2026-12-24 on the user's "Yes, release it"; the two topics dropped as proposed.)*
- [x] **Step 3:** Milestone exit: `docs/PROGRESS.md` (milestone 21 done, the counts, Next = milestone 22's
  brainstorm, the hack maker's kit), `CLAUDE.md` ("Key files": the current / last milestone lines, the current plan,
  the released line), the spec's status line and §10.4's result, the parent spec's §10 row 21, the release memory
  note; confirm no document is stale. Commit `milestone 21 done: DreamBoy 1.7.0` on `main`; push it on the same word.

## Self-review notes

**Spec coverage, §6 to §8:** §6.1 → Task 1 (the kind, the TV system before the load, the two buttons; the fifth core
is linked already). §6.2 → Task 2 (scan, zip, first-start text, `Console.of`, `Console.SNES`; the unsupported and
broken messages: Task 1's errors, Task 13's check). §6.3 — the picture everywhere → Tasks 1, 2 and 13 (256×224 is
the NES's, so the editor, slots, Continue card, labels and the 1024×896 screenshot need no code; Task 13 looks at
each); the buttons and four turbos → Tasks 1, 4, 5; the `snes` layout family, its defaults, the diamond and the
editor entry → Task 4; keyboard and controller, defaults, a given-away key staying, X and Y doing nothing elsewhere →
Tasks 5 and 1; the 13 console skins → Task 8; filters → Task 13 (shared code, as 20b's Task 8 proved; no task of its
own). §6.4 → Tasks 4 (the mark) and 3 (the TV row); impeccable named in both. §7.1 → Task 6. §7.2 → Task 7. §7.3 →
Task 8. §7.4 → Tasks 9 (UPS, BPS), 10 (IPS and the row), 1 and 5 (turbo), 13 (filters, screenshots). §7.5 → Task 11.
§8 → Tasks 12 (words, notes, version) and 15 (the merge and the release on the user's OK); the cartridge types
proven only by test programs → Tasks 12 and 14. §5.6's app side (save sizes, the headerless CRC where needed) →
Tasks 2, 7, 9, 11. §5.11's app side (bits, the widened key path, the cut per console, detection) → Tasks 1, 2, 5.

**Spec §10.4, point by point:**
- *All tests pass, with new ones for SNES* → every task; the full run in Task 13 Step 4.
- *Claude's check on the phone emulator* — each item of the spec's list is in Task 13 Step 1 in the spec's order:
  one list and opening; the save over a restart; state; rewind; fast-forward; 50 Hz and the override; upright /
  sideways, light / dark; the layout in the editor; X, Y, L, R and four turbos by touch, keyboard and controller;
  old key bindings kept after the update (also Task 15's update test); a typed cheat and an imported `.cht`;
  achievements with the pretend server; an imported SNES Delta skin; box art; a patched game from each patch kind,
  with and without a copier header; a filter; a screenshot; a zipped game; a double-width screen; the
  unsupported-chip message; a Super FX and an SA-1 program; a backup made and restored.
- *impeccable finish review `ship`* → Task 13 Step 2. *`ponytail-review` of the whole branch, its findings fixed* →
  Task 13 Step 3.
- *Phone B over USB: "Show speed" with one game or test program of each cartridge type; the other consoles still
  open and play* → Task 14 Step 3.
- *§10.3 met* → 21c's own plan, gated by Task 14 Step 2. *Release 1.7.0 built, checked and, on the user's OK,
  published* → Task 15.

**Each new UI piece and impeccable:** the first-start text (Task 2), the TV row (Task 3), the layout, buttons, turbo
buttons, editor rows and the mark (Task 4), the key table (Task 5), the empty cheat list's sentence (Task 6), the
Skin page (Task 8), the "Patch made for" row (Task 10), About and the changed sentences (Task 12), the finish review
and `DESIGN.md` (Task 13). Tasks 1, 7, 9 and 11 change no UI.

**Other notes:**
- Backup (§10.4's last check): no code expected — saves, states, `layout.json`, the settings, key and game-settings
  stores and the game list keep their paths; Task 13 restores one with SNES data in it, the patch's "made for"
  choice included (it lives in the game list: if the game list is not in a backup, the choice comes back as Auto —
  Task 13 records which, and that is acceptable because Auto is re-read from the patch itself).
- Known break before Task 1: the on-device `FingerprintTest`, `StateTest` and `RewindTest` count 44 entries but
  `tests/expected_frames.json` holds 50, and the test APK has no `.sfc` assets; Task 1 fixes both.
- Type and name check: `emu_set_keys(uint32_t)`, `turbo_apply` → `uint32_t`, `TURBO_X_BIT` / `TURBO_Y_BIT` (Task 1)
  match `KeyMap.TURBO_X` / `TURBO_Y` = bits 16 / 17 (Tasks 4, 5); `GameId.bare(rom, console)` (Task 2) is what Tasks
  6, 9 and 11 call; `Patch.apply(source, patch, kind, console, made)` and `MADE_*` are declared in Task 9's signature
  and given their IPS meaning in Task 10; `RA_CONSOLE_SNES 7` = `EMU_CONSOLE_SNES` = `Console.SNES.native`.
- Open from 21b and carried here: the mains-power bench (Task 13 Step 4); no real game has proven any chip, HiROM,
  the Ex layouts, battery RAM or a European cartridge (Tasks 12 and 14); `snes_superfx_busy` under the PC floor
  (21c).
