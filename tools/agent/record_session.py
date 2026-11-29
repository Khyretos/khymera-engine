#!/usr/bin/env python3
"""Records an AI agent's session with the engine, as proof that the tools work end to end (task 227).

    python3 tools/agent/record_session.py OUT_DIR [--headless] [--project voxel_demo]

It is an MCP client: it starts the khy MCP server (tools/agent/khy_mcp.py) and does what an agent does, one
tool call at a time: reads the manual, lists the projects, looks at one, runs it, takes a picture, opens the
editor on its Projects page, works in it over the live link (Lua, editor commands, problems, a picture; the
Assets view: a model picked, its forward axis set, a grip added),
opens a second project from it the way a double-click does, and closes both. Every call and its answer go
to OUT_DIR/session.jsonl and OUT_DIR/session.md; the pictures to OUT_DIR/. On a desktop it uses the real
screen and GPU; --headless runs it all in Xvfb with software Vulkan.
"""

import argparse
import base64
import json
import os
import pathlib
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.dont_write_bytecode = True


class Client:
    def __init__(self, out, env):
        self.proc = subprocess.Popen([sys.executable, str(HERE / "khy_mcp.py")], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     text=True, env=env, cwd=ROOT)
        self.next = 0
        self.out = out
        self.log = open(out / "session.jsonl", "w")
        self.md = open(out / "session.md", "w")
        self.md.write("# Agent session (tools/agent/record_session.py)\n\nAn MCP client talking to `./khy mcp`, one tool call at a time.\n\n")
        self.shots = 0

    def rpc(self, method, params=None):
        self.next += 1
        msg = {"jsonrpc": "2.0", "id": self.next, "method": method, "params": params or {}}
        self.proc.stdin.write(json.dumps(msg) + "\n")
        self.proc.stdin.flush()
        reply = json.loads(self.proc.stdout.readline())
        self.log.write(json.dumps({"request": msg, "reply": reply}) + "\n")
        self.log.flush()
        return reply

    def tool(self, why, tool, /, **args):
        name = tool
        t0 = time.monotonic()
        r = self.rpc("tools/call", {"name": name, "arguments": args})["result"]
        took = time.monotonic() - t0
        data = r.get("structuredContent", {})
        pictures = []
        for c in r["content"]:
            if c["type"] == "image":
                self.shots += 1
                p = self.out / f"{self.shots:02d}-{name}.png"
                p.write_bytes(base64.b64decode(c["data"]))
                pictures.append(p.name)
        text = json.dumps(data, indent=1, ensure_ascii=False)
        if len(text) > 2500:
            text = text[:2500] + "\n... (cut; the whole answer is in session.jsonl)"
        self.md.write(f"## {why}\n\n`{name}` {json.dumps(args, ensure_ascii=False)}  ({took:.1f} s, {'error' if r['isError'] else 'ok'})\n\n"
                      f"```json\n{text}\n```\n\n")
        for p in pictures:
            self.md.write(f"![{p}]({p})\n\n")
        self.md.flush()
        print(f"{'FAIL' if r['isError'] else 'ok  '} {name} {args} ({took:.1f} s)", flush=True)
        return data

    def close(self):
        self.proc.stdin.close()
        self.proc.wait(10)


