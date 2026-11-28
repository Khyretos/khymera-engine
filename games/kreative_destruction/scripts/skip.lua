-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- skip.lua: the skip pays (loads after game.lua, which sets shared.site) (docs/SPEC.md M5, D-08, D-49).
--
-- Every few tenths of a second the game looks for loose pieces lying in the skip (carry.inside on
-- the skip's box), pays each one (mass x material price x size bonus, 00_balance.lua), takes it
-- out of the world (carry.take) and floats "+$1.20 wood 4 kg" up over the skip. Money and XP go
-- into shared.state; hook "Paid" (piece, dollars) for the HUD and the foreman.

local B, S = shared.balance, shared.state
local SITE = shared.site
S.money = S.money or B.start.money
S.xp = S.xp or B.start.xp
S.delivered = S.delivered or 0 -- kg, for the job's progress (M9)

-- The skip's inside: SM_Prop_Skip_Large_01 turned a quarter (game.lua), 1.8 x 3.6 m, its rim 1.4 m up.
-- It is hollow (a floor and four walls, the level's "hollow" prop, game.lua): pieces thrown or dropped in fall
-- inside. The space counts up to 3 m, so a pile over the rim still pays.
local HALF = Vec(0.95, 0, 1.85)
local LO, HI
-- Where the skip stands now (yard_kit.lua can move it; SITE.skip = nil while it is in your inventory).
local function bounds()
  if not SITE.skip then return false end
  LO = SITE.skip - HALF
  HI = SITE.skip + HALF + Vec(0, 3.0, 0)
  return true
end
bounds()

-- Floating labels over the skip.
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  .pay { position: absolute; font-size: 20dp; font-weight: bold; color: #ffd84a; }
  .pay .what { font-size: 13dp; font-weight: normal; color: #f4f2ee; }
</style></head><body id="root"></body></rml>]])
ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "skip", function(on) ui.show(doc, on) end)
local labels = {}
local function float(text, at)
  labels[#labels + 1] = { text = text, pos = at, age = 0 }
end
local drawn = true
local function drawLabels(dt)
  if #labels == 0 and not drawn then return end
  drawn = #labels > 0
  local out = {}
  local keep = {}
  for _, l in ipairs(labels) do
    l.age = l.age + dt
    if l.age < 1.6 then
      keep[#keep + 1] = l
      local x, y = camera.toScreen(l.pos + Vec(0, 0.6 * l.age, 0))
      if x then
        out[#out + 1] = ('<div class="pay" style="left: %.1f%%; top: %.1f%%; opacity: %.2f;">%s</div>')
          :format(x * 100 - 4, y * 100, math.max(0, 1 - l.age / 1.6), l.text)
      end
    end
  end
  labels = keep
  ui.rml(doc, "root", table.concat(out))
end

local function pay(p)
  local longest = math.max(p.size.x, p.size.y, p.size.z)
  local mass, mat = carry.take(p.body)
  if not mass then return end
  if longest < B.dustSize then return end -- dust pays nothing (D-08)
  local dollars = B.payFor(mass, mat, longest)
  S.money = S.money + dollars
  S.xp = S.xp + mass * B.xpPerKg -- hud.lua turns it into levels
  S.delivered = S.delivered + mass
  float(('+$%.2f <span class="what">%s %.0f kg</span>'):format(dollars, mat, mass), p.pos)
  audio.event("money.coin", { pos = p.pos }) -- The Mint coin drops (Shapeforms, tools/sounds/sound_rules.json); ui.activate when the library has none
  hook.Run("Paid", p, dollars, mat, mass)
end

-- Soak M27: a piece carried at the chest (1.15 m) rubs along the skip's 1.4 m side and falls outside when
-- you let go, so it never paid. Within 1.5 m of the skip the piece rides up over the rim (+0.6 m).
local lifted = false
local function liftNearSkip()
  local near = false
  if carry.held() then
    local p = player.position()
    local dx = math.max(LO.x - p.x, 0, p.x - HI.x)
    local dz = math.max(LO.z - p.z, 0, p.z - HI.z)
    near = dx * dx + dz * dz < 1.5 * 1.5
  end
  if near ~= lifted then
    lifted = near
    carry.lift(near and 0.6 or 0)
  end
end

local wait = 0
hook.Add("Think", "economy", function(dt)
  drawLabels(dt)
  if not bounds() then
    if lifted and carry then lifted = false; carry.lift(0) end
    return
  end
  if carry then liftNearSkip() end
  wait = wait - dt
  if wait > 0 or not carry then return end
  wait = 0.3
  for _, p in ipairs(carry.inside(LO, HI)) do pay(p) end
end)

shared.economy = { skipMin = LO, skipMax = HI, bounds = function() bounds(); return LO, HI end }
