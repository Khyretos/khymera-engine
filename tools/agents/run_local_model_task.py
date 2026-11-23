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
    KKE_LOCAL_MODEL_CTX    context length to ask for (num_ctx), default 65536; 0 = send nothing and trim for 16384.
                           Ollama's /v1 endpoint ignores num_ctx: use a model made with a Modelfile that sets it
                           (for example the "-64k" one), or the run is trimmed for a window it does not have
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
test after each step, and never loosen or skip a test. To find where something is, use `find` (text, then a file or folder):
it answers file:line, then `read` that file with start and count. To see which names a file defines use `symbols` (file, then an
optional word); do not look for names one at a time. Do not page through a big file to look for something. To change part of an existing file use `edit` (old text, new text), `insert`, `append` or `replace_lines`: `write` replaces the whole file and is refused when it would lose most of a long one. Checks are not projects: run them with `check` (check layer, check credits), never with `run`. Write every tool
call completely: each parameter closed by its own closing tag. If you are stuck on the same thing five times, write down what you know and
stop. When the whole task is done (or you must stop), answer with a plain final report using the guide's final checklist,
with no tool call."""
MAX_RESULT = 6000
RETRIES = 3
RETRY_NOTE = ("Your last tool call could not be read by the server (it was malformed). Send it again, complete: the function name, then "
              "each parameter in its own tag closed by its own closing tag, and nothing else in the call.")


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
    two fifths of the window kept for the answer; qwen's tool-call parser went wrong near 48k of 64k). The guide and task (message 1) are never cut."""
    budget = int((ctx or 16384) * 3 * 0.6)
    size = lambda: sum(len(str(m.get("content") or "")) + len(json.dumps(m.get("tool_calls") or [])) for m in messages)
    for m in messages[2:-4]:
        if size() <= budget:
            break
        if m.get("role") == "tool" and len(m["content"]) > 200:
            m["content"] = m["content"][:150] + "\n... [old output cut to save context; use find to locate what you need again, then read just those lines]"
    return size() <= budget


def function_tools():
    import kke_mcp

    return [{"type": "function", "function": {"name": t["name"], "description": t["description"], "parameters": t["inputSchema"]}}
            for t in kke_mcp.tools()]


def shorten(res, limit=MAX_RESULT):
    """The tool's answer as text, cut to `limit` characters in a way that says where it was cut. A file's text is cut at a line and
    the answer names the next line to read from; anything else is cut with a plain note."""
    text = res["content"][0]["text"]
    if len(text) <= limit:
        return text
    st = res.get("structuredContent") or {}
    if isinstance(st.get("text"), str) and "start" in st:
        lines = st["text"].split("\n")
        keep, used = [], 0
        for ln in lines:
            if used + len(ln) + 1 > limit - 700:
                break
            keep.append(ln)
            used += len(ln) + 1
        last = st["start"] + len(keep) - 1
        short = dict(st, text="\n".join(keep), lines=len(keep), shown_to_line=last)
        short["note"] = (f"CUT: lines {st['start']} to {last} of {st.get('total_lines', '?')} are shown. Read on from line {last + 1} "
                         f"(start={last + 1}), or use find to jump to what you look for.")
        return json.dumps(short, indent=1, ensure_ascii=False)
    return text[:limit] + f"\n... [{len(text) - limit} more characters cut; ask for less, read a range, or use find]"


def run_tool(name, arguments):
    import kke_mcp

    res = kke_mcp.call_tool(name, arguments)
    return shorten(res), bool(res.get("isError"))


