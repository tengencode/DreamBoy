#!/usr/bin/env python3
"""Download the test ROMs used by CTest into tests/roms/ (gitignored).

- jsmolka/gba-tests: pinned commit, sizes checked.
- Tonc demos: tonc-bin.zip from coranac.com; only the demos listed in TONC_DEMOS are kept.
- mGBA test suite: suite-latest.zip from mGBA's storage, SHA-256 pinned; suite.gba is kept.
- Homebrew games for the game check (GBA, Game Boy, NES, Master System, Game Gear, SG-1000, SNES): pinned URLs, sizes and SHA-256s (HOMEBREW), in
  tests/roms/homebrew/.
- Game Boy / Game Boy Color test ROMs (milestone 17), in tests/roms/gb/: blargg's test ROMs (a pinned commit of the
  retrio/gb-test-roms collection), the mooneye test suite's prebuilt package, dmg-acid2 and cgb-acid2 with their
  reference pictures. Every one is checked against a pinned SHA-256.
- NES test ROMs (milestone 19), in tests/roms/nes/: a pinned commit of the christopherpow/nes-test-roms collection
  (blargg's ROMs, nestest and its log, and more), checked against a pinned SHA-256; and Holy Mapperel (tepples'
  mapper test, zlib licence) in tests/roms/nes/holy_mapperel/, its pinned release .7z unpacked with bsdtar (Windows'
  own tar.exe; elsewhere install bsdtar / libarchive-tools).
- Master System test ROMs (milestone 20), in tests/roms/sms/: ZEXDOC and ZEXALL in Maxim's Master System port (the
  zip's .sms files into zexall/; GPL-2.0), FluBBa's SMS VDP Test (its .sms into vdptest/) and sverx's SMS Test Suite
  (SMSTestSuite.sms). Each download is checked against a pinned SHA-256.
- SingleStepTests data for the SNES's two processors (milestone 21; MIT), in tests/roms/snes/sst/, converted to one
  test a line (65816.txt, spc700.txt; the format is in sst_lines()): a sample of the 65816 set (the first 128 KiB of
  each of its 512 files, fetched with HTTP Range, only the tests whole in it kept; the four MVN / MVP files whole, as
  a single one of their tests can pass 128 KiB) and the whole SPC700 set (the repository archive). Each set is pinned by the SHA-256 of its sorted "<file> <sha256 of the bytes fetched>" lines.
- SNES test ROMs (milestone 21a), in tests/roms/snes/: gilyon's snes-tests (MIT), undisbeliever's snes-test-roms
  (Zlib) and the 240p Test Suite's NTSC and PAL builds (GPL-2.0), each a release zip pinned by its SHA-256; files
  from PeterLemon's SNES programs (each with its reference .png where it has one) and from a GitHub mirror of higan's
  test-ROM collection (blargg's, Sour's, Jonas Quinn's and others' ROMs and a few READMEs), each fetched at a pinned
  commit and pinned as a set (the SHA-256 of the sorted "<path> <sha256>" lines). Files whose names carry franchise
  words are never fetched.
- SNES chip test ROMs (milestone 21b), in tests/roms/snes/: PeterLemon's Super FX (GSU) programs under
  peterlemon/CHIP/GSU/ (each with its reference .png), at the commit above and pinned as a set; VitorVilela7's SNES
  Speed Test v5.1 (an SA-1 cartridge) in sa1/, its release file pinned by size and SHA-256.
Files that are already present with the right size are not downloaded again.
"""
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "tests/roms"
JSMOLKA_COMMIT = "a7113b67e63f83a9b321696ddd7042ccfad6c881"
JSMOLKA = {  # local name: (path in the repository, size in bytes)
    "arm.gba": ("arm/arm.gba", 8824),
    "thumb.gba": ("thumb/thumb.gba", 3680),
    "memory.gba": ("memory/memory.gba", 2172),
    "bios.gba": ("bios/bios.gba", 1908),
    "hello.gba": ("ppu/hello.gba", 1300),
    "shades.gba": ("ppu/shades.gba", 352),
    "stripes.gba": ("ppu/stripes.gba", 324),
    "sram.gba": ("save/sram.gba", 2084),
    "flash64.gba": ("save/flash64.gba", 3708),
    "flash128.gba": ("save/flash128.gba", 4096),
    "none.gba": ("save/none.gba", 1628),
}
TONC_URL = "http://www.coranac.com/files/tonc-bin.zip"  # the site's HTTPS resets connections; the hash below guards the file
TONC_SIZE = 958346
TONC_SHA256 = "f172fc9308eb030ae8d3479872e9f3521b7f0cae3a64b0cd5f526b7b4b1650ba"  # v1.4.2, 2013-03-24
TONC_DEMOS = [
    "first", "m3_demo", "bm_modes", "pageflip", "obj_demo", "obj_aff", "oacombo", "sbb_reg", "cbb_demo",
    "brin_demo", "sbb_aff", "bld_demo", "win_demo", "mos_demo", "dma_demo", "tmr_demo", "irq_demo",
    "m7_demo", "swi_demo", "snd1_demo",
]
MGBA_SUITE_URL = "https://s3.amazonaws.com/mgba/suite-latest.zip"
MGBA_SUITE_SIZE = 88220
MGBA_SUITE_SHA256 = "b802bb1a08566456f1820d09f8c5362ede30c838297fd05acdf862f1b1e790a5"  # downloaded 2026-09-25
MGBA_SUITE_ROM_SIZE = 524288

