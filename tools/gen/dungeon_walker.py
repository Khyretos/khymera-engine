#!/usr/bin/env python3
"""Writes a Lua script that walks an exported dungeon from the entrance to the boss (docs/WORLD_GENERATORS.md,
"Walking a dungeon in the engine").

    ./khy gen dungeon --seed 3 --mission grammar --dressing crypt --out dg3.json --scene scenes/dg3.scene.json
    python3 tools/gen/dungeon_walker.py dg3.json --out scripts          # scripts/walker.lua
    KHY_SCENES_DIR=scenes tools/check_game starter_game --scripts scripts --headless --frames 100000 --seconds 900

The route is found on the layout's glyph grid with the rule book's own gates: a locked door opens with its key,
a cracked wall with the bombs, a section's bars once the walker has stood in its challenge. The script loads the
scene (the pieces' collision), builds the layout's wall and gate boxes (a scene file leaves those to the game),
spawns a character (character.spawn) and steers it along the route in Tick. It prints WALKER OK when the character
stands within 2.5 m of the boss, WALKER STUCK with where it stopped, or WALKER NOFLOOR when there is nothing under
the entrance (a scene whose art is not installed has no floor: the script then lays a plain one and says so).
Nothing here reads the Synty art: it only needs the layout JSON.
"""

import argparse
import collections
import json
import pathlib
import sys

WALK = set(".,+SBCKbft")


