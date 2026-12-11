# Milestone 18 — The player kit (release 1.4.0) — Implementation Plan

> **For agentic workers:** execute with superpowers:executing-plans, **one task per session** (`CLAUDE.md`: every
> task starts in its own new session, which first reads `CLAUDE.md`, `docs/PROGRESS.md`, the spec, this plan and the
> code the task touches); never subagent-driven. Steps use checkbox syntax for tracking.

**Goal:** patch files as their own games, colour correction for GBA and Game Boy Color games, LCD grid and
scanline filters, Turbo A and Turbo B, and screenshots — for all three consoles, released as DreamBoy 1.4.0.

**Architecture:** no core changes. Patches are pure Kotlin next to `RomFile` (the app reads ROMs there): the patchers
apply in memory, the game list stores what a patch cartridge is and which game it patches, and opening one hands the
patched bytes to the unchanged open path. Colour correction and filters are two new uniforms in the one fragment shader
(`video_gl.c`); the screenshot draws through that same shader offscreen, so its colours are the screen's by
construction. Turbo is two app-only key bits (like `FAST` / `REWIND`) turned into A / B presses per game frame by a
small pure-C piece on the emulation thread.

**Tech stack:** Kotlin + Compose (`app/`), C11 + OpenGL ES 3.0 (`platform/android/`), the PC unit tests
(`tests/unit/test_platform.c`), JVM tests (`app/src/test`), on-device tests (`app/src/androidTest`).

**Spec:** `docs/superpowers/specs/2026-12-09-milestone-18-player-kit-design.md` (approved by the user 2026-12-09).

## Global constraints

- Branch **`milestone-18`**, made from `main` in Task 1; merged into `main` with `--no-ff` in Task 13. Push, tag and
  release only on the user's OK.
- Test-first; one commit per task; commit messages end with the Co-Authored-By trailer. Code through the ponytail
  skill; new or changed UI through the impeccable skill, `DESIGN.md` and `PRODUCT.md`.
- **No core changes:** `core/`, `core_gb/`, `machine/`, `core_common/` untouched. Every fingerprint, state,
  `games --check` and `bench --check` result stays identical.
- **An original game file is never written.** Patched bytes live only in memory.
- **A patched game shares nothing with its original:** its id is `GameId.of(patched bytes)`, which keys its save,
  states, cheats, game settings; RetroAchievements hashes the patched ROM.
- **Public-safe:** no commercial game or patch names, no personal details in tracked files or commit messages; test
  ROMs and patches are made up by the tests themselves (bytes built in the test). `python tools/public_scan.py
  --history` says `clean` before any push.