# Homebrew games for the game check (milestone 13), downloaded with the user's OK on 2026-10-05; free downloads
# from their authors' GitHub releases, for local testing only (never committed). Each was downloaded twice and
# the copies matched before pinning. local file name (in tests/roms/homebrew/): (URL, size in bytes, SHA-256)
HOMEBREW = {
    "BlindJump.gba": (
        "https://github.com/evanbowman/blind-jump-portable/releases/download/2021.11.20.0/BlindJump.gba",
        16565008, "597d11e93567f14f97ba4bc44bf41691b5e0fbac8dd169e6b559bb9086a1739d"),
    "Skyland.gba": (
        "https://github.com/evanbowman/skyland-gba/releases/download/2022.1.7.0/Skyland.gba",
        3041425, "516f185f206366f9d44ed2df0d8afb2bc0e2f7d3adc2a2ed6e686c6c3eb4ac90"),
    "Google-Dino-Advance.1.1.zip": (
        "https://github.com/fritzem/Google-Dino-GBA/releases/download/1.1/Google-Dino-Advance.1.1.zip",
        50684, "e3a6571294fac02a8585ca53367c8b0b85352277286fc6d61cdc4cd8ede3ca5e"),
    "sym_merged_Jam_Demo.zip": (
        "https://github.com/copyrat90/sym_merged/releases/download/Jam-Demo/sym_merged_Jam_Demo.zip",
        1191228, "b9f670045ad416191431489f0326f04f4560e8eb79838d4d045579b93d0bd628"),
    "voxelburg_jam.zip": (
        "https://github.com/MutantStargoat/voxelburg/releases/download/jam/voxelburg_jam.zip",
        1189517, "e31811acda504a410b10d4824c0f2fc2e48b09c3383348994a9571d89e397b35"),
    "HEXES_jam.gba": (
        "https://github.com/EigenlightArts/HEXES/releases/download/v0.1.1-gbajam22/HEXES_jam.gba",
        4861804, "a308c3e99e6aca1653e17bc7efb8a656e2907033d14845f83ba78d30075be6ad"),
    "Advancetris-0.1.gba": (
        "https://github.com/zniqco/Advancetris/releases/download/0.1/Advancetris-0.1.gba",
        553516, "ba35cc6cbda919d77dd406c0037428036367711050afa464266043a0028f6b94"),
    "Pentris.gba": (
        "https://github.com/andrewbailey/Pentris/releases/download/v1.0/Pentris.gba",
        1161944, "01063cc74939e3cf14c938b89c5c6c685586201b8a376d494ec5ea735bdc8d97"),
    "A-4D-Christmas-0-3.gba": (
        "https://github.com/NotImplementedLife/A-4D-Christmas/releases/download/v0.3/A-4D-Christmas-0-3.gba",
        443980, "d0cd626f2838d7bf43f42ce685c2d0ae67a2cffe0fa173cd45f9950818995953"),
    "Celeste.Classic.v1.2.Homebrew.gba": (
        "https://github.com/JeffRuLz/Celeste-Classic-GBA/releases/download/v1.2/Celeste.Classic.v1.2.Homebrew.gba",
        5418424, "4463620519f9c60a435ef0a6fa2cca123409380881fb0d00c63f2daed0c4f85b"),
    "minicraft-gba_2.0.zip": (
        "https://github.com/Vulcalien/minicraft-gba/releases/download/2.0/minicraft-gba_2.0.zip",
        2041444, "becfd00be700403d61257130322b1798251b3a2de17ba97bf4b14a9390eb34d7"),
    "BeatBeast_jam.gba": (
        "https://github.com/afska/beat-beast/releases/download/v1.1.7/BeatBeast_jam.gba",
        33506864, "2a4986bdf6bd65601f1ae08f471d0aafc3e23d57f594162f77f351a1150e43eb"),
    "dungeon_master.gba": (
        "https://github.com/Maksasj/dungeon_master/releases/download/0.2/main.gba",
        872004, "0ad1222343cc71a27ec22f7e2b78338d90f9b986652be7d857732e5387fb8eb8"),
    "wigly_hunt_-_LD48.gba": (
        "https://github.com/rawbits2010/Wigly-Hunt/releases/download/v0.1/wigly_hunt_-_LD48.gba",
        57692, "f3c4c6bd0d4134d6149602554679d2329a52c885b2822eb4656554734e0fa213"),
    "NotebookAdventure-1-3.gba": (
        "https://github.com/NotImplementedLife/NotebookAdventure/releases/download/v1.3/NotebookAdventure-1-3.gba",
        476392, "944ed052a38f7d01df79bae760f102e5c19527471fc834c8986cb19606fb7e9a"),
    "Healz_jam.gba": (
        "https://github.com/jaswged/Healz_gba_jam/releases/download/v1.0/Healz_jam.gba",
        10800880, "3c129997d50c2ece30f15303fa995944cadde23717c311bcb2e19e6d46eb83c4"),
    "Solar_Guard_GBA_JAM_2021.gba": (
        "https://github.com/Deft-Spade/Solar-Guard/releases/download/GBA-JAM-2021/Solar_Guard_GBA_JAM_2021.gba",
        4272776, "cfd07990e0fa05611fb36b3230d68cea4b65ae11482e822b5b6f97a32a8b88b0"),
    "noonlight_paradox_gba.zip": (
        "https://github.com/zegalur/noonlight-paradox-gba/releases/download/v1.0.0/noonlight_paradox_gba.zip",
        357700, "680cddf9f737cc9fc3dbafa607b67b787dea7cf9040b753ad71cf0373250477b"),
    "chiptrack-0.5.gba": (
        "https://github.com/jturcotte/chiptrack/releases/download/v0.5/chiptrack-0.5.gba",
        444352, "15d7ba294d2c53d605a8ccaa0a9024e00fa5bd9532c273e0e08eae3ce874bd61"),
}


# Game Boy / Game Boy Color test ROMs, downloaded with the user's OK on 2026-11-12 (never committed). Each was
# downloaded twice and the copies matched before pinning.
BLARGG_COMMIT = "c240dd7d700e5c0b00a7bbba52b53e4ee67b5f15"  # github.com/retrio/gb-test-roms
BLARGG_ROMS = 58  # .gb files in it
BLARGG_SHA256 = "bb4d10f439b35800c5cad254f8b653b2240149674a9e14ee9d632bf1c134ccce"  # of the sorted "<path> <sha256 of the file>" lines of those ROMs (GitHub's zip itself may change)
MOONEYE = "mts-20240926-1737-443f6e1"  # gekkio.fi/files/mooneye-test-suite
MOONEYE_SHA256 = "5cf50314cd3d42ec8f423b0a71b9ab6dbfad2386d8d88f03687af1b5b5baba71"  # of the .zip
GB_ACID = {  # local name in tests/roms/gb/acid/: (URL, size in bytes, SHA-256)
    "dmg-acid2.gb": ("https://github.com/mattcurrie/dmg-acid2/releases/download/v1.0/dmg-acid2.gb", 32768,
                     "464e14b7d42e7feea0b7ede42be7071dc88913f75b9ffa444299424b63d1dff1"),
    "dmg-acid2.png": ("https://raw.githubusercontent.com/mattcurrie/dmg-acid2/v1.0/img/reference-dmg.png", 787,
                      "ca966d50895c7efef05838590d148c2cbfd7fba57dab986f25b35b4da71abb57"),
    "cgb-acid2.gbc": ("https://github.com/mattcurrie/cgb-acid2/releases/download/v1.1/cgb-acid2.gbc", 32768,
                      "197fb0bcec544f0400527fc707e0a94f55435974986e6986b424ace5de81720e"),
    "cgb-acid2.png": ("https://raw.githubusercontent.com/mattcurrie/cgb-acid2/v1.1/img/reference.png", 870,
                      "9ea9c262c5383353e77d715d021a0f7c5ccbe438f88082cb225756e50c4fdf01"),
}