def cell_of(grid, x, z):
    w, h, c = grid["width"], grid["height"], grid["cell"]
    return (int(x // c + w / 2), int(z // c + h / 2))


def centre_of(grid, cx, cy):
    w, h, c = grid["width"], grid["height"], grid["cell"]
    return ((cx - w / 2 + 0.5) * c, (cy - h / 2 + 0.5) * c)


def plan(layout):
    """Returns (waypoints, goal): waypoints are [x, z, [actions]]."""
    grid = layout["grid"]
    rows = grid["rows"]
    w, h = grid["width"], grid["height"]
    gate_cells = collections.defaultdict(list)  # gate name -> cells it shuts
    for c in layout["colliders"]:
        g = c.get("gate")
        if g:
            gate_cells[g].append(cell_of(grid, c["centre"][0], c["centre"][2]))
    keys, bombs, open_gates = set(), False, set()
    jobs = []  # (cell, label, what)
    goal = None
    for m in layout["markers"]:
        cell = cell_of(grid, m["pos"][0], m["pos"][2])
        if m["kind"] == "key":
            jobs.append((cell, "key", m.get("level", 1)))
        elif m["kind"] == "bombs":
            jobs.append((cell, "bombs", 0))
        elif m["kind"] in ("slay-room", "puzzle-torch", "plate", "section") and "bars:%d" % m.get("node", -1) in gate_cells:
            jobs.append((cell, "bars", m["node"]))
        elif m["kind"] in ("boss", "treasure"):
            goal = (m["pos"][0], m["pos"][2])
    if goal is None:
        sys.exit("dungeon_walker: no boss or treasure marker in the layout")

    def shut(cell):
        ch = rows[cell[1]][cell[0]]
        if ch.isdigit() and ch != "0" and int(ch) not in keys:
            return True
        if ch == "=" and not bombs:
            return True
        if ch not in WALK and not ch.isdigit() and ch != "=":
            return True
        return any(cell in cs for g, cs in gate_cells.items() if g not in open_gates)

    def search(start):
        prev = {start: None}
        q = collections.deque([start])
        while q:
            cur = q.popleft()
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (cur[0] + dx, cur[1] + dy)
                if 0 <= n[0] < w and 0 <= n[1] < h and n not in prev and not shut(n):
                    prev[n] = cur
                    q.append(n)
        return prev

    def path_to(prev, target):
        out = []
        while target is not None:
            out.append(target)
            target = prev[target]
        return out[::-1]

    here = cell_of(grid, layout["spawn"]["pos"][0], layout["spawn"]["pos"][2])
    waypoints = []

    def leg(cells, actions):
        pts = [centre_of(grid, *c) for c in cells]
        for i, (x, z) in enumerate(pts):
            last = i == len(pts) - 1
            waypoints.append([round(x, 2), round(z, 2), actions if last else []])

    goal_cell = cell_of(grid, *goal)
    for _ in range(60):
        prev = search(here)
        done = [j for j in jobs if j[0] in prev and ((j[1] == "key" and j[2] not in keys) or (j[1] == "bombs" and not bombs) or (j[1] == "bars" and "bars:%d" % j[2] not in open_gates))]
        if goal_cell in prev and not done:
            leg(path_to(prev, goal_cell), [])
            return waypoints, goal
        if not done:
            sys.exit("dungeon_walker: stuck on the grid at %s with keys %s" % (here, sorted(keys)))
        job = min(done, key=lambda j: len(path_to(prev, j[0])))
        actions = []
        if job[1] == "key":
            keys.add(job[2])
            actions.append("key:%d" % job[2])
        elif job[1] == "bombs":
            bombs = True
            actions.append("bombs")
        else:
            open_gates.add("bars:%d" % job[2])
            actions.append("open:bars:%d" % job[2])
        for g in list(gate_cells):
            if g in open_gates:
                continue
            if (g.startswith("door:") and int(g[5:]) in keys) or (g == "cracked" and bombs):
                open_gates.add(g)
                actions.append("open:" + g)
        leg(path_to(prev, job[0]), actions)
        here = job[0]
    sys.exit("dungeon_walker: no end to the route")


LUA = r'''-- Written by tools/gen/dungeon_walker.py: walks the exported dungeon "%(scene)s" from the entrance to the boss.
local WALLS = %(walls)s
local ROUTE = %(route)s
local GOAL = Vec(%(gx).2f, 0, %(gz).2f)
local SPAWN = Vec(%(sx).2f, %(sy).2f, %(sz).2f)
local SPEED = %(speed).1f
local TIMESCALE = %(scale).1f
local gates, who, at, still, stuck, lastPos, nextCheck, nudge = {}, nil, 1, 0, 0, nil, 1.0, 0

hook.Add("Init", "walker", function()
  local id, missing = scene.load("%(scene)s")
  print("WALKER scene", tostring(id), "missing assets", tostring(missing))
  for _, b in ipairs(WALLS) do
    local body = physics.box{ pos = Vec(b[1], b[2], b[3]), size = Vec(b[4] * 2, b[5] * 2, b[6] * 2), static = true, visible = false }
    if b[7] ~= "" then gates[b[7]] = gates[b[7]] or {}; table.insert(gates[b[7]], body) end
  end
  if not physics.raycast(SPAWN + Vec(0, 1, 0), Vec(0, -1, 0), 3) then
    print("WALKER NOFLOOR: nothing under the entrance (scene art not installed?); laying a plain floor")
    physics.box{ pos = Vec(0, -0.5, 0), size = Vec(%(fw).1f, 1, %(fh).1f), static = true, visible = false }
  end
  who = character.spawn{ pos = SPAWN }
  khy.timeScale(TIMESCALE)
end)

local function run(act)
  if act:sub(1, 5) == "open:" then
    local list = gates[act:sub(6)]
    if list then physics.remove(list); gates[act:sub(6)] = nil end
    print("WALKER", act)
  else
    print("WALKER picked up", act)
  end
end

local function finish(ok, why)
  local p = character.position(who)
  print(string.format("WALKER %%s at %%.1f, %%.1f after waypoint %%d of %%d%%s", ok and "OK" or "STUCK", p.x, p.z, at, #ROUTE, why or ""))
  khy.quit()
  if not ok then error("WALKER did not finish the dungeon") end
end

hook.Add("Tick", "walker", function(dt)
  if not who or at > #ROUTE then return end
  local p = character.position(who)
  local wp = ROUTE[at]
  local dx, dz = wp[1] - p.x, wp[2] - p.z
  if math.sqrt(dx * dx + dz * dz) < 0.7 then
    for _, a in ipairs(wp[3]) do run(a) end
    at = at + 1
    if at %% 25 == 0 then print(string.format("WALKER waypoint %%d of %%d at %%.1f, %%.1f", at, #ROUTE, p.x, p.z)) end
    if at > #ROUTE then
      local gx, gz = GOAL.x - p.x, GOAL.z - p.z
      finish(math.sqrt(gx * gx + gz * gz) < 2.5, "")
      return
    end
    wp = ROUTE[at]
    dx, dz = wp[1] - p.x, wp[2] - p.z
  end
  local len = math.sqrt(dx * dx + dz * dz)
  local v = len > 0.01 and Vec(dx / len * SPEED, 0, dz / len * SPEED) or Vec(0, 0, 0)
  if nudge > 0 then nudge = nudge - dt; v = Vec(-dz / len * SPEED, 0, dx / len * SPEED) end
  character.move(who, v)
  nextCheck = nextCheck - dt
  if nextCheck <= 0 then
    nextCheck = 1.5
    if lastPos and (p - lastPos):length() < 0.3 then
      stuck = stuck + 1
      nudge = 0.4
      if stuck >= 6 then finish(false, " (not moving)"); return end
    else
      stuck = 0
    end
    lastPos = p
  end
end)
'''


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("layout", help="the layout JSON (khy gen ... --out)")
    ap.add_argument("--out", default=".", help="folder for walker.lua")
    ap.add_argument("--scene", help="the scene's name (default: the layout file's name without .json)")
    ap.add_argument("--speed", type=float, default=6.0, help="walking speed, m/s (default 6)")
    ap.add_argument("--timescale", type=float, default=4.0, help="khy.timeScale for the run: a slow software renderer then still gets there (default 4, the most the engine allows)")
    ap.add_argument("--print-route", action="store_true", help="print the plan, do not write")
    args = ap.parse_args()
    layout = json.loads(pathlib.Path(args.layout).read_text())
    scene = args.scene or pathlib.Path(args.layout).stem
    route, goal = plan(layout)
    if args.print_route:
        for wp in route:
            if wp[2]:
                print(wp)
        print("%d waypoints" % len(route))
        return
    g = layout["grid"]
    walls = [[round(c["centre"][0], 2), round(c["centre"][1], 2), round(c["centre"][2], 2), round(c["half"][0], 2), round(c["half"][1], 2), round(c["half"][2], 2), c.get("gate", "")] for c in layout["colliders"]]
    sp = layout["spawn"]["pos"]
    text = LUA % {
        "scene": scene,
        "walls": json.dumps(walls).replace("[", "{").replace("]", "}"),
        "route": json.dumps(route).replace("[", "{").replace("]", "}"),
        "gx": goal[0], "gz": goal[1], "sx": sp[0], "sy": sp[1], "sz": sp[2],
        "speed": args.speed, "scale": args.timescale,
        "fw": g["width"] * g["cell"] + 20, "fh": g["height"] * g["cell"] + 20,
    }
    out = pathlib.Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    (out / "walker.lua").write_text(text)
    print("wrote %s: %d waypoints, %d wall boxes" % (out / "walker.lua", len(route), len(walls)))


if __name__ == "__main__":
    main()
