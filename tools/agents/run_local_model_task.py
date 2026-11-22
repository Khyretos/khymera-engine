#!/usr/bin/env python3
"""Runs a task with a local model through an OpenAI-compatible endpoint, with the engine's agent tools.

    python3 tools/agents/run_local_model_task.py --task bowling      # task 228: Box3D backend + bowling demo
    python3 tools/agents/run_local_model_task.py --prompt "..." --guide docs/BACKEND-MODULE-GUIDE.md
    python3 tools/agents/run_local_model_task.py --task bowling --dry-run   # prints what would be sent, calls nothing

The model gets the guide and the task as its first messages, and the `./kke` commands (tools/agent/kke_agent.py OPS: read,
write, build, test, check, run, shot, ...) as function-calling tools. Every message, tool call and result is appended to a run
log (runs/<time>-<task>/run.jsonl and run.md) so the run can be read afterwards. It stops at the step cap.

Where the model is (nothing about the machine is written in the repository):
    KKE_LOCAL_MODEL_URL    base URL of the endpoint, for example http://HOST:11434/v1   (default http://localhost:11434/v1)
    KKE_LOCAL_MODEL        model name                                                    (default qwen3.5:9b-q8_0)
    KKE_LOCAL_MODEL_KEY    API key if the endpoint wants one                             (default none)
    KKE_LOCAL_MODEL_CTX    context length to ask for (num_ctx), default 65536; 0 = send nothing and trim for 16384
    KKE_LOCAL_MODEL_THREADS num_thread to ask for; unset = the server's default
    KKE_LOCAL_MODEL_CONFIG a JSON file with the same three as url / model / key (kept outside the repository)
Python 3 standard library only.
"""

import argparse
import datetime
import json
import os
import pathlib
import sys
import urllib.error
import urllib.request

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "tools" / "agent"))

TASKS = {"bowling": ROOT / "docs" / "tasks" / "228-bowling-box3d.md"}
SYSTEM = """You are a careful engineer working in the Kreative Kompas Engine repository through the tools you are given.
Follow the guide you are given literally, one step at a time. Use the tools to read files before you change them, build and
test after each step, and never loosen or skip a test. If you are stuck on the same thing five times, write down what you know and
stop. When the whole task is done (or you must stop), answer with a plain final report using the guide's final checklist,
with no tool call."""
MAX_RESULT = 6000


def settings():
    cfg = {}
    path = os.environ.get("KKE_LOCAL_MODEL_CONFIG")
    if path:
        cfg = json.loads(pathlib.Path(path).read_text())
    return {
        "url": os.environ.get("KKE_LOCAL_MODEL_URL") or cfg.get("url") or "http://localhost:11434/v1",
        "model": os.environ.get("KKE_LOCAL_MODEL") or cfg.get("model") or "qwen3.5:9b-q8_0",
        "key": os.environ.get("KKE_LOCAL_MODEL_KEY") or cfg.get("key") or "",
        "ctx": int(os.environ.get("KKE_LOCAL_MODEL_CTX") or cfg.get("ctx") or 65536),
        "threads": int(os.environ.get("KKE_LOCAL_MODEL_THREADS") or cfg.get("threads") or 0),
    }


def trim(messages, ctx):
    """Keeps the prompt inside the context: old tool results shrink to a stub, oldest first (about 3 characters a token,
    a quarter of the window kept for the answer). The guide and task (message 1) are never cut."""
    budget = int((ctx or 16384) * 3 * 0.75)
    size = lambda: sum(len(str(m.get("content") or "")) + len(json.dumps(m.get("tool_calls") or [])) for m in messages)
    for m in messages[2:-4]:
        if size() <= budget:
            break
        if m.get("role") == "tool" and len(m["content"]) > 200:
            m["content"] = m["content"][:150] + "\n... [old output cut to save context; run the command again if you need it]"
    return size() <= budget


def function_tools():
    import kke_mcp

    return [{"type": "function", "function": {"name": t["name"], "description": t["description"], "parameters": t["inputSchema"]}}
            for t in kke_mcp.tools()]


def run_tool(name, arguments):
    import kke_mcp

    res = kke_mcp.call_tool(name, arguments)
    text = res["content"][0]["text"]
    if len(text) > MAX_RESULT:
        text = text[:MAX_RESULT] + f"\n... [{len(text) - MAX_RESULT} more characters cut; ask for less or read a range]"
    return text, bool(res.get("isError"))


