-- Scribble Dungeon: three short levels of platforming (G269). Levels are text in 00_levels.lua; the art names, speeds
-- and the number of lives are the table below. Run: A/D or the left stick walk, Space or A jumps; land on an enemy
-- from above to stomp it; spikes and enemies cost a life; the door takes you on.
-- Art: Kenney Scribble Platformer (CC0, www.kenney.nl): scripts/scribble_tiles.png is eight of its 64 px tiles in one
-- 4 x 2 sheet (stone wall, grass, spikes, bridge, door, coin, round green hero, square red enemy), cut from the pack's
-- spritesheet_default.png, so the game needs no import. The engine's own sheet (scripts/tiles.png) is the other choice:
-- set ART to its numbers (brick 0, plank 3, crate 4, ball 5, hero 6, heroWalk 7) and the tints below to colours.

local ART = {
  file = "scribble_tiles.png", columns = 4, rows = 2,
  brick = 0, spike = 2, plank = 3, crate = 4, ball = 5, hero = 6, heroWalk = 6, enemy = 7,
}
local GAME = {
  startLevel = 1, lives = 3, walk = 5, jump = 12.5, bounce = 8,
  coinTint = { 1, 1, 1 }, spikeTint = { 1, 1, 1 }, doorTint = { 1, 1, 1 }, enemyTint = { 1, 1, 1 }, -- the pack's own colours
  enemySpeed = 1.6,
}

local levels = shared.levels
local seenVersion = shared.levelsVersion
twod.background(0.78, 0.74, 0.62)
twod.atlas("art", ART.file, ART.columns, ART.rows)

input.define("dun.left", "Walk left", "A", "dpad_left")
input.define("dun.right", "Walk right", "D", "dpad_right")
input.define("dun.jump", "Jump", "Space", "a")

local hud = ui and ui.load("hud.rml")
local function say(id, text) if hud then ui.text(hud, id, text) end end
local function banner(text)
  if not hud then return end
  ui.text(hud, "msg", text or "")
  ui.class(hud, "msg", "shown", text ~= nil)
end

local lvl, map, H, W
local hero, heroSprite, start
-- KHY_OPTION_LIVES=<n> starts with n lives; KHY_OPTION_DIE_AT=<s> drops the hero off the map after s seconds (a proof of "Out of lives").
local function option(name) return khy.option and tonumber(khy.option(name) or "") or nil end
GAME.lives = option("lives") or GAME.lives
local dieAt, clock = option("die_at"), 0
local coins, things, enemies, lives, got, total, pause = {}, {}, {}, GAME.lives, 0, 0, 0
local sprites = {}
local won = false

local function clear()
  for _, s in ipairs(sprites) do twod.remove(s) end
  sprites, coins, things, enemies = {}, {}, {}, {}
end

local function cell(c, r) return Vec(c - 0.5, H - r + 0.5) end

