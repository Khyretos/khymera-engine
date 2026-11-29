"""The live link's client (engine/src/modules/LiveLinkModule.h): one JSON line out, one back.

    ./khy live ping                       which programs are open, and on which port
    ./khy live lua "print(player.x)"      run Lua in the running game; what it printed comes back
    ./khy live command list               the editor's commands; ./khy live command view.problems runs one
    ./khy live shot out/look.png          a picture of the next frame
    ./khy live open climb_race            open another project (as a double-click on the Projects page)
    ./khy live point "Play|Press this"    point at a control in the editor (glowing frame, arrow, note)
    ./khy live controls                   the names of the controls on screen now
    ./khy live problems | log [N] | quit

A program listens only when it was started with KHY_LIVE=1 (./khy open, the
editor's Projects page), on 127.0.0.1 port 7357, or the next free one up to 7366.
"""

import json
import os
import pathlib
import socket

FIRST, TRIES = 7357, 10


class Fail(Exception):
    pass


def ask(port, msg, timeout=30.0):
    with socket.create_connection(("127.0.0.1", port), timeout=2.0) as s:
        s.settimeout(timeout)
        s.sendall((json.dumps(msg) + "\n").encode())
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            data += chunk
    if not data:
        raise Fail(f"port {port}: the program closed the link without answering")
    return json.loads(data.decode(errors="replace"))


def open_ports():
    found = []
    for port in range(FIRST, FIRST + TRIES):
        try:
            found.append(dict(ask(port, {"what": "ping"}, timeout=3.0), port=port))
        except (OSError, ValueError, Fail):
            continue
    return found


def request(what, arg=None, port=None, args=None):
    port = port or (int(os.environ["KHY_LIVE_PORT"]) if os.environ.get("KHY_LIVE_PORT") else None)
    if what == "ping" and not port:
        programs = open_ports()
        if not programs:
            return {"ok": False, "error": "nothing is listening: start a project with ./khy open NAME (or KHY_LIVE=1)", "programs": []}
        return {"ok": True, "programs": programs}
    if not port:
        programs = open_ports()
        if not programs:
            return {"ok": False, "error": "nothing is listening: start a project with ./khy open NAME (or KHY_LIVE=1)"}
        if len(programs) > 1:
            names = ", ".join(f"{p.get('program')} on {p['port']}" for p in programs)
            return {"ok": False, "error": f"more than one program is open ({names}): say which with --port"}
        port = programs[0]["port"]
    msg = {"what": what}
    if arg is not None:
        if what == "shot":
            arg = str(pathlib.Path(arg).resolve())
        msg["arg"] = arg
    if args:
        msg["args"] = args
    try:
        reply = ask(port, msg, timeout=60.0 if what == "shot" else 30.0)
    except (OSError, ValueError) as e:
        return {"ok": False, "error": f"port {port}: {e}"}
    reply["port"] = port
    return reply