# NES test ROMs, downloaded with the user's OK on 2026-12-10 (never committed). Downloaded twice and the copies
# matched before pinning.
NES_COMMIT = "95d8f621ae55cee0d09b91519a8989ae0e64753b"  # github.com/christopherpow/nes-test-roms, 2022-03-02
NES_FILES = 291  # the .nes files in it, and other/nestest.log
NES_SHA256 = "7fc63ca528878f99012745f3109e6b95b7c08f00066677cac234103211641a81"  # of the sorted "<path> <sha256 of the file>" lines of those files
HOLY_MAPPEREL_URL = "https://github.com/pinobatch/holy-mapperel/releases/download/v0.02/holy-mapperel-bin-0.02.7z"
HOLY_MAPPEREL_SHA256 = "70f85671e21f293599baebb662faeb06a4c04e9c9ceb283d96d4197f09e4ce7a"  # the .7z, 17,964 bytes; downloaded twice 2026-12-12
HOLY_MAPPEREL_ROMS = 40  # testroms/*.nes in it


# Homebrew Game Boy / Game Boy Color games for the game check and the speed scenes (milestone 17), downloaded with
# the user's OK on 2026-11-12; free downloads from their authors' GitHub pages, for local testing only (never
# committed). Each was downloaded twice and the copies matched before pinning. They go to tests/roms/homebrew/ too.
HOMEBREW.update({
    "ucity.gbc": (
        "https://github.com/AntonioND/ucity/releases/download/v1.3/ucity.gbc",
        131072, "9422ee2ca7b7ea1d46b58b2a429fff3f354dfd3e732dee1e7ae6220f148ce6e0"),
    "geometrix.gbc": (
        "https://raw.githubusercontent.com/AntonioND/geometrix/v1.0.0/geometrix.gbc",
        32768, "f13575af6bf87003c3eef8c2cab67a49ca6b02aa23ff6a31a38beb96d6eb1795"),
    "libbet.gb": (
        "https://github.com/pinobatch/libbet/releases/download/v0.08/libbet.gb",
        32768, "3607412031c8287cf878299ce96e581e85b852dde703806343b95576fa3ff1a9"),
    "Shock.Lobster.zip": (
        "https://github.com/tbsp/shock-lobster/releases/download/3/Shock.Lobster.zip",
        25337, "44bebcf26ca17a5dc37d9d576cb28c1fd8d3fcb2e11b150c29f6be394d4eed4e"),
    "gb240p.gb": (
        "https://github.com/pinobatch/240p-test-mini/releases/download/v0.23/gb240p.gb",
        32768, "733eb6e7ec0719752ddd5fcda4e715c2f2e20f4ac4bc971c4bd1d49272f9bb04"),
})

# Homebrew NES games for the game check and the speed scenes (milestone 19a), downloaded with the user's OK (given
# with the milestone 19 spec, 2026-12-10); free downloads from their authors' GitHub releases, for local testing only
# (never committed). Each was downloaded twice on 2026-12-13 and the copies matched before pinning. Boards: NROM
# (thwaite, twin_dragons; dabg with CHR-RAM), UxROM (240pee), BNROM / mapper 34 (240pee-bnrom), MMC1 (nova), MMC3
# (famidash). Licences: GPL-3.0 (thwaite, nova), GPL-2.0 (240pee), zlib (twin_dragons, dabg), MIT (famidash).
HOMEBREW.update({
    "thwaite.nes": (
        "https://github.com/pinobatch/thwaite-nes/releases/download/v0.04/thwaite.nes",
        24592, "a2df24d9c9f72e56c2fdc4c703becc47a5700ad0158da8208247635ebeb3779c"),
    "twin_dragons.nes": (
        "https://github.com/Garydos/twin-dragons-nes/releases/download/alpha-v1.0/twin_dragons.nes",
        40976, "dc03a714636b0fd0cf2246475073baba1fcc82ba9d4ac7e55cac5ea8804f0598"),
    "dabg.nes": (
        "https://github.com/NovaSquirrel/DABG/releases/download/v2/dabg.nes",
        32784, "eca79b9d0b546e96c1bc73099e239539fb9c7773ff10a431bb3a9cd6763208ca"),
    "240pee.nes": (
        "https://github.com/pinobatch/240p-test-mini/releases/download/v0.23/240pee.nes",
        65552, "04f01d7372f66ea2befe325b9bd655a9fcc395a31fa46d9466286bb8f9d2e62e"),
    "240pee-bnrom.nes": (
        "https://github.com/pinobatch/240p-test-mini/releases/download/v0.22/240pee-bnrom.nes",
        65552, "c8d5bafa0156685d455943a293919f62c37fccc7d1f85b0eaa868ffad14fbbbf"),
    "nova.nes": (
        "https://github.com/NovaSquirrel/NovaTheSquirrel/releases/download/v1.0.6a/nova.nes",
        262160, "e4780e90b9d1587489bfb797d2ca395be21371ea9262fa9f87f99324ec6960ab"),
    "famidash.nes": (
        "https://github.com/tfdsoft/famidash/releases/download/Demo5/famidash.nes",
        786448, "128910cf18ed312d9623249e32751329cd2696f5f870bbd65cd7ca50cece859d"),
})


# Master System test ROMs (milestone 20), downloaded with the user's OK on 2026-12-13; each was downloaded twice and
# the copies matched before pinning. URL, size in bytes, SHA-256, and the .sms files kept from a zip (into a folder).
SMS_TESTS = {
    "zexall": ("https://github.com/maxim-zhao/zexall-sms/releases/download/v0.21/ZEXALL-SMS-0.21.zip", 52991,
               "704e39402516fba832b923395c7579b617896e1f00d2f036696342ab4b5fde7c", ["zexall.sms", "zexdoc.sms"]),
    "vdptest": ("https://www.smspower.org/uploads/Homebrew/SMSVDPTest-SMS-1.31.zip", 33456,
                "6b8f113e54c084d542ae2f87951451724b4dfa85eae95f3b9a5121e6b1bd1179", ["VDPTEST.sms"]),
    "SMSTestSuite.sms": ("https://github.com/sverx/SMSTestSuite/releases/download/v0.38/SMSTestSuite.sms", 32768,
                         "edbe62071e94cbd10faa51f9035159f36b1b2fae8e3e4bec2a0f20848d877ebb", None),
}


