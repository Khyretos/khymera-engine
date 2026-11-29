#include "khy/GameNodes.h"

#include <utility>

namespace khy {

namespace {

ApiParam param(std::string name, std::string type, std::string label, std::string fallback = {}) {
    return ApiParam{ std::move(name), std::move(type), std::move(label), std::move(fallback) };
}

ApiFunction fn(std::string name, std::string label, std::string category, std::string doc, std::vector<ApiParam> params, ApiParam result = {},
               bool pure = false) {
    ApiFunction f;
    f.table = "node";
    f.name = std::move(name);
    f.label = std::move(label);
    f.category = std::move(category);
    f.doc = std::move(doc);
    f.params = std::move(params);
    f.result = std::move(result);
    f.pure = pure;
    return f;
}

const char* kPrelude = R"LUA(
-- The helpers behind the game nodes (khy/GameNodes.h, docs/NODES.md). Plain Lua over the real bindings.
node = {}
local keyActions, modelOf, frontOf, faceOf, playing, clipNames, walker = {}, {}, {}, {}, {}, {}, {}
-- Handles kept here outlive a reload of the graph script that made them (a save while the game runs): the engine takes
-- that script's bodies, models and documents back, and this table is made once per game. Each use asks the engine
-- whether the handle is still one (physics.valid, models.valid, ui.valid; a game without them keeps the old behaviour) (G97).
local function bodyAlive(b) return b ~= nil and (physics.valid == nil or physics.valid(b)) end
local function modelAlive(i) return i ~= nil and (models.valid == nil or models.valid(i)) end
local function forgetModel(inst) playing[inst], walker[inst], modelOf[inst], frontOf[inst], faceOf[inst] = nil, nil, nil, nil, nil end
local spawned = 0

local function keyAction(key)
  key = tostring(key)
  local id = keyActions[key]
  if not id then
    id = "node:" .. key
    input.define(id, key, key)
    keyActions[key] = id
  end
  return id
end

function node.keyHeld(key) return input.held(keyAction(key)) end
function node.keyPressed(key) return input.pressed(keyAction(key)) end
function node.walkDirection()
  local x, y = input.axis("move")
  return Vec(x or 0, 0, -(y or 0))
end
function node.partX(v) return v and v.x or 0 end
function node.partY(v) return v and v.y or 0 end
function node.partZ(v) return v and v.z or 0 end
function node.length(v) return v and v:length() or 0 end
function node.heading(v)
  if not v or (v.x == 0 and v.z == 0) then return 0 end
  return math.deg(math.atan(v.x, v.z))
end

function node.makeBox(pos, size, color, fixed)
  return physics.box { pos = pos, size = size, color = color, static = fixed and true or false }
end
function node.makeBall(pos, radius, color, fixed)
  return physics.sphere { pos = pos, radius = radius, color = color, static = fixed and true or false }
end

local bodyNames = {} -- name -> box or ball (Give a box or ball a name)
function node.removeBody(body)
  if not body then return end
  for name, b in pairs(bodyNames) do if b == body then bodyNames[name] = nil end end
  physics.remove(body)
end
function node.bodyPosition(body) return body and physics.position(body) or Vec(0, 0, 0) end
function node.makePlane(pos, size, color)
  return physics.box { pos = pos - Vec(0, 0.05, 0), size = Vec(math.max(size.x, 0.1), 0.1, math.max(size.z, 0.1)), color = color, static = true }
end
function node.colourBody(body, color) if body then physics.setColor(body, color) end end
function node.resizeBody(body, size) if body then physics.setSize(body, size) end end
function node.resizeBall(body, radius) if body then physics.setRadius(body, radius) end end
function node.nameBody(body, name) if body then bodyNames[tostring(name)] = body end end
function node.bodyNamed(name) return bodyNames[tostring(name)] end
function node.putBody(body, pos) if body then physics.setPosition(body, pos) end end
function node.setBodySpeed(body, v) if body then physics.setVelocity(body, v) end end

-- Walkers (character.*): a capsule that walks on the level, for tests and simple characters.
function node.makeWalker(pos) return character.spawn { pos = pos } end
function node.walkWalker(walker, direction, speed, jump)
  if not (walker and character.valid(walker)) then return end
  local d = Vec(direction.x, 0, direction.z)
  local len = d:length()
  character.move(walker, len > 0.001 and d * ((speed or 3) / len) or Vec(0, 0, 0), jump and true or false)
end
function node.walkerPosition(walker) return walker and character.valid(walker) and character.position(walker) or Vec(0, 0, 0) end
function node.walkerOnGround(walker) return walker and character.valid(walker) and character.grounded(walker) or false end
function node.removeWalker(walker) if walker and character.valid(walker) then character.remove(walker) end end

-- Fighters (combat.*, docs/COMBAT.md "Enemy AI"): a fighter is a person with a sword and shield; an enemy mind walks it, circles, strikes, guards and flees.
function node.makeFighter(pos, side) return combat.add { team = side and math.floor(side) or 0, weapon = "sword_shield", pos = pos or Vec(0, 0, 0) } end
function node.giveEnemyMind(fighter, aggression, reaction, accuracy)
  if not fighter then return end
  combat.brain(fighter, { aggression = aggression or 0.5, reaction = reaction or 0.35, accuracy = accuracy or 0.7 })
end
function node.enemyThinks(fighter, seconds)
  if not fighter then return "" end
  local dt = math.min(math.max(seconds or 0.016, 0.001), 0.25)
  local s = combat.think(fighter, dt)
  local at = combat.info(fighter).feet
  combat.place(fighter, at + s.velocity * dt, s.facing)
  return s.mode
end
function node.fighterAttacks(fighter) if fighter then combat.press(fighter, "light") end end
function node.runFight(seconds) combat.step(math.min(math.max(seconds or 0.016, 0.001), 0.25)) end
function node.fighterPosition(fighter) return fighter and combat.info(fighter).feet or Vec(0, 0, 0) end
function node.fighterHealth(fighter) return fighter and combat.info(fighter).health or 0 end

function node.loadModel(file)
  local m = models.load(file)
  if m then
    local names = {}
    for _, full in ipairs(models.clips(m)) do names[full:match("[^|]+$")] = full end
    clipNames[m] = names
  end
  return m
end
function node.showModel(model, pos, yaw)
  if not model then return nil end
  local front = models.front(model) or 0
  local inst = models.spawn(model, { pos = pos, yaw = (yaw or 0) + front })
  forgetModel(inst) -- an id the engine hands out again must not inherit the last model's clip or walk
  spawned = spawned + 1
  if spawned % 128 == 0 then for old in pairs(modelOf) do if not modelAlive(old) then forgetModel(old) end end end
  modelOf[inst], frontOf[inst], faceOf[inst] = model, front, Vec(0, 0, 1)
  return inst
end
function node.playClip(inst, clip, loop)
  if not inst or playing[inst] == clip then return end
  playing[inst] = clip
  local names = clipNames[modelOf[inst]]
  models.play(inst, names and names[clip] or clip, loop ~= false)
end
function node.modelPosition(inst)
  if not inst then return Vec(0, 0, 0) end
  local p = models.position(inst)
  return p
end
function node.moveModel(inst, pos, facing)
  if not inst then return end
  local face = faceOf[inst] or Vec(0, 0, 1)
  if facing and (facing.x ~= 0 or facing.z ~= 0) then face = facing:normalized() faceOf[inst] = face end
  models.move(inst, pos, node.heading(face) + (frontOf[inst] or 0))
end
-- A walking body for a model: the ground under it, walls that stop it and stairs it climbs, made of rays (no physics body of its own).
local STEP, RADIUS, GRAVITY = 0.5, 0.35, 9.8
local function groundBelow(x, y, z, reach)
  local hit = physics.raycast(Vec(x, y, z), Vec(0, -1, 0), reach)
  return hit and hit.pos.y or nil
end
function node.walkModel(inst, dir, speed, dt)
  if not inst then return end
  local state = walker[inst]
  local pos = models.position(inst)
  if not state then state = { vy = 0 } walker[inst] = state end
  dt = dt or 0.016
  local dx, dz = (dir and dir.x or 0) * (speed or 3) * dt, (dir and dir.z or 0) * (speed or 3) * dt
  local dist = math.sqrt(dx * dx + dz * dz)
  local x, y, z = pos.x, pos.y, pos.z
  if dist > 1e-6 then
    local fwd = Vec(dx / dist, 0, dz / dist)
    local reach = RADIUS + dist
    local low = physics.raycast(Vec(x, y + 0.2, z), fwd, reach)
    if low and low.distance < reach then
      local high = physics.raycast(Vec(x, y + STEP + 0.05, z), fwd, reach)
      if high and high.distance < reach then
        -- a wall: keep only the part of the move that runs along it
        local n = low.normal
        local along = dx * n.x + dz * n.z
        if along < 0 then dx, dz = dx - n.x * along, dz - n.z * along end
      end
    end
  end
  x, z = x + dx, z + dz
  local top = groundBelow(x, y + STEP + 0.05, z, STEP + 0.05 + math.max(0, -state.vy * dt) + 0.05)
  if top and top <= y + STEP + 0.02 then
    if y - top <= 0.06 or state.vy >= 0 and top > y then
      y, state.vy = top, 0
    else
      state.vy = state.vy - GRAVITY * dt
      y = math.max(top, y + state.vy * dt)
      if y <= top then y, state.vy = top, 0 end
    end
  else
    state.vy = state.vy - GRAVITY * dt
    y = y + state.vy * dt
  end
  node.moveModel(inst, Vec(x, y, z), (dx ~= 0 or dz ~= 0) and Vec(dx, 0, dz) or nil)
end

function node.owned(part)
  if not models.find then return nil end
  return models.find(part)[1]
end

function node.cameraLook(pos, look) camera.hold(pos, look) end
function node.cameraBehind(inst, distance, height)
  if not inst then return end
  local pos = node.modelPosition(inst)
  local face = faceOf[inst] or Vec(0, 0, 1)
  camera.hold(pos - face * (distance or 4) + Vec(0, height or 2, 0), pos + Vec(0, 1, 0))
end
function node.cameraRelease() camera.release() end

-- Scenes (the editor's File > Save Scene): another level, between this frame and the next.
function node.switchScene(name) if scene and scene.switch then scene.switch(tostring(name)) end end
function node.currentScene() return scene and scene.current and scene.current() or "" end

-- Actions and sticks (the controls the player set up), for 2D and 3D alike.
function node.actionHeld(name) return input.held(tostring(name)) end
function node.actionPressed(name) return input.pressed(tostring(name)) end
function node.stick(name)
  local x, y = input.axis(tostring(name))
  return Vec(x or 0, y or 0, 0)
end

-- 2D: sprites, bodies and the camera (twod.*). Numbers stand for the sprite or body made.
function node.twodBackground(color) twod.background(color.x, color.y, color.z) end
function node.twodAtlas(name, image, columns, rows, smooth)
  return twod.atlas(name, image, math.floor(columns), math.floor(rows), { smooth = smooth and true or false })
end
function node.twodSprite(atlas, frame, pos, size, body)
  return twod.sprite { atlas = atlas, frame = math.floor(frame or 0), pos = Vec(pos.x, pos.y), size = Vec(size.x, size.y), body = body }
end
function node.twodSpriteAt(sprite, pos) if sprite then twod.set(sprite, { pos = Vec(pos.x, pos.y) }) end end
function node.twodSpriteFrame(sprite, frame, flip)
  if sprite then twod.set(sprite, { frame = math.floor(frame or 0), flip = flip and true or false }) end
end
function node.twodSpriteTurn(sprite, degrees) if sprite then twod.set(sprite, { rotation = math.rad(degrees or 0) }) end end
function node.isoScreen(g, lift) return Vec(g.x + g.y, (g.y - g.x) / 2 - (lift or 0)) end
function node.isoAngle(d) return math.deg(math.atan((d.y - d.x) / 2, d.x + d.y)) end
function node.twodPlay(sprite, frames, fps)
  if not sprite then return end
  local list = {}
  for n in tostring(frames):gmatch("%d+") do list[#list + 1] = tonumber(n) end
  twod.animate(sprite, { frames = list, fps = fps or 8, loop = true })
end
function node.twodRemove(id) if id then twod.remove(id) end end
function node.twodBody(pos, size, solid, fixed, gravity)
  return twod.body { pos = Vec(pos.x, pos.y), size = Vec(size.x, size.y), solid = solid ~= false, static = fixed and true or false, gravity = gravity or 1 }
end
function node.twodRun(body, vx)
  if not body then return end
  local _, cy = twod.velocity(body)
  twod.velocity(body, vx or 0, cy)
end
function node.twodMove(body, vx, vy)
  if body then twod.velocity(body, vx or 0, vy or 0) end
end
function node.twodJump(body, speed)
  if not body then return end
  local state = twod.state(body)
  if state and state.ground then
    local cx = twod.velocity(body)
    twod.velocity(body, cx, speed or 8)
  end
end
function node.twodVelocity(body)
  if not body then return Vec(0, 0, 0) end
  local x, y = twod.velocity(body)
  return Vec(x, y, 0)
end
function node.twodBodyPosition(body)
  if not body then return Vec(0, 0, 0) end
  local x, y = twod.position(body)
  return Vec(x, y, 0)
end
function node.twodMoveBody(body, pos) if body then twod.position(body, pos.x, pos.y) end end
function node.twodOnGround(body)
  local state = body and twod.state(body)
  return state and state.ground and true or false
end
function node.twodTouching(a, b)
  for _, pair in ipairs(twod.overlaps()) do
    if (pair[1] == a and pair[2] == b) or (pair[1] == b and pair[2] == a) then return true end
  end
  return false
end
-- Tile maps: rows of text, one character a tile, rows told apart by | (the top row first). Characters in `legend` are the sheet's cells in order.
function node.twodTileMap(atlas, rows, legend, size, origin)
  local list = {}
  for row in (tostring(rows) .. "|"):gmatch("([^|]*)|") do list[#list + 1] = row end
  return twod.tilemap { atlas = atlas, rows = list, legend = tostring(legend), tile = size or 1, origin = Vec(origin and origin.x or 0, origin and origin.y or 0) }
end
function node.twodLoadTiled(file, size, origin)
  local level, why = twod.tiled(tostring(file), { tile = size or 1, origin = Vec(origin and origin.x or 0, origin and origin.y or 0) })
  if not level then print("Load a Tiled level: " .. tostring(why)) end
end
function node.twodTile(map, x, y) return map and twod.tile(map, math.floor(x), math.floor(y)) or 0 end
function node.twodSetTile(map, x, y, tile) if map then twod.tile(map, math.floor(x), math.floor(y), math.floor(tile)) end end

-- A dungeon made in the 2D panel (twod.dungeon): its places, as points (across, up) and lists of points.
local function dungeon(name)
  local d = twod.dungeon(tostring(name))
  if not d then print("Dungeon \"" .. tostring(name) .. "\" is not in this game (make it in the 2D panel and save it)") end
  return d
end
function node.dungeonMap(name) local d = dungeon(name) return d and d.map or 0 end
function node.dungeonWallTile(name) local d = dungeon(name) return d and d.wallTile or 0 end
function node.dungeonFloorTile(name) local d = dungeon(name) return d and d.floorTile or 0 end
function node.dungeonStart(name) local d = dungeon(name) return d and d.start or Vec(0, 0, 0) end
function node.dungeonExit(name) local d = dungeon(name) return d and d.exit or Vec(0, 0, 0) end
function node.dungeonEnemies(name)
  local d, list = dungeon(name), {}
  for _, p in ipairs(d and d.enemies or {}) do list[#list + 1] = p end
  return list
end
function node.dungeonCoins(name)
  local d, list = dungeon(name), {}
  for _, p in ipairs(d and d.coins or {}) do list[#list + 1] = p end
  return list
end

function node.twodCamera(pos, height) twod.camera(pos.x, pos.y, height or 12) end

-- Text on the screen (ui.*): one small document per name, made the first time.
local hud, hudColor = {}, {}
-- A handle kept in this table outlives a reload of the graph script that opened it (the document closes with the script; this
-- table is made once per game), so a handle is used only while ui.valid says it is still one of the running script's (G97).
local function alive(h) return h ~= nil and (ui.valid == nil or ui.valid(h)) end
-- The colour is red, green, blue between 0 and 1 (white by default); every line also has a dark outline all round it (font-effect: outline), so it reads
-- on a pale floor as well as a dark one (G79).
local function cssColor(c)
  if c == nil then return "white" end
  local r, g, b = c.x or 1, c.y or 1, c.z or 1
  return string.format("rgb(%d,%d,%d)", math.floor(math.max(0, math.min(1, r)) * 255 + 0.5), math.floor(math.max(0, math.min(1, g)) * 255 + 0.5), math.floor(math.max(0, math.min(1, b)) * 255 + 0.5))
end
function node.hudText(name, text, x, y, color)
  name = tostring(name)
  local h = hud[name]
  if not alive(h) then
    hudColor[name] = nil -- a new document has no colour set yet
    local rml = string.format('<rml><body><div id="t" style="position: absolute; left: %dpx; top: %dpx; font-family: Noto Sans; font-size: 26px; white-space: nowrap; font-effect: outline(2px #000000d0);"></div></body></rml>',
      math.floor(x or 20), math.floor(y or 20))
    h = ui.open(rml)
    hud[name] = h
  end
  local css = cssColor(color)
  if hudColor[name] ~= css then -- only when it changes: a score is written every frame, and a style set again makes the screen lay out again
    hudColor[name] = css
    ui.property(h, "t", "color", css)
  end
  ui.text(h, "t", text)
end
function node.hudHide(name)
  local h = hud[tostring(name)]
  if alive(h) then ui.show(h, false) end
end
function node.hudShow(name)
  local h = hud[tostring(name)]
  if alive(h) then ui.show(h, true) end
end

-- A button on the screen (ui.*, ui.onClick): one small document per name; pressing it runs the "ButtonPressed" event with its name.
local buttons = {}
function node.screenButton(name, text, x, y)
  name = tostring(name)
  local h = buttons[name]
  if not alive(h) then
    local rml = string.format('<rml><body><div id="b" style="position: absolute; left: %dpx; top: %dpx; padding: 8px 22px; color: white; background-color: #2f6fd6; border-radius: 10px; font-family: Noto Sans; font-size: 24px; white-space: nowrap; pointer-events: auto;"></div></body></rml>',
      math.floor(x or 20), math.floor(y or 80))
    h = ui.open(rml)
    buttons[name] = h
    ui.onClick(h, "b", function() hook.Run("ButtonPressed", { name = name }) end)
  end
  ui.text(h, "b", text)
  ui.show(h, true)
end
function node.screenButtonHide(name)
  local h = buttons[tostring(name)]
  if alive(h) then ui.show(h, false) end
end

-- Things for play.* in a game with no palette (ScriptPlay.cpp): a person (the mannequin) and three props made of boxes and balls.
local things, nextThing = {}, 1
local PROPS = {
  crate = { size = Vec(1, 1, 1), color = Vec(0.62, 0.42, 0.22) },
  barrel = { size = Vec(0.7, 1, 0.7), color = Vec(0.55, 0.2, 0.18) },
  ball = { ball = true, radius = 0.4, color = Vec(0.85, 0.3, 0.25) },
}
local function makeProp(def, pos)
  if def.ball then return physics.sphere { pos = pos + Vec(0, def.radius, 0), radius = def.radius, color = def.color }, def.radius end
  return physics.box { pos = pos + Vec(0, def.size.y / 2, 0), size = def.size, color = def.color }, def.size.y / 2
end
function node.thingBlocks()
  return { { id = "person", label = "Person", kind = "character" }, { id = "crate", label = "Crate", kind = "prop" },
           { id = "barrel", label = "Barrel", kind = "prop" }, { id = "ball", label = "Ball", kind = "prop" } }
end
function node.thingSpawn(block, pos, yaw)
  local thing
  if block == "person" then
    local model = node.loadModel("assets/animations/UAL1_Standard.fbx")
    local inst = node.showModel(model, pos, yaw or 0)
    if not inst then return nil end
    node.playClip(inst, "Idle_Loop", true)
    thing = { block = block, inst = inst }
  elseif PROPS[block] then
    local body, half = makeProp(PROPS[block], pos)
    thing = { block = block, body = body, half = half }
  else
    return nil
  end
  local id = nextThing
  nextThing = nextThing + 1
  things[id] = thing
  return id
end
-- A thing whose body or model the engine took back (a reload of the script that made it) is gone.
local function thingOf(id)
  local t = things[id]
  if t and ((t.inst and not modelAlive(t.inst)) or (t.body and not bodyAlive(t.body))) then
    if t.inst then forgetModel(t.inst) end
    things[id] = nil
    return nil
  end
  return t
end
function node.thingRemove(id)
  local t = thingOf(id)
  if not t then return false end
  if t.inst then models.remove(t.inst) else physics.remove(t.body) end
  things[id] = nil
  return true
end
function node.thingMoveTo(id, pos)
  local t = thingOf(id)
  if not t then return false end
  if t.inst then
    node.moveModel(t.inst, pos, nil)
  else
    physics.remove(t.body)
    t.body, t.half = makeProp(PROPS[t.block], pos)
  end
  return true
end
function node.thingPosition(id)
  local t = thingOf(id)
  if not t then return Vec(0, 0, 0) end
  if t.inst then return node.modelPosition(t.inst) end
  return physics.position(t.body) - Vec(0, t.half, 0)
end
function node.thingPush(id, v)
  local t = thingOf(id)
  if not t or t.inst then return false end
  physics.setVelocity(t.body, physics.velocity(t.body) + v)
  return true
end
function node.thingAll(block)
  local list = {}
  for id = 1, nextThing - 1 do
    local t = thingOf(id)
    if t and t.block == block then list[#list + 1] = id end
  end
  return list
end
function node.thingBlock(id) local t = thingOf(id) return t and t.block or nil end
function node.thingExists(id) return thingOf(id) ~= nil end

function node.newList() return {} end
function node.listAdd(list, item)
  list = list or {}
  list[#list + 1] = item
  return list
end
function node.listGet(list, index) return list and list[math.floor(index or 1)] end
function node.listCount(list) return list and #list or 0 end
)LUA";

} // namespace

const char* gameNodePrelude() { return kPrelude; }

std::vector<ApiFunction> gameApiFunctions() {
    using namespace api_type;
    return {
        fn("keyHeld", "Key is held down", "Keys", "Yes while this key is held down (W, A, S, D, Space, Left Shift...)", { param("key", Text, "Key", "\"W\"") },
           param("held", Bool, "Held"), true),
        fn("keyPressed", "Key was just pressed", "Keys", "Yes on the one frame a key goes down", { param("key", Text, "Key", "\"Space\"") },
           param("pressed", Bool, "Pressed"), true),
        fn("walkDirection", "Walk direction (W A S D)", "Keys",
           "Where the walking keys or the left stick point: a place with across (right is plus) and along (forward is minus), up is 0", {},
           param("direction", Vec, "Direction"), true),
        fn("actionHeld", "Action is held", "Keys", "Yes while an action of the game's controls is held (move_left, jump...)", { param("name", Text, "Action", "\"jump\"") },
           param("held", Bool, "Held"), true),
        fn("actionPressed", "Action was just pressed", "Keys", "Yes on the one frame an action goes down", { param("name", Text, "Action", "\"jump\"") },
           param("pressed", Bool, "Pressed"), true),
        fn("stick", "Stick or arrows of an action", "Keys", "Where a stick or the arrow keys of an action point: across (right is plus) and up (up is plus)",
           { param("name", Text, "Action", "\"move\"") }, param("direction", Vec, "Direction"), true),
        fn("twodBackground", "2D background colour", "2D", "Fills the screen with a colour first (for a 2D game with no 3D world); each part is between 0 and 1",
           { param("color", Vec, "Colour", "Vec(0.2, 0.3, 0.4)") }),
        fn("twodAtlas", "Load a sprite sheet", "2D", "Names a picture cut into columns and rows of cells, so cells can be drawn as sprites",
           { param("name", Text, "Name", "\"hero\""), param("image", Text, "Picture file", "\"assets/sprites/hero.png\""), param("columns", Number, "Columns", "1"),
             param("rows", Number, "Rows", "1"), param("smooth", Bool, "Smooth", "false") }, param("atlas", Text, "Sheet")),
        fn("twodSprite", "Show a sprite", "2D", "Draws one cell of a sheet at a place (across, up) with a size, and gives back the sprite to change later",
           { param("atlas", Text, "Sheet", "\"hero\""), param("frame", Number, "Cell", "0"), param("pos", Vec, "Where", "Vec(0, 0, 0)"), param("size", Vec, "Size", "Vec(1, 1, 0)"),
             param("body", Number, "Follows body", "nil") },
           param("sprite", Number, "Sprite")),
        fn("twodSpriteAt", "Move a sprite", "2D", "Puts a sprite at a place (across, up)", { param("sprite", Number, "Sprite"), param("pos", Vec, "Where") }),
        fn("twodSpriteFrame", "Change sprite cell", "2D", "Shows another cell of the sheet, turned the other way round if Mirror is yes",
           { param("sprite", Number, "Sprite"), param("frame", Number, "Cell", "0"), param("flip", Bool, "Mirror", "false") }),
        fn("twodSpriteTurn", "Turn a sprite", "2D", "Turns a sprite to this many degrees (0 is upright; a sword swung, a coin spun, a body fallen over)",
           { param("sprite", Number, "Sprite"), param("degrees", Number, "Degrees", "0") }),
        fn("isoScreen", "Isometric screen place", "2D", "Where a ground place (column, row) is drawn in an isometric view: across = column + row, up = (row - column) / 2 - Lift; give the result to Show a sprite or Move a sprite",
           { param("ground", Vec, "Ground place"), param("lift", Number, "Lift", "0") }, param("pos", Vec, "Screen place"), true),
        fn("isoAngle", "Isometric angle of a direction", "2D", "The angle, in degrees, a ground direction (column, row) has on the isometric diamond: 0 points right across the screen, 90 up; give it to Turn a sprite so an arrow or weapon points the way it moves",
           { param("direction", Vec, "Ground direction") }, param("degrees", Number, "Degrees"), true),
        fn("twodPlay", "Play sprite animation", "2D", "Shows these cells one after the other, again and again (cells written like 0 1 2 3)",
           { param("sprite", Number, "Sprite"), param("frames", Text, "Cells", "\"0 1 2 3\""), param("fps", Number, "Per second", "8") }),
        fn("twodRemove", "Remove a 2D thing", "2D", "Takes a sprite or a body away", { param("id", Number, "Sprite or body") }),
        fn("twodBody", "Make a 2D body", "2D", "A box that falls, slides along the tiles and never goes through walls; a body that is not solid only senses touching (coins, doors)",
           { param("pos", Vec, "Where", "Vec(0, 3, 0)"), param("size", Vec, "Size", "Vec(0.8, 0.9, 0)"), param("solid", Bool, "Solid", "true"), param("fixed", Bool, "Stays put", "false"),
             param("gravity", Number, "Gravity", "1") }, param("body", Number, "Body")),
        fn("twodRun", "Run with a body", "2D", "Sets how fast a body goes across, in units a second (negative is left); falling and jumping are left alone",
           { param("body", Number, "Body"), param("vx", Number, "Across", "0") }),
        fn("twodMove", "Move a body", "2D", "Sets how fast a body goes both ways: across and up (a top-down or isometric hero: give it Gravity 0 when you make it)",
           { param("body", Number, "Body"), param("vx", Number, "Across", "0"), param("vy", Number, "Up", "0") }),
        fn("dungeonMap", "Map of a dungeon", "2D", "The tile map of a dungeon made in the 2D panel: give it to Tile of a map", { param("name", Text, "Dungeon", "\"dungeon\"") }, param("map", Number, "Map"), true),
        fn("dungeonWallTile", "Wall tile of a dungeon", "2D", "The tile number the dungeon uses for its walls (what Tile of a map says where there is a wall)", { param("name", Text, "Dungeon", "\"dungeon\"") }, param("tile", Number, "Wall tile"), true),
        fn("dungeonFloorTile", "Floor tile of a dungeon", "2D", "The tile number the dungeon uses for its floor", { param("name", Text, "Dungeon", "\"dungeon\"") }, param("tile", Number, "Floor tile"), true),
        fn("twodJump", "Jump with a body", "2D", "Throws a body upwards when it stands on the ground; does nothing in the air", { param("body", Number, "Body"), param("speed", Number, "Speed", "8") }),
        fn("twodVelocity", "Speed of a body", "2D", "How fast a body goes now: across and up", { param("body", Number, "Body") }, param("speed", Vec, "Speed"), true),
        fn("twodBodyPosition", "Where is the body", "2D", "Where a body stands now (across, up)", { param("body", Number, "Body") }, param("pos", Vec, "Where"), true),
        fn("twodMoveBody", "Put a body at", "2D", "Puts a body at a place (across, up)", { param("body", Number, "Body"), param("pos", Vec, "Where") }),
        fn("twodOnGround", "Body is on the ground", "2D", "Yes while a body stands on the ground", { param("body", Number, "Body") }, param("ground", Bool, "On ground"), true),
        fn("twodTouching", "Two bodies touch", "2D", "Yes when a body that is not solid (a coin) overlaps another body this step", { param("a", Number, "First body"), param("b", Number, "Second body") },
           param("touching", Bool, "Touching"), true),
        fn("twodTileMap", "Paint a tile map", "2D", "Makes a level from rows of text: one character is one tile of a sheet (the Legend lists the characters, the first is cell 0), a dot is empty, rows are told apart by | and the top row comes first; tiles are solid, bodies stand on them",
           { param("atlas", Text, "Sheet", "\"tiles\""), param("rows", Text, "Rows", "\"....|....|####\""), param("legend", Text, "Legend", "\"#\""), param("size", Number, "Tile size", "1"),
             param("origin", Vec, "Bottom left at", "Vec(0, 0, 0)") }, param("map", Number, "Tile map")),
        fn("twodLoadTiled", "Load a Tiled level", "2D", "Loads a level made in the Tiled editor (a .tmx or .tmj file in the game's folder) with its layers and walls; a problem is written to the log",
           { param("file", Text, "File", "\"levels/level1.tmx\""), param("size", Number, "Tile size", "1"), param("origin", Vec, "Bottom left at", "Vec(0, 0, 0)") }),
        fn("twodTile", "Tile of a map", "2D", "Which tile is at this column and row of a map (0 is empty); the first column and row are 0",
           { param("map", Number, "Tile map"), param("x", Number, "Column", "0"), param("y", Number, "Row", "0") }, param("tile", Number, "Tile"), true),
        fn("twodSetTile", "Change a tile", "2D", "Puts another tile at this column and row of a map (0 empties it: a block broken, a coin taken)",
           { param("map", Number, "Tile map"), param("x", Number, "Column", "0"), param("y", Number, "Row", "0"), param("tile", Number, "Tile", "0") }),
        fn("dungeonStart", "Where the dungeon starts", "2D", "The start place of a dungeon made in the 2D panel (across, up)", { param("name", Text, "Dungeon", "\"dungeon\"") },
           param("pos", Vec, "Where"), true),
        fn("dungeonExit", "Where the dungeon ends", "2D", "The exit place of a dungeon made in the 2D panel (across, up)", { param("name", Text, "Dungeon", "\"dungeon\"") },
           param("pos", Vec, "Where"), true),
        fn("dungeonEnemies", "Enemy places of a dungeon", "2D", "A list of the places where a dungeon made in the 2D panel has enemies (use For each)",
           { param("name", Text, "Dungeon", "\"dungeon\"") }, param("places", "list", "Places"), true),
        fn("dungeonCoins", "Coin places of a dungeon", "2D", "A list of the places where a dungeon made in the 2D panel has coins (use For each)",
           { param("name", Text, "Dungeon", "\"dungeon\"") }, param("places", "list", "Places"), true),
        fn("twodCamera", "2D camera looks at", "2D", "Points the 2D view at a place (across, up), showing this many units from top to bottom",
           { param("pos", Vec, "At", "Vec(0, 5, 0)"), param("height", Number, "Height", "12") }),
        fn("hudText", "Show text on screen", "Screen", "Shows a line of text in the screen's corner with a dark edge, so it reads on any floor; the same Name changes the same line (a score); Colour is red, green, blue between 0 and 1",
           { param("name", Text, "Name", "\"score\""), param("text", "any", "Text", "\"Score 0\""), param("x", Number, "Left (pixels)", "20"), param("y", Number, "Top (pixels)", "20"),
             param("color", Vec, "Colour", "Vec(1, 1, 1)") }),
        fn("screenButton", "Show a button", "Screen", "Shows a button on the screen; the same Name changes the same button. Pressing it starts When a button is pressed, with this Name",
           { param("name", Text, "Name", "\"play\""), param("text", "any", "Words", "\"Play\""), param("x", Number, "Left (pixels)", "20"), param("y", Number, "Top (pixels)", "80") }),
        fn("screenButtonHide", "Hide a button", "Screen", "Takes the button with this name off the screen (Show a button brings it back)", { param("name", Text, "Name", "\"play\"") }),
        fn("hudHide", "Hide text", "Screen", "Hides the line of text with this name", { param("name", Text, "Name", "\"score\"") }),
        fn("hudShow", "Show text again", "Screen", "Shows a hidden line of text again", { param("name", Text, "Name", "\"score\"") }),
        fn("partX", "Across of a place", "Values", "The across number of a place", { param("v", Vec, "Place") }, param("x", Number, "Across"), true),
        fn("partY", "Up of a place", "Values", "The up number of a place", { param("v", Vec, "Place") }, param("y", Number, "Up"), true),
        fn("partZ", "Along of a place", "Values", "The along number of a place", { param("v", Vec, "Place") }, param("z", Number, "Along"), true),
        fn("length", "Length of a place", "Values", "How long a place's arrow is (0 when it points nowhere)", { param("v", Vec, "Place") },
           param("length", Number, "Length"), true),
        fn("heading", "Turn towards", "Values", "The turn in degrees that faces a direction (0 faces along, 90 faces across)", { param("v", Vec, "Direction") },
           param("degrees", Number, "Degrees"), true),
        fn("makeBox", "Make a box", "Make", "Makes a solid box in the world; give it a place, a size and a colour (each between 0 and 1)",
           { param("pos", Vec, "Where", "Vec(0, 0, 0)"), param("size", Vec, "Size", "Vec(1, 1, 1)"), param("color", Vec, "Colour", "Vec(0.6, 0.6, 0.6)"),
             param("fixed", Bool, "Stays put", "true") },
           param("body", "body", "Box")),
        fn("makeBall", "Make a ball", "Make", "Makes a ball in the world; give it a place, a radius in metres and a colour",
           { param("pos", Vec, "Where", "Vec(0, 1, 0)"), param("radius", Number, "Radius", "0.5"), param("color", Vec, "Colour", "Vec(0.8, 0.3, 0.3)"),
             param("fixed", Bool, "Stays put", "false") },
           param("body", "body", "Ball")),
        fn("removeBody", "Remove a box or ball", "Make", "Takes a box or ball you made out of the world", { param("body", "body", "Box or ball") }),
        fn("bodyPosition", "Where is the box or ball", "Make", "Where the middle of a box or ball is now", { param("body", "body", "Box or ball") }, param("pos", Vec, "Where"), true),
        fn("makePlane", "Make a flat floor", "Make", "Makes a flat floor that stays put: its top is at the height of Where, Size gives the across and the along (the up is ignored)",
           { param("pos", Vec, "Where", "Vec(0, 0, 0)"), param("size", Vec, "Size", "Vec(10, 0, 10)"), param("color", Vec, "Colour", "Vec(0.4, 0.5, 0.4)") }, param("body", "body", "Floor")),
        fn("colourBody", "Colour a box or ball", "Make", "Changes the colour of a box or ball you made (red, green, blue, each between 0 and 1)",
           { param("body", "body", "Box or ball"), param("color", Vec, "Colour", "Vec(0.9, 0.2, 0.2)") }),
        fn("resizeBody", "Resize a box", "Make", "Makes a box you made this wide, high and deep (metres); for a ball use Resize a ball",
           { param("body", "body", "Box"), param("size", Vec, "Size", "Vec(2, 2, 2)") }),
        fn("resizeBall", "Resize a ball", "Make", "Makes a ball you made this big: the radius is the distance from its middle to its edge (metres)",
           { param("body", "body", "Ball"), param("radius", Number, "Radius", "1") }),
        fn("nameBody", "Give a box or ball a name", "Make", "Remembers a box or ball under a name, so a later chain can find it again with Box or ball named",
           { param("body", "body", "Box or ball"), param("name", Text, "Name", "\"door\"") }),
        fn("bodyNamed", "Box or ball named", "Make", "The box or ball that was given this name (nothing if there is none)",
           { param("name", Text, "Name", "\"door\"") }, param("body", "body", "Box or ball"), true),
        fn("putBody", "Put a box or ball at", "Make", "Puts a box or ball you made at a place, standing still there (a box that stays put is moved too)",
           { param("body", "body", "Box or ball"), param("pos", Vec, "Where", "Vec(0, 1, 0)") }),
        fn("setBodySpeed", "Set box or ball speed", "Make", "Sets how fast and which way a box or ball you made moves, in metres a second (a ball that is not fixed)",
           { param("body", "body", "Box or ball"), param("v", Vec, "Speed", "Vec(0, 3, 0)") }),
        fn("makeWalker", "Make a walker", "Make", "Makes a character that walks on the level (it draws nothing; show a model on it)", { param("pos", Vec, "Where", "Vec(0, 0.1, 0)") }, param("walker", Number, "Walker")),
        fn("walkWalker", "Walk a walker", "Make", "Sets which way and how fast a walker goes (metres a second) until you say otherwise; the height of the way is ignored",
           { param("walker", Number, "Walker"), param("direction", Vec, "Which way", "Vec(0, 0, -1)"), param("speed", Number, "Speed", "3"), param("jump", Bool, "Jump", "false") }),
        fn("walkerPosition", "Where is the walker", "Make", "Where the walker's feet are now", { param("walker", Number, "Walker") }, param("pos", Vec, "Where"), true),
        fn("walkerOnGround", "Walker is on the ground", "Make", "Yes while the walker stands on something", { param("walker", Number, "Walker") }, param("onGround", Bool, "On the ground"), true),
        fn("removeWalker", "Remove a walker", "Make", "Takes a walker out of the world", { param("walker", Number, "Walker") }),
        fn("makeFighter", "Make a fighter", "Fight", "Makes a person who can fight, with a sword and shield; Side 0 is yours, Side 1 the enemies (they fight each other)",
           { param("pos", Vec, "Where", "Vec(0, 0, 0)"), param("side", Number, "Side", "1") }, param("fighter", Number, "Fighter")),
        fn("giveEnemyMind", "Give a fighter an enemy mind", "Fight", "The fighter then decides by itself (see Enemy thinks): Aggression 0 to 1 is how soon and how hard it strikes, Reaction is the seconds it needs to see a swing coming, Accuracy 0 to 1 how often it guards the right side",
           { param("fighter", Number, "Fighter"), param("aggression", Number, "Aggression", "0.5"), param("reaction", Number, "Reaction", "0.35"), param("accuracy", Number, "Accuracy", "0.7") }),
        fn("enemyThinks", "Enemy thinks", "Fight", "Lets a fighter with an enemy mind watch the nearest enemy, walk, circle, strike, guard or run, for this one frame; gives back what it is doing (patrol, approach, circle, attack, guard, flee ...). Put it in Every frame with Seconds",
           { param("fighter", Number, "Fighter"), param("seconds", Number, "Seconds", "0.016") }, param("doing", Text, "Doing")),
        fn("fighterAttacks", "Fighter swings", "Fight", "Starts a swing, as when you press the attack button", { param("fighter", Number, "Fighter") }),
        fn("runFight", "Run the fight", "Fight", "Moves every fight forward by one frame (swings, hits, guards). Put it once in Every frame, after the fighters' own nodes", { param("seconds", Number, "Seconds", "0.016") }),
        fn("fighterPosition", "Where is the fighter", "Fight", "Where the fighter's feet are now", { param("fighter", Number, "Fighter") }, param("pos", Vec, "Where"), true),
        fn("fighterHealth", "Fighter's health", "Fight", "How much health is left (100 at the start)", { param("fighter", Number, "Fighter") }, param("health", Number, "Health"), true),
        fn("loadModel", "Load a model", "Models", "Reads a model file (a path in the game or an asset name) so it can be shown; makes nothing appear yet",
           { param("file", Text, "File", "\"assets/animations/UAL1_Standard.fbx\"") }, param("model", "model", "Model")),
        fn("showModel", "Show a model", "Models", "Puts one copy of a loaded model in the world at a place, turned by Turn degrees",
           { param("model", "model", "Model"), param("pos", Vec, "Where", "Vec(0, 0, 0)"), param("yaw", Number, "Turn", "0") },
           param("instance", "instance", "Copy")),
        fn("playClip", "Play animation", "Models", "Plays an animation of the model by its short name (Idle_Loop, Walk_Loop); asking again for the one already playing does nothing",
           { param("instance", "instance", "Copy"), param("clip", Text, "Animation", "\"Idle_Loop\""), param("loop", Bool, "Again and again", "true") }),
        fn("modelPosition", "Where is the model", "Models", "Where a shown model stands now", { param("instance", "instance", "Copy") },
           param("pos", Vec, "Where"), true),
        fn("walkModel", "Walk a model on the ground", "Models",
           "A character controller made of rays: the model stands on the floor, is stopped by walls, slides along them and climbs steps up to half a metre; give it a direction (Walk direction), a speed in metres a second and Seconds",
           { param("instance", "instance", "Copy"), param("dir", Vec, "Direction"), param("speed", Number, "Speed", "3"), param("dt", Number, "Seconds", "0.016") }),
        fn("moveModel", "Move a model", "Models", "Puts a shown model at a place and turns it to face a direction (a zero direction keeps the way it faces)",
           { param("instance", "instance", "Copy"), param("pos", Vec, "Where"), param("facing", Vec, "Facing", "Vec(0, 0, 0)") }),
        fn("cameraLook", "Camera looks from", "Camera", "Holds the camera at a place looking at another place until Camera back to the player",
           { param("pos", Vec, "From", "Vec(0, 3, 6)"), param("look", Vec, "At", "Vec(0, 1, 0)") }),
        fn("cameraBehind", "Camera follows", "Camera", "Holds the camera behind a shown model, this many metres back and up, looking at it",
           { param("instance", "instance", "Copy"), param("distance", Number, "Back", "4"), param("height", Number, "Up", "2") }),
        fn("cameraRelease", "Camera back to the player", "Camera", "Lets the game's own camera take over again", {}),
        fn("newList", "A new empty list", "Lists", "An empty list to add things to", {}, param("list", "list", "List"), true),
        fn("listAdd", "Add to a list", "Lists", "Puts an item at the end of a list", { param("list", "list", "List"), param("item", "any", "Item") },
           param("list", "list", "List")),
        fn("listGet", "Item of a list", "Lists", "The item at this place in the list (the first is 1)", { param("list", "list", "List"), param("index", Number, "Number", "1") },
           param("item", "any", "Item"), true),
        fn("listCount", "How many in a list", "Lists", "How many items a list has", { param("list", "list", "List") }, param("count", Number, "Count"), true),
        fn("switchScene", "Switch scene", "Scenes",
           "Goes to another of the game's scenes (made with File > Save Scene As): this scene's things go, that one's come, and the player "
           "moves to its start. The scripts keep running.",
           { param("name", Text, "Scene", "\"level_2\"") }),
        fn("currentScene", "Which scene", "Scenes", "The name of the scene the game is in now (\"\" when it has none)", {}, param("name", Text, "Scene"), true),
    };
}

std::vector<ApiEvent> gameApiEvents() {
    using namespace api_type;
    ApiEvent think;
    think.name = "Think";
    think.label = "Every frame";
    think.doc = "Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took";
    think.fields = { param("dt", Number, "Seconds") };
    ApiEvent pressed;
    pressed.name = "ButtonPressed";
    pressed.label = "When a button is pressed";
    pressed.doc = "Someone clicked or tapped a button made with Show a button; Name says which one (compare it with Is the same)";
    pressed.fields = { param("name", Text, "Name") };
    ApiEvent changed;
    changed.name = "SceneChanged";
    changed.label = "When a scene opens";
    changed.doc = "Another scene was opened (Switch scene, or the game starting in one); Scene is its name, Start where the player starts";
    changed.fields = { param("name", Text, "Scene"), param("spawn", Vec, "Start"), param("yaw", Number, "Turn") };
    return { think, pressed, changed };
}

} // namespace khy
