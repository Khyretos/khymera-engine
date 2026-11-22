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

    def test_no_address_is_written_in_the_defaults(self):
        self.assertTrue(r.settings()["url"].startswith("http://localhost"))


if __name__ == "__main__":
    unittest.main()
