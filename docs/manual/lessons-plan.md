# The lessons plan: make your first game

**[theory]** This is a plan, not a set of lessons. Nothing here has been clicked yet; every step becomes **[proven]** only after
a mouse-driven run followed it and its pictures were looked at (see [proof tags](../lessons/feel/proof-tags.md)).
Written 2026-11-24 from Kees's plan; the editor pieces it needs are listed at the end with who owns them.

The person these are for gets lost easily. So: one click or one line per step, plain words, a picture per step, no terminal,
and every line of code explained in a short sentence next to it. Every lesson starts from a **Blank** project, uses only the
editor, and ends as a **base kit** anyone can start from again (New project > the kit, or File > Import Starter Kit).

## Series 1: make your first game by coding (Lua)

| # | Lesson | Starts from | You make | Ends as | Deliberate error |
|---|---|---|---|---|---|
| 1 | The 3D base game | Blank | a plane, stairs built from boxes, the mannequin from the Universal animation library, a script that moves it | **3D base** kit | a misspelled function name: read the message in Problems, find the line, fix it |
| 2 | 2D top-down | Blank | Kenney tiles as a tile picture, a tilemap with walls (solid) and floor, the character, a movement script | **2D top-down** kit | a wall tile that is not marked solid: the character walks through; find the Solid box |
| 3 | 2D isometric | Blank | the same game on a diamond grid: a hidden top-down grid that collides, a picture drawn on top | **2D isometric** kit | a sprite put at the grid position instead of `twod.isoScreen`: it floats away from where it collides |
| 4 | 2D side-scroller | Blank | rooms side by side, gravity, a jump | **2D side-scroller** kit | gravity forgotten: the character floats; find where gravity is set |
| 5 | The dungeon game | the three kits | one game in three views (`twod.dungeon`): 5 coins, 2 enemies per room, sword, bow, jump on an enemy (side-scroller), exit with **E** | **Scribble Dungeon** | a coin counted twice: use Output to see the count |
| 6 | Send it to a friend | any finished game | an export folder with its pictures and sounds inside | a folder to send | the export refuses a paid pack: read why |

The "send to a friend" lesson ([lesson-3-send-to-a-friend.md](lesson-3-send-to-a-friend.md) today) stays last. Lessons 0 and 1
as written ([lesson-0](lesson-0-open-the-editor.md), [lesson-1](lesson-1-first-game.md)) become the first two pages of the
series: "look around" and "make a new project".

### Lesson 1 in steps (3D base): the full page is [lesson-1-3d-base.md](lesson-1-3d-base.md)

1. **New project > Blank.** The editor opens with an empty scene: nothing in the Scene list but the sun and the camera. (Editor
   thread: Blank must load no 3D world, no character, no animation library.)
