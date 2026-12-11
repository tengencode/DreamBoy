# Milestone 18 — The player kit — Design

**Date:** 2026-12-09
**Status:** **Approved by the user 2026-12-09** ("Approve it"), after brainstorming with them the same day. Reviewed once by a
builder-check agent (its points are folded in: the screenshot is a pause-menu row only; state pictures stay
uncorrected). Plan: `docs/superpowers/plans/2026-12-09-milestone-18-player-kit.md` (written 2026-12-09, 13 tasks; all done 2026-12-09 to 2026-12-10). **Done 2026-12-10: released as DreamBoy 1.4.0** (`milestone-18` merged into `main`, tag `v1.4.0`, on the user's OK). §12's USB-phone check was not run: no phone was connected.
**Parent spec:** `docs/superpowers/specs/2026-09-24-gba-emulator-design.md` (§10 milestones).
**Previous work:** DreamBoy 1.3.0 (2026-11-13): Game Boy, Game Boy Color and GBA games, each with cheats,
RetroAchievements, Delta skins, rumble and tilt.

---

## 1. Intent

Five features that players compare emulators on and that DreamBoy lacks, built once for all three consoles, released
as **DreamBoy 1.4.0**:

1. **Patch files** (`.ips`, `.ups`, `.bps`): play a ROM hack or a fan translation from the original game plus its
   patch, as its own game with its own save.
2. **Colour correction** for GBA and Game Boy Color games.
3. **Screen filters**: an LCD grid or scanlines over the game picture.
4. **Turbo A and Turbo B** buttons.
5. **Screenshots** saved to the phone's photo gallery.

**Why (the user, 2026-12-09):** DreamBoy is public but little known (1 star, about 17 downloads). The goal of the next
milestones is **new players finding the app**: it should be a one-stop shop for everything they need and want, so that
everyone enjoys the app as a whole. This milestone comes first because it is small, and every console added after it
(§2) gets these features for free.

## 2. Decisions made with the user (2026-12-09)

- **The roadmap after 1.3.0**, in this order, each milestone its own release:

| # | Milestone | Why there |
|---|---|---|
| **18** | **The player kit** (this spec) | Small and shared: built once, every later console has it |
| 19 | NES | The smallest new console, a huge library and homebrew scene; the first to break the shared 59.7275 Hz / 32,768 Hz assumption in `machine/`, so it pays for that change |
| 20 | Master System / Game Gear | About the size of the Game Boy core: two more consoles for a short milestone |
| 21 | SNES, in parts like 17a / 17b / 17c | The biggest draw and the biggest job (two processors, more screen modes, extra chips in some cartridges) |
| 22 | The hack maker's kit: quick reload of a rebuilt ROM keeping your place; memory, tile and palette views (read-only to start) | Serves hack makers more than new players; built once all five cores exist, so each core gets its views at once |
| 23 | Link cable over Wi-Fi | The largest and riskiest (link ports in the cores plus networking); last, maybe Game Boy only at first |

- **Our own cores for all three new consoles** (NES, SNES, Master System / Game Gear), as for Game Boy. Ready-made
  cores were offered: snes9x and Genesis Plus GX forbid commercial use, so they cannot go into a GPL app (checked
  2026-12-09); bsnes and Mesen2 are allowed but built for accuracy and slow on cheap phones, against `PRODUCT.md`'s
  "fast and light on old phones"; NES (Nestopia UE, FCEUX) and Master System / Game Gear (Gearsystem) have GPL
  options. The user chose "our own cores for all three".
- **The player kit before NES** ("Player kit first, that order works").
- **Patch files:** a patch in the games folder becomes **its own game in the list** (option 1), with **"Play with a
  patch" on a game's sheet as the backup** for patches kept elsewhere (option 2). Not chosen: switching a patch on and
  off on the original's own cartridge (one game could not be played plain and patched side by side).
- **Turbo: Turbo A and Turbo B as their own buttons.** Not chosen: one on-screen Turbo switch that makes held A and B
  repeat.
- **Short video clips are not in this milestone** (Claude's proposal, not objected to): screenshots are simple, video
  recording is a separate chunk of work.

## 3. Goals, non-goals, anti-goals

**Goals**
- A player drops `Some Translation.bps` into their games folder and, with no other step, finds it in the list as its
  own cartridge and plays it.
- GBA and Game Boy Color games look like they did on the real screens, out of the box.
- Every feature here works the same for GBA, Game Boy and Game Boy Color games, and needs no per-console work when a
  console is added (except a new console's colour correction, if any).

**Non-goals**
- Creating patches, or writing a patched ROM to a file (the hack maker's kit, milestone 22, may revisit).
- Patches applied on top of another patch, or several patches at once for one game.
- Video clips; sharing a screenshot straight to another app (the gallery does that).
- Filters beyond None / LCD grid / Scanlines (no shader import, no CRT curvature, no upscalers).
- Turbo for buttons other than A and B (SNES, milestone 21, adds turbo for its extra face buttons in the same way).
- Any of these features in the PC tools (`testrunner`, `gbaview`), except what the builder needs for tests.
- Turbo buttons on imported Delta skins (Delta's format has no such input; bound keyboard and gamepad keys still work).
- A screenshot key, touch button or Delta skin area: the pause menu row is the only way (§8). *Claude's call.*
- Colour correction in save-state pictures and the game list's labels made from them (§8).

**Anti-goals (a failure even if it works)**
- An original game file is ever changed or overwritten.
- A patched game shares or overwrites the original game's save, states or cheats.
- Anything in this milestone costs frames on an old phone (phone B) or changes how any game runs: the cores do not
  change, every frame fingerprint, save-state and `games --check` result stays identical.
- A wrong patch silently produces a broken game when the format could have told (a `.ups` / `.bps` checksum).

## 4. Patch files

### 4.1 The formats
- **IPS:** records of (3-byte offset, 2-byte size, data), size 0 = a run of one byte (RLE); the optional 3-byte
  truncate size after `EOF`; offsets below 16 MiB, so the result may be at most 16 MiB plus a record. No checksums:
  any IPS "fits" any file.
- **UPS:** source size, target size, XOR blocks, then CRC32 of the source, the target and the patch. All three are
  checked; a source CRC that does not match is refused (UPS also allows applying in reverse — not used).
- **BPS:** source size, target size, metadata, actions (source read, target read, source copy, target copy), then CRC32
  of source, target and patch. All three are checked.
- The result is capped like any game, at `RomFile.MAX_SIZE` (32 MiB); a larger result is refused.

### 4.2 Finding patches (`FolderScan.kt`, `Library.kt`)
- The games folder scan also lists `.ips`, `.ups` and `.bps` files (any case), and a `.zip` whose first patch file
  (or game file, as today) decides what it is. *Claude's call:* romhacking sites ship patches in zips with a readme.
- A patch is listed as its own cartridge in the same list as games, named after the patch file (the same name
  cleaning as games), once its original is known (§4.3).
- Removing the patch file from the folder removes its cartridge from the list, as for any game; its saves stay (they
  are keyed by the patched game's id, §4.4).

### 4.3 Matching the original
- **UPS / BPS:** the patch's source CRC32 is compared with the ids (CRC32 of the bytes, `GameId`) of the games in the
  list. Games never opened have no id yet (`GameEntry.id` is empty until a game is opened), so when an unmatched
  UPS / BPS patch exists, the scan works out the missing ids in the background, once, and keeps them in the list.
  *Left to the builder:* that filling `id` early does not change anything that reads an empty id as "never opened"
  (`lastPlayed` stays the "played" signal).
- **IPS:** by name. The patch matches the game whose file name, without its ending, is the same (`Game.ips` and
  `Game.gba`; for a zipped game, the zip's name). If no game or more than one matches, the patch's cartridge shows
  "Pick the original game" and asks once, from the game list (games of any console, plain games only); the answer is
  remembered in the list.
- **Original missing** (a matched or picked game is later removed, or a UPS / BPS patch matches nothing in the list):
  the cartridge stays and says the original game is missing; opening it offers to pick the original from the list or
  from a file. A UPS / BPS original picked by hand must still pass the source checksum.
- Several UPS / BPS games may share the source CRC (the same game reached twice, merged today by `Library.merge`): any
  one of them is the original.

### 4.4 Playing a patched game
- Opening the cartridge reads the original's bytes (from a game file or a zip, as `RomFile` does today), applies the
  patch in memory, and opens the result as if it were a game file. Nothing is written back.
- The patched bytes get their own id (`GameId.of` of the result), so saves, save states, the automatic state, cheats,
  game settings and RetroAchievements (which hashes the ROM) are the patched game's own.
- Which console it runs as is decided from the **patched** bytes (`Console.of`), so a hack that turns a Game Boy game
  into a Game Boy Color one runs as one.
- **Box art:** the original's box art, unless the player chooses another for the patched cartridge (Choose / Remove
  box art work on it as on any game). *Claude's call.*
- **A patch that does not fit** (UPS / BPS checksum, a malformed file, a result over 32 MiB, a patched result that is
  no game of these consoles) is refused with a plain message naming the reason; nothing is opened.

### 4.5 "Play with a patch" (the backup way)
- On a game's sheet (the ⋮ sheet), "Play with a patch" picks a patch file from anywhere (Android's file picker) and
  adds an outside cartridge for "this game plus this patch", the way "Open a game" adds an outside game. A UPS / BPS
  patch must pass the source checksum against this game.
- *Left to the builder:* the exact sheet wording and where the row sits, through the impeccable skill.

### 4.6 Backup and restore
- Saves, states, cheats and settings of patched games are keyed by id, so the backup `.zip` already holds them.
  The game list is not in a backup (milestone 11), so after a restore an IPS patch whose name match fails asks
  again which game it is for.

## 5. Colour correction (`platform/android/video_gl.c`)

- In the existing fragment shader, after a BGR555 colour is turned into RGB: a correction for **GBA** games and one for
  **Game Boy Color** games (each console's own screen). Grey Game Boy games are not corrected: they have their own
  colour choices (17c).
- **On by default** for both; a switch in Settings → Picture, "Colour correction", with a line saying what it does.
  It applies at once, also to a running game. Players updating from 1.3.0 see it on; the 1.4.0 release notes say so
  and where to switch it off.
- The maths: a published colour model of the real screens. *Left to the builder,* with the source named in the plan;
  for example ares' (higan's) GBA and Game Boy Color colour emulation (ISC licence) — if its constants or code are
  used, it is credited in `third_party/README.md` and the About page's licences.
- It costs no CPU time: it runs on the GPU in the shader that already draws every frame, for every pixel of the screen
  rectangle. The builder checks that phone B keeps its frame rate with it on.

## 6. Screen filters (`platform/android/video_gl.c`)

- Settings → Picture, "Screen filter": **None** (the default) / **LCD grid** / **Scanlines**. One choice for all
  games. *Claude's call:* the picture settings are global today; no per-game override.
- **LCD grid:** the edges between game pixels are darkened, so each game pixel looks like a cell of the real LCD.
- **Scanlines:** the lower part of each game pixel row is darkened, like a TV's lines.
- Both are drawn in the shader from the position inside the current game pixel, so they follow the game picture's size
  and stay aligned with game pixels whatever the screen size, fit mode (fit / whole-number / stretch) or the sharp /
  smooth setting. *Left to the builder:* the darkness, and what happens when a game pixel is smaller than about 3
  screen pixels (the filter fades out rather than making a moiré).
- Colour correction and the filter combine (correction first, then the filter).

## 7. Turbo A and Turbo B

- Two new inputs, **Turbo A** and **Turbo B**: while held, the game sees A (or B) pressed and released over and over;
  if plain A is also held, A stays pressed.
- **Speed:** Settings → Keyboard and controller (or where the builder finds clearest), "Turbo speed": about 10 / 15 /
  30 presses a second (on and off for 3 / 2 / 1 frames), 15 by default. Counted in game frames, so it keeps pace
  with fast-forward and slow-down. *Claude's call.*
- **Where the repeating happens:** in the native emulation thread, by frame, so every press lasts whole frames and
  none is lost or doubled (`KeyMap` already carries app-only bits, `FAST` and `REWIND`, next to the console's
  buttons; Turbo A and Turbo B can travel the same way). *Left to the builder:* the exact path, test-first.
- **Keyboard and gamepad:** Turbo A and Turbo B appear in the key table and can be bound like any button; **unbound by
  default** (no existing binding changes).
- **Touch:** a "Turbo buttons" switch in Settings → Touch buttons, **off by default**. On: a Turbo A and a Turbo B
  button appear on the built-in touch layouts (upright and sideways, all console families), placed near A and B,
  movable and sizable in the layout editor, coloured by the skin like A and B with a mark that tells them apart.
  Not on imported Delta skins (§3).
- In hardcore RetroAchievements mode turbo stays allowed (RetroAchievements' rules do not forbid it).

## 8. Screenshots

- A **Screenshot** row in the pause menu. It saves the game picture as it is at that moment, at its own size × 4
  (nearest pixel, so it stays sharp: 960 × 640 for GBA, 640 × 576 for Game Boy), **with colour correction** when it is
  on, **without the screen filter**. *Claude's call.*
- Saved as PNG to `Pictures/DreamBoy` through Android's `MediaStore`, named after the game and the time (made-up
  example: `Some Game 2026-12-09 14-03-22.png`, cleaned like other file names). No permission on Android 10 and up;
  on Android 8–9 the app asks once for storage write permission, and if refused says it can't save there.
- A short note confirms where it went; the menu stays open.
- The colour correction applied to the screenshot must match the shader's (one source for the maths, or a test that
  compares the two). *Left to the builder.*
- The picture is taken from the paused game (the pause menu is open), the same way `States.save` takes a state's
  picture today (`NativeBridge.frameBgr555`).
- **Save-state pictures stay as today**, without colour correction (*Claude's call*): they are small labels in the
  slots and the game list, old ones could not be corrected anyway, and switching the setting would leave the list
  mixing both looks. The gallery screenshot is the only picture that is corrected.

## 9. Words and the release

- All new text follows `PRODUCT.md`'s brand rules (sentence case, verbs on buttons, no "…", "&", "please" or "!";
  enforced by `UiTextTest`). New screens and rows go through the impeccable skill and `DESIGN.md`.
- `README.md` lists the new features; `docs/RELEASE.md` §5's post drafts get a 1.4.0 version.
- Release **DreamBoy 1.4.0** on GitHub as `v1.4.0` with the signed APK, following `docs/RELEASE.md`. Push and release
  only on the user's OK.

## 10. Constraints

- **No core changes:** `core/`, `core_gb/`, `machine/` and `core_common/` stay as they are; every frame fingerprint,
  state and `games --check` result stays identical.
- **Public-safe repo** (`CLAUDE.md`): no commercial game names, patch names or user files in tests, docs or commits;
  test patches and ROMs are made up by the tests themselves. `python tools/public_scan.py --history` says `clean`
  before any push.
- **No downloads** are needed. If the builder wants a reference patch tool to cross-check the patchers, ask the user
  first.
- No new libraries (PNG writing and `MediaStore` are Android's own).
- GPL-3.0-or-later; any borrowed colour model credited (§5).
- Android 8+ (minSdk 26), arm64 and x86_64.

## 11. Approaches considered

- **Patch files:** (1) patches in the games folder as their own games — **chosen**, with (2) "Play with a patch" on a
  game's sheet as the backup; (3) a patch switched on or off on the original's own cartridge — rejected (no plain
  and patched side by side; switching changes which save is shown).
- **Turbo:** (1) Turbo A / Turbo B as their own buttons — **chosen** (bindable, placeable, fits SNES's extra buttons
  later); (2) one Turbo switch that makes held A and B repeat — rejected (easy to forget it is on; repeats both).
- **Where colour correction and filters live:** the GPU shader (Claude's call: no CPU cost, no core change, one place
  for all consoles, testable on the device through `gl_readback`); rejected: correcting colours in the cores
  (costs every frame on old phones and would change every fingerprint).
- **Where the patchers live:** *left to the builder* — in Kotlin next to `RomFile` (the app reads ROMs there) is the
  smallest; in C only if the plan finds a PC tool needs them.

## 12. Done when

- All tests pass: `dev.sh unit`, `dev.sh test` (CTest), the Kotlin tests and the on-device tests; `games --check`
  unchanged; every frame fingerprint unchanged.
- New tests, written first:
  - Each patcher against patches the tests build by hand: IPS (plain records, RLE, truncation, a record that grows the
    file), UPS and BPS (every action kind, a source, target and patch checksum failure each refused).
  - Matching: a UPS / BPS patch finds its original by CRC, also among games never opened; an IPS patch by name, asks
    when it cannot tell, remembers the answer; a missing original is shown as missing.
  - A patched game's id differs from the original's, and its save does not touch the original's.
  - Turbo: the press pattern frame by frame for each speed, with and without plain A held.
  - Shader: `gl_readback` (extended with the new settings) shows the corrected colours, the LCD grid and the scanlines
    at known pixels; with both off the output is identical to today's.
  - Screenshot: the saved PNG's size and pixels equal the frame × 4 with the same correction.
- **Claude's own checks** (no user check — `CLAUDE.md`): on the phone emulator, a made-up patch in the games folder
  appears as its own cartridge and plays; "Play with a patch" works; a wrong UPS / BPS patch is refused with its
  message; colour correction and both filters look right in GBA, Game Boy and Game Boy Color games, upright and
  sideways; turbo works from touch and keyboard; a screenshot appears in the gallery. On a USB phone when one is
  connected: the same smoke test, and the frame rate with colour correction and a filter on.
- The impeccable review of the new screens and rows passes (`ship`); a `ponytail-review` of the milestone's changes has
  its findings fixed.
- DreamBoy 1.4.0 released on GitHub (on the user's OK), and the docs updated (`docs/PROGRESS.md`, `CLAUDE.md`, the
  parent spec's §10).

## 13. Left to the builder

- The plan's task order and split (one release, one plan).
- The colour model's source and constants (§5), the filters' look (§6), the exact settings page for turbo speed (§7).
- Where the patchers live (§11) and how the list stores a patch's original (new `GameEntry` fields or a side file).
- Exact wording of every new row, message and note, through the impeccable skill.
- Whether "Pick the original game" lists only games of a plausible console (IPS carries no hint) or all games.
