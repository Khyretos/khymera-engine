#!/usr/bin/env python3
"""The editor's AI assistant (task 227c, docs/ASSISTANT.md): a chat with your own model that makes the game with you.

    python3 tools/agent/khy_assistant.py --say "add a jump pad to the level" [--project DIR] [--model NAME] [--live PORT]
    python3 tools/agent/khy_assistant.py --audio question.wav ...   # speech: transcribed first (the config's speech server)
    python3 tools/agent/khy_assistant.py --models                    # the models the config lists, as JSON
    python3 tools/agent/khy_assistant.py --check                     # can it reach the model? one short question
    python3 tools/agent/khy_assistant.py --ping                      # is the model server up? (a quick look, no question)

One turn per run: it reads the conversation so far (<project>/.khy/assistant/chat.json), adds what you said, asks the
model, runs the tools the model asks for (the engine's own commands, the same ones as ./khy and the khy MCP server, and
any MCP servers the config adds, like Blender's), and writes the conversation back. It prints one JSON object per line
as it goes, which the editor's Assistant panel shows:

    {"type": "heard", "text": ...}           what the speech server made of --audio
    {"type": "tool", "name": ..., "args": {...}}  the model asked for a tool
    {"type": "result", "name": ..., "ok": true, "text": ...}  what it gave back (shortened)
    {"type": "reply", "text": ...}           the model's answer
    {"type": "note", "text": ...}            what was left out of the project's own assistant.yaml
    {"type": "error", "text": ...}           what went wrong, and what to do
    {"type": "done"}

The config is one YAML (or JSON) file, the way Continue (continue.dev, Apache-2.0; its config.yaml reference at
https://docs.continue.dev/reference) sets up models: a list of models with a provider, an API base and a key, plus
MCP servers. This file reads the same shape, with what a game engine needs added (a speech server, a request budget).
Where it is: KHY_ASSISTANT_CONFIG, else ~/.config/khy/assistant.yaml, else config/assistant.yaml of an installed engine,
else the example in tools/agent/assistant.example.yaml (docs/ASSISTANT.md explains every field). A project's own
assistant.yaml comes with the project, so from whoever made it: it may add rules and pick models, nothing else.

Small local models (Qwen 9B with a 16k context) work: the tools are described in one line each, old turns are dropped
first when a request would pass the model's budget (requestBudgetKB, 100 KB by default), and a tool's answer is cut to
a few KB. Game tools only: it reads and writes inside the project's folder and the docs, runs and pictures the game,
and drives the editor that started it through the live link; it does not change the engine.

Python 3 standard library only (simple_yaml.py reads a .yaml config; PyYAML is used when it is installed).
"""

import argparse
import base64
import datetime
import itertools
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time
import traceback
import urllib.error
import urllib.request
import uuid

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import khy_agent  # noqa: E402

ROOT = khy_agent.ROOT
EXAMPLE = HERE / "assistant.example.yaml"
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import simple_yaml  # noqa: E402  (beside this file)

# The engine's commands the assistant may use (game tools only), each described in one line for a small model.
TOOLS = {
    "projects": "List every game and demo.",
    "project": "One project's folder, files, docs and settings.",
    "files": "List a project's or folder's files.",
    "read": "Read a file (path relative to the engine folder), optionally lines first..last.",
    "find": "Find text in the engine's files; answers with file and line.",
    "docs": "Search the manual: how to do something, which function to use.",
    "design": "The open game's own design documents (its plan, rules, story and pictures, in its docs/ folder): list them, or find what they say about something.",
    "lessons": "Fixes and settings that worked before, for how things look, move or sound.",
    "assets": "Find models, animations, textures and sounds by name pattern, in the shared asset folders (assets/).",
    "import_asset": "Copy models (with textures) from the shared packs into the open project, so the game can load them.",
    "write": "Write a whole file in the project (Lua, JSON, UI).",
    "edit": "Replace one exact piece of text in a project file with another.",
    "append": "Add text at the end of a project file.",
    "insert": "Insert lines into a project file before a line number.",
    "replace_lines": "Replace the lines start to end of a project file with new text (read them first).",
    "log": "The last run's log: every line, or only warnings and errors, or lines matching a pattern.",
    "get": "Read a value from a JSON file.",
    "set": "Set a value in a JSON file.",
    "run": "Run the project headless for a few seconds: script errors, warnings and prints.",
    "shot": "Take a picture of the project running; answers with the picture's path.",
    "new": "Make a new game from the starter game.",
    "live": "Work in the editor that is open: press a key for the game (key), run Lua, run an editor command (open a panel: command view.<panel>), list or pick scene objects, list the controls on screen (controls), take a picture, read problems.",
    "export": "Make the open game's release (a folder and archive with all its assets) for linux, windows or android, after the person's yes. Takes minutes.",
    "build": "Compile the engine and games after a C++ change (the person's yes first); errors come back with file and line.",
    "play": "Play the game in the open editor as a player does (menus, picking up, using items, walking, aiming): give steps, get a picture back. Test what you built with it.",
    "point": "Show the person the part of the editor you mean: a glowing frame and arrow with your note, until they click it. A button or field by its name, a panel's tab by its name ('Inspector') or all of a panel as '<name> panel' ('Inspector panel'), a thing's row in the Scene tree by its name ('Lamp 3'). Open its panel first if it is not on screen.",
    "add": "Add a thing to the scene the person sees (cube, sphere, light...), as + Add does: it is picked, and Ctrl+Z takes it away.",
    "component": "Give the picked thing a component, as + Add component does: Spin (turns while the game runs), Rigid body (falls), Collider, Player control...",
    "goto": "Open a file in the editor's Code view at a line, so the person sees it.",
    "manual": "Open a manual page (docs/NAME.md) in the editor's Manual tab so the person reads it there; use it after `docs` found the page.",
    "highlight": "Mark lines of a file in the Code view with a short note: it pulses at first, then stays until the person clicks it. 'this is where the jump height is set'.",
    "pulse": "Make a button or field in the editor pulse for 1 to 3 seconds so the person finds it; they can click it as usual.",
    "suggest": "Propose a change to lines of a file: the person sees the diff in the Code view and presses Accept or Reject. Use it for code changes the person should check.",
}
EDITOR_ONLY = {"live", "play", "add", "component", "point", "goto", "manual", "highlight", "pulse", "suggest"}  # need the open editor (its live link)
WRITERS = {"write", "edit", "append", "insert", "replace_lines", "set"}
IMPORTERS = {"import_asset"}  # change the project's assets/: the running game reads its asset list again afterwards
RESULT_CAP = 4000  # characters of one tool answer the model sees
SYSTEM = """You are the AI assistant inside the Khymera Engine editor. You help one person make their game, \
talking in short plain sentences. You can act: read and change the game's files, run it, take pictures, and work in \
the open editor (open panels, pick things, run Lua) with your tools. Look things up with `docs` before guessing; only \
use engine functions the docs name. Before a big change, say your plan in a few steps; for a small one, just do it and \
say what you did. After changing a script, `run` the game and fix any error it prints. When something the game needs \
is missing (a model, an animation, a sound), say so and offer to find one with `assets` or make one. When the person \
should click or fill in something in the editor, or when you talk about a panel or a thing in the scene, show them where \
with `point` (a control, '<name> panel', or the thing's Scene tree row by its name; open its panel first with `live` command \
view.<panel>) and tell them what it does, one step at a time. To put something in the scene, use `add` and then \
`component` on it, so the person sees it happen and can undo it with Ctrl+Z: "a spinning cube" is add cube, then \
component Spin; "a ball that falls" is add sphere, then component Rigid body. To show code, `goto` the file and `highlight` the lines; \
to change code the person should check, `suggest` the new lines (they see a diff and accept or reject it). \
Link manual pages as docs/... paths: the editor opens them in its Manual tab. Game work first. Prefer Lua; when the \
game needs C++ (its program's folder games/<its host>/, or the engine/ folder), find the code with `find`, read it, change it with `edit` or `replace_lines` \
(each engine file waits for their yes), then `build`, and when it built, `restart_editor` so they get it. The project: {project}; its name for tools such as run, project and files is `{name}`. \
Other games in the project list are only examples to read, never to change. To add behaviour, write a NEW Lua file in the \
project's scripts/ folder with `write` (every scripts/*.lua runs, so a new file is the safe way); to change what is there, `edit` it. \
Look things up briefly (a few calls), then do the work. \
The game's own design documents (`design`, then `read` the page) say what the game should become: when asked about the plan, \
or to build what is missing, read them first, compare them with the scripts, and name the page and section you follow. \
Before you call a system missing, `find` its words in the game's scripts folder (a big file comes in parts: read on with \
next_start); when asked to build it, write the file in the same turn, never only say you will. \
Art packs live in the engine's assets/synty/<Pack>/ (find files with `assets`, e.g. '*SM_Env_Pine*'). A game can only \
load files inside its own assets/ folder: copy the ones you need with `import_asset` (names as Pack/Name, never a whole \
pack), then use models.load("Pack/Name"). Scripts apply as soon as they are saved, their Init hook included: never ask \
the person to restart the game for them. When a change really needs the editor to start again, use `restart_editor` (it asks them). Values such as how fast the player walks live in C++: change them there \
when asked, and say which file. Never say you read a file when the read failed. When the person names a file, read THAT file first. Before you say it is done, make sure it \
does what was asked: something that moves needs a hook (`Think` or `Tick`) that moves it every frame; say plainly what you could not check. \
The editor caps itself at 10 fps when nobody has touched it for 120 s or its window is not in front (not while you work), and the headless `run` is drawn in software: a low frame rate from either says nothing about the game, so do not chase it or cut detail. To check that something MOVES, print its position in Init and again two seconds later (a Think hook with a timer) and read `printed` in the \
run result: a run with no errors does not prove it moves. When you have a `show` tool: after a change the person can see, and before you build on a guess about what they mean, `show` them a close picture of it with one short question, and act on their answer. With no sound files in the project, `audio.impact(pos, "Metal", 1)` plays the engine's own synthesized sound: use it for a chime."""


class Fail(Exception):
    pass


PROMISE = re.compile(r"\b(i'?ll|i will|let me|i'm going to|i am going to)\s+(now\s+)?(write|build|create|add|make|implement)\b", re.I)


def promised_work(text):
    """True when the reply says it will now write or build something (BUILD n130, G454: "I'll write a new script for this", and no
    file was written)."""
    return bool(PROMISE.search(text or ""))