def fetch(url, size=None):
    # coranac.com drops requests carrying Python's default User-Agent. `size`: only the first `size` bytes.
    headers = {"User-Agent": "gba-emulator-fetch/1.0"}
    if size:
        headers["Range"] = f"bytes=0-{size - 1}"
    request = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(request, timeout=60) as response:
        return response.read()


def fetch_jsmolka():
    out_dir = ROOT / "jsmolka"
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, (path, size) in JSMOLKA.items():
        out = out_dir / name
        if out.exists() and out.stat().st_size == size:
            continue
        data = fetch(f"https://raw.githubusercontent.com/jsmolka/gba-tests/{JSMOLKA_COMMIT}/{path}")
        if len(data) != size:
            sys.exit(f"{name}: expected {size} bytes, got {len(data)}")
        out.write_bytes(data)
        print(f"jsmolka/{name}: {len(data)} bytes")


def fetch_tonc():
    out_dir = ROOT / "tonc"
    out_dir.mkdir(parents=True, exist_ok=True)
    if all((out_dir / f"{d}.gba").exists() for d in TONC_DEMOS):
        return
    data = fetch(TONC_URL)
    if len(data) != TONC_SIZE:
        sys.exit(f"tonc-bin.zip: expected {TONC_SIZE} bytes, got {len(data)}")
    if hashlib.sha256(data).hexdigest() != TONC_SHA256:
        sys.exit("tonc-bin.zip: SHA-256 mismatch (the download is plain HTTP; not using it)")
    found = {}
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        roms = [n for n in z.namelist() if n.lower().endswith(".gba")]
        for entry in roms:
            stem = entry.rsplit("/", 1)[-1][:-4]
            if stem.endswith(".mb"):
                stem = stem[:-3]
            if stem in TONC_DEMOS:
                found[stem] = z.read(entry)
    missing = [d for d in TONC_DEMOS if d not in found]
    if missing:
        print("ROMs in the archive:", ", ".join(sorted(roms)))
        sys.exit(f"missing Tonc demos: {', '.join(missing)}")
    for stem in TONC_DEMOS:
        (out_dir / f"{stem}.gba").write_bytes(found[stem])
        print(f"tonc/{stem}.gba: {len(found[stem])} bytes")


def fetch_mgba_suite():
    out = ROOT / "mgba" / "suite.gba"
    if out.exists() and out.stat().st_size == MGBA_SUITE_ROM_SIZE:
        return
    data = fetch(MGBA_SUITE_URL)
    if len(data) != MGBA_SUITE_SIZE or hashlib.sha256(data).hexdigest() != MGBA_SUITE_SHA256:
        sys.exit("suite-latest.zip: size or SHA-256 differs from the pinned file (mGBA replaced it?); not using it")
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        rom = z.read("suite.gba")
    if len(rom) != MGBA_SUITE_ROM_SIZE:
        sys.exit(f"suite.gba: expected {MGBA_SUITE_ROM_SIZE} bytes, got {len(rom)}")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(rom)
    print(f"mgba/suite.gba: {len(rom)} bytes")


# Homebrew for the Master System, Game Gear and SG-1000 (milestone 20; the user OK'd these downloads with the
# milestone 20 spec, 2026-12-13); free downloads from their authors, for local testing only (never committed). Each
# was downloaded twice on 2026-12-14 and the copies matched before pinning. Licences: MIT (Waternet for the Master
# System and the Game Gear, each a zip with its README and licence; River Strike, a zip; Scorched SMS, kept as
# scorched_(Europe).sms so every tool runs it at 50 Hz), GPL-3.0 (Tunnel), LGPL-3.0 (Mojon Twins' SG-1000 games, the
# NTSC builds from a pinned commit of their loves_the_sg1000 repository).
HOMEBREW.update({
    "Waternet.Sega.Master.System.zip": (
        "https://github.com/joyrider3774/waternet/releases/download/v1.0/Waternet.Sega.Master.System.zip",
        4422919, "b0abd1c7ca992709c4a3fcb4fb3e8a0ffaf42aa2fe216784d00d683347ba2581"),
    "Waternet.Sega.Game.Gear.zip": (
        "https://github.com/joyrider3774/waternet/releases/download/v1.0/Waternet.Sega.Game.Gear.zip",
        4955162, "16a06f51168717c252b08687abe6dd5980a4090d5cbe228f5e01d4ed28579fee"),
    "river_strike.0.10.sms.zip": (
        "https://github.com/haroldo-ok/river-strike/releases/download/v0.10/river_strike.0.10.sms.zip",
        19864, "a9bab03f19daa589801405b9a09c9d2b112d7c8f820d5fa3f06f3f195bc56c33"),
    "scorched_(Europe).sms": (
        "https://github.com/haroldo-ok/scorched-sms/releases/download/v1.1.0/scorched-sms.v1.1.0.sms",
        49152, "2b3d393edd1c5d7803eb028484724bcc98e17a82adb8cc0bd3f034292d0f1087"),
    "tunnel.gg": (
        "https://github.com/liamhays/tunnel/releases/download/v1.0/tunnel.gg",
        32768, "becd29c22054b670f78aaed8e7c168c2388bea01d719e041ee77e0f2ff09cb73"),
    "cheril_perils_ntsc.sg": (
        "https://raw.githubusercontent.com/mojontwins/loves_the_sg1000/a25be2647792f3ce03f4af26e124ca8cbefde7ac/"
        "examples/cheril_perils_ntsc.sg",
        49152, "ef6ae32487d47f6aa8e09d7d072b58efe8aa3b6bf76f2449eadf19da132847f7"),
    "jet_paco_ntsc.sg": (
        "https://raw.githubusercontent.com/mojontwins/loves_the_sg1000/a25be2647792f3ce03f4af26e124ca8cbefde7ac/"
        "examples/jet_paco_ntsc.sg",
        49152, "0cbd1429f1cfee4dce0eb5cff524fe56b0f7c5109d30041e196b26786b777580"),
})

