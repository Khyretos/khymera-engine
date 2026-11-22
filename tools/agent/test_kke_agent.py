"""Tests for the agent tools (tools/agent): the commands, the MCP server, the live link client.

    python3 -W error -m unittest discover -s tools/agent -p 'test_*.py'

Nothing here needs a build: running games is covered by the build's own checks
(tools/check_game in CI) and the live link's C++ side by kke_tests (LiveLink.*).
"""

import io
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
import kke_agent  # noqa: E402
import kke_live  # noqa: E402
import kke_mcp  # noqa: E402

ROOT = kke_agent.ROOT


class Projects(unittest.TestCase):
    def test_every_demo_and_game_is_a_project_with_its_program(self):
        ps = {p["name"]: p for p in kke_agent.call("projects")["projects"]}
        self.assertEqual(ps["climb_race"]["target"], "climb_race")
        self.assertEqual(ps["climb_race"]["kind"], "game")
        self.assertEqual(ps["showcase"]["target"], "kke_demo")  # the editor's own program
        self.assertEqual(ps["cloth_demo"]["kind"], "demo")
        self.assertEqual(ps["template"]["target"], "starter_game")  # set(GAME_NAME starter_game)
        # Lua only: runs in its host with its own scripts/ (game.json "host"); a library has no program.
        self.assertEqual(ps["two_d_demo"]["target"], "starter_game")
        self.assertEqual(ps["two_d_demo"]["scripts"], "demos/two_d_demo/scripts")
        self.assertEqual(ps["first_lua_game"]["target"], "kke_demo")
        self.assertTrue(ps["command_kit"]["library"])
        with self.assertRaisesRegex(kke_agent.Fail, "library"):
            kke_agent.need_program(ps["command_kit"])

    def test_a_project_by_name_target_or_without_demo(self):
        self.assertEqual(kke_agent.find_project("cloth")["name"], "cloth_demo")
        self.assertEqual(kke_agent.find_project("kke_demo")["name"], "showcase")
        with self.assertRaises(kke_agent.Fail):
            kke_agent.find_project("no_such_game")

    def test_project_shows_its_docs_and_files_by_kind(self):
        p = kke_agent.call("project", name="climb_race")
        self.assertIn("games/climb_race/README.md", p["docs"])
        self.assertIn("games/climb_race/ClimbRaceModule.cpp", p["files"]["code"])
        self.assertEqual(p["manifest"]["title"], "Climb Race")

    def test_kinds(self):
        self.assertEqual(kke_agent.kind_of("assets/animations/UAL1.fbx"), "animations")
        self.assertEqual(kke_agent.kind_of("assets/synty/Knight.fbx"), "models")
        self.assertEqual(kke_agent.kind_of("games/x/scripts/main.lua"), "scripts")
        self.assertEqual(kke_agent.kind_of("games/x/CMakeLists.txt"), "build")
        self.assertEqual(kke_agent.kind_of("x/hit.ogg"), "sounds")

    def test_target_of_reads_kke_add_game(self):
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d)
            (p / "CMakeLists.txt").write_text("set(GAME_NAME my_game)\nkke_add_game(${GAME_NAME} main.cpp)\n")
            self.assertEqual(kke_agent.target_of(p), "my_game")
            (p / "CMakeLists.txt").write_text("# comment\n  kke_add_game(flying_demo main.cpp)\n")
            self.assertEqual(kke_agent.target_of(p), "flying_demo")


