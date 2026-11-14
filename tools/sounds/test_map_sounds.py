#!/usr/bin/env python3
"""Tests of tools/sounds/map_sounds.py's matching (task 145b).

    python3 -W error -m unittest discover -s tools/sounds -p 'test_*.py'   (CI)

They run on a made-up index shaped like the one map_sounds.py writes
(no sound files needed), with the real rules in sound_rules.json where a
test says so: the wrong picks of the first run must stay fixed.
"""

import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import map_sounds as m  # noqa: E402


def words(path):
    toks = m.tokens(path)
    return toks, " " + " ".join(toks)


def has(path, word):
    toks, joined = words(path)
    return m.has_word(toks, joined, word)


def pack(*files, licences=()):
    return {"source": "x.zip", "kind": "zip", "licences": list(licences),
            "files": [{"path": p, "bytes": 1, "seconds": s} for p, s in files]}


class WholeWords(unittest.TestCase):
    def test_a_word_inside_another_word_is_not_that_word(self):
        self.assertFalse(has("lolurio/WAV/UI SFX_FEEDBACK_Positive.wav", "back"))
        self.assertFalse(has("Tom/Spells/Fireball 1.wav", "ball"))
        self.assertFalse(has("400 Sounds Pack/Environment/door_knock.wav", "iron"))
        self.assertFalse(has("400 Sounds Pack/Materials/aluminium_can_pick_up.wav", "plant"))
        self.assertTrue(has("JDSherbert/Back - 1.wav", "back"))

    def test_common_endings_are_the_same_word(self):
        self.assertTrue(has("NOX/Footsteps_Rock_Walk_01.wav", "footstep"))
        self.assertTrue(has("Horror/Glass Breaking_bottle.ogg", "break"))
        self.assertTrue(has("400/water_dripping.wav", "drip"))
        self.assertTrue(has("Horror/Debris_crumbling.ogg", "crumble"))
        self.assertTrue(has("Horror/Rainy_Downtown.ogg", "rain"))
        self.assertFalse(has("NOX/Footsteps_Rock_Walk_01.wav", "foot"))

    def test_short_words_are_only_themselves(self):
        self.assertTrue(has("400 Sounds Pack/UI/toggle_on.wav", "on"))
        self.assertFalse(has("400 Sounds Pack/UI/toggle_ons.wav", "on"))

    def test_phrases_and_capitals(self):
        self.assertTrue(has("Guns/Machine Gun_burst.wav", "machine gun"))
        self.assertEqual(m.tokens("GUNAuto_Assault Rifle"), ["gun", "auto", "assault", "rifle"])
        self.assertEqual(m.tokens("LASRGun_Plasma"), ["lasr", "gun", "plasma"])


class MusicPacks(unittest.TestCase):
    def test_music_packs_by_name_and_licence(self):
        self.assertTrue(m.is_music_pack("10 Ambient Tracks Music Pack", {}, {}))
        self.assertTrue(m.is_music_pack("Loops ogg", {}, {}))
        self.assertTrue(m.is_music_pack("LOFI", {}, {}))
        self.assertTrue(m.is_music_pack("Fantasy RPG Pack", {"licences": ["AlkaKrab Music License Info.pdf"]}, {}))
        self.assertFalse(m.is_music_pack("Free Fantasy SFX Pack By TomMusic", {}, {}))
        self.assertFalse(m.is_music_pack("400 Sounds Pack", {}, {}))
        self.assertFalse(m.is_music_pack("Essentials_Series_NOX_SOUND", {}, {}))

    def test_an_ambience_never_comes_from_a_music_pack(self):
        doc = {"defaults": {"max": 1, "minSeconds": 0, "maxSeconds": 900},
               "rules": [{"event": "ambience.night_crickets", "all": [["night"]], "max": 1, "minSeconds": 10, "maxSeconds": 900,
                          "prefer": ["ambience", "loop"]}]}
        packs = {"10 Ambient Tracks Music Pack": pack(("Loops/wav/2. Nightshade Ambience Loop.wav", 348.0)),
                 "Essentials_Series_NOX_SOUND": pack(("Nature/Ambiance_Night_Loop_Stereo.wav", 30.0))}
        _results, events, _used, music = m.build_mapping(doc, packs)
        self.assertEqual(events["ambience.night_crickets"]["files"], ["Essentials_Series_NOX_SOUND/Nature/Ambiance_Night_Loop_Stereo.wav"])
        self.assertIn("10 Ambient Tracks Music Pack", music)


