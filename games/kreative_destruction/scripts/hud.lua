-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- hud.lua: the HUD and levelling up (docs/SPEC.md M6, D-50).
--
-- Top left: money, level and the XP bar, the stamina bar and, while you carry, the piece's weight
-- against your limit. XP comes from delivered kilos (skip.lua) and broken bonds (1 per 10). A new
-- level gives 3 points: L opens the level panel, where 1 / 2 / 3 put a point into strength, speed
-- or stamina (the tool bar's keys are off while it is open). Every number is in 00_balance.lua.

local B, S = shared.balance, shared.state
S.points = S.points or 0

local doc = ui.open([[
<rml>
<head><style>
  /* Style A, "site notes" (Kees 2026-11-29): pencil on dirty paper. Art: ui/*.png (tools/ui_paper.py), font Caveat. */
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; pointer-events: none; }
  div { display: block; }
  #money_note { position: absolute; top: 18dp; left: 20dp; width: 272dp; } /* the box the HUD layout moves (data-hud) */
  #panel { position: relative; left: 0dp; width: 240dp; padding: 10dp 16dp 14dp 16dp;
           decorator: image(../ui/paper_note.png cover); transform: rotate(-1.5deg); box-shadow: #00000070 2dp 4dp 10dp 0dp; }
  #tape { position: absolute; left: 70dp; top: -12dp; width: 90dp; height: 24dp; decorator: image(../ui/tape.png fill); transform: rotate(3deg); }
  #money { font-size: 42dp; font-weight: bold; line-height: 44dp; }
  #level { font-size: 20dp; margin-top: 2dp; }
  .bar { height: 12dp; margin-top: 2dp; border-width: 2dp; border-color: #3b3a3a; border-radius: 3dp 6dp 4dp 5dp; }
  .fill { height: 8dp; width: 0%; decorator: image(../ui/hatch.png repeat); }
  .label { font-size: 20dp; margin-top: 4dp; }
  #carry { display: none; font-size: 19dp; margin-top: 4dp; }
  #points { display: none; font-size: 19dp; color: #b02a1e; margin-top: 4dp; }
  #lvl { display: none; position: absolute; top: 28%; left: 50%; width: 380dp; margin-left: -190dp; padding: 16dp 24dp;
         decorator: image(../ui/paper_card.png cover); transform: rotate(1deg); box-shadow: #00000070 2dp 4dp 12dp 0dp; }
  #lvl .title { font-size: 38dp; font-weight: bold; text-align: center; }
  #lvl .left { font-size: 20dp; color: #b02a1e; text-align: center; margin: 0dp 0 10dp 0; }
  #lvl .row { font-size: 24dp; padding: 4dp 0; }
  #lvl .key { display: inline-block; width: 30dp; font-weight: bold; }
  #lvl .what { font-size: 18dp; color: #5a5448; margin-left: 30dp; }
  #lvl .close { font-size: 18dp; color: #5a5448; text-align: center; margin-top: 8dp; }
</style></head>
<body>
  <div id="money_note" data-hud="money" data-hud-label="Money and level"><div id="panel">
    <div id="tape"></div>
    <div id="panel_ring"></div>
    <div id="money">$0.00</div>
    <div id="level">Level 1</div>
    <div class="bar"><div class="fill" id="xpfill"></div></div>
    <div class="label">Stamina</div>
    <div class="bar"><div class="fill" id="enfill"></div></div>
    <div id="carry"></div>
    <div id="points"></div>
  </div></div>
  <div id="lvl">
    <div class="title">Level up</div>
    <div class="left" id="left"></div>
    <div class="row"><span class="key"><prompt action="tool.1" label=""/></span><span id="str">Strength</span><div class="what">Harder swings, heavier pieces to carry</div></div>
    <div class="row"><span class="key"><prompt action="tool.2" label=""/></span><span id="spd">Speed</span><div class="what">Walk, run and swing faster</div></div>
    <div class="row"><span class="key"><prompt action="tool.3" label=""/></span><span id="sta">Stamina</span><div class="what">More swings before you rest</div></div>
    <div class="close" id="lvlclose"></div>
  </div>
</body>
</rml>]])
ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
shared.hudNote(doc, "panel", "money") -- tap: to the front; its coffee ring: tucked away (02_hud_notes.lua)
hook.Add("HudShown", "hud", function(on)
  ui.show(doc, on)
  if ui.crosshair then ui.crosshair(on) end -- the crosshair too
end)

-- The engine's crosshair (B4): its look (cross or dot, pixels wide, thickness) is the player's, in
-- Settings > Controls > CROSSHAIR (Kees 2026-11-24). The same as in Chaos Buddies.
if ui.crosshair then ui.crosshair(shared.hudShown()) end
-- Proof switch (B3): KHY_OPTION_VIEW=first (KHY_OPTION_PITCH=-60 looks down) starts in first person.
if khy.option("view") and player.view then player.view(khy.option("view"), tonumber(khy.option("pitch") or "")) end

-- K4 (Kees 2026-12-03: "pickup and skills share a button: move them to Select, a notebook"): pad Select opens the
-- notebook (the skill tree, skills.lua) and the stat points with it; on the keyboard L opens the stat points alone.
input.define("hud.levels", "Level-up points", "L")

local shown = {}
local function text(id, v) if shown[id] ~= v then shown[id] = v; ui.text(doc, id, v) end end
local function prop(id, name, v) local k = id .. name; if shown[k] ~= v then shown[k] = v; ui.property(doc, id, name, v) end end

-- XP and levels.
local function gain(xp)
  if S.level >= B.maxLevel then return end
  S.xp = S.xp + xp
  while S.level < B.maxLevel and S.xp >= B.xpForLevel(S.level) do
    S.xp = S.xp - B.xpForLevel(S.level)
    S.level = S.level + 1
    S.points = S.points + B.pointsPerLevel
    hook.Run("LevelUp", S.level)
    audio.event("ui.toggle_on", {})
    print(("Level %d! %d points to spend (the notebook: Select / K, or L)"):format(S.level, S.points))
  end
end
shared.levels = { gain = gain }
-- skip.lua adds the kilos' XP to S.xp itself; levels are checked here every frame, so both work.
hook.Add("ToolHit", "hud.xp", function(_, _, broken) gain((broken or 0) * B.xpPerBonds) end)

local function applyStats()
  if player.speedScale then player.speedScale(B.walkBonus(S.speed)) end
end

local open = false
local notebookWas = false -- the notebook (skill tree) open last frame
-- In the notebook the pointer is free (skills.lua): a click on a stat spends a point on it too (a pad clicks with the
-- notebook's cursor), not only its number key.
local clicked
for id, stat in pairs({ str = "strength", spd = "speed", sta = "stamina" }) do ui.onClick(doc, id, function() clicked = stat end) end
shared.levelPanelOpen = function() return open end
-- tests (levelup_stow.lua, G232): the panel's button pressed, a stat picked (as its number key or a click)
local pressTest
shared.levelPanelPress = function() pressTest = true end
shared.levelPanelPick = function(stat) clicked = stat end
local STATS = { "strength", "speed", "stamina" }

hook.Add("Init", "hud.stats", applyStats)
-- The frame-rate readout (Settings > Graphics, top left) covered the money note on the phone (n105, 7 Dec): the note
-- starts under it while it is on.
local fpsWas
if sign and sign.clearSides and B.signSides then sign.clearSides(B.signSides[1], B.signSides[2]) end
local function underFps()
  local b = ui.fpsBox and ui.fpsBox() or 0
  if b == fpsWas then return end
  fpsWas = b
  ui.property(doc, "money_note", "top", b > 0 and string.format("%.2f%%", b * 100 + 1) or "18dp")
  hook.Run("MoneyNoteUnderFps", b > 0) -- foreman.lua's work order sits under this note when upright
end
hook.Add("Think", "hud", function()
  underFps()
  gain(0) -- XP added elsewhere (the skip) levels up here
  text("money", ("$%.2f"):format(S.money))
  local need = B.xpForLevel(S.level)
  text("level", S.level >= B.maxLevel and ("Level %d (max)"):format(S.level)
    or ("Level %d  %d / %d XP"):format(S.level, math.floor(S.xp), need))
  prop("xpfill", "width", ("%d%%"):format(math.floor(math.min(1, S.xp / need) * 100)))
  local maxE = B.staminaMax(S.stamina)
  prop("enfill", "width", ("%d%%"):format(math.floor(math.min(1, S.energy / maxE) * 100)))
  local held = carry and shared.carrying and shared.carrying() and carry.held()
  prop("carry", "display", held and "block" or "none")
  if held then
    local limit = (B.carryLimit and B.carryLimit(S.strength)) or (15 + 4 * S.strength)
    text("carry", ("Carrying %s %.0f / %.0f kg"):format(held.material, held.mass, limit))
  end
  prop("points", "display", (S.points > 0 and not open) and "block" or "none")
  -- the button as the player's device shows it (a pad's Select, not "L": K4)
  local pointsRml = S.points > 0 and ('%d stat point%s: <prompt action="skills.open" label="Notebook"/>'):format(S.points, S.points == 1 and "" or "s") or ""
  if shown.pointsRml ~= pointsRml then shown.pointsRml = pointsRml; ui.rml(doc, "points", pointsRml) end

  if (input.pressed("hud.levels") or pressTest) and (open or S.points > 0) then open = not open end
  pressTest = nil
  -- the notebook (skills.lua, Select / K) shows the stat points beside the tree while there are any to spend
  local book = shared.skills and shared.skills.isOpen and shared.skills.isOpen() or false
  if book and not notebookWas and S.points > 0 then open = true elseif not book and notebookWas then open = false end
  notebookWas = book
  -- beside the notebook, lower right over its edge (the tree fills the middle); alone, in the middle
  prop("lvl", "top", book and "52%" or "28%")
  prop("lvl", "left", book and "78%" or "50%")
  if open and S.points <= 0 then open = false end
  prop("lvl", "display", open and "block" or "none")
  -- G232 (Kees 30 Nov: "stowable and reopenable to assign skill points later"): the panel says how it goes away with the
  -- button of the device in hand (it said "L closes" on a pad too); points not spent stay, the note under the money
  -- shows how to open it again
  local closeRml = book and '<prompt action="skills.open" label="Put away, spend later"/>'
    or '<prompt action="hud.levels" label="Put away, spend later"/>'
  if open and shown.closeRml ~= closeRml then shown.closeRml = closeRml; ui.rml(doc, "lvlclose", closeRml) end
  if open then
    text("left", ("%d point%s left"):format(S.points, S.points == 1 and "" or "s"))
    text("str", ("Strength %d"):format(S.strength))
    text("spd", ("Speed %d"):format(S.speed))
    text("sta", ("Stamina %d"):format(S.stamina))
    for i, stat in ipairs(STATS) do
      if (input.pressed("tool." .. i) or clicked == stat) and S.points > 0 then
        S[stat] = S[stat] + 1
        S.points = S.points - 1
        applyStats()
        audio.event("ui.activate", {})
        hook.Run("StatUp", stat, S[stat])
      end
    end
  end
  clicked = nil
end)