def wait_for(client, count, seconds=180):
    """Until `count` programs answer on the live link."""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        sys.path.insert(0, str(HERE))
        import khy_live  # noqa: E402
        found = khy_live.open_ports()
        if len(found) >= count:
            return found
        time.sleep(2)
    return []


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("--headless", action="store_true")
    ap.add_argument("--project", default="voxel_demo")
    a = ap.parse_args()
    out = pathlib.Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, KHY_FULL_SPEED_IN_BACKGROUND="1", KHY_SKIP_INTRO="1", KHY_MAIN_MENU="0")
    xvfb = None
    if a.headless:
        sys.path.insert(0, str(ROOT / "tools" / "runner"))
        import xdisplay  # noqa: E402
        xvfb = xdisplay.Xvfb()
        env.update(xdisplay.headless_env(), DISPLAY=xvfb.name, SDL_VIDEODRIVER="x11")
        os.environ.update(env)
    env["XDG_DATA_HOME"] = str(out / "prefs")  # the editor's saved layout stays out of the person's own
    os.environ["XDG_DATA_HOME"] = env["XDG_DATA_HOME"]
    c = Client(out, env)
    try:
        init = c.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "record_session", "version": "1"}})
        c.md.write(f"Server: {init['result']['serverInfo']}. It tells the agent:\n\n> " + init["result"]["instructions"].replace("\n", "\n> ") + "\n\n")
        tools = c.rpc("tools/list")["result"]["tools"]
        c.md.write(f"{len(tools)} tools: " + ", ".join(t["name"] for t in tools) + "\n\n")
        p = a.project
        c.tool("Read the manual first: how do I make a mini Minecraft?", "docs", words="voxel minecraft", limit=5)
        c.tool("Which projects are there", "projects")
        c.tool("Look at one project", "project", name=p)
        c.tool("Read a value from its manifest", "get", file=f"games/{p}/game.json" if (ROOT / "games" / p).exists() else f"demos/{p}/game.json", key="title")
        c.tool("Run it for 2 seconds of game time on a virtual screen", "run", name=p, frames=120)
        c.tool("Look at it", "shot", name=p, frame=120)
        c.tool("Open the editor on its Projects page (what ./khy editor does)", "open", name="showcase", page="projects")
        if not wait_for(c, 1):
            raise SystemExit("the editor never answered on the live link")
        time.sleep(5)  # its first frames
        c.tool("Is it there", "live", what="ping")
        c.tool("The Projects page", "live", what="shot", arg=str(out / "live-projects.png"))
        c.tool("Run Lua in the running game", "live", what="lua", arg="print('hello from the agent', 6 * 7)")
        cmds = c.tool("The editor's commands", "live", what="command", arg="list")
        print(f"     {len(cmds.get('commands', []))} editor commands")
        c.tool("Show the Problems panel", "live", what="command", arg="view.problems")
        c.tool("What it has logged as problems", "live", what="problems")
        # Doing by hand what Kees does in the editor: a view, a pick, the Assets view's axes and a grip.
        c.tool("Go to the Assets view", "live", what="command", arg="workspace.assets")
        models = c.tool("Which models are in the scene", "live", what="objects", arg="model").get("objects", [])
        if models:
            # A character (@character: one no controller carries, @player: the player), else the first model: row names hold
            # instance ids, which differ with the packs installed, so "the first row" was a mountain on the PC (158-24 note).
            c.tool("Pick a character (as a click on its scene tree row)", "live", what="select", arg="@character|@player|" + models[0]["name"])
            c.tool("Frame it", "live", what="command", arg="scene.frame")
            c.tool("Say which way it faces", "live", what="command", arg="asset.forward=+y")
            c.tool("Give it a grip where a hand holds it", "live", what="command", arg="asset.addGrip")
            time.sleep(2)
            c.tool("Its axes, forward and grip in the Assets view", "live", what="shot", arg=str(out / "live-assets.png"))
        first = wait_for(c, 1)[0]["port"]
        c.tool(f"Open {p} from it (a double-click on the Projects page)", "live", what="open", arg=p, port=first)
        two = wait_for(c, 2, 240)
        other = next((x["port"] for x in two if x["port"] != first), None)
        if other:
            time.sleep(8)
            c.tool(f"{p} with the editor around it", "live", what="ping", port=other)
            c.tool(f"A picture of {p} in the editor", "live", what="shot", arg=str(out / "live-project.png"), port=other)
            c.tool("Show its files in the side bar", "live", what="command", arg="view.files", port=other)
            time.sleep(3)
            c.tool(f"{p}'s own folder in the Files view", "live", what="shot", arg=str(out / "live-project-files.png"), port=other)
            c.tool("Close it", "live", what="quit", port=other)
        c.tool("Close the editor", "live", what="quit", port=first)
    finally:
        c.close()
        if xvfb:
            time.sleep(3)
            xvfb.stop()
    print(f"session: {out / 'session.md'}")


if __name__ == "__main__":
    main()
