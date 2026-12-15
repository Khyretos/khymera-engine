-- skills.lua: the skill tree (Kees 2026-11-29: "if you have enough strength, you just immediately pull nails out ...
-- That's like one part of the skill tree ... invent more skills to make things easier but more fun at the same time").
--
-- Each level gives a skill point (B.skillPointsPerLevel; a new game starts with B.skillStart). K (pad Y) opens the tree:
-- three branches (Strength, Craft, Business), each skill with its cost and what it does; one that needs the skill
-- before it in its branch says so. Click Learn. Every skill changes how you play (a click pulls a nail, wider sweet
-- spots, the crowbar takes the whole plank, gold nail heads, whole planks pay more ...).
--
-- What you can edit, and where: B.skills (the tree: names, costs, what each needs, the lines), B.skillNumbers (how
-- much each does) and B.skillPointsPerLevel / B.skillStart in scripts/00_balance.lua. Skills are kept in shared.state.skills
-- (with the rest of your progress). Hook "SkillLearned" (id). Other scripts: shared.hasSkill(id). Tests: shared.skills.learn(id).

local B, S = shared.balance, shared.state
local K = B.skillNumbers or {}
S.skills = S.skills or {}
S.skillPoints = S.skillPoints or (B.skillStart or 0)

local byId = {}
for _, sk in ipairs(B.skills or {}) do byId[sk.id] = sk end
local function has(id) return S.skills[id] == true end
shared.hasSkill = has

-- What the skills change, put on top of the balance's own numbers. Worked out again from those each time a skill is
-- learned (never on top of itself).
local function copy(t)
  if type(t) ~= "table" then return t end
  local c = {}
  for k, v in pairs(t) do c[k] = copy(v) end
  return c
end
local N = B.nails
local base = {
  pull = N and copy(N.pull), pry = B.pry and copy(B.pry), pay = N and N.pay,
  charges = {}, carryLimit = B.carryLimit, payFor = B.payFor,
}
for _, t in ipairs(B.tools) do if t.charge then base.charges[t.id] = copy(t.charge.sweet) end end

local function widen(sweet, by)
  return { math.max(0, sweet[1] - by), math.min(1, sweet[2] + by) }
end

local function apply()
  if N then
    N.pull, N.pay = copy(base.pull), base.pay
    N.unscrewScale = has("quick_hands") and K.quickHands or 1 -- the impact driver too
    if has("quick_hands") then
      N.pull.max_s = N.pull.max_s * K.quickHands
    end
    if has("wide_sweet") then
      N.pull.sweet = widen(N.pull.sweet, K.wideSweet)
    end
    if has("nail_collector") then N.pay = base.pay * K.nailPay end
    N.oneClick = has("strong_pull")
  end
  -- the crowbar's pry (pry.lua reads B.pry each time; Lever master is read there: every pry takes the plank)
  local R = B.pry
  if R and base.pry then
    R.max_s, R.sweet = base.pry.max_s, copy(base.pry.sweet)
    if has("quick_hands") then R.max_s = R.max_s * K.quickHands end
    if has("wide_sweet") then R.sweet = widen(R.sweet, K.wideSweet) end
  end
  for _, t in ipairs(B.tools) do
    if t.charge and base.charges[t.id] then
      t.charge.sweet = has("wide_sweet") and widen(base.charges[t.id], K.wideSweet) or copy(base.charges[t.id])
    end
  end
  local cur
  for _, t in ipairs(B.tools) do if t.id == S.tool then cur = t end end
  if cur and cur.charge and player.charge then player.charge(cur.charge) end -- the tool in hand takes it now
  B.carryLimit = function(strength)
    local kg = base.carryLimit(strength)
    return has("pack_mule") and kg * K.packMule or kg
  end
  B.payFor = function(mass, material, longest)
    local dollars = base.payFor(mass, material, longest)
    if dollars <= 0 then return dollars end
    if has("careful_hands") and ((shared.materialFamily or {})[material] or material) == "wood" and longest >= K.careful.longest then dollars = dollars * K.careful.times end
    if has("haggler") then dollars = dollars * K.haggler end
    return math.floor(dollars * 100 + 0.5) / 100
  end
end

local function why(sk)
  if has(sk.id) then return "learned" end
  if sk.needs and not has(sk.needs) then return "needs " .. (byId[sk.needs] and byId[sk.needs].name or sk.needs) end
  if S.skillPoints < (sk.cost or 1) then return ("needs %d point%s"):format(sk.cost or 1, (sk.cost or 1) == 1 and "" or "s") end
  return nil
end

local function learn(id)
  local sk = byId[id]
  if not sk or why(sk) then return false end
  S.skillPoints = S.skillPoints - (sk.cost or 1)
  S.skills[id] = true
  apply()
  print(("skills.lua: learned %s (%d point%s left)"):format(sk.name, S.skillPoints, S.skillPoints == 1 and "" or "s"))
  audio.event("ui.toggle_on", { intensity = 0.8 })
  hook.Run("SkillLearned", id)
  return true
end

hook.Add("LevelUp", "skills.points", function()
  S.skillPoints = S.skillPoints + (B.skillPointsPerLevel or 1)
  print(("skills.lua: a skill point (%d to spend: K)"):format(S.skillPoints))
end)

-- The panel.
local doc = ui.open([[
<rml><head><style>
  /* paper style (Kees 15 Dec 21:44): the notebook is a work notebook's page, pencil hand, red pencil for what you can do */
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; }
  div { display: block; }
  #panel { position: absolute; left: 12%; top: 10%; width: 76%; padding: 16dp 22dp;
           decorator: image(../ui/paper_card.png cover); transform: rotate(-0.5deg); box-shadow: #00000070 3dp 5dp 12dp 0dp; }
  h1 { display: block; font-size: 38dp; font-weight: bold; color: #3b3a3a; border-bottom-width: 2dp; border-color: #3b3a3a; margin-bottom: 4dp; }
  #points { font-size: 24dp; margin-bottom: 10dp; color: #b02a1e; }
  #houses { font-size: 22dp; margin-bottom: 10dp; color: #5a4a30; }
  #houses .h { display: inline-block; margin-right: 18dp; }
  .branch { display: inline-block; width: 31%; margin-right: 2%; vertical-align: top; }
  .branch h2 { display: block; font-size: 28dp; font-weight: bold; color: #3b3a3a; margin-bottom: 6dp; }
  .skill { position: relative; padding: 6dp 8dp 8dp 8dp; margin-bottom: 6dp; border-width: 2dp; border-color: #3b3a3a50; }
  .skill .name { font-size: 24dp; font-weight: bold; }
  .skill .about { font-size: 20dp; color: #5a4a30; margin-top: 2dp; }
  .skill .act { margin-top: 5dp; height: 26dp; line-height: 26dp; text-align: center; font-size: 22dp; }
  .learn { border-width: 2dp; border-color: #b02a1e; color: #b02a1e; font-weight: bold; cursor: pointer; }
  .learn:hover { background-color: #b02a1e22; }
  .done { color: #2f6b38; font-weight: bold; }
  .no { color: #8a8478; }
  .skill.got { border-color: #2f6b38; }
  #close { position: absolute; right: 14dp; top: 12dp; width: 80dp; height: 30dp; line-height: 30dp; text-align: center; font-size: 24dp;
           border-width: 2dp; border-color: #3b3a3a; cursor: pointer; }
  #close:hover { background-color: #3b3a3a22; }
  /* G432: the town map (townmap.lua), from here too (a pad has no M) */
  #mapbtn { position: absolute; right: 104dp; top: 12dp; width: 110dp; height: 30dp; line-height: 30dp; text-align: center; font-size: 24dp;
            border-width: 2dp; border-color: #2d4f8a; color: #2d4f8a; cursor: pointer; }
  #mapbtn:hover { background-color: #2d4f8a22; }
  #nudge { position: absolute; left: 1%; top: 30%; font-size: 13dp; color: #ffcc44; display: none; }
  /* phone, portrait: the tool bar is a column down the left edge (slots 6..50dp, to about 65% down) and the work order
     sits right of it up top: the nudge goes under the game's view band (game.json hud.portraitView 0.3-0.7), left,
     under the contractor's note (n105 phone shot, 7 Dec: "1 skill point" lay over slot 1; right of the column it
     touched the work order; at 71% the note's corner sat on it; G397 n117: the note moved under the band, so the
     nudge goes under the note) */
  .khy-portrait #nudge { left: 6dp; top: 76.5%; }
</style></head>
<body>
  <div id="nudge" data-hud="skills" data-hud-label="Skill points"></div>
  <div id="panel">
    <h1>Skills</h1>
    <div id="close">Close</div>
    <div id="mapbtn">Town map</div>
    <div id="points"></div>
    <div id="houses"></div>
    <div id="tree"></div>
  </div>
</body></rml>]])

local open = false
local function treeRml()
  local branches, order = {}, {}
  for _, sk in ipairs(B.skills or {}) do
    if not branches[sk.branch] then branches[sk.branch] = {}; order[#order + 1] = sk.branch end
    table.insert(branches[sk.branch], sk)
  end
  local out = {}
  for _, name in ipairs(order) do
    out[#out + 1] = ('<div class="branch"><h2>%s</h2>'):format(name)
    for _, sk in ipairs(branches[name]) do
      local w = why(sk)
      local act
      if w == "learned" then act = '<div class="act done">Learned</div>'
      elseif w then act = ('<div class="act no">%s</div>'):format(w)
      else act = ('<div class="act learn" id="learn_%s">Learn (%d)</div>'):format(sk.id, sk.cost or 1) end
      out[#out + 1] = ('<div class="skill%s"><div class="name">%s</div><div class="about">%s</div>%s</div>')
        :format(w == "learned" and " got" or "", sk.name, sk.about or "", act)
    end
    out[#out + 1] = '</div>'
  end
  return table.concat(out)
end
local refresh
refresh = function()
  ui.text(doc, "points", ("%d skill point%s to spend"):format(S.skillPoints, S.skillPoints == 1 and "" or "s"))
  -- G431: each house's % down and medal (job.lua)
  local hs = shared.houses and shared.houses.lines and shared.houses.lines() or {}
  local hl = {}
  for _, h in ipairs(hs) do hl[#hl + 1] = ('<span class="h" style="color: %s;">%s: %s</span>'):format(h.color, h.name, h.text) end
  ui.rml(doc, "houses", #hl > 0 and ("Houses: " .. table.concat(hl)) or "")
  ui.rml(doc, "tree", treeRml())
  for _, sk in ipairs(B.skills or {}) do
    if not why(sk) then ui.onClick(doc, "learn_" .. sk.id, function() if learn(sk.id) then refresh() end end) end
  end
end
local function setOpen(on)
  if on and shared.panelOpen and not open then return end -- another panel is up
  open = on
  if shared.setPanel then shared.setPanel(on) end
  ui.property(doc, "panel", "display", on and "block" or "none")
  if player.captureMouse then player.captureMouse(not on) end
  if on then refresh() end
end
ui.onClick(doc, "close", function() setOpen(false) end)
ui.onClick(doc, "mapbtn", function()
  setOpen(false)
  if shared.townMap then shared.townMap.open(true) end -- (opened in its own script's next Think)
end)
ui.show(doc, true)
setOpen(false)

input.define("skills.open", "Notebook: skills and stat points", "K", "back") -- K4: Select, not Y (Y picks up)
local nudgeShown
-- a menu opening stops Think (the game is frozen behind it): the nudge goes at once, not on the next Think (PC and
-- phone n109: "1 skill point" lay over the Settings menu)
hook.Add("HudShown", "skills.nudge", function(on) if not on then ui.property(doc, "nudge", "display", "none") end end)
local wantOpen -- shared.skills.open from another script: done here (a UI document belongs to the script that opened it)
hook.Add("Think", "skills", function()
  -- Select (pad) or K opens and shuts it; it shares no button with picking up or the grips any more (K4, K6)
  if input.pressed("skills.open") then setOpen(not open) end
  if wantOpen ~= nil then setOpen(wantOpen); wantOpen = nil end
  local show = S.skillPoints > 0 and not open and (not shared.hudShown or shared.hudShown())
  ui.property(doc, "nudge", "display", show and "block" or "none")
  local nudge = show and ('%d skill point%s: <prompt action="skills.open" label="Notebook"/>'):format(S.skillPoints, S.skillPoints == 1 and "" or "s") or ""
  if show and nudge ~= nudgeShown then ui.rml(doc, "nudge", nudge) end
  nudgeShown = nudge
end)

apply()
shared.skills = { learn = learn, apply = apply, why = why, open = function(on) wantOpen = on and true or false end,
                  isOpen = function() return open end }
