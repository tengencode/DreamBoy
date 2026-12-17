# Milestone 20b — Master System, Game Gear and SG-1000 games in the app, every extra, release 1.6.0 — Implementation Plan

> **For agentic workers:** execute with superpowers:executing-plans, **one task per session** (`CLAUDE.md`: every
> task starts in its own new session, which first reads `CLAUDE.md`, `docs/PROGRESS.md`, the spec, this plan and the
> code the task touches); never subagent-driven. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** DreamBoy opens `.sms`, `.gg` and `.sg` games from the same game list as its GBA, Game Boy, Game Boy Color
and NES games, with everything that applies — saves, states, rewind, fast-forward, the TV system setting for Master
System games, touch buttons 1 / 2 / Start with their own layouts, cheats, RetroAchievements, box art and the 1.4.0
player kit — and ships as DreamBoy 1.6.0.

**Architecture:** 20a left the core (`core_sms/`) behind `machine/` (`MACHINE_SMS` 5, `MACHINE_GG` 6, `MACHINE_SG` 7,
`machine_sms()`), already linked into `libgbaemu.so`. The Android C layer goes through `machine_*` and `machine_fps`
since 19b, so 20b's native work is small: the three console numbers, the TV system and region set before the load
(as the NES's TV system), one more frame shape (256×192), and the RetroAchievements memory view. Kotlin gains
`Console.SMS` / `GG` / `SG` (families `"sms"` and `"gg"`); the places that know about consoles grow one branch each
(the compiler finds every `when`). The extras are wiring: the core has cheats and `sms_ra_peek`; rcheevos hashes
these consoles' files whole, which the glue already does for every console but the NES. No Delta skins (spec §7.3).

**Tech Stack:** C11 (NDK 27.2, CMake) in `platform/android/` and `platform/ra/`; Kotlin 2.2 + Jetpack Compose in
`app/`; PC unit tests (`tests/unit/`), JVM tests (`app/src/test`), on-device tests (`app/src/androidTest`); the
impeccable skill for UI; `bash tools/dev.sh <unit|test|jvmtest|apk|install|androidtest|games|bench|phone-bench|apk-release>`.

**Spec:** `docs/superpowers/specs/2026-12-13-milestone-20-sms-gg-design.md` (§4 goals 2–7, §5.6, §5.7's phone line,
§5.8, §6, §7, §8, §10.2, §11, §13). 20a's results and how the core works: `docs/PROGRESS.md` (Completed "Milestone
20a", Notes "Master System core (20a, 2026-12-14)"). The model: `docs/superpowers/plans/2026-12-13-milestone-19b-nes-app.md`.

## Global Constraints

- Branch **`milestone-20`** (20a's, unmerged, unpushed); merged into `main` with `--no-ff` in Task 13. Push, tag,
  release and `gh repo edit` only on the user's word at that moment (spec §13 step 3 OK'd publishing 1.6.0 in
  advance; the push still waits for their word — `CLAUDE.md`).
- Test-first; one commit per task; commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`
  (or the trailer the session's attribution names). `ponytail` before code, `ponytail-review` on each finished
  task's diff; new or changed UI through the **impeccable** skill, keeping to `DESIGN.md` and `PRODUCT.md`.
- **No core changes** in `core/`, `core_gb/`, `core_nes/`, `core_sms/`, `core_common/` (except a fix Task 11's review
  finds, then test-first, every 20a test, fingerprint and lock unchanged); `machine/` only if a task proves it needs a
  call it lacks (then test-first in `tests/unit/test_machine.c`). Every fingerprint, test-ROM result, `games --check`
  (54/54) and `bench --check` result stays identical.
- **Nothing changes for GBA, Game Boy, Game Boy Color and NES games** (spec goal 5, anti-goal 1): every existing test
  keeps passing (2026-12-14: unit 950, CTest 476 + 2 slow, `games --check` 54/54; 1.5.0: JVM 411, on-device 157 — but
  see Task 1: on-device `FingerprintTest` expects 40 entries while `tests/expected_frames.json` holds 44 since 20a
  added `own_sms_demo`, `own_sms_codemasters`, `own_sms_korean`, `own_gg_demo`); a settings file, game list, layout
  file, game-settings store and backup written by 1.5.0 read as before (and, where written back without a change for
  these consoles, byte-identical); existing saves and states keep loading.
- Console numbers: `EMU_CONSOLE_SMS = 4`, `EMU_CONSOLE_GG = 5`, `EMU_CONSOLE_SG = 6` = `NativeBridge.CONSOLE_*` =
  `Console.*.native` = `MACHINE_* - 1` (`emu_console` already returns `machine_kind - 1`). TV system numbers:
  `sms_tv_t` (0 NTSC, 1 PAL) = `nes_timing_t`'s = `GameSettings.TV_NTSC` / `TV_PAL`; `-1` = auto / no TV row.
- Pictures BGR555: Master System and SG-1000 256×192, Game Gear 160×144 (spec §5.1); sound stays 32,768 Hz; frame
  rates only from `machine_fps` (59.9227… NTSC, 49.7014… PAL; Game Gear and SG-1000 NTSC only), never a constant in
  the app.
- Keys (`sms.h`): the app's A bit → button 2, B → button 1, Start → Start (Game Gear) or Pause (Master System,
  SG-1000; an NMI on the press); Select, L, R do nothing. Keyboard and controller bindings are shared (spec §6.3).
- **Public-safe:** no commercial game titles, phone models or personal details in tracked files or commit messages;
  test files are made up or our own (`tests/own_roms/sms_demo.sms`, `sms_codemasters.sms`, `sms_korean.sms`,
  `gg_demo.gg`) or 20a's homebrew in `tests/roms/homebrew/` (never committed). `python tools/public_scan.py` says
  `clean` before each commit, `--history` before any push.
- **No downloads without the user's OK** beyond what spec §13 OK'd; no new libraries. The app's own box-art and
  cheat-list downloads at run time are the existing calls with new list names. A `HEAD` request is not a download.
- UI text: sentence case, buttons start with a verb, no "…", "&", "please", "!" (`UiTextTest`). Touch targets ≥ 48 dp.
- Build and test only through `bash tools/dev.sh …` (Git Bash); never two Gradle commands at once; the full
  `unit` + `test` (~25 min) runs in the background; grep a unit log for `runtime error` (the harness does not fail on
  UBSan reports). Ask the user before restarting the phone emulator or installing on a phone; drive the emulator by
  element text (uiautomator dump), never blind coordinates. Claude runs every check — **no user check** in this plan.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, status row 20, Next = the next task
  and its first command, Last updated), check no document is stale (`CLAUDE.md`'s list); reply with the caveman
  skill; then start the next task in its own new session.

## Decisions settled here (spec §12 and the builder's calls)

- **One plan, 13 tasks** (spec §3 allows a split past about 13; the extras are wiring, as in 19b).
- **The TV system and region reach the core through 19b's "next game" statics:** `setGameOverrides(saveType, clock,
  tv)` and `setGameName(name)` already exist. `emu_create`, for a `machine_sms` machine, calls `sms_set_tv(s, tv ==
  EMU_AUTO ? sms_tv_auto(name) : tv)` and `sms_set_region(s, sms_region_auto(name))` before `machine_load_rom` (the
  core keeps the Game Gear and SG-1000 at NTSC whatever is set). The name is the list entry's `name` (file name
  without its ending; for a zip the zip's; a patch cartridge its own). No region setting (spec §5.6).
- **`emu_tv`** answers the TV system only for a Master System game (`machine_kind == MACHINE_SMS`: `sms_tv`); a Game
  Gear or SG-1000 game gives `-1`, like a GBA game — so `rememberTv` keeps nothing for them and no TV row shows.
- **What Auto detected** is remembered as for the NES (`GameSettings.rememberTv` after an Auto load; the row shows
  "Auto (60 Hz)" / "Auto (50 Hz)"). The TV row is offered for `Console.NES` and `Console.SMS` only.
- **Frame shape:** `frame_shape` gains 256×192 (49152 pixels); 160×144 is the Game Boy's already. `TB_WIDTH 256`,
  `TB_HEIGHT 224` stay (the biggest frame is still the NES's). `States.sizeOf(49152) == 256 to 192`.
- **No-sound pacing:** nothing new — `pacer_init(p, machine_fps)` (19b). Pinned values: NTSC `3579545.0 / (228.0 *
  262.0)` → `period_ns` 16688154, `frac_step` 8390002; PAL `3546893.0 / (228.0 * 313.0)` → 20120144 / 9873682.
- **Families:** `"sms"` (Master System and SG-1000: 4:3 picture) and `"gg"` (Game Gear: 10:9, the Game Boy's shape);
  `Console.FAMILIES = listOf("gba", "gb", "nes", "sms", "gg")`; `Console.ofFamily("sms") == SMS`, `("gg") == GG`.
  Layout keys `sms_upright` / `sms_sideways` / `gg_upright` / `gg_sideways` in `layout.json`, written only once edited.
- **Buttons:** new `Console.hasSelect` (false for SMS, GG, SG; true for the rest) drops the Select button from the
  touch layout and the editor; `Console.buttonLabels: Pair<String, String>` = the A and B items' labels: `"A" to "B"`
  for the Nintendo consoles, `"2" to "1"` for SMS, GG, SG (the turbo buttons the same). The layout editor names the
  items by the same labels. Start keeps the label "START" (spec §6.3).
- **Delta skins:** none for these consoles (spec §7.3). New `Console.hasDeltaSkins` (false for SMS, GG, SG);
  `Settings.skinImportFor("sms" | "gg") == 0`, `withImported` ignores those families (today's `else -> skinImportGb`
  fallback must not catch them); the Skin page's built-in tile counts as "in use" by those families always; the
  layout rows for them are never "This skin sets its own layout". `DeltaSkin` is unchanged (it never makes a skin of
  these families). *(Task 7, 2026-12-17: `hasDeltaSkins` turned out not to be needed and is gone: `skinImportFor`
  answers 0 for these families, so the missing-skin pass needs no change.)*
- **Game settings** in the game sheet: for GBA, GB, NES and SMS games (not GBC, GG, SG — they have nothing to set).
- **Cheats:** `SMS_CHEAT_TYPES = listOf("Auto", "Pro Action Replay", "Game Genie", "Raw")` (`sms_cheat_type_t`,
  indices = type numbers) for all three consoles; `cheatKinds`: SMS "Pro Action Replay or raw", GG "Pro Action Replay,
  Game Genie or raw", SG "raw" (the empty list reads "No cheats yet. Add … codes.").
  *(Task 5, 2026-12-16: all three say "Pro Action Replay, Game Genie or raw" — libretro's folders for each hold those
  codes.)*
- **RetroAchievements:** consoles 11 / 15 / 33 (`Console.raId`); the hash is the MD5 of the whole file (rcheevos
  12.5.0 `src/rhash/hash.c`: these consoles go through `rc_hash_buffer`) — `ra_game_hash` already does that for every
  console number but `RA_CONSOLE_NES`, so only a test pins it; `emu_thread.c`'s `memory_of` serves `sms_ra_peek` for a
  `machine_sms` machine.
- **Box art and cheat lists** (checked 2026-12-14 with `HEAD` requests: each `.dat` 200 — Mark III 260,247 bytes, Game
  Gear 143,826, SG-1000 49,237, all under `MAX_LIST`; each `cht/` folder exists): `SYSTEMS` gains
  `"Sega%20-%20Master%20System%20-%20Mark%20III"`, `"Sega%20-%20Game%20Gear"`, `"Sega%20-%20SG-1000"`; files
  `names-sms.tsv` / `names-gg.tsv` / `names-sg.tsv`, `cheat-files-sms.txt` / `-gg.txt` / `-sg.txt`. A game is looked up
  in its own console's list only, by its whole-file CRC.
- **Saves:** `SaveFiles.SIZES` gains 16384 (spec §5.5: 8 / 16 / 32 KiB); nothing else in the save path changes.
- **Test files on the phone emulator** (made by a scratchpad script from `tests/own_roms/`; never committed), in the
  debug app's games folder `Documents/DreamBoyDemo`: `Demo (Europe).sms` and `Demo (Japan).sms` (`sms_demo.sms` with
  16 KiB of zeros appended — a bank the demo never pages, so it plays the same, with ids of their own); `Broken.sms`
  (4 KiB of zeros: under 8 KiB); `Sega Hack.ips` *(Task 8, 2026-12-17: not `Demo Hack.ips`, taken)* and `Gear Plus.ups` (one colour byte changed in `sms_demo.sms` /
  `gg_demo.gg`, found in `tools/build_sms_test_roms.py`); `Gear Zip.zip` (holding `gg_demo.gg`); `Demo Sega.cht` (a
  made-up libretro `.cht` with the Pro Action Replay code `0080-0002` and the raw code `8000:02`); `Unsupported (made
  up).nes` (19b's, mapper 5) for the shared unsupported-cartridge message; plus 20a's homebrew `river_strike.0.10.sms.zip`,
  `scorched_(Europe).sms`, `tunnel.gg`, `cheril_perils_ntsc.sg` from `tests/roms/homebrew/`.
- **What `gg_demo.gg` shows** (`tools/build_sms_test_roms.py`): name-table row 4, columns 6 and 7 — in the 160×144
  frame x 0–7 and 8–15, y 8–15 — are the Start block (green 0x03E0 while Start is up, red 0x001F while down) and the
  region block (green overseas, red Japan). On-device tests read those pixels (confirm the exact positions against a
  frame before asserting).

## Review Focus

1. **A 1.5.0 user's files** (a `layout.json` without `sms_*` / `gg_*` keys, settings without these families, game
   settings without these games): read as before; the layout file written back unchanged while no new layout is
   edited; an imported Delta skin chosen for Game Boy does not leak onto a Master System game through the `else`
   fallback → Task 4 (`aLayoutFileFrom150ReadsAndWritesUnchanged`), Task 7 (`aSettingsFileFrom150ReadsAsBefore`,
   `segaFamiliesNeverGetAnImportedSkin`).
2. **Switching Master System ↔ Game Gear ↔ NES ↔ GBA without leaving the app:** the picture's size, the frame rate,
   the speed label, the layout family, the TV system and the region follow the new game at once (a Japanese name's
   region does not stick to the next game) → Task 1 (`theNextGameHasItsOwnPictureSpeedAndRegion`), Task 4
   (`theLayoutFollowsTheGamesFamily`).
3. **A save state from the other TV system or region** (the override changed after saving; Continue's own state):
   refused with the normal message; Continue starts the game instead; the game runs on → Task 3
   (`aStateFromTheOtherTvSystemIsRefused`).
4. **A file that is not what its name says:** a GBA or Game Boy ROM named `.sms` / `.gg` / `.sg` opens as itself only
   with its logo (else as the Sega console, as `machine_detect`); a `.sg` file under 8 KiB gets "Not a game this app
   can play."; a zip holding a `.gg` file opens as Game Gear; a file named `.bin` inside a zip with a `TMR SEGA`
   header opens by its region nibble → Task 2 (`segaEndingsNeedTheLogoToBeAnotherConsole`, `theSegaHeaderDecidesAnOddName`),
   Task 1 (`aBrokenSegaFileIsRefused`).
5. **A Master System save of 16 KiB imported by hand**, and a game that has not written its RAM yet (no save file
   until it does): the import is accepted; closing the app before the first write leaves no empty `.sav`; after a write
   the save survives a restart → Task 2 (`segaSaveSizesAreValid`), Task 1 (`aSegaGameSavesToItsFileAndFindsItAgain`).

## File map

| Area | Files |
|---|---|
| Native | `platform/android/emu_thread.c/.h`, `jni_bridge.c`, `fit_rect.c/.h`; tests `tests/unit/test_platform.c`, `tests/unit/test_ra.c` |
| Kotlin core | `Console.kt`, `NativeBridge.kt`, `RomFile.kt`, `Library.kt`, `FolderScan.kt`, `States.kt`, `SaveFiles.kt`, `MainActivity.kt`, `GameSettings.kt` |
| Kotlin UI | `Screens.kt`, `SettingsScreens.kt`, `TouchLayout.kt`, `LayoutStore.kt`, `LayoutEditor.kt`, `Settings.kt`, `GamePak.kt` (only if a mark needs room) |
| Extras | `BoxArtHelper.kt`, `ChtFile.kt` (only if a libretro line for these consoles does not read) |
| Build | `app/build.gradle.kts` (test assets `own_roms/*.sms`, `own_roms/*.gg`; version) |
| Tests | JVM: `ConsoleTest`, `RomFileTest`, `LibraryTest`, `StatesTest`, `SaveFilesTest`, `GameSettingsTest`, `LayoutStoreTest`, `TouchLayoutTest`, `SettingsTest`, `ChtFileTest`, `BoxArtHelperTest`, `AchievementsTest`, `GameBytesTest`, `PatchMatchTest`, `UiTextTest`, `AboutTextTest`; on-device: new `SegaDeviceTest`, `FingerprintTest`, `LibraryDeviceTest`, `TouchTest`, `ScreenshotDeviceTest`, `ScreensTest`, `AchievementsDeviceTest` |
| Words | `README.md`, `PRODUCT.md`, `PRIVACY.md`, `DESIGN.md` (via the documenter, if the design changed), `docs/RELEASE.md`, `AboutScreens.kt` |

---

### Task 1: The native layer runs Master System, Game Gear and SG-1000 games

**Files:** modify `platform/android/emu_thread.c/.h`, `jni_bridge.c` (`load_game`'s console range; comments),
`fit_rect.c/.h`; `app/src/main/java/com/tengen/gbaemu/NativeBridge.kt`; `app/build.gradle.kts` (`copyTestRoms`
includes `own_roms/*.sms`, `own_roms/*.gg`); tests `tests/unit/test_platform.c`, create
`app/src/androidTest/java/com/tengen/gbaemu/SegaDeviceTest.kt`, modify `FingerprintTest.kt` (44 entries),
`ScreenshotDeviceTest.kt`.

**Interfaces — produces (C):**
- `enum { …, EMU_CONSOLE_NES = 3, EMU_CONSOLE_SMS = 4, EMU_CONSOLE_GG = 5, EMU_CONSOLE_SG = 6 };`
- `emu_create`: `o.console` in `EMU_CONSOLE_GBA..EMU_CONSOLE_SG` → `MACHINE_*` = `o.console + 1`, else
  `machine_detect(rom, size, NULL)`; for a `machine_sms` machine the TV system and region as "Decisions settled here",
  before the load; `MACHINE_ERR_ROM` → the error a broken GBA file gives today.
- `emu_options_t.tv` / `.name`: their comments now cover Master System games (no new fields).
- `int emu_tv(const emu_t *e)` — also `sms_tv` for a `MACHINE_SMS` game; `-1` for Game Gear and SG-1000.
- `frame_shape`: 49152 → 256×192 (four shapes); `fit_rect.h`'s comment names them.

**(Kotlin, `NativeBridge`):** `CONSOLE_SMS = 4`, `CONSOLE_GG = 5`, `CONSOLE_SG = 6`; the doc comments of `fps`,
`tvSystem`, `setGameName`, `setGameOverrides`, `frameWidth` name the new consoles.

- [x] **Step 1: Failing PC tests** in `test_platform.c`: `pacer_sms_rates` (NTSC 16688154 / 8390002, PAL 20120144 /
  9873682; after 600 frames from 0 the deadline within 1 ns of `600 × 1e9 / fps`), `frame_shape_knows_every_console`
  gains 256 × 192 (and 256 × 193 → false), `fit_rect_sms_frame` (256×192 on 1080×2400 → 1080×810 at the place
  today's rule puts it; on 2400×1080 → 1440×1080 centred, x = 480; `FIT_INTEGER` on 1080×2400 → 1024×768),
  `fit_rect_gg_frame` (160×144 behaves as the Game Boy's — one line, no new code).
- [x] **Step 2:** `bash tools/dev.sh unit platform` and `bash tools/dev.sh unit pacer` — `frame_shape` fails (the
  pacer and fit values may pass at once: record it, as 20a did).
- [x] **Step 3:** Implement the C side and `NativeBridge` as above.
- [x] **Step 4:** `bash tools/dev.sh unit` passes (no `runtime error` in the log).
- [x] **Step 5: Failing on-device tests** in `SegaDeviceTest` (ROMs from `TestRoms.rom("../own_roms/sms_demo.sms")`,
  `gg_demo.gg`, the SG-1000 one made in the test: 16 KiB of `NOP`s (0x00) then `JR -2` — a valid SG-1000 ROM;
  variants built from the bytes inside the test):
  `aMasterSystemGameLoadsWithItsOwnPicture` (`loadGame(…, CONSOLE_SMS)`: `console() == 4`, 256 × 192,
  `frameBgr555()!!.size == 49152`); `aGameGearGameIs160By144` (`console() == 5`); `anSg1000GameLoads` (`console() == 6`,
  256 × 192); `itRunsAtItsOwnSpeedWithSound` (5 s after a warm-up: frames within 3 % of `NativeBridge.fps() × 5`,
  `fps()` within 0.001 of 59.9227; audio stats show sound played); `withoutSoundTheClockPacesAtItsSpeed`;
  `aEuropeanNameRunsAt50Hz` (`setGameName("Demo (Europe)")`: `tvSystem() == 1`, `fps()` ≈ 49.7014; with
  `setGameOverrides(-1, -1, 0)` and that name: NTSC; `gg_demo` with that name: `tvSystem() == -1`, 59.9227 — a Game
  Gear stays NTSC); `aJapaneseNameMakesAJapaneseConsole` (`gg_demo` with `setGameName("Demo (Japan)")`: the region block
  red; without a name: green); `startReachesAGameGearGame` (`setKeys(START)`: the Start block red after 2 frames, green
  again after release); `aSegaGameGetsNoSelectOrShoulders` (`setKeys(L or R or SELECT or A)` → `debugKeysSeen()`
  holds A, never L / R; the core ignores Select); `aSegaGameSavesToItsFileAndFindsItAgain` (`sms_demo` with a save
  path: no file before the game writes its RAM; after 120 frames and `stop()` a `.sav` of 8, 16 or 32 KiB; reloaded,
  `debugSaveRam()` holds the same bytes — Review Focus 5); `aPausedSegaGameSavesAndLoadsItsMoment`;
  `aSegaGameRewinds`; `statesAreRefusedAcrossConsoles` (an NES state into `sms_demo`, a Master System state into
  `gg_demo`: refused, the game runs on); `theNextGameHasItsOwnPictureSpeedAndRegion` (`gg_demo` named "(Japan)", then
  `sms_demo` without a name, then the NES demo, then a GBA ROM: each its own size, `fps()` and region / TV —
  Review Focus 2); `aBrokenSegaFileIsRefused` (4 KiB of zeros as `CONSOLE_SG`: not 0, not `ERR_UNSUPPORTED`; the
  previous session gone: `console() == -1`). `FingerprintTest`: 44 entries. `ScreenshotDeviceTest`:
  `aMasterSystemScreenshotIs1024By768`, `aGameGearScreenshotIs640By576`.
- [x] **Step 6:** `bash tools/dev.sh androidtest` passes, new and old (the GBA, Game Boy and NES ones unchanged);
  `bash tools/dev.sh jvmtest` passes; `bash tools/dev.sh test` in the background: 476 + 2 slow, unchanged.
- [x] **Step 7:** Commit `android: the native layer runs Master System, Game Gear and SG-1000 games`.

### Task 2: These games in the list, and opening them

**Files:** modify `Console.kt`, `RomFile.kt`, `Library.kt`, `FolderScan.kt`, `States.kt`, `SaveFiles.kt`,
`MainActivity.kt` (comments only, unless the compiler asks), `Screens.kt` (the first-start / empty-folder text; the
game sheet's Game settings row: GBA, GB, NES, SMS; `SMS_CHEAT_TYPES` beside `NES_CHEAT_TYPES`), and every other
exhaustive `when` over `Console` the compiler names (for now: a new branch does what the NES one does where nothing
console-specific exists yet; `BoxArtHelper.run` and Find cheats online skip these games — `shortcut:` until Tasks 5
and 9, since `SYSTEMS` has no entry yet); tests `ConsoleTest`, `RomFileTest`, `LibraryTest`, `StatesTest`,
`SaveFilesTest`, `UiTextTest`, `ScreensTest`, on-device `LibraryDeviceTest`.

**Interfaces — produces:**
- `Console.SMS(native = 4, 256, 192, hasShoulders = false, mark = "SMS")`, `Console.GG(5, 160, 144, false, "GG")`,
  `Console.SG(6, 256, 192, false, "SG-1000")`; `raId` 11 / 15 / 33; `family` `"sms"` / `"gg"` / `"sms"`;
  `cheatTypes` = `SMS_CHEAT_TYPES`; `cheatKinds` as "Decisions settled here"; `hasSelect`, `hasDeltaSkins` (false
  for the three, true for the rest); `buttonLabels` (`"2" to "1"` for the three); `Console.FAMILIES` with `"sms"`,
  `"gg"`.
- `Console.ofName`: `.sms` → SMS, `.gg` → GG, `.sg` → SG (any case). `Console.of(rom, fileName)` — the twin of
  `machine_detect` (`machine/machine.c`): the NES magic, then the GBA and Game Boy headers — for a name ending in a
  Sega ending only with the header's logo too (GBA logo bytes `24 FF AE 51 69 9A A2 21` at 0x04, Game Boy
  `CE ED 66 66 CC 0D 00 0B` at 0x104) —, then the ending, then a `TMR SEGA` header at 0x7FF0 / 0x3FF0 / 0x1FF0 (region
  nibble 3–4 → SMS, 5–7 → GG).
- `RomFile.GAME_ENDINGS` gains `".sms", ".gg", ".sg"`; `Library.nameOf` strips them; `FolderScan` lists them.
- `States.sizeOf(256 * 192) == 256 to 192`; `SaveFiles.validSize(16384) == true`.

- [x] **Step 1: Failing JVM tests:** `ConsoleTest`: `segaEndingsMakeSegaGames` (`x.sms`, `X.GG`, `x.Sg` with made-up
  bytes), `segaEndingsNeedTheLogoToBeAnotherConsole` (a valid Game Boy header without the logo named `x.sms` → SMS;
  with the logo → GB; the same for GBA — Review Focus 4), `theSegaHeaderDecidesAnOddName` (`TMR SEGA` at 0x7FF0 with
  region 4 named `x.bin` → SMS; region 7 → GG; at 0x1FF0 → found; region 2 → null), `segaConsolesHaveTheirOwnFamilies`
  (families, raIds, frames, four cheat types, no Select / shoulders / Delta skins, labels "2" / "1"),
  `familiesAreKnown` (five; `ofFamily("gg") == GG`); the same byte cases as `tests/unit/test_machine.c`'s
  `machine_detect_sms_family`. `RomFileTest`: `aZipHoldingAGgGameIsRead`. `LibraryTest`: `segaFilesAreListedAndNamed`.
  `StatesTest`: `aMasterSystemThumbnailIs256By192`. `SaveFilesTest`: `segaSaveSizesAreValid` (8192, 16384, 32768 —
  Review Focus 5). `UiTextTest` passes on the new first-start text. On-device `ScreensTest`:
  `theGameSheetOffersSettingsOnlyWhereThereAreSome` (SMS yes; GG, SG, GBC no).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement; the first-start and empty-folder texts: "Put .gba, .gb, .gbc, .nes, .sms, .gg, .sg or
  .zip files there, or pick another folder." (impeccable may shorten it, keeping every ending).
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes. On-device `LibraryDeviceTest.segaGamesFromTheFolderAreListedAndOpen`
  (`sms_demo.sms` and a zip holding `gg_demo.gg` copied into the test folder: listed, opened, `console == SMS` / `GG`
  after opening). `bash tools/dev.sh androidtest` passes.
- [x] **Step 5:** Commit `app: Master System, Game Gear and SG-1000 games in the game list`.

### Task 3: The TV system setting for Master System games

**Files:** modify `GameSettings.kt` (comments: the numbers are `nes_timing_t`'s and `sms_tv_t`'s), `SettingsScreens.kt`
(`GameSettingsDialog`: the TV row for `Console.NES` or `Console.SMS`), `MainActivity.kt` (the dialog call passes the
console; nothing else expected: `openRead` already passes `own.tv` and remembers Auto's pick); tests
`GameSettingsTest`, `ScreensTest`, on-device `SegaDeviceTest`. Through impeccable (the existing row, no new component).

- [x] **Step 1: Failing tests.** On-device `ScreensTest`: `aMasterSystemGamesSettingsShowTheTvSystem` (the dialog with
  `Console.SMS` shows "TV system" and "Auto (50 Hz)", no "Save type"; picking "60 Hz" calls `onChange` with `tv = 0`),
  `aGameGearGameHasNoTvRow` (not offered: Task 2's sheet test covers the entry). `GameSettingsTest`:
  `aStoreFrom150ReadsAsBefore` (an NES game's `<id>.tv` and a GBA game's save type unchanged by a Master System game's
  settings in the same store; may pass at once — record it).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** On-device `SegaDeviceTest.aStateFromTheOtherTvSystemIsRefused` (save a state at NTSC, reload
  `sms_demo` with the PAL override: `loadState` refused, `console()` still 4, frames still advance; the same with
  `Demo (Japan)` against a state made overseas — Review Focus 3), `autoIsRemembered` (open `Demo (Europe)` bytes on
  Auto: `GameSettings.detectedTv(id) == 1`). `bash tools/dev.sh jvmtest`, `androidtest` pass.
- [x] **Step 5:** Commit `app: the TV system setting for Master System games`.

### Task 4: Buttons 1 and 2, the `sms` and `gg` layouts, the console marks

**Files:** modify `TouchLayout.kt` (Select only where `console.hasSelect`; labels from `console.buttonLabels`; the
4:3 and 10:9 pictures come from `frameWidth` / `frameHeight` already), `LayoutStore.kt`, `LayoutEditor.kt` (item
names from the console's labels), `SettingsScreens.kt` (the Touch buttons page: "Edit Master System upright layout"
etc. — rows "For Master System and SG-1000 games" and "For Game Gear games"; `onEditLayout(sideways, family)`),
`MainActivity.kt` (`openLayoutEditor(sideways, family)` for the new families), `Settings.kt`
(`colourMode(…, SMS | GG | SG) == COLOUR_NONE`), `Screens.kt` / `GamePak.kt` only if "SG-1000" needs room; tests
`LayoutStoreTest`, `TouchLayoutTest`, `SettingsTest`, `ScreensTest`, on-device `TouchTest`. Through impeccable (the
editor rows; how "SMS", "GG" and "SG-1000" sit on the label, the Continue card and the pick-the-original list; the
1 / 2 buttons; `DESIGN.md`'s mark list gains them via the documenter in Task 11).

**Interfaces — produces:** `LayoutStore.Layouts(..., smsUpright, smsSideways, ggUpright, ggSideways)`;
`of(sideways, family)` / `with(sideways, edits, family)` for `"sms"` and `"gg"`; JSON keys written only when that
family holds an edit. The editor opened from Settings edits its row's family; from the pause menu, the playing game's.

- [x] **Step 1: Failing tests.** `LayoutStoreTest`: `aLayoutFileFrom150ReadsAndWritesUnchanged` (a `layout.json` as
  1.5.0 writes it, with GBA, Game Boy and NES edits → `toJson(fromJson(it)) == it` — Review Focus 1),
  `segaLayoutsAreTheirOwn` (an `sms` edit changes no other family, a `gg` edit neither; round trip).
  `TouchLayoutTest`: `segaDefaultsFitAndHaveNoSelectOrShoulders` (SMS and GG; upright 1080 × 2400 @ 2.625 and 720 ×
  1280 @ 2.0, sideways 2400 × 1080 @ 2.625, turbo off and on: no L / R / SELECT items, every default box inside the
  screen, no two overlapping; the SMS picture upright full width and `width × 192 / 256` high, GG `width × 144 / 160`),
  `segaButtonsAreLabelled1And2` (A's label "2", B's "1", the turbo ones the same), `nintendoLabelsAreUnchanged`,
  `aWholeStepMasterSystemPictureIs4x` (1080 wide → 1024 × 768). `SettingsTest`: `segaGamesAreNotColourCorrected`.
  `ScreensTest`: `theTouchPageHasSegaLayoutRows` (calls `onEditLayout(…, "sms")` and `(…, "gg")`). On-device
  `TouchTest`: `theLayoutFollowsTheGamesFamily` (a Master System game shows the `sms` layout's edited A position; a Game
  Gear game the `gg` one's; then an NES game its own — Review Focus 2).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the phone emulator (`dev.sh install`), light and
  dark, upright and sideways: `sms_demo` and `gg_demo` play with their layouts (1 / 2 / START, no SELECT); the editor
  for each moves and sizes a button, and an NES game's layout is unchanged; screenshots `.impeccable/review/20b-*`.
- [x] **Step 5:** Commit `app: buttons 1 and 2 with their own layouts, and the Sega console marks`.

### Task 5: Cheats for these games

**Files:** modify `MainActivity.kt` (the cheat panel's kinds and types from the console; Find cheats online for these
games), `BoxArtHelper.kt` (`SYSTEMS` / `NAMES_FILE` / `CHEAT_FILES` gain the three consoles as "Decisions settled
here"; `run` still skips them until Task 9), `ChtFile.kt` only if a libretro line for these consoles does not read,
`jni_bridge.c` only if `checkCheat` does not yet use the loaded game's console; tests `ChtFileTest`,
`BoxArtHelperTest`, on-device `SegaDeviceTest`.

- [x] **Step 0:** read one `.cht` file's code lines in each of libretro's three folders (`gh api
  repos/libretro/libretro-database/contents/cht/Sega%20-%20Game%20Gear` lists names; a raw file is a few hundred bytes
  — the app fetches the same at run time) and confirm they are the forms 20a Task 13 reads; note any other form in
  `docs/PROGRESS.md` (a new form is a core change: stop and say so).
- [x] **Step 1: Failing tests.** JVM: `BoxArtHelperTest.segaCheatFolderUrls` (each console's list and file URLs);
  `ChtFileTest.aSegaChtFileMerges` (a made-up `.cht` with a Pro Action Replay cheat `"0080-0002"`, a Game Genie one
  `"3A0-12F"` and a raw one `"C010:05+C011?00:06"`: three cheats added, `readable` asked per code). On-device
  `SegaDeviceTest`: `aRawCodeHoldsMemory` (`setCheats(["8000:02"], [3])` — `tests/own_roms/sms_demo_cheat.txt` — then
  200 frames: `debugSaveRam()!![0] == 2`), `aProActionReplayCodeHoldsMemory` (`"0080-0002"` as type 1: the same),
  `cheatsAreReadAsTheLoadedGamesConsoleReadsThem` (`checkCheat("3A0-12F", 0)` reads as Game Genie (2) in `gg_demo` and
  as Game Genie in `sms_demo`, is refused in a GBA game; `"0080-0002"` reads as Pro Action Replay (1)),
  `cheatsSurviveAStateLoad`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement. Hardcore switches cheats off as for every console (covered in Task 6).
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: the empty cheat panel of each
  console names its kinds; a raw code typed in `sms_demo` holds; `Demo Sega.cht` imports two cheats.
- [x] **Step 5:** Commit `app: Pro Action Replay, Game Genie and raw cheats for Sega games`.

### Task 6: RetroAchievements for these games

**Files:** modify `platform/android/emu_thread.c` (`memory_of`: a `machine_sms` machine peeks through `sms_ra_peek`,
console 11 / 15 / 33 by the machine's kind), `platform/ra/ra.h` (`ra_game_hash`'s comment: every console but the NES
hashes the whole file), `ra_fake.c` only if consoles 11 / 15 / 33 need it, `MainActivity.kt` only if the console
number does not reach `ra.loadGame` / `FakeRaServer.console` as for the NES; tests `tests/unit/test_ra.c`,
`AchievementsTest.kt`, on-device `AchievementsDeviceTest.kt`.

- [x] **Step 1: Failing tests.** `test_ra.c`: `ra_sega_hash_is_the_whole_file` (consoles 4, 5, 6: a made-up 32 KiB
  file → `ra_md5_hex` of all of it; one starting `NES\x1A` → still the whole file; one with a 512-byte copier header →
  the whole file, header included, as rcheevos' `rc_hash_buffer`), `ra_sms_set_unlocks_from_system_ram` (the pretend
  server with console 11: a made-up achievement on byte 0x0010 of a Master System machine fed through `sms_ra_peek`
  unlocks when RAM $C010 changes), `ra_sms_cartridge_ram_is_served` (address 0x2000 answers through `ra_peek` before
  the game wrote it — rcheevos must not disable it). `AchievementsTest`: `segaConsolesReachTheNativeSide` (4 / 5 / 6
  passed). On-device `AchievementsDeviceTest`: `aMasterSystemGameLoadsASetAndUnlocks` (pretend server, `sms_demo`: a
  set loads with `ConsoleId` 11; an unlock pop-up within the pretend set's 40 s), `aGameGearGameIsConsole15`,
  `hardcoreLimitsApplyToSegaGames` (Hardcore on and a set loaded: state loading, rewind and cheats refused).
- [x] **Step 2:** `bash tools/dev.sh unit ra_`, `jvmtest`, `androidtest` — they fail (the hash test may pass at once:
  record it).
- [x] **Step 3:** Implement.
- [x] **Step 4:** `bash tools/dev.sh unit`, `jvmtest`, `androidtest` pass. `bash tools/dev.sh bench --runs 3 --ra 300`
  in the background: the Sega scenes stay above 1.5 × the slowest GBA scene of the same run (spec §5.7's stand-in) and
  the GBA scenes above their 97 % floors.
- [x] **Step 5:** Commit `RetroAchievements for Master System, Game Gear and SG-1000 games`.

### Task 7: Skins for these games — the built-in ones, no imported ones

**Files:** modify `Settings.kt` (`skinImportFor` / `withImported` for `"sms"` / `"gg"` as "Decisions settled
here"; the comment), `SettingsScreens.kt` (the Skin page: the built-in tile's "in use" and the subtitle count only
families with `hasDeltaSkins`; the help line unchanged — "for NES, Game Boy, Game Boy Color or GBA" stays true; a
line saying Master System, Game Gear and SG-1000 games use the built-in skin, impeccable's wording), `MainActivity.kt`
(the missing-skin pass over `Console.FAMILIES` skips families without Delta skins); tests `SettingsTest`,
`ScreensTest`, `UiTextTest`. Through impeccable.

- [x] **Step 1: Failing tests.** `SettingsTest`: `aSettingsFileFrom150ReadsAsBefore` (the GBA, Game Boy and NES
  imported choices unchanged — Review Focus 1), `segaFamiliesNeverGetAnImportedSkin` (with a Game Boy skin chosen,
  `skinImportFor("sms") == 0` and `("gg") == 0`; `withImported("sms", 3)` changes nothing). `ScreensTest`:
  `theBuiltInSkinStaysInUseForSegaGames` (all three Nintendo families on imported skins: the built-in tile still
  marked chosen), `theTouchPageNeverSaysASkinSetsASegaLayout`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: with an imported Game Boy skin
  chosen, a built-in console skin colours `sms_demo` and `gg_demo`; screenshots `.impeccable/review/20b-*`.
- [x] **Step 5:** Commit `app: built-in skins colour Sega games; imported skins stay with their consoles`.

### Task 8: The player kit for these games — patches, turbo, filters, screenshots

No new logic is expected (spec §7.4: whole-file CRC, as for the other consoles); this task proves it.

**Files:** tests `PatchMatchTest`, `GameBytesTest`, on-device `SegaDeviceTest`, `ScreenshotDeviceTest`; code only
where a test fails.

- [x] **Step 1: Failing or passing tests (record which).** `PatchMatchTest`: `aUpsForAGameGearGameFindsItsOriginal`
  (a made-up `.gg` game entry and a UPS naming its whole-file CRC → `Ready`, `original` its id; `bareIdOf` never
  called for Sega games). `GameBytesTest`: `aPatchedMasterSystemGameOpensPatched` (an IPS on made-up SMS bytes: the
  result's `GameId.of` differs, the original array unchanged). On-device `SegaDeviceTest`:
  `turbo2PressesButton2` (as `KeyTest.turboAReachesTheGameAsA`, in `sms_demo`: `KeyMap.TURBO_A` held, `debugKeysSeen()`
  sampled each frame holds the A bit in some frames and not in others, never the turbo bit),
  `aFilterDrawsASegaFrame` (`debugDrawFrameLook` with a 256 × 192 frame and `FILTER_SCANLINES`: a picture, every
  other row darker), `colourCorrectionLeavesSegaFramesAlone` (`COLOUR_NONE` chosen for them: the drawn pixels equal
  the plain draw).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest`; fix what fails, test-first.
- [x] **Step 3:** On the emulator: `Demo Hack.ips` and `Gear Plus.ups` appear as their own cartridges, open patched and
  keep their own saves; "Play with a patch" on `sms_demo` with `Demo Hack.ips` works; Turbo 1 held in a homebrew game;
  the LCD grid and scanlines on `gg_demo`; a screenshot from the pause menu (1024 × 768 in `Pictures/DreamBoy`).
*(2026-12-17: all new tests passed at once, no app code changed. `Demo Hack.ips` was already the name of a Game Boy
patch in the folder, so the Master System patch is `Sega Hack.ips`.)*

- [x] **Step 4:** Commit `app: the player kit for Sega games (tests)`.

### Task 9: Box art for these games

**Files:** modify `BoxArtHelper.kt` (`run` stops skipping them; `find` for SMS, GG, SG: their own list only, by the
whole-file CRC), `MainActivity.kt` (Find cheats online's name lookup for them); tests `BoxArtHelperTest`.

- [x] **Step 1: Failing tests** (a made-up `.dat` text per console with two games): `segaGamesUseTheirOwnLists` (the
  names and box URLs, `boxUrl(Console.SMS)` under `Sega%20-%20Master%20System%20-%20Mark%20III`),
  `aGameGearGameIsNotLookedUpInTheMasterSystemList`, `segaListsAreFetchedOnlyWithSuchAGameInTheList`,
  `cachedListsOf150StillWork` (`names.tsv`, `names-gb.tsv`, `names-gbc.tsv`, `names-nes.tsv` untouched).
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 3:** Implement.
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes. On the emulator with box art on: each list downloads
  (`files/boxart/names-sms.tsv`, `names-gg.tsv`, `names-sg.tsv` exist); each test game shows its box or is recorded as
  none (`boxart.json`); "Choose box art" works on a Game Gear cartridge.
*(2026-12-17: all four new tests failed first, then passed with the skip gone; `MainActivity` needed nothing (Task 5 did
it). On the emulator every test game is recorded as none. libretro's picture server answered 404 for every console that
day, its index page empty, so a real box could not be seen to load; the names match its pictures' repositories.)*

- [x] **Step 5:** Commit `app: box art for Sega games`.

### Task 10: The words and the version

**Files:** `app/build.gradle.kts` (`versionCode = 7`, `versionName = "1.6.0"`), `AboutScreens.kt` ("A Game Boy
Advance, Game Boy, Game Boy Color, NES, Master System, Game Gear and SG-1000 emulator for Android."), `README.md`
(first line; the every-game list: the three consoles with what they lack — rumble, tilt, a clock, colour correction,
Delta skins, FM sound —; the TV system for Master System games; their cheats; the trademark line names Sega),
`PRODUCT.md` (register, positioning, the 1.6.0 line), `PRIVACY.md` (RetroAchievements also sees these games' hashes;
the date), `docs/RELEASE.md` (§4's description "DreamBoy: a fast, free GBA, Game Boy, Game Boy Color, NES, Master
System, Game Gear and SG-1000 emulator for Android" and topics `sega-master-system`, `game-gear`, `sg-1000` — 20 in
all, GitHub's limit; §5's post drafts and a new "Release notes and a short post for 1.6.0"), `docs/BUILDING.md` if it
lists the cores; tests `AboutTextTest`, `UiTextTest`, the version / User-Agent tests.

- [x] **Step 1:** Update the tests that pin the About line and the version; `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 2:** Write the words. The 1.6.0 notes name the cartridge types in plain words ("the Sega mapper, the
  Codemasters and Korean boards, and the SG-1000's extra-RAM cartridges"), the 50 Hz / 60 Hz automatic choice for
  Master System games and where to change it, the Japanese / overseas console picked from the file name, buttons 1 / 2
  and Start (Pause), and that FM sound comes later (games play with their normal sound).
- [x] **Step 3:** `bash tools/dev.sh jvmtest` passes; `python tools/public_scan.py` clean.
*(2026-12-17: the About line, the version and the Turbo help line are pinned only on-device (`ScreensTest`), so the two
tests failed and then passed there; the JVM suite had nothing to update.)*

- [x] **Step 4:** Commit `1.6.0: the words and the version`.

### Task 11: Claude's check on the phone emulator, all tests, the reviews

- [x] **Step 1:** Back up the debug app's settings first and put them back after. `bash tools/dev.sh install`; push
  the test files ("Decisions settled here") beside the GBA, Game Boy and NES demos into the emulator's games folder.
  By element text, screenshots into `.impeccable/review/20b-*` — spec §10.2's list: a `.sms`, a `.gg` and a `.sg` game
  next to the other consoles' games in one list, each opened; a save surviving closing the app; a state saved and
  loaded; rewound; fast-forwarded; `Demo (Europe).sms` and `scorched_(Europe).sms` at 50 Hz ("Show speed" ≈ 50 fps)
  and the TV system override back to 60 Hz; `Demo (Japan).sms` showing the red region block; upright and sideways,
  light and dark, font 1.3×; the `sms` and `gg` layouts in the editor; Pause on a Master System game (Start in a
  homebrew game that pauses, or the NMI's effect recorded); a cheat typed and `Demo Sega.cht` imported; achievements
  and a leaderboard page with the pretend server (`files/ra-fake`); box art; a patched game; Turbo 1; a filter; a
  screenshot; `Gear Zip.zip`; `Broken.sms`'s message ("Not a game this app can play."); `Unsupported (made up).nes`'s
  message ("This cartridge type isn't supported yet."); a backup made and restored (a Master System save, a state, an
  `sms` layout edit and a TV setting come back).
- [x] **Step 2:** impeccable finish review of the changed screens (the TV row for Master System games, the `sms` /
  `gg` layout rows and editor, the marks, the 1 / 2 buttons, the Skin page) → `ship`, or fix and repeat; `DESIGN.md`
  + `.impeccable/design.json` through the documenter if the design system changed (the mark list gains the three).
- [x] **Step 3:** `ponytail-review` of the whole branch (`git diff main...HEAD`, spec §10.2: 20a's core and 20b's app).
  Fix what it finds (a core fix keeps every 20a test, fingerprint and lock unchanged).
- [x] **Step 4:** All tests on a calm emulator (`adb shell uptime` first): `unit`, `test` (background), `jvmtest`,
  `androidtest`, `games --check`, `bench --check`. Record the counts in `docs/PROGRESS.md`.
*(2026-12-17: everything in Step 1 checked, one fault found and fixed; the design review asked for four wordings, then
`ship`; the code review found two Important faults and three Minor ones, all fixed. `docs/PROGRESS.md` has the list.)*

- [x] **Step 5:** Commit `milestone 20b: Claude's check on the emulator, the reviews`.

### Task 12: A real phone over USB

- [x] **Step 1:** `adb devices`. **No phone connected:** write into `docs/PROGRESS.md` (Next and Notes, "Phone checks
  still open") that the phone checks are still open — Master System, Game Gear and SG-1000 speed on phone B's small
  core (≥ 4×), GBA and NES speed there unchanged, and the checks still open from milestones 18 and 19 — and that
  §5.7's PC stand-in stands (spec §10.2); commit `milestone 20b: no phone connected, the phone checks stay open` and
  go to Task 13.
*(2026-12-17: `adb devices` listed only the phone emulator, so Steps 2 and 3 were not run; they stay open in
`docs/PROGRESS.md` Notes.)*

- [ ] **Step 2 (a phone connected):** `bash tools/dev.sh phone-bench --runs 3` with the Sega scenes (`sms_demo`,
  `sms_scorched_pal`, `gg_demo`, `gg_tunnel`, `sg_cheril_perils`): each ≥ 4 × its own frame rate (NTSC ≥ 239.7 fps,
  PAL ≥ 198.8 fps) on the small core; the GBA scenes within 3 % of the last phone B numbers in `docs/PROGRESS.md`, NES
  within 97 % of its first phone numbers if 19's were taken (rerun before a miss counts). **Stop if a Sega scene is
  under 4×:** tell the user the numbers and ask whether to do ARM64 work (spec §4's non-goal "unless goal 6 is
  missed") or accept them. Then the checks still open from 18 and 19 (Notes).
- [ ] **Step 3:** Ask the user before installing anything on their phone; then `bash tools/dev.sh phone-install` and
  the smoke test: a Master System, a Game Gear, an NES and a GBA game open and play; "Show speed" in each. Record
  everything in `docs/PROGRESS.md`; commit `milestone 20b: the phone check`.

### Task 13: The release

- [ ] **Step 1:** `bash tools/dev.sh apk-release` (the user's key, `docs/RELEASE.md` §3); check the APK as for 1.5.0
  (§3 steps 4–5, and the public scan of the APK's files); `python tools/public_scan.py --history` says `clean`.
- [ ] **Step 2:** **Stop for the user's word** (a push and a public release; spec §13 step 3 gave the OK in advance,
  the push still waits for their word): then `git checkout main && git merge --no-ff refs/heads/milestone-20`, the
  history scan again, tag `v1.6.0`, `git push origin main` and `git push origin v1.6.0`, `gh release create v1.6.0`
  with the APK and the 1.6.0 notes from `docs/RELEASE.md` §5, `gh repo edit` with §4's description and the three new
  topics.
- [ ] **Step 3:** Milestone exit: `docs/PROGRESS.md` (milestone 20 done, the counts, Next = milestone 21's brainstorm
  (SNES)), `CLAUDE.md` ("Key files": the current / last milestone lines, the current plan, the released line), the
  spec's status line, the parent spec's §10 row 20, the release memory note; confirm no document is stale. Commit
  `milestone 20 done: DreamBoy 1.6.0` on `main`; push it on the same word.

## Self-review notes

- Spec §6.1 → Task 1; §6.2 → Task 2; §6.3 → Tasks 1 (picture sizes, screenshots), 4 (buttons, layouts, the
  colour-correction switch), 7 (the 13 console skins), 8 (filters); §6.4 → Task 4; §6.5 and §5.6's app side → Tasks 1
  (TV and region before the load), 3 (the row); §7.1 → Task 5; §7.2 → Task 6; §7.3 → Task 7; §7.4 → Task 8; §7.5 →
  Task 9; §8 → Tasks 10, 13; §10.2 → Tasks 11–13 (every item of its emulator list is in Task 11 Step 1); §5.7's phone
  line and goal 6 → Task 12; goal 5 → every task's "nothing changes" tests and Task 11's full run; §5.5's save sizes
  → Task 2; §13 step 3 → Task 13.
- Backup (spec §10.2's last check): no code expected — saves, states, `layout.json`, the settings and game-settings
  stores keep their paths and keys; Task 11 restores one with Master System data in it.
- Known break before Task 1: on-device `FingerprintTest` counts 40 entries but `tests/expected_frames.json` holds 44
  since 20a, and the test APK lacks `.sms` / `.gg` assets; Task 1 fixes both.
