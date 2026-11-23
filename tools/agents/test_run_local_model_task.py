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

    def test_a_500_from_the_server_is_asked_again_and_then_the_run_goes_on(self):
        import io, urllib.error
        calls = {"n": 0}

        def chat(cfg, messages, tools, timeout):
            calls["n"] += 1
            if calls["n"] <= 2:
                raise urllib.error.HTTPError("http://x", 500, "bad", {}, io.BytesIO(b'{"error": "XML syntax error"}'))
            self.assertTrue(messages[-1]["content"].startswith("Your last tool call could not be read"))
            self.assertEqual(sum(1 for m in messages if m.get("content") == r.RETRY_NOTE), 1)
            return {"role": "assistant", "content": "done"}
        self.assertEqual(r.run(Args(), chat_fn=chat), 0)
        self.assertEqual(calls["n"], 3)

    def test_a_500_that_keeps_coming_stops_the_run(self):
        import io, urllib.error

        def chat(*x):
            raise urllib.error.HTTPError("http://x", 500, "bad", {}, io.BytesIO(b"{}"))
        self.assertEqual(r.run(Args(max_steps=20), chat_fn=chat), 2)

    def test_finds_one_after_the_other_in_one_file_are_told_to_list_the_symbols(self):
        g = r.Guard()
        said = [g.check("find", {"text": f"b3Name{i}", "path": "box3d/types.h"}) for i in range(6)]
        self.assertIsNone(said[3])
        self.assertIn("symbols", said[4])
        self.assertIsNone(g.check("read", {"path": "a.h"}))
        self.assertIsNone(g.check("find", {"text": "x", "path": "box3d/types.h"}))

    def test_find_in_the_wrong_file_says_where_the_text_is_in_the_folder(self):
        import kke_mcp
        res = kke_mcp.call_tool("find", {"text": "registerPhysicsBackend", "path": "engine/include/kke/Window.h"})
        st = res["structuredContent"]
        self.assertEqual(st["matches"], 0)
        self.assertIn("other files of engine/include/kke", st["note"])
        self.assertTrue(any("PhysicsBackend.h" in m for m in st["found_elsewhere"]))

    def test_symbols_lists_what_a_header_defines(self):
        import kke_mcp
        res = kke_mcp.call_tool("symbols", {"path": "engine/include/kke/PhysicsBackend.h", "text": "registerPhysicsBackend"})
        self.assertTrue(any("registerPhysicsBackend" in m for m in res["structuredContent"]["found"]))

    def test_two_turned_away_calls_in_a_row_end_the_run(self):
        call = {"role": "assistant", "content": "", "tool_calls": [{"id": "1", "function": {"name": "projects", "arguments": "{}"}}]}
        a = Args(max_steps=50)
        self.assertEqual(r.run(a, chat_fn=lambda *x: dict(call)), 4)
        run = next(pathlib.Path(a.log_dir).iterdir())
        n = sum(1 for l in (run / "run.jsonl").read_text().splitlines() if json.loads(l)["kind"] == "tool_call")
        self.assertEqual(n, 5)  # three that ran, the fourth and fifth refused: then it stops

    def test_no_address_is_written_in_the_defaults(self):
        self.assertTrue(r.settings()["url"].startswith("http://localhost"))


if __name__ == "__main__":
    unittest.main()
