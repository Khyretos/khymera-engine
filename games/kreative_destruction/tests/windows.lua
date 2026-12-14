-- windows.lua (test): the house's windows (Kees 2026-12-07 01:37: glass that looks like glass, double glazed, in the
-- wall, the Synty frame, no duplicate when it breaks). Prints the panes and frame bars; shots: f60 the front of the
-- house, f100 one window close, f140 from inside looking out, f200 the same window after a hit on its glass.
local f = 0
local function hold(from, at) camera.hold(from, at, { blend = 0 }) end
local win
local before -- the glass at f164, just before the hit
hook.Add("Think", "zz_windows", function()
  f = f + 1
  local H = shared.meteorHouse
  if not H then return end
  if f == 5 then
    local gs = shared.structures and shared.structures.meteorHouseGlass
    local frames = 0
    for _, p in ipairs(H.layout) do if p.material == "frame" then frames = frames + 1 end end
    print(("TEST glass structure %s panes %d, frame bars %d"):format(tostring(H.glass), gs and #gs.parts or 0, frames))
    -- the front window nearest the middle
    for _, p in ipairs(gs and gs.parts or {}) do
      local at = H.pos + p.pos
      if p.right.x > 0.9 and at.z > H.pos.z + 1 and (not win or math.abs(at.x - H.pos.x) < math.abs(win.x - H.pos.x)) then win = at end
    end
    print(("TEST front window at %s"):format(tostring(win)))
    player.teleport(H.pos + Vec(0, 0, 14), Vec(0, 0, -1))
  end
  if not win then return end
  if f >= 6 and f < 80 then hold(H.pos + Vec(-4, 3.5, 15), H.pos + Vec(0, 2, 0)) end
  if f >= 80 and f < 120 then hold(win + Vec(-1.2, 0.3, 2.6), win) end
  if f >= 120 and f < 160 then hold(win + Vec(0.8, 0.1, -3.2), win + Vec(0, 0, 4)) end
  if f == 164 then
    local gs = shared.structures.meteorHouseGlass
    before = { panes = #gs.parts, pieces = breakable.pieces(gs.id) }
  end
  if f == 165 then print(("TEST blast broke %s bonds"):format(tostring(breakable.blast(win, 0.6, 20000, 3)))) end
  if f >= 160 then hold(win + Vec(-1.2, 0.3, 2.6), win) end
  -- (the readout was at f230 while the recipe runs 220 frames: it never printed, BUILD on 948658599)
  if f == 210 and before then
    local gs = shared.structures.meteorHouseGlass
    local panes, pieces = #gs.parts, breakable.pieces(gs.id)
    local shards = pieces - before.pieces
    print(("TEST after the hit: panes %d -> %d, glass pieces %d -> %d (%d shards)"):format(before.panes, panes, before.pieces, pieces, shards))
    if panes ~= before.panes then print("TEST FAIL windows: the pane count changed (a second window?)") end
    if shards <= 0 then print("TEST FAIL windows: the hit made no shards") end
    if panes == before.panes and shards > 0 then print("TEST PASS windows: one window, broken into shards") end
  end
end)
