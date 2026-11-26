"""simple_yaml: the assistant's config is read without PyYAML (the play folder's Python has none)."""
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import simple_yaml  # noqa: E402

HERE = pathlib.Path(__file__).resolve().parent


class SimpleYaml(unittest.TestCase):
    def test_the_example_config_reads_without_pyyaml(self):
        cfg = simple_yaml.loads((HERE / "assistant.example.yaml").read_text(encoding="utf-8"))
        self.assertEqual(cfg["name"], "My assistant")
        self.assertEqual(cfg["models"][0]["provider"], "ollama")
        self.assertEqual(cfg["models"][0]["roles"], ["chat"])
        self.assertEqual(cfg["models"][0]["requestBudgetKB"], 60)
        self.assertEqual(cfg["models"][1]["temperature"], 0.2)
        self.assertEqual(cfg["mcpServers"], [])
        self.assertEqual(cfg["confirm"], "ask")

    def test_the_same_as_pyyaml_where_it_is_installed(self):
        try:
            import yaml
        except ImportError:
            self.skipTest("no PyYAML here")
        text = (HERE / "assistant.example.yaml").read_text(encoding="utf-8")
        self.assertEqual(simple_yaml.loads(text), yaml.safe_load(text))

    def test_scalars_lists_maps_and_text_blocks(self):
        text = (
            "a: 1\nb: -2.5\nc: true\nd: ~\ne: 'it''s'\nf: \"tab\\there\"\ng: http://x/v1   # a comment\n"
            "h: {x: 1, y: [a, b]}\nlist:\n- one\n- k: v\n  k2: 2\n- [1, 2]\nrules: |\n  line one\n  line two\n"
            "long: a value that\n  goes on\nfold: >-\n  one\n  two\n"
        )
        self.assertEqual(simple_yaml.loads(text), {
            "a": 1, "b": -2.5, "c": True, "d": None, "e": "it's", "f": "tab\there", "g": "http://x/v1",
            "h": {"x": 1, "y": ["a", "b"]}, "list": ["one", {"k": "v", "k2": 2}, [1, 2]],
            "rules": "line one\nline two\n", "long": "a value that goes on", "fold": "one two"})

    def test_written_and_read_back_the_same(self):
        cfg = {"name": "Mine: yes", "models": [{"name": "Q", "roles": ["chat"], "n": 3, "key": None}], "speech": [], "x": "#1"}
        self.assertEqual(simple_yaml.loads(simple_yaml.dumps(cfg)), cfg)

    def test_a_mistake_names_its_line(self):
        with self.assertRaisesRegex(simple_yaml.YamlError, "line 2"):
            simple_yaml.loads("a: 1\n\tb: 2\n")
        with self.assertRaisesRegex(simple_yaml.YamlError, "line 1"):
            simple_yaml.loads("a: &x 1\n")


if __name__ == "__main__":
    unittest.main()