# Homebrew SNES games (milestone 21a; the user OK'd these downloads with the milestone 21 spec, 2026-12-17); free
# downloads from their authors, for local testing only (never committed). Each was downloaded twice on 2026-12-18 and
# the copies matched the sums taken while planning. Licences: MIT (Gothicvania Cemetery, Castle Platformer - a zip -,
# Bot Manager - battery RAM -, nesdoug's SNES example 12 - checksum left 0 -), GPL-3.0 (Pink Wall).
HOMEBREW.update({
    "gothicvania.sfc": (
        "https://github.com/donth77/snes-homebrew/releases/download/v1.0.0/gothicvania.sfc",
        524288, "11d32045c69839309490676fe2dd46e3385806f79c8dad279c2d1f4ffa6027df"),
    "Castle.Platformer.v1.04.zip": (
        "https://github.com/undisbeliever/castle_platformer/releases/download/v1.04/Castle.Platformer.v1.04.zip",
        39237, "e75da7af6f3a1bd10c21cf4324d0c4321271ce3b9ef3408b2dc2db9cb05f9159"),
    "PinkWall.sfc": (
        "https://raw.githubusercontent.com/BrunoRNS/pinkwall-showcase/eec1b62f0b1f248b4119ced2cf4ec299ff1f3352/"
        "PinkWall.sfc",
        1048576, "c25a17c65669fe1e42de535790ae2a03176e26b6b8432bfe568ffde824142ddc"),
    "bot-manager.sfc": (
        "https://github.com/waterys419/bot-manager/releases/download/v1.1/bot-manager.sfc",
        524288, "ccd2939364b9eb9c7498144b439e1ca7d08a5b904f614eeda5af76ae2c4dc637"),
    "SNES_12.sfc": (
        "https://raw.githubusercontent.com/nesdoug/SNES_12/ed12169a2c11d5f4e3804339085a6114a9050680/SNES_12.sfc",
        262144, "185b2096ef1055c9ed9ff78828bb24bad3d52f0511530f50cbbb18d1fbb25b34"),
})


def fetch_homebrew():
    out_dir = ROOT / "homebrew"
    out_dir.mkdir(parents=True, exist_ok=True)
    failed = []
    for name, (url, size, sha256) in HOMEBREW.items():
        out = out_dir / name
        if out.exists() and out.stat().st_size == size:
            continue
        try:
            data = fetch(url)
        except OSError as e:
            failed.append(f"{name} ({e})")
            continue
        if len(data) != size or hashlib.sha256(data).hexdigest() != sha256:
            failed.append(f"{name} (size or SHA-256 differs from the pinned file)")
            continue
        out.write_bytes(data)
        print(f"homebrew/{name}: {len(data)} bytes")
    if failed:
        sys.exit("homebrew downloads failed: " + ", ".join(failed))


def check_pin(what, got, pinned):
    if got != pinned:
        sys.exit(f"{what}: SHA-256 {got} differs from the pinned {pinned or '(none yet)'}; not using it")


def fetch_gb_blargg():
    out_dir = ROOT / "gb" / "blargg"
    if (out_dir / ".complete").exists():
        return
    data = fetch(f"https://github.com/retrio/gb-test-roms/archive/{BLARGG_COMMIT}.zip")
    roms = {}
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for entry in z.namelist():
            if entry.lower().endswith(".gb"):
                roms[entry.split("/", 1)[1]] = z.read(entry)  # without the archive's top folder
    lines = "".join(f"{path} {hashlib.sha256(roms[path]).hexdigest()}" + chr(10) for path in sorted(roms))
    if len(roms) != BLARGG_ROMS:
        sys.exit(f"blargg: expected {BLARGG_ROMS} ROMs, found {len(roms)}")
    check_pin("blargg's test ROMs", hashlib.sha256(lines.encode()).hexdigest(), BLARGG_SHA256)
    for path, rom in roms.items():
        if ".." in path.split("/"):
            sys.exit(f"blargg: unsafe path {path}")
        out = out_dir / path
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(rom)
    (out_dir / ".complete").write_text(BLARGG_COMMIT)
    print(f"gb/blargg: {len(roms)} ROMs")


def fetch_nes():
    out_dir = ROOT / "nes"
    if (out_dir / ".complete").exists():
        return
    data = fetch(f"https://github.com/christopherpow/nes-test-roms/archive/{NES_COMMIT}.zip")
    files = {}
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for entry in z.namelist():
            if entry.lower().endswith(".nes") or entry.endswith("/other/nestest.log"):
                files[entry.split("/", 1)[1]] = z.read(entry)  # without the archive's top folder
    lines = "".join(f"{path} {hashlib.sha256(files[path]).hexdigest()}" + chr(10) for path in sorted(files))
    if len(files) != NES_FILES:
        sys.exit(f"NES test ROMs: expected {NES_FILES} files, found {len(files)}")
    check_pin("NES test ROMs", hashlib.sha256(lines.encode()).hexdigest(), NES_SHA256)
    for path, content in files.items():
        if ".." in path.split("/"):
            sys.exit(f"NES test ROMs: unsafe path {path}")
        out = out_dir / path
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(content)
    (out_dir / ".complete").write_text(NES_COMMIT)
    print(f"nes: {len(files)} files")


def bsdtar():
    # Only libarchive's tar reads .7z: Windows ships it as System32\tar.exe (Git Bash's tar is GNU tar).
    windows = Path(os.environ.get("SystemRoot", "C:/Windows")) / "System32" / "tar.exe"
    return str(windows) if windows.exists() else shutil.which("bsdtar") or "tar"


def fetch_holy_mapperel():
    out_dir = ROOT / "nes" / "holy_mapperel"
    if (out_dir / ".complete").exists():
        return
    data = fetch(HOLY_MAPPEREL_URL)
    check_pin("holy-mapperel-bin-0.02.7z", hashlib.sha256(data).hexdigest(), HOLY_MAPPEREL_SHA256)
    with tempfile.TemporaryDirectory() as tmp:
        archive = Path(tmp) / "hm.7z"
        archive.write_bytes(data)
        unpacked = Path(tmp) / "out"
        unpacked.mkdir()
        try:
            subprocess.run([bsdtar(), "-xf", str(archive), "-C", str(unpacked)], check=True)
        except (OSError, subprocess.CalledProcessError) as e:
            sys.exit(f"Holy Mapperel: could not unpack the .7z ({e}); it needs bsdtar (libarchive)")
        roms = sorted((unpacked / "testroms").glob("*.nes"))
        if len(roms) != HOLY_MAPPEREL_ROMS:
            sys.exit(f"Holy Mapperel: expected {HOLY_MAPPEREL_ROMS} ROMs, found {len(roms)}")
        out_dir.mkdir(parents=True, exist_ok=True)
        for rom in roms:
            shutil.copyfile(rom, out_dir / rom.name)
    (out_dir / ".complete").write_text(HOLY_MAPPEREL_SHA256)
    print(f"nes/holy_mapperel: {len(roms)} ROMs")