class Picking(unittest.TestCase):
    def test_one_sound_in_several_formats_counts_once(self):
        doc = {"defaults": {"max": 6, "minSeconds": 0, "maxSeconds": 4}, "rules": [{"event": "ui.error", "all": [["error"]]}]}
        packs = {"JDSherbert": pack(("Mono/ogg/Error - 1.ogg", 0.8), ("Stereo/wav (HD)/Error - 1.wav", 0.8),
                                    ("Mono/mp3/Error - 1.mp3", 0.8), ("Stereo/ogg/Error - 2.ogg", 0.8))}
        _r, events, _u, _m = m.build_mapping(doc, packs)
        self.assertEqual(sorted(m.same_sound(f) for f in events["ui.error"]["files"]), ["error1", "error2"])

    def test_an_excluded_pack_is_never_picked(self):
        doc = {"defaults": {"max": 1, "minSeconds": 0, "maxSeconds": 900}, "excludePacks": ["free-ambience-loops-audio"],
               "rules": [{"event": "ambience.rain", "all": [["rain"]], "max": 1}]}
        packs = {"free-ambience-loops-audio": pack(("steady-rain-loop.wav", 10.0))}
        _r, events, _u, _m = m.build_mapping(doc, packs)
        self.assertNotIn("ambience.rain", events)

    def test_fallback_borrows_another_events_files_and_says_so(self):
        doc = {"defaults": {"max": 2, "minSeconds": 0, "maxSeconds": 900},
               "rules": [{"event": "ambience.night_crickets", "all": [["night"]]},
                         {"event": "ambience.town_night", "all": [["town"], ["night"]], "fallback": ["ambience.night_crickets"]}]}
        packs = {"NOX": pack(("Ambiance_Night_Loop.wav", 30.0))}
        _r, events, _u, _m = m.build_mapping(doc, packs)
        self.assertEqual(events["ambience.town_night"]["files"], ["NOX/Ambiance_Night_Loop.wav"])
        self.assertEqual(events["ambience.town_night"]["borrowed"], "ambience.night_crickets")

    def test_a_pinned_file_comes_first(self):
        doc = {"defaults": {"max": 1, "minSeconds": 0, "maxSeconds": 4},
               "rules": [{"event": "impact", "all": [["thud"]], "files": ["400 sounds pack/materials/wood_small_drop.wav"]}]}
        packs = {"400 Sounds Pack": pack(("Materials/wood_small_drop.wav", 0.5), ("Weapons/harsh_thud.wav", 0.5))}
        _r, events, _u, _m = m.build_mapping(doc, packs)
        self.assertEqual(events["impact"]["files"], ["400 Sounds Pack/Materials/wood_small_drop.wav"])

    def test_credits_name_only_the_packs_that_ask(self):
        doc = {"packLicences": {"lolurio Free Cozy Game UI SFX Pack": {"licence": "CC BY 4.0", "ship": "packed", "credit": "UI Sound Effects by lolurio"},
                                "Essentials_Series_NOX_SOUND": {"licence": "CC0", "ship": "packed"}}}
        lines = m.credits_text({"lolurio Free Cozy Game UI SFX Pack", "Essentials_Series_NOX_SOUND"}, {}, doc)
        self.assertEqual(lines, ["- UI Sound Effects by lolurio (CC BY 4.0)"])
        self.assertEqual(m.pack_licence(doc, "400 Sounds Pack", {})["ship"], "check")