def chat(cfg, messages, tools, timeout):
    trim(messages, cfg["ctx"])
    payload = {"model": cfg["model"], "messages": messages, "tools": tools, "temperature": 0.2}
    options = {}
    if cfg["ctx"]:
        options["num_ctx"] = cfg["ctx"]
    if cfg["threads"]:
        options["num_thread"] = cfg["threads"]
    if options:
        payload["options"] = options
    body = json.dumps(payload).encode()
    req = urllib.request.Request(cfg["url"].rstrip("/") + "/chat/completions", data=body,
                                 headers={"Content-Type": "application/json"})
    if cfg["key"]:
        req.add_header("Authorization", "Bearer " + cfg["key"])
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.load(r)["choices"][0]["message"]


class Log:
    def __init__(self, folder):
        folder.mkdir(parents=True, exist_ok=True)
        self.folder = folder
        self.jsonl = open(folder / "run.jsonl", "a", encoding="utf-8")
        self.md = open(folder / "run.md", "a", encoding="utf-8")
        self.step = 0

    def close(self):
        self.jsonl.close()
        self.md.close()

    def event(self, kind, **data):
        row = {"time": datetime.datetime.now().isoformat(timespec="seconds"), "step": self.step, "kind": kind, **data}
        self.jsonl.write(json.dumps(row, ensure_ascii=False) + "\n")
        self.jsonl.flush()
        body = data.get("text") or json.dumps(data, ensure_ascii=False)
        self.md.write(f"### step {self.step}: {kind}\n\n```\n{body}\n```\n\n")
        self.md.flush()


def run(args, chat_fn=chat):
    return _run(args, chat_fn)


def _run(args, chat_fn):
    cfg = settings()
    guide = pathlib.Path(args.guide).read_text()
    task = args.prompt or pathlib.Path(TASKS[args.task]).read_text()
    messages = [{"role": "system", "content": SYSTEM},
                {"role": "user", "content": "THE GUIDE\n\n" + guide + "\n\nTHE TASK\n\n" + task}]
    tools = function_tools()
    if args.dry_run:
        print(f"endpoint {cfg['url']}  model {cfg['model']}  num_ctx {cfg['ctx']}  tools {len(tools)}  step cap {args.max_steps}")
        print(f"first message: {len(messages[1]['content'])} characters; tools: " + ", ".join(t["function"]["name"] for t in tools))
        return 0
    name = args.task or "prompt"
    log = Log(pathlib.Path(args.log_dir) / (datetime.datetime.now().strftime("%Y%m%d-%H%M%S") + "-" + name))
    try:
        return _loop(args, chat_fn, cfg, messages, tools, log)
    finally:
        log.close()


def _loop(args, chat_fn, cfg, messages, tools, log):
    log.event("start", text=f"model {cfg['model']}, step cap {args.max_steps}, tools {len(tools)}")
    log.event("user", text=messages[1]["content"][:2000] + "\n... (full guide and task as sent)")
    for step in range(1, args.max_steps + 1):
        log.step = step
        try:
            msg = chat_fn(cfg, messages, tools, args.timeout)
        except (urllib.error.URLError, TimeoutError, OSError, KeyError, ValueError) as e:
            log.event("error", text=f"endpoint failed: {e}")
            print(f"endpoint failed: {e}; log {log.folder}", file=sys.stderr)
            return 2
        messages.append(msg)
        calls = msg.get("tool_calls") or []
        if msg.get("content"):
            log.event("assistant", text=msg["content"])
        if not calls:
            log.event("finished", text="the model gave its final report")
            print(f"finished in {step} steps; log {log.folder}")
            return 0
        for call in calls:
            fn = call["function"]
            try:
                arguments = fn["arguments"] if isinstance(fn["arguments"], dict) else json.loads(fn["arguments"] or "{}")
                text, bad = run_tool(fn["name"], arguments)
            except (ValueError, KeyError) as e:
                arguments, text, bad = fn.get("arguments"), f'{{"ok": false, "error": "bad tool call: {e}"}}', True
            log.event("tool_call", tool=fn["name"], arguments=arguments)
            log.event("tool_result", tool=fn["name"], error=bad, text=text)
            messages.append({"role": "tool", "tool_call_id": call.get("id", ""), "name": fn["name"], "content": text})
    log.event("stopped", text=f"step cap {args.max_steps} reached")
    print(f"step cap {args.max_steps} reached; log {log.folder}", file=sys.stderr)
    return 3


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--task", choices=sorted(TASKS), help="a prepared task prompt")
    ap.add_argument("--prompt", help="a task prompt of your own, instead of --task")
    ap.add_argument("--guide", default=str(ROOT / "docs" / "BACKEND-MODULE-GUIDE.md"))
    ap.add_argument("--max-steps", type=int, default=150)
    ap.add_argument("--timeout", type=int, default=600, help="seconds to wait for one model answer")
    ap.add_argument("--log-dir", default=str(ROOT / "runs"))
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args(argv)
    if not (args.task or args.prompt):
        ap.error("give --task or --prompt")
    return run(args)


if __name__ == "__main__":
    sys.exit(main())
