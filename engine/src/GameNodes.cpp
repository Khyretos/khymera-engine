#include "kke/GameNodes.h"

#include <utility>

namespace kke {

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
-- The helpers behind the game nodes (kke/GameNodes.h, docs/NODES.md). Plain Lua over the real bindings.
node = {}
local keyActions, modelOf, frontOf, faceOf, playing, clipNames = {}, {}, {}, {}, {}, {}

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
        fn("loadModel", "Load a model", "Models", "Reads a model file (a path in the game or an asset name) so it can be shown; makes nothing appear yet",
           { param("file", Text, "File", "\"assets/animations/UAL1_Standard.fbx\"") }, param("model", "model", "Model")),
        fn("showModel", "Show a model", "Models", "Puts one copy of a loaded model in the world at a place, turned by Turn degrees",
           { param("model", "model", "Model"), param("pos", Vec, "Where", "Vec(0, 0, 0)"), param("yaw", Number, "Turn", "0") },
           param("instance", "instance", "Copy")),
        fn("playClip", "Play animation", "Models", "Plays an animation of the model by its short name (Idle_Loop, Walk_Loop); asking again for the one already playing does nothing",
           { param("instance", "instance", "Copy"), param("clip", Text, "Animation", "\"Idle_Loop\""), param("loop", Bool, "Again and again", "true") }),
        fn("modelPosition", "Where is the model", "Models", "Where a shown model stands now", { param("instance", "instance", "Copy") },
           param("pos", Vec, "Where"), true),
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
    };
}

std::vector<ApiEvent> gameApiEvents() {
    using namespace api_type;
    ApiEvent think;
    think.name = "Think";
    think.label = "Every frame";
    think.doc = "Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took";
    think.fields = { param("dt", Number, "Seconds") };
    return { think };
}

} // namespace kke
