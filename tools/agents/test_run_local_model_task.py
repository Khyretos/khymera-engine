import json, pathlib, sys, tempfile, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import run_local_model_task as r


class Args:
    def __init__(self, **kw):
        self.task, self.prompt, self.guide = None, "say hi", str(r.ROOT / "docs" / "BACKEND-MODULE-GUIDE.md")
        self.max_steps, self.timeout, self.dry_run = 5, 5, False
        self.log_dir = tempfile.mkdtemp()
        self.__dict__.update(kw)


class RunnerTest(unittest.TestCase):
    def test_tool_call_then_final_answer_is_logged(self):
        replies = iter([
            {"role": "assistant", "content": "", "tool_calls": [{"id": "1", "function": {"name": "projects", "arguments": "{}"}}]},
            {"role": "assistant", "content": "done"}])
        a = Args()
        self.assertEqual(r.run(a, chat_fn=lambda *x: next(replies)), 0)
        run = next(pathlib.Path(a.log_dir).iterdir())
        kinds = [json.loads(l)["kind"] for l in (run / "run.jsonl").read_text().splitlines()]
        self.assertEqual(kinds, ["start", "user", "tool_call", "tool_result", "assistant", "finished"])

    def test_step_cap_stops_a_model_that_never_finishes(self):
        loop = {"role": "assistant", "content": "", "tool_calls": [{"id": "1", "function": {"name": "nosuchtool", "arguments": "{}"}}]}
        self.assertEqual(r.run(Args(max_steps=3), chat_fn=lambda *x: loop), 3)

    def test_dry_run_calls_nothing(self):
        self.assertEqual(r.run(Args(dry_run=True), chat_fn=None), 0)

    def test_old_tool_output_is_trimmed_but_the_guide_is_kept(self):
        msgs = [{"role": "system", "content": "s"}, {"role": "user", "content": "g" * 3000}]
        msgs += [{"role": "tool", "content": "x" * 5000} for _ in range(8)]
        self.assertTrue(r.trim(msgs, 16384))
        self.assertEqual(len(msgs[1]["content"]), 3000)
        self.assertLess(len(msgs[2]["content"]), 400)
        self.assertEqual(len(msgs[-1]["content"]), 5000)

    def test_a_long_file_is_cut_at_a_line_and_says_where_to_go_on(self):
        text = "\n".join(f"line {i} " + "x" * 40 for i in range(1, 400))
        res = {"content": [{"type": "text", "text": json.dumps({"start": 1, "total_lines": 399, "text": text})}],
               "structuredContent": {"path": "a.txt", "start": 1, "total_lines": 399, "text": text}}
        out = json.loads(r.shorten(res))
        self.assertIn("Read on from line", out["note"])
        self.assertEqual(out["shown_to_line"], out["lines"])
        self.assertLessEqual(len(r.shorten(res)), r.MAX_RESULT + 400)

    def test_the_same_call_four_times_is_answered_with_what_it_got(self):
        g = r.Guard()
        for _ in range(3):
            self.assertIsNone(g.check("find", {"text": "x"}))
            g.remember("find", {"text": "x"}, "RESULT")
        refused = g.check("find", {"text": "x"})
        self.assertIn("You already have this", refused)
        self.assertIn("RESULT", refused)
        self.assertIsNone(g.check("find", {"text": "y"}))

    def test_paging_one_file_again_and_again_is_told_to_use_find(self):
        g = r.Guard()
        said = [g.check("read", {"path": "engine/CMakeLists.txt", "start": 1 + 100 * i}) for i in range(10)]
        self.assertIsNone(said[7])
        self.assertIn("find <text> engine/CMakeLists.txt", said[8])

    def test_find_reaches_the_line_the_run_got_stuck_on(self):
        import kke_mcp
        res = kke_mcp.call_tool("find", {"text": "KKE_ENABLE_JOLT", "path": "engine/CMakeLists.txt"})
        self.assertFalse(res["isError"])
        self.assertTrue(any(m.startswith("engine/CMakeLists.txt:") for m in res["structuredContent"]["found"]))

    def test_no_address_is_written_in_the_defaults(self):
        self.assertTrue(r.settings()["url"].startswith("http://localhost"))


if __name__ == "__main__":
    unittest.main()
