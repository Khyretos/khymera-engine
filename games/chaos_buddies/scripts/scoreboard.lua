-- scoreboard.lua: the match's scoreboard (G589, Kees 2026-12-10 22:50: "the select button ... a scoreboard ... kills,
-- deaths, destruction percentage per player"). Hold Select (pad) or Tab (keyboard) in a match: a table in the middle of
-- the screen, one row per player and the rival:
--   kills        players and buddies they sent packing (hooks CbPlayerOut, CbBuddyOut: health.lua, ally.lua)
--   deaths       times they were sent packing
--   destruction  % of other teams' bases they took down: a base's demolished share (rules.lua) going up goes to whoever
--                blew or hammered near that base last (hook CbBlast) within CREDIT_S
-- shared.cb.scores() -> { [id] = {kills, deaths, destroyed} } (for checks). Tunables: Inspector > Game settings > Scoreboard.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
-- G698 log: this file's documents ask for Black Ops One, and Versus loaded it only on its first update (after the scripts built
-- their documents: 'not loaded', Noto Sans). Load the face here first; UiModule::loadFont skips a face it has.
if ui and ui.font then pcall(ui.font, "fonts/BlackOpsOne-Regular.ttf") end
local K = tune.table("scoreboard", {
  BASE_M = 22,   -- m round a base's house a blast counts as on that base
  CREDIT_S = 6,  -- s after a blast on a base its new damage still goes to that blaster
}, "Scoreboard")
input.define("cb_scoreboard", "Scoreboard (hold)", "Tab", "back")

local stats = {} -- id -> {kills, deaths, destroyed}
local function row(id)
  local r = stats[id]
  if not r then r = { kills = 0, deaths = 0, destroyed = 0 }; stats[id] = r end
  return r
end
shared.cb.scores = function() return stats end

-- who scores: a player, the rival; a buddy's kill goes to nobody (its team's player gets no credit for it)
local function scorer(id)
  if not id then return nil end
  if id == "rival" or (shared.cb.people and shared.cb.people[id]) then return id end
  return nil
end
hook.Add("CbPlayerOut", "cb.scoreboard", function(who, by)
  row(who).deaths = row(who).deaths + 1
  local k = scorer(by)
  if k and k ~= who then row(k).kills = row(k).kills + 1 end
end)
hook.Add("CbBuddyOut", "cb.scoreboard", function(_, _, by)
  local k = scorer(by)
  if k then row(k).kills = row(k).kills + 1 end
end)

local function teamOf(id)
  local p = shared.cb.people and shared.cb.people[id]
  if p then return p.team end
  if id == "rival" then return (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue") end
  return nil
end
local lastOn = {} -- team -> { who, at }: the last blast on that team's base
hook.Add("CbBlast", "cb.scoreboard", function(pos, _, _, _, who)
  local k = scorer(who)
  if not (k and pos and shared.cb.bases) then return end
  local mine = teamOf(k)
  for team, b in pairs(shared.cb.bases) do
    local c = b.house or b.centre
    if team ~= mine and c and Vec(pos.x - c.x, 0, pos.z - c.z):length() < K.BASE_M then lastOn[team] = { who = k, at = khy.time() } end
  end
end)
local was, nextLook = {}, 0
hook.Add("Think", "cb.scoreboard.credit", function()
  local now = khy.time()
  if now < nextLook or not shared.cb.demolished then return end
  nextLook = now + 0.5
  for team, d in pairs(shared.cb.demolished) do
    local before = was[team] or 0
    if d > before then
      local l = lastOn[team]
      if l and now - l.at < K.CREDIT_S then row(l.who).destroyed = row(l.who).destroyed + (d - before) * 100 end
    end
    was[team] = d
  end
end)

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  #sb { display: none; position: absolute; left: 50%; top: 22%; width: 520dp; margin-left: -260dp; padding: 12dp 18dp 14dp 18dp;
        background-color: #10131ee8; border-radius: 12dp; border: 2dp #ffffff50; color: #ffffff; }
  #sbt { font-family: Black Ops One; font-size: 22dp; text-align: center; margin-bottom: 8dp; }
  .r { height: 30dp; line-height: 30dp; font-size: 16dp; }
  .r.h { font-size: 12dp; font-weight: bold; color: #c0c6d4; text-transform: uppercase; height: 22dp; line-height: 22dp; }
  .r.me { color: #ffcc44; }
  .c { display: inline-block; text-align: center; }
  .n { width: 220dp; text-align: left; }
  .k, .d { width: 80dp; } .x { width: 100dp; }
  .dot { display: inline-block; width: 12dp; height: 12dp; border-radius: 6dp; margin-right: 8dp; vertical-align: middle; }
</style></head>
<body><div id="sb"><div id="sbt">SCOREBOARD</div><div id="rows"></div></div></body></rml>]])

local function esc(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end
local function label(id)
  local team = teamOf(id)
  local tn = team and shared.cb.teamName and shared.cb.teamName(team) or team or "?"
  if id == "rival" then return tn .. " rival" end
  return "Player " .. id:sub(2) .. " (" .. tn .. ")"
end
local shown, lastRows = false, nil
hook.Add("Think", "cb.scoreboard", function()
  local cb = shared.cb
  local held = false
  cb.each(function(p) if p.held and p.held("cb_scoreboard") then held = true end end)
  local want = (held or cb.scoreboardForce) and not cb.inSetup and not (cb.inMenu and cb.inMenu()) -- (scoreboardForce: proof runs)
  if want ~= shown then shown = want; ui.property(doc, "sb", "display", want and "block" or "none") end
  if not want then return end
  local ids = {}
  cb.each(function(p) if p.playing() then ids[#ids + 1] = p.id end end)
  if cb.rival and cb.rival() then ids[#ids + 1] = "rival" end
  table.sort(ids, function(a, b)
    local ra, rb = row(a), row(b)
    if ra.kills ~= rb.kills then return ra.kills > rb.kills end
    return a < b
  end)
  local out = { '<div class="r h"><span class="c n">Player</span><span class="c k">Kills</span><span class="c d">Deaths</span><span class="c x">Destruction</span></div>' }
  for _, id in ipairs(ids) do
    local r, team = row(id), teamOf(id)
    local hex = team and cb.teamHex and cb.teamHex(team) or "#888888"
    out[#out + 1] = string.format('<div class="r%s"><span class="c n"><span class="dot" style="background-color: %s;"></span>%s</span><span class="c k">%d</span><span class="c d">%d</span><span class="c x">%d%%</span></div>',
      id == "p1" and " me" or "", hex, esc(label(id)), r.kills, r.deaths, math.floor(r.destroyed + 0.5))
  end
  local rows = table.concat(out)
  if rows ~= lastRows then lastRows = rows; ui.rml(doc, "rows", rows) end
end)
print("scoreboard: hold Select / Tab in a match (kills, deaths, destruction %)")