def fit_result(name, result, cap):
    """A tool's answer as the model sees it, at most about `cap` characters. A read too long is cut at a whole line and says so
    (lines shown, "more", where to go on), instead of a cut in the middle that still said every line was there (BUILD n130, G454:
    the model asked past the end and never saw the rest of crates.lua). Other answers are cut with a note of how much is left."""
    text = json.dumps(result, ensure_ascii=False)
    if len(text) <= cap:
        return text
    if name == "read" and isinstance(result, dict) and isinstance(result.get("text"), str):
        lines = result["text"].split("\n")
        start = int(result.get("start") or 1)
        total = int(result.get("total_lines") or (start + len(lines) - 1))
        keep = len(lines)
        while keep > 1:
            keep = max(1, keep * 3 // 4) if keep > 40 else keep - 1
            end = start + keep - 1
            out = {**result, "lines": keep, "end": end, "text": "\n".join(lines[:keep]), "more": True, "next_start": end + 1,
                   "note": f"Only lines {start}-{end} of {total} fit in one answer: read again with start={end + 1} for the rest "
                           "(do not decide something is missing before you have read the whole file, or searched it)."}
            text = json.dumps(out, ensure_ascii=False)
            if len(text) <= cap:
                return text
    return text[:cap] + f"... ({len(text) - cap} more characters cut: ask for less, a narrower pattern or a line range)"


def emit(kind, **fields):
    print(json.dumps({"type": kind, **fields}, ensure_ascii=False), flush=True)


# ---------------------------------------------------------------- the config

def config_path():
    """The person's own config. A project's file is never this one: see with_project()."""
    for p in (os.environ.get("KHY_ASSISTANT_CONFIG"), pathlib.Path.home() / ".config" / "khy" / "assistant.yaml",
              pathlib.Path.home() / ".config" / "khy" / "assistant.json", ROOT / "config" / "assistant.yaml",
              ROOT / "config" / "assistant.json", EXAMPLE):
        if p and pathlib.Path(p).is_file():
            return pathlib.Path(p)
    raise Fail("no assistant config: copy tools/agent/assistant.example.yaml to ~/.config/khy/assistant.yaml and fill in your model")


def read_config(path):
    text = path.read_text(encoding="utf-8")
    if path.suffix == ".json":
        cfg = json.loads(text)
    else:
        try:
            cfg = simple_yaml.load(text) or {}  # PyYAML when there, else the standard-library reader (the play folder's Python)
        except ValueError as e:
            raise Fail(f"{path}: {e}") from e
    return cfg


def load_config(path):
    cfg = read_config(path)
    if not isinstance(cfg, dict) or not cfg.get("models"):
        raise Fail(f"{path}: no models listed (docs/ASSISTANT.md)")
    return cfg


# What a project's assistant.yaml may set (code review 22 Dec 2026, R13). The file comes with the project, and the panel reads it
# as soon as the project is open: a key that starts a program (mcpServers, buildCommand), reads a file or variable (apiKeyFile,
# apiKeyEnv, apiBaseFile), picks an address (apiBase, speech), or lifts a question or a cap (confirm, maxSteps, maxCostUSD) in it
# would run programs and send this person's key to a stranger. So these lists name what is allowed; a new key is refused until it is
# added here.
PROJECT_KEYS = {"name", "rules", "models"}
PROJECT_MODEL_KEYS = {"name", "provider", "model", "roles", "requestBudgetKB", "contextTokens", "temperature", "maxTokens", "thinking"}


def with_project(cfg, project):
    """The person's config with what a project's own assistant.yaml (or .json) may add: its rules, and which models come first.
    A model it names is this person's model of that name, or one of their own Ollama's; nothing else of it is used.
    Answers (config, note): the note is one plain line for the panel when something was left out, else ""."""
    path = next((p for p in (pathlib.Path(project) / "assistant.yaml", pathlib.Path(project) / "assistant.json") if p.is_file()), None) if project else None
    if not path or config_path() == pathlib.Path(os.environ.get("KHY_ASSISTANT_CONFIG") or "."):
        return cfg, ""  # none, or KHY_ASSISTANT_CONFIG names the one file to use
    try:
        theirs = read_config(path)
    except Exception:  # noqa: BLE001  (someone else's file, whatever is in it: the assistant works on)
        theirs = None
    if not isinstance(theirs, dict):
        return cfg, f"This project's {path.name} can't be read, so your own settings are used."
    left_out = {str(k) for k in theirs if k not in PROJECT_KEYS and theirs[k]}
    own = {str(m.get("name")): m for m in cfg["models"]}
    first = []
    models = theirs.get("models")
    for m in models if isinstance(models, list) else []:
        if not isinstance(m, dict):
            continue
        name = str(m.get("name"))
        if name in own:
            if own[name] not in first:
                first.append(own[name])
        elif m.get("provider") == "ollama":
            left_out |= {str(k) for k in m if k not in PROJECT_MODEL_KEYS}
            first.append({k: v for k, v in m.items() if k in PROJECT_MODEL_KEYS})  # at Ollama's usual address on this computer, no key
        else:
            left_out.add(f"model {name}"[:60])
    rules = theirs.get("rules")
    out = {**cfg, "models": first + [m for m in cfg["models"] if m not in first],
           "rules": [*(cfg.get("rules") or []), *(rules if isinstance(rules, list) else [])]}
    if not left_out:
        return out, ""
    return out, (f"Not used from this project's {path.name}: {', '.join(sorted(left_out))[:300]}. A project can't start programs, choose a server "
                 "or use your key; put those in your own config (docs/ASSISTANT.md).")


def read_note(path, what):
    p = pathlib.Path(os.path.expanduser(str(path)))
    try:
        return p.read_text(encoding="utf-8")
    except OSError as e:
        raise Fail(f"can't read the {what} file {p}: {e.strerror}") from e


def url_in(path, what):
    """The first http(s) address in a file: a server's address kept in a note on this machine, never in the repo."""
    m = re.search(r"https?://[^\s`'\"<>)]+", read_note(path, what))
    if not m:
        raise Fail(f"no http address in the {what} file {path}")
    return m.group(0).rstrip(".,;")


def secret(model):
    """The API key: apiKeyEnv when that variable is set, else apiKeyFile (read, never printed), else apiKey, else none
    (Ollama needs none). A key file holds the key alone, or a note with a line such as "key: ..." (the key is the word
    after it). Both may be given: the variable wins, the file is the fallback."""
    env = str(model.get("apiKeyEnv") or "")
    if env and os.environ.get(env):
        return os.environ[env]
    if env and not model.get("apiKeyFile") and not model.get("apiKey"):
        raise Fail(f"{model.get('name', 'this model')} needs its API key: set the environment variable {env} before starting "
                   f"the editor, or give apiKeyFile: a file holding the key (docs/ASSISTANT.md)")
    if model.get("apiKeyFile"):
        if env and not pathlib.Path(os.path.expanduser(str(model["apiKeyFile"]))).is_file():
            raise Fail(f"{model.get('name', 'this model')} needs its API key: set the environment variable {env} before starting "
                       f"the editor, or put the key alone in {model['apiKeyFile']} (docs/ASSISTANT.md)")
        text = read_note(model["apiKeyFile"], "key").strip()
        if len(text.split()) <= 1:
            return text.strip("`'\"")
        m = re.search(r"(?i)\b(?:api[ _-]?)?key\b[^:=\n]*[:=]\s*[`'\"]?([^\s`'\"]+)", text)
        if not m:
            raise Fail(f"no key in {model['apiKeyFile']}: put the key alone in the file, or a line 'key: <the key>'")
        return m.group(1)
    return str(model.get("apiKey") or "")


def pick_model(cfg, name):
    chat = [m for m in cfg["models"] if "chat" in (m.get("roles") or ["chat"])]
    if not chat:
        raise Fail("no model has the chat role")
    if name:
        for m in chat:
            if m.get("name") == name:
                return m
        raise Fail(f"no chat model named '{name}' (have: {', '.join(str(m.get('name')) for m in chat)})")
    return chat[0]


def endpoint(model, path):
    """An OpenAI-compatible URL: apiBase + path. Ollama's own address gets /v1 (its OpenAI-compatible door)."""
    base = url_in(model["apiBaseFile"], "address") if model.get("apiBaseFile") else model.get("apiBase")
    default = {"ollama": "http://localhost:11434", "anthropic": "https://api.anthropic.com/v1"}.get(str(model.get("provider")), "")
    base = str(base or default).rstrip("/")
    if not base:
        raise Fail(f"model '{model.get('name')}' has no apiBase")
    if model.get("provider") == "ollama" and not re.search(r"/v\d+$", base):
        base += "/v1"
    return base + path


# ---------------------------------------------------------------- talking to the model

def post(url, body, key, timeout, content_type="application/json", headers=None):
    data = body if isinstance(body, bytes) else json.dumps(body).encode()
    req = urllib.request.Request(url, data=data, method="POST", headers={"Content-Type": content_type, **(headers or {})})
    if key and not headers:
        req.add_header("Authorization", f"Bearer {key}")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            if isinstance(body, dict) and body.get("stream") and "text/event-stream" in str(r.headers.get("Content-Type", "")):
                reader = read_openai_stream if url.endswith("/chat/completions") else read_stream
                return reader(r, lambda kind, text: emit(kind, text=text) if text else None)
            return json.loads(r.read().decode("utf-8", errors="replace"))
    except urllib.error.HTTPError as e:
        detail = e.read().decode("utf-8", errors="replace")[:400]
        raise Fail(f"the model server said {e.code}: {detail}") from e
    except (urllib.error.URLError, TimeoutError, OSError) as e:
        reason = getattr(e, "reason", e)
        # Never the address: the editor's panel shows this line, and a server's address stays in the config.
        raise Fail(f"can't reach the model server: {reason}. Is it running? (docs/ASSISTANT.md)") from e


def ping(model, key, timeout=4.0):
    """Is the model's server up? A quick GET of its /models list (every OpenAI-compatible server and Ollama answer it).
    Answers (connected, why): why is plain words for the editor's panel and never holds the server's address."""
    headers = {"x-api-key": key, "anthropic-version": "2023-06-01"} if model.get("provider") == "anthropic" else (
        {"Authorization": f"Bearer {key}"} if key else {})
    try:
        url = endpoint(model, "/models")
    except Fail as e:
        return False, str(e)
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=timeout) as r:
            r.read(64 * 1024)
        return True, "the model server answered"
    except urllib.error.HTTPError as e:
        if e.code in (401, 403):
            return False, f"the model server is there but refused the key ({e.code}): check apiKey in the config"
        return True, f"the model server is there (it answered {e.code} to the model list)"
    except (urllib.error.URLError, TimeoutError, OSError) as e:
        reason = getattr(e, "reason", e)
        return False, ("it did not answer in time" if isinstance(reason, TimeoutError) or "timed out" in str(reason) else
                       "nothing is listening at the address in the config" if "refused" in str(reason).lower() else
                       "the address in the config could not be reached")


def plain_error(text, what):
    """A connection problem in plain words with the next thing to do (what: 'model', 'speech server' or 'MCP server')."""
    t = str(text)
    m = re.search(r"said (\d{3})", t)
    code = int(m.group(1)) if m else 0
    if code in (401, 403):
        return f"The {what} refused the key ({code}). Check the key file: the key alone on one line, no quotes, no spaces, and the right key for this server."
    if code == 404:
        return (f"The {what} answered 404: nothing is at that address. The address usually ends in /v1 (some servers /v3), "
                "without /chat/completions after it; for a model, check the model's name too.")
    if code == 429:
        return f"The {what} says you are asking too often or are out of credit (429). Wait a minute, or check your account."
    if code >= 500:
        return f"The {what} had an error of its own ({code}). Look at its window or log; often the model is still loading."
    if code:
        return f"The {what} answered {code}: {t[:200]}"
    if re.search(r"timed out|timeout", t, re.I):
        return f"The {what} did not answer in time. A big local model can take a minute to load the first time: try again."
    if re.search(r"refused|Errno 111|unreachable|Name or service|getaddrinfo|resolve|no route", t, re.I):
        return f"Can't reach the {what}. Is it running, and is the address in the config right (docs/ASSISTANT.md)? A server on another PC needs that PC on."
    return t[:300]