def fetch_gb_mooneye():
    out_dir = ROOT / "gb" / "mooneye"
    if (out_dir / ".complete").exists():
        return
    data = fetch(f"https://gekkio.fi/files/mooneye-test-suite/{MOONEYE}/{MOONEYE}.zip")
    check_pin(f"{MOONEYE}.zip", hashlib.sha256(data).hexdigest(), MOONEYE_SHA256)
    count = 0
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for entry in z.namelist():
            if not entry.lower().endswith(".gb"):
                continue
            path = entry.split("/", 1)[1]
            if ".." in path.split("/"):
                sys.exit(f"mooneye: unsafe path {path}")
            out = out_dir / path
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(z.read(entry))
            count += 1
    (out_dir / ".complete").write_text(MOONEYE)
    print(f"gb/mooneye: {count} ROMs")


def fetch_gb_acid():
    out_dir = ROOT / "gb" / "acid"
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, (url, size, sha256) in GB_ACID.items():
        out = out_dir / name
        if out.exists() and hashlib.sha256(out.read_bytes()).hexdigest() == sha256:
            continue
        data = fetch(url)
        if size and len(data) != size:
            sys.exit(f"{name}: expected {size} bytes, got {len(data)}")
        check_pin(name, hashlib.sha256(data).hexdigest(), sha256)
        out.write_bytes(data)
        print(f"gb/acid/{name}: {len(data)} bytes")


def fetch_sms():
    out_dir = ROOT / "sms"
    for name, (url, size, sha256, keep) in SMS_TESTS.items():
        targets = [out_dir / name / k for k in keep] if keep else [out_dir / name]
        if all(t.exists() for t in targets):
            continue
        data = fetch(url)
        if len(data) != size:
            sys.exit(f"{name}: expected {size} bytes, got {len(data)}")
        check_pin(name, hashlib.sha256(data).hexdigest(), sha256)
        if keep:
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                for k, t in zip(keep, targets):
                    t.parent.mkdir(parents=True, exist_ok=True)
                    t.write_bytes(z.read(k))
        else:
            out_dir.mkdir(parents=True, exist_ok=True)
            targets[0].write_bytes(data)
        print(f"sms/{name}: {len(data)} bytes")


# SingleStepTests for the SNES (milestone 21a; MIT), downloaded with the user's OK (the milestone 21 spec, 2026-12-17).
# Each set was downloaded twice on 2026-12-17 and the two matched before pinning.
SST_65816_COMMIT = "307c63f5673c8c6b861c52f71ddb89212a227480"  # github.com/SingleStepTests/65816
SST_65816_RANGE = 131072  # bytes taken from the start of each v1/XX.{e,n}.json
SST_65816_WHOLE = ("44", "54")  # MVP and MVN: 200 tests a file, about 11 MB, taken whole
SST_65816_SHA256 = "b9fd357493dee3bab2935dc3a022ed5e443e0c99a1c43052cd8f8bddfa8fc5ed"
SST_SPC700_COMMIT = "67d15f492b2740964abd4efd1229e0ec9c342228"  # github.com/SingleStepTests/spc700
SST_SPC700_SHA256 = "a0d8b5df6f750a68924309059714b37b15bb4854cf14904d88a99de843fc7b01"


def sst_tests(data):
    """The whole tests of a JSON array of tests that may be cut anywhere (a ranged download)."""
    text, decoder = data.decode("utf-8", "replace"), json.JSONDecoder()
    i = text.index("[") + 1
    while True:
        while i < len(text) and text[i] in " \t\r\n,":
            i += 1
        if i >= len(text) or text[i] == "]":
            return
        try:
            test, i = decoder.raw_decode(text, i)
        except json.JSONDecodeError:
            return  # the cut one
        yield test


def sst_lines(blobs, names, regs):
    """One test a line, hex numbers: `name <regs> ; addr=val ... | <regs> ; addr=val ... | cycles`, the name's spaces
    as '_', the registers in `regs` order before and after, `cycles` the number of entries in the test's list
    that are bus cycles: WAI and STP end with an entry with every signal line off (the chip halted), not counted."""
    def side(state):
        return " ".join(f"{state[k]:x}" for k in regs) + " ; " + " ".join(f"{a:x}={v:x}" for a, v in state["ram"])
    for name in names:
        for t in sst_tests(blobs[name]):
            yield f"{t['name'].replace(' ', '_')} {side(t['initial'])} | {side(t['final'])} | {sum(1 for c in t['cycles'] if c[2].strip('-')):x}\n"


def sst_write(out, lines):
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    count = 0
    with open(tmp, "w", newline="\n") as f:
        for line in lines:
            f.write(line)
            count += 1
    tmp.replace(out)
    print(f"snes/sst/{out.name}: {count} tests")


def sst_pin(blobs):
    lines = "".join(f"{n} {hashlib.sha256(blobs[n]).hexdigest()}\n" for n in sorted(blobs))
    return hashlib.sha256(lines.encode()).hexdigest()


