#!/usr/bin/env python3
"""A stand-in model server for pictures and tests of the AI assistant (task 227c, docs/ASSISTANT.md): it speaks
OpenAI's /chat/completions, and instead of thinking it plays a fixed script. Each time you say something, it asks
the editor to open the Timeline panel (`live` command view.timeline), then searches the manual for your words (`docs`),
then answers with what it did. Ask it for a spinning cube instead and it plays what a real model should do: `add` a
cube, give it the Spin component (`component` Spin), then say how to see it turn and how to undo it. Ask it about a
"design page" and it lists the game's design pages (`design`), reads one and quotes its first section (G454). It proves the panel, the tools and the live link work without a real model; the real
proof is a run with your own model.

    python3 tools/agent/standin_model.py --config OUT.json    # serves on 127.0.0.1 (a free port), writes a config for it
    python3 tools/agent/standin_model.py --config OUT.json --port 8771   # that port (start it after the editor: Retry finds it)

Standard library only.
"""
import argparse
import json
import pathlib
import re
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):  # noqa: N802 the model list, which the panel's connection check (khy_assistant.py --ping) reads
        self.answer({"object": "list", "data": [{"id": "standin", "object": "model"}]})

    def do_POST(self):  # noqa: N802 (http.server's name)
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        msgs = body.get("messages", [])
        said = next((m["content"] for m in reversed(msgs) if m.get("role") == "user"), "")
        since = []
        for m in reversed(msgs):
            if m.get("role") == "user":
                break
            since.append(m)
        tools_done = [m.get("name") for m in since if m.get("role") == "tool"]
        offered = {t["function"]["name"] for t in body.get("tools", [])}
        if "spin" in said.lower() and "cube" in said.lower() and {"add", "component"} <= offered:
            if "add" not in tools_done:
                msg = call("add", {"kind": "cube"})
            elif "component" not in tools_done:
                msg = call("component", {"name": "Spin"})
            else:
                # Markdown, as real models answer: the panel shows bold, lists and `code` as such, not as marks.
                msg = {"role": "assistant", "content": "I added a **cube** in the middle of the view and gave it the "
                       "`Spin` component.\n\n1. Press **Play** to see it turn.\n2. Its speed is under **Spin** in the "
                       "Inspector.\n3. **Ctrl+Z** takes the spin off, and Ctrl+Z again takes the cube away."}
            return self.answer({"choices": [{"message": msg}]})
        ask = re.search(r"Propose the change with the `suggest` tool on (\S+) (\d+) to (\d+)", said)
        if ask and "suggest" in offered:
            # Ctrl+I in the Code view: the selected lines come in a ``` block; a real model rewrites them. The stand-in doubles
            # the first number in them ("jump twice as high" on `local jumpSpeed = 6.0`).
            if "suggest" not in tools_done:
                block = re.search(r"```\n(.*?)```", said, re.S)
                old_lines = block.group(1) if block else ""
                num = re.search(r"\d+(?:\.\d+)?", old_lines)
                new_lines = old_lines[:num.start()] + f"{float(num.group()) * 2:g}" + old_lines[num.end():] if num else old_lines
                if num and "." in num.group() and "." not in f"{float(num.group()) * 2:g}":
                    new_lines = old_lines[:num.start()] + f"{float(num.group()) * 2:.1f}" + old_lines[num.end():]
                msg = call("suggest", {"file": ask.group(1), "line": int(ask.group(2)), "end_line": int(ask.group(3)),
                                       "text": new_lines.rstrip("\n"), "title": "Twice the number"})
            else:
                msg = {"role": "assistant", "content": "I suggested the change above the code: read the diff, then **Accept** or **Reject** it."}
            return self.answer({"choices": [{"message": msg}]})
        if "where" in said.lower() and "jump" in said.lower() and {"find", "highlight"} <= offered:
            # What a real model should do for "where is X": find it, then show it in the Code view with a pulsing note.
            found = next((m.get("content", "") for m in since if m.get("role") == "tool" and m.get("name") == "find"), "")
            if "find" not in tools_done:
                msg = call("find", {"text": "jump", "path": "scripts"})
            elif "highlight" not in tools_done:
                hit = re.search(r"(scripts/[\w./-]+\.lua):(\d+):[^\"]*pressed", found) or re.search(r"(scripts/[\w./-]+\.lua):(\d+)", found)
                msg = call("highlight", {"file": hit.group(1), "line": int(hit.group(2)), "end_line": int(hit.group(2)) + 1,
                                         "note": "this is the jump: Space calls player.jump"}) if hit else \
                    {"role": "assistant", "content": "I could not find any jump code in this project's scripts."}
            elif '"ok": false' in next((m.get("content", "") for m in since if m.get("name") == "highlight"), ""):
                msg = {"role": "assistant", "content": "I found the jump in `scripts/player_jump.lua` but could not mark it."}
            else:
                msg = {"role": "assistant", "content": "The jump is in `scripts/player_jump.lua`: I marked the lines in the "
                       "**Code** view. Change `jumpSpeed` on line 2 to jump higher or lower."}
            return self.answer({"choices": [{"message": msg}]})
        if "design page" in said.lower() and {"design", "read"} <= offered:
            # G454: a question about the game's own design pages. A real model lists them (`design`), reads the page and
            # answers from it; the stand-in does the same steps and quotes the page's first section.
            listed = next((m.get("content", "") for m in since if m.get("role") == "tool" and m.get("name") == "design"), "")
            if "design" not in tools_done:
                msg = call("design", {"name": ""})
            elif "read" not in tools_done:
                named = re.search(r"(\S+\.md)", said)
                pages = re.findall(r'"file": "([^"]+\.md)"', listed)
                page = next((p for p in pages if named and p.endswith(named.group(1))), None) or next((p for p in pages if "/docs/" in p or p.startswith("docs/")), None)
                msg = call("read", {"path": page}) if page else {"role": "assistant", "content": "This game has no design pages yet."}
            else:
                text = next((m.get("content", "") for m in since if m.get("role") == "tool" and m.get("name") == "read"), "")
                text = text.replace("\\n", "\n")
                sec = re.search(r"## ([^\n\"]+)\W*\n+\W*([^\n#\"][^\n\"]*)", text)
                quote = f'under **{sec.group(1).strip()}** it says: "{sec.group(2).strip()}"' if sec else "it has no sections yet"
                msg = {"role": "assistant", "content": f"I read your design page: {quote}\n\n(The stand-in model only reads; "
                       "a real model now compares this with the scripts and builds what is missing.)"}
            return self.answer({"choices": [{"message": msg}]})
        if "live" not in tools_done and any(t["function"]["name"] == "live" for t in body.get("tools", [])):
            msg = call("live", {"what": "command", "arg": "view.timeline"})
        elif "docs" not in tools_done:
            msg = call("docs", {"words": said[:60] or "timeline"})
        else:
            msg = {"role": "assistant", "content": "I opened the Timeline panel for you and looked up \"" + said[:60] +
                   "\" in the manual: docs/TIMELINE.md says how to add tracks and keys. Shall I add a camera track?"}
        self.answer({"choices": [{"message": msg}]})

    def answer(self, reply):
        data = json.dumps(reply).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


def call(name, args):
    return {"role": "assistant", "content": "", "tool_calls": [
        {"id": f"call_{name}", "type": "function", "function": {"name": name, "arguments": json.dumps(args)}}]}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--config", required=True, help="where to write the assistant config that points at this server")
    ap.add_argument("--port", type=int, default=0, help="the port to serve on (default: a free one)")
    a = ap.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    base = f"http://127.0.0.1:{server.server_address[1]}/v1"
    pathlib.Path(a.config).write_text(json.dumps({"models": [
        {"name": "Stand-in (scripted)", "provider": "openai", "model": "standin", "apiBase": base, "roles": ["chat"]}]}))
    print(f"stand-in model at {base}, config {a.config}", flush=True)
    t = threading.Thread(target=server.serve_forever, daemon=True)
    t.start()
    t.join()


if __name__ == "__main__":
    main()
