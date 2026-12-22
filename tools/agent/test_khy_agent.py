"""Tests for the agent tools (tools/agent): the commands, the MCP server, the live link client.

    python3 -W error -m unittest discover -s tools/agent -p 'test_*.py'

Nothing here needs a build: running games is covered by the build's own checks
(tools/check_game in CI) and the live link's C++ side by khy_tests (LiveLink.*).
"""

import io
import os
import shutil
import json
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
import unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import khy_agent  # noqa: E402
import khy_live  # noqa: E402
import khy_mcp  # noqa: E402

ROOT = khy_agent.ROOT


class Launcher(unittest.TestCase):
    def test_every_operation_can_be_typed_after_khy(self):
        """docs/AGENT_TOOLS.md lists them all as ./khy NAME; 25 of the 47 answered "no program 'export'" (22 Dec 2026)."""
        script = (ROOT / "tools" / "launcher" / "khy.sh").read_text(encoding="utf-8").replace("\\\n", " ")
        typed = set()
        for line in script[script.index('case "$cmd" in\neditor)'):].splitlines():
            if ")" in line and not line.startswith(("\t\t", " ")):
                typed.update(w.strip() for w in line.split(")")[0].split("|"))
        self.assertEqual([op for op in khy_agent.OPS if op not in typed], [])


class Editing(unittest.TestCase):
    def setUp(self):
        self.dir = ROOT / "runs" / "agent_test_edit"
        self.dir.mkdir(parents=True, exist_ok=True)
        self.rel = "runs/agent_test_edit/a.txt"
        (ROOT / self.rel).write_text("".join(f"line {i} of the file, long enough to count\n" for i in range(1, 80)))

    def tearDown(self):
        import shutil
        shutil.rmtree(self.dir, ignore_errors=True)

    def test_write_that_would_lose_most_of_a_long_file_is_refused(self):
        before = (ROOT / self.rel).read_text()
        with self.assertRaisesRegex(khy_agent.Fail, "refused.*WHOLE file"):
            khy_agent.call("write", path=self.rel, text="# short\n")
        self.assertEqual((ROOT / self.rel).read_text(), before)
        khy_agent.call("write", path=self.rel, text="# short\n", replace=True)
        self.assertEqual((ROOT / self.rel).read_text(), "# short\n")

    def test_edit_needs_the_old_text_exactly_once(self):
        khy_agent.call("edit", path=self.rel, old="line 5 of the file", new="LINE FIVE")
        self.assertIn("LINE FIVE, long enough", (ROOT / self.rel).read_text())
        with self.assertRaisesRegex(khy_agent.Fail, "79 times|exactly once"):
            khy_agent.call("edit", path=self.rel, old="of the file", new="x")
        with self.assertRaisesRegex(khy_agent.Fail, "0 times"):
            khy_agent.call("edit", path=self.rel, old="not in it", new="x")

    def test_insert_append_and_replace_lines(self):
        khy_agent.call("insert", path=self.rel, line=1, text="top")
        khy_agent.call("append", path=self.rel, text="bottom")
        khy_agent.call("replace_lines", path=self.rel, start=2, end=3, text="two lines\nbecome two")
        lines = (ROOT / self.rel).read_text().splitlines()
        self.assertEqual(lines[0], "top")
        self.assertEqual(lines[1:3], ["two lines", "become two"])
        self.assertEqual(lines[-1], "bottom")
        self.assertEqual(len(lines), 80 + 1)
        with self.assertRaisesRegex(khy_agent.Fail, "lines"):
            khy_agent.call("replace_lines", path=self.rel, start=5, end=999, text="")

    def test_a_check_is_found_by_any_of_its_names_and_run_does_not_take_it(self):
        for n in ("layer", "check_layer", "check-layer.py", "tools/ci/check_layer.py"):
            self.assertEqual(khy_agent.check_name(n), "layer")
        self.assertEqual(khy_agent.check_name("credits"), "credits")  # every tools/ci/check_*.py is one
        with self.assertRaisesRegex(khy_agent.Fail, "is a check, not a project: run  check layer"):
            khy_agent.find_project("check_layer")


