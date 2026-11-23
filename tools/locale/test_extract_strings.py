#!/usr/bin/env python3
"""extract_strings.py finds the words of a game and what its language files lack."""
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract_strings as x  # noqa: E402


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


class ExtractStrings(unittest.TestCase):
    def test_rml_text_and_attributes_are_found_and_bindings_and_styles_are_not(self):
        words, keys = x.scan_rml(
            '<rml><head><title>Doc</title><style>.a { color: red; }</style></head><body>'
            '<div class="a" data-attr-style="w > 1">Score: {{ score }}</div><p title="Hint">Press start</p>'
            '<span>@menu.start</span><span>1234</span></body></rml>')
        self.assertEqual(words, {"Score:", "Hint", "Press start"})
        self.assertEqual(keys, {"menu.start"})

    def test_lua_and_cpp_calls_are_found(self):
        self.assertEqual(x.scan_code('ui.text(a, "b", loc.tr("greeting", {name = n})) loc.plural(\'coins\', 3)', x.LUA_CALL),
                         {"greeting", "coins"})
        self.assertEqual(x.scan_code('auto s = Localization::get().tr("menu.start"); l.plural("coins", n);', x.CPP_CALL),
                         {"menu.start", "coins"})

    def test_nested_keys_and_plural_forms_flatten(self):
        flat = x.flatten({"menu": {"start": "Start"}, "coins": {"one": "{n} coin", "other": "{n} coins"}})
        self.assertEqual(flat["menu.start"], "Start")
        self.assertEqual(flat["coins"]["other"], "{n} coins")

    def test_placeholders_skip_escaped_braces(self):
        self.assertEqual(x.placeholders("Hi {name}, {{literal}} {n}"), {"{name}", "{n}"})

    def test_a_game_with_a_missing_key_a_lost_placeholder_and_a_gap_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            engine = os.path.join(tmp, "engine_locales")
            game = os.path.join(tmp, "game")
            write(os.path.join(engine, "en.json"), json.dumps({"language": "en", "strings": {"greeting": "Hello {name}"}}))
            write(os.path.join(engine, "nl.json"), json.dumps({"language": "nl", "strings": {"greeting": "Hallo"}}))
            write(os.path.join(game, "scripts", "a.lua"), 'ui.text(c, "t", loc.tr("greeting")) loc.tr("farewell")')
            write(os.path.join(game, "ui", "hud.rml"), "<rml><body><p>Play</p></body></rml>")
            write(os.path.join(game, "locales", "en.json"), json.dumps({"language": "en", "strings": {"old": "Old"}}))
            errors, untranslated, unused, needed = x.report(game, engine)
            self.assertIn("key 'farewell' is used but English has no entry for it", errors)
            self.assertTrue(any("nl: 'greeting' has placeholders []" in e for e in errors))
            self.assertIn("nl: 'Play'", untranslated)
            self.assertEqual(len(unused), 1)
            self.assertEqual(needed["greeting"], "Hello {name}")

    def test_plural_forms_without_other_are_not_forms_so_the_key_is_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            engine = os.path.join(tmp, "e")
            write(os.path.join(engine, "en.json"), json.dumps({"language": "en", "strings": {"coins": {"one": "a", "other": "b"}}}))
            write(os.path.join(engine, "nl.json"), json.dumps({"language": "nl", "strings": {"coins": {"one": "een"}}}))
            game = os.path.join(tmp, "game")
            write(os.path.join(game, "a.lua"), 'loc.plural("coins", 2)')
            _e, untranslated, _n, _need = x.report(game, engine)
            self.assertIn("nl: 'coins'", untranslated)  # the loader reads {"one": ...} as the key coins.one

    def test_the_engines_own_words_have_no_errors(self):
        errors, _u, _n, _need = x.report(os.path.join(x.ROOT, "games", "tennis"))
        self.assertEqual(errors, [])


if __name__ == "__main__":
    unittest.main()
