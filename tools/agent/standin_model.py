#!/usr/bin/env python3
"""A stand-in model server for pictures and tests of the AI assistant (task 227c, docs/ASSISTANT.md): it speaks
OpenAI's /chat/completions, and instead of thinking it plays a fixed script. Each time you say something, it asks
the editor to open the Timeline panel (`live` command view.timeline), then searches the manual for your words (`docs`),
then answers with what it did. It proves the panel, the tools and the live link work without a real model; the real
proof is a run with your own model.

    python3 tools/agent/standin_model.py --config OUT.json    # serves on 127.0.0.1 (a free port), writes a config for it

Standard library only.
"""
import argparse
import json
import pathlib
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class Handler(BaseHTTPRequestHandler):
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
        if "live" not in tools_done and any(t["function"]["name"] == "live" for t in body.get("tools", [])):
            msg = call("live", {"what": "command", "arg": "view.timeline"})
        elif "docs" not in tools_done:
            msg = call("docs", {"words": said[:60] or "timeline"})
        else:
            msg = {"role": "assistant", "content": "I opened the Timeline panel for you and looked up \"" + said[:60] +
                   "\" in the manual: docs/TIMELINE.md says how to add tracks and keys. Shall I add a camera track?"}
        data = json.dumps({"choices": [{"message": msg}]}).encode()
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
    a = ap.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    base = f"http://127.0.0.1:{server.server_address[1]}/v1"
    pathlib.Path(a.config).write_text(json.dumps({"models": [
        {"name": "Stand-in (scripted)", "provider": "openai", "model": "standin", "apiBase": base, "roles": ["chat"]}]}))
    print(f"stand-in model at {base}, config {a.config}", flush=True)
    t = threading.Thread(target=server.serve_forever, daemon=True)
    t.start()
    t.join()


if __name__ == "__main__":
    main()
