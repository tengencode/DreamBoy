# Milestone 19b — NES games in the app, every extra, release 1.5.0 — Implementation Plan

> **For agentic workers:** execute with superpowers:executing-plans, **one task per session** (`CLAUDE.md`: every
> task starts in its own new session, which first reads `CLAUDE.md`, `docs/PROGRESS.md`, the spec, this plan and the
> code the task touches); never subagent-driven. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** DreamBoy opens `.nes` games from the same game list as its GBA, Game Boy and Game Boy Color games, with
everything the others have — saves, states, rewind, fast-forward, the TV system setting, touch buttons with their own
layout, cheats, RetroAchievements, Delta skins, box art and the 1.4.0 player kit (patches, also headerless ones) — and
ships as DreamBoy 1.5.0.

**Architecture:** 19a left the NES core (`core_nes/`) behind `machine/` with `machine_fps`; the Android C layer
already calls `machine_*`. 19b removes its last "run an NES file as GBA" shortcut, makes every picture buffer big
enough for 256×224, paces a game with no sound at its own frame rate, and passes the TV system (auto from the
header and file name, or the game's override) before the ROM loads. Kotlin gains `Console.NES` (family `"nes"`); the
places that know about consoles grow one branch each (the compiler finds every `when`). The extras are wiring: the
core already has cheats and the RetroAchievements memory view; the glue adds rcheevos' NES hash. The one new piece
of logic is headerless patch matching (spec §7.4), pure Kotlin beside `Patch.kt`.

**Tech Stack:** C11 (NDK 27.2, CMake) in `platform/android/` and `platform/ra/`; Kotlin 2.2 + Jetpack Compose in
`app/`; PC unit tests (`tests/unit/`), JVM tests (`app/src/test`), on-device tests (`app/src/androidTest`); the
impeccable skill for UI; `bash tools/dev.sh <unit|test|jvmtest|apk|install|androidtest|games|bench|phone-bench|apk-release>`.

**Spec:** `docs/superpowers/specs/2026-12-10-milestone-19-nes-design.md` (§4 goals 2–7, §5.6, §5.7's phone line,
§5.8, §6, §7, §8, §10.2, §11). 19a's results and the lazy-core rules: `docs/PROGRESS.md` Notes.

## Global Constraints

- Branch **`milestone-19`** (19a's, unmerged); merged into `main` with `--no-ff` in Task 13. Push, tag, release and
  `gh repo edit` only on the user's OK at that moment (the spec's §13 step 2 OK'd publishing 1.5.0 in advance; the
  push still waits for their word — `CLAUDE.md`).
- Test-first; one commit per task; commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`
  (or the trailer the session's attribution names). `ponytail` before code, `ponytail-review` on each finished
  task's diff; new or changed UI through the **impeccable** skill, keeping to `DESIGN.md` and `PRODUCT.md`.
- **No core changes** in `core/`, `core_gb/`, `core_nes/`, `core_common/` (except a fix Task 11's review finds, then
  test-first under the lazy-core rules in `docs/PROGRESS.md` Notes); `machine/` only if a task proves it needs a call
  it lacks (then test-first in `tests/unit/test_machine.c`). Every fingerprint, test-ROM result,
  `games --check` (47/47) and `bench --check` result stays identical.
- **Nothing changes for GBA, Game Boy and Game Boy Color games:** every existing test keeps passing (2026-12-13: unit
  821, CTest 431, `games --check` 47/47; 1.4.0: JVM 366, on-device 131 — but see Task 1: `FingerprintTest` has been
  failing on-device since 19a added `nes_demo` to `tests/expected_frames.json`); a settings file, game list, layout
  file, game-settings store and backup written by 1.4.0 read as before (and, where they are written back without
  an NES change, byte-identical); existing saves and states keep loading.
- Picture 256×224 BGR555 (spec §5.1); sound stays 32,768 Hz; NES frame rates come only from `machine_fps`
  (60.0988… NTSC, 50.0070… PAL), never a constant in the app.
- Console numbers: `EMU_CONSOLE_NES = 3` = `NativeBridge.CONSOLE_NES` = `Console.NES.native` = `MACHINE_NES - 1`.
  TV system numbers: `nes_timing_t` (0 NTSC, 1 PAL), `-1` = auto / not an NES game.
- **Public-safe:** no commercial game titles, patch names, phone models or personal details in tracked files or
  commit messages; the user's NES games are "game E / F / G"; test files are made up or our own (`nes_demo.nes`) or
  the 19a homebrew. `python tools/public_scan.py` says `clean` before each commit, `--history` before any push.
- **No downloads without the user's OK** beyond what spec §13 OK'd (test ROMs, homebrew); no new libraries. The app's
  own box-art and cheat-list downloads at run time are the existing calls with new list names. Looking at a remote
  file's size with a `HEAD` request is not a download.
- UI text: sentence case, buttons start with a verb, no "…", "&", "please", "!" (`UiTextTest`). Touch targets ≥ 48 dp.
- Build and test only through `bash tools/dev.sh …` (Git Bash); never two Gradle commands at once; the full
  `unit` + `test` (~25 min) runs in the background. Ask the user before restarting the phone emulator; drive it by
  element text (uiautomator dump), never blind coordinates. Claude runs every check — **no user check** in this plan.
- After every task: tick its boxes here, update `docs/PROGRESS.md` (Completed, status row 19, Next = the next task
  and its first command), check no document is stale (`CLAUDE.md`'s list); reply with the caveman skill; then start
  the next task in its own new session.

## Decisions settled here (spec §12 and the builder's calls)

- **One plan, 13 tasks** (spec §3 allows a split past about 13; the extras are wiring, so one plan stays readable).
- **The TV system reaches the core through the existing "next game" statics:** `setGameOverrides(saveType, clock,
  tv)` and a new `setGameName(name)`; `emu_create` calls `nes_set_timing(machine_nes(m), tv == EMU_AUTO ?
  nes_timing_auto(rom, size, name) : tv)` before `machine_load_rom`. The name given is the list entry's `name` (file
  name without its ending; for a zip the zip's) — a patch cartridge uses its own name; the NES 2.0 header still wins
  over the name, and the override fixes the rest.
- **What Auto detected** is remembered per game like the GBA's save type: after a game opened with the TV system on
  Auto, `GameSettings.rememberTv(id, NativeBridge.tvSystem())`; the row shows "Auto (60 Hz)" / "Auto (50 Hz)", or
  "Auto" before the first opening.
- **No-sound pacing:** `frame_pacer_t` carries its period: `pacer_init(p, fps)` gives `period_ns = floor(1e9 / fps)`
  and `frac_step = round(frac(1e9 / fps) × 2^24)`; GBA's 59.72750056960583 gives exactly today's 16742706 / 5013504,
  NTSC NES 16639260 / 16048364, PAL NES 19997209 / 3391928.
- **Buffers:** `TB_WIDTH 256`, `TB_HEIGHT 224` (the biggest frame is now the NES's); the GL texture is 256×224 used
  partly by smaller frames (as 17b did with 240×160); `bool frame_shape(int pixels, int *w, int *h)` (in
  `fit_rect.c`) is the one place that tells a frame's size from its pixel count (38400 → 240×160, 23040 → 160×144,
  57344 → 256×224; else false), used by the JNI calls that take a bare pixel array.
- **The RetroAchievements hash** (read in vendored rcheevos 12.5.0 `src/rhash/hash_rom.c` `rc_hash_nes`): when the
  file is longer than 16 bytes and starts with `NES\x1A`, the MD5 of everything after the first 16 bytes (a trainer,
  if any, is hashed); else the MD5 of the whole file. (rcheevos also skips an `FDS\x1A` header; FDS is a non-goal.)
  Console id 7. The glue's rule lives in `platform/ra/ra.c`, chosen by the console number the app passes.
- **Headerless ids:** `GameId.bare(bytes): String?` = CRC-32 (`%08x`) of `bytes` after the first 16, when `bytes` is
  longer than 16 and starts with `NES\x1A`; else null. Used by patches (§7.4) and box art (§7.5). Not stored in the
  game list.
- **Headerless patches:** `Patch.apply(source, patch, kind)` keeps its contract; when a UPS / BPS patch's source
  size and CRC do not fit `source` but fit `source` without an NES header, it patches the headerless bytes and puts
  the original 16-byte header back in front (so the result is a headered `.nes`, its id the CRC of that). A patch
  cartridge's `original` is always the **whole-file** id of its original game: when `PatchMatch.fill` finds a UPS /
  BPS unmatched, it also compares the patch's source id with the headerless id of every plain NES game (read through
  a new `bareIdOf` callback) and stores the matching game's whole-file id. `shortcut:` while such a patch stays
  unmatched, each refresh reads the NES games again (NES files are small; a stored headerless id can come later).
- **Box art:** libretro's `Nintendo - Nintendo Entertainment System` lists (`names-nes.tsv`, `cheat-files-nes.txt`);
  a game is looked up by its whole-file id, then by its headerless id (both cheap). Before Task 9's code, check the
  `.dat`'s size with `curl -sI` against `BoxArtHelper.MAX_LISTING` (2 MiB) and raise the cap for the NES list only if
  it is bigger.
- **Layouts and skins per family:** the NES is the third family, `"nes"`: layout keys `nes_upright` / `nes_sideways`
  in `layout.json` (written only once edited, as `gb_*`), setting `touch_skin_import_nes`. Defaults come from
  `TouchLayout`'s existing rules with `Console.NES` (no shoulders, 8:7 picture).
- **Test files on the phone emulator** (made by a scratchpad script from `tests/own_roms/nes_demo.nes`; never
  committed): `Demo (Europe).nes` (the demo with a NES 2.0 header marking PAL, sizes and the 8 KiB battery RAM kept —
  a different id, so its saves and settings are its own); `Unsupported (made up).nes` (mapper 5 in the header);
  `Demo Hack.ips` (one byte changed past the header), `Demo Bare.ups` and `Demo Bare.bps` (made against the
  headerless bytes); a zipped copy `Demo Zip.zip`; an NES Delta skin made from `tests/skins/Standard.deltaskin` with
  its `gameTypeIdentifier` set to the NES one and its `l` / `r` items removed (a real NES skin only with the user's
  OK to download it). Plus the 19a homebrew `.nes` files from `tests/roms/homebrew/`.

## Review Focus

1. **A 1.4.0 user's files** (settings without `touch_skin_import_nes`, a `layout.json` without NES keys, game
   settings without `<id>.tv`): read as before; the layout file written back unchanged while no NES layout is edited →
   Task 4 (`aLayoutFileFrom140ReadsAndWritesUnchanged`), Task 3 (`aStoreFrom140HasNoTvSetting`), Task 7
   (`aSettingsFileFrom140ReadsAsBefore`).
2. **Switching NES ↔ GBA ↔ Game Boy without leaving the app:** the picture's size, the no-sound pacing, the speed
   label, the layout family and the skin family follow the new game at once → Task 1
   (`aGbaGameAfterAnNesGameHasItsOwnPictureAndSpeed`), Task 4 (`theLayoutFollowsTheGamesFamily`).
3. **A save state from the other TV system** (the TV override changed after saving, or Continue's own state): refused
   with the normal message; Continue starts the game instead; the game runs on → Task 3
   (`aStateFromTheOtherTvSystemIsRefused`).
4. **A patch that only looks headerless:** a UPS / BPS whose source matches a non-NES game's bytes after 16 bytes,
   or an NES file of 16 bytes or less → `WRONG_GAME`, no crash, the original untouched → Task 8
   (`headerlessMatchingIsOnlyForNesGames`, `aTinyNesFileIsNotHeaderless`).
5. **A file that is not what its name says:** a GBA ROM named `.nes` plays as GBA (content first); a `.nes` without
   the `NES\x1A` magic or with sizes that lie gets "Not a game this app can play."; an unsupported mapper inside a zip
   gets "This cartridge type isn't supported yet." and the previous session is gone cleanly → Task 2
   (`contentBeatsTheNesEnding`), Task 1 (`aBrokenNesFileIsRefused`, `anUnsupportedNesCartridgeIsRefused`).

## File map

| Area | Files |
|---|---|
| Native | `platform/android/emu_thread.c/.h`, `jni_bridge.c`, `jni_ra.c`, `triple_buffer.h`, `video_gl.c`, `fit_rect.c/.h`, `frame_pacer.c/.h`, `gl_readback.c` (bounds only); `platform/ra/ra.c/.h`, `ra_fake.c` if it needs console 7; tests `tests/unit/test_platform.c`, `tests/unit/test_ra.c` |
| Kotlin core | `Console.kt`, `NativeBridge.kt`, `RomFile.kt`, `Library.kt`, `FolderScan.kt`, `GameId.kt`, `States.kt`, `SpeedMeter.kt`, `MainActivity.kt`, `GameSettings.kt`, `Achievements.kt` |
| Kotlin UI | `Screens.kt`, `SettingsScreens.kt`, `TouchLayout.kt`, `LayoutStore.kt`, `LayoutEditor.kt`, `Settings.kt`, `DeltaSkin.kt`, `SkinFiles.kt` |
| Extras | `Patch.kt`, `PatchMatch.kt`, `BoxArtHelper.kt`, `ChtFile.kt` (only if NES codes need it) |
| Build | `app/build.gradle.kts` (test assets `own_roms/*.nes`; version) |
| Tests | JVM: `ConsoleTest`, `RomFileTest`, `LibraryTest`, `GameIdTest`, `StatesTest`, `SpeedMeterTest`, `GameSettingsTest`, `LayoutStoreTest`, `TouchLayoutTest`, `SettingsTest`, `DeltaSkinTest`, `PatchTest`, `PatchMatchTest`, `GameBytesTest`, `BoxArtHelperTest`, `AchievementsTest`, `UiTextTest`, `AboutTextTest`; on-device: new `NesDeviceTest`, `GameBoyDeviceTest`, `FingerprintTest`, `AudioTest`, `SessionTest`, `ScreenshotDeviceTest`, `ScreensTest`, `AchievementsDeviceTest`, `LibraryDeviceTest` |
| Words | `README.md`, `PRODUCT.md`, `PRIVACY.md`, `DESIGN.md` (via the documenter, if the design changed), `docs/RELEASE.md`, `AboutScreens.kt` |

---

### Task 1: The native layer runs NES games

**Files:** modify `platform/android/emu_thread.c/.h`, `jni_bridge.c`, `triple_buffer.h`, `video_gl.c`,
`fit_rect.c/.h`, `frame_pacer.c/.h`, `gl_readback.c`; `app/src/main/java/com/tengen/gbaemu/NativeBridge.kt`;
`app/build.gradle.kts` (`copyTestRoms` includes `own_roms/*.nes`); tests `tests/unit/test_platform.c`, create
`app/src/androidTest/java/com/tengen/gbaemu/NesDeviceTest.kt`, modify `GameBoyDeviceTest.kt` (drop
`aFileStartingLikeAnNesGameIsNotRunAsOneYet`), `FingerprintTest.kt` (40 entries), `AudioTest.kt`, `SessionTest.kt`
(expected frames from `NativeBridge.fps()`), `ScreenshotDeviceTest.kt`.

**Interfaces — produces (C):**
- `enum { EMU_CONSOLE_GBA = 0, EMU_CONSOLE_GB = 1, EMU_CONSOLE_GBC = 2, EMU_CONSOLE_NES = 3 };`
- `emu_options_t` gains `int tv;` (`EMU_AUTO` = `nes_timing_auto(rom, size, name)`, or `NES_NTSC` / `NES_PAL`) and
  `const char *name;` (the game's name for the auto rule; may be NULL); `emu_options_default()` sets `tv = EMU_AUTO`,
  `name = NULL`. Other consoles ignore both.
- `int emu_tv(const emu_t *e)` — the running NES game's `nes_timing_t`, `-1` for other consoles.
- `double emu_fps(const emu_t *e)` — `machine_fps`.
- `emu_create` with an NES file: `MACHINE_NES` (the `shortcut:` line goes), the timing set before the load;
  `NES_ERR_UNSUPPORTED_CART` → `EMU_ERR_UNSUPPORTED`, `NES_ERR_ROM` → the error a broken GBA file gives today.
- `bool emu_frame(emu_t *e, uint16_t out[TB_PIXELS])`; `TB_WIDTH 256`, `TB_HEIGHT 224`.
- `void pacer_init(frame_pacer_t *p, double fps)` (struct gains `int64_t period_ns; uint32_t frac_step;`;
  `PACER_PERIOD_NS` / `PACER_FRAC_STEP` go); the emulation thread calls it with `emu_fps(e)`.
- `bool frame_shape(int pixels, int *w, int *h)` in `fit_rect.h`; `debugDrawFrameLook`, `screenshot`, the GL
  upload bounds and `run_headless` take any of the three sizes.

**(Kotlin, `NativeBridge`):** `CONSOLE_NES = 3`; `external fun fps(): Double` (59.7275… with no game);
`external fun tvSystem(): Int`; `external fun setGameOverrides(saveType: Int, clock: Int, tv: Int)` (callers pass
`-1` until Task 3); `external fun setGameName(name: String?)`.

- [x] **Step 1: Failing PC tests** in `test_platform.c`: `pacer_gba_rate_is_unchanged` (`pacer_init(&p,
  16777216.0 / 280896.0)` → `period_ns == 16742706`, `frac_step == 5013504`, and 1,000 `pacer_next` calls give the
  same deadlines as the old constants), `pacer_nes_rates` (NTSC `1789773.0 / 29780.5` → 16639260 / 16048364; PAL
  `1662607.0 / 33247.5` → 19997209 / 3391928; after 600 frames from 0 the deadline is within 1 ns of
  `600 × 1e9 / fps`), `frame_shape_knows_every_console` (the three sizes; 0, 1 and 240 × 161 → false),
  `fit_rect_nes_frame` (256×224 on a 1080×2400 surface → 1080×945 at the top as today's rule places it; on 2400×1080
  → 1234×1080 centred; whole-number scaling → 1024×896), `triple_buffer_holds_an_nes_frame` (`tb_init(tb, 256, 224)`,
  the last pixel of a published frame reads back).
- [x] **Step 2:** `bash tools/dev.sh unit platform` and `bash tools/dev.sh unit pacer` — the new tests fail.
- [x] **Step 3:** Implement the C side and `NativeBridge` as above; Kotlin callers pass `-1` for `tv` and no name.
- [x] **Step 4:** `bash tools/dev.sh unit` passes (grep the log for `runtime error`: none).
- [x] **Step 5: Failing on-device tests** in `NesDeviceTest` (ROM from `TestRoms.rom("../own_roms/nes_demo.nes")`;
  PAL and broken variants made from its bytes inside the test): `anNesGameLoadsWithItsOwnPicture` (`console() == 3`,
  frame 256×224, `frameBgr555()!!.size == 256 * 224`); `anNesGameRunsAtItsOwnSpeedWithSound` (5 s after a warm-up:
  frames within 3 % of `NativeBridge.fps() × 5`, `fps()` within 0.001 of 60.0988; audio stats show sound played);
  `withoutSoundTheClockPacesAtNesSpeed` (`setAudioEnabled(false)`: the same within 3 %);
  `aPalGameRunsAt50Hz` (the demo with a NES 2.0 PAL header: `tvSystem() == 1`, `fps()` ≈ 50.0070; the plain demo
  with `setGameName("Demo (Europe)")`: PAL too; with `setGameOverrides(-1, -1, 0)` and that name: NTSC);
  `anNesGameSavesToItsFileAndFindsItAgain` (the battery RAM's counter survives stop and reload);
  `aPausedNesGameSavesAndLoadsItsMoment`; `anNesGameRewinds`; `aGbaStateIsRefusedByAnNesGameAndTheOtherWayRound`;
  `aGbaGameAfterAnNesGameHasItsOwnPictureAndSpeed` (240×160, `fps()` 59.7275 again — Review Focus 2);
  `aBrokenNesFileIsRefused` (`NES\x1A` + a PRG size larger than the file → not 0, not `ERR_UNSUPPORTED`);
  `anUnsupportedNesCartridgeIsRefused` (mapper 5 → `ERR_UNSUPPORTED`; the previous session is gone: `console()`
  answers for no game); `theNesGameGetsOnlyItsEightButtons` (`setKeys(L or R or A)` → `debugKeysSeen()` holds A,
  never L / R). `FingerprintTest`: 40 entries (with `nes_demo`). `ScreenshotDeviceTest`:
  `anNesScreenshotIs1024By896`. `AudioTest` / `SessionTest`: the expected count uses `NativeBridge.fps()`.
- [x] **Step 6:** `bash tools/dev.sh androidtest` passes, new and old (the GBA and Game Boy ones unchanged);
  `bash tools/dev.sh jvmtest` passes; `bash tools/dev.sh test` in the background: 431, unchanged.
- [x] **Step 7:** Commit `android: the native layer runs NES games (256x224, its own frame rate, the TV system)`.

### Task 2: NES games in the list, and opening them

**Files:** modify `Console.kt`, `RomFile.kt`, `Library.kt`, `FolderScan.kt`, `GameId.kt`, `States.kt`,
`SpeedMeter.kt`, `MainActivity.kt` (`openRead`: `setGameName(entry.name)`; the speed label), `Screens.kt` (the
first-start / empty-folder text; `CHEAT_TYPES` neighbours), and every other exhaustive `when` over `Console` the
compiler names (for now: the NES branch does what the GBA one does where nothing NES-specific exists yet;
`BoxArtHelper.run` and the Find-cheats-online lookup skip NES games — `shortcut:` until Tasks 5 and 9, since
`SYSTEMS` has no NES entry yet); tests `ConsoleTest`, `RomFileTest`,
`LibraryTest`, `GameIdTest`, `StatesTest`, `SpeedMeterTest`, `UiTextTest`, on-device `LibraryDeviceTest`.

**Interfaces — produces:**
- `Console.NES(native = 3, frameWidth = 256, frameHeight = 224, hasShoulders = false, mark = "NES")`;
  `raId` 7; `family` `"nes"`; `cheatTypes` = `NES_CHEAT_TYPES = listOf("Auto", "Game Genie", "Raw")`
  (`nes_cheat_type_t`); `cheatKinds` = "Game Genie or raw" (the empty list adds "codes"); `Console.FAMILIES = listOf("gba", "gb", "nes")`;
  `Console.ofFamily(family: String): Console` (GBA, GB, NES; unknown → GBA).
- `Console.of(rom, fileName)`: the `NES\x1A` magic at 0 (size ≥ 16) → NES, checked first, as `machine_detect`;
  `ofName(".nes", any case)` → NES; the name fallback keeps NES as NES.
- `RomFile.GAME_ENDINGS = listOf(".gba", ".gb", ".gbc", ".nes")`; `Library.nameOf` strips `.nes`.
- `GameId.bare(bytes: ByteArray): String?` (see "Decisions settled here").
- `States.sizeOf(256 * 224) == 256 to 224`.
- `SpeedMeter.sample(nanos, frames, fps: Double)` — the "×" is against the game's own rate (`NativeBridge.fps()`);
  `GBA_FPS` goes.

- [x] **Step 1: Failing JVM tests:** `ConsoleTest`: `theNesMagicMakesAnNesGame` (any name), `contentBeatsTheNesEnding`
  (a valid GBA header named `x.nes` → GBA; a Game Boy header named `x.nes` → GB — Review Focus 5),
  `aDotNesFileWithoutMagicIsStillNes` (the name fallback, as `machine_detect`), `nesHasNoShouldersAndItsOwnFamily`
  (family "nes", raId 7, frame 256 × 224, three cheat types), `familiesAreKnown`; the same byte cases as
  `tests/unit/test_machine.c`'s NES detection. `RomFileTest`: `aZipHoldingANesGameIsRead`. `LibraryTest`:
  `nesFilesAreListedAndNamed` (`isGameFile("x.NES")`, `nameOf("Some Game.nes") == "Some Game"`). `GameIdTest`:
  `bareIsTheCrcAfterTheHeader` (a made-up 16-byte header + 32 bytes → the CRC of the 32), `bareIsNullWithoutTheMagic`,
  `aTinyNesFileIsNotHeaderless` (exactly 16 bytes → null). `StatesTest`: `anNesThumbnailIs256By224`.
  `SpeedMeterTest`: `theRatioIsAgainstTheGamesOwnRate` (60.0988 frames a second at 60.0988 → "60 fps · 1.0×"; 50.007
  at 50.007 → "50 fps · 1.0×"). `UiTextTest` passes on the new first-start text.
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 3:** Implement; `openRead` calls `NativeBridge.setGameName(entry.name)` before `loadGame`; the first-start
  and empty-folder texts name `.nes` ("Put .gba, .gb, .gbc, .nes or .zip files there, or pick another folder.").
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes. On-device `LibraryDeviceTest`: `anNesGameFromTheFolderIsListedAndOpens`
  (the demo copied into the test folder: listed with `console == NES` after opening; a zipped copy opens too).
  `bash tools/dev.sh androidtest` passes.
- [x] **Step 5:** Commit `app: NES games in the game list`.

### Task 3: The TV system game setting

**Files:** modify `GameSettings.kt`, `SettingsScreens.kt` (`GameSettingsDialog`), `Screens.kt` (the sheet's Game
settings row for NES games), `MainActivity.kt` (`openRead` passes the override and remembers what Auto found; the
dialog call); tests `GameSettingsTest`, `ScreensTest`, `UiTextTest`, on-device `NesDeviceTest`. Through impeccable
(one more row in the existing dialog; no new component).

**Interfaces — produces:**
- `GameSettings.Game(..., tv: Int = AUTO)` stored as `<id>.tv` only when not `AUTO` (valid `TV_NTSC = 0`,
  `TV_PAL = 1`); `detects` keeps its meaning (save type and clock); `fun rememberTv(id: String, tv: Int)`
  (`<id>.detected_tv`, only 0 / 1); `fun detectedTv(id: String): Int?`.
- `GameSettings.tvName(tv: Int, detected: Int?): String` — `AUTO` → "Auto" or "Auto (60 Hz)" / "Auto (50 Hz)";
  0 → "60 Hz (US, Japan)"; 1 → "50 Hz (Europe)".
- `GameSettingsDialog(name, game, detected, onChange, onDone, console: Console = Console.GBA, lookStrips, detectedTv:
  Int? = null)` — `console` replaces `grey`: GB → the colours row (as today), NES → one choice row "TV system" with the
  three values and the help "Used the next time this game opens. Save states made with the other setting don't
  load.", GBA → as today. The game sheet offers Game settings for GBA, GB and NES games (not GBC).

- [x] **Step 1: Failing tests.** `GameSettingsTest`: `tvRoundTripsAndAutoIsNotStored` (set PAL → `<id>.tv = 1`; back
  to Auto → key absent), `aStoreFrom140HasNoTvSetting` (an empty store → `tv == AUTO`; `<id>.tv = 7` → AUTO — Review
  Focus 1), `detectedTvIsRemembered`, `tvNames`. `ScreensTest`: `anNesGamesSettingsShowTheTvSystem` (the dialog with
  `Console.NES` shows "TV system" and "Auto (50 Hz)", no "Save type"; picking "60 Hz (US, Japan)" calls `onChange`
  with `tv = 0`), `anNesGamesSheetOffersGameSettings`. `UiTextTest` on the new strings.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable: `openRead` passes `own.tv` in `setGameOverrides`; after a load with
  `own.tv == AUTO` and `NativeBridge.tvSystem() >= 0`, `rememberTv`.
- [x] **Step 4:** On-device `NesDeviceTest.aStateFromTheOtherTvSystemIsRefused` (save a state at NTSC, reload the
  game with the PAL override: `stateLoad` refused, `console()` still 3 and frames still advance — Review Focus 3).
  `bash tools/dev.sh jvmtest`, `androidtest` pass.
- [x] **Step 5:** Commit `app: the TV system setting for NES games`.

### Task 4: NES buttons, their own layout, the console mark

**Files:** modify `LayoutStore.kt`, `TouchLayout.kt` (only if a default overlaps on the 8:7 picture),
`SettingsScreens.kt` (Touch buttons page: the editor rows per family; `onEditLayout(sideways: Boolean, family:
String)`), `MainActivity.kt` (`openLayoutEditor(sideways, family)`), `Screens.kt` / `GamePak.kt` only if the
three-letter mark needs room; tests `LayoutStoreTest`, `TouchLayoutTest`, `SettingsTest` (`colourMode`),
`ScreensTest`, on-device `TouchTest`. Through impeccable (the editor rows; how "NES" sits on the label and the
Continue card; `DESIGN.md`'s mark list gains NES via the documenter in Task 11).

**Interfaces — produces:** `LayoutStore.Layouts(..., nesUpright, nesSideways)`; `of(sideways, family)` /
`with(sideways, edits, family)` for `"nes"`; JSON keys `nes_upright` / `nes_sideways` written only when either holds an
edit. The editor opened from Settings edits the family of its row; from the pause menu, the playing game's family.

- [x] **Step 1: Failing tests.** `LayoutStoreTest`: `aLayoutFileFrom140ReadsAndWritesUnchanged` (a `layout.json` as
  1.4.0 writes it, with GBA and Game Boy edits → `toJson(fromJson(it)) == it` — Review Focus 1), `nesLayoutsAreTheirOwn`
  (an NES edit changes neither other family; round trip). `TouchLayoutTest`: `nesDefaultsFitAndHaveNoShoulders`
  (upright 1080 × 2400 @ 2.625 and 720 × 1280 @ 2.0, sideways 2400 × 1080 @ 2.625, turbo off and on: no L / R
  items, every default box inside the screen, no two overlapping, the picture 8:7 — upright full width and
  `width × 224 / 256` high), `aWholeStepNesPictureIs4x` (fit mode whole steps on 1080 wide → 1024 × 896).
  `SettingsTest`: `nesGamesAreNotColourCorrected` (`colourMode(true, Console.NES) == COLOUR_NONE`). `ScreensTest`:
  `theTouchPageHasAnNesLayoutRow` (calls `onEditLayout(…, "nes")`). On-device `TouchTest`:
  `theLayoutFollowsTheGamesFamily` (an NES game shows the NES layout's edited A position; then a GBA game its own —
  Review Focus 2).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable (rows named by the console mark as the Game Boy ones are; the mark on
  labels, the Continue card and the pick-the-original list reads "NES").
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the phone emulator (`dev.sh install`), light and
  dark, upright and sideways: the NES demo plays with its layout; the editor for NES moves and sizes a button, and a
  GBA game's layout is unchanged; screenshots `.impeccable/review/19b-*`.
- [x] **Step 5:** Commit `app: NES touch buttons with their own layout, and the NES mark`.

### Task 5: Cheats for NES games

**Files:** modify `MainActivity.kt` (the cheat panel's kinds and types from `Console.NES`; Find cheats online for
NES games by the whole-file id — Task 9 adds the headerless one), `BoxArtHelper.kt` (`SYSTEMS` / `NAMES_FILE` /
`CHEAT_FILES` gain NES: `"Nintendo%20-%20Nintendo%20Entertainment%20System"`, `names-nes.tsv`, `cheat-files-nes.txt`;
`run` still skips NES games until Task 9),
`ChtFile.kt` only if a libretro NES `.cht` line does not read; `jni_bridge.c` only if `checkCheat` does not yet use
the loaded game's console for NES; tests `ConsoleTest`, `ChtFileTest`, `BoxArtHelperTest`, on-device `NesDeviceTest`.

- [x] **Step 1: Failing tests.** JVM: `BoxArtHelperTest.theNesCheatFolderUrl` (the list and file URLs with the NES
  system name); `ChtFileTest.anNesChtFileMerges` (a made-up `.cht` with a Game Genie cheat `"SXIOPO"`, an 8-letter one
  and a raw one `"0011:05+0012?00:06"`: three cheats added, `readable` asked per code). On-device `NesDeviceTest`:
  `aRawCodeHoldsMemory` (`setCheats(["6000:02"], [2])` — `tests/own_roms/nes_demo_cheat.txt` — then 200 frames:
  `debugSaveRam()!![0] == 2`), `cheatsAreReadAsTheLoadedGamesConsoleReadsThem` (`checkCheat("SXIOPO", 0)` reads as
  Game Genie (1) in the NES demo and is refused in a GBA game; `"6000:02"` reads as raw (2) in the NES demo),
  `cheatsSurviveAStateLoad` (the raw code still holds after a state load).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement. Hardcore switches cheats off as for every console (no new code expected; the
  `AchievementsDeviceTest` hardcore case covers it in Task 6).
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: type a raw code in the NES demo's
  cheat panel; the panel's empty text names "Game Genie or raw codes".
- [x] **Step 5:** Commit `app: Game Genie and raw cheats for NES games`.

### Task 6: RetroAchievements for NES games

**Files:** modify `platform/ra/ra.h/.c` (`void ra_game_hash(const uint8_t *data, size_t size, int console, char
out[33])`, the NES rule; `ra_md5_hex` stays for the MD5 itself), `platform/android/jni_ra.c` (`raLoadGame(rom,
console)`), `emu_thread.c` (`memory_of`: an NES game peeks through `nes_ra_peek`), `ra_fake.c` only if console 7 needs
it, `Achievements.kt` (`Native.loadGame(rom: ByteBuffer, console: Int)`, `Achievements.loadGame(rom, console)`),
`MainActivity.kt` (passes `console.native`; `FakeRaServer.console = 7` comes from `Console.raId`),
`tools/bench/main.c` (`--ra` also feeds Game Boy and NES scenes, through `ra_memory_t.peek` — today it skips them);
tests `tests/unit/test_ra.c`, `AchievementsTest.kt` (the fake native), on-device `AchievementsDeviceTest.kt`.

- [ ] **Step 1: Failing tests.** `test_ra.c`: `ra_nes_hash_skips_the_header` (a made-up 16-byte `NES\x1A` header +
  64 bytes → the MD5 of the 64; with a 512-byte trainer bit set the trainer is hashed with the rest — the
  `rc_hash_nes` rule), `ra_nes_hash_of_a_headerless_file_is_the_whole` (no magic → MD5 of all; exactly 16 bytes with
  the magic → MD5 of all), `ra_other_consoles_hash_the_whole_file` (GBA / Game Boy unchanged),
  `ra_nes_set_unlocks_from_work_ram` (the pretend server with console 7: a made-up achievement on byte `$0010` of an
  NES machine fed through `nes_ra_peek` unlocks when the byte changes). `AchievementsTest`: the console number reaches
  the native fake. On-device `AchievementsDeviceTest`: `anNesGameLoadsASetAndUnlocks` (pretend server, the NES demo:
  a set loads; an unlock pop-up comes within the pretend set's 40 s), `hardcoreLimitsApplyToNesGames` (Hardcore on and
  a set loaded: state loading, rewind and cheats refused, as for GBA).
- [ ] **Step 2:** `bash tools/dev.sh unit ra_`, `jvmtest`, `androidtest` — they fail.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `bash tools/dev.sh unit`, `jvmtest`, `androidtest` pass. `bash tools/dev.sh bench --runs 3 --ra 300`
  in the background: the NES scenes stay above 1.5× the slowest GBA scene of the same run (spec §5.7's stand-in) and
  the GBA scenes above their 97 % floors.
- [ ] **Step 5:** Commit `RetroAchievements for NES games`.

### Task 7: Delta skins for NES games

**Files:** modify `DeltaSkin.kt` (`DeltaSkin.NES = "com.rileytestut.delta.game.nes"` → family "nes"; L / R masked
for every family without shoulders; `SkinProblem.OTHER_CONSOLE` = "This skin is for another console. Only NES, Game
Boy, Game Boy Color and GBA skins work."), `Settings.kt` (`skinImportNes`, key `touch_skin_import_nes`;
`skinImportFor` / `withImported` / `withBuiltIn` / `withoutImported` cover it), `SettingsScreens.kt` (the Skin page's
chosen NES skin; a tile's mark from `Console.ofFamily(skin.family).mark`), `MainActivity.kt` (the missing-skin pass
over `Console.FAMILIES`); tests `DeltaSkinTest`, `SettingsTest`, `SkinFilesTest`, `ScreensTest`, `UiTextTest`.
Through impeccable (the Skin page's third family).

- [ ] **Step 1: Failing tests.** `DeltaSkinTest`: `anNesSkinIsTheNesFamilys` (type in any case),
  `shouldersPressNothingInAnNesSkin`, `problems()` now uses `com.rileytestut.delta.game.snes` as the other console and
  checks the new message. `SettingsTest`: `aSettingsFileFrom140ReadsAsBefore` (no NES key → 0; the GBA and Game Boy
  choices unchanged — Review Focus 1), `eachFamilyKeepsItsOwnSkin` (choosing an NES skin leaves the other two),
  `aMissingNesSkinClearsOnlyItsOwnFamily`. `ScreensTest`: `theSkinPageShowsTheChosenNesSkin` (its "NES" mark).
- [ ] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [ ] **Step 3:** Implement with impeccable.
- [ ] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: import the made-up NES skin (see
  "Decisions settled here"), choose it, play the NES demo with it (menu, fast-forward, quick save / load buttons
  work); a GBA game keeps its own skin; screenshots `.impeccable/review/19b-*`.
- [ ] **Step 5:** Commit `app: Delta skins for NES games`.

### Task 8: Patches made against headerless NES ROMs

**Files:** modify `Patch.kt`, `PatchMatch.kt`, `GameBytes.kt` (only if `apply`'s contract needs the console),
`MainActivity.kt` (the pick checks and "Play with a patch" use `Patch.fits`; `fillPatches` passes `bareIdOf`); tests
`PatchTest`, `PatchMatchTest`, `GameBytesTest`.

**Interfaces — produces:**
- `fun Patch.fits(source: ByteArray, sourceId: String): Boolean` — `GameId.of(source) == sourceId`, or
  `GameId.bare(source) == sourceId`.
- `Patch.apply(source, patch, kind)` — as "Decisions settled here": the headerless path only for UPS / BPS, only when
  the whole-file check fails and `GameId.bare(source)` matches (size and CRC); the result = `source[0 until 16] +
  patched headerless bytes`; the target CRC is checked on the headerless result.
- `PatchMatch.fill(games, readId, sourceOf, bareIdOf: (GameEntry) -> String? = { null })` — step 3: for each UPS / BPS
  patch whose `original` matches no plain game's id, compare it with `bareIdOf` of every plain game whose console is
  NES; on a match, `original` = that game's whole-file id (read through `readId` if empty).

- [ ] **Step 1: Failing tests.** `PatchTest` (a made-up NES file: `NES\x1A` header + 32 KiB built in the test):
  `aHeaderlessUpsAppliesToAHeaderedNesGame` (the result keeps the header and has the patched byte),
  `aHeaderlessBpsAppliesToAHeaderedNesGame`, `aHeaderedPatchStillAppliesAsBefore`, `headerlessMatchingIsOnlyForNesGames`
  (the same patch over a non-NES file whose bytes after 16 equal the NES body → `WRONG_GAME` — Review Focus 4),
  `fitsAcceptsBothIds`, `aTinyNesFileIsNotHeaderless` (16 bytes → `fits` only by the whole id). `PatchMatchTest`:
  `aHeaderlessUpsFindsItsNesOriginal` (`fill` with `bareIdOf` → `original` = the game's whole id; `state` is
  `Ready`), `bareIdsAreReadOnlyForNesGamesAndOnlyWhenUnmatched` (`bareIdOf` never called for GBA / Game Boy games or
  when every patch matches). `GameBytesTest`: `aHeaderlessPatchCartridgeOpensPatched` (`GameId.of` of the result
  differs from the original's; the original array unchanged).
- [ ] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: `Demo Hack.ips`, `Demo Bare.ups` and
  `Demo Bare.bps` in the games folder appear as their own cartridges, open patched, keep their own saves; "Play with a
  patch" on the demo with `Demo Bare.ups` works; the original demo's save is unchanged.
- [ ] **Step 5:** Commit `app: UPS and BPS patches made for headerless NES ROMs`.

### Task 9: Box art for NES games

**Files:** modify `BoxArtHelper.kt` (`run` stops skipping NES games; `find` for NES: its own list by the whole-file
id, then by `GameId.bare` of the game's bytes; no other list to try; the cap from "Decisions settled here"), `MainActivity.kt`
(the Find-cheats-online name lookup tries the headerless id for NES too); tests `BoxArtHelperTest`.

- [ ] **Step 0:** `curl -sI https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/Nintendo%20-%20Nintendo%20Entertainment%20System.dat`
  — note `Content-Length` against `MAX_LISTING`.
- [ ] **Step 1: Failing tests** (a made-up `.dat` text with two NES games, one listed by a header-included CRC and
  one by a headerless CRC): `nesGamesUseTheNesList` (the names and box URLs), `anNesGameIsFoundByItsHeaderlessCrc`,
  `anNesGameIsFoundByItsWholeCrc`, `theNesListIsFetchedOnlyWithAnNesGameInTheList`, `cachedListsOf140StillWork`
  (`names.tsv`, `names-gb.tsv`, `names-gbc.tsv` untouched).
- [ ] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `bash tools/dev.sh jvmtest` passes. On the emulator with box art on: the NES list downloads
  (`files/boxart/names-nes.tsv` exists); each test NES game shows its box or is recorded as none (`boxart.json`);
  "Choose box art" works on an NES cartridge.
- [ ] **Step 5:** Commit `app: box art for NES games`.

### Task 10: The words and the version

**Files:** `app/build.gradle.kts` (`versionCode = 6`, `versionName = "1.5.0"`), `AboutScreens.kt` ("An NES, Game
Boy, Game Boy Color and Game Boy Advance emulator for Android."), `README.md` (first line, the every-game list: NES
with what it lacks — rumble, tilt, a clock, colour correction —, the TV system, NES cheats and Delta skins, headerless
patches; the trademark line names the NES), `PRODUCT.md` (register, positioning, the 1.5.0 line), `PRIVACY.md`
(RetroAchievements also sees NES games' hashes; the date), `docs/RELEASE.md` (§4's description: "DreamBoy: a fast,
free NES, Game Boy, Game Boy Color and Game Boy Advance emulator for Android", topics `nes`, `nes-emulator`,
`famicom`; §5's post drafts and new "Release notes and a short post for 1.5.0"), `docs/BUILDING.md` if it lists the
cores; tests `AboutTextTest`, `UiTextTest`, the version / User-Agent tests.

- [ ] **Step 1:** Update the tests that pin the About line and the version; `bash tools/dev.sh jvmtest` — they fail.
- [ ] **Step 2:** Write the words. The release notes name the supported chips in plain words ("the common cartridge
  types: NROM, MMC1, UxROM, CNROM, MMC3, AxROM and a few homebrew boards"), the 50 Hz / 60 Hz automatic choice and
  where to change it, and that other chips get a message.
- [ ] **Step 3:** `bash tools/dev.sh jvmtest` passes; `python tools/public_scan.py` clean.
- [ ] **Step 4:** Commit `1.5.0: the words and the version`.

### Task 11: Claude's check on the phone emulator, all tests, the reviews

- [ ] **Step 1:** Back up the debug app's settings first and put them back after. `bash tools/dev.sh install`; push
  the test files ("Decisions settled here") and two homebrew NES games beside the GBA and Game Boy demos into the
  emulator's games folder. By element text, screenshots into `.impeccable/review/19b-*` — spec §10.2's list: an
  `.nes` game next to `.gb`, `.gbc` and `.gba` games in one list; opened, saved, the save surviving closing the app; a
  state saved and loaded; rewound; fast-forwarded; `Demo (Europe).nes` at 50 Hz ("Show speed" ≈ 50 fps) and the TV
  system override back to 60 Hz; upright and sideways, light and dark, font 1.3×; the NES layout in the editor; a Game
  Genie code and an imported `.cht`; achievements and a leaderboard page with the pretend server (`files/ra-fake`); a
  built-in console skin colouring an NES game; the made-up NES Delta skin; box art; a patched NES game from `Demo Hack.ips` and from `Demo Bare.ups`; Turbo A; a filter; a screenshot
  (1024 × 896 in `Pictures/DreamBoy`); `Demo Zip.zip`; the unsupported cartridge's message; a backup made and
  restored (an NES save, state, layout and TV setting come back).
- [ ] **Step 2:** impeccable finish review of the changed screens (the TV system row, the NES layout rows, the mark,
  the Skin page) → `ship`, or fix and repeat; `DESIGN.md` + `.impeccable/design.json` through the documenter if the
  design system changed (the mark list gains NES).
- [ ] **Step 3:** `ponytail-review` of the whole branch (`git diff main...HEAD`, spec §10.2: 19a's core and 19b's
  app). Fix what it finds (a core fix keeps every 19a test, fingerprint and lock unchanged).
- [ ] **Step 4:** All tests on a calm emulator (`adb shell uptime` first): `unit`, `test` (background), `jvmtest`,
  `androidtest`, `games --check`, `bench --check`. Record the counts in `docs/PROGRESS.md`.
- [ ] **Step 5:** Commit `milestone 19b: Claude's check on the emulator, the reviews`.

### Task 12: A real phone over USB

- [ ] **Step 1:** `adb devices`. **No phone connected:** write into `docs/PROGRESS.md` (Next and Notes) that the phone
  checks are still open — NES speed on phone B's small core (≥ 4×), GBA speed there unchanged, and the 1.4.0 checks
  from milestone 18 — and that §5.7's PC stand-in stands (spec §10.2); commit `milestone 19b: no phone connected, the
  phone checks stay open` and go to Task 13.
- [ ] **Step 2 (a phone connected):** `GBA_GAMES=… bash tools/dev.sh phone-bench --runs 3` with the NES scenes (games
  E / F / G and the homebrew ones): every NES scene ≥ 4 × its own frame rate (NTSC ≥ 240.4 fps, PAL ≥ 200.03 fps) on
  the small core; the GBA scenes within 3 % of the last phone B numbers in `docs/PROGRESS.md` (rerun before a miss
  counts). **Stop if an NES scene is under 4×:** tell the user the numbers and ask whether to do ARM64 work (spec §4's
  non-goal "unless goal 6 is missed") or accept them.
- [ ] **Step 3:** Ask the user before installing anything on their phone; then `bash tools/dev.sh phone-install` (the
  debug app, `com.tengen.dreamboy.debug`) and the smoke test: an NES, a GBA and a Game Boy game open and play; "Show
  speed" in each; colour correction and a filter on in a GBA game ("Show speed" no lower than with both off — the 1.4.0
  check). Record everything in `docs/PROGRESS.md`; commit `milestone 19b: the phone check`.

### Task 13: The release

- [ ] **Step 1:** `bash tools/dev.sh apk-release` (the user's key, `docs/RELEASE.md` §3); check the APK as for 1.4.0
  (§3 steps 4–5, and the public scan of the APK's files); `python tools/public_scan.py --history` says `clean`.
- [ ] **Step 2:** **Stop for the user's OK** (a push and a public release; spec §13 step 2 gave it in advance, the
  push still waits for their word): then `git checkout main && git merge --no-ff refs/heads/milestone-19`, the history
  scan again, tag `v1.5.0`, `git push origin main` and `git push origin v1.5.0`, `gh release create v1.5.0` with the
  APK and the 1.5.0 notes from `docs/RELEASE.md` §5, `gh repo edit` with §4's description and topics.
- [ ] **Step 3:** Milestone exit: `docs/PROGRESS.md` (milestone 19 done, the counts, Next = milestone 20's
  brainstorm), `CLAUDE.md` ("Key files": the current / last milestone lines, the released line), the spec's status
  line, the parent spec's §10 row 19, the release memory note; confirm no document is stale. Commit
  `milestone 19 done: DreamBoy 1.5.0` on `main`; push it on the same OK.

## Self-review notes

- Spec §6.1 → Task 1; §6.2 → Task 2; §6.3 → Tasks 1 (picture sizes, screenshots), 4 (buttons, layouts, filters and
  correction); §6.4 → Task 4; §6.5 and §5.6's app side → Task 3; §7.1 → Task 5; §7.2 → Task 6; §7.3 → Task 7; §7.4 →
  Task 8 (turbo, filters and screenshots need no NES code: checked in Task 11); §7.5 → Task 9; §8 → Tasks 10, 13;
  §10.2 → Tasks 11–13; §5.7's phone line and goal 6 → Task 12; goal 5 → every task's "nothing changes" tests and
  Task 11's full run.
- Backup (spec §10.2's last check): no code expected — saves, states, `layout.json`, the settings and game-settings
  stores keep their paths and keys; Task 11 restores one with NES data in it.
- Known break before Task 1: on-device `FingerprintTest` counts 39 entries but `tests/expected_frames.json` holds 40
  since 19a (`nes_demo`), and the test APK lacks `.nes` assets; Task 1 fixes both.
