#!/usr/bin/env python3
"""A stand-in model server for pictures and tests of the AI assistant (task 227c, docs/ASSISTANT.md): it speaks
OpenAI's /chat/completions, and instead of thinking it plays a fixed script. Each time you say something, it asks
the editor to open the Timeline panel (`live` command view.timeline), then searches the manual for your words (`docs`),
then answers with what it did. Ask it for a spinning cube instead and it plays what a real model should do: `add` a
cube, give it the Spin component (`component` Spin), then say how to see it turn and how to undo it. It proves the panel, the tools and the live link work without a real model; the real
proof is a run with your own model.

    python3 tools/agent/standin_model.py --config OUT.json    # serves on 127.0.0.1 (a free port), writes a config for it
    python3 tools/agent/standin_model.py --config OUT.json --port 8771   # that port (start it after the editor: Retry finds it)

Standard library only.
"""
import argparse
import json
import pathlib
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):  # noqa: N802 the model list, which the panel's connection check (kke_assistant.py --ping) reads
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