def fetch_snes_sst():
    out_dir = ROOT / "snes" / "sst"
    if not (out_dir / "65816.txt").exists():
        base = f"https://raw.githubusercontent.com/SingleStepTests/65816/{SST_65816_COMMIT}/v1/"
        names = [f"{op:02x}.{mode}.json" for op in range(256) for mode in "en"]
        with ThreadPoolExecutor(8) as pool:
            blobs = dict(zip(names, pool.map(lambda n: fetch(base + n, None if n[:2] in SST_65816_WHOLE else SST_65816_RANGE), names)))
        check_pin("SingleStepTests 65816 sample", sst_pin(blobs), SST_65816_SHA256)
        sst_write(out_dir / "65816.txt",
                  sst_lines(blobs, names, ("e", "pc", "s", "p", "a", "x", "y", "dbr", "d", "pbr")))
    if not (out_dir / "spc700.txt").exists():
        data = fetch(f"https://github.com/SingleStepTests/spc700/archive/{SST_SPC700_COMMIT}.zip")
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            blobs = {e.rsplit("/", 1)[1]: z.read(e) for e in z.namelist() if "/v1/" in e and e.endswith(".json")}
        if len(blobs) != 256:
            sys.exit(f"SingleStepTests SPC700: expected 256 files, found {len(blobs)}")
        check_pin("SingleStepTests SPC700", sst_pin(blobs), SST_SPC700_SHA256)
        sst_write(out_dir / "spc700.txt", sst_lines(blobs, sorted(blobs), ("pc", "a", "x", "y", "sp", "psw")))


# SNES test ROMs (milestone 21a), downloaded with the user's OK (the milestone 21 spec, 2026-12-17). The zips'
# SHA-256s were taken while planning and matched again here; the two sets were downloaded twice and the copies
# matched before pinning. folder in tests/roms/snes/: (URL, size in bytes, SHA-256, the endings of the files kept)
SNES_ZIPS = {
    "gilyon": ("https://github.com/gilyon/snes-tests/releases/download/v1.4/snes-tests.zip", 332030,
               "c3a39e15a9f3789fe143e54dfa035c988204576eafacf97df8ff3546a917c5e9", (".sfc", ".txt")),
    "undisbeliever": ("https://github.com/undisbeliever/snes-test-roms/releases/download/v20210217/snes-test-roms-20210217.zip",
                      45715, "00945927bee494317663accaeb21d854b6cdfef674813e6c119877a8eeacb1c4", (".sfc",)),
    "240p": ("https://downloads.sourceforge.net/project/testsuite240p/OldFiles/SNES_SFC/240pSuite-SNES-1.03.zip", 270000,
             "e503ae6ae740a217692ff395f3f31a5f89d365615a28c9644455acb1f0c651c0", (".sfc",)),
    "240p-pal": ("https://downloads.sourceforge.net/project/testsuite240p/OldFiles/SNES_SFC/240pSuite-SNES-PAL-1.03.zip",
                 270008, "d9f42389f2f678f7979f818986a509dd34a6b8b66f2307264bcaa82d904d84f9", (".sfc",)),
}
PETERLEMON_COMMIT = "350b394e86ec5d62f600b5cbf64cdce3721bb6ef"  # github.com/PeterLemon/SNES
# Each program's path without its ending: the .sfc, and the reference .png beside it unless listed in _NO_PNG.
PETERLEMON = (
    [f"CPUTest/CPU/{x}/CPU{x}" for x in "ADC AND ASL BIT BRA CMP DEC EOR INC JMP LDR LSR MOV MSC ORA PHL PSR RET ROL "
                                         "ROR SBC STR TRN".split()]
    + [f"CPUTest/SPC700/{x}/SPC700{x}" for x in "ADC AND DEC EOR INC ORA SBC".split()]
    + [f"BANK/{x}/BANK{x}" for x in "HiROMFastROM HiROMSlowROM LoROMFastROM LoROMSlowROM WRAM".split()]
    + ["HelloWorld/HelloWorld", "INPUT/ControllerLatency/ControllerLatency"]
    + [f"PPU/BGMAP/8x8/2BPP/8x8BG{n}Map2BPP32x328PAL/8x8BG{n}Map2BPP32x328PAL" for n in "1234"]
    + ["PPU/BGMAP/8x8/4BPP/8x8BGMap4BPP32x328PAL/8x8BGMap4BPP32x328PAL"]
    + [f"PPU/BGMAP/8x8/8BPP/{x}/8x8BGMap8BPP{x}" for x in "32x32 32x64 64x32 64x64".split()]
    + ["PPU/BGMAP/8x8/8BPP/TileFlip/8x8BGMapTileFlip"]
    + [f"PPU/HDMA/{x}/{x}" for x in "RedSpaceHDMA RedSpace9BitHDMA RedSpaceIndirectHDMA Mode7HDMA WaveHDMA "
                                      "HiColor64PerTileRow HiColor128PerTileRow HiColor64PerTileRowPseudoHiRes".split()]
    + [f"PPU/Mode7/{x}/{x}" for x in ("RotZoom", "Perspective")]
    + ["PPU/Mosaic/Mode3/MosaicMode3", "PPU/Mosaic/Mode5/MosaicMode5", "PPU/Rings/Rings", "PPU/GreenSpace/GreenSpace"]
    + [f"PPU/Window/{x}/{x}" for x in ("WindowHDMA", "WindowMultiHDMA")]
    + [f"PPU/Interlace/{x}/{x}" for x in ("InterlaceFont", "InterlaceScroll")]
    + ["PlotLine/Mode7/PlotLineMode7", "PlotPixel/Mode7/PlotPixelMode7", "Compress/LZ77/LZ77WRAMGFX/LZ77WRAMGFX"]
    + [f"SPC700/{x}/{x}" for x in "PlayNoise PitchMod PlayBRRSample Twinkle ItaloTest".split()])
PETERLEMON_NO_PNG = {f"PPU/BGMAP/8x8/8BPP/{x}/8x8BGMap8BPP{x}" for x in "32x32 32x64 64x32 64x64".split()} | {
    "PPU/HDMA/RedSpaceHDMA/RedSpaceHDMA", "PPU/HDMA/RedSpaceIndirectHDMA/RedSpaceIndirectHDMA"} | {
    f"SPC700/{x}/{x}" for x in "PlayNoise PitchMod PlayBRRSample Twinkle ItaloTest".split()}
