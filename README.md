# DreamBoy

**A fast, free Game Boy Advance, Game Boy, Game Boy Color, NES, SNES, Master System, Game Gear and SG-1000 emulator for
Android.**

[![Get it on GitHub](docs/images/get-it-on-github.png)](https://github.com/tengencode/DreamBoy/releases/latest)

| Your games | Playing | Pause menu | Console skins |
|---|---|---|---|
| ![The game list](docs/images/screenshot-1.png) | ![A game with touch controls](docs/images/screenshot-2.png) | ![The pause menu](docs/images/screenshot-3.png) | ![A console skin](docs/images/screenshot-4.png) |

DreamBoy's emulator cores are its own, written in C (the Game Boy Advance one with hand-written ARM64 assembly), so it
runs games at full speed on cheap and old phones. It's free and open source (GPL-3.0), with no ads, no tracking and no
account needed.

## Features

For every game (`.gba`, `.gb`, `.gbc`, `.nes`, `.sfc`, `.smc`, `.sms`, `.gg`, `.sg`, or one of them in a
`.zip`):

- Save states (10 slots and a quick slot), rewind and fast-forward
- Patches (`.ips`, `.ups`, `.bps`, also in a `.zip`): put one in your games folder and it becomes a game of its own,
  with its own saves, next to the original, which is never changed; or hold a game → Play with a patch. NES UPS and
  BPS patches made for headerless ROMs work on your `.nes` file too, and SNES patches work whether your file has a
  512-byte copier header or not
- Colour correction (on by default) so Game Boy Advance and Game Boy Color games show the colours of the console's
  own screen, and LCD grid or scanline screen filters
- Touch controls with a layout editor, 13 console skins, keyboards and gamepads
- Turbo A and Turbo B (Turbo 2 and Turbo 1 in Sega games; Turbo X and Turbo Y too in SNES games), on a key, a gamepad
  button or touch buttons of their own
- Screenshots from the pause menu, saved to Pictures/DreamBoy
- Imported Delta skins (`.deltaskin`) made for SNES, NES, Game Boy, Game Boy Color or Game Boy Advance; each console
  keeps its own
- In-game saves in the usual `.sav` format, and the real-time clock of cartridges that have one
- Box art for your game list, and backup and restore of everything as one `.zip`
- Cheats: Game Genie and raw codes for NES games; Game Genie and GameShark for Game Boy and Game Boy Color games;
  Action Replay, GameShark, CodeBreaker and raw codes for Game Boy Advance games; Pro Action Replay, Game Genie and
  raw codes for SNES, Master System, Game Gear and SG-1000 games; libretro `.cht` files for all
- [RetroAchievements](https://retroachievements.org): achievements and leaderboards (sign in with your own account)
- Rumble and tilt cartridges (tilt the phone); Game Boy Advance games also have the gyro and solar sensors

For NES games: the common cartridge types (NROM, MMC1, UxROM, CNROM, MMC3, AxROM and a few more boards; other
types get a message), and both TV systems: European games run at 50 Hz and the others at 60 Hz, chosen from the file
by itself, or set per game under Game settings → TV system. NES games have no rumble, tilt, clock or colour correction,
as the console had none.

For SNES games: one player, with A, B, X, Y, L, R, Select and Start and a touch layout of their own (a gamepad's X and Y
are X and Y). Plain cartridges (LoROM, HiROM and the two larger layouts) and those with the DSP-1, Super FX or SA-1 chip
work; the rarer chips get a message. European games run at 50 Hz and the others at 60 Hz, chosen from the file by itself,
or set per game under Game settings → TV system. If an `.ips` patch leaves a game looking broken, say under Game settings
→ Patch made for whether it was made for a file with or without a copier header. Screens in the console's double-width
modes are shown at the normal width, 256 pixels. SNES games have no rumble, tilt, clock or colour correction.

For Master System, Game Gear and SG-1000 games: buttons 1, 2 and Start, with touch layouts of their own (Start is the
console's Pause button on the Master System and the SG-1000; on keys and gamepads, A is 2 and B is 1). The cartridge
types are the Sega mapper, the Codemasters and Korean boards, and for the SG-1000 plain cartridges and those with
extra RAM at $8000 (the rarer boards with RAM elsewhere don't work yet). European Master System games run at 50 Hz and
the others at 60 Hz, chosen from the file's name, or set per game under Game settings → TV system; a name with
"(Japan)" makes it a Japanese console. These games have no rumble, tilt, clock or colour correction, and Delta has no
skins for them. The Master System's FM sound is not there yet: games play with their normal sound.

For grey Game Boy games: colours — the ones a Game Boy Color gives each game, or a look you pick (grey, the original
green, and more), for all games or for one.

Game Boy Advance games use a built-in BIOS (your own BIOS file is optional); the other consoles need none.

**No games or BIOS come with the app.** Use games you own.

## Install

1. Download `DreamBoy-<version>.apk` from the [latest release](https://github.com/tengencode/DreamBoy/releases/latest)
   on your phone.
2. Open it. If Android asks, allow your browser or files app to install apps.
3. Open DreamBoy and choose the folder where your games are.

DreamBoy needs Android 8 or newer. To get new versions automatically, add this page to
[Obtainium](https://github.com/ImranR98/Obtainium).

## RetroAchievements

Sign in under Settings → RetroAchievements with your own retroachievements.org account. Achievements unlock and
leaderboards can be viewed in games of every console the app plays. Hardcore mode, and with it sending leaderboard scores, waits until
RetroAchievements approves DreamBoy, which they consider once an emulator has been public for six months.

## How it was made

DreamBoy was built with a lot of help from an AI assistant (Claude); every commit says so. Its correctness rests on
tests rather than trust: hundreds of unit tests, public CPU, graphics and sound test ROMs for every console, frame
and sound fingerprints, the mGBA test suite, on-device tests, and a check that plays dozens of games by script. Bug
reports are welcome.

## Building

See [docs/BUILDING.md](docs/BUILDING.md). Releasing: [docs/RELEASE.md](docs/RELEASE.md).

## Licence and privacy

GPL-3.0-or-later: see [LICENSE](LICENSE). Third-party code is listed in [third_party/README.md](third_party/README.md)
(rcheevos, MIT); the app lists every part it is built from under Settings → About DreamBoy. What the app does with your
data: [PRIVACY.md](PRIVACY.md).

The screenshots show free homebrew games: Blind Jump by Evan Bowman (MIT), Beat Beast by afska (MIT) and HEXES by
Eigenlight Arts (MIT).

NES, SNES, Game Boy, Game Boy Color and Game Boy Advance are trademarks of Nintendo. Master System, Game Gear and SG-1000 are
trademarks of Sega. This project is not affiliated with or endorsed by Nintendo or Sega.
