-- 02_hud_notes.lua: the paper notes up top (the money card, the work order) are things you handle (Kees 2026-12-07:
-- "if you tap on the task list, does it go to the front? And can you minimize it by pressing on that circle?").
--   tap a note           it comes to the front (over the other notes)
--   tap its coffee ring  it tucks away: it slides off its side of the screen and leaves a strip of paper there
--   tap the strip        it comes back
-- Touch and mouse alike (the mouse while it is free: a menu, the notebook). Whether a note is tucked is kept with your
-- progress (S.hudTucked). How it moves is data, B.hudNotes in 00_balance.lua (Game settings): the HUD layout editor
-- edits the same table.
--
-- shared.hudNote(doc, id, key): makes element `id` of `doc` such a note; key names its B.hudNotes entry. The note holds
-- an empty <div id="<id>_ring"/> (placed here over the printed ring) and is `position: relative` inside the box that
-- places it on screen: that box carries data-hud (the engine's HUD layout moves it with its own transform, G394), the
-- note inside slides out of it (left) when tucked. Its body may stay pointer-events: none: the note takes taps itself.

local B, S = shared.balance, shared.state

local notes = {}
shared.hudNotes = notes -- key -> { doc, id, tucked }: for tests and the layout editor

local function place(n, animate)
  local cfg = B.hudNotes[n.key]
  local value = (n.tucked and (cfg.side == "left" and -1 or 1) * (cfg.width - cfg.strip) or 0) .. "dp"
  local fade = n.tucked and tostring(B.hudNotes.tuckedOpacity) or "1"
  if animate then
    local t, ease = B.hudNotes.time, n.tucked and "back-in" or "back-out"
    ui.animate(n.doc, n.id, "left", value, t, ease)
    ui.animate(n.doc, n.id, "opacity", fade, t, "cubic-out")
  else
    ui.property(n.doc, n.id, "left", value)
    ui.property(n.doc, n.id, "opacity", fade)
  end
end

local function tuck(n, on)
  if n.tucked == on then return end
  n.tucked = on
  S.hudTucked = S.hudTucked or {}
  S.hudTucked[n.key] = on or nil
  place(n, true)
  audio.event(on and "ui.toggle_off" or "ui.toggle_on", {})
  hook.Run("HudNoteTucked", n.key, on)
end

function shared.hudNote(doc, id, key)
  local cfg = B.hudNotes[key]
  if not cfg then print("02_hud_notes.lua: no B.hudNotes." .. tostring(key)); return end
  local n = { doc = doc, id = id, key = key, tucked = (S.hudTucked or {})[key] == true }
  notes[key] = n
  -- the ring: element `id.."_ring"` in the note's markup, a round spot over the coffee ring printed in the paper
  -- (cfg.ring: its middle, in % of the note)
  local ringId = id .. "_ring"
  -- cfg.ring[2] = false: the note's own style places it up and down (foreman.lua: upright, the paper is pinned by its
  -- top and the ring sits a fixed distance down, not a share of the note's height)
  for prop, v in pairs({ position = "absolute", left = cfg.ring[1] .. "%", top = cfg.ring[2] and (cfg.ring[2] .. "%") or nil, width = cfg.ringSize .. "dp",
    height = cfg.ringSize .. "dp", ["margin-left"] = (-cfg.ringSize / 2) .. "dp", ["margin-top"] = (-cfg.ringSize / 2) .. "dp",
    ["border-radius"] = (cfg.ringSize / 2) .. "dp", ["pointer-events"] = "auto", cursor = "pointer" }) do
    ui.property(doc, ringId, prop, v)
  end
  ui.property(doc, id, "pointer-events", "auto")
  local ringHit = false
  ui.onClick(doc, ringId, function()
    ringHit = true
    tuck(n, not n.tucked)
  end)
  ui.onClick(doc, id, function()
    if ringHit then ringHit = false; return end -- the ring's tap reaches the note too
    if n.tucked then tuck(n, false) end
    ui.front(doc)
  end)
  place(n, false)
  return n
end

-- for tests and a key binding: tuck or bring back a note by its key
function shared.tuckHudNote(key, on)
  local n = notes[key]
  if n then tuck(n, on) end
end
