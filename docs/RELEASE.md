# Releasing DreamBoy

The steps for putting out a DreamBoy release on GitHub (`https://github.com/tengencode/DreamBoy`), in order. Steps
marked **(you)** are done by the project's owner: they involve the signing key, the GitHub account or public posts.
Commands are for Git Bash in the repo folder unless said otherwise (in PowerShell, run `tools/dev.sh` as
`& "C:\Program Files\Git\bin\bash.exe" tools/dev.sh …`).

## 1. The signing key — once, ever (you)

Every release must be signed with the same key, or phones refuse the update. Make it once and keep it safe. **If the key
or its passwords are lost, DreamBoy can never be updated under the same app id again.**

In PowerShell, in the repo folder (Android Studio's Java has `keytool`):

```powershell
& "C:\Program Files\Android\Android Studio\jbr\bin\keytool.exe" -genkeypair -v -keystore dreamboy-release.jks -keyalg RSA -keysize 4096 -validity 10000 -alias dreamboy
```

Then make `keystore.properties` in the repo folder (both files are gitignored and never committed):

```
storeFile=dreamboy-release.jks
storePassword=<the store password you chose>
keyAlias=dreamboy
keyPassword=<the key password you chose>
```

The key can also live outside the repo folder (safer: it can never be committed); then `storeFile` points at it, e.g. `storeFile=../dreamboy-release.jks` for the folder above. Notepad may save the file as `keystore.properties.txt` — the name must be exactly `keystore.properties`.

Keep a copy of both files and the passwords somewhere safe outside this PC (a password manager, an offline drive).

## 2. Moving your own data across (you, once)

DreamBoy (`com.tengen.dreamboy`) is a new app next to the old development app (`com.tengen.gbaemu`), so it starts
empty. In the old app: Settings → Backup → Back up now. In DreamBoy: Settings → Backup → Restore, pick that file, then
sign in to RetroAchievements again (the sign-in is never in backups). Uninstall the old app when you no longer need it.

## 3. Each release

1. Raise the version in `app/build.gradle.kts`: `versionCode` by 1, `versionName` to the new number (`1.0.1`, `1.1.0`, …).
2. All tests pass: `bash tools/dev.sh unit`, `test`, `jvmtest`, `androidtest`, `games --check`.
3. Nothing personal: `python tools/public_scan.py --history` says `clean`. (Add anything personal it should look for to
   the gitignored `tests/public_scan.local.txt`, one per line.)
4. Build: `bash tools/dev.sh apk-release` → `app/build/outputs/apk/release/app-release.apk`.
5. Check it (`build-tools` is in `%LOCALAPPDATA%\Android\Sdk\build-tools\<version>`):
   - `aapt2 dump badging app-release.apk` shows `package: name='com.tengen.dreamboy'`, the new version and
     `application-label:'DreamBoy'`, and **no** `application-debuggable`;
   - `apksigner verify --print-certs app-release.apk` shows your key.
6. Copy it to `DreamBoy-<version>.apk` and try it on a real phone first: Claude installs it over the last release on a
   phone connected by USB (`adb install -r`, data kept) and checks it there; the user tests nothing (CLAUDE.md).
7. Tag and publish (the remote is `https://github.com/tengencode/DreamBoy`):
   ```bash
   git tag v<version>
   git push origin main v<version>
   gh release create v<version> DreamBoy-<version>.apk --title "DreamBoy <version>" --notes "<what changed>"
   ```
   Obtainium finds new releases by their tag, with the APK attached — always attach it.

## 4. The repo page — once (you, with Claude's commands)

```bash
gh repo edit tengencode/DreamBoy --description "DreamBoy: a fast, free GBA, Game Boy, Game Boy Color, NES, SNES, Master System, Game Gear and SG-1000 emulator for Android" --homepage "https://github.com/tengencode/DreamBoy/releases/latest"
gh repo edit tengencode/DreamBoy --add-topic android --add-topic emulator --add-topic gba --add-topic game-boy-advance --add-topic gba-emulator --add-topic retroachievements --add-topic kotlin --add-topic arm64 --add-topic jetpack-compose --add-topic gameboy --add-topic gameboy-color --add-topic gb-emulator --add-topic nes --add-topic nes-emulator --add-topic famicom --add-topic snes --add-topic snes-emulator --add-topic sega-master-system --add-topic game-gear --add-topic sg-1000
```

That makes 20 topics, the most GitHub allows: a new one means dropping an old one. For 1.7.0, `snes` and
`snes-emulator` take the places of `gameboy-advance-emulator` and `gbc-emulator` (proposed; the user decides at the
release):

```bash
gh repo edit tengencode/DreamBoy --remove-topic gameboy-advance-emulator --remove-topic gbc-emulator --add-topic snes --add-topic snes-emulator
```

Then on GitHub: the repo → Settings → General → Social preview → upload `docs/images/social-preview.png` (GitHub has no
command for this).

## 5. Spreading the word (you post; drafts below)

Read each place's rules on self-promotion before posting, and post from your own account. Every draft says plainly
what is still missing and that the app was built with help from an AI assistant — say it up front, it goes down
better than being found out.

### r/EmulationOnAndroid

> **Title:** DreamBoy: a free, open-source GBA, Game Boy, NES, SNES, Master System and Game Gear emulator for Android
>
> I made DreamBoy, an emulator for Game Boy Advance, Game Boy, Game Boy Color, NES, SNES, Master System, Game Gear and
> SG-1000 games on Android. It's free and open source (GPL-3.0). No ads, no tracking, no account needed.
>
> What it has:
>
> - Its own cores in C. The GBA core's CPU loop is hand-written ARM64 assembly, so it runs full speed on cheap and old
>   phones (3.4x to 6.4x real time on the small core of a 2018 phone).
> - Save states, rewind and fast-forward
> - ROM patches (.ips, .ups, .bps): drop one in your games folder and it shows up as its own game, with its own saves.
>   The original file is never touched.
> - Colour correction (on by default) for GBA and Game Boy Color games, and LCD grid or scanline filters
> - Turbo A and Turbo B (X and Y too in SNES games), on keys, gamepad buttons or touch buttons
> - Screenshots from the pause menu
> - SNES games on plain, DSP-1, Super FX and SA-1 cartridges
> - NES, SNES and Master System games at 60 Hz or 50 Hz (European games), chosen by itself or per game
> - Cheats: Game Genie, GameShark, (Pro) Action Replay, CodeBreaker, raw codes, and libretro .cht files
> - RetroAchievements with your own account. Hardcore and leaderboard scores wait until RetroAchievements approves the app.
> - Imported Delta skins (one each for your GBA, Game Boy, NES and SNES games), 13 built-in skins and a touch layout editor
> - Controllers and keyboards
> - Grey Game Boy games in Game Boy Color colours, or a palette you pick
> - Rumble and tilt cartridges, the cartridge clock, and the GBA gyro and solar sensors
> - Box art, and a backup of everything in one zip
>
> Missing: link cable, Super Game Boy borders, the Famicom Disk System, the Master System's FM sound, the SNES mouse, light
> gun and second player, and rarer cartridge types. Delta has no skins for the Sega consoles, so those games use the built-in ones. You bring your own games. A
> built-in GBA BIOS means you don't need a BIOS file.
>
> I built it with a lot of help from an AI assistant (Claude), and the commits say so. Over 2,000 automated tests
> and public test ROMs check it, and a script plays more than 50 games through it. Bug reports are welcome.
>
> Download the APK (Obtainium works too): https://github.com/tengencode/DreamBoy/releases/latest

### Hacker News ("Show HN")

> **Title:** Show HN: DreamBoy, a GBA, NES and SNES emulator for Android with ARM64 assembly
>
> **URL:** https://github.com/tengencode/DreamBoy
>
> **Text:** DreamBoy is a free, open-source (GPL-3.0) emulator for Android. It plays Game Boy Advance, Game Boy, Game
> Boy Color, NES, SNES, Master System, Game Gear and SG-1000 games. It runs its own cores in C. The GBA core's CPU loop is hand-written ARM64 assembly, and it draws and mixes
> sound with NEON. Each fast path has a plain C twin, and the tests check that both give the same pictures and sound.
> That keeps it at full speed on the small cores of old phones. The app is Kotlin and Jetpack Compose.
>
> I built it with heavy help from an AI assistant (Claude), and every commit says so. Ask me about the emulator, the
> testing, or working that way.

### Emulation General wiki

On the wiki's Game Boy Advance emulators page (and the Game Boy / Game Boy Color, NES, SNES, Master System, Game Gear and SG-1000 ones), in the Android table: DreamBoy,
latest version, active, GPL-3.0, link to `https://github.com/tengencode/DreamBoy`, and a short note ("own cores, the GBA
one with ARM64 assembly; RetroAchievements; Delta skins; ROM patches").
Follow the page's existing format.

### Awesome lists

A pull request to a list that has an Android-emulator or GBA-emulator section, one line in the list's own format:
`[DreamBoy](https://github.com/tengencode/DreamBoy) - Free, open-source GBA, Game Boy, Game Boy Color, NES, SNES, Master System, Game Gear and SG-1000 emulator for Android with RetroAchievements, Delta skins and ROM patches.`

### Release notes and a short post for 1.7.0 (the SNES)

> **DreamBoy 1.7.0: SNES games**
>
> DreamBoy now plays SNES games (`.sfc` or `.smc`, or one in a `.zip`) next to your GBA, Game Boy, Game Boy Color, NES,
> Master System, Game Gear and SG-1000 games, with its own new emulator core and what the other consoles have:
>
> - Save states, rewind, fast-forward, in-game saves (the usual `.sav`) and box art
> - **Cartridges:** plain ones, and those with the DSP-1, Super FX or SA-1 chip. A game with one of the rarer chips gets a
>   message saying it isn't supported yet.
> - **All the buttons:** A, B, X, Y, L, R, Select and Start, with a touch layout of their own you can edit. A gamepad's X
>   and Y are X and Y, unless you already gave them to something else (Settings → Keyboard and controller). Turbo A, B, X
>   and Y, on keys, gamepad buttons or touch buttons.
> - **50 Hz and 60 Hz:** European games run at the European speed (50 frames a second) and the others at 60. The app
>   chooses from the file by itself; if it guesses wrong, hold the game → Game settings → TV system.
> - Cheats: Pro Action Replay, Game Genie and raw codes, typed in, from libretro `.cht` files, or with Find cheats online
> - RetroAchievements with your own account
> - Imported Delta skins made for the SNES (one for your SNES games, kept apart from your other consoles' skins), and the
>   13 built-in console skins
> - **Patches, with or without a header:** some SNES files start with 512 extra bytes, a "copier header", and patches
>   were made for both kinds. A UPS or BPS patch works on either kind of file by itself. An IPS patch doesn't say which
>   kind it was made for, so the app looks for signs. If the game looks broken, hold it → Game settings → Patch made for,
>   and pick the other kind. That choice is not in a backup: set it again after a restore, and the patched game finds its
>   save.
> - The screen filters and screenshots
>
> A few screens in some games use the console's double-width picture. They are shown at the normal width, 256 pixels, with
> each pair of pixels blended into one. SNES games have no rumble, tilt, clock or colour correction. Not supported: the
> mouse, the light guns, a second player, and the rarer cartridge chips.
>
> **Tried only with test programs so far, not with a commercial game:** cartridges with the Super FX, SA-1 or DSP-1 chip,
> the HiROM, ExLoROM and ExHiROM kinds, battery saves and European games. Free homebrew SNES games run. If one of your
> games doesn't work, report it: https://github.com/tengencode/DreamBoy/issues
>
> **Speed:** on a recent phone with Android 16, plain, HiROM, DSP-1, Super FX and SA-1 programs ran at full
> speed, and fast-forward's Max reached 8 times that speed or more. An older or cheaper phone fast-forwards less.
>
> Nothing changes for your other games, saves and states. Update by installing the new APK over the old one (or let
> Obtainium do it): https://github.com/tengencode/DreamBoy/releases/latest

### Release notes for 1.6.1 (box art after an outage)

> **DreamBoy 1.6.1: box art comes back by itself**
>
> Box pictures come from the libretro project's server. When that server was empty for a while (December 2026), the app
> took it as "this game has no box" and did not ask again for up to 30 days. Now it asks again the next day, so missing
> boxes appear by themselves once the server has them, also for games already marked as having none.
>
> Nothing else changes. Update by installing the new APK over the old one (or let Obtainium do it):
> https://github.com/tengencode/DreamBoy/releases/latest

### Release notes and a short post for 1.6.0 (Master System, Game Gear and SG-1000)

> **DreamBoy 1.6.0: Master System, Game Gear and SG-1000 games**
>
> DreamBoy now plays Master System (`.sms`), Game Gear (`.gg`) and SG-1000 (`.sg`) games, also in a `.zip`, next to your
> GBA, Game Boy, Game Boy Color and NES games. One new emulator core of its own runs all three, with what the other
> consoles have:
>
> - Save states, rewind, fast-forward, in-game saves (the usual `.sav`) and box art
> - **Buttons 1, 2 and Start**, with touch layouts of their own you can edit: one for Master System and SG-1000 games,
>   one for Game Gear games. On the Master System and the SG-1000, Start is the console's Pause button. On a keyboard
>   or gamepad, your A is 2 and your B is 1.
> - **The common cartridge types:** the Sega mapper, the Codemasters and Korean boards, and for the SG-1000 plain
>   cartridges and those with extra RAM at $8000
> - **50 Hz and 60 Hz:** European Master System games run at the European speed (50 frames a second) and the others at
>   60. The app chooses from the file's name, such as "(Europe)"; if it guesses wrong, hold the game → Game settings →
>   TV system.
> - **Japanese or overseas console:** some games show other text on a Japanese console. A file with "(Japan)" in its name
>   gets one; every other file gets an overseas console.
> - Cheats: Pro Action Replay, Game Genie and raw codes, typed in, from libretro `.cht` files, or with Find cheats online
> - RetroAchievements with your own account
> - The player kit: patches as games of their own, Turbo 1 and 2, the screen filters and screenshots, and the 13
>   built-in console skins
>
> Not there yet: the Master System's FM sound, so games play with their normal sound. Not supported: rarer cartridge
> types (among them SG-1000 boards with extra RAM elsewhere, whose games may crash), the light gun, paddle and 3-D
> glasses. These games have no rumble, tilt, clock or colour correction, and Delta has no skins for them.
>
> If you once opened a Sega game in an older DreamBoy (it was taken for a GBA game and stayed black), it now opens as
> what it is. Nothing changes for your other games, saves and states. Update by installing the new APK over the old one (or let
> Obtainium do it): https://github.com/tengencode/DreamBoy/releases/latest

### Release notes and a short post for 1.5.0 (the NES)

> **DreamBoy 1.5.0: NES games**
>
> DreamBoy now plays NES games (`.nes`, or one in a `.zip`) next to your Game Boy, Game Boy Color and GBA games, with
> its own new emulator core and everything the other consoles have:
>
> - Save states, rewind, fast-forward, in-game saves (the usual `.sav`) and box art
> - **The common cartridge types:** NROM, MMC1, UxROM, CNROM, MMC3, AxROM and a few more boards. A game on
>   another type gets a message saying it isn't supported yet.
> - **50 Hz and 60 Hz:** European games run at the European speed (50 frames a second) and the others at 60. The app
>   chooses from the file by itself; if it guesses wrong, hold the game → Game settings → TV system.
> - Touch buttons with a layout of their own (NES games have no L and R), console skins, and imported Delta skins
>   made for the NES (one for your NES games, kept apart from your other consoles' skins)
> - Cheats: Game Genie and raw codes, typed in, from libretro `.cht` files, or with Find cheats online
> - RetroAchievements with your own account
> - The player kit: patches as games of their own (UPS and BPS patches made for headerless NES ROMs work on your
>   `.nes` file too), Turbo A and B, the screen filters and screenshots
>
> NES games have no rumble, tilt, clock or colour correction, as the console had none. Not supported: the Famicom
> Disk System and rarer cartridge types.
>
> Nothing changes for your GBA, Game Boy and Game Boy Color games, saves and states. Update by installing the new APK
> over the old one (or let Obtainium do it): https://github.com/tengencode/DreamBoy/releases/latest

### Release notes and a short post for 1.4.0 (the player kit)

> **DreamBoy 1.4.0: patches, colour correction, turbo and screenshots**
>
> New for Game Boy, Game Boy Color and GBA games alike:
>
> - **Patches as games of their own:** put an `.ips`, `.ups` or `.bps` patch (or a `.zip` with one inside) in your
>   games folder and it shows up as its own cartridge next to the original game, with its own saves, states, cheats
>   and settings. The original file is never changed. A UPS or BPS patch finds its game by the game's checksum; an
>   IPS patch by its name, or the app asks you once which game it is for. To play a patch from somewhere else, hold
>   a game → Play with a patch.
> - **Colour correction, on by default:** GBA and Game Boy Color games now show their colours as those consoles'
>   own screens did, softer than the raw colours. To keep the old look, switch off Settings → Picture → Colour
>   correction. Grey Game Boy games are not changed.
> - **Screen filters:** a faint LCD grid or scanlines, under Settings → Picture → Screen filter. They show best with
>   large pixels.
> - **Turbo A and Turbo B:** hold one and the game gets A or B pressed 15 times a second (10 or 30 under Settings →
>   Touch buttons → Turbo speed). Bind them to keys or gamepad buttons under Settings → Keyboard and controller (they
>   start unbound), or switch on Settings → Touch buttons → Turbo buttons: they sit above A and B and can be moved in
>   the layout editor. Imported Delta skins don't have them.
> - **Screenshots:** pause the game and tap Screenshot. The picture is saved at four times the console's size, with
>   the colour correction as set and no screen filter, to Pictures/DreamBoy, where your gallery finds it. On Android
>   8 and 9 the app asks for storage permission the first time.
>
> Your saves, states and settings carry over; only the colours of GBA and Game Boy Color games look different until
> you switch the correction off. Update by installing the new APK over the old one (or let Obtainium do it):
> https://github.com/tengencode/DreamBoy/releases/latest

### Release notes and a short post for 1.1.0 (Game Boy and Game Boy Color)

> **DreamBoy 1.1.0: Game Boy and Game Boy Color**
>
> DreamBoy now plays Game Boy (`.gb`) and Game Boy Color (`.gbc`) games next to your GBA games, with its own new
> emulator core for them: save states, rewind, fast-forward, in-game saves (the usual `.sav`, clock cartridges
> included), touch layouts of their own, console skins and box art.
>
> Not there yet for these two consoles (GBA games have them): cheats, RetroAchievements, imported Delta skins, and
> rumble and tilt cartridges. A few rare cartridge types are not supported yet; the app says so when it meets one.
>
> Nothing changes for your GBA games, saves and states. Update by installing the new APK over the old one (or let
> Obtainium do it): https://github.com/tengencode/DreamBoy/releases/latest

### Release notes and a short post for 1.3.0 (Delta skins and tilt cartridges for Game Boy games)

> **DreamBoy 1.3.0: Delta skins and tilt cartridges for Game Boy games**
>
> The last two things Game Boy and Game Boy Color games were missing:
>
> - **Delta skins:** import a `.deltaskin` made for the Game Boy Color (Delta uses one kind for both Game Boy
>   consoles) under Settings → Touch buttons → Skin. Each imported skin shows whether it is for GBA or Game Boy
>   games, and each console keeps its own: pick one for your GBA games and another for your Game Boy games.
>   Tapping a built-in colour skin goes back to the built-in buttons for all of them.
> - **Tilt cartridges** now open and save: tilt the phone to steer (or use the I / J / K / L keys on a keyboard).
>   This is new and has only been tried with a test program, not with a real tilt game. If it steers the wrong
>   way or does not work for you, please open an issue.
>
> Nothing changes for your GBA skin, your saves or your states. Update by installing the new APK over the old one
> (or let Obtainium do it): https://github.com/tengencode/DreamBoy/releases/latest

### Release notes and a short post for 1.2.0 (the Game Boy extras)

> **DreamBoy 1.2.0: cheats, RetroAchievements and colours for Game Boy games**
>
> Game Boy and Game Boy Color games now have what GBA games had:
>
> - **Cheats:** Game Genie and GameShark codes, libretro `.cht` files, and "find cheats online".
> - **RetroAchievements:** achievements and leaderboards, with your own account. (Hardcore still waits for
>   RetroAchievements to approve DreamBoy.)
> - **Rumble cartridges** shake the phone.
>
> And grey Game Boy games come **in colour**: by default the colours a Game Boy Color gives each game, or a look you
> pick under Settings → Picture → Grey Game Boy games (grey, the original green, and twelve more), for all games or
> for one (hold a game → Game settings). To keep everything grey as before, choose Grey there.
>
> Still to come for these consoles: imported Delta skins and tilt cartridges.
>
> Nothing changes for your saves and states. Update by installing the new APK over the old one (or let Obtainium do
> it): https://github.com/tengencode/DreamBoy/releases/latest

## 6. Later

- **Google developer verification** — before the worldwide rollout in 2027 (from then on, apps from unverified
  developers only install through Android's "advanced flow" or ADB): developer.android.com/developer-verification, the
  full-distribution account ($25 once, an ID check), then register the package name `com.tengen.dreamboy` and the
  signing key's SHA-256 (`apksigner verify --print-certs` shows it).
- **RetroAchievements approval** — after DreamBoy has been public for 6 months: ask RetroAchievements to approve it
  (its hardcore compliance requirements: docs.retroachievements.org). Once approved, switch the Hardcore default on
  (`Settings.hardcore = true`, and `SettingsTest`) and check that a real leaderboard score is sent.