class Projects(unittest.TestCase):
    def test_every_demo_and_game_is_a_project_with_its_program(self):
        ps = {p["name"]: p for p in khy_agent.call("projects")["projects"]}
        self.assertEqual(ps["climb_race"]["target"], "climb_race")
        self.assertEqual(ps["climb_race"]["kind"], "game")
        self.assertEqual(ps["showcase"]["target"], "khy_demo")  # the editor's own program
        self.assertEqual(ps["cloth_demo"]["kind"], "demo")
        self.assertEqual(ps["template"]["target"], "starter_game")  # set(GAME_NAME starter_game)
        # Lua only: runs in its host with its own scripts/ (game.json "host"); a library has no program.
        self.assertEqual(ps["two_d_demo"]["target"], "starter_game")
        self.assertEqual(ps["two_d_demo"]["scripts"], "demos/two_d_demo/scripts")
        self.assertEqual(ps["first_lua_game"]["target"], "khy_demo")
        self.assertTrue(ps["command_kit"]["library"])
        with self.assertRaisesRegex(khy_agent.Fail, "library"):
            khy_agent.need_program(ps["command_kit"])

    def test_a_project_by_name_target_or_without_demo(self):
        self.assertEqual(khy_agent.find_project("cloth")["name"], "cloth_demo")
        self.assertEqual(khy_agent.find_project("khy_demo")["name"], "showcase")
        with self.assertRaises(khy_agent.Fail):
            khy_agent.find_project("no_such_game")

    def test_project_shows_its_docs_and_files_by_kind(self):
        p = khy_agent.call("project", name="climb_race")
        self.assertIn("games/climb_race/README.md", p["docs"])
        self.assertIn("games/climb_race/ClimbRaceModule.cpp", p["files"]["code"])
        self.assertEqual(p["manifest"]["title"], "Climb Race")

    def test_kinds(self):
        self.assertEqual(khy_agent.kind_of("assets/animations/UAL1.fbx"), "animations")
        self.assertEqual(khy_agent.kind_of("assets/synty/Knight.fbx"), "models")
        self.assertEqual(khy_agent.kind_of("games/x/scripts/main.lua"), "scripts")
        self.assertEqual(khy_agent.kind_of("games/x/CMakeLists.txt"), "build")
        self.assertEqual(khy_agent.kind_of("x/hit.ogg"), "sounds")

    def test_target_of_reads_khy_add_game(self):
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d)
            (p / "CMakeLists.txt").write_text("set(GAME_NAME my_game)\nkhy_add_game(${GAME_NAME} main.cpp)\n")
            self.assertEqual(khy_agent.target_of(p), "my_game")
            (p / "CMakeLists.txt").write_text("# comment\n  khy_add_game(flying_demo main.cpp)\n")
            self.assertEqual(khy_agent.target_of(p), "flying_demo")