- **No downloads, no new libraries.** PNG writing and `MediaStore` are Android's own. The colour model's constants are
  in this plan (read from ares' public source on 2026-12-09); nothing is fetched.
- A settings file or game list written by 1.3.0 reads as before and (for the list) writes back byte-identical.
- UI text: sentence case, buttons start with a verb, no "…", "&", "please", "!" (`UiTextTest`). Touch targets ≥ 48 dp.
- Build and test only through `bash tools/dev.sh …` (Git Bash); never two Gradle commands at once. Ask the user before
  restarting the phone emulator. Claude runs every check; there is **no user check** in this plan.
- After every task: `docs/PROGRESS.md` (Completed, status row 18, Next), this plan's boxes, and the stale-document
  check (`CLAUDE.md`).

## Decisions settled here (spec §13)

- **Where the patchers live:** Kotlin, `app/src/main/java/com/tengen/gbaemu/Patch.kt` (no PC tool needs them).
- **How the list stores a patch:** two new `GameEntry` fields, written to `library.json` only when set —
  `patch: PatchKind?` (JSON `"patch": "ips" | "ups" | "bps"`) and `original: String` (JSON `"original"`, the
  original game's id, 8 hex digits as `GameId`). For UPS / BPS, `original` is the patch's source CRC32 (read from its
  footer: the same number as `GameId` of the source file). For IPS it is the id of the game matched by name or picked
  by the player. A patch cartridge's original is **any plain game (patch == null) whose id equals `original`**
  (several copies merged or not: the in-folder one first, then the most recently played).
- **Pick the original game:** lists **all plain games of every console**, A–Z (IPS carries no hint; a size filter
  would hide real candidates such as expanded hacks).
- **Filling ids early** is safe: every reader of an empty `id` was checked while planning — `id` empty only ever
  means "not read yet" (pictures, box art, `idOf`); "played" is `lastPlayed > 0` everywhere (`Library.rows`,
  `continueAndRest`, `refreshLibrary`'s `unknown`). Box art (10b) already fills ids of never-opened games.
- **Box art of a patch cartridge:** its own chosen picture (`boxArt.picture(patch.id)`) if any, else its original's.
  The box-art helper skips patch cartridges (never looks them up online).
- **Colour model:** ares (ISC, "Copyright (c) 2004-2025 ares team, Near et al"), `ares/gba/ppu/color.cpp`
  `PPU::color` and `ares/gb/ppu/color.cpp` `PPU::colorGameBoyColor`, read on 2026-12-09 (master). With 5-bit channels
  `r g b` (0–31) of a BGR555 pixel:
  - **GBA:** `lr = (r/31)^4`, `lg = (g/31)^4`, `lb = (b/31)^4`;
    `R = ((240·lr + 50·lg + 0·lb) / 255)^(1/2.2) · K`, `G = ((10·lr + 230·lg + 30·lb) / 255)^(1/2.2) · K`,
    `B = ((50·lr + 10·lg + 220·lb) / 255)^(1/2.2) · K`, `K = 59683 / 65535` (ares' integer `0xffff * 255 / 280`
    over 16 bits); clamp to 0–1.
  - **Game Boy Color:** `R = min(960, 26r + 4g + 2b) / 1023`, `G = min(960, 24g + 8b) / 1023`,
    `B = min(960, 6r + 4g + 22b) / 1023` (no gamma).
  - Grey Game Boy games: none. Off: today's `(c << 3 | c >> 2) / 255` exactly.
  - Credit: a row in `third_party/README.md` "Data taken from other projects", the ISC text with ares' copyright line
    as `third_party/ares-LICENSE.txt` (the standard ISC wording, written by hand — no download), copied into the app's
    licences like SameBoy's, and a `Licences.SHIPPED` row "Colour correction from ares (ares team, Near et al)", ISC.
- **Filters' look:** a game pixel is a *cell* of `cell = picture size in screen pixels / frame size` (per axis,
  `u_cell`). **LCD grid:** the first screen pixel row and column of each cell × `0.75`. **Scanlines:** the lower half
  of each cell (`fract(s.y) >= 0.5`) × `0.70`. Both fade by `fade = clamp((min(cell.x, cell.y) - 2.0) / 2.0, 0, 1)`
  — nothing at ≤ 2 screen pixels per game pixel, full at ≥ 4 — so no moiré. Correction first, then the filter.
- **Turbo speed:** on the **Touch buttons** page, in a "Turbo" group with the Turbo buttons switch (it also sets the
  keyboard and controller turbo; the row's help says so). Stored as frames on (= frames off): `3` / `2` / `1` shown
  "10 a second" / "15 a second" / "30 a second"; default `2`. (Task 12: shown as "10" / "15" / "30", the help line
  saying "Presses a second while held" — the longer words clipped at font 1.3×.)
- **Turbo phase:** Turbo A and Turbo B share one counter that starts at "pressed" on the first frame any turbo bit is
  held and restarts each time no turbo bit is held.
- **Screenshot:** drawn by the real shader offscreen (`gl_readback`) at frame × 4, sharp, colour correction as set,
  no filter; PNG through `MediaStore` to `Pictures/DreamBoy`; file name `<game name> <yyyy-MM-dd HH-mm-ss>.png`, with
  `\ / : * ? " < > |` and control characters replaced by `_`, the name cut to 100 characters.

## Review focus

1. **A 1.3.0 game list** (no `patch` / `original` fields) is read and written back byte-identical, and a list holding a
   patch cartridge round-trips → Task 2 ✅ (`aListFrom130ReadsAndWritesUnchanged`, `aPatchCartridgeRoundTrips`).
2. **A hostile or broken patch:** a UPS / BPS header claiming a 4 GiB target, an IPS record at the end of its reach (under 32 MiB), a BPS copy
   reaching outside source or target, a varint that never ends — refused with a reason, no huge allocation, no crash →
   Task 1 ✅ (`aHugeTargetIsRefusedBeforeAllocating`, `ipsCannotPassTheCap`, `bpsCopyOutsideIsRefused`,
   `anEndlessNumberIsRefused`).
3. **A 1.3.0 settings file:** colour correction on, filter None, turbo speed 15, turbo touch buttons off, Turbo keys
   unbound and every old binding unchanged → Tasks 6, 8 ✅ (`aSettingsFileFrom130GetsTheNewDefaults`,
   `oldBindingsStayAndTurboIsUnbound`).
4. **Grey Game Boy games and correction:** a grey game is never corrected, also when the setting is on, and a Game Boy
   game that runs as Game Boy Color is corrected as one → Task 6 (`colourModeFollowsTheConsole`).
5. **A game name with characters a file name can't hold** ("A/B: C?") gives a valid screenshot name → Task 10
   ✅ (`aScreenshotNameIsCleaned`).

---

### Task 1: The patchers

**Files:** create `app/src/main/java/com/tengen/gbaemu/Patch.kt`, `app/src/test/java/com/tengen/gbaemu/PatchTest.kt`.

**Produces:**
- `enum class PatchKind(val ending: String) { IPS(".ips"), UPS(".ups"), BPS(".bps") }` with
  `companion fun ofName(fileName: String): PatchKind?` (ending, any case).
- `object Patch`:
  - `class Refused(val reason: Reason) : Exception(reason.name)`;
    `enum class Reason { DAMAGED, WRONG_GAME, TOO_BIG }` (the words are Task 4's).
  - `fun sourceId(patch: ByteArray, kind: PatchKind): String?` — UPS / BPS: the footer's source CRC32 as `"%08x"`
    (after checking the magic and the patch's own CRC; `Refused(DAMAGED)` if either fails); IPS: `null`.
  - `fun apply(source: ByteArray, patch: ByteArray, kind: PatchKind): ByteArray` — a new array; `source` is never
    changed. Throws `Refused`.
- Rules: IPS — `PATCH`, records (3-byte big-endian offset, 2-byte size, data; size 0 = 2-byte count + 1 byte, RLE),
  `EOF`, then an optional 3-byte truncate size; the result grows as records need. UPS — `UPS1`, varint source and
  target size, then (varint skip, XOR bytes up to and including a `0x00`) until 12 bytes before the end; target =
  source resized to target size (zero-filled), XORed. BPS — `BPS1`, varint source size, target size, metadata size,
  metadata, then actions until 12 bytes before the end: `data = varint`, `length = (data >> 2) + 1`, `data & 3` =
  0 source read, 1 target read, 2 source copy, 3 target copy (copies: varint offset, `sign = v & 1`,
  `delta = v >> 1`, a relative offset kept per kind; target copy byte by byte, so it may overlap). Varint (both):
  `x = read; value += (x & 0x7F) * shift; if x & 0x80 stop; shift <<= 7; value += shift`. UPS / BPS footer: source
  CRC32, target CRC32, patch CRC32 (of every byte before it), little-endian. Order of checks: magic and patch CRC →
  source size and source CRC (`WRONG_GAME`) → sizes against `RomFile.MAX_SIZE` before allocating (`TOO_BIG`) →
  apply → target CRC (`DAMAGED`). Any read past the end, a varint over 5 bytes, or a copy outside its array →
  `DAMAGED`. IPS can't pass `MAX_SIZE` (its farthest write ends at `0xFFFFFF + 0xFFFF`, about 16 MiB; found in
  Task 1), so `TOO_BIG` is UPS / BPS only. The result empty → `DAMAGED`.

- [x] **Step 0:** `git checkout main && git checkout -b milestone-18`.
- [x] **Step 1:** Failing tests in `PatchTest` (helpers in the test build patches by hand: `ips(vararg records)`,
  `varint(n)`, `ups(source, target)` (XOR runs + footer), `bps(source, target, actions)` (each action kind encoded
  by hand + footer), `crc(bytes)` via `java.util.zip.CRC32`):
  `kindsAreToldByTheEndingInAnyCase` (`"A.IPS"` → IPS, `"a.bps"` → BPS, `"a.gba"` → null);
  `ipsPlainRecords`, `ipsRleRecord`, `ipsTruncates` (truncate size shorter than the source), `ipsGrowsTheFile`
  (a record past the end), `ipsWithoutMagicIsDamaged`, `ipsCannotPassTheCap` (was `ipsPastTheCapIsRefused`: an RLE
  record at offset `0xFFFFFF`, size `0xFFFF` gives a result of `0xFFFFFF + 0xFFFF` bytes, under `MAX_SIZE`);
  `upsXorsAndResizes` (target longer and shorter than source), `upsSourceIdIsTheFootersCrc`,
  `upsWrongSourceIsRefused` (`WRONG_GAME`), `upsBadPatchCrcIsDamaged`, `upsBadTargetCrcIsDamaged`;
  `bpsEveryActionKind` (one patch using source read, target read, source copy back and forward, target copy that
  overlaps itself), `bpsWrongSourceIsRefused`, `bpsBadPatchCrcIsDamaged`, `bpsBadTargetCrcIsDamaged`,
  `bpsCopyOutsideIsRefused`; `aHugeTargetIsRefusedBeforeAllocating` (UPS and BPS headers with target size
  `0xFFFFFFFF`, a valid footer → `TOO_BIG`), `anEndlessNumberIsRefused` (`0x00` bytes forever → `DAMAGED`);
  `theSourceIsNeverChanged` (a copy of the source equals it after each kind's `apply`).
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — the new tests fail (do not compile).
- [x] **Step 3:** Implement `Patch.kt` as above.
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes.
- [x] **Step 5:** Commit `app: IPS, UPS and BPS patchers`.

### Task 2: Patches in the games folder and the game list

**Files:** modify `RomFile.kt`, `FolderScan.kt`, `Library.kt`; create `PatchMatch.kt`; tests `RomFileTest.kt`,
`LibraryTest.kt`, create `PatchMatchTest.kt`.

**Consumes:** `PatchKind` (Task 1).
**Produces:**
- `RomFile`: `PATCH_ENDINGS = PatchKind.entries.map { it.ending }`; `fun readPatch(input: InputStream): Named` —
  a plain patch file, or the first patch file in a zip (`zipName` = its name), capped at `MAX_SIZE`
  (`NotAGame("no patch file inside this zip")` otherwise); `fun zipFirstName(input): String?` = the first entry that
  is a game **or** a patch file (replaces `zipGameName` for the scan; `zipGameName` stays for opening games).
- `FoundGame(..., val patch: PatchKind? = null)`; `FolderScan` lists `.ips` / `.ups` / `.bps` files and zips whose
  first game-or-patch entry is a patch (`patch` set, `console` null).
- `Library`: `isGameFile` takes patch endings too; `nameOf` strips them; `GameEntry(..., val patch: PatchKind? = null,
  val original: String = "")`; JSON writes `"patch"` and `"original"` only when set (after `"console"`), reads them;
  `merge` carries `patch` from the found file and keeps the known `original`.
- `object PatchMatch` (pure):
  - `sealed interface State { data class Ready(val original: GameEntry); object PickOriginal; object Missing }`
  - `fun state(patch: GameEntry, games: List<GameEntry>): State` — `original` set: `Ready(first plain game with that
    id, in-folder first, then latest played)` or `Missing`; empty: `PickOriginal` for IPS, `Missing` for UPS / BPS
    (a patch whose footer could not be read).
  - `fun ipsCandidates(patch: GameEntry, games: List<GameEntry>): List<GameEntry>` — plain games whose `name` equals
    the patch's, ignoring case.
  - `fun needsIds(games: List<GameEntry>): Boolean` — a UPS / BPS patch with `original` set matches no plain game's
    id **and** some plain game's id is empty.
  - `fun choices(games: List<GameEntry>): List<GameEntry>` — the plain games, A–Z (the pick list).
  - `fun fill(games: List<GameEntry>, readId: (GameEntry) -> String?, sourceOf: (GameEntry) -> String?):
    List<GameEntry>` — the scan's pass after the merge: (1) each patch cartridge with `original` empty — UPS / BPS:
    `sourceOf(it)` (`Patch.sourceId` of its file; null leaves it empty); IPS: the one `ipsCandidates` game's id
    (`readId` if empty, and that game's id is kept too); (2) then, if `needsIds`, every plain game with an empty id
    gets `readId(it)` once. Returns the new list (games that could not be read stay as they were).

- [x] **Step 1:** Failing tests. `RomFileTest`: `readsAPatchFromAZip`, `aZipsFirstGameOrPatchDecides` (zip with
  `b.ips` then `a.gba` → `"b.ips"`; the other order → `"a.gba"`). `LibraryTest`: `patchFilesAreListedAndNamed`
  (`isGameFile("x.UPS")`, `nameOf("Some Hack.bps") == "Some Hack"`), `aPatchCartridgeRoundTrips`,
  `aListFrom130ReadsAndWritesUnchanged` (a JSON string as 1.3.0 writes it → `toJson` gives the same string),
  `mergeKeepsAPatchsOriginal`, `aRemovedPatchFileLeavesTheList`. `PatchMatchTest`:
  `upsFindsItsOriginalById` (also among two copies with the same id: the in-folder one),
  `ipsMatchesByNameOnlyWhenOneGameFits` (zero, one, two candidates; a zipped game's name counts),
  `anAnsweredIpsIsRemembered` (`original` set → `Ready`), `aMissingOriginalIsShownAsMissing`,
  `upsFindsItsOriginalAmongGamesNeverOpened` (`fill` reads the plain games' ids only when a UPS is unmatched; then
  `state` is `Ready`), `fillReadsNothingWhenAllIsKnown` (`readId` never called), `fillMatchesAnIpsByName`,
  `idsAreNeededOnlyForAnUnmatchedUpsOrBps`, `patchesAreNeverOriginals` (a patch cartridge whose `id` equals another
  patch's `original` is not its original; `choices` leaves patches out).
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 3:** Implement.
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes.
- [x] **Step 5:** Commit `app: patch files are listed as their own cartridges`.

### Task 3: Opening a patched game

**Files:** create `GameBytes.kt`; modify `MainActivity.kt` (`open`, `readGame` callers, `idOf`, `boxOf`,
`boxChosen`, `startBoxArt`, `refreshLibrary`); tests create `GameBytesTest.kt`.

**Consumes:** Tasks 1–2.
**Produces:**
- `object GameBytes` (pure; the opener is passed in): `class Read(val bytes: ByteArray, val nameHint: String?)`;
  `fun read(entry: GameEntry, games: List<GameEntry>, open: (uri: String) -> InputStream?): Read` — a plain game:
  `RomFile.readNamed` (as today). A patch cartridge: the patch through `RomFile.readPatch`, the original from
  `PatchMatch.state` (`Ready` only, else `throw NoOriginal(state)`), `Patch.apply`; `nameHint` = the original's file
  name hint (its zip inner name, or `"x" + ending of its console` from `GameEntry.console`) so `Console.of(patched,
  nameHint)` falls back as for the original. Throws `RomFile.NotAGame`, `Patch.Refused`, `NoOriginal`.
- `MainActivity`: every place that reads a list entry's bytes goes through `GameBytes.read` (opening, `idOf`,
  `boxChosen`, `refreshLibrary`'s `unknown`); `open` takes the console from `Console.of(bytes, nameHint)` and refuses a
  null console with `NOT_A_GAME`; `Patch.Refused` and `NoOriginal` reach the UI as a state Task 4 turns into words
  (until then the reason's name as the message). `startBoxArt` passes only plain games; `boxOf(g)` for a patch =
  its own picture, else its original's.
- `refreshLibrary`'s background pass calls `PatchMatch.fill` after the merge (`readId` = `GameBytes.read` +
  `GameId.of`, `sourceOf` = `RomFile.readPatch` + `Patch.sourceId`, both catching errors as null); the result
  replaces the list and is saved as today's ids are. (`library` gains `fun replace(games: List<GameEntry>)` if no
  existing call fits.)

- [x] **Step 1:** Failing tests in `GameBytesTest` (a made-up 32 KiB Game Boy ROM with a valid header built in the
  test, and an in-memory opener): `aPlainGameIsReadAsBefore`; `aPatchCartridgeOpensPatched` (an IPS that changes one
  byte at `0x7FF0` → the patched bytes; `GameId.of` differs from the original's); `theOriginalIsUntouched` (the
  opener's array equals its copy after); `aPatchedGameHasItsOwnId` (the save file name `<id>.sav` differs from the
  original's); `aZippedOriginalWorks`; `withoutItsOriginalItSaysWhy` (`NoOriginal(Missing)` and
  `NoOriginal(PickOriginal)`); `aWrongUpsIsRefused` (`Patch.Refused(WRONG_GAME)`).
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — they fail.
- [x] **Step 3:** Implement `GameBytes`, then the `MainActivity` changes listed above.
- [x] **Step 4:** `bash tools/dev.sh jvmtest` passes; `bash tools/dev.sh androidtest` passes (nothing on-device
  changed meaning; `LibraryDeviceTest` included).
- [x] **Step 5:** Commit `app: a patch cartridge opens its original with the patch applied`.

  *Done 2026-12-09 (as built):* `GameBytes.Read.nameHint` is never null — the zip's inner name, else
  `"x." + (entry.console ?: GBA)` — so a game nothing is known about is still tried as a GBA game, as before; `open`'s
  null-console branch (`NOT_A_GAME`) stays as a guard. `refreshLibrary` runs `PatchMatch.fill` in a second background
  pass (`fillPatches`) started after the merge on the UI thread (only when the list holds a patch cartridge), and
  writes back only ids and originals that are still empty, by key — no `library.replace` was needed. Until Task 4,
  `open` shows `Patch.Refused`'s reason name or `NoOriginal`'s state name (`PickOriginal` / `Missing`) as the message.

### Task 4: The patch screens

**Files:** modify `Screens.kt` (the cartridge's grip line, `GameHoldMenu`, new dialogs), `MainActivity.kt` (the
pickers and their results; new messages as constants beside `NOT_A_GAME` in `Console.kt`); tests
`ScreensTest.kt`, `UiTextTest.kt`. Through the impeccable skill (`DESIGN.md`: the Game Cartridge's grip strip, the
game sheet's `ActionSheet`, standard dialogs on the cart colour; no new kind of component).

**Consumes:** Tasks 1–3.
**Produces (wording final through impeccable; these are the drafts):**
- A patch cartridge's grip line names its kind after the console mark (`gripLine(console, played, outside, patch)`:
  "GBA · IPS patch · Today"; before the first opening, without the console). Its state shows instead of the day when it
  is not `Ready`: "Pick the original game" / "Original game missing".
- Tapping a `PickOriginal` cartridge: a list dialog "Which game is this patch for?" with `PatchMatch.choices`; the pick's
  id (read if empty) becomes `original`, saved; then it opens.
- Tapping a `Missing` cartridge: a dialog "The original game is missing" — "Pick from the list" (the same list) and
  "Pick a file" (Android's picker; the file is added as an outside game as "Open a game" does, then used); a UPS / BPS
  pick whose id is not `original` → "This patch is for another version of the game."
- The game sheet of a plain game: "Play with a patch" (below Start fresh) → Android's file picker (any type) → a patch
  by its display name's ending (else "That file isn't a patch."); UPS / BPS checked against this game's id
  (`WRONG_GAME` words above); then an outside cartridge `GameEntry(key, uri, nameOf(name), outside = true, patch,
  original = game id)` is added (or the existing row with that key updated) and opened. Not on a patch cartridge's
  sheet.
- `Patch.Reason` words: `DAMAGED` "This patch file is damaged.", `WRONG_GAME` as above, `TOO_BIG` "The patched game
  would be over 32 MB." A patched result `Console.of` can't place: `NOT_A_GAME`.

- [x] **Step 1:** Failing on-device tests in `ScreensTest`: `aPatchCartridgeSaysItIsAPatch` (node "IPS patch");
  `aCartridgeWithoutItsOriginalSaysSo` (both states' texts); `thePickListHoldsOnlyPlainGames`;
  `aPlainGamesSheetOffersPlayWithAPatch` and `aPatchsSheetDoesNot`. `UiTextTest`: the new strings pass.
- [x] **Step 2:** Implement with impeccable. `bash tools/dev.sh jvmtest`, `bash tools/dev.sh androidtest` pass.
- [x] **Step 3:** Look on the phone emulator, light and dark, upright: a made-up IPS and BPS in a test folder
  (built by a small script in the scratchpad from `tests/own_roms/gb_demo.gb`; never committed) — listed, the pick
  list, a missing original, "Play with a patch", each refusal message. Screenshots in `.impeccable/review/18-*`.
- [x] **Step 4:** Commit `app: patch cartridges in the list, picking the original, Play with a patch`.

  *Done 2026-12-09 (as built):* **one dialog for both states** — `PickOriginalDialog(missing, choices, onPick,
  onPickFile, onCancel)`: the title says "Which game is this patch for?" (IPS not matched) or "The original game is
  missing", one soft-ink line, the plain games A–Z (name and console mark), then "Pick a file" and Cancel — so a missing
  original is picked in one step instead of two (the drafts' "Pick from the list" / "Pick a file" dialog in front of the
  list is gone). The words are in `Console.kt`: `NOT_A_PATCH`, `patchRefusedText(reason)`; `open` shows them, and a
  `NoOriginal` opens the dialog. A pick (list or file) is checked against a UPS / BPS patch's source id — its
  `original`, else read from its footer — before it is saved, so a wrong pick changes nothing. "Open a game" given a
  patch file makes it an outside patch cartridge (`pickedEntry` sets `patch` by the name's ending), which then asks for
  its original. A grid cartridge's grip line may take **two lines for a patch cartridge** (one line cut "Original game
  missing"); the rows stay level. Found on the emulator and fixed: after a tap that did not open a game (a dialog, a
  refusal), the cartridge stayed pushed in and dark — `insertMotion`'s way back was cancelled when `inserting` cleared;
  it now runs as its own step.

### Task 5: Colour correction and screen filters in the shader

**Files:** modify `platform/android/video_gl.c/.h`, `fit_rect.h/.c` (`picture_look_t`), `render_thread.c/.h`,
`gl_readback.c/.h`, `jni_bridge.c`, `NativeBridge.kt`; tests `tests/unit/test_platform.c`,
`app/src/androidTest/.../PictureTest.kt`.

**Produces:**
- `#define VIDEO_COLOUR_NONE 0`, `VIDEO_COLOUR_GBA 1`, `VIDEO_COLOUR_GBC 2`; `VIDEO_FILTER_NONE 0`,
  `VIDEO_FILTER_GRID 1`, `VIDEO_FILTER_SCANLINES 2` (in `video_gl.h`).
- `void video_gl_draw(video_gl_t *v, int width, int height, int fit_mode, bool smooth, uint32_t background, int colour,
  int filter)`; uniforms `u_colour`, `u_filter`, `u_cell` (vec2, from the fit rectangle); the shader implements the
  model and filters exactly as in "Decisions settled here" (correction on the unpacked texel before smoothing mixes,
  then the filter on the mixed colour). With `colour = 0` and `filter = 0` the output is bit-identical to today's.
- `picture_look_t` gains `int colour, filter` (a change redraws a paused picture).
- `void render_set_picture(render_thread_t *r, int fit_mode, bool smooth, int colour, int filter)`.
- `gl_readback(..., uint32_t background, int colour, int filter, uint32_t *out)`.
- JNI / `NativeBridge`: `setPicture(fitMode: Int, smooth: Boolean, colour: Int, filter: Int)`;
  `debugDrawFrameLook(pixels, width, height, fitMode, smooth, background, colour, filter): IntArray?` (the existing
  `debugDrawFrame*` call it with 0, 0); constants `COLOUR_NONE/GBA/GBC`, `FILTER_NONE/GRID/SCANLINES`.

- [x] **Step 1:** Failing tests. PC: `picture_is_drawn_again_when_colour_or_filter_changes`. On-device in
  `PictureTest` (a Kotlin reference of the two formulas lives in the test; compare within ±2 per channel):
  `withBothOffTheOutputIsAsBefore` (all 32768 colours in one 240 × 160 frame at 1×: every pixel equals today's
  `(c << 3) | (c >> 2)`); `gbaCorrectionFollowsTheModel` and `gbcCorrectionFollowsTheModel` (all 32768 colours at 1×
  against the reference); `lcdGridDarkensTheFirstRowAndColumnOfEachCell` (a flat `0x4210` frame, 960 × 640 surface,
  whole-number size: pixel (0,0) of a cell = `round(132 × 0.75)`, (1,1) = 132; a Game Boy frame at 640 × 576 too);
  `scanlinesDarkenTheLowerHalfOfEachRow` (rows 2–3 of a 4-pixel cell × 0.70, rows 0–1 unchanged);
  `filtersFadeOutWhenPixelsAreSmall` (a 480 × 320 surface: output equals filter none);
  `correctionComesBeforeTheFilter` (GBA + grid at (0,0) = corrected × 0.75).
- [x] **Step 2:** `bash tools/dev.sh unit picture`, `bash tools/dev.sh androidtest` — the new ones fail.
- [x] **Step 3:** Implement. Kotlin callers of `setPicture` pass `COLOUR_NONE, FILTER_NONE` until Task 6.
- [x] **Step 4:** `bash tools/dev.sh unit`, `test`, `androidtest` pass; `FingerprintTest` unchanged.
- [x] **Step 5:** Commit `android: colour correction and screen filters in the picture shader`.

### Task 6: The picture settings

**Files:** modify `Settings.kt`, `SettingsScreens.kt` (Picture page), `MainActivity.kt` (`applySettings`, game start
and stop), `Licences.kt`, `app/build.gradle.kts` (the licence copy), `third_party/README.md`; create
`third_party/ares-LICENSE.txt` (copied into the app as `licences/ares-isc.txt`); tests `SettingsTest.kt`,
`LicencesTest.kt`, `ScreensTest.kt`,
`UiTextTest.kt`. Through impeccable (rows in the existing Picture group).

**Consumes:** Task 5.
**Produces:**
- `Settings.colourFix: Boolean = true` (key `colour_fix`), `Settings.filter: Int = FILTER_NONE` (key `screen_filter`,
  valid 0..2), `FILTER_NAMES = listOf("None", "LCD grid", "Scanlines")`.
- `fun colourMode(on: Boolean, console: Console?): Int` (in `Settings.kt`'s companion): GBA → `COLOUR_GBA`, GBC →
  `COLOUR_GBC`, GB or null or off → `COLOUR_NONE`. `applySettings` sends `setPicture(size, smooth,
  colourMode(colourFix, playing console), filter)`; it is sent again when a game starts (the console from
  `NativeBridge.console()`).
- Picture page: a switch "Colour correction" (help: "Colours as the GBA and Game Boy Color screens showed them.
  Grey Game Boy games are not changed.") and a choice "Screen filter" (help: "A faint grid between pixels, or lines
  like a TV. Shows best with large pixels."). The main page's Picture summary adds the filter when it is not None.
- The credit as in "Decisions settled here".

- [x] **Step 1:** Failing tests. `SettingsTest`: `colourAndFilterRoundTrip`, `aSettingsFileFrom130GetsTheNewDefaults`
  (an empty store → `colourFix` true, `filter` 0; `screen_filter = 7` → 0); `colourModeFollowsTheConsole` (GBA 1,
  GBC 2, GB 0, null 0, off 0). `LicencesTest`: `aresIsCredited` (a row with asset `licences/ares-isc.txt`). `ScreensTest`:
  `thePicturePageHasColourAndFilter` (switch on by default; picking Scanlines calls `onChange` with `filter = 2`).
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — they fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. Look at a GBA, a grey Game Boy and a Game Boy Color
  game (own test ROMs) with correction on and off and each filter, upright and sideways, sharp and smooth, fit and
  whole steps (screenshots `.impeccable/review/18-*`).
- [x] **Step 5:** Commit `app: colour correction (on by default) and the screen filter in Settings → Picture`.

### Task 7: Turbo on the emulation thread

**Files:** create `platform/android/turbo.c/.h`; modify `emu_thread.c/.h`, `jni_bridge.c`, `NativeBridge.kt`,
`KeyMap.kt` (the bits only), `MainActivity.kt` (`sendKeys`'s mask), `tests/unit/CMakeLists.txt`; tests
`tests/unit/test_platform.c`, `app/src/androidTest/.../KeyTest.kt`.

**Produces:**
- `KeyMap.TURBO_A = 1 shl 12`, `KeyMap.TURBO_B = 1 shl 13`; `sendKeys` sends `all and (GBA_BUTTONS or TURBO_A or
  TURBO_B)`.
- `turbo.h`: `#define TURBO_A_BIT (1u << 12)`, `TURBO_B_BIT (1u << 13)`; `typedef struct { int frames; unsigned count;
  } turbo_t;` `void turbo_init(turbo_t *t, int frames)` (frames 1–3, else 2); `uint16_t turbo_apply(turbo_t *t,
  unsigned keys)` — returns `keys & 0x3FF` plus A while Turbo A is held and `(count / frames) % 2 == 0`, B likewise;
  `count` advances once per call while a turbo bit is held and is 0 otherwise; plain A held keeps A.
- `emu_thread.c`: `play_frame` takes the latch's keys, `turbo_apply`, then `keys_seen` and `machine_set_keys` (so the
  repeat is per game frame, also at fast-forward). `void emu_set_turbo(emu_t *e, int frames)` (atomic; the emulation
  thread re-inits on change). JNI `setTurbo(frames: Int)`. Hardcore does not limit it.

- [x] **Step 1:** Failing PC tests: `turbo_pattern_for_each_speed` (frames 1, 2, 3: Turbo A held 12 calls → A on
  `1,0,1,0…` / `1,1,0,0…` / `1,1,1,0,0,0…`); `turbo_with_plain_a_held_keeps_a`; `turbo_restarts_with_each_press`
  (release one call, press again → on); `turbo_b_and_both`; `turbo_bits_never_reach_the_game` (bits 12–13 cleared;
  bits 10–11 too). On-device `KeyTest.turboAReachesTheGameAsA` (`setKeys(TURBO_A)`, a few frames:
  `debugKeysSeen() and KeyMap.A != 0`, `and TURBO_A == 0`).
- [x] **Step 2:** `bash tools/dev.sh unit turbo` — fail.
- [x] **Step 3:** Implement.
- [x] **Step 4:** `bash tools/dev.sh unit`, `test`, `androidtest` pass.
- [x] **Step 5:** Commit `android: Turbo A and Turbo B repeat per game frame`.

### Task 8: Turbo keys and the turbo settings

**Files:** modify `KeyMap.kt` (bindings), `KeyBindings.kt`, `Settings.kt`, `SettingsScreens.kt` (Touch buttons page
"Turbo" group; the key table rows), `MainActivity.kt` (`applySettings` → `setTurbo`); tests `KeyMapTest.kt`,
`KeyBindingsTest.kt`, `SettingsTest.kt`, `ScreensTest.kt`, `UiTextTest.kt`. Through impeccable.

**Consumes:** Task 7.
**Produces:**
- `KeyMap.bindings` gains `Binding(TURBO_A, "Turbo A", emptyMap(), emptyMap())` and `Turbo B` (after B). A binding
  with no default key: `KeyMap.keyboard` / `gamepad` defaults and `KeyBindings.default` give `NONE` (no `first()` on
  an empty map). The key table shows them like any row.
- `Settings.turboFrames: Int = 2` (key `turbo_frames`, valid 1..3), `Settings.touchTurbo: Boolean = false` (key
  `touch_turbo`), `TURBO_NAMES` for frames 3, 2, 1 = "10 a second", "15 a second", "30 a second".
- Touch buttons page, a group "Turbo" (built without a heading: `DESIGN.md`'s groups carry none; its rows name it): switch "Turbo buttons" (help: "Adds Turbo A and Turbo B to the built-in
  touch layouts. Not on imported skins.") and choice "Turbo speed" (help: "Presses a second while held, also for
  Turbo keys on a keyboard or controller."). Task 9 makes the switch draw the buttons.

- [x] **Step 1:** Failing tests. `KeyBindingsTest`: `oldBindingsStayAndTurboIsUnbound` (a store from 1.3.0 → every old
  key as before, Turbo A / B `NONE`), `turboCanBeBoundAndTakesTheKeyFromAnother`. `KeyMapTest`:
  `aBoundTurboKeyGivesItsBit`. `SettingsTest`: `turboSettingsRoundTripWithDefaults` (empty store → 2, false;
  `turbo_frames = 9` → 2). `ScreensTest`: `theTouchPageHasTheTurboGroup`, `theKeyTableListsTurboAAndB`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: bind Turbo A to a keyboard key,
  hold it in a game, see the repeat (the app's debug key log or the game).
- [x] **Step 5:** Commit `app: Turbo A and Turbo B keys and the turbo settings`.

### Task 9: Turbo touch buttons

**Files:** modify `TouchLayout.kt`, `TouchControlsView.kt`, `LayoutEditor.kt`, `MainActivity.kt` (passing
`settings.touchTurbo`); tests `TouchLayoutTest.kt`, `LayoutStoreTest.kt`, on-device `TouchTest.kt`. Through
impeccable (the mark that tells them apart).

**Consumes:** Tasks 7–8.
**Produces:**
- `LayoutItem.TURBO_A("turbo_a", "Turbo A")`, `TURBO_B("turbo_b", "Turbo B")`; `TouchLayout(..., turbo: Boolean =
  false)` — when true they are in `shown` / `items` (both consoles), round, radius `0.7 ×` A's, default centres: Turbo A
  above A and Turbo B above B, upright and sideways, each inside the screen and overlapping no other default box (move
  them if a test screen says otherwise); `with(...)` carries `turbo`. Bits `KeyMap.TURBO_A` / `TURBO_B`.
- `TouchControlsView` draws them in the skin's A / B colours with the letter and a mark (impeccable picks it: e.g. a
  second ring), pressed state as A and B. Delta skins: unchanged (no turbo).
- Layout edits for the two items are stored like any item (`LayoutStore` already keys by id).

- [x] **Step 1:** Failing tests in `TouchLayoutTest`: `turboButtonsOnlyWhenSwitchedOn`;
  `turboButtonsSitNearAAndBAndOverlapNothing` (upright 1080 × 2400 @ 2.625 and 720 × 1280 @ 2.0, sideways 2400 ×
  1080 @ 2.625; GBA and GB; each turbo centre within `2.5 ×` A's radius of A's (B's) centre, no box overlap);
  `aTurboButtonPressesItsBit`; `turboItemsCanBeEdited`. `LayoutStoreTest`: `turboEditsRoundTrip`. On-device
  `TouchTest.turboButtonsAreDrawnAndPressTurbo`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest` — fail.
- [x] **Step 3:** Implement with impeccable.
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: switch on, play with Turbo A held
  upright and sideways in a GBA and a Game Boy game; move and size them in the layout editor; screenshots
  `.impeccable/review/18-*`.
- [x] **Step 5:** Commit `app: Turbo A and Turbo B touch buttons`.

### Task 10: Screenshots

**Files:** create `Screenshots.kt`; modify `jni_bridge.c`, `NativeBridge.kt`, `Screens.kt` (`menuRows`),
`MainActivity.kt`, `AndroidManifest.xml` (`WRITE_EXTERNAL_STORAGE` with `android:maxSdkVersion="28"`); tests create
`ScreenshotsTest.kt` (JVM), on-device `ScreenshotDeviceTest.kt`, `ScreensTest.kt`, `UiTextTest.kt`.

**Consumes:** Task 5 (`gl_readback` with colour), Task 6 (`colourMode`).
**Produces:**
- JNI `screenshot(pixels: ShortArray, colour: Int): IntArray?` — `gl_readback` of the frame at 4× its size, sharp,
  stretch, black, the given colour mode, `VIDEO_FILTER_NONE`; ARGB pixels, top row first (converted from the
  readback's RGBA in C).
- `object Screenshots`: `fun fileName(game: String, now: Long): String` (the rule in "Decisions settled here";
  local time); `fun save(context, game: String, argb: IntArray, width: Int, height: Int): Boolean` — PNG; API 29+:
  `MediaStore.Images.Media` insert with `RELATIVE_PATH = "Pictures/DreamBoy"` and `IS_PENDING` 1 → write → 0;
  API 26–28: the file in `Environment.getExternalStoragePublicDirectory(DIRECTORY_PICTURES)/DreamBoy` and a
  `MediaScannerConnection.scanFile`.
- Pause menu row **Screenshot** (camera icon) after Load state, every game, hardcore too. Tap: on API 26–28 without
  the permission, ask once (`RequestPermission`); refused → "Can't save screenshots without storage permission.";
  else `frameBgr555` → `screenshot` → save on a background thread → a short note "Screenshot saved to
  Pictures/DreamBoy" (or "Couldn't save the screenshot."). The menu stays open.

- [x] **Step 1:** Failing tests. `ScreenshotsTest`: `aScreenshotNameIsCleaned` (`"A/B: C?"` at a fixed time →
  `"A_B_ C_ 2026-12-09 14-03-22.png"`), `aLongNameIsCut`. On-device `ScreenshotDeviceTest`:
  `aScreenshotIsTheFrameTimesFourWithItsCorrection` (a made-up GBA frame: 960 × 640; pixel (4x+i, 4y+j) equals
  `debugDrawFrameLook` at 1× with `COLOUR_GBA` at (x, y), for all i, j in 0..3; a Game Boy frame → 640 × 576),
  `aScreenshotLandsInPicturesDreamBoy` (save, then query `MediaStore` by display name: found, relative path
  `Pictures/DreamBoy/`, decodes to 960 × 640; the test deletes it after). `ScreensTest`:
  `thePauseMenuHasScreenshot`.
- [x] **Step 2:** `bash tools/dev.sh jvmtest`, `androidtest` — fail.
- [x] **Step 3:** Implement with impeccable (the row and the note).
- [x] **Step 4:** `bash tools/dev.sh jvmtest`, `androidtest` pass. On the emulator: a screenshot from a GBA and a
  Game Boy Color game shows in the Photos / Files app under Pictures/DreamBoy.
- [x] **Step 5:** Commit `app: Screenshot in the pause menu, saved to Pictures/DreamBoy`.

### Task 11: The words and the version

**Files:** `app/build.gradle.kts` (`versionCode = 5`, `versionName = "1.4.0"`), `README.md`, `PRODUCT.md`,
`DESIGN.md` (only if a component changed: the turbo button's mark, the patch line), `docs/RELEASE.md` (§5: 1.4.0
release notes and the post drafts), `PRIVACY.md` only if it is tied to the version.

- [x] **Step 1:** README's every-game list gains patches (`.ips` / `.ups` / `.bps`, kept as their own games), colour
  correction, screen filters, Turbo A / B, screenshots. Release notes for 1.4.0 say colour correction is **on by
  default** and is switched off in Settings → Picture → Colour correction.
- [x] **Step 2:** `bash tools/dev.sh jvmtest` passes (`UiTextTest`, `AboutTextTest`).
- [x] **Step 3:** Commit `1.4.0: the words and the version`.

### Task 12: Claude's check, all tests, the reviews

- [x] **Step 1:** Back up the debug app's settings first and put them back after. On the phone emulator, by element
  text (screenshots `.impeccable/review/18-*`): spec §12's checks — a made-up patch (IPS, UPS, BPS, a zipped one) in
  the games folder appears as its own cartridge and plays with its own save while the original's save is unchanged;
  "Play with a patch"; a wrong UPS / BPS refused with its message; a missing original; colour correction and both
  filters in GBA, Game Boy and Game Boy Color games, upright and sideways; turbo from touch and keyboard; a screenshot in
  the gallery; light and dark; font 1.3×.
- [x] **Step 2:** (2026-12-10: no phone connected — `adb devices` showed the emulator only — so not run.) If a phone is connected over USB (`adb devices`): install the debug app (ask first if it would
  replace the user's own install), the same smoke test, and phone B's frame rate with colour correction and a filter on
  ("Show speed": no lower than with both off).
- [x] **Step 3:** impeccable finish review of the new rows, dialogs and buttons: `ship`, or fix and repeat.
- [x] **Step 4:** `ponytail-review` of the diff from `main`; fix what it finds.
- [x] **Step 5:** All tests on a calm emulator (`adb shell uptime` first): `unit`, `test`, `jvmtest`, `androidtest`,
  `games --check`, `bench --check`. Record the counts in `docs/PROGRESS.md`.
- [x] **Step 6:** Commit `milestone 18: the check on the emulator, the reviews`.

### Task 13: The release

- [ ] **Step 1:** Build the signed APK as `docs/RELEASE.md` says (`bash tools/dev.sh apk-release`);
  `python tools/public_scan.py --history` says `clean`; scan the APK's files as for 1.3.0.
- [ ] **Step 2:** **Stop for the user's OK** (a push and a public release): then merge `milestone-18` into `main`
  (`--no-ff`), history scan, tag `v1.4.0`, push `main` and the tag, `gh release create v1.4.0` with the APK and the
  notes from `docs/RELEASE.md` §5. Install over 1.3.0 on a USB phone only if the user asks.
- [ ] **Step 3:** Milestone exit: `docs/PROGRESS.md`, `CLAUDE.md` ("Key files", the released line), the spec's
  status line, the parent spec's §10 row 18, the memory note on the release; confirm no document is stale. Commit
  `milestone 18 done: DreamBoy 1.4.0`.