class TheRealRules(unittest.TestCase):
    """The first run's wrong picks (TASKS.md 145b) on file names from Kees's packs."""

    @classmethod
    def setUpClass(cls):
        with open(os.path.join(HERE, "sound_rules.json"), encoding="utf-8") as f:
            cls.doc = json.load(f)
        cls.packs = {
            "lolurio Free Cozy Game UI SFX Pack": pack(("WAV/UI SFX_FEEDBACK_Positive.wav", 0.8), ("WAV/UI SFX_MENU_Hover.wav", 0.2)),
            "JDSherbert - Ultimate UI SFX Pack (FREE)": pack(("Mono/ogg/JDSherbert - Ultimate UI SFX Pack - Cancel - 1.ogg", 0.9)),
            "Free Fantasy SFX Pack By TomMusic": pack(
                ("WAV Files/SFX/Attacks/Bow Attacks Hits and Blocks/Bow Impact Hit 1.wav", 1.0),
                ("WAV Files/SFX/Attacks/Sword Attacks Hits and Blocks/Sword Impact Hit 1.wav", 0.5),
                ("WAV Files/SFX/Spells/Fireball 1.wav", 1.2),
                ("WAV Files/BGS Loops/Forest Night/Forest Night.wav", 60.0)),
            "400 Sounds Pack": pack(("Materials/wood_small_drop.wav", 0.5), ("Materials/cardboard_drop.wav", 1.0),
                                    ("Materials/aluminium_can_pick_up.wav", 0.4), ("Materials/cardboard_pick_up.wav", 1.0),
                                    ("Materials/glass_ping_small.wav", 0.7), ("Items/tennis_ball_bounce_1.wav", 0.3)),
            "Shapeforms Audio Free Sound Effects": pack(("The Mint/AUDIO/Coins_Bottlecaps_Drop.wav", 0.9)),
            "Essentials_Series_NOX_SOUND": pack(("Footsteps_Grass/Foley_Grass/Footsteps_Grass_Tall_Movement_01.wav", 1.3),
                                                ("Nature/Ambiance_Wind_Calm_Loop_Stereo.wav", 29.9)),
            "10 Ambient Tracks Music Pack": pack(("Loops/wav/2. Nightshade.wav", 348.0), ("Loops/wav/5. Whisperwind.wav", 325.2)),
            "free-ambience-loops-audio": pack(("steady-rain-loop.wav", 10.0), ("city-night-loop.wav", 9.9)),
        }
        _r, cls.events, _u, cls.music = m.build_mapping(cls.doc, cls.packs)

    def files(self, event):
        return self.events.get(event, {}).get("files", [])

    def test_back_is_not_feedback(self):
        self.assertFalse(any("FEEDBACK" in f for f in self.files("ui.back")))
        self.assertTrue(any("Cancel" in f for f in self.files("ui.back")))

    def test_the_generic_impact_is_not_bows_and_swords(self):
        self.assertTrue(self.files("impact"))
        self.assertFalse(any("Bow" in f or "Sword" in f for f in self.files("impact")))

    def test_glass_is_not_coins(self):
        self.assertFalse(any("Coin" in f for f in self.files("impact.glass")))
        self.assertIn("400 Sounds Pack/Materials/glass_ping_small.wav", self.files("impact.glass"))

    def test_picking_a_flower_is_not_cans_and_cardboard(self):
        self.assertFalse(any("can" in m.tokens(f) or "cardboard" in m.tokens(f) for f in self.files("plant.pick")))
        self.assertTrue(any("Grass_Tall_Movement" in f for f in self.files("plant.pick")))

    def test_rubber_is_not_a_fireball(self):
        self.assertFalse(any("Fireball" in f for f in self.files("impact.rubber")))

    def test_ambience_is_never_music_nor_generated(self):
        for ev, e in self.events.items():
            if ev.startswith("music."):  # a music event plays tracks (music.dungeon)
                continue
            for f in e["files"]:
                self.assertFalse(f.startswith("10 Ambient Tracks Music Pack/"), (ev, f))
                self.assertFalse(f.startswith("free-ambience-loops-audio/"), (ev, f))
        self.assertEqual(self.files("ambience.wind_soft"), ["Essentials_Series_NOX_SOUND/Nature/Ambiance_Wind_Calm_Loop_Stereo.wav"])
        self.assertEqual(self.files("ambience.night_crickets"), ["Free Fantasy SFX Pack By TomMusic/WAV Files/BGS Loops/Forest Night/Forest Night.wav"])
        self.assertNotIn("ambience.rain", self.events)

    def test_the_rules_credit_the_cc_by_packs(self):
        credits = "\n".join(m.credits_text(set(self.doc["packLicences"]) - {"//"}, {}, self.doc))
        for who in ("lolurio", "Helton Yan", "JDSherbert"):
            self.assertIn(who, credits)
        self.assertEqual(m.pack_licence(self.doc, "Shapeforms Audio Free Sound Effects", {})["ship"], "packed")


if __name__ == "__main__":
    unittest.main()