class Files(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory(dir=HERE)
        self.rel = pathlib.Path(self.dir.name).relative_to(ROOT).as_posix()

    def tearDown(self):
        self.dir.cleanup()

    def test_wrong_calls_say_what_is_right(self):
        # G134 step 2 (the person's battle_test chat): each of these stopped the assistant with a bare "no such" answer.
        with self.assertRaises(khy_agent.Fail) as e:
            khy_agent.call("get", file="games/x/game.json", key="title", view="x")
        self.assertIn("unknown argument(s) view; it takes file, key", str(e.exception))
        with self.assertRaises(khy_agent.Fail) as e:
            khy_agent.call("files", name="build/bin_no_such_folder")
        self.assertIn("no such folder in the engine folder (the built programs are in", str(e.exception))
        self.assertNotIn("no project", str(e.exception))
        with self.assertRaises(khy_agent.Fail) as e:
            khy_agent.call("find", text="x", path="cmake_no_such_path")
        self.assertIn("leave it out to search the whole engine folder", str(e.exception))

    def test_an_open_project_outside_the_engine_folder_is_allowed(self):
        with tempfile.TemporaryDirectory() as tmp:
            game = pathlib.Path(tmp) / "Game"
            game.mkdir()
            other = pathlib.Path(tmp) / "Other"
            other.mkdir()
            try:
                with self.assertRaises(khy_agent.Fail):
                    khy_agent.call("write", path=str(game / "a.lua"), text="x")
                khy_agent.allow_project(game)
                khy_agent.call("write", path=str(game / "a.lua"), text="x")
                self.assertEqual((game / "a.lua").read_text(), "x")
                for bad in (other / "a.lua", game / ".git" / "config"):
                    with self.assertRaises(khy_agent.Fail, msg=str(bad)):
                        khy_agent.call("write", path=str(bad), text="x")
            finally:
                khy_agent.forget_projects()

    def test_get_and_set_json_by_key(self):
        f = f"{self.rel}/game.json"
        khy_agent.call("write", path=f, text=json.dumps({"title": "A", "modules": ["Input"], "req": {"min": {"vram_mb": 256}}}))
        self.assertEqual(khy_agent.call("get", file=f, key="req.min.vram_mb")["value"], 256)
        self.assertEqual(khy_agent.call("get", file=f, key="modules[0]")["value"], "Input")
        self.assertEqual(khy_agent.call("set", file=f, key="modules[1]", value="Audio")["value"], "Audio")  # [len] adds one
        self.assertEqual(khy_agent.call("set", file=f, key="req.min.vram_mb", value="512")["old"], 256)
        self.assertEqual(khy_agent.call("set", file=f, key="new.deep.flag", value="true")["value"], True)
        khy_agent.call("set", file=f, key="title", delete=True)
        doc = json.loads((ROOT / f).read_text())
        self.assertEqual(doc, {"modules": ["Input", "Audio"], "req": {"min": {"vram_mb": 512}}, "new": {"deep": {"flag": True}}})
        with self.assertRaises(khy_agent.Fail):
            khy_agent.call("get", file=f, key="title")
        with self.assertRaises(khy_agent.Fail):
            khy_agent.call("set", file=f, key="modules[5]", value="1")

    def test_read_a_line_range(self):
        f = f"{self.rel}/a.lua"
        khy_agent.call("write", path=f, text="one\ntwo\nthree\n")
        r = khy_agent.call("read", path=f, start=2, count=1)
        self.assertEqual((r["text"], r["total_lines"]), ("two", 3))

    def test_only_inside_the_engine_folder_and_never_git(self):
        with self.assertRaises(khy_agent.Fail):
            khy_agent.call("read", path="/etc/hostname")
        with self.assertRaises(khy_agent.Fail):
            khy_agent.call("read", path="../outside.txt")
        with self.assertRaises(khy_agent.Fail):
            khy_agent.call("write", path=".git/config", text="x")
        with self.assertRaises(khy_agent.Fail):
            khy_agent.call("write", path="build/x.txt", text="x")


class DesignDocs(unittest.TestCase):
    """A project's own design documents (op design): Kees 2026-12-08, the assistant reads them to build what is missing."""

    def project(self, files):
        d = pathlib.Path(tempfile.mkdtemp(prefix="khy-design-")) / "my_game"
        for name, text in files.items():
            (d / name).parent.mkdir(parents=True, exist_ok=True)
            (d / name).write_bytes(text) if isinstance(text, bytes) else (d / name).write_text(text)
        old = os.environ.get("KHY_OPEN_PROJECT")
        os.environ["KHY_OPEN_PROJECT"] = str(d)
        self.addCleanup(lambda: os.environ.pop("KHY_OPEN_PROJECT") if old is None else os.environ.update(KHY_OPEN_PROJECT=old))
        self.addCleanup(shutil.rmtree, d.parent, True)
        return d

    def test_lists_pages_sections_and_pictures(self):
        d = self.project({"game.json": '{"title": "My Game"}', "README.md": "# My game\n\n## Run\n",
                          "docs/design.md": "# The plan\n\n## Tools\n\n![the shop](pics/shop.png)\n\n## Story\n",
                          "docs/pics/shop.png": b"\x89PNG\r\n"})
        r = khy_agent.call("design", name=str(d))
        page = next(x for x in r["pages"] if x["file"].endswith("docs/design.md"))
        self.assertEqual(page["title"], "The plan")
        self.assertEqual(page["sections"], ["Tools", "Story"])
        self.assertTrue(page["pictures"][0].endswith("docs/pics/shop.png"), page)
        self.assertTrue(r["pictures"][0].endswith("docs/pics/shop.png"), r)

    def test_words_find_the_section(self):
        d = self.project({"game.json": "{}", "docs/tools.md": "# Tools\n\n## Magnet\n\nThe magnet pulls nails within 2 m.\n"})
        hits = khy_agent.call("design", name=str(d), words="magnet nails")["hits"]
        self.assertEqual(hits[0]["section"], "Magnet")
        self.assertTrue(hits[0]["file"].endswith("docs/tools.md"))

    def test_no_docs_says_where_they_go(self):
        d = self.project({"game.json": "{}"})
        r = khy_agent.call("design", name=str(d))
        self.assertEqual(r["pages"], [])
        self.assertIn("docs", r["hint"])


class Manual(unittest.TestCase):
    def test_docs_search_finds_the_page(self):
        hits = khy_agent.call("docs", words="voxel")["hits"]
        self.assertTrue(any(h["file"] == "docs/VOXELS.md" for h in hits), hits)

    def test_docs_search_finds_a_function_only_lua_has(self):
        # carry.materialAt is in no docs/*.md page: only docs/api/lua/carry.yaml knows it (TD-20)
        hits = khy_agent.call("docs", words="materialAt")["hits"]
        self.assertTrue(any(h["file"] == "docs/api/lua/carry.yaml" for h in hits), hits)

    def test_the_reference_lists_every_command(self):
        page = (ROOT / "docs" / "AGENT_TOOLS.md").read_text()
        table = khy_agent.markdown()
        self.assertIn(table, page, "docs/AGENT_TOOLS.md is out of date: python3 tools/agent/khy_agent.py help --write-docs")
        for name in khy_agent.OPS:
            self.assertIn(f"`./khy {name}`", page)


class Mcp(unittest.TestCase):
    def talk(self, *msgs):
        inp = io.StringIO("".join(json.dumps(m) + "\n" for m in msgs))
        out = io.StringIO()
        khy_mcp.serve(inp, out)
        return [json.loads(line) for line in out.getvalue().splitlines()]

    def test_initialize_list_and_call(self):
        init, listed, called, missing = self.talk(
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": khy_mcp.PROTOCOL, "capabilities": {}}},
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
            {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "get", "arguments": {"file": "games/climb_race/game.json", "key": "title"}}},
            {"jsonrpc": "2.0", "id": 4, "method": "no/such"})
        self.assertEqual(init["result"]["serverInfo"]["name"], "khy")
        names = [t["name"] for t in listed["result"]["tools"]]
        self.assertEqual(names, list(khy_agent.OPS))
        run = next(t for t in listed["result"]["tools"] if t["name"] == "run")
        self.assertEqual(run["inputSchema"]["required"], ["name"])
        self.assertEqual(run["inputSchema"]["properties"]["frames"]["type"], "integer")
        self.assertEqual(run["inputSchema"]["properties"]["editor"]["type"], "boolean")
        self.assertEqual(run["inputSchema"]["properties"]["env"]["type"], "array")
        self.assertEqual(called["result"]["structuredContent"]["value"], "Climb Race")
        self.assertFalse(called["result"]["isError"])
        self.assertEqual(missing["error"]["code"], -32601)

    def test_a_failure_is_a_tool_error_not_a_crash(self):
        (r,) = self.talk({"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": "project", "arguments": {"name": "nope"}}})
        self.assertTrue(r["result"]["isError"])
        self.assertIn("no project", r["result"]["structuredContent"]["error"])

    def test_the_server_runs_as_a_program(self):
        p = subprocess.run([sys.executable, str(HERE / "khy_mcp.py")], input=json.dumps({"jsonrpc": "2.0", "id": 7, "method": "ping"}) + "\n",
                           capture_output=True, text=True, timeout=60)
        self.assertEqual(json.loads(p.stdout), {"jsonrpc": "2.0", "id": 7, "result": {}})