class Files(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory(dir=HERE)
        self.rel = pathlib.Path(self.dir.name).relative_to(ROOT).as_posix()

    def tearDown(self):
        self.dir.cleanup()

    def test_get_and_set_json_by_key(self):
        f = f"{self.rel}/game.json"
        kke_agent.call("write", path=f, text=json.dumps({"title": "A", "modules": ["Input"], "req": {"min": {"vram_mb": 256}}}))
        self.assertEqual(kke_agent.call("get", file=f, key="req.min.vram_mb")["value"], 256)
        self.assertEqual(kke_agent.call("get", file=f, key="modules[0]")["value"], "Input")
        self.assertEqual(kke_agent.call("set", file=f, key="modules[1]", value="Audio")["value"], "Audio")  # [len] adds one
        self.assertEqual(kke_agent.call("set", file=f, key="req.min.vram_mb", value="512")["old"], 256)
        self.assertEqual(kke_agent.call("set", file=f, key="new.deep.flag", value="true")["value"], True)
        kke_agent.call("set", file=f, key="title", delete=True)
        doc = json.loads((ROOT / f).read_text())
        self.assertEqual(doc, {"modules": ["Input", "Audio"], "req": {"min": {"vram_mb": 512}}, "new": {"deep": {"flag": True}}})
        with self.assertRaises(kke_agent.Fail):
            kke_agent.call("get", file=f, key="title")
        with self.assertRaises(kke_agent.Fail):
            kke_agent.call("set", file=f, key="modules[5]", value="1")

    def test_read_a_line_range(self):
        f = f"{self.rel}/a.lua"
        kke_agent.call("write", path=f, text="one\ntwo\nthree\n")
        r = kke_agent.call("read", path=f, start=2, count=1)
        self.assertEqual((r["text"], r["total_lines"]), ("two", 3))

    def test_only_inside_the_engine_folder_and_never_git(self):
        with self.assertRaises(kke_agent.Fail):
            kke_agent.call("read", path="/etc/hostname")
        with self.assertRaises(kke_agent.Fail):
            kke_agent.call("read", path="../outside.txt")
        with self.assertRaises(kke_agent.Fail):
            kke_agent.call("write", path=".git/config", text="x")
        with self.assertRaises(kke_agent.Fail):
            kke_agent.call("write", path="build/x.txt", text="x")


class Manual(unittest.TestCase):
    def test_docs_search_finds_the_page(self):
        hits = kke_agent.call("docs", words="voxel")["hits"]
        self.assertTrue(any(h["file"] == "docs/VOXELS.md" for h in hits), hits)

    def test_the_reference_lists_every_command(self):
        page = (ROOT / "docs" / "AGENT_TOOLS.md").read_text()
        table = kke_agent.markdown()
        self.assertIn(table, page, "docs/AGENT_TOOLS.md is out of date: python3 tools/agent/kke_agent.py help --write-docs")
        for name in kke_agent.OPS:
            self.assertIn(f"`./kke {name}`", page)


class Mcp(unittest.TestCase):
    def talk(self, *msgs):
        inp = io.StringIO("".join(json.dumps(m) + "\n" for m in msgs))
        out = io.StringIO()
        kke_mcp.serve(inp, out)
        return [json.loads(line) for line in out.getvalue().splitlines()]

    def test_initialize_list_and_call(self):
        init, listed, called, missing = self.talk(
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": kke_mcp.PROTOCOL, "capabilities": {}}},
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
            {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "get", "arguments": {"file": "games/climb_race/game.json", "key": "title"}}},
            {"jsonrpc": "2.0", "id": 4, "method": "no/such"})
        self.assertEqual(init["result"]["serverInfo"]["name"], "kke")
        names = [t["name"] for t in listed["result"]["tools"]]
        self.assertEqual(names, list(kke_agent.OPS))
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
        p = subprocess.run([sys.executable, str(HERE / "kke_mcp.py")], input=json.dumps({"jsonrpc": "2.0", "id": 7, "method": "ping"}) + "\n",
                           capture_output=True, text=True, timeout=60)
        self.assertEqual(json.loads(p.stdout), {"jsonrpc": "2.0", "id": 7, "result": {}})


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
        r = kke_live.request("lua", "print(1+1)", port=port)
        t.join(10)
        self.assertEqual(seen, [{"what": "lua", "arg": "print(1+1)"}])
        self.assertEqual((r["ok"], r["output"], r["port"]), (True, ["2"], port))


if __name__ == "__main__":
    unittest.main()