local function build(n)
  clear()
  lvl = levels[n]
  H, W = #lvl.rows, #lvl.rows[1]
  local solid = {}
  got, total = 0, 0
  for r, line in ipairs(lvl.rows) do
    local t = {}
    for c = 1, #line do
      local ch = line:sub(c, c)
      local p = cell(c, r)
      if ch == "P" then start = p
      elseif ch == "o" then
        total = total + 1
        coins[#coins + 1] = { p = p, sprite = twod.sprite { atlas = "art", frame = ART.ball, pos = p, size = Vec(0.5, 0.5), color = GAME.coinTint, z = 1.5 } }
      elseif ch == "^" then
        things[#things + 1] = { kind = "spike", p = p - Vec(0, 0.25) }
        sprites[#sprites + 1] = twod.sprite { atlas = "art", frame = ART.spike, pos = p, size = Vec(1, 1), color = GAME.spikeTint, z = 1.5 }
      elseif ch == "D" then
        things[#things + 1] = { kind = "door", p = p }
        sprites[#sprites + 1] = twod.sprite { atlas = "art", frame = ART.crate, pos = p, size = Vec(1, 1.4), color = GAME.doorTint, z = 1.2 }
      elseif ch == "e" then
        local body = twod.body { pos = p, size = Vec(0.7, 0.8) }
        local s = twod.sprite { atlas = "art", frame = ART.enemy, body = body, size = Vec(1, 1), anchor = Vec(0.5, 0.45), color = GAME.enemyTint, z = 1.8 }
        enemies[#enemies + 1] = { body = body, sprite = s, dir = -1 }
      end
      t[#t + 1] = (ch == "#" or ch == "=") and ch or "."
    end
    solid[#solid + 1] = table.concat(t)
  end
  if map then twod.remove(map) end
  map = twod.tilemap { atlas = "art", legend = "#ab=", oneway = "=", rows = solid, tile = 1, origin = Vec(0, 0), z = 1 }
  hero = hero and twod.remove(hero) or nil
  hero = twod.body { pos = start, size = Vec(0.6, 0.9) }
  if heroSprite then twod.remove(heroSprite) end
  heroSprite = twod.sprite { atlas = "art", frame = ART.hero, body = hero, size = Vec(1, 1), anchor = Vec(0.5, 0.45), z = 2 }
  say("level", "Level " .. n .. ": " .. lvl.name)
  say("coins", got .. "/" .. total)
  say("lives", lives)
end

-- KHY_OPTION_LEVEL=<n> starts on level n (a proof of a later level without playing to it).
local current = math.min(tonumber(khy.option and khy.option("level") or "") or GAME.startLevel or 1, #levels)
local function respawn()
  lives = math.max(0, lives - 1)
  -- the counter first: with the last life gone it reads 0 under the banner (BUILD be78b53e6: "Lives 1" stayed, the
  -- out-of-lives branch returned before it was told)
  say("lives", lives)
  if lives <= 0 then
    banner("Out of lives. Press Space to try again.")
    pause = -1
    return
  end
  twod.position(hero, start.x, start.y)
  twod.velocity(hero, 0, 0)
end

local function near(a, b, dx, dy) return math.abs(a.x - b.x) < dx and math.abs(a.y - b.y) < dy end

build(current)
hook.Add("Tick", "dungeon", function(dt)
  clock = clock + dt
  if dieAt and clock >= dieAt and pause == 0 then dieAt = clock + 1.5; twod.position(hero, (twod.position(hero)), -10) end
  if shared.levelsVersion ~= seenVersion then -- levels edited and saved: build this one again
    seenVersion, levels = shared.levelsVersion, shared.levels
    current = math.min(current, #levels)
    build(current)
  end
  if pause < 0 then
    if input.pressed("dun.jump") then lives, current, won = GAME.lives, 1, false; banner(nil); pause = 0; build(1) end
    return
  end
  if pause > 0 then
    pause = pause - dt
    if pause <= 0 then
      banner(nil)
      if won then lives, current, won = GAME.lives, 1, false else current = current + 1 end
      build(current)
    end
    return
  end
  local want = 0
  if input.held("dun.left") then want = -1 end
  if input.held("dun.right") then want = want + 1 end
  local _, vy = twod.velocity(hero)
  twod.velocity(hero, want * GAME.walk, vy)
  if twod.state(hero).ground and input.pressed("dun.jump") then twod.velocity(hero, want * GAME.walk, GAME.jump) end
  if want ~= 0 then
    twod.set(heroSprite, { flip = want < 0 })
    twod.animate(heroSprite, { frames = { ART.hero, ART.heroWalk }, fps = 6 })
  else
    twod.animate(heroSprite)
    twod.set(heroSprite, { frame = ART.hero })
  end
  local hx, hy = twod.position(hero)
  local p = Vec(hx, hy)
  _, vy = twod.velocity(hero)

  for _, c in ipairs(coins) do
    if not c.taken and near(p, c.p, 0.6, 0.7) then
      c.taken = true
      twod.set(c.sprite, { visible = false })
      got = got + 1
      say("coins", got .. "/" .. total)
    end
  end
  for _, t in ipairs(things) do
    if t.kind == "spike" and near(p, t.p, 0.6, 0.6) then respawn(); return end
    if t.kind == "door" and near(p, t.p, 0.6, 0.9) then
      if got >= total then
        if current >= #levels then banner("You made it out of the dungeon! Well done."); won = true else banner("Level done!") end
        pause = 2.2
        return
      else
        say("coins", got .. "/" .. total .. " (all of them first)")
      end
    end
  end
  for _, e in ipairs(enemies) do
    if not e.dead then
      local ex, ey = twod.position(e.body)
      local _, evy = twod.velocity(e.body)
      if twod.state(e.body).wall then e.dir = -e.dir end
      -- turn at a ledge: no ground tile ahead and below
      local ahead = math.floor(ex + e.dir * 0.6) + 1
      local row = H - math.floor(ey - 0.6)
      if twod.tile(map, ahead, row) == 0 and twod.state(e.body).ground then e.dir = -e.dir end
      twod.velocity(e.body, e.dir * GAME.enemySpeed, evy)
      twod.set(e.sprite, { flip = e.dir < 0 })
      if near(p, Vec(ex, ey), 0.6, 0.75) then
        if vy < -0.5 and hy > ey + 0.25 then
          e.dead = true
          twod.set(e.sprite, { visible = false })
          twod.position(e.body, -100, -100)
          twod.velocity(hero, want * GAME.walk, GAME.bounce)
        else
          respawn(); return
        end
      end
    end
  end
  if hy < -3 then respawn() end
  twod.camera(math.max(10.5, math.min(W - 10.5, hx)), H * 0.5, H) -- 10.5: half the width of a 16:9 view of H units
end)