class BuildFolder(unittest.TestCase):
    """build/ may be a link to another disk: its files are still readable, never writable."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.disk = pathlib.Path(self.tmp.name).resolve()
        hdr = self.disk / "_deps" / "box3d-src" / "include" / "box3d"
        hdr.mkdir(parents=True)
        (hdr / "box3d.h").write_text("void b3CreateWorld(void);\n")
        self.old = khy_agent.os.environ.get("KHY_BUILD")
        khy_agent.os.environ["KHY_BUILD"] = str(self.disk)

    def tearDown(self):
        if self.old is None:
            khy_agent.os.environ.pop("KHY_BUILD", None)
        else:
            khy_agent.os.environ["KHY_BUILD"] = self.old
        self.tmp.cleanup()

    def test_read_find_symbols_under_build(self):
        h = self.disk / "_deps" / "box3d-src" / "include" / "box3d" / "box3d.h"
        self.assertEqual(khy_agent.inside_repo(str(h)), h)
        a = khy_agent.argparse.Namespace(text="b3CreateWorld", path=str(self.disk / "_deps"), regex=False, case=False, limit=5)
        self.assertEqual(khy_agent.op_find(a)["matches"], 1)

    def test_write_under_build_refused(self):
        with self.assertRaises(khy_agent.Fail):
            khy_agent.inside_repo(str(self.disk / "x.h"), write=True)

    def test_refusal_says_what_to_do(self):
        with self.assertRaises(khy_agent.Fail) as c:
            khy_agent.inside_repo("/etc/passwd")
        msg = str(c.exception)
        self.assertIn(str(self.disk), msg)
        self.assertIn("_deps", msg)
        self.assertIn("find", msg)


class Live(unittest.TestCase):
    def test_a_request_is_one_line_each_way(self):
        srv = socket.socket()
        srv.bind(("127.0.0.1", 0))
        srv.listen(1)
        port = srv.getsockname()[1]
        seen = []

        def serve():
            c, _ = srv.accept()
            with c:
                data = b""
                while not data.endswith(b"\n"):
                    data += c.recv(4096)
                seen.append(json.loads(data))
                c.sendall(b'{"ok":true,"output":["2"]}\n')
            srv.close()

        t = threading.Thread(target=serve)
        t.start()
        r = khy_live.request("lua", "print(1+1)", port=port)
        t.join(10)
        self.assertEqual(seen, [{"what": "lua", "arg": "print(1+1)"}])
        self.assertEqual((r["ok"], r["output"], r["port"]), (True, ["2"], port))


if __name__ == "__main__":
    unittest.main()