class Guard:
    """Stops a model from asking the same thing over and over. A call repeated with the same arguments is answered with what it got
    before; a file read again and again (paged forward line after line) is told to use find."""

    REPEAT = 3
    SAME_FILE = 8
    FINDS_IN_A_ROW = 4

    def __init__(self):
        self.calls = {}
        self.reads = {}
        self.find_run = ("", 0)  # the file the last finds were in, and how many in a row
        self.refused_in_a_row = 0  # calls turned away one after the other: the model is not listening

    def check(self, name, arguments):
        """None to run the call, or the text to answer instead."""
        said = self._check(name, arguments)
        self.refused_in_a_row = self.refused_in_a_row + 1 if said else 0
        return said

    def stuck(self):
        """True when two calls in a row were turned away: it asked again after being told to stop."""
        return self.refused_in_a_row >= 2

    def _check(self, name, arguments):
        key = name + json.dumps(arguments, sort_keys=True, default=str)
        entry = self.calls.setdefault(key, {"n": 0, "text": ""})
        entry["n"] += 1
        if name == "read" and isinstance(arguments, dict):
            path = str(arguments.get("path"))
            self.reads[path] = self.reads.get(path, 0) + 1
            if self.reads[path] > self.SAME_FILE and self.reads[path] % self.SAME_FILE == 1:
                return (f"STOP: you have read {path} {self.reads[path] - 1} times. Do not page through it. Use find with the exact text you look "
                        f"for, for example find <text> {path}, then read only the lines it names. If you cannot say what to look for, "
                        "write down what you know and what is missing, then change step or stop.")
        if name == "find" and isinstance(arguments, dict) and arguments.get("path"):
            path = str(arguments["path"])
            self.find_run = (path, self.find_run[1] + 1 if self.find_run[0] == path else 1)
            if self.find_run[1] > self.FINDS_IN_A_ROW and self.find_run[1] % self.FINDS_IN_A_ROW == 1:
                return (f"STOP: {self.find_run[1] - 1} finds in a row in {path}. Looking for names one at a time is slow. Call symbols with "
                        f"{path} (add a word to narrow it) to list everything the file defines, or find without a path to search the whole "
                        "repository: the name may be in another file.")
        elif name != "find":
            self.find_run = ("", 0)
        if entry["n"] > self.REPEAT:
            return (f"STOP: you made this exact call {entry['n'] - 1} times already. You already have this:\n{entry['text'][:1500]}\n"
                    "Use that, or call something different (for example find, or read another range).")
        return None

    def remember(self, name, arguments, text):
        key = name + json.dumps(arguments, sort_keys=True, default=str)
        if key in self.calls:
            self.calls[key]["text"] = text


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
    guard = Guard()
    retries = 0
    for step in range(1, args.max_steps + 1):
        log.step = step
        try:
            msg = chat_fn(cfg, messages, tools, args.timeout)
            retries = 0
        except urllib.error.HTTPError as e:
            # A 500 from the server is usually the model's own malformed tool call (its XML did not parse): ask again.
            if e.code >= 500 and retries < RETRIES:
                retries += 1
                detail = ""
                try:
                    detail = e.read().decode("utf-8", "replace")[:300]
                except (OSError, ValueError):
                    pass
                log.event("retry", text=f"endpoint answered {e.code} (try {retries} of {RETRIES}): {detail}")
                if messages[-1].get("role") == "user" and messages[-1].get("content", "").startswith(RETRY_NOTE[:30]):
                    messages.pop()
                messages.append({"role": "user", "content": RETRY_NOTE})
                continue
            log.event("error", text=f"endpoint failed: {e}")
            print(f"endpoint failed: {e}; log {log.folder}", file=sys.stderr)
            return 2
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
                refused = guard.check(fn["name"], arguments)
                if refused:
                    text, bad = refused, True
                else:
                    text, bad = run_tool(fn["name"], arguments)
                    guard.remember(fn["name"], arguments, text)
            except (ValueError, KeyError) as e:
                arguments, text, bad = fn.get("arguments"), f'{{"ok": false, "error": "bad tool call: {e}"}}', True
            log.event("tool_call", tool=fn["name"], arguments=arguments)
            log.event("tool_result", tool=fn["name"], error=bad, text=text)
            messages.append({"role": "tool", "tool_call_id": call.get("id", ""), "name": fn["name"], "content": text})
            if guard.stuck():
                log.event("stopped", text="the model kept making calls the guard turned away (twice in a row): the run ends here")
                print(f"stuck: the model ignored the guard; log {log.folder}", file=sys.stderr)
                return 4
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
