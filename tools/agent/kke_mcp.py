#!/usr/bin/env python3
"""kke MCP server: the engine's commands (tools/agent/kke_agent.py OPS) as MCP tools.

    ./kke mcp                         (or: python3 tools/agent/kke_mcp.py)

Speaks the Model Context Protocol over stdio: JSON-RPC 2.0, one message per
line. Every tool is one `./kke <op>` command, with the same arguments and the
same JSON result, so what works on the command line works here and the
reference (docs/AGENT_TOOLS.md) covers both. Pictures (`shot`, `live` shot)
also come back as images the model can look at.

Add it to a client (docs/AGENT_TOOLS.md "Connect an agent"): Claude Code reads
.mcp.json at the top of the repository; others take the command
`python3 tools/agent/kke_mcp.py`.

Python 3 standard library only.
"""

import base64
import contextlib
import io
import json
import pathlib
import sys
import traceback

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import kke_agent  # noqa: E402

PROTOCOL = "2025-06-18"
INSTRUCTIONS = """Khymera Engine (by Kreative Kompas; code names are kke). Read the manual before asking: `docs` searches it, `read` opens a file.
Start with `projects`, then `project NAME` for one project's files, docs and manifest.
Change a game: edit its Lua with `read`/`write` (or JSON with `get`/`set`), then `run NAME` (errors, warnings, script prints)
and `shot NAME` to see it. C++ changes need `build NAME` first. `check` runs the repository checks; `test` the unit tests.
`lessons WORDS` before tuning how something looks, moves or sounds. Zero warnings is the rule.
A game or editor already open (`open NAME`): `live` runs Lua in it, runs editor commands, takes pictures, reads problems."""


def schema(args):
    props, required = {}, []
    for names, kw in args:
        dest = names[0].lstrip("-").replace("-", "_")
        p = {"description": kw.get("help", "")}
        if kw.get("action") == "store_true":
            p["type"] = "boolean"
        elif kw.get("action") == "append":
            p["type"] = "array"
            p["items"] = {"type": "string"}
        elif kw.get("type") is int:
            p["type"] = "integer"
        elif kw.get("type") is float:
            p["type"] = "number"
        else:
            p["type"] = "string"
        if "choices" in kw:
            p["enum"] = kw["choices"]
        if "default" in kw and kw.get("action") != "store_true":
            p["default"] = kw["default"]
        props[dest] = p
        if not names[0].startswith("-") and kw.get("nargs") != "?":
            required.append(dest)
    return {"type": "object", "properties": props, "required": required, "additionalProperties": False}


def tools():
    out = []
    for name, (fn, args) in kke_agent.OPS.items():
        out.append({"name": name, "description": " ".join(fn.__doc__.split()), "inputSchema": schema(args)})
    return out


def picture(path):
    try:
        data = pathlib.Path(path).read_bytes()
    except (OSError, TypeError):
        return None
    mime = "image/png" if str(path).endswith(".png") else "image/jpeg"
    return {"type": "image", "data": base64.b64encode(data).decode(), "mimeType": mime}


def call_tool(name, arguments):
    if name not in kke_agent.OPS:
        return {"content": [{"type": "text", "text": f"no tool '{name}'"}], "isError": True}
    # The operations print nothing, but a tool they start may: keep stdout for JSON-RPC.
    noise = io.StringIO()
    try:
        with contextlib.redirect_stdout(noise):
            result = kke_agent.call(name, **(arguments or {}))
        error = not result.get("ok", True)
    except kke_agent.Fail as e:
        result, error = {"ok": False, "error": str(e)}, True
    except Exception as e:  # a bug in a tool: say so, keep serving
        result, error = {"ok": False, "error": f"{type(e).__name__}: {e}", "trace": traceback.format_exc(limit=4)}, True
    content = [{"type": "text", "text": json.dumps(result, indent=1, ensure_ascii=False)}]
    for key in ("picture",):
        if result.get(key):
            img = picture(result[key])
            if img:
                content.append(img)
    return {"content": content, "structuredContent": result, "isError": error}


def handle(msg):
    method, mid = msg.get("method"), msg.get("id")
    if mid is None:
        return None  # a notification (initialized, cancelled): nothing to answer
    if method == "initialize":
        result = {"protocolVersion": PROTOCOL, "capabilities": {"tools": {}},
                  "serverInfo": {"name": "kke", "version": "1.0"}, "instructions": INSTRUCTIONS}
    elif method == "ping":
        result = {}
    elif method == "tools/list":
        result = {"tools": tools()}
    elif method == "tools/call":
        p = msg.get("params") or {}
        result = call_tool(p.get("name"), p.get("arguments"))
    else:
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"no method '{method}'"}}
    return {"jsonrpc": "2.0", "id": mid, "result": result}


def serve(inp=None, out=None):
    inp, out = inp or sys.stdin, out or sys.stdout
    for line in inp:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "not JSON"}}
        else:
            reply = handle(msg)
        if reply is not None:
            out.write(json.dumps(reply, ensure_ascii=False) + "\n")
            out.flush()
    return 0


if __name__ == "__main__":
    sys.exit(serve())