PETERLEMON_SHA256 = "d1766fdab53ceaeb9dccc91e03280cb91a204e00d1e1dc136ee6270523d7bc57"  # 135 files, 4,022,839 bytes
HIGAN_COMMIT = "8223a0807f2b467a9923bbe455917c51d10aa26e"  # github.com/peteward44/higan-snes-test-roms
JQ = "jonasquinn-test-roms/"
HIGAN = (
    [f"blargg-spc-6/{x}.sfc" for x in ("spc_smp", "spc_timer", "spc_mem_access_times", "spc_dsp6")]
    + [f"{JQ}snes_adc_sbc/{x}.smc" for x in ("test_adc", "test_adc_16", "test_sbc", "test_sbc_16")]
    + [f"{JQ}muldiv_tests/{x}.smc" for x in ("mul_behavior", "div_behavior", "mul_timing", "div_timing")]
    + [f"{JQ}test_math/test_math.sfc"]
    + [f"{JQ}snestest_082506/test_{x}.smc" for x in ("dma", "hdma", "irq", "nmi", "oam", "vram", "dot_timing")]
    + [f"{JQ}test_dmavalid_v01/test_dmavalid.smc", f"{JQ}test_hdmasync/test_hdmasync.smc",
       f"{JQ}test_hdma/test_hdmatiming.smc"]
    + [f"Sour/SnesTests/{x}" for x in ("op_timing_test/op_timing_test_v2.sfc", "dma_irq_test/dma_irq_test.sfc",
                                        "timing_test/timing_test.sfc", "README.md", "dma_irq_test/README.md")]
    + ["Motive-test-ROMs/SplitScreen.sfc", "Motive-test-ROMs/HblankEmuTest.sfc", "Motive-test-ROMs/README.md"]
    + [f"93143-hblank-dma-vram/{x}" for x in ("hvdma.sfc", "hvdma_max.sfc", "expected-output.jpg", "README.md")])
HIGAN_SHA256 = "931c8e93a4bf70edb0f474926dbdb2f5e28a465e0f9b82c00ca48726073acc80"  # 35 files, 4,893,433 bytes


def fetch_snes_set(name, base, paths, pinned, out_dir):
    if (out_dir / ".complete").exists():
        return
    with ThreadPoolExecutor(8) as pool:
        blobs = dict(zip(paths, pool.map(lambda p: fetch(base + p), paths)))
    check_pin(name, sst_pin(blobs), pinned)
    for path, data in blobs.items():
        if ".." in path.split("/"):
            sys.exit(f"{name}: unsafe path {path}")
        out = out_dir / path
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
    (out_dir / ".complete").write_text(pinned)
    print(f"snes/{out_dir.name}: {len(blobs)} files")


def fetch_snes():
    out_dir = ROOT / "snes"
    for name, (url, size, sha256, endings) in SNES_ZIPS.items():
        folder = out_dir / name.split("-")[0]
        marker = folder / f".{name}"
        if marker.exists():
            continue
        data = fetch(url)
        if len(data) != size:
            sys.exit(f"{name}: expected {size} bytes, got {len(data)}")
        check_pin(name, hashlib.sha256(data).hexdigest(), sha256)
        folder.mkdir(parents=True, exist_ok=True)
        kept = 0
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            for entry in z.namelist():
                base = entry.rsplit("/", 1)[-1]
                if base and base.lower().endswith(endings):
                    (folder / base).write_bytes(z.read(entry))
                    kept += 1
        marker.write_text(sha256)
        print(f"snes/{folder.name}: {kept} files from {name}")
    paths = [p + e for p in PETERLEMON for e in (".sfc", ".png") if e == ".sfc" or p not in PETERLEMON_NO_PNG]
    fetch_snes_set("PeterLemon's SNES programs", f"https://raw.githubusercontent.com/PeterLemon/SNES/{PETERLEMON_COMMIT}/",
                   paths, PETERLEMON_SHA256, out_dir / "peterlemon")
    fetch_snes_set("higan's test-ROM collection",
                   f"https://raw.githubusercontent.com/peteward44/higan-snes-test-roms/{HIGAN_COMMIT}/", HIGAN,
                   HIGAN_SHA256, out_dir / "higan")


# Milestone 21b: the Super FX and SA-1 test material (OK'd by the user 2026-12-19).
PETERLEMON_GSU = (
    [f"GSUTest/{x}/GSU{x}" for x in "ADC ADD AND ASR BIC CACHEINJECT CMP DEC DIV2 FMULT HIB IBT INC IWT LMULT LOB LSR "
                                      "MERGE MOVE MOVES MULT NOT OR ROL ROR SBC SEX SUB SWAP UMULT XOR".split()]
    + [f"{d}/{k}/{h}/GSU{d}{h}{k}" for d in ("2BPP", "4BPP", "8BPP") for k in ("FillPoly", "PlotLine", "PlotPixel")
       for h in ("256x128", "256x160", "256x192")])
PETERLEMON_GSU_SHA256 = "96c297daba8ae0a0e29597f35332a3f1d80ccc9c626a90626476d5debfa04354"  # 116 files, 2,056,645 bytes
SA1_SPEED_TEST = ("https://github.com/VitorVilela7/SnesSpeedTest/releases/download/v5.1/speed_test_v51.sfc", 65536,
                  "21c24e4b0ec2cb32eeba25c5311aa39bd3228fc1327d2719c0b88671884c2541")  # github.com/VitorVilela7/SnesSpeedTest, repository at 475a1b87a35bfcbe1b96ddf5042c73bbd5ed297e


def fetch_snes_chips():
    out_dir = ROOT / "snes"
    fetch_snes_set("PeterLemon's GSU programs",
                   f"https://raw.githubusercontent.com/PeterLemon/SNES/{PETERLEMON_COMMIT}/CHIP/GSU/",
                   [p + e for p in PETERLEMON_GSU for e in (".sfc", ".png")], PETERLEMON_GSU_SHA256,
                   out_dir / "peterlemon" / "CHIP" / "GSU")
    url, size, sha256 = SA1_SPEED_TEST
    out = out_dir / "sa1" / url.rsplit("/", 1)[-1]
    if out.exists() and out.stat().st_size == size:
        return
    data = fetch(url)
    if len(data) != size:
        sys.exit(f"{out.name}: expected {size} bytes, got {len(data)}")
    check_pin(out.name, hashlib.sha256(data).hexdigest(), sha256)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    print(f"snes/sa1/{out.name}: {len(data)} bytes")


def main():
    fetch_snes_sst()
    fetch_snes()
    fetch_snes_chips()
    fetch_sms()
    fetch_gb_acid()
    fetch_gb_blargg()
    fetch_gb_mooneye()
    fetch_nes()
    fetch_holy_mapperel()
    fetch_jsmolka()
    fetch_mgba_suite()
    fetch_homebrew()
    try:
        fetch_tonc()
    except OSError as e:  # coranac.com sometimes resets every connection; the jsmolka ROMs are still usable
        sys.exit(f"Tonc download failed ({e}); the jsmolka ROMs are ready, run this again later for Tonc")
    print("test ROMs ready")


if __name__ == "__main__":
    main()