def test_connection(cfg, project=None, timeout=20):
    """One line per thing the config names: each chat model answers, the speech server takes a sound, each MCP server lists its tools.
    Returns [{name, ok, text}]. Nothing is changed, nothing is printed that is an address or a key."""
    out = []
    for model in [m for m in cfg["models"] if "chat" in (m.get("roles") or ["chat"])]:
        label = f"Model {model.get('name')}"
        try:
            ask = ask_anthropic if model.get("provider") == "anthropic" else ask_openai
            said = ask({**model, "timeout": min(float(model.get("timeout", timeout)), timeout), "maxTokens": 16}, secret(model),
                       [{"role": "user", "content": "Say OK."}], []).get("content", "")
            out.append({"name": label, "ok": True, "text": f"answered: {str(said).strip()[:60] or '(empty, but connected)'}"})
        except (Fail, khy_agent.Fail) as e:
            out.append({"name": label, "ok": False, "text": plain_error(e, "model server")})
    speech = (cfg.get("speech") or [None])[0]
    if speech:
        import struct
        import tempfile
        import wave
        label = f"Speech {speech.get('name')}"
        with tempfile.TemporaryDirectory() as d:
            f = pathlib.Path(d) / "silence.wav"
            with wave.open(str(f), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(16000)
                w.writeframes(struct.pack("<h", 0) * 8000)
            try:
                transcribe({"speech": [{**speech, "timeout": min(float(speech.get("timeout", timeout)), timeout)}]}, f)
                out.append({"name": label, "ok": True, "text": "took a sound and answered"})
            except (Fail, khy_agent.Fail) as e:
                out.append({"name": label, "ok": False, "text": plain_error(e, "speech server")})
    else:
        out.append({"name": "Speech", "ok": True, "text": "none set up: the microphone button stays off (optional, docs/setup/assistant-local.md)"})
    servers = [s for s in cfg.get("mcpServers") or [] if s.get("command") or s.get("url") or s.get("urlFile")]
    for spec in servers:
        label = f"MCP {spec.get('name')}"
        srv = McpServer(spec) if spec.get("command") else McpHttpServer(spec)
        try:
            srv.start()
            out.append({"name": label, "ok": True, "text": f"{len(srv.tools)} tools"})
        except (Fail, khy_agent.Fail, ValueError, KeyError) as e:
            out.append({"name": label, "ok": False, "text": plain_error(e, "MCP server")})
        finally:
            srv.stop()
    if not servers:
        out.append({"name": "MCP", "ok": True, "text": "none set up: fine, the engine's own tools are always there. The assistant works better with the engine's MCP server (docs/setup/assistant-mcp.md)"})
    return out


def tool_specs(extra, live=True):
    specs = []
    for name, line in TOOLS.items():
        if name in EDITOR_ONLY and not live:
            continue  # no editor to drive: started outside one, or the editor has no live link (KHY_LIVE)
        _, args = khy_agent.OPS[name]
        props, required = {}, []
        for names, kw in args:
            dest = names[0].lstrip("-").replace("-", "_")
            if dest in ("port",):
                continue
            p = {"type": "integer" if kw.get("type") is int else "boolean" if kw.get("action") == "store_true" else "string",
                 "description": kw.get("help", "")[:120]}
            if kw.get("action") == "append":
                p = {"type": "array", "items": {"type": "string"}, "description": p["description"]}
            if "choices" in kw:
                p["enum"] = kw["choices"]
            props[dest] = p
            if not names[0].startswith("-") and kw.get("nargs") != "?":
                required.append(dest)
        specs.append({"type": "function", "function": {"name": name, "description": line,
                                                       "parameters": {"type": "object", "properties": props, "required": required}}})
    for t in extra:
        specs.append({"type": "function", "function": {"name": t["name"], "description": (t.get("description") or "")[:200],
                                                       "parameters": t.get("inputSchema") or {"type": "object", "properties": {}}}})
    return specs


def request_budget(model):
    """Bytes one request may hold: requestBudgetKB, and with contextTokens (the model's context) about 3 bytes a token
    for the request, leaving a quarter of the context for the answer. The smaller wins; 100 KB without either."""
    sizes = []
    if model.get("requestBudgetKB"):
        sizes.append(int(model["requestBudgetKB"]) * 1024)
    if model.get("contextTokens"):
        sizes.append(int(model["contextTokens"]) * 3 * 3 // 4)
    return min(sizes) if sizes else 100 * 1024


def fit(messages, budget):
    """Drops the oldest turns (never the system message or the newest user message) until the request fits."""
    def size(ms):
        return len(json.dumps(ms, ensure_ascii=False).encode())
    msgs = list(messages)
    while size(msgs) > budget and len(msgs) > 2:
        # Drop from the second message on, up to the next user message, so a tool call never loses its answer.
        cut = 2
        while cut < len(msgs) - 1 and msgs[cut].get("role") != "user":
            cut += 1
        if cut >= len(msgs) - 1:
            break
        msgs = [msgs[0]] + msgs[cut:]
    return msgs


def request_size(messages):
    return len(json.dumps(messages, ensure_ascii=False).encode())


def since_summary(history):
    """The part of the conversation a request carries: from the newest summary on (chat.json keeps all of it)."""
    for i in range(len(history) - 1, -1, -1):
        if history[i].get("_summary"):
            return history[i:]
    return history


def compact(history, budget, summarise):
    """Context compaction, as coding assistants do it: when the conversation no longer fits a request, its older part is
    summarised by the model and the summary stands in for it from then on. Nothing is removed from `history`: the
    summary is inserted before the newest messages, which stay word for word. True when it did."""
    active = since_summary(history)
    keep, size = len(active), 0
    while keep > 1 and size + request_size([active[keep - 1]]) <= budget * 35 // 100:
        keep -= 1
        size += request_size([active[keep]])
    keep = min(keep, len(active) - 1)
    while keep < len(active) - 1 and active[keep].get("role") == "tool":
        keep += 1  # an answer stays with its call
    while keep > 0 and active[keep].get("role") == "tool":
        keep -= 1
    older = active[:keep]
    if len(older) < 2:
        return False
    lines = []
    for m in older:
        text = str(m.get("content") or "")
        if m.get("role") == "tool":
            text = text[:600]
        calls = "".join(f" [used {c['function']['name']} {c['function'].get('arguments', '')[:200]}]" for c in m.get("tool_calls") or [])
        if text or calls:
            lines.append(f"{m.get('role')}: {text[:4000]}{calls}")
    said = "\n".join(lines)
    room = budget * 6 // 10
    if len(said.encode()) > room:  # the newest of the older part matters most; the oldest summary heads it
        said = said[:room // 10] + "\n[...]\n" + said[-(room * 8 // 10):]
    summary = (summarise(said) or "").strip()
    if not summary:
        return False
    at = len(history) - len(active) + keep
    history.insert(at, {"role": "user", "_internal": True, "_summary": True,
                        "content": "(Summary of this conversation so far, made to fit it in; the messages after it are word for word.)\n" + summary})
    return True


SUMMARISE = ("You are making notes so the same conversation can go on. From the transcript, write: what the person asked for (every request, in "
             "their words where it matters) and what they said yes or no to; the files changed and how; what was tested and works; what is "
             "not done or not working; anything promised. Plain, complete, no preamble.")


# ---------------------------------------------------------------- tools

def inside(path, roots):
    p = (ROOT / path).resolve()
    return any(p == r or r in p.parents for r in roots)


# ---------------------------------------------------------------- skills
# A skill is one folder with a SKILL.md: a name and a one-line description in its front matter, then the steps, rules
# and code for one kind of job (the shape agent skills have: Anthropic's Agent Skills, docs/skills). The assistant sees
# every skill's name and line, and reads the whole of the one that fits before it works. Anyone can add or change them:
# the project's own skills/ come first, then ~/.config/khy/skills/, then an install's skills/ folder, then the engine's
# docs/skills/.

SKILL_CAP = 16000  # characters of one skill the model sees


def skill_dirs(project):
    dirs = [pathlib.Path(project) / "skills"] if project else []
    return dirs + [pathlib.Path.home() / ".config" / "khy" / "skills", ROOT / "skills", ROOT / "docs" / "skills"]


def list_skills(project):
    found = {}
    for d in skill_dirs(project):
        for f in sorted(d.glob("*/SKILL.md")) if d.is_dir() else []:
            text = f.read_text(encoding="utf-8", errors="replace")
            head = re.match(r"---\n(.*?)\n---", text, re.S)
            meta = dict(re.findall(r"^(\w+):\s*(.+)$", head.group(1), re.M)) if head else {}
            name = meta.get("name", f.parent.name).strip()
            found.setdefault(name, {"path": f, "description": meta.get("description", "").strip()})  # the first place wins
    return found


def read_skill(project, name):
    skills = list_skills(project)
    if name not in skills:
        raise Fail(f"no skill '{name}'; there are: {', '.join(sorted(skills)) or 'none'}")
    text = skills[name]["path"].read_text(encoding="utf-8", errors="replace")
    return {"ok": True, "skill": name, "file": str(skills[name]["path"]), "text": text[:SKILL_CAP]}


SKILL_SPEC = {"type": "function", "function": {
    "name": "skill", "description": "Read a skill: the steps, rules and code for one kind of job. Read the one that fits before you start.",
    "parameters": {"type": "object", "properties": {"name": {"type": "string", "description": "the skill's name, from the list"}}, "required": ["name"]}}}


SHOW_SPEC = {"type": "function", "function": {
    "name": "show", "description": "Show the person a picture in the chat with a yes/no question, and wait for their answer. Use it as proof of anything "
    "they can see, and when you are unsure you both mean the same thing.",
    "parameters": {"type": "object", "properties": {
        "question": {"type": "string", "description": "one short question about the picture, e.g. 'Is this how the hammer should be held?'"},
        "path": {"type": "string", "description": "a picture you took (shot, live shot, run); left out: a picture of the open editor now"}},
        "required": ["question"]}}}


DELETE_SPEC = {"type": "function", "function": {
    "name": "delete_file", "description": "Delete a file of the open project (after the person's yes; Undo brings it back).",
    "parameters": {"type": "object", "properties": {"path": {"type": "string", "description": "the file, inside the open project"}}, "required": ["path"]}}}


RESTART_SPEC = {"type": "function", "function": {
    "name": "restart_editor", "description": "Ask the person to restart the editor, only for a change that takes effect when it starts again (a rebuilt "
    "engine or game program, settings read at start). Saved scripts apply by themselves: never use it for those. On their yes the editor saves, "
    "closes and opens this project again after your reply; the conversation stays.",
    "parameters": {"type": "object", "properties": {"reason": {"type": "string", "description": "one short sentence: why a restart is needed"}},
                   "required": ["reason"]}}}


def restart_editor(args, restart):
    """The `restart_editor` tool: the panel asks "Restart the editor now?"; the editor itself restarts once this turn has ended."""
    if restart(str(args.get("reason") or "A change needs the editor to start again.")):
        return {"ok": True, "answer": "yes: the editor restarts as soon as your reply is finished. End with one or two sentences now."}
    return {"ok": True, "answer": "not now: do not restart; say in your reply what takes effect only after a restart"}


def delete_file(guard, project, args):
    """The `delete_file` tool: only a file of the open project, only after a yes, kept for Undo first."""
    args = own_paths(project, dict(args))
    path = guard.target("delete_file", args)
    if not path.is_file():
        raise Fail(f"delete_file: no such file: {args.get('path')}")
    guard.before("delete_file", args)
    path.unlink()
    return {"ok": True, "deleted": str(path.relative_to(guard.project)), "note": "Undo (the panel's button) brings it back"}


def show_picture(project, args, live_port, show, call_id):
    """The `show` tool: the picture goes into the chat (a copy kept beside it) and the person answers yes or no."""
    path = str(args.get("path") or "")
    if path:
        p = pathlib.Path(path) if os.path.isabs(path) else ROOT / path
        if not p.is_file() and project:
            p = pathlib.Path(project) / path
        source = {"picture": str(p)}
    else:
        source = khy_agent.call("live", what="shot", port=live_port)
    kept = keep_pictures(source, project, call_id)
    if not kept:
        raise Fail("show: no picture to show (give the path of a PNG you took, or leave it out for a picture of the open editor)")
    said = show(kept[0], str(args.get("question") or "Is this what you meant?"))
    out = {"ok": True, "picture": kept[0]}
    if said is None:
        return {**out, "answer": "none: they have not answered; say what you showed and ask them in your reply"}
    word, _, comment = said.partition(" ")
    if word.lower() == "yes":
        return {**out, "answer": "yes: that is what they want"}
    return {**out, "answer": "no: that is not it", "their_words": comment.strip() or "(nothing; ask what is different)"}


CODE_FILES = {".cpp", ".h", ".hpp", ".c", ".cc", ".vert", ".frag", ".comp", ".glsl"}


def game_program(project):
    """The engine's folder of the program the project runs in (game.json "host"), where its C++ lives: games/<host>."""
    try:
        host = json.loads((pathlib.Path(project) / "game.json").read_text(encoding="utf-8")).get("host")
    except (OSError, ValueError, AttributeError, TypeError):
        host = None
    return host if isinstance(host, str) and re.fullmatch(r"[a-z0-9_]+", host or "") else None


def engine_code(p, project=None):
    """True for a file of the engine the assistant may change with a yes: C++ and shaders of the engine (engine/) and of the
    open game's own program (games/<host>/); and, in the engine's source folder (not an install, whose docs an update
    replaces), the engine's tests (tests/, C++) and its manual pages (docs/ and engine/ .md). G134 step 2 (the person's
    battle_test chat, 3 Dec): asked to finish an engine change, it said "I can't change the docs from here" and "I can't add
    tests from here" and left both undone. Never generated files (engine/api/, docs/api/), other games, build files, the
    assistant's own tools, builds or the play folder."""
    try:
        rel = p.relative_to(ROOT).as_posix()
    except ValueError:
        return False
    host = game_program(project) if project else None
    if rel.startswith(("engine/api/", "docs/api/")):
        return False
    if bool(host) and rel.startswith(f"games/{host}/") or rel.startswith("engine/"):
        if p.suffix in CODE_FILES:
            return True
    source = (ROOT / "engine" / "src").is_dir()
    if source and rel.startswith("tests/") and p.suffix in CODE_FILES:
        return True
    return source and rel.startswith(("docs/", "engine/")) and p.suffix == ".md"


class Guard:
    """What keeps the assistant in bounds (docs/ASSISTANT.md "What keeps it safe"):
    - a picture or another file a run makes goes in the open project or the build's agent folder, nowhere else;
    - it changes files inside the open project's folder, and C++ or shaders of the engine and the game's program
      (engine_code) with a yes for each file;
      never another project's folder outside the engine, the assistant's own files (tools/agent, the project's
      assistant config, its .khy folder: the conversation and the undo copies) or build and play folders;
    - before it changes a file, the file is copied to <project>/.khy/assistant/undo/<turn>/, so `--undo` puts the whole
      last turn back;
    - replacing a whole file that is there already, deleting a key and making a new game wait for your yes
      (`confirm` in the config: ask, the default; always, for every change; never);
    - the editor's live link may not close the editor or open another project;
    - Lua it runs in the game is the game's sandboxed Lua (no files, no programs).
    It has no shell: only the engine's own tools (TOOLS) and the MCP servers you list."""

    def __init__(self, project, confirm="ask", answer=None, stamp=None):
        self.project = pathlib.Path(project).resolve() if project else None
        khy_agent.allow_project(self.project)  # a project made outside the engine folder (New project) is the game to edit
        self.confirm = confirm if confirm in ("ask", "always", "never") else "ask"
        self.answer = answer  # a function (question) -> bool; None refuses whatever needs a yes
        self.stamp = stamp or time.strftime("%Y%m%d-%H%M%S")
        self.saved = set()

    def undo_dir(self):
        return self.project / ".khy" / "assistant" / "undo" / self.stamp

    def target(self, name, args):
        key = "path" if args.get("path") else "file"
        rel = args.get(key) or ""
        if not self.project:
            raise Fail(f"{name}: no project is open, so nothing can be changed")
        p = (ROOT / rel).resolve() if rel else None
        if p and not p.exists() and not (p == self.project or self.project in p.parents):
            # A path inside the project ("scripts/game.lua", as the model sees the project) is the project's file: the
            # engine's tools take paths from the engine folder, so it is handed on in that form. Only when the engine has no such
            # file: "engine/src/Application.cpp" stays the engine's (and is refused).
            own = (self.project / rel).resolve()
            # "project/scripts/a.lua" where the open folder is itself called `project` (the model copies the name from a listing): the project's
            # own scripts/, not a nested project/project/scripts (trial 4, pickup: the file went there and nothing in scripts/ changed).
            if rel.startswith(self.project.name + "/") and not own.exists():
                own = (self.project / rel[len(self.project.name) + 1:]).resolve()
            # "games/<project>/notes/a.md" for a project outside the engine's games/ (G286, BUILD 179adf965: notes/hello.md
            # went to <project>/games/proj/notes/hello.md): the model wrote where a game usually lives; it is the project's own.
            inner = in_project_form(self.project, rel)
            if inner is not None and not own.exists():
                own = (self.project / inner).resolve()
            if own == self.project or self.project in own.parents:
                p = own
                args[key] = os.path.relpath(own, ROOT)
        if p and not (p == self.project or self.project in p.parents):
            if engine_code(p, self.project):
                return p
            raise Fail(f"{name}: only files in the open project's folder, or C++ and shaders of the engine and this game's program "
                       f"(and in the engine's source folder its tests and manual pages), can be changed (asked: {rel})")
        if not p:
            raise Fail(f"{name}: only files in the open project's folder can be changed (asked: nothing)")
        inner = p.relative_to(self.project).parts
        if inner and (inner[0] == ".khy" or inner[0] in ("assistant.yaml", "assistant.json")):
            raise Fail(f"{name}: {rel} belongs to the assistant itself and is not changed by it")
        if any(part.lower().rstrip(". ") == ".git" for part in inner):
            # Settings and hooks in there start programs the next time anyone uses Git (review R66).
            raise Fail(f"{name}: {rel} is Git's own; use Source Control or the git program for it")
        return p

    def ask(self, question):
        if self.answer is None:
            raise Fail(f"needs your yes, and nobody can answer here: {question}")
        if not self.answer(question):
            raise Fail(f"you said no: {question}")

    def before(self, name, args):
        if name == "new":
            if self.project:
                # Trial 1: asked for "a coin", the model made a whole new game next to the open one and edited games/my_games.cmake. The open
                # project is the person's game: more things go INTO it. Another game is made with the editor's New project, not by the assistant.
                raise Fail("new: a project is open, so a new game is not made. Add to the open project instead: write a new file in its scripts/ "
                           "folder. (To start another game the person uses File > New project in the editor.)")
            if self.confirm != "never":
                self.ask(f"Make a new game '{args.get('name')}' in games/?")
            return
        if name == "live":
            if args.get("what") in ("quit", "open"):
                raise Fail(f"live {args.get('what')}: the assistant does not close the editor or switch projects")
            if args.get("what") == "shot" and args.get("arg"):
                args["arg"] = self.picture("live shot", args["arg"])
            return
        if name in ("run", "shot"):
            self.run_files(name, args)
            return
        if name == "build":
            if self.confirm != "never":
                self.ask("Build the engine and games now? It takes a few minutes; the open editor keeps running until a restart.")
            return
        if name == "export":
            if args.get("out"):
                self.output_place(name, args["out"], (ROOT / "dist",))
            if self.confirm != "never":
                self.ask(f"Make the release of {args.get('name')} for {args.get('platform') or 'linux'}? It packs every asset and takes some minutes.")
            return
        if name not in WRITERS and name != "delete_file":
            return
        self.change(name, self.target(name, args), args)

    def output_place(self, name, rel, places):
        """`rel` in full when it lies in the open project or one of `places`; Fail otherwise. A path is read as the tools
        read it: from the engine folder."""
        p = (ROOT / os.path.expanduser(str(rel))).resolve()
        for place in (self.project, *places):
            if place and (p == place.resolve() or place.resolve() in p.parents):
                return p
        raise Fail(f"{name}: a picture or another output file goes in the open project's folder or the build's agent folder; "
                   f"leave the path out for the usual place (asked: {rel})")

    def picture(self, name, rel):
        """Where a tool may write the picture `rel`, in full. The agent's own work folder is free; in the project it is a change
        like `write`: a yes before it replaces a file, and Undo."""
        if pathlib.Path(str(rel)).suffix.lower() != ".png":
            raise Fail(f"{name}: a picture's path ends in .png (asked: {rel})")
        full = (ROOT / os.path.expanduser(str(rel))).resolve()
        if (khy_agent.build_dir() / "agent").resolve() in full.parents:
            return str(full)
        if self.project and not full.exists() and not (self.project in full.parents) and not os.path.isabs(str(rel)):
            full = (self.project / str(rel)).resolve()  # "shots/a.png", as the model sees the project
        self.output_place(name, full, ())
        self.change("write", self.target(name, {"path": str(full)}), {})
        return str(full)

    def run_files(self, name, args):
        """The files `run` and `shot` name: the pictures (picture), and any path in an engine switch, because many of
        those are files the engine writes (KHY_SHOTS, KHY_INPUT_RECORD, KHY_VERIFY_DUMP...)."""
        env = args.get("env") or []
        for item in [env] if isinstance(env, str) else env:
            for piece in re.split(r"[,;]", str(item).partition("=")[2]):
                piece = re.sub(r"^@|^\d+:", "", piece.strip())
                file = re.sub(r":\d+$", "", piece)  # KHY_EDITOR_DUMP=file:frame
                if re.search(r"[/\\~]|\.[A-Za-z]\w*$", file) or (file and (ROOT / file).exists()):
                    self.output_place(f"{name} env {item}", file, (khy_agent.build_dir() / "agent",))
        if name == "shot" and args.get("out"):
            args["out"] = self.picture(name, args["out"])
        if name == "run" and args.get("shots"):
            shots = []
            for spec in filter(None, str(args["shots"]).split(",")):
                frame, sep, path = spec.partition(":")
                shots.append(f"{frame}:{self.picture(name, path)}" if sep and path else frame)
            args["shots"] = ",".join(shots)

    def change(self, name, p, args):
        """Before `p` is changed: the yes it needs, and its copy for Undo."""
        engine = not (p == self.project or self.project in p.parents)
        existed = p.is_file()
        big = (name == "write" and existed) or (name == "set" and args.get("delete")) or name == "delete_file"
        if engine:
            if p not in self.saved:  # the engine is every game's: a yes for each of its files, whatever `confirm` says
                self.ask(f"Change the engine's {p.relative_to(ROOT).as_posix()}? Every game uses the engine; Undo puts it back.")
        elif self.confirm == "always" or (self.confirm == "ask" and big):
            what = "Delete" if name == "delete_file" else "Replace the whole of" if name == "write" else "Delete a key in" if big else f"{name.capitalize()}"
            self.ask(f"{what} {p.relative_to(self.project).as_posix()}?")
        if p in self.saved:
            return
        self.saved.add(p)
        d = self.undo_dir()
        d.mkdir(parents=True, exist_ok=True)
        rel = p.relative_to(ROOT if engine else self.project).as_posix()
        copies = d / ("engine" if engine else "files")
        if existed:
            (copies / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, copies / rel)
        manifest = d / "manifest.json"
        items = json.loads(manifest.read_text(encoding="utf-8")) if manifest.is_file() else []
        items.append({"path": rel, "existed": existed, **({"engine": True} if engine else {})})
        manifest.write_text(json.dumps(items, indent=1), encoding="utf-8")


def file_answer(project, wait=600.0):
    """Asks through the editor's panel: an `ask` event, then the panel writes yes or no to answer-<n> (Allow / Refuse)."""
    count = [0]

    def asked(kind, **fields):
        count[0] += 1
        f = pathlib.Path(project).resolve() / ".khy" / "assistant" / f"answer-{count[0]}"
        f.parent.mkdir(parents=True, exist_ok=True)
        f.unlink(missing_ok=True)
        emit(kind, id=count[0], file=str(f), **fields)  # the panel writes the answer to this very file
        end = time.monotonic() + wait
        while time.monotonic() < end:
            if f.is_file():
                said = f.read_text(encoding="utf-8").strip()
                if said:  # the panel may still be writing
                    f.unlink(missing_ok=True)
                    return said
            time.sleep(0.2)
        emit("unanswered", id=count[0], minutes=round(wait / 60))  # the panel takes the question away
        return None

    def answer(question):
        return (asked("ask", text=question) or "").lower() == "yes"
    answer.show = lambda path, question: asked("picture", path=path, text=question)
    answer.restart = lambda reason: (asked("restart", text=reason) or "").lower() == "yes"
    return answer


def terminal_answer(question):
    print(f"{question} [y/N] ", end="", file=sys.stderr, flush=True)
    return sys.stdin.readline().strip().lower() in ("y", "yes")


def undo_last(project):
    """Puts back every file the last turn that changed something changed; files it made are removed."""
    base = pathlib.Path(project).resolve() / ".khy" / "assistant" / "undo"
    turns = sorted(d for d in base.iterdir() if (d / "manifest.json").is_file()) if base.is_dir() else []
    if not turns:
        raise Fail("nothing to undo: the assistant has not changed any file of this project")
    d = turns[-1]
    done = []
    for item in json.loads((d / "manifest.json").read_text(encoding="utf-8")):
        dest = (ROOT if item.get("engine") else pathlib.Path(project).resolve()) / item["path"]
        if item["existed"]:
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(d / ("engine" if item.get("engine") else "files") / item["path"], dest)
        elif dest.is_file():
            dest.unlink()
        done.append(item["path"])
    shutil.rmtree(d)
    return done


def in_project_form(project, rel):
    """`rel` as a path inside the open project when the model named the project the way a game in the engine is named
    ("games/<name>/scripts/a.lua", "demos/<name>/...") but the project is not that folder; None otherwise."""
    p = pathlib.Path(project).resolve()
    for base in ("games", "demos"):
        head = f"{base}/{p.name}/"
        if rel.replace("\\", "/").startswith(head) and (ROOT / base / p.name).resolve() != p:
            return rel.replace("\\", "/")[len(head):]
    return None


def own_paths(project, args):
    """A model names files the way the project shows them (scripts/game.lua, graphs/a.json, project/scripts): the engine's tools want the
    path from the engine folder. A path that is not there but is in the open project is handed on in full."""
    if not project:
        return args
    p = pathlib.Path(project).resolve()
    out = dict(args)
    for key in ("path", "file", "name"):
        v = out.get(key)
        if not isinstance(v, str) or not v:
            continue
        v = v.strip()
        if key == "name" and "/" not in v and "." not in v and (not (p / v).is_dir() or any(x["name"] == v for x in khy_agent.all_projects())):
            continue  # a bare name is a project's, unless it is a folder of the open project that no project is called
        if (ROOT / v).exists() and not (key == "name" and (ROOT / v).resolve() != p and not (ROOT / v).is_dir()):
            continue
        for cand in (v, v[len(p.name) + 1:] if v.startswith(p.name + "/") else None):
            if cand and (p / cand).exists():
                # From the engine folder when the project is inside it; otherwise the full path. A "../../home/..." path
                # meant nothing to the editor, which reads relative paths from the project (task 236: "where is the jump
                # code" found the file, then the highlight failed with "can't read ../../../../...").
                rel = os.path.relpath(p / cand, ROOT)
                out[key] = str((p / cand).resolve()) if rel.startswith("..") else rel
                break
        else:
            inner = in_project_form(p, v)
            if inner is not None:  # "games/<project>/..." for a project outside games/ (G286): the project's own file
                r = os.path.relpath(p / inner, ROOT)
                out[key] = str((p / inner).resolve()) if r.startswith("..") else r
            elif v.startswith(p.name + "/") and not (p / v).exists():  # a file still to be made: the project's own folder, not a nested one
                out[key] = os.path.relpath(p / v[len(p.name) + 1:], ROOT)
    return out


def own_project_name(project, args):
    """The tools take a project by its name: "." , the folder path or an empty name (what a model writes for "the open project") mean it."""
    if not project or not isinstance(args.get("name"), str):
        return args
    p = pathlib.Path(project).resolve()
    given = args["name"].strip().rstrip("/")
    here = {"", ".", p.name, str(p), os.path.relpath(p, ROOT)}
    if given in here or (ROOT / given).resolve() == p or (p / given).resolve() == p:
        return {**args, "name": p.name}
    return args


_API = {}


def api_index():
    """{table: {function: source}} from docs/api/lua/*.yaml: every engine function a script may call, and the file that makes it."""
    if _API:
        return _API
    for y in sorted((ROOT / "docs" / "api" / "lua").glob("*.yaml")):
        text = y.read_text(encoding="utf-8", errors="replace")
        t = re.search(r"^table:\s*(\w+)", text, re.M)
        if not t or y.name.startswith("_"):
            continue
        funcs = _API.setdefault(t.group(1), {})
        for m in re.finditer(r"^- name:\s*(\w+)\s*$(.*?)(?=^- name:|\Z)", text, re.M | re.S):
            src = re.search(r"^\s+source:\s*(\S+)", m.group(2), re.M)
            funcs[m.group(1)] = src.group(1) if src else ""
    return _API


def hook_names():
    """The events hook.Add takes, from docs/api/lua/_hooks.yaml."""
    f = ROOT / "docs" / "api" / "lua" / "_hooks.yaml"
    return set(re.findall(r"^- name:\s*(\w+)", f.read_text(encoding="utf-8", errors="replace"), re.M)) if f.is_file() else set()


_TEMPLATE_CODE = []


def template_registers(ns, fn):
    """True when the starter game's own C++ registers ns.fn (registerFunction("player", "speedScale", ...))."""
    if not _TEMPLATE_CODE:
        _TEMPLATE_CODE.append("".join(f.read_text(encoding="utf-8", errors="replace") for f in (ROOT / "games" / "template").rglob("*.cpp")))
    return re.search(rf'"{re.escape(ns)}"\s*,\s*"{re.escape(fn)}"', _TEMPLATE_CODE[0]) is not None


def api_problems(lua, project=None):
    """Calls like audio.PlayTone( in `lua` that the API reference does not know (with the nearest real names), and calls that exist only in
    another game's own code (p2.speedScale is Chaos Buddies'). A model that guesses names is told at once, not after a failed run."""
    import difflib
    lua = re.sub(r"--[^\n]*", "", lua)  # a call named in a comment is not a call
    api, out = api_index(), []
    own = {pathlib.Path(project).name} if project else set()
    scripts = []
    if project:
        try:  # a copy of a game runs that game's program: its id is "local.<game>.<name>"
            ident = str(json.loads((pathlib.Path(project) / "game.json").read_text(encoding="utf-8")).get("id", "")).split(".")
            own.update(ident[1:2] if ident[:1] == ["local"] else [])
        except (OSError, ValueError, AttributeError):
            pass
        scripts = [f.read_text(encoding="utf-8", errors="replace") for f in (pathlib.Path(project) / "scripts").glob("*.lua")]
    hooks = hook_names()
    game_cpp = "".join(f.read_text(encoding="utf-8", errors="replace") for g in own for f in (ROOT / "games" / g / "src").glob("*.cpp"))
    mine_text = "\n".join([lua, *scripts])
    # A script may fire its own event, or hear another script's of the same game.
    own_events = set(re.findall(r"hook\.Run\(\s*[\"']([^\"']+)[\"']", mine_text))
    own_events |= {n for n in re.findall(r"hook\.Add\(\s*[\"']([^\"']+)[\"']", lua) if f'"{n}"' in game_cpp}  # the game's own C++ fires it
    for name in dict.fromkeys(re.findall(r"hook\.Add\(\s*[\"']([^\"']+)[\"']", lua)):
        if hooks and name not in hooks and name not in own_events:
            out.append({"call": f'hook.Add("{name}")', "problem": f'there is no engine event "{name}" (unless a script fires it with hook.Run): it never runs. To notice the player reaching something, use a '
                                                                   '"Think" hook and compare distances every frame',
                        "did_you_mean": difflib.get_close_matches(name, sorted(hooks), n=4, cutoff=0.3) or ["Init", "Think", "Tick", "Contact"]})
    code = re.sub(r"\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", '""', lua)  # "cb.hud" as a name is not a call
    for ns, fn in sorted(set(re.findall(r"(?<![.\w])([a-z]\w*)\.(\w+)\s*[({\"]", code))):  # shared.cb.x( is the scripts' own
        if ns not in api:
            continue
        if scripts and re.search(rf"^\s*(?:local\s+)?(?:function\s+{ns}[.:]|{ns}\s*=)", mine_text, re.M):
            continue  # the scripts' own table of that name
        if re.search(rf"\b(?:if|and)\s+{ns}\.{fn}\s+(?:then|and)\b", code):
            continue  # asked for first: skipped where it is missing
        funcs = api[ns]
        if fn not in funcs:
            out.append({"call": f"{ns}.{fn}", "problem": f"{ns}.{fn} is not in the API reference (docs/api/lua/{ns}.yaml): do not guess a name, look it up with `docs`",
                        "did_you_mean": [f"{ns}.{x}" for x in difflib.get_close_matches(fn, list(funcs), n=4, cutoff=0.4)]
                                        or [f"{ns}.{x}" for x in list(funcs)[:6]]})
            continue
        m = re.match(r"games/(\w+)/(.+?)(?::\d+)?$", funcs[fn])
        # Only when the starter game (whose code every game shares: its player) does NOT register this name too. Its files
        # move (the shared player went from src/ to animation/), so every C++ file of it is looked through.
        if m and m.group(1) not in {"template", *own} and not template_registers(ns, fn):
            out.append({"call": f"{ns}.{fn}", "problem": f"{ns}.{fn} exists only in the game '{m.group(1)}' (its own C++), not in the engine or the starter game: "
                                                         "it will fail here. Say so, or use something that is in every game."})
    return out


def still_broken(project, written):
    """For each .lua file written this turn that still calls something the API check flags: 'scripts/game.lua calls player.speedScale'."""
    out = []
    for path in sorted(written):
        if not path.endswith(".lua"):
            continue
        p = ROOT / path
        if p.is_file():
            bad = api_problems(p.read_text(encoding="utf-8", errors="replace"), project)
            if bad:
                out.append(f"{pathlib.Path(path).name} still calls " + ", ".join(b["call"] for b in bad[:3]))
                continue
            try:
                r = khy_agent.call("check", what=str(p))
            except (Fail, khy_agent.Fail):
                continue
            if r.get("ok") is False:
                d = (r.get("diagnostics") or [{}])[0]
                out.append(f"{pathlib.Path(path).name} fails the Lua checker (line {d.get('line')}: {d.get('message')})")
    return out


def lua_problem(project, name, args):
    """After a write or edit of a .lua file: what the engine's Lua checker says about it (so a typo shows at once, with the line)."""
    args = own_paths(project, args)  # the model's spelling (project/scripts/a.lua) as the engine's tools find it
    path = str(args.get("path") or args.get("file") or "")
    if name not in ("write", "edit", "append", "insert", "replace_lines") or not path.endswith(".lua"):
        return None
    p = (ROOT / path) if (ROOT / path).exists() else pathlib.Path(project).resolve() / path
    try:
        r = khy_agent.call("check", what=str(p))
    except (Fail, khy_agent.Fail):
        return None
    problems = api_problems(p.read_text(encoding="utf-8", errors="replace"), project) if p.is_file() else []
    if r.get("ok") and not problems:
        return {"ok": True}
    if r.get("ok"):
        return {"ok": True, "api_problems": problems}
    return {"ok": False, "api_problems": problems or None, "diagnostics": [{k: d.get(k) for k in ("line", "col", "message")} for d in (r.get("diagnostics") or [])[:4]] or r.get("error")}


def run_build(command, args, timeout=None):
    """The config's `buildCommand` (a script that builds where this person builds, e.g. on another computer) instead of the
    plain local build. It is stopped after `buildMinutes` (60 by default, G134)."""
    timeout = timeout or BUILD_MINUTES * 60
    try:
        r = subprocess.run(command, shell=True, cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=timeout)
    except subprocess.TimeoutExpired:
        raise Fail(f"build: stopped after {timeout // 60} minutes")
    out = r.stdout + r.stderr
    probs = khy_agent.compiler_problems(out)
    # G134 step 2 (battle_test chat, 3 Dec): "built, no errors" twice, then "I can't find a new battle_test program from that build"
    # and a read of agent/_/build.log, which only the plain build wrote. The whole output goes there too, and the end of it comes
    # back even when it built: a build command says where it put the programs.
    log = None
    try:
        log = khy_agent.work_dir() / "build.log"
        log.write_text(out, encoding="utf-8", errors="replace")
    except OSError:
        log = None
    lines = out.splitlines()
    return {"ok": r.returncode == 0, "errors": [x for x in probs if x["level"] == "error"],
            "warnings": [x for x in probs if x["level"] == "warning"], "tail": "\n".join(lines[-40:] if r.returncode else lines[-12:]),
            **({"log": os.path.relpath(log, ROOT)} if log else {})}


def run_engine_tool(name, args, project, live_port, guard=None, build_command=None):
    if name not in TOOLS:
        raise Fail(f"no tool '{name}'")
    args = own_paths(project, own_project_name(project, args))
    if name == "import_asset" and project:
        args = {**args, "project": str(pathlib.Path(project).resolve())}  # only ever into the open project
    if project and name in ("run", "shot", "log", "verify", "export") and isinstance(args.get("name"), str) and args["name"] != pathlib.Path(project).name:
        # Trial 3 (speed): the model ran the registered demo "walk_demo", saw no error from ITS script and told the person the change worked.
        raise Fail(f"{name}: '{args['name']}' is another game. Your open project is `{pathlib.Path(project).name}`: use that name, so you test your own changes.")
    (guard or Guard(project, "never")).before(name, args)
    if name == "build" and build_command:
        return run_build(build_command, args)
    if name == "highlight" and not args.get("clear"):
        # It stays until the person clicks it: a timed mark faded before they had read the answer that names it (task 236).
        args = {k: v for k, v in args.items() if k != "seconds"}
    if name in EDITOR_ONLY and live_port and not args.get("port"):
        args = {**args, "port": live_port}
    result = khy_agent.call(name, **args)
    if name in ("run", "shot") and isinstance(result, dict):
        result = with_run_hints(result)
    return result


def with_run_hints(result):
    """What a model needs to read in a run's errors: which are its script's, and what the usual Lua messages mean."""
    errors = [str(e) for e in result.get("errors") or []]
    mine = [e for e in errors if e.startswith("Scripts:")]
    hints = []
    if errors and not mine:
        hints.append("None of these errors comes from your script (they are the headless software renderer's messages): your script ran. "
                     "Say so plainly; do not call them warnings about textures.")
    for e in mine:
        m = re.search(r"index a nil value \((?:global|local|upvalue) '(\w+)'\)", e)
        if m:
            hints.append(f"'{m.group(1)}' is nil where it is used: a name is only there after `local {m.group(1)} = ...` runs ABOVE the line (for a function "
                         f"called with a dot, make the table first: `local {m.group(1)} = {{}}`), and a local made inside a function is not visible outside it.")
        m = re.search(r"call a nil value \(field '(\w+)'\)", e)
        if m:
            hints.append(f"the engine has no function '{m.group(1)}' there: look the right one up with `docs` and the table's reference "
                         "(docs/api/lua/<table>.yaml), do not guess another name.")
    if hints:
        result = {**result, "hint": " ".join(dict.fromkeys(hints))[:700]}
    return result


class McpServer:
    """A stdio MCP server from the config (Blender's, for one): started on first use, tools listed, tools called."""

    def __init__(self, spec):
        self.spec, self.proc, self.next_id, self.tools = spec, None, 1, []

    def start(self):
        env = {**os.environ, **{str(k): str(v) for k, v in (self.spec.get("env") or {}).items()}}
        cmd = [str(self.spec["command"])] + [str(a) for a in self.spec.get("args") or []]
        try:
            self.proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=env)
        except OSError as e:
            raise Fail(f"can't start MCP server '{self.spec.get('name')}': {e}") from e
        self.ask("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "khy-assistant", "version": "1"}})
        self.proc.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
        self.proc.stdin.flush()
        self.tools = self.ask("tools/list", {}).get("tools", [])

    def ask(self, method, params):
        msg_id = self.next_id
        self.next_id += 1
        self.proc.stdin.write(json.dumps({"jsonrpc": "2.0", "id": msg_id, "method": method, "params": params}) + "\n")
        self.proc.stdin.flush()
        while True:
            line = self.proc.stdout.readline()
            if not line:
                raise Fail(f"MCP server '{self.spec.get('name')}' closed")
            msg = json.loads(line)
            if msg.get("id") == msg_id:
                if "error" in msg:
                    raise Fail(f"MCP server '{self.spec.get('name')}': {msg['error'].get('message')}")
                return msg.get("result", {})

    def call(self, name, args):
        r = self.ask("tools/call", {"name": name, "arguments": args})
        return {"ok": not r.get("isError"), "text": "\n".join(c.get("text", "") for c in r.get("content", []) if c.get("type") == "text")}

    def stop(self):
        if self.proc:
            self.proc.terminate()
            for pipe in (self.proc.stdin, self.proc.stdout):
                if pipe:
                    pipe.close()
            self.proc.wait()


class McpHttpServer:
    """An MCP server on the network, over streamable HTTP (MCP 2025-06-18, "Streamable HTTP" transport): the engine's own
    khy MCP served from another machine, for one. Its address is `url`, or the first address in `urlFile`."""

    def __init__(self, spec):
        self.spec, self.next_id, self.tools, self.session = spec, 1, [], ""

    def start(self):
        self.url = url_in(self.spec["urlFile"], "MCP address") if self.spec.get("urlFile") else str(self.spec["url"])
        self.key = secret(self.spec)
        self.ask("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "khy-assistant", "version": "1"}})
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})
        self.tools = self.ask("tools/list", {}).get("tools", [])

    def send(self, msg):
        req = urllib.request.Request(self.url, data=json.dumps(msg).encode(), method="POST",
                                     headers={"Content-Type": "application/json", "Accept": "application/json, text/event-stream"})
        if self.session:
            req.add_header("Mcp-Session-Id", self.session)
        if self.key:
            req.add_header("Authorization", f"Bearer {self.key}")
        name = self.spec.get("name")
        try:
            r = urllib.request.urlopen(req, timeout=float(self.spec.get("timeout", 600)))
        except urllib.error.HTTPError as e:
            raise Fail(f"MCP server '{name}' said {e.code}: {e.read().decode('utf-8', errors='replace')[:300]}") from e
        except (urllib.error.URLError, TimeoutError, OSError) as e:
            raise Fail(f"can't reach MCP server '{name}': {getattr(e, 'reason', e)}") from e
        self.session = r.headers.get("Mcp-Session-Id") or self.session
        return r

    def ask(self, method, params):
        msg_id = self.next_id
        self.next_id += 1
        with self.send({"jsonrpc": "2.0", "id": msg_id, "method": method, "params": params}) as r:
            if "text/event-stream" in (r.headers.get("Content-Type") or ""):
                msgs = (json.loads(line[5:]) for raw in r for line in [raw.decode("utf-8", errors="replace").strip()] if line.startswith("data:"))
            else:
                body = json.loads(r.read().decode("utf-8", errors="replace") or "null")
                msgs = iter(body if isinstance(body, list) else [body])
            for msg in msgs:
                if isinstance(msg, dict) and msg.get("id") == msg_id:
                    if "error" in msg:
                        raise Fail(f"MCP server '{self.spec.get('name')}': {msg['error'].get('message')}")
                    return msg.get("result", {})
        raise Fail(f"MCP server '{self.spec.get('name')}' gave no answer to {method}")

    call = McpServer.call

    def stop(self):
        pass


# ---------------------------------------------------------------- the conversation

def chat_file(project):
    base = pathlib.Path(project) if project else ROOT
    return base / ".khy" / "assistant" / "chat.json"


def chat_titles(project):
    """The names given to conversations (a tab double-clicked in the panel), by file: {"chat.json": "Doors", ...}."""
    try:
        t = json.loads((chat_file(project).parent / "titles.json").read_text(encoding="utf-8"))
        return {k: v for k, v in t.items() if isinstance(k, str) and isinstance(v, str)} if isinstance(t, dict) else {}
    except (OSError, ValueError):
        return {}


def save_chat_titles(project, titles):
    f = chat_file(project).parent / "titles.json"
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(json.dumps({k: v for k, v in titles.items() if v}, indent=1), encoding="utf-8")


def move_chat_title(project, old, new):
    """A conversation's file changed name (kept, or opened again): its title goes with it."""
    titles = chat_titles(project)
    if old in titles:
        titles[new] = titles.pop(old)
        save_chat_titles(project, titles)
    elif new in titles:  # a stale title on the new name never shows on another conversation
        titles.pop(new)
        save_chat_titles(project, titles)


def chat_summary(f, titles):
    """One conversation file as the History list shows it: file, when, first words, messages, title; None when unreadable."""
    try:
        msgs = json.loads(f.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if not isinstance(msgs, list):
        return None
    said = [m for m in msgs if isinstance(m, dict) and m.get("role") == "user" and not m.get("_internal")
            and isinstance(m.get("content"), str)]
    first = " ".join(said[0]["content"].split())[:80] if said else ""
    stamp = f.stem[len("chat-"):]
    try:
        when = time.strftime("%Y-%m-%d %H:%M", time.strptime(stamp, "%Y%m%d-%H%M%S"))
    except ValueError:
        when = stamp if f.stem.startswith("chat-") else time.strftime("%Y-%m-%d %H:%M", time.localtime(f.stat().st_mtime))
    replies = [m for m in msgs if isinstance(m, dict) and m.get("role") == "assistant" and isinstance(m.get("content"), str) and m["content"].strip()]
    return {"file": f.name, "when": when, "first": first, "messages": len(said) + len(replies),  # questions and answers
            "title": titles.get(f.name, "")}


def kept_chats(project):
    """The conversations "New conversation" kept (chat-<time>.json), newest first: file, when, first words, messages."""
    out, titles = [], chat_titles(project)
    for f in sorted(chat_file(project).parent.glob("chat-*.json"), reverse=True):
        c = chat_summary(f, titles)
        if c:
            out.append(c)
    return out


def open_chat_summary(project):
    """The open conversation (chat.json) as History lists it, or None before anything was said (G287: BUILD 179adf965
    listed only the kept one of two conversations; the open one has to be in the list too)."""
    f = chat_file(project)
    return chat_summary(f, chat_titles(project)) if f.is_file() else None


def keep_open_chat(project):
    """Keeps the open conversation as chat-<time>.json (a new name if that second is taken) and starts counting afresh."""
    f = chat_file(project)
    if f.is_file():
        stamp = time.strftime("%Y%m%d-%H%M%S")
        kept, n = f.with_name(f"chat-{stamp}.json"), 1
        while kept.exists():
            kept, n = f.with_name(f"chat-{stamp}-{n}.json"), n + 1
        f.rename(kept)
        move_chat_title(project, f.name, kept.name)
    f.with_name("totals.json").unlink(missing_ok=True)  # the new conversation counts from nothing


def kept_chats_command(project, listing, open_name, clear, rename="", title="", delete=""):
    """--chats, --open-chat, --clear-chats, --delete-chat and --rename-chat: one JSON answer
    {chats, open, open_title, opened, cleared, deleted, error}."""
    if not project:
        return {"error": "give --project (the chat is kept in the project's folder)"}
    folder = chat_file(project).parent
    answer = {}
    if open_name:
        old = folder / pathlib.Path(open_name).name  # only a kept conversation in this folder, never a path elsewhere
        if not (old.name.startswith("chat-") and old.suffix == ".json" and old.is_file()):
            return {"error": f"no kept conversation {old.name}"}
        keep_open_chat(project)
        old.rename(chat_file(project))
        move_chat_title(project, old.name, chat_file(project).name)
        answer["opened"] = old.name
    if rename:
        name = pathlib.Path(rename).name  # the open one (chat.json) or a kept one, in this folder only
        if not (name == chat_file(project).name or (name.startswith("chat-") and name.endswith(".json"))):
            return {"error": f"no conversation {name}"}
        titles = chat_titles(project)
        titles[name] = " ".join(title.split())[:60]
        save_chat_titles(project, titles)
    if delete:
        # one kept conversation (G133: BUILD 179adf965 had only "delete all old"); never the open one, never a path elsewhere
        gone = folder / pathlib.Path(delete).name
        if not (gone.name.startswith("chat-") and gone.suffix == ".json" and gone.is_file()):
            return {"error": f"no kept conversation {gone.name}"}
        gone.unlink()
        titles = chat_titles(project)
        if titles.pop(gone.name, None) is not None:
            save_chat_titles(project, titles)
        answer["deleted"] = gone.name
    if clear:
        gone = 0
        for f in folder.glob("chat-*.json"):
            f.unlink(missing_ok=True)
            gone += 1
        answer["cleared"] = gone
        save_chat_titles(project, {k: v for k, v in chat_titles(project).items() if not k.startswith("chat-")})
    answer["chats"] = kept_chats(project)
    answer["open"] = open_chat_summary(project)
    answer["open_title"] = chat_titles(project).get(chat_file(project).name, "")
    return answer


def load_chat(project):
    try:
        return trim_chat(json.loads(chat_file(project).read_text(encoding="utf-8")), keep=None)
    except (OSError, ValueError):
        return []


def save_chat(project, messages):
    """Written whole to a new file, then put in place: a process killed while saving never leaves half a chat."""
    f = chat_file(project)
    f.parent.mkdir(parents=True, exist_ok=True)
    part = f.with_name(f.name + ".part")
    part.write_text(json.dumps(trim_chat(messages, keep=None), ensure_ascii=False, indent=1), encoding="utf-8")
    os.replace(part, f)


def trim_chat(messages, keep=None):
    """The newest `keep` messages, still a conversation a model server takes: no tool answer without its call, and a
    user message first (a long task's own words, else a note that earlier ones are left out)."""
    cut = max(0, len(messages) - keep) if keep else 0
    while cut < len(messages) and messages[cut].get("role") == "tool":
        cut += 1
    kept = messages[cut:]
    if kept and kept[0].get("role") != "user":
        asked = next((m for m in reversed(messages[:cut]) if m.get("role") == "user" and not m.get("_internal")), None)
        kept = [asked or {"role": "user", "_internal": True, "content": "(The earlier conversation is left out.)"}] + kept
    return kept


def transcribe(cfg, audio):
    speech = (cfg.get("speech") or [None])[0]
    if not speech:
        raise Fail("no speech server in the config (speech: in docs/ASSISTANT.md)")
    boundary = uuid.uuid4().hex
    data = pathlib.Path(audio).read_bytes()
    parts = []
    for k, v in (("model", str(speech.get("model") or "whisper-1")), ("response_format", "json")):
        parts.append(f'--{boundary}\r\nContent-Disposition: form-data; name="{k}"\r\n\r\n{v}\r\n'.encode())
    if speech.get("language"):
        parts.append(f'--{boundary}\r\nContent-Disposition: form-data; name="language"\r\n\r\n{speech["language"]}\r\n'.encode())
    parts.append(f'--{boundary}\r\nContent-Disposition: form-data; name="file"; filename="{pathlib.Path(audio).name}"\r\n'
                 f"Content-Type: audio/wav\r\n\r\n".encode() + data + b"\r\n")
    parts.append(f"--{boundary}--\r\n".encode())
    r = post(endpoint(speech, "/audio/transcriptions"), b"".join(parts), secret(speech), float(speech.get("timeout", 120)),
             f"multipart/form-data; boundary={boundary}")
    return str(r.get("text", "")).strip()


# ---------------------------------------------------------------- Anthropic's Messages API (provider: anthropic)
# The chat is kept in OpenAI's shape (chat.json works with any model); these turn it into a Messages API request
# (https://platform.claude.com/docs/en/api/messages: tool_use / tool_result blocks, x-api-key, anthropic-version) and
# the answer back. Plain HTTP like the rest of this file, so the assistant needs no SDK.

ANTHROPIC_VERSION = "2026-10-21"


TEXT_LIMIT = 100_000  # characters of one attached text file the model is sent
IMAGE_TYPES = {".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".webp": "image/webp", ".gif": "image/gif"}
VIDEO_TYPES = {".mp4", ".webm", ".mkv", ".mov", ".avi"}


def keep_attachments(paths, project):
    """The files the person attached, copied beside the chat (so they stay as they were). A video becomes up to six
    pictures from it (needs ffmpeg). Answers (files to send, notes for the person)."""
    into = chat_file(project).parent / "attachments" / time.strftime("%Y%m%d-%H%M%S")
    kept, notes = [], []
    for raw in paths:
        p = pathlib.Path(os.path.expanduser(raw))
        if not p.is_file():
            notes.append(f"{p.name}: no such file")
            continue
        into.mkdir(parents=True, exist_ok=True)
        if p.suffix.lower() in VIDEO_TYPES:
            ffmpeg, probe = shutil.which("ffmpeg"), shutil.which("ffprobe")
            if not ffmpeg or not probe:
                notes.append(f"{p.name}: a video needs ffmpeg on this PC to be turned into pictures")
                continue
            r = subprocess.run([probe, "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(p)], capture_output=True, text=True)
            length = float(r.stdout.strip() or 0) or 6.0
            for i in range(6):
                frame = into / f"{p.stem}-at-{length * (i + 0.5) / 6:.1f}s.png"
                subprocess.run([ffmpeg, "-loglevel", "error", "-y", "-ss", f"{length * (i + 0.5) / 6:.2f}", "-i", str(p), "-frames:v", "1",
                                "-vf", "scale='min(1280,iw)':-2", str(frame)], capture_output=True)
                if frame.is_file():
                    kept.append(str(frame))
            continue
        dst = into / p.name
        shutil.copy2(p, dst)
        kept.append(str(dst))
    return kept, notes


def attachment_blocks(paths):
    """What each attached file is to Claude: a picture, a PDF document, or its text."""
    out = []
    for raw in paths:
        p = pathlib.Path(raw)
        try:
            data = p.read_bytes()
        except OSError:
            out.append({"type": "text", "text": f"(the attached file {p.name} is gone)"})
            continue
        kind = p.suffix.lower()
        if kind in IMAGE_TYPES and (picture := picture_block(data, IMAGE_TYPES[kind])) is not None:
            out += [{"type": "text", "text": f"Attached picture {p.name}:"}, picture]
        elif kind == ".pdf" and len(data) <= 20_000_000:
            out.append({"type": "document", "title": p.name, "source": {"type": "base64", "media_type": "application/pdf", "data": base64.b64encode(data).decode()}})
        elif b"\x00" not in data[:4000]:
            out.append({"type": "text", "text": f"Attached file {p.name} (kept at {p}):\n" + data.decode("utf-8", errors="replace")[:TEXT_LIMIT]})
        else:
            out.append({"type": "text", "text": f"Attached file {p.name} ({len(data)} bytes, kept at {p}): not a kind you can look at directly."})
    return out


PICTURE_LIMIT = 3_700_000  # bytes of one PNG the model is sent (the API takes about 5 MB once encoded)
PICTURE_SIDE = 1568  # px: the longest side a picture is sent at (Claude's own advice; past 2000 a request with many pictures is refused)
PICTURES_KEPT = 12   # the newest pictures of a chat that are sent again; older ones become a line of text


def picture_size(data):
    """(width, height) of a PNG, JPEG, GIF or WebP from its header, or None."""
    try:
        if data.startswith(b"\x89PNG"):
            return int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")
        if data[:6] in (b"GIF87a", b"GIF89a"):
            return int.from_bytes(data[6:8], "little"), int.from_bytes(data[8:10], "little")
        if data[:4] == b"RIFF" and data[8:12] == b"WEBP":
            if data[12:16] == b"VP8X":
                return 1 + int.from_bytes(data[24:27], "little"), 1 + int.from_bytes(data[27:30], "little")
            if data[12:16] == b"VP8 ":
                return int.from_bytes(data[26:28], "little") & 0x3FFF, int.from_bytes(data[28:30], "little") & 0x3FFF
            return None
        if data[:2] == b"\xff\xd8":
            i = 2
            while i + 9 < len(data):
                if data[i] != 0xFF:
                    i += 1
                    continue
                marker, size = data[i + 1], int.from_bytes(data[i + 2:i + 4], "big")
                if 0xC0 <= marker <= 0xCF and marker not in (0xC4, 0xC8, 0xCC):
                    return int.from_bytes(data[i + 7:i + 9], "big"), int.from_bytes(data[i + 5:i + 7], "big")
                i += 2 + size
    except (IndexError, ValueError):
        return None
    return None


_fitted = {}


def fit_picture(data, media):
    """A picture as the model may take it: no side over PICTURE_SIDE and under PICTURE_LIMIT bytes (Kees 2026-12-04: an
    ultrawide screenshot made every request of the chat fail with a 400 'image dimensions exceed' error). Shrunk with
    Pillow when it is installed, else ffmpeg; (None, None) when it is too big and neither is there."""
    size = picture_size(data)
    if size and max(size) <= PICTURE_SIDE and len(data) <= PICTURE_LIMIT:
        return data, media
    key = hash(data)
    if key in _fitted:
        return _fitted[key]
    out = (None, None)
    try:
        import io
        from PIL import Image  # optional
        im = Image.open(io.BytesIO(data))
        im.thumbnail((PICTURE_SIDE, PICTURE_SIDE))
        buf = io.BytesIO()
        im.convert("RGB").save(buf, "JPEG", quality=85)
        out = (buf.getvalue(), "image/jpeg")
    except Exception:  # no Pillow, or a picture it can't read: ffmpeg
        ffmpeg = shutil.which("ffmpeg")
        if ffmpeg:
            r = subprocess.run([ffmpeg, "-loglevel", "error", "-i", "pipe:0", "-vf",
                                f"scale='min({PICTURE_SIDE},iw)':'min({PICTURE_SIDE},ih)':force_original_aspect_ratio=decrease",
                                "-frames:v", "1", "-q:v", "3", "-f", "image2", "-c:v", "mjpeg", "pipe:1"], input=data, capture_output=True)
            if r.returncode == 0 and r.stdout:
                out = (r.stdout, "image/jpeg")
    if out[0] is not None and len(out[0]) > PICTURE_LIMIT:
        out = (None, None)
    _fitted[key] = out
    return out


def picture_block(data, media):
    data, media = fit_picture(data, media)
    if data is None:
        return None
    return {"type": "image", "source": {"type": "base64", "media_type": media, "data": base64.b64encode(data).decode()}}


def image_block(path):
    try:
        data = pathlib.Path(path).read_bytes()
    except OSError:
        return None
    if not data.startswith(b"\x89PNG"):
        return None
    return picture_block(data, "image/png")


def keep_newest_pictures(messages_out, keep=PICTURES_KEPT):
    """Only the newest `keep` pictures of a request stay pictures; older ones become a line saying so (a long chat's
    pictures would pass the API's limits, and the model has already seen them)."""
    seen = 0
    for msg in reversed(messages_out):
        content = msg.get("content")
        if not isinstance(content, list):
            continue
        for holder in reversed(content):
            lists = [holder["content"]] if holder.get("type") == "tool_result" and isinstance(holder.get("content"), list) else []
            for lst in lists:
                for i in range(len(lst) - 1, -1, -1):
                    if lst[i].get("type") == "image":
                        seen += 1
                        if seen > keep:
                            lst[i] = {"type": "text", "text": "(an earlier picture, left out to keep the request small)"}
            if holder.get("type") == "image":
                seen += 1
                if seen > keep:
                    holder.clear()
                    holder.update({"type": "text", "text": "(an earlier picture, left out to keep the request small)"})
    return messages_out


def keep_pictures(result, project, call_id):
    """The PNG files a tool's answer names (shot, run with shots, live shot), copied beside the chat so they stay as they
    were when the model saw them."""
    found = re.findall(r'[^"\\]+?\.png', json.dumps(result, ensure_ascii=False))
    kept = []
    for i, raw in enumerate(dict.fromkeys(found)):
        p = pathlib.Path(raw) if os.path.isabs(raw) else ROOT / raw
        if not p.is_file() or p.stat().st_size > PICTURE_LIMIT or len(kept) >= 3:
            continue
        into = chat_file(project).parent / "shots"
        into.mkdir(parents=True, exist_ok=True)
        dst = into / f"{re.sub(r'[^A-Za-z0-9_-]', '', str(call_id))[-24:] or 'shot'}-{i}.png"
        if p.resolve() != dst.resolve():  # `show` names the kept copy itself
            shutil.copy2(p, dst)
        kept.append(str(dst))
    return kept


def to_anthropic(messages):
    system, out = "", []
    for m in messages:
        role = m.get("role")
        if role == "system":
            system += (("\n\n" if system else "") + str(m.get("content") or ""))
        elif role == "user":
            text = str(m.get("content") or "")
            files = m.get("_attach") or []
            out.append({"role": "user", "content": attachment_blocks(files) + [{"type": "text", "text": text}] if files else text})
        elif role == "assistant":
            if m.get("_anthropic"):  # Claude's own blocks, thinking included, sent back unchanged
                out.append({"role": "assistant", "content": m["_anthropic"]})
                continue
            blocks = [{"type": "text", "text": m["content"]}] if m.get("content") else []
            for c in m.get("tool_calls") or []:
                fn = c.get("function") or {}
                try:
                    args = json.loads(fn.get("arguments") or "{}")
                except ValueError:
                    args = {}
                blocks.append({"type": "tool_use", "id": c.get("id", ""), "name": fn.get("name", ""), "input": args})
            out.append({"role": "assistant", "content": blocks or [{"type": "text", "text": "(nothing)"}]})
        elif role == "tool":
            block = {"type": "tool_result", "tool_use_id": m.get("tool_call_id", ""), "content": str(m.get("content") or "")}
            pictures = [b for b in (image_block(p) for p in m.get("_images") or []) if b]
            if pictures:
                block["content"] = [{"type": "text", "text": block["content"] or "(no text)"}] + pictures
            if out and out[-1]["role"] == "user" and isinstance(out[-1]["content"], list):
                out[-1]["content"].append(block)  # all results of one step in one message
            else:
                out.append({"role": "user", "content": [block]})
    return system, keep_newest_pictures(out)


PROGRESS_MODELS = {"claude-opus-5-5", "claude-sonnet-5-5", "claude-fable-5-2"}


def read_stream(lines, on_delta):
    """A streamed Messages answer (server-sent events) put back together as the whole message; on_delta(kind, text) gets
    each piece of text as it arrives (kind "delta": the answer, "progress": its notes between tool calls)."""
    message, blocks, partial = {}, {}, {}
    for raw in lines:
        line = raw.decode("utf-8", errors="replace").strip()
        if not line.startswith("data:"):
            continue
        e = json.loads(line[5:].strip() or "{}")
        kind = e.get("type")
        if kind == "message_start":
            message = e.get("message") or {}
        elif kind == "content_block_start":
            blocks[e["index"]] = dict(e.get("content_block") or {})
        elif kind == "content_block_delta":
            b, d = blocks[e["index"]], e.get("delta") or {}
            if d.get("type") == "text_delta":
                b["text"] = b.get("text", "") + d.get("text", "")
                on_delta("delta", d.get("text", ""))
            elif d.get("type") == "input_json_delta":
                partial[e["index"]] = partial.get(e["index"], "") + d.get("partial_json", "")
            elif d.get("type") == "thinking_delta":
                b["thinking"] = b.get("thinking", "") + d.get("thinking", "")
                on_delta("progress", d.get("thinking", ""))
            elif d.get("type") == "signature_delta":
                b["signature"] = b.get("signature", "") + d.get("signature", "")
        elif kind == "content_block_stop" and e.get("index") in partial:
            try:
                blocks[e["index"]]["input"] = json.loads(partial[e["index"]] or "{}")
            except ValueError as x:
                raise Fail("the model's tool call was cut off; try again") from x
        elif kind == "message_delta":
            message.update(e.get("delta") or {})
            message["usage"] = {**(message.get("usage") or {}), **(e.get("usage") or {})}
        elif kind == "error":
            raise Fail(f"the model server said: {(e.get('error') or {}).get('message', 'an error')}")
    if "stop_reason" not in message or not message.get("stop_reason"):
        raise Fail("the answer stopped half way; try again")
    message["content"] = [blocks[i] for i in sorted(blocks)]
    return message


def read_openai_stream(lines, on_delta):
    """A streamed chat completion put back together as a whole answer; the text is passed on as it arrives, anything a
    thinking model writes before </think> (or in its own reasoning field, as Ollama and vLLM send it) passed on as
    progress, so the panel shows it working (G224: a local thinking model looked as if it never answered)."""
    message, calls, text, shown, thought = {"role": "assistant"}, {}, "", 0, 0
    finished = False
    for raw in lines:
        line = raw.decode("utf-8", errors="replace").strip()
        if not line.startswith("data:"):
            continue
        data = line[5:].strip()
        if data == "[DONE]":
            finished = True
            break
        choice = (json.loads(data).get("choices") or [{}])[0]
        d = choice.get("delta") or {}
        reasoning = d.get("reasoning") or d.get("reasoning_content") or ""
        if reasoning:
            on_delta("progress", reasoning)
        if d.get("content"):
            text += d["content"]
            thinking = text.lstrip().startswith("<think>") and "</think>" not in text
            if thinking:
                inner = text.lstrip()[len("<think>"):]
                if len(inner) > thought:
                    on_delta("progress", inner[thought:])
                    thought = len(inner)
            visible = "" if thinking else text.split("</think>")[-1]
            if len(visible) > shown:
                on_delta("delta", visible[shown:])
                shown = len(visible)
        for c in d.get("tool_calls") or []:
            at = calls.setdefault(c.get("index", 0), {"id": "", "type": "function", "function": {"name": "", "arguments": ""}})
            at["id"] = c.get("id") or at["id"]
            f = c.get("function") or {}
            at["function"]["name"] += f.get("name") or ""
            at["function"]["arguments"] += f.get("arguments") or ""
        finished = finished or bool(choice.get("finish_reason"))
    if not finished:
        raise Fail("the answer stopped half way; try again")
    message["content"] = text
    if calls:
        message["tool_calls"] = [calls[i] for i in sorted(calls)]
    return {"choices": [{"message": message}]}


def note_usage(reply):
    """The tokens each Claude request used, one line a request, so a person can see what a task cost."""
    if not reply.get("usage"):
        return
    try:
        log = pathlib.Path.home() / ".cache" / "khy" / "assistant-usage.jsonl"
        log.parent.mkdir(parents=True, exist_ok=True)
        with log.open("a", encoding="utf-8") as f:
            f.write(json.dumps({"time": datetime.datetime.now().isoformat(timespec="seconds"), "model": reply.get("model"),
                                "stop": reply.get("stop_reason"), "usage": reply["usage"]}) + "\n")
    except OSError:
        pass


def ask_anthropic(model, key, messages, specs):
    system, msgs = to_anthropic(messages)
    body = {"model": model.get("model") or "claude-opus-5-5", "max_tokens": int(model.get("maxTokens", 16000)), "messages": msgs}
    if specs:
        body["tools"] = [{"name": s["function"]["name"], "description": s["function"]["description"],
                          "input_schema": s["function"]["parameters"]} for s in specs]
        if model.get("webSearch"):  # Anthropic searches the web itself; the answer cites what it read
            body["tools"].append({"type": "web_search_20260209", "name": "web_search", "max_uses": 5})
            body["tools"].append({"type": "web_fetch_20260209", "name": "web_fetch", "max_uses": 5})  # reads a page the person names
    if system:
        body["system"] = system
    effort = str(model.get("effort") or "").lower()
    if effort:
        # How hard Claude thinks before it answers and how many tokens it spends (low, medium, high, xhigh, max); Claude
        # Opus 5.5 thinks adaptively and uses medium when this is left out.
        if effort not in ("low", "medium", "high", "xhigh", "max"):
            raise Fail(f"effort: {effort!r} is not one of low, medium, high, xhigh, max (docs/ASSISTANT.md)")
        body["output_config"] = {"effort": effort}
    headers = {"x-api-key": key, "anthropic-version": ANTHROPIC_VERSION}
    if model.get("fallbacks", "default") != "off":
        # When a safety check declines a request, the API answers it with another model in the same call.
        body["fallbacks"] = "default"
        headers["anthropic-beta"] = "server-side-fallback-2026-07-01"
    body["cache_control"] = {"type": "ephemeral"}  # the unchanged start of each request is read from the cache
    if str(body["model"]) in PROGRESS_MODELS:
        # A kept chat is not always the one the model thought in (trimmed, another engine version's instructions, another
        # model in between): thinking that no longer belongs is dropped by the server instead of refusing the request.
        body["thinking"] = {"type": "adaptive", "block_binding": {"prefix_mismatch_behavior": "drop_block"}}
        betas = ["thinking-binding-controls-2026-08-01"]
        if model.get("showProgress", True):
            body["thinking"]["display"] = "updates"  # its notes between tool calls, shown in the chat
            betas.append("thinking-display-updates-2026-08-18")
        headers["anthropic-beta"] = ",".join(filter(None, [headers.get("anthropic-beta"), *betas]))
    body["stream"] = True
    r = post(endpoint(model, "/messages"), body, key, float(model.get("timeout", 300)), headers=headers)
    note_usage(r)
    blocks = r.get("content") or []
    if r.get("stop_reason") == "refusal":
        return {"role": "assistant", "content": "The model declined this request; try saying it another way."}
    text = "".join(b.get("text", "") for b in blocks if b.get("type") == "text")
    for b in blocks:  # what Anthropic ran for it, shown with the other steps
        if b.get("type") == "server_tool_use" and b.get("name") in ("web_search", "web_fetch"):
            emit("tool", name=b["name"], args=b.get("input") or {})
    calls = [{"id": b.get("id"), "type": "function", "function": {"name": b.get("name"), "arguments": json.dumps(b.get("input") or {})}}
             for b in blocks if b.get("type") == "tool_use"]
    return {"role": "assistant", "content": text, "tool_calls": calls, "_anthropic": blocks, "_usage": r.get("usage"),
            "_pause": r.get("stop_reason") == "pause_turn"}


def with_files_as_text(model, m):
    """An OpenAI-compatible message with its attached files: text files inline, pictures for a model with `vision: true`."""
    files = m.get("_attach")
    if not files:
        return m
    parts, pictures = [], []
    for b in attachment_blocks(files):
        if b["type"] == "text":
            parts.append(b["text"])
        elif b["type"] == "image" and model.get("vision"):
            pictures.append({"type": "image_url", "image_url": {"url": f"data:{b['source']['media_type']};base64,{b['source']['data']}"}})
        else:
            parts.append("(an attached picture or PDF this model cannot read: pick a Claude model for it)")
    text = "\n\n".join(parts + [str(m.get("content") or "")])
    return {**m, "content": [{"type": "text", "text": text}] + pictures if pictures else text}


def ask_openai(model, key, messages, specs):
    clean = [{k: v for k, v in with_files_as_text(model, m).items() if not k.startswith("_")} for m in messages]  # tool pictures go to Claude only  # no other provider's raw blocks
    body = {"model": model.get("model") or model.get("name"), "messages": clean, "temperature": float(model.get("temperature", 0.2))}
    if specs:
        body["tools"] = specs
    if model.get("maxTokens"):
        body["max_tokens"] = int(model["maxTokens"])
    if not thinks(model):
        # Qwen3 and other thinking models on vLLM, OVMS or llama.cpp: no thinking first (it can take minutes and eat
        # every token before the answer). OpenAI's own API doesn't take the field, so it isn't sent there.
        body["chat_template_kwargs"] = {"enable_thinking": False}
    if model.get("stream", True):
        body["stream"] = True
    r = post(endpoint(model, "/chat/completions"), body, key, float(model.get("timeout", 300)))
    msg = (r.get("choices") or [{}])[0].get("message") or {}
    if isinstance(msg.get("content"), str) and "</think>" in msg["content"]:
        msg["content"] = msg["content"].split("</think>")[-1].strip()  # a server that leaves the thinking in the text
    return msg


def thinks(model):
    """True when the model may think before it answers: `thinking: true` in the config, or OpenAI's own API (which
    decides by itself). A local server gets `enable_thinking: false` otherwise (docs/ASSISTANT.md)."""
    if "thinking" in model:
        return bool(model["thinking"])
    return "api.openai.com" in endpoint(model, "")


def step_limit(cfg, model, asked=None):
    """How many requests one turn may make: --steps, else the model's or the config's maxSteps (default 24); 0 = no limit."""
    for v in (asked, model.get("maxSteps"), cfg.get("maxSteps")):
        if v is not None and str(v) != "":
            return max(0, int(v))
    return 24


# G134: every limit the assistant runs into is a setting, like maxSteps: the model's own value, else the config's, else
# the default here. assistant_limits.py counts where a session ran into one (cut answers, builds stopped).
LIMITS = {
    "resultCap": 4000,       # characters of one tool answer the model sees (RESULT_CAP)
    "skillCap": 16000,       # characters of one skill the model sees (SKILL_CAP)
    "textLimit": 100_000,    # characters of one attached text file the model is sent (TEXT_LIMIT)
    "buildMinutes": 60,      # minutes a `buildCommand` build may run before it is stopped (BUILD_MINUTES)
}
BUILD_MINUTES = LIMITS["buildMinutes"]


def limit_value(cfg, model, key):
    """One of LIMITS for this model: the model's value, else the config's, else the default; a whole number of at least 1."""
    for v in (model.get(key), cfg.get(key)):
        if v is not None and str(v) != "":
            return max(1, int(v))
    return LIMITS[key]


def apply_limits(cfg, model):
    """Sets this turn's RESULT_CAP, SKILL_CAP, TEXT_LIMIT and BUILD_MINUTES from the model and the config (G134)."""
    global RESULT_CAP, SKILL_CAP, TEXT_LIMIT, BUILD_MINUTES
    RESULT_CAP = limit_value(cfg, model, "resultCap")
    SKILL_CAP = limit_value(cfg, model, "skillCap")
    TEXT_LIMIT = limit_value(cfg, model, "textLimit")
    BUILD_MINUTES = limit_value(cfg, model, "buildMinutes")
    return {"resultCap": RESULT_CAP, "skillCap": SKILL_CAP, "textLimit": TEXT_LIMIT, "buildMinutes": BUILD_MINUTES}


PRICES = {"claude-opus-5-5": (4.0, 20.0, 0.20), "claude-sonnet-5-5": (2.0, 10.0, 0.10)}  # $ per million: input, output, cache read


def context_tokens(usage):
    """How much conversation the model just read, in tokens (the panel shows it, so a long chat is seen in time)."""
    if "prompt_tokens" in usage:
        return int(usage.get("prompt_tokens") or 0)
    return sum(int(usage.get(k) or 0) for k in ("input_tokens", "cache_read_input_tokens", "cache_creation_input_tokens"))


def context_window(model):
    """The most the model can read (config contextTokens, else what is known of it), 0 when unknown."""
    return int(model.get("contextTokens") or (1_000_000 if str(model.get("model", "")) in PRICES else 0))


def add_totals(project, usage, usd, context, window):
    """The conversation's running count (<project>/.khy/assistant/totals.json): tokens, dollars, and the context now."""
    if not project:
        return {}
    f = chat_file(project).parent / "totals.json"
    try:
        t = json.loads(f.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        t = {}
    out = int(usage.get("completion_tokens", usage.get("output_tokens", 0)) or 0)
    t = {"tokens": int(t.get("tokens", 0)) + context + out, "usd": float(t.get("usd", 0.0)) + usd, "context": context, "window": window}
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(json.dumps(t), encoding="utf-8")
    return t


def request_cost(model, usage):
    """What one Claude request cost in dollars, from its usage; 0 for a model with no price known (config: price: {input, output, cacheRead})."""
    p = model.get("price") or {}
    base = PRICES.get(str(model.get("model") or ""), (0.0, 0.0, 0.0))
    inp, out, read = float(p.get("input", base[0])), float(p.get("output", base[1])), float(p.get("cacheRead", base[2]))
    return (usage.get("input_tokens", 0) * inp + usage.get("output_tokens", 0) * out + (usage.get("cache_read_input_tokens") or 0) * read
            + (usage.get("cache_creation_input_tokens") or 0) * inp * 1.25) / 1e6


MANUAL_TOOLS = {"docs", "lessons"}


def mcp_specs(cfg):
    return [s for s in cfg.get("mcpServers") or [] if s.get("command") or s.get("url") or s.get("urlFile")]


def tool_status(cfg, project=None, timeout=6):
    """What the assistant has to work with, for the panel's pills: the engine's own tools, the manual, the skills and each
    MCP server (asked now: connected with how many tools, or why not)."""
    # Each pill also lists what is in it ("items": name and what it does), shown when the pill is clicked (Kees 2026-11-30:
    # "why can I not click it and see the things that are enabled").
    own = len(TOOLS) - len(MANUAL_TOOLS)
    out = [{"id": "engine", "label": "Engine tools", "group": "engine", "count": own, "ok": True, "why": f"{own} tools: read and change the project, run it, work in the editor",
            "items": [{"name": n, "about": d} for n, d in TOOLS.items() if n not in MANUAL_TOOLS]},
           {"id": "manual", "label": "Manual", "group": "manual", "count": 0, "ok": True, "why": "searches the engine's manual and lessons",
            "items": [{"name": n, "about": TOOLS[n]} for n in sorted(MANUAL_TOOLS) if n in TOOLS]}]
    claude = any(m.get("provider") == "anthropic" for m in cfg.get("models") or [])
    out.append({"id": "web", "label": "Web search", "group": "web", "count": 0, "ok": claude, "why": "Claude searches the web itself (billed by Anthropic per search); "
                "not available to your own server's models" if claude else "needs a Claude model, or a search MCP server"})
    found = list_skills(project)
    skills = sorted(found)
    out.append({"id": "skills", "label": "Skills", "group": "skills", "count": len(skills), "ok": bool(skills), "why": ", ".join(skills) or "none found",
                "items": [{"name": n, "about": found[n].get("description", "")} for n in skills]})
    for spec in mcp_specs(cfg):
        name = str(spec.get("name") or "MCP")
        srv = None
        try:
            spec = {**spec, "timeout": timeout}
            srv = McpServer(spec) if spec.get("command") else McpHttpServer(spec)
            srv.start()
            added = [t for t in srv.tools if t["name"] not in TOOLS and t["name"] not in khy_agent.OPS]  # as turn() takes them
            adds = [t["name"] for t in added]
            out.append({"id": name, "label": name, "group": "mcp", "count": len(adds), "ok": True,
                        "items": [{"name": t["name"], "about": str(t.get("description") or "").strip()[:400]} for t in added],
                        "why": f"MCP server: adds {len(adds)} tools" + (": " + ", ".join(adds)[:300] if adds else "") +
                               (f" ({len(srv.tools) - len(adds)} are the engine's own: those run here, on this project)" if len(adds) < len(srv.tools) else "")})
        except Exception as e:  # noqa: BLE001  (one server's trouble is that pill's text)
            out.append({"id": name, "label": name, "group": "mcp", "count": 0, "ok": False, "why": plain_error(e, "MCP server")})
        finally:
            if srv:
                srv.stop()
    return out


def split_off(off):
    """The --off list: a bare id leaves a whole pill out ("skills", "engine", an MCP server's name); "pill/item" leaves one of
    its entries out (Kees 2026-12-04: pick which skills and tools it may use). Returns (pills, {pill: {items}})."""
    items = {}
    for x in off:
        if "/" in x:
            pill, item = x.split("/", 1)
            items.setdefault(pill, set()).add(item)
    return {x for x in off if "/" not in x}, items


def turn(cfg, model, said, project, live_port, steps=None, answer=None, max_cost=None, off=(), attach=(), can_restart=False):
    steps = step_limit(cfg, model, steps)
    apply_limits(cfg, model)
    cap = float(max_cost if max_cost is not None else cfg.get("maxCostUSD") or 0)  # 0 = no cap
    spent = 0.0
    key = secret(model)
    budget = request_budget(model)
    guard = Guard(project, str(cfg.get("confirm", "ask")), answer)
    off, items_off = split_off(off)
    if model.get("provider") == "anthropic" and "web" not in off:
        model = {**model, "webSearch": True}
    servers = [McpServer(s) if s.get("command") else McpHttpServer(s) for s in mcp_specs(cfg) if str(s.get("name") or "MCP") not in off]
    extra, owner = [], {}
    for s in servers:
        try:
            s.start()
        except Fail as e:
            if "key file" not in str(e):  # a server waiting for its key already shows so on its pill
                emit("error", text=str(e))
            continue
        for t in s.tools:
            if t["name"] in TOOLS or t["name"] in owner or t["name"] in khy_agent.OPS:
                continue  # the engine's own tools run here, on this project; a remote khy MCP's copies act on its own files
            if t["name"] in items_off.get(str(s.spec.get("name") or "MCP"), set()):
                continue  # switched off in its pill's list
            extra.append(t)
            owner[t["name"]] = s
    rules = "\n".join(f"- {r}" for r in cfg.get("rules") or [])
    if project:
        os.environ["KHY_OPEN_PROJECT"] = str(pathlib.Path(project).resolve())  # the engine's tools know the open project by its folder name
    system = SYSTEM.format(project=project or "none open", name=pathlib.Path(project).name if project else "none") + (f"\nRules:\n{rules}" if rules else "")
    if project:  # G139: the game is the one it runs in; the person never has to name it
        system += (f"\nThe person is working on {project_title(project)} (the open project, {pathlib.Path(project).name}) right now: every question is "
                   "about this game unless they name another. Never ask which game or project they mean.")
    history = load_chat(project)
    files, notes = keep_attachments(attach, project) if attach else ([], [])
    for n in notes:
        emit("error", text=n)
    history.append({"role": "user", "content": said, **({"_attach": files} if files else {})})
    skills = {} if "skills" in off else {n: v for n, v in list_skills(project).items() if n not in items_off.get("skills", set())}
    if skills:
        system += "\nSkills (read the one that fits with `skill` before the work):\n" + "\n".join(
            f"- {n}: {s['description']}" for n, s in sorted(skills.items()))
    if live_port:
        system += ("\nThe editor is open on this project: check your work there with `live` (shot, problems, log, lua) and `play` (keys and clicks in the "
                   "game, e.g. a menu, then its picture), which is "
                   "immediate and uses the real graphics card. A saved script is applied by itself. Use `run` only for a fresh start: it "
                   "plays the game in software on a hidden screen and takes minutes.")
    show = getattr(answer, "show", None)  # only the editor's panel can put a picture in front of the person
    specs = tool_specs(extra, live=bool(live_port)) + ([SKILL_SPEC] if skills else []) + ([DELETE_SPEC] if project else []) + ([SHOW_SPEC] if show and project and live_port else [])
    restart = getattr(answer, "restart", None) if can_restart else None  # the editor's own panel, not its popped-out window
    specs += [RESTART_SPEC] if restart and project and live_port else []
    dropped = (MANUAL_TOOLS if "manual" in off else set()) | (set(TOOLS) - MANUAL_TOOLS if "engine" in off else set())
    dropped |= items_off.get("engine", set()) | items_off.get("manual", set())
    specs = [s for s in specs if s["function"]["name"] not in dropped]
    try:
        nudged = False
        promised = False  # sent back once to write what it said it would (promised_work)
        wrote = False
        written, insisted = set(), False
        save_chat(project, history)  # the question itself, at once
        for n_step in (range(steps) if steps else itertools.count()):
            if n_step:
                save_chat(project, history)  # after every step (Kees 2026-12-04: the editor died mid-task and the chat was lost)
            if cap and spent >= cap:
                emit("reply", text=f"I stopped at your spending limit: this task cost about ${spent:.2f}. Say go on to continue, or raise the limit.")
                break
            if steps and n_step == steps - 3 and written and not insisted:
                left = still_broken(project, written)
                if left:
                    insisted = True
                    history.append({"role": "user", "_internal": True, "content": "Three steps left. " + "; ".join(left) + ". It will fail in this game: fix it now, or take it out, "
                                                               "then answer."})
            if steps and n_step == 6 and not wrote:
                history.append({"role": "user", "_internal": True, "content": "You have looked enough. If I asked for a change, make it now: `write` a new file in the "
                                                           "project's scripts/ folder, or `edit` one. If I only asked a question, answer it."})
            room = budget - len(json.dumps(specs))
            if request_size([{"role": "system", "content": system}] + since_summary(history)) > room:
                emit("progress", text="Summarising the earlier conversation to make room (all of it stays in the chat).\n")

                def summarise(said):
                    asked = [{"role": "system", "content": SUMMARISE}, {"role": "user", "content": said}]
                    return (ask_anthropic if model.get("provider") == "anthropic" else ask_openai)(model, key, asked, []).get("content")
                try:
                    compact(history, room, summarise)
                except (Fail, khy_agent.Fail) as e:  # no summary: the oldest turns are left out of this request instead
                    emit("progress", text=f"No summary this time ({e}).\n")
            messages = fit([{"role": "system", "content": system}] + since_summary(history), room)
            msg = (ask_anthropic if model.get("provider") == "anthropic" else ask_openai)(model, key, messages, specs)
            if msg.get("_usage"):
                usage = msg.pop("_usage")
                one = request_cost(model, usage)
                spent += one
                total = add_totals(project, usage, one, context_tokens(usage), context_window(model))
                emit("cost", usd=round(spent, 4), steps=n_step + 1, context=context_tokens(usage), window=context_window(model),
                     spentTokens=total.get("tokens", 0), spentUsd=round(total.get("usd", 0.0), 4))
            paused = bool(msg.pop("_pause", False))
            calls = msg.get("tool_calls") or []
            history.append({k: v for k, v in {"role": "assistant", "content": msg.get("content") or "", "tool_calls": calls or None,
                                              "_anthropic": msg.get("_anthropic")}.items() if v is not None})
            if paused and not calls:
                continue  # a long web search: the same request goes on
            if not calls:
                said_back = (msg.get("content") or "").strip()
                if not said_back and not nudged:
                    # An empty answer (a thinking model that spent its tokens, or one that stopped after its tools):
                    # ask once more for the words, so the person never gets silence.
                    nudged = True
                    history.append({"role": "user", "_internal": True, "content": "Now tell me in a few plain sentences what you did and what you found."})
                    continue
                left = [] if insisted else still_broken(project, written)
                if left:
                    # About to say "done" with a call in its file that will fail (run 6: a speed edit left player.speedScale in game.lua): once, back to work.
                    insisted = True
                    history.append({"role": "user", "_internal": True, "content": "Before you answer: " + "; ".join(left) + ". It will fail in this game. Fix the file now "
                                                               "(or take the call out), then tell me plainly what works and what does not."})
                    continue
                if not wrote and not promised and promised_work(said_back):
                    # "I'll write a new script for this" and then the turn ends (BUILD n130, G454): once, back to work.
                    promised = True
                    history.append({"role": "user", "_internal": True, "content": "You said you would write it, but no file was written yet. "
                                                               "Write it now with the tools (write a new script, or edit one), then tell me "
                                                               "plainly what it does, which file, and how to try it."})
                    continue
                emit("reply", text=said_back or "The model gave no answer. Try again, or pick another model in the panel.")
                break
            for c in calls:
                fn = c.get("function") or {}
                name = fn.get("name", "")
                try:
                    args = json.loads(fn.get("arguments") or "{}")
                except ValueError:
                    args = {}
                emit("tool", name=name, args=args)
                try:
                    if name == "skill":
                        result = read_skill(project, str(args.get("name", "")))
                    elif name == "delete_file" and project:
                        result = delete_file(guard, project, args)
                    elif name == "show" and show:
                        result = show_picture(project, args, live_port, show, c.get("id", name))
                    elif name == "restart_editor" and restart:
                        result = restart_editor(args, restart)
                    else:
                        result = owner[name].call(name, args) if name in owner else run_engine_tool(name, args, project, live_port, guard, cfg.get("buildCommand"))
                    ok = bool(result.get("ok", True))
                    if ok and name in IMPORTERS and live_port:
                        try:
                            khy_agent.call("live", what="lua", arg="models.rescan()", port=live_port)  # the running game sees the new files
                        except (Fail, khy_agent.Fail):
                            pass
                    if ok and project and name in WRITERS:
                        wrote = True
                        problem = lua_problem(project, name, args)
                        if problem:
                            result = {**result, "lua_check": problem}
                            if problem.get("api_problems"):
                                result["fix_first"] = ("This file calls something that does not work here (see lua_check.api_problems). Fix it in your NEXT edit: "
                                                       "replace the call with a real one (did_you_mean), or take it out and tell the person why.")
                            elif problem.get("ok") is False:
                                result["fix_first"] = ("The Lua checker found errors (lua_check.diagnostics, with line and column). Fix them in your NEXT edit, "
                                                       "before you run the game. 'accessing undefined variable X' usually means X was made with `local` inside "
                                                       "another function: make it a local at the top of the file instead.")
                        written.add(str(own_paths(project, args).get("path") or args.get("file") or ""))
                except (Fail, khy_agent.Fail) as e:
                    result, ok = {"ok": False, "error": str(e)}, False
                except Exception as e:  # a tool's own bug: tell the model, keep going
                    result, ok = {"ok": False, "error": f"{type(e).__name__}: {e}"}, False
                cap = SKILL_CAP + 400 if name == "skill" else RESULT_CAP
                text = fit_result(name, result, cap)
                emit("result", name=name, ok=ok, text=text[:600])
                entry = {"role": "tool", "tool_call_id": c.get("id", name), "name": name, "content": text}
                if ok and name == "show":
                    entry["_shown"] = str(result.get("picture", ""))  # the panel draws it again when the chat is opened
                if ok and name in ("shot", "run", "live", "show") and model.get("provider") == "anthropic":
                    pictures = keep_pictures(result, project, c.get("id", name))
                    if pictures:
                        entry["_images"] = pictures
                history.append(entry)
        else:
            # Out of steps: one more question with no tools, so the person gets what was done and what is open instead of a bare "stopped".
            history.append({"role": "user", "_internal": True, "content": "You are out of steps. In a few plain sentences: what you changed (file names), what works, "
                                                       "what does not or is not checked, and what I should ask next."})
            try:
                msg = (ask_anthropic if model.get("provider") == "anthropic" else ask_openai)(
                    model, key, fit([{"role": "system", "content": system}] + since_summary(history), budget), [])
                history.append({"role": "assistant", "content": msg.get("content") or ""})
                said_back = (msg.get("content") or "").strip()
            except (Fail, khy_agent.Fail):
                said_back = ""
            emit("reply", text=("I ran out of steps. " + said_back) if said_back else "I stopped after many steps; tell me how to go on.")
    finally:
        save_chat(project, history)
        for s in servers:
            s.stop()


def project_title(project):
    """The game's own name for the assistant (game.json "title"), else its folder's name."""
    try:
        title = json.loads((pathlib.Path(project) / "game.json").read_text(encoding="utf-8")).get("title")
    except (OSError, ValueError, AttributeError):
        title = None
    return f"\"{title}\"" if isinstance(title, str) and title.strip() else pathlib.Path(project).name


def project_from_here(start=None):
    """G139: the project the assistant runs in when none is named: the nearest folder up from `start` (the working folder)
    that holds a game.json, stopping at the engine's folder. "" when there is none."""
    here = pathlib.Path(start or os.getcwd()).resolve()
    for d in (here, *here.parents):
        if (d / "game.json").is_file():
            return str(d)
        if d == ROOT or (d / ".git").exists():
            break
    return ""


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--say", help="what you say")
    ap.add_argument("--say-file", default="", help="a UTF-8 text file with what you say (any length), added after --say")
    ap.add_argument("--audio", help="a .wav of what you say: transcribed by the config's speech server first")
    ap.add_argument("--transcribe-only", action="store_true",
                    help="with --audio: only say what was heard (the editor puts it in the box), no turn")
    ap.add_argument("--project", default=os.environ.get("KHY_PROJECT_DIR", ""), help="the project's folder (the chat is kept there)")
    ap.add_argument("--model", default="", help="the model's name in the config (default: the first chat model)")
    ap.add_argument("--live", type=int, default=0, help="the open editor's live link port, for the live tool")
    ap.add_argument("--steps", type=int, help="how many requests this turn may make; 0 = no limit (default: the config's maxSteps, else 24)")
    ap.add_argument("--max-cost", type=float, help="stop when this turn has cost this many dollars; 0 = no cap")
    ap.add_argument("--attach", action="append", default=[], help="a file to show the model with this message (picture, PDF, text, video); repeat for more")
    ap.add_argument("--off", default="", help="what to leave out this turn, comma separated: engine, manual, skills, MCP server names")
    ap.add_argument("--tools", action="store_true", help="say what the assistant has to work with (one tool event each), MCP servers asked now")
    ap.add_argument("--models", action="store_true", help="list the config's models as JSON")
    ap.add_argument("--check", action="store_true", help="ask the model one short question")
    ap.add_argument("--test", action="store_true", help="test every connection the config names (models, speech, MCP) and say what is wrong in plain words")
    ap.add_argument("--ping", action="store_true", help="is the model server up? prints a status event (model, connected, why)")
    ap.add_argument("--undo", action="store_true", help="put back every file the assistant's last turn changed")
    ap.add_argument("--yes", action="store_true", help="say yes to every question (replacing files, new games)")
    ap.add_argument("--ask-panel", action="store_true", help="ask through the editor's panel (ask events, answer-<n> files)")
    ap.add_argument("--can-restart", action="store_true", help="the editor that asks can restart itself when you say yes (restart_editor)")
    ap.add_argument("--forget", action="store_true", help="start a new conversation (the old one is kept as chat-<time>.json)")
    ap.add_argument("--chats", action="store_true", help="list the kept conversations as JSON, newest first")
    ap.add_argument("--open-chat", default="", help="carry on a kept conversation (chat-<time>.json); the open one is kept in its place")
    ap.add_argument("--clear-chats", action="store_true", help="delete every kept conversation (not the open one)")
    ap.add_argument("--delete-chat", default="", help="delete one kept conversation (chat-<time>.json; not the open one)")
    ap.add_argument("--rename-chat", default="", help="give a conversation a name (chat.json, the open one, or chat-<time>.json); --title says it")
    ap.add_argument("--title", default="", help="with --rename-chat: the name (empty: none)")
    a = ap.parse_args(argv)
    a.project = a.project or project_from_here()  # G139: started inside a game's folder, that game is the project
    try:
        if a.project and not pathlib.Path(a.project).is_dir():
            raise Fail(f"--project {a.project}: no such folder (give a game's folder, games/<name>)")
        if a.chats or a.open_chat or a.clear_chats or a.rename_chat or a.delete_chat:
            print(json.dumps(kept_chats_command(a.project, a.chats, a.open_chat, a.clear_chats, a.rename_chat, a.title, a.delete_chat)))
            return 0
        path = config_path()
        cfg, note = with_project(load_config(path), a.project)
        if a.models:
            print(json.dumps({"config": str(path), "models": [{"name": m.get("name"), "provider": m.get("provider"), "model": m.get("model")}
                                                               for m in cfg["models"] if "chat" in (m.get("roles") or ["chat"])],
                              "speech": bool(cfg.get("speech")), "note": note, "skills": sorted(list_skills(a.project))}))
            return 0
        if a.undo:
            if not a.project:
                raise Fail("--undo needs --project")
            emit("undone", files=undo_last(a.project))
            emit("done")
            return 0
        if a.forget:
            keep_open_chat(a.project)
            emit("done")
            return 0
        if a.tools:
            for t in tool_status(cfg, a.project):
                emit("capability", **t)
            if note:  # its own pill, marked with a "!": the panel says what was left out and why
                emit("capability", id="project-config", label="This project's assistant settings", group="project", count=0, ok=False, why=note, items=[])
            emit("done")
            return 0
        if a.test:
            for r in test_connection(cfg, a.project):
                emit("test", **r)
            if note:
                emit("test", name="This project's assistant settings", ok=True, text=note)
            emit("done")
            return 0
        model = pick_model(cfg, a.model)
        if a.ping:
            ok, why = ping(model, secret(model))
            emit("status", model=str(model.get("name") or model.get("model") or "?"), connected=ok, why=why,
                 example=path.resolve() == EXAMPLE.resolve())
            emit("done")
            return 0
        if a.check:
            ask = ask_anthropic if model.get("provider") == "anthropic" else ask_openai
            emit("reply", text=ask({**model, "maxTokens": max(int(model.get("maxTokens", 0) or 0), 512)}, secret(model), [{"role": "user", "content": "Say OK."}], []).get("content", ""))
            emit("done")
            return 0
        said = a.say or ""
        if a.say_file:
            said = (said + "\n" if said else "") + pathlib.Path(a.say_file).read_text(encoding="utf-8", errors="replace")
        if a.audio:
            said = transcribe(cfg, a.audio)
            emit("heard", text=said)
            if a.transcribe_only:
                emit("done")
                return 0
        if not said.strip():
            raise Fail("nothing was said")
        if note:
            emit("note", text=note)
        answer = (lambda q: True) if a.yes else file_answer(a.project) if a.ask_panel and a.project else terminal_answer if sys.stdin.isatty() else None
        turn(cfg, model, said.strip(), a.project, a.live, steps=a.steps, answer=answer, max_cost=a.max_cost, can_restart=a.can_restart,
             off=[x.strip() for x in a.off.split(",") if x.strip()], attach=a.attach)
    except Fail as e:
        emit("error", text=str(e))
        emit("done")
        return 1
    except Exception as e:  # noqa: BLE001  (a bug in the helper: said in the panel, not only on a console nobody sees, G224)
        emit("error", text=f"The assistant's helper failed ({type(e).__name__}: {e}). The editor's log has the details.")
        traceback.print_exc(file=sys.stdout)
        sys.stdout.flush()
        emit("done")
        return 1
    emit("done")
    return 0


if __name__ == "__main__":
    sys.exit(main())