2. **Make a plane:** a box, made flat and wide (name it Floor). Explain: a *box* is the one shape; making it flat makes a floor.
3. **Stairs from boxes:** four boxes, each higher and further along. Explain: stairs are steps; each is a box a little higher.
4. **Drag in the mannequin** from the Assets view (the Universal animation library's character). Explain: the mannequin is
   the character; its animations make it walk.
5. **Make a script:** New script, called `walk.lua`, attached to the mannequin. Explain: a script is a text file the game
   reads; attached to the mannequin it belongs to it.
6. **Write the movement** line by line, each with its sentence (the calls come from `docs/SCRIPTING.md` and a cookbook recipe;
   the first run of this lesson checks that each exists, and any that does not is logged as a gap, never invented).
7. **Make the mistake on purpose** (a misspelled call). Press **Play**: the Problems tab shows the message with the file and the
   line. Click it, fix the spelling, save: the game updates while it runs.
8. **Save as base kit:** File > Export as starter kit (or the kit button), so the next lesson can start from it.


### Lesson 1: the movement script [theory]

Every call below is in the Lua API pages (`docs/api/lua/*.yaml`); nothing is invented. What is **missing** is a real character
controller in Lua: `kke::Locomotion` and the Player module (walk, vault, climb, step up stairs, a grounded flag) are C++ only
(`docs/tutorials/01-walk-around.md`), so the script steers an invisible ball instead (gap G18). Each line gets the sentence after `--`
in the lesson (here the first one or two are shown; the lesson explains all).

```lua
-- walk.lua: a ball you steer, the mannequin riding on it
input.define("jump", "Jump", "Space", "a")       -- name an action "jump": the Space key or the A button

local model = models.load("assets/animations/UAL1_Standard.fbx")   -- load the mannequin and its animations
local clips = {}                                                    -- short clip name -> full name
for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
local man = models.spawn(model, { pos = Vec(0, 0, 0) })             -- put one mannequin in the world

local radius = 0.4
local ball = physics.sphere{ pos = Vec(0, 1, 0), radius = radius, friction = 0.9, visible = false }  -- an invisible ball: this is what collides
local playing, yaw = nil, 0

hook.Add("Tick", "walk", function(dt)                       -- run this every simulation step
  local x, y = input.axis("move")                           -- stick or WASD: x right, y forward
  local v = physics.velocity(ball)
  physics.setVelocity(ball, Vec(x * 4, v.y, -y * 4))        -- go that way at 4 m/s, keep the falling speed
  local p = physics.position(ball)
  local onGround = physics.raycast(p, Vec(0, -1, 0), radius + 0.1) ~= nil
  if onGround and input.pressed("jump") then
    physics.setVelocity(ball, Vec(x * 4, 5, -y * 4))        -- jump: up at 5 m/s
  end
  local moving = x * x + y * y > 0.01
  if moving then yaw = -math.deg(math.atan(x, y)) end       -- turn to face where we go (yaw 0 faces -Z)
  models.move(man, p - Vec(0, radius, 0), yaw)              -- the mannequin stands on the ball's bottom
  local clip = moving and "Walk_Loop" or "Idle_Loop"        -- walk while moving, stand still otherwise
  if clip ~= playing and clips[clip] then models.play(man, clips[clip]); playing = clip end
  camera.hold(p + Vec(0, 3, 5), p + Vec(0, 1, 0))           -- the camera stays behind and above
end)
```

Calls checked in the API pages: `input.define`, `input.axis`, `input.pressed`, `models.load`, `models.clips`, `models.spawn`,
`models.move`, `models.play`, `physics.sphere`, `physics.velocity`, `physics.setVelocity`, `physics.position`, `physics.raycast`,
`camera.hold`, `hook.Add("Tick", ...)`. To check on the first run: that `Idle_Loop` is a clip of the mannequin (the cookbook uses
`Walk_Loop`), that a ball climbs boxes 0.2 m high, and that `camera.hold` works while the editor is open.
**The deliberate error:** change `physics.setVelocity` to `physics.setVelocty`. Play: the Problems tab names the missing call and the
line; click it, fix the letter, save, and the game reloads while it runs.

### Lessons 2 to 4 in steps (2D)

Each follows this order; the first three steps are built and clicked in the 2D panel today ([lesson 2](lesson-2-kenney-game.md)):

1. **New project > Blank.** 2. **Import** the Kenney Scribble files (Assets > Import). 3. **Tile picture:** pick the sheet, 64 pixels.
4. **New tilemap** (or **Make dungeon** with the view set to top-down, isometric or side-scroller). 5. **Paint** tiles; mark which
are **Solid**. 6. **Add the character** (a Kenney character picture as a sprite). 7. **Movement script**, line by line explained.
8. **Side-scroller only:** gravity and a jump (what each number does). 9. **Deliberate error**, read it, fix it. 10. **Save as base kit.**


### Lessons 2 to 4: the movement scripts [theory]

2D has what 3D lacks: `twod.body` is a character controller (a box that slides along tiles, never through walls, with `gravity`,
`twod.state(body).ground`, `twod.velocity`), and `twod.sprite{body = ...}` makes a picture follow it. All calls are in
`docs/api/lua/twod.yaml`. A character picture (one 64 by 64 file) is added with **Tile picture** and **Tile size 64**: a picture the
size of one tile is a tile picture of one tile. To check on the first run: that `twod.velocity(body)` returns both speeds.

```lua
-- Top-down: no gravity, steer both ways
local d = assert(twod.dungeon("dungeon"))                       -- the dungeon made in the 2D panel: start, exit, rooms...
local hero = twod.body{ pos = d.start, size = Vec(0.8, 0.8), gravity = 0 }   -- a box that cannot walk through walls; seen from above, nothing falls
twod.sprite{ atlas = "hero", frame = 0, pos = d.start, size = Vec(1, 1), body = hero }   -- its picture rides on the box
hook.Add("Tick", "move", function()
  local x, y = input.axis("move")                               -- WASD or stick
  twod.velocity(hero, x * 5, y * 5)                             -- 5 tiles a second that way
end)

-- Side-scroller: gravity pulls, jump pushes up
hook.Add("Tick", "move", function()
  local x = input.axis("move")
  local _, vy = twod.velocity(hero)                             -- keep the falling speed
  if input.pressed("jump") and twod.state(hero).ground then vy = 11 end   -- only from the ground: up at 11 tiles a second
  twod.velocity(hero, x * 5, vy)
end)
```

Isometric: bodies move on the hidden top-down grid exactly as top-down, and the picture goes where `twod.isoScreen("dungeon", pos)`
says each frame. The deliberate errors are in the table above (a wall tile not marked Solid, a sprite put at the grid position, gravity
left out).

## Series 2: the same games with the node editor [plan only]

The node editor (the Graph view) draws logic as boxes and generates the Lua. The same six lessons are repeated with nodes:
each lesson shows the nodes, then the Lua they generate beside them, so a learner sees both. Only the outline is decided:
lesson order and kits are the same as Series 1, a lesson ends when the generated Lua matches Series 1's, and the deliberate
error is a wire joined to the wrong box. Nothing about it is built yet.

## Kenney's art ships with the engine

Kenney Scribble is CC0 (public domain), so the engine may carry it. What that takes: a folder under the repository that git does
not ignore (today `assets/sprites/` is ignored and a project's `assets/` too), each pack's `License.txt` beside its files, a row in
[DEPENDENCIES.md](../DEPENDENCIES.md) (done: "Kenney Scribble packs"), a credit line in the game's README and in the About
page, and `python3 tools/ci/check_credits.py` and `check_licences.py` green. The base kits carry the pieces they use.

## What the editor must give (and who builds it)

| Need | Status | Owner |
|---|---|---|
| New project > Blank / 3D base / 2D base, File > Import Starter Kit (no 3D loads in Blank) | being built | editor thread (G16) |
| Build button; no terminal to open a new project (G9) | being built | editor thread |
| Add a box and make it a floor and steps from the menus, without Lua | to check | editor thread / me |
| Assign a script to an object from the editor | to check | editor thread |
| A Lua template and Code tab editing that reloads while playing | exists (Code tab, live reload) | |
| Which Lua calls move a character: 3D answered above (an invisible ball plus input, physics and models calls); 2D below | done for 3D | me |
| A real Lua character controller (capsule that cannot tip, step up stairs, grounded flag, jump): G18 | missing: `kke::Locomotion` is C++ only | engine owner |
| 2D panel: Tile picture, New tilemap, Dungeon with three views, isometric collision grid | built, being re-photographed | me (this branch) |
| An AI pointer that shows where to click (G7) | being built | editor thread |
