"""Tests of tools/game_check.py's pure parts: python tools/test_game_check.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import game_check as gc  # noqa: E402

LINE = "m7 | tonc/m7_demo.gba | test | - | - | 60:UP | 1800 | - | - | -"


class ParseList(unittest.TestCase):
    def test_reads_games_and_skips_comments(self):
        games = gc.parse_list(f"# header\n\n{LINE}\n")
        self.assertEqual(len(games), 1)
        self.assertEqual(games[0]["name"], "m7")
        self.assertEqual(games[0]["frames"], 1800)
        self.assertEqual(games[0]["line"], 3)

    def test_refuses_bad_lines(self):
        for bad in ["m7 | x.gba | test", LINE.replace("1800", "0"), LINE.replace("m7 ", "M 7 "),
                    f"{LINE}\n{LINE}"]:
            with self.assertRaises(ValueError):
                gc.parse_list(bad)


class Lists(unittest.TestCase):
    def test_reads_the_public_list_and_the_users_own_and_remembers_each_games_file(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            public, own = Path(d) / "games.txt", Path(d) / "games.local.txt"
            public.write_text(LINE + "\n", encoding="utf-8")
            games = gc.load_lists([public, own])  # no local list: just the public one
            self.assertEqual([g["name"] for g in games], ["m7"])
            own.write_text("# mine\n" + LINE.replace("m7 ", "mine "), encoding="utf-8")
            games = gc.load_lists([public, own])
            self.assertEqual([(g["name"], g["list"], g["line"]) for g in games], [("m7", public, 1), ("mine", own, 2)])
            own.write_text(LINE, encoding="utf-8")  # the same name in both lists
            with self.assertRaises(ValueError):
                gc.load_lists([public, own])


class Keys(unittest.TestCase):
    def test_holds_last_until_the_next_hold(self):
        masks = gc.expand_keys("10:A,20:-", 30)
        self.assertEqual(masks[9], 0)
        self.assertEqual(masks[10], 1)
        self.assertEqual(masks[19], 1)
        self.assertEqual(masks[20], 0)

    def test_taps_repeat_on_top_of_holds(self):
        masks = gc.expand_keys("0:B,0-20/10:START", 30)
        start, b = 1 << 3, 1 << 1
        self.assertEqual(masks[0], b | start)
        self.assertEqual(masks[3], b | start)
        self.assertEqual(masks[4], b)
        self.assertEqual(masks[10], b | start)
        self.assertEqual(masks[20], b)

    def test_a_tap_can_last_longer(self):
        masks = gc.expand_keys("0-40/20/10:CW", 40)
        self.assertEqual(masks[9], 1 << 14)
        self.assertEqual(masks[10], 0)
        self.assertEqual(masks[29], 1 << 14)
        self.assertEqual(masks[30], 0)

    def test_refuses_unknown_buttons_and_bad_ranges(self):
        for bad in ["10:Z", "20-10/5:A", "0-10/0:A", "10", "0-10/5/0:A"]:
            with self.assertRaises(ValueError):
                gc.expand_keys(bad, 30)

    def test_events_mark_each_change(self):
        self.assertEqual(gc.key_events([0, 0, 1, 1 | 64, 0]), "2:A,3:A+UP,4:-")
        self.assertEqual(gc.key_events([0, 0]), "0:-")

    def test_the_rotation_sensor_has_its_own_buttons(self):
        masks = gc.expand_keys("0:CW+A,2:CCW", 3)
        self.assertEqual(masks, [1 | 1 << 14, 1 | 1 << 14, 1 << 15])
        self.assertEqual(gc.key_events(masks), "0:A+CW,2:CCW")


def shots(digests, every=60):
    """(frame, digest, one colour) pictures every `every` frames; digest 'k' means one colour."""
    return [((i + 1) * every, d, d == "k") for i, d in enumerate(digests)]


class Flags(unittest.TestCase):
    def test_a_long_unchanged_picture_while_buttons_change_is_a_freeze(self):
        pics = shots(["a"] * 20 + ["f"] * 15 + ["b"] * 5)  # f from frame 1260 to 2100
        masks = [0] * 2400
        masks[1500] = 1
        self.assertEqual(gc.find_freezes(pics, masks), [(1260, 2100)])

    def test_no_freeze_without_button_changes_or_while_settling_or_when_short(self):
        self.assertEqual(gc.find_freezes(shots(["a"] * 20 + ["f"] * 15 + ["b"] * 5), [0] * 2400), [])
        masks = [0] * 2400
        masks[500] = 1
        self.assertEqual(gc.find_freezes(shots(["f"] * 15 + ["b"] * 25), masks), [])
        masks[1300] = 1
        self.assertEqual(gc.find_freezes(shots(["a"] * 20 + ["f"] * 5 + ["b"] * 15), masks), [])

    def test_a_freeze_that_starts_while_settling_counts_from_the_end_of_settling(self):
        pics = shots(["a"] * 2 + ["f"] * 30)  # f from frame 180 to 1920
        masks = [0] * 2400
        masks[1500] = 1
        self.assertEqual(gc.find_freezes(pics, masks), [(180, 1920)])
        masks = [0] * 2400
        masks[600] = 1  # buttons changed only while settling
        self.assertEqual(gc.find_freezes(pics, masks), [])

    def test_one_colour_for_ten_seconds_is_a_blank_screen(self):
        self.assertEqual(gc.find_blank(shots(["a"] * 3 + ["k"] * 12 + ["b"])), [(240, 900)])
        self.assertEqual(gc.find_blank(shots(["a"] * 3 + ["k"] * 5 + ["b"])), [])


class Runner(unittest.TestCase):
    def test_output_that_is_not_valid_text_is_read_anyway(self):
        text = gc.run_text([sys.executable, "-c", "import sys; sys.stdout.buffer.write(b'PRINT 3 1 1 a\\xf7b\\n')"])
        self.assertEqual(text[0].strip(), "PRINT 3 1 1 a�b")


class Output(unittest.TestCase):
    def test_reads_hashes_and_notes(self):
        out = gc.parse_output("HASH 0123456789abcdef\nAUDIO fedcba9876543210\n"
                              "NOTE bios-call 0000001f 12 3\nNOTE io-unused 000000e0 0 1\n")
        self.assertEqual(out["picture"], "0123456789abcdef")
        self.assertEqual(out["sound"], "fedcba9876543210")
        self.assertEqual(out["notes"][0], {"kind": "bios-call", "detail": "0000001f", "first": 12, "count": 3})
        self.assertEqual(gc.notes_summary(out["notes"]), "bios-call:0000001f io-unused:000000e0")
        self.assertEqual(gc.notes_summary([]), "-")

    def test_reads_the_games_own_messages_and_flags_errors(self):
        out = gc.parse_output("PRINT 1 7229 2 ASSERTION FAILED  FILE=[src/malloc.c]\nPRINT 4 204 1 hello\n")
        self.assertEqual(out["prints"][0], {"level": 1, "first": 7229, "count": 2,
                                            "text": "ASSERTION FAILED  FILE=[src/malloc.c]"})
        self.assertEqual(gc.print_flags(out["prints"]),
                         ["game error (level 1): ASSERTION FAILED  FILE=[src/malloc.c] (frame 7229, 2 times)"])


class GameFiles(unittest.TestCase):
    def test_picks_the_one_game_in_a_zip(self):
        self.assertEqual(gc.game_member(["readme.txt", "game.GBA"]), "game.GBA")
        self.assertEqual(gc.game_member(["a/b/shock.gb", "__MACOSX/shock.gb", "notes.md"]), "a/b/shock.gb")
        self.assertEqual(gc.game_member(["city.gbc"]), "city.gbc")
        self.assertEqual(gc.game_member(["docs/manual.pdf", "Quest (Europe).nes"]), "Quest (Europe).nes")
        self.assertEqual(gc.game_member(["LICENSE", "README.pdf", "quest.sms", "quest.sms.png"]), "quest.sms")
        self.assertEqual(gc.game_member(["quest.GG", "notes.txt"]), "quest.GG")
        self.assertEqual(gc.game_member(["examples/quest_ntsc.sg"]), "examples/quest_ntsc.sg")
        self.assertEqual(gc.game_member(["Quest (v1)/LICENSE", "Quest (v1)/Quest (v1).sfc"]), "Quest (v1)/Quest (v1).sfc")
        self.assertEqual(gc.game_member(["QUEST.SMC", "readme.txt"]), "QUEST.SMC")
        for bad in [["a.gba", "b.gb"], ["readme.txt"], [], ["a.nes", "b.nes"], ["a.sms", "a.gg"], ["a.sg", "b.sg"],
                    ["a.sfc", "b.smc"]]:
            with self.assertRaises(ValueError):
                gc.game_member(bad)

    def test_an_nes_game_keeps_its_name_for_its_tv_system(self):
        self.assertEqual(gc.run_file_name("roms/Quest (Europe).nes"), "Quest (Europe).nes")
        self.assertEqual(gc.run_file_name("x.NES"), "x.NES")
        self.assertEqual(gc.run_file_name("City.GBA"), "game.gba")
        self.assertEqual(gc.run_file_name("a/b/shock.gb"), "game.gb")
        # so does a Master System, Game Gear or SG-1000 game (its TV system and region)
        self.assertEqual(gc.run_file_name("roms/Quest (Europe).sms"), "Quest (Europe).sms")
        self.assertEqual(gc.run_file_name("Quest (Japan).GG"), "Quest (Japan).GG")
        self.assertEqual(gc.run_file_name("quest_ntsc.sg"), "quest_ntsc.sg")
        # and an SNES game (its name decides the TV system when the header is not valid)
        self.assertEqual(gc.run_file_name("roms/Quest (Europe).sfc"), "Quest (Europe).sfc")
        self.assertEqual(gc.run_file_name("QUEST.SMC"), "QUEST.SMC")

    def test_game_boy_games_have_no_shoulder_buttons_or_rotation_sensor(self):
        gc.check_keys("x.gba", [gc.key_mask("L+R+CW"), gc.key_mask("A")])
        gc.check_keys("x.gb", [gc.key_mask("A+B+START+SELECT+UP"), 0])
        gc.check_keys("x.nes", [gc.key_mask("A+B+START+SELECT+UP"), 0])
        for keys in ["L", "R", "CW", "CCW", "A+R", "X", "Y"]:
            for name in ["x.gb", "x.GBC", "x.nes", "x.sms", "x.GG", "x.sg"]:
                with self.assertRaises(ValueError):
                    gc.check_keys(name, [0, gc.key_mask(keys)])
        for keys in ["X", "Y"]:  # the SNES's own buttons: not on a Game Boy Advance
            with self.assertRaises(ValueError):
                gc.check_keys("x.gba", [gc.key_mask(keys)])

    def test_snes_games_have_x_y_l_and_r_but_no_rotation_sensor(self):
        for name in ["x.sfc", "x.SMC"]:
            gc.check_keys(name, [gc.key_mask("A+B+X+Y+L+R+START+SELECT+UP"), 0])
            for keys in ["CW", "CCW"]:
                with self.assertRaises(ValueError):
                    gc.check_keys(name, [gc.key_mask(keys)])
        self.assertEqual(gc.key_events([gc.key_mask("X+Y"), 0]), "0:X+Y,1:-")


if __name__ == "__main__":
    unittest.main()
