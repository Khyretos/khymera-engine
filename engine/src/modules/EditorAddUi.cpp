// Adding things and components (Kees 2026-11-25: "how do you make a cube or a sphere and add physics and collisions?
// Is it only through code?"; docs/EDITOR.md "Adding things" and "Components").
//
// "+ Add" (the scene tree's + button, right-click > Add, or a drag from the menu into the scene view) makes a cube,
// sphere, capsule, plane, cylinder, light, camera or empty. Each one is a prefab of its own in the project:
// prefabs/cube.prefab.json says what it is (its id, its shape and size, its collider, layers and role), and the
// mesh is assets/shapes/cube.obj, which the engine's C++ (engine/src/ShapeMesh.cpp) writes from that size. Both show
// in the Project panel; "Open source" opens the prefab's file in the Code view and the C++ beside it, read only.
//
// "+ Add component" in the Inspector gives a copy a rigid body (static, dynamic or kinematic, with its mass), a
// collision shape (box, sphere, capsule or the mesh; fitted to the model or set by hand; drawn as a wireframe), a
// trigger area, a script, a breakable count or a sound. Components are the prefab's, so every copy has them; each
// change is saved to the file at once and is one undo step.
//
// Learned from (ideas only, no code copied): Godot's Add Child Node
// (https://docs.godotengine.org/en/stable/getting_started/step_by_step/nodes_and_scenes.html): a new node made under
// the picked one.
#include "khy/RuntimeFolder.h"
#include "khy/Layers.h"
#include "khy/Isolation.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/EditorModule.h"
#include "khy/UpscalerPlugins.h"

#include "khy/Application.h"
#include "khy/AssetIds.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/GameManifest.h"
#include "khy/RuntimeFolder.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ScriptBreakables.h"
#include "khy/ShapeMesh.h"
#include "khy/UiProbe.h"
#include "khy/Uuid.h"
#include "khy/VehicleModel.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/modules/ScriptModule.h"

#include "EditorWindows.h"
#include "khy/EditorView.h"

#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <map>
#include <string>
#include <vector>

namespace khy {

std::string docsRepoFile(const std::string& rel); // EditorDocsUi.cpp: a repository file this install has, or ""
using Kind = EditorModule::Item::Kind;

namespace {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;
constexpr const char* kAssetPayload = "KHY_ASSET"; // the same as the Assets view's drags (EditorBuilderUi.cpp)

// G90: the sound files in the project (assets/, any depth), relative to it, sorted: what the Sound component can play
// without a sound library. Read again for another project, when the editor wrote files (serial) or when asked.
const std::vector<std::string>& projectSounds(const std::string& project, uint32_t serial, bool again) {
    static std::string folder;
    static uint32_t seen = ~0u;
    static std::vector<std::string> files;
    if (!again && folder == project && seen == serial) return files;
    folder = project;
    seen = serial;
    files.clear();
    std::error_code ec;
    const fs::path assets = fs::path(project) / "assets";
    if (project.empty() || !fs::is_directory(assets, ec)) return files;
    for (fs::recursive_directory_iterator it(assets, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        std::string ext = it->path().extension().string();
        for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (it->is_regular_file(ec) && (ext == ".wav" || ext == ".ogg" || ext == ".opus" || ext == ".mp3" || ext == ".flac"))
            files.push_back(it->path().lexically_relative(project).generic_string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

// What "+ Add" offers, in menu order: its name in the menu, what the drag carries, its icon and what it is.
struct AddEntry {
    const char* label;
    const char* what; // "cube" ... ; "" for a separator
    ui::Icon icon;
    const char* why;
};
const AddEntry kAddEntries[] = {
    { "Cube", "cube", tb::Cube, "A 1 m box with a collider: a crate, a wall, a step. Its prefab is prefabs/cube.prefab.json." },
    { "Sphere", "sphere", tb::Sphere, "A 1 m ball with a collider: a ball, a boulder, a planet." },
    { "Capsule", "capsule", tb::Capsule, "A 2 m tall capsule with a collider: a stand-in for a person." },
    { "Plane", "plane", tb::Square, "A flat 10 x 10 m floor with a collider, so things can stand and fall on it." },
    { "Cylinder", "cylinder", tb::Cylinder, "A 1 m round post with a collider: a pillar, a barrel, a tower." },
    { "Triangle", "triangle", tb::Triangle, "A triangle seen from the front, 1 m deep, with a collider that fits it: a ramp, a roof, a tent." },
    { "", "", tb::Cube, "" },
    { "Light", "light", tb::Bulb, "A point light 2 m up. Its marker shows in the editor only; the game sees the light." },
    { "Camera", "camera", tb::Camera, "A place to look from, 1.6 m up, facing +z. A script reads it with prefab.point(copy, \"view\")." },
    { "Empty", "empty", tb::Point, "An invisible point (a marker in the editor only): to mark a spot, or to hang parts on." },
    { "Group", "group", tb::FolderPlus, "A new group in the scene tree: the picked model goes into it (or a new Empty does)." },
    { "", "", tb::Cube, "" },
    { "Model...", "model", tb::Package, "A model file: opens the Assets view, where you drag one into the scene." },
    { "Viewport", "viewport", tb::LayoutColumns, "Three more views of the scene beside this one (top, front, side): Scene > Blueprint." },
};

bool isShape(const std::string& what) {
    shapes::Kind k;
    return shapes::fromName(what, k) && k != shapes::Kind::Marker;
}

// The prefab's file and what it holds, before and after one change: one undo step, saved at once.
struct PendingComponentEdit {
    bool active = false;
    prefab::Prefab before;
    std::string what;
};
PendingComponentEdit g_compEdit;
// Each prefab as last saved: the "before" of the next edit's undo step. Taken from the file's state, not from the
// frame the edit was first seen (b56 sweep: after a typed Size, Ctrl+Z left the size, as the step's "before" already
// held the typed number, and the next Ctrl+Z took the Cube away).
std::map<std::string, prefab::Prefab> g_saved;
const prefab::Prefab& savedOf(const prefab::Prefab& now) { return g_saved.try_emplace(now.name, now).first->second; }

} // namespace

// ---------------------------------------------------------------- + Add

std::string EditorModule::makeAddPrefab(const std::string& what, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string folder = scripts ? scripts->projectFolder() : std::string();
    if (!scripts || folder.empty()) {
        if (why) *why = "open a project first (File > Open Project): the new thing is kept in its folder";
        return {};
    }
    prefab::Library& lib = scripts->prefabs();
    lib.refresh();
    std::error_code ec;
    std::string name = what;
    for (int n = 2; lib.get(name) || fs::exists(lib.fileOf(name), ec); ++n) name = what + std::to_string(n);
    prefab::Prefab p;
    p.name = name;
    shapes::Kind kind = shapes::Kind::Marker;
    if (isShape(what) && !shapes::fromName(what, kind)) kind = shapes::Kind::Marker;
    p.shape.kind = shapes::name(kind);
    p.shape.size = shapes::defaultSize(kind);
    p.model = "assets/shapes/" + (kind == shapes::Kind::Marker ? std::string("marker") : name) + ".obj";
    if (kind != shapes::Kind::Marker) {
        p.collider.on = true; // a shape is solid from the start, as in other editors; + Add component > Rigid body makes it fall
        // The collider's shape follows the mesh (G50: a sphere got a box, so a ball would not roll); it fits the model's size.
        if (kind == shapes::Kind::Sphere) p.collider.shape = prefab::ColliderShape::Sphere;
        else if (kind == shapes::Kind::Capsule) p.collider.shape = prefab::ColliderShape::Capsule;
        else if (kind == shapes::Kind::Triangle) p.collider.shape = prefab::ColliderShape::Mesh; // its slopes, not the box round it
        else p.collider.shape = prefab::ColliderShape::Box;
        p.collider.halfSize = glm::max(p.shape.size * 0.5f, glm::vec3(0.005f));
        p.collider.radius = std::max(p.collider.halfSize.x, p.collider.halfSize.z);
        p.collider.halfHeight = std::max(0.0f, p.collider.halfSize.y - p.collider.radius);
        p.collider.center = glm::vec3(0.0f, p.collider.halfSize.y, 0.0f);
        p.about = std::string("A ") + what + " made with + Add. Its mesh (" + p.model + ") is made by the engine from \"shape\"; "
                  "the collider follows it. + Add component in the Inspector gives it a rigid body, a trigger area, a script...";
    } else if (what == "light") {
        prefab::Part light;
        light.name = "light";
        light.kind = prefab::PartKind::Light;
        light.color = glm::vec3(1.0f, 0.9f, 0.75f);
        light.intensity = 3.0f;
        light.range = 8.0f;
        p.parts.push_back(light);
        p.about = "A point light made with + Add. The diamond marks it in the editor; the game shows only the light. "
                  "Its colour, brightness and reach are the \"light\" part below.";
    } else if (what == "camera") {
        prefab::Part view;
        view.name = "view";
        view.kind = prefab::PartKind::Socket;
        p.parts.push_back(view);
        p.about = "A camera place made with + Add: the \"view\" part looks along +z. A script reads it with prefab.point(copy, \"view\").";
    } else {
        p.about = "An empty made with + Add: an invisible point the game does not draw. Hang parts on it, or find it from a script.";
    }
    p.id = Uuid::make().str();
    std::string err;
    if (!scripts->writeShapeModel(p, &err) || !lib.save(p, &err)) {
        if (why) *why = err;
        return {};
    }
    // Its UUID beside the file too (task 234), so the asset registry and the file say the same id.
    if (!assetids::write(lib.fileOf(name), Uuid::parse(p.id).value_or(Uuid{}))) log::get(this->name())->warn("could not write the id file beside {}: Project Health can make it (Fix ids)", name);
    lib.refresh();
    ++m_projectFilesSerial;
    log::get(this->name())->info("+ Add: made {} ({}) and its mesh {}", lib.fileOf(name).string(), p.shape.kind, p.model);
    return "prefab:" + name;
}

uint32_t EditorModule::addThing(const std::string& what) {
    m_builderNote.clear();
    if (what == "model") {
        runCommand("workspace.assets");
        m_status = "Drag a model from Assets into the scene view (or double-click it).";
        m_statusUntil = float(gui::time()) + 6.0f;
        return 0;
    }
    if (what == "viewport") {
        runCommand("scene.blueprint");
        return 0;
    }
    if (what == "group") {
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        uint32_t into = m_hasSelection && m_selected.kind == Kind::Model ? m_selected.id : 0;
        if (!into) into = placeAtViewCentre("add:empty");
        if (!into || !models) return 0;
        std::string group = "Group";
        for (int n = 2; !models->inGroup(group).empty(); ++n) group = "Group " + std::to_string(n);
        setModelGroup(into, group);
        m_status = "Made the group " + group + " in the scene tree. Drag more into it with right-click > Put in group.";
        m_statusUntil = float(gui::time()) + 6.0f;
        return into;
    }
    return placeAtViewCentre("add:" + what);
}

void EditorModule::addMenuItems(uint32_t childOf, const glm::vec3* at) {
    for (const AddEntry& e : kAddEntries) {
        if (!*e.what) {
            gui::separator();
            continue;
        }
        const bool drops = std::string(e.what) != "model" && std::string(e.what) != "viewport" && std::string(e.what) != "group";
        if ((childOf || at) && !drops) continue; // a child (or a thing put at a spot) is a thing: not a group, a model from Assets or a view
        if (ui::menuItem(e.icon, e.label, nullptr, false, e.why)) {
            // Add here (the scene view's right-click on empty ground): made where the click met the world.
            const uint32_t made = at ? placeAsset(std::string("add:") + e.what, *at, 0.0f) : addThing(e.what);
            // Add child (E10, Godot's Add Child Node): made at its parent's place, on top of it, and hung under it.
            auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
            if (made && childOf && models && models->instanceModel(childOf)) {
                PlacedOverride p = decomposePlacement(models->transform(made));
                const glm::vec3 atHere = glm::vec3(models->transform(childOf)[3]);
                glm::vec3 lo, hi, clo, chi;
                const float top = models->instanceBounds(childOf, lo, hi) ? hi.y : atHere.y;
                const float bottom = models->instanceBounds(made, clo, chi) ? p.position.y - clo.y : 0.0f;
                p.position = glm::vec3(atHere.x, top + bottom, atHere.z);
                p.tint = models->instanceTint(made);
                p.visible = models->instanceVisible(made);
                placeModel(made, p);
                setModelParent(made, childOf);
            }
        }
        // Drag it out of the menu into the scene view: it lands where it is let go.
        if (!childOf && !at && drops && gui::beginDragDropSource()) {
            const std::string payload = std::string("add:") + e.what;
            gui::setDragDropPayload(kAssetPayload, payload.data(), payload.size());
            gui::text("Add %s", e.label);
            gui::textDisabled("Let go over the scene view");
            gui::endDragDropSource();
        }
    }
}

void EditorModule::addButton() {
    if (ui::iconButton(tb::Plus, "add", "+ Add: put a new cube, sphere, capsule, plane, cylinder, triangle, light, camera, empty or group in the scene "
                                        "(or drag one from the menu into the scene view). Each one is a prefab in the project: open it from the Inspector."))
        gui::openPopup("addThings");
    if (gui::beginPopup("addThings")) {
        gui::textDisabled("Add to the scene");
        gui::separator();
        addMenuItems();
        gui::endPopup();
    }
}

// ---------------------------------------------------------------- components

void EditorModule::changePrefab(const prefab::Prefab& beforeRef, const prefab::Prefab& after, const std::string& what) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    // A copy first: callers pass the library's own prefab, which apply(after) replaces (undoing + Add component did nothing).
    const prefab::Prefab before = beforeRef;
    // Nothing really changed (Make collider from mesh again gave the same parts): no undo step, no save.
    if (prefab::toJson(before) == prefab::toJson(after)) return;
    const std::string prefabName = after.name;
    auto apply = [this](const prefab::Prefab& p, bool shapeChanged) {
        auto* s = m_app->getModule<ScriptModule>();
        if (!s) return;
        s->prefabs().put(p);
        std::string why;
        if (shapeChanged && !p.shape.empty() && s->writeShapeModel(p, &why)) s->remakePrefabModel(p.name);
        else s->prefabChanged(p.name);
        if (!s->prefabs().save(p, &why)) log::get(name())->warn("prefab {} not saved: {}", p.name, why);
        g_saved.insert_or_assign(p.name, p);
        m_prefabsDirty.erase(p.name);
    };
    const bool shapeChanged = before.shape.size != after.shape.size || before.shape.kind != after.shape.kind || before.shape.segments != after.shape.segments ||
                              before.shape.hasColour != after.shape.hasColour || before.shape.colour != after.shape.colour;
    apply(after, shapeChanged);
    // Undo and redo pick the copy that was picked when it changed, so the Inspector shows it going back.
    m_undo.push({ prefabName + ": " + what, [this, apply, before, shapeChanged, item = m_selected, had = m_hasSelection] { apply(before, shapeChanged); if (had) pickAgain(item); },
                  [this, apply, after, shapeChanged, item = m_selected, had = m_hasSelection] { apply(after, shapeChanged); if (had) pickAgain(item); } });
}

// One field of a component changed: live while dragging or typing, one undo step and a save when it ends.
void EditorModule::componentEdit(const prefab::Prefab& now, const prefab::Prefab& next, const std::string& what, bool changed) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    if (g_compEdit.active && g_compEdit.before.name != now.name) g_compEdit.active = false; // another prefab picked mid-edit
    if (!changed && !g_compEdit.active) { // at rest: what it is now is its "before" (a file changed outside, an undo)
        g_saved.insert_or_assign(now.name, now);
        return;
    }
    const prefab::Prefab before = savedOf(now);
    if (changed && gui::isAnyItemActive()) {
        if (!g_compEdit.active) g_compEdit = { true, before, what };
        scripts->prefabs().put(next);
        if (next.shape.size == now.shape.size) scripts->prefabChanged(next.name); // a new shape size waits for the drag to end
        return;
    }
    if (changed) {
        changePrefab(before, next, what);
    } else if (g_compEdit.active && !gui::isAnyItemActive()) {
        // The edit ended (Enter, a click away): one step from the saved state, none when it came back to it.
        if (const prefab::Prefab* p = scripts->prefabs().get(now.name); p && prefab::toJson(*p) != prefab::toJson(before))
            changePrefab(before, *p, g_compEdit.what);
    } else {
        return;
    }
    g_compEdit.active = false;
}

namespace {
// Has the prefab this component already (the + Add component menu greys it)?
// The Vehicle component's script: the placed model becomes a vehicle (vehicle.spawn), E rides it, and its settings
// are game settings the Inspector shows; changing one makes the vehicle again with it.
std::string vehicleScript(const std::string& name, bool bike) {
    std::string text = R"LUA(-- NAME.lua: every copy of the prefab "NAME" can be ridden (its Vehicle component).
-- Walk up to it and press E; E again gets off. The settings below show in the Inspector.
local rides = {} -- copy -> { vehicle, settings }

local function reach()
  return tune.number("NAME.reach", 2.5, 1, 6, "Get on within (m)", "How close you stand to ride it")
end

local function settings()
  return {
SETTINGS  }
end
settings() -- declared at once, so the Inspector shows them before you press Play
reach()

prefab.behaviour("NAME", {
  update = function(copy, dt)
    local want = settings()
    local key = string.format("%.1f %.1f %.1f %.1f", want.torque, want.mass, want.lean or 0, want.steer)
    local r = rides[copy]
    if r and r.key ~= key then -- a setting changed: make it again with it
      if player.riding() == r.vehicle then player.ride() end
      vehicle.remove(r.vehicle)
      r = nil
    end
    if not r then
      local v, why = vehicle.spawn(copy, nil, want)
      if not v then
        if not rides.said then print("NAME: " .. why); rides.said = true end
        return
      end
      r = { vehicle = v, key = key }
      rides[copy] = r
    end
    if input.pressed("interact") then
      local on = player.riding()
      if on == r.vehicle then
        player.ride()
      elseif not on and (player.position() - vehicle.state(r.vehicle).pos):length() < reach() then
        player.ride(r.vehicle)
      end
    end
  end,
})
)LUA";
    // The settings start at the bike's or the car's own values (describeVehicle), so adding it changes nothing.
    const char* settings = bike ? R"LUA(    torque = tune.number("NAME.torque", 150, 20, 900, "Engine power (Nm)", "Higher pulls harder"),
    mass = tune.number("NAME.mass", 240, 80, 1000, "Weight (kg)", "Heavier is slower and steadier"),
    lean = tune.number("NAME.lean", 45, 10, 60, "Lean (degrees)", "How far the bike leans into a turn"),
    steer = tune.number("NAME.steer", 30, 10, 50, "Steering (degrees)", "How sharply it turns"),
)LUA" : R"LUA(    torque = tune.number("NAME.torque", 450, 50, 2000, "Engine power (Nm)", "Higher pulls harder"),
    mass = tune.number("NAME.mass", 1300, 300, 6000, "Weight (kg)", "Heavier is slower and steadier"),
    steer = tune.number("NAME.steer", 35, 10, 50, "Steering (degrees)", "How sharply it turns"),
)LUA";
    text.replace(text.find("SETTINGS"), 8, settings);
    for (size_t at = text.find("NAME"); at != std::string::npos; at = text.find("NAME", at + name.size())) text.replace(at, 4, name);
    return text;
}

bool hasComponent(const prefab::Prefab& p, const std::string& label) {
    return (label == "Rigid body" && p.body.motion != prefab::Motion::None) || (label == "Collider" && p.collider.on) ||
           (label == "Trigger area" && p.trigger.on) || (label == "Script" && !p.script.empty()) || (label == "Breakable" && p.breakable.on) ||
           (label == "Player control" && p.player.on) || (label == "Follow camera" && p.followCamera.on) || (label == "Chase" && p.chase.on) || (label == "Spin" && p.spin.on) ||
           (label == "Move between two points" && p.mover.on);
}
} // namespace

void EditorModule::componentsInspector(const Item& item) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models || item.kind != Kind::Model) return;
    const float fs = gui::fontSize();
    const std::string* namePtr = scripts->prefabOf(item.id);
    const std::string prefabName = namePtr ? *namePtr : std::string();
    prefab::Library& lib = scripts->prefabs();
    const prefab::Prefab* p = prefabName.empty() ? nullptr : lib.get(prefabName);
    char summary[96] = "";
    if (p) {
        // Every component the Add component menu offers (G70: Player control and Follow camera were left out of the count).
        int n = (p->body.motion != prefab::Motion::None) + p->collider.on + p->trigger.on + p->breakable.on + !p->script.empty() + p->player.on +
                p->followCamera.on + p->chase.on + p->spin.on + p->mover.on;
        for (const prefab::Part& part : p->parts) n += part.kind == prefab::PartKind::Sound;
        std::snprintf(summary, sizeof summary, "%d %s, kind %s", n, n == 1 ? "component" : "components", prefab::roleName(p->role)); // R6: no bare numbers
    }
    ui::Section sec(tb::Atom, "Components", true,
                    "What it does in the game, beside how it looks: a rigid body, a collider, a trigger area, a script, breaking, a "
                    "sound, player control, a follow camera, a chase, a spin, moving between two points. The number counts them. They belong to its prefab, so every copy has them; a change is saved to the prefab's file at once.",
                    p ? summary : nullptr);
    if (!sec) return;

    // G761: a plain model a script placed can't be made a prefab copy here (addComponent says so): the button is greyed and
    // says why, and the hint below tells the way that works, instead of promising "makes this model a prefab first".
    const bool scriptPlaced = !p && !scripts->isEditorKey(scripts->placedKey(item.id));
    // + Add component first: a short Inspector (the Assistant docked below it) still shows it (falling-cube run, 2026-11-25).
    gui::beginDisabled(scriptPlaced);
    if (ui::button(tb::Plus, "Add component",
                   scriptPlaced ? "A script places this model, so it can't take components here: make a prefab of it (Inspector > Prefab > Make prefab), "
                                  "place a copy from Assets > Prefabs, and add components to that copy."
                                : "Give it a rigid body, a collider, a trigger area, a script, breaking, a sound, player control, a follow camera, a chase or a spin. It goes on its prefab, "
                                  "so every copy has it."))
        gui::openPopup("addComponent");
    gui::endDisabled();
    // G103 (PC 179adf965 at 1920x1080: "Shape code (C++)" cut off at the Inspector's right edge): the row wraps instead.
    if (p) ui::sameLineIfFits(ui::buttonWidth(tb::FileCode, "Open source"));
    // Open source: the prefab's file, and for a built-in shape the C++ that makes its mesh (read only).
    if (p) {
        const std::string file = lib.fileOf(prefabName).string();
        if (ui::button(tb::FileCode, "Open source", ("Opens " + file + " in the Code view: its id, shape, size, collider, layers and "
                                                     "components, as plain JSON. A change saved there shows here at once.").c_str()))
            openCode(file);
        if (!p->shape.empty()) {
            ui::sameLineIfFits(ui::buttonWidth(tb::Code, "Shape code (C++)"));
            if (ui::button(tb::Code, "Shape code (C++)", "Opens engine/src/ShapeMesh.cpp, the engine's code that makes this mesh from its size, "
                                                       "in the Code view, read only (it is the engine's, not the project's).")) {
                const std::string cpp = docsRepoFile(shapes::sourceFile());
                std::string why;
                if (cpp.empty() || !openCodeReadOnly(cpp, &why)) {
                    m_status = "This install has no engine source (engine/src/ShapeMesh.cpp): it comes with the source download.";
                    m_statusUntil = float(gui::time()) + 6.0f;
                }
            }
        }
        gui::textDisabled("%s", fs::path(file).filename().string().c_str());
        ui::tip(file.c_str());
        if (!p->id.empty()) {
            gui::sameLine();
            gui::textDisabled("id %s", p->id.substr(0, 8).c_str());
            ui::tip(("The prefab's id (" + p->id + "), also in its .meta file: it stays when the file is renamed.").c_str());
        }
    }

    // Kind: what it is to the game. Grip and forward hints are only for weapons and tools.
    {
        static constexpr const char* kRoleLabel[] = { "Prop", "Weapon", "Tool", "Interactable", "Pickup" };
        static constexpr const char* kRoleWhy[] = {
            "Something that stands in the world: a crate, a rock, a wall. No hand checks.",
            "Something to fight with: the editor checks it has a grip (where the hand holds it) and a forward (where its tip points).",
            "Something to work with (a hammer, a torch): the same grip and forward checks as a weapon.",
            "Something to use where it stands: a door, a lever, a chest. Scripts find it with interact.near.",
            "Something to pick up: coins, keys, food. While the game runs a player that touches it collects it and the score goes up (its Points, below).",
        };
        const int role = p ? int(p->role) : 0;
        ui::fieldLabel("Kind");
        gui::setNextItemWidth(fs * 10.0f);
        if (gui::beginCombo("##kind", kRoleLabel[role])) {
            for (int r = 0; r < int(prefab::Role::Count); ++r) {
                if (gui::selectable(kRoleLabel[r], r == role) && r != role) {
                    if (!p) { // a plain model: its prefab first (the Kind is kept there)
                        std::string msg;
                        uint32_t copy = item.id; // the model is now a copy of the new prefab, with a new id
                        if (makePrefabFrom(item.id, &msg, &copy))
                            if (const std::string* made = scripts->prefabOf(copy)) p = lib.get(*made);
                        if (!p) {
                            m_status = msg;
                            m_statusUntil = float(gui::time()) + 6.0f;
                            break;
                        }
                    }
                    prefab::Prefab next = *p;
                    next.role = prefab::Role(r);
                    changePrefab(*p, next, std::string("kind ") + kRoleLabel[r]);
                    p = lib.get(next.name);
                }
                ui::explain(kRoleLabel[r], kRoleWhy[r]);
            }
            // Row 35 (tester: no ground or walkable kind for a road tile): solid ground, as Physics > Make it solid > Box.
            gui::separator();
            if (gui::selectable("Static ground (walkable)", false)) m_makeGround = item.id;
            ui::explain("Static ground (walkable)", "A floor, road tile or pavement the player walks on: it gets a box collider fitted to it, on every copy "
                                                    "(Physics section, kept in interactions.json). Its Kind stays as it is.");
            gui::endCombo();
        }
        ui::explain("Kind", "What it is to the game: Prop, Weapon, Tool, Interactable or Pickup. Only a Weapon or a Tool gets the grip and "
                            "forward hints. Kept as \"role\" in its prefab.");
    }
    if (scriptPlaced) {
        ui::hint("Components belong to a prefab. A script places this model, so it can't take them here: make a prefab of it (Prefab > Make prefab), "
                 "place a copy from Assets > Prefabs and add them to that copy, or give it a body in the script.");
    } else if (!p) {
        ui::hint("Components belong to a prefab. + Add component makes this model a prefab first (prefabs/<name>.prefab.json), then adds it.");
    }

    // The components it has, each with its settings and a bin.
    auto header = [&](ui::Icon icon, const char* title, const char* why) {
        ui::gap();
        ui::icon(icon, ui::colour(ui::Colour::Cyan));
        gui::sameLine();
        gui::textUnformatted(title);
        ui::explain(title, why);
        gui::sameLine(gui::contentRegionAvail().x + gui::cursorPosX() - fs * 1.6f);
        gui::pushId(title);
        const bool remove = ui::iconButton(tb::Trash, "remove", (std::string("Take the ") + title + " off this prefab (every copy). Ctrl+Z brings it back.").c_str());
        gui::popId();
        return remove;
    };
    if (p) {
        prefab::Prefab next = *p;
        bool changed = false;
        std::string what;
        auto mark = [&](bool c, const char* w) {
            if (c) {
                changed = true;
                what = w;
            }
        };
        // Shape: the built-in mesh's size.
        if (!p->shape.empty() && p->shape.kind != "marker") {
            ui::gap();
            ui::icon(tb::Cube, ui::colour(ui::Colour::Cyan));
            gui::sameLine();
            gui::textUnformatted("Shape");
            shapes::Kind k = shapes::Kind::Cube;
            if (!shapes::fromName(p->shape.kind, k)) k = shapes::Kind::Cube; // an unknown name shows as a cube
            ui::explain("Shape", "A built-in shape: the engine makes its mesh file from its kind and size (Shape code (C++) shows how).");
            // Its kind, to pick: a cube becomes a triangle (lesson 0c) with one click, its file and collider following.
            ui::fieldLabel("Kind of shape");
            gui::setNextItemWidth(fs * 9.0f);
            if (gui::beginCombo("##shapeKind", p->shape.kind.c_str())) {
                for (int i = 0; i < int(shapes::Kind::Marker); ++i) {
                    const shapes::Kind to = shapes::Kind(i);
                    if (gui::selectable(shapes::name(to), to == k) && to != k) {
                        next.shape.kind = shapes::name(to);
                        // A plane has no height: to or from a plane, the new kind's own size.
                        if (to == shapes::Kind::Plane || k == shapes::Kind::Plane) next.shape.size = shapes::defaultSize(to);
                        // The collider follows the shape when it fits the model (a ball rolls, a triangle's slopes are slopes).
                        if (next.collider.autoFit)
                            next.collider.shape = to == shapes::Kind::Sphere    ? prefab::ColliderShape::Sphere
                                                  : to == shapes::Kind::Capsule ? prefab::ColliderShape::Capsule
                                                  : to == shapes::Kind::Triangle ? prefab::ColliderShape::Mesh
                                                                                 : prefab::ColliderShape::Box;
                        mark(true, "shape kind");
                    }
                }
                gui::endCombo();
            }
            ui::explain("Kind of shape", "Cube, sphere, capsule, plane, cylinder or triangle. Pick another and the engine makes its mesh again "
                                         "(the prefab file's \"shape\" \"kind\" changes too); with Fit to the model on, the collider follows.");
            ui::fieldLabel("Size");
            gui::setNextItemWidth(-1.0f);
            mark(gui::dragFloat3("##shapeSize", &next.shape.size.x, 0.01f, 0.01f, 1000.0f, "%.2f m"), "size");
            ui::explain("Size", shapes::sizeMeaning(k));
            // Its own colour (G103: picking yellow as Tint on the blue sphere gave dull green, and there was no field for the blue).
            ui::fieldLabel("Colour");
            glm::vec3 colour = p->shape.hasColour ? p->shape.colour : shapes::defaultColour(k);
            if (ui::colourEdit3("##shapeColour", &colour.x)) { // one undo step per pick: componentEdit waits for the picker to be let go
                next.shape.hasColour = true;
                next.shape.colour = colour;
                mark(true, "colour");
            }
            ui::explain("Colour", "The shape's own colour, for every copy of it: pick yellow and it is yellow. Tint (under Placement) is "
                                  "different: it multiplies this colour for one copy, so white leaves it as it is and yellow on blue looks green. "
                                  "Kept in the prefab file (\"shape\" \"colour\") and the shape's .mtl file.");
        }
        // Rigid body.
        if (p->body.motion != prefab::Motion::None) {
            if (header(tb::Weight, "Rigid body", "How physics moves it: static never moves (a floor), dynamic falls and is pushed (a crate), "
                                                 "kinematic moves only when a script or animation moves it, and pushes what it meets (a lift).")) {
                next.body.motion = prefab::Motion::None;
                mark(true, "remove rigid body");
            }
            static constexpr const char* kMotion[] = { "Static", "Dynamic", "Kinematic" };
            static constexpr prefab::Motion kMotionOf[] = { prefab::Motion::Static, prefab::Motion::Dynamic, prefab::Motion::Kinematic };
            int m = p->body.motion == prefab::Motion::Dynamic ? 1 : p->body.motion == prefab::Motion::Kinematic ? 2 : 0;
            ui::fieldLabel("Type");
            gui::setNextItemWidth(fs * 10.0f);
            if (gui::beginCombo("##motion", kMotion[m])) {
                for (int i = 0; i < 3; ++i)
                    if (gui::selectable(kMotion[i], i == m) && i != m) {
                        next.body.motion = kMotionOf[i];
                        mark(true, kMotion[i]);
                    }
                gui::endCombo();
            }
            ui::explain("Type", "Static: never moves. Dynamic: falls and is pushed (press Play to see it fall). Kinematic: moved by code, pushes "
                                "others. While the editor is open everything you placed holds still; Play lets it go, F2 puts it back.");
            if (p->body.motion == prefab::Motion::Dynamic) {
                ui::fieldLabel("Mass");
                gui::setNextItemWidth(fs * 8.0f);
                mark(gui::dragFloat("##mass", &next.body.mass, 0.05f, 0.01f, 100000.0f, "%.2f kg"), "mass");
                ui::explain("Mass", "How heavy it is, in kilograms: a heavy one pushes a light one away. A 1 m wooden crate is about 500 kg.");
            }
            ui::fieldLabel("Friction");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##friction", &next.body.friction, 0.01f, 0.0f, 2.0f, "%.2f"), "friction");
            ui::explain("Friction", "How much it grips what it slides on: 0 is ice, 0.6 wood on wood, 1 rubber.");
            ui::fieldLabel("Bounce");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##bounce", &next.body.bounce, 0.01f, 0.0f, 1.0f, "%.2f"), "bounce");
            ui::explain("Bounce", "How much it bounces back: 0 lands dead, 1 bounces as high as it fell.");
        }
        // Collider.
        if (p->collider.on) {
            if (header(tb::Box, "Collider", "The shape physics sees (drawn as a cyan wireframe on the picked copy). Without a rigid body it is "
                                            "a solid that never moves, like a wall.")) {
                next.collider.on = false;
                mark(true, "remove collider");
            }
            static constexpr const char* kShape[] = { "Box", "Sphere", "Capsule", "Mesh", "Fitted" };
            const int s = int(p->collider.shape);
            ui::fieldLabel("Shape");
            gui::setNextItemWidth(fs * 10.0f);
            if (gui::beginCombo("##colShape", kShape[s])) {
                for (int i = 0; i < int(prefab::ColliderShape::Count); ++i)
                    if (gui::selectable(kShape[i], i == s) && i != s && (prefab::ColliderShape(i) != prefab::ColliderShape::Fitted || !p->collider.parts.empty())) {
                        next.collider.shape = prefab::ColliderShape(i);
                        mark(true, kShape[i]);
                    }
                gui::endCombo();
            }
            ui::explain("Shape", "Box: fastest, fits most things. Sphere: rolls. Capsule: a person, a pillar. Mesh: its own triangles, exact, "
                                 "for things that don't move by themselves; a dynamic body gets the tightest lump round its corners (exact for a "
                                 "triangle or a cube, rounder things lose their dents). Fitted: a few boxes and rounded pieces made from the model "
                                 "by the button below, one compound shape (docs/SHAPE_FIT.md).");
            // Make from the mesh: fit a few convex parts to the model (khy/ShapeFit.h). The preview is the cyan wireframe in the scene view.
            {
                static int fitParts = 4;
                const ModelData* md = models->model(models->instanceModel(item.id));
                ui::fieldLabel("Parts");
                gui::setNextItemWidth(fs * 6.0f);
                gui::dragInt("##fitParts", &fitParts, 0.1f, 1, 12);
                fitParts = std::clamp(fitParts, 1, 12);
                ui::explain("Parts", "How many boxes and rounded pieces the fit may use, at most. More follow the model closer and cost more to collide.");
                gui::beginDisabled(!md);
                if (ui::button(tb::Cube, "Make collider from mesh", "Looks at the model's triangles and fits a few simple parts to it (boxes, cylinders, "
                                                                     "tapered pieces; a flat-sided model like a triangle or a ramp gets its exact outline): a "
                                                                     "cheap collision shape that follows it, drawn as a cyan wireframe. "
                                                                     "The model must be closed (no holes); the fit takes about a second.")) {
                    shapefit::Options fo;
                    fo.maxParts = fitParts;
                    const shapefit::Result fr = shapefit::fitModel(*md, fo);
                    if (fr.parts.empty()) {
                        m_status = "Nothing to fit: the model has no inside to fill (is it closed, with no holes?).";
                    } else {
                        next.collider.shape = prefab::ColliderShape::Fitted;
                        next.collider.parts = fr.parts;
                        next.collider.autoFit = false;
                        next.collider.center = (md->boundsMin + md->boundsMax) * 0.5f;
                        char msg[160];
                        std::snprintf(msg, sizeof msg, "Fitted %d part%s: %d%% of the model is inside them, %d%% of them sticks out. Ctrl+Z undoes it.",
                                      int(fr.parts.size()), fr.parts.size() == 1 ? "" : "s", int(std::lround(fr.coverage * 100.0f)), int(std::lround(fr.spill * 100.0f)));
                        m_status = msg;
                        if (prefab::toJson(next) == prefab::toJson(*p)) m_status = "Fitted again: the same parts as before, nothing changed.";
                        mark(true, "fit parts");
                    }
                    m_statusUntil = float(gui::time()) + 8.0f;
                }
                gui::endDisabled();
                if (p->collider.shape == prefab::ColliderShape::Fitted)
                    ui::hint((std::to_string(p->collider.parts.size()) + " fitted part" + (p->collider.parts.size() == 1 ? "" : "s") + ".").c_str());
            }
            gui::beginDisabled(p->collider.shape == prefab::ColliderShape::Fitted);
            mark(gui::checkbox("Fit to the model", &next.collider.autoFit), "fit");
            ui::explain("Fit to the model", "On: the collider follows the model's own box, also when its size changes. Off: set its middle and "
                                            "size by hand below.");
            gui::beginDisabled(next.collider.autoFit);
            ui::fieldLabel("Middle");
            gui::setNextItemWidth(-1.0f);
            mark(gui::dragFloat3("##colCenter", &next.collider.center.x, 0.01f, -100.0f, 100.0f, "%.2f m"), "collider middle");
            ui::explain("Middle", "Where its middle is, in metres from the model's origin (the origin is at the bottom of a built-in shape).");
            if (p->collider.shape == prefab::ColliderShape::Box) {
                ui::fieldLabel("Half size");
                gui::setNextItemWidth(-1.0f);
                mark(gui::dragFloat3("##colHalf", &next.collider.halfSize.x, 0.01f, 0.005f, 500.0f, "%.2f m"), "collider size");
                ui::explain("Half size", "Half its width, height and depth, in metres (a 1 m box is 0.5 each way).");
            }
            if (p->collider.shape == prefab::ColliderShape::Sphere || p->collider.shape == prefab::ColliderShape::Capsule) {
                ui::fieldLabel("Radius");
                gui::setNextItemWidth(fs * 8.0f);
                mark(gui::dragFloat("##colRadius", &next.collider.radius, 0.01f, 0.005f, 500.0f, "%.2f m"), "radius");
                ui::explain("Radius", "Half its width, in metres.");
            }
            if (p->collider.shape == prefab::ColliderShape::Capsule) {
                ui::fieldLabel("Half height");
                gui::setNextItemWidth(fs * 8.0f);
                mark(gui::dragFloat("##colHalfHeight", &next.collider.halfHeight, 0.01f, 0.0f, 500.0f, "%.2f m"), "half height");
                ui::explain("Half height", "Half the straight part between its round ends, in metres.");
            }
            gui::endDisabled();
            gui::endDisabled(); // Fitted: its parts are set by the button, not by hand
        }
        // Layers: which it is on and which it touches (only with a body or a collider).
        if (p->body.motion != prefab::Motion::None || p->collider.on) {
            ui::gap();
            ui::icon(tb::Stack2, ui::colour(ui::Colour::Cyan));
            gui::sameLine();
            gui::textUnformatted("Collision layers");
            ui::explain("Collision layers", "Two things touch only when each is on a layer the other collides with. Name the layers on the "
                                            "game's own page (click the game's name at the top of the scene tree).");
            mark(editor::collisionLayersPicker(scripts->collisionLayerNames(), next.layers, next.collidesWith), "layers");
        }
        // Trigger area.
        if (p->trigger.on) {
            if (header(tb::LayersIntersect, "Trigger area", "A box that notices who walks or falls into it, without being solid (drawn as a "
                                                            "yellow wireframe). Lua: prefab.inside(copy); a Script's entered(copy, who) runs when someone comes in.")) {
                next.trigger.on = false;
                mark(true, "remove trigger");
            }
            ui::fieldLabel("Middle");
            gui::setNextItemWidth(-1.0f);
            mark(gui::dragFloat3("##trCenter", &next.trigger.center.x, 0.01f, -100.0f, 100.0f, "%.2f m"), "trigger middle");
            ui::explain("Middle", "Where its middle is, in metres from the model's origin.");
            ui::fieldLabel("Half size");
            gui::setNextItemWidth(-1.0f);
            mark(gui::dragFloat3("##trHalf", &next.trigger.halfSize.x, 0.01f, 0.01f, 500.0f, "%.2f m"), "trigger size");
            ui::explain("Half size", "Half its width, height and depth, in metres.");
            mark(gui::checkbox("Only the player", &next.trigger.onlyPlayer), "trigger only player");
            ui::explain("Only the player", "On: it notices only the player (the game's character, or a copy with Player control), not crates, "
                                           "enemies or anything else that is pushed into it. Off: it notices everything that moves.");
        }
        // Breakable.
        if (p->breakable.on) {
            if (header(tb::Hammer, "Breakable", "It breaks (goes) after this many hits: a script hits it with prefab.hit(copy).")) {
                next.breakable.on = false;
                mark(true, "remove breakable");
            }
            ui::fieldLabel("Hits");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragInt("##hits", &next.breakable.hits, 0.1f, 1, 1000), "hits");
            ui::explain("Hits", "How many hits it takes before it breaks.");
        }
        // Player control (no code).
        if (p->player.on) {
            if (header(tb::DeviceGamepad, "Player control", "The player walks it with WASD or the arrow keys (the left stick on a pad) "
                                                             "and jumps with Space (pad A), while the game runs. No code needed.")) {
                next.player.on = false;
                mark(true, "remove player control");
            }
            ui::fieldLabel("Speed");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##plSpeed", &next.player.speed, 0.05f, 0.0f, 50.0f, "%.1f m/s"), "player speed");
            ui::explain("Speed", "How fast it walks, in metres a second. A person walks about 1.5 and runs about 4.");
            ui::fieldLabel("Jump");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##plJump", &next.player.jump, 0.05f, 0.0f, 50.0f, "%.1f m/s"), "player jump");
            ui::explain("Jump", "How hard it jumps: its speed upwards when it leaves the ground. 5 is about one metre high. 0: no jumping. "
                                "Jumping needs a Rigid body (dynamic); without one it slides along where it stands.");
            mark(gui::checkbox("Animate", &next.player.animate), "player animate");
            ui::explain("Animate", "On: a model with a skeleton (a person) stands, walks, jogs and jumps by itself while you play: idle, walk, jog and "
                                   "sprint follow its speed, and a jump pose plays in the air. A model without walking clips borrows the free mannequin's. "
                                   "Off: the model stays as it is (a script plays its own animations).");
            ui::fieldLabel("Win at score");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragInt("##plWinAt", &next.player.winAt, 0.1f, 0, 100000, next.player.winAt > 0 ? "%d" : "%d (never)"), "win at score");
            ui::explain("Win at score", "The score that wins the level: collecting Pickups (Kind = Pickup) adds their points, and at this "
                                        "score \"You win!\" shows. 0: no win, the score only counts.");
        }
        // Chase (no code, G96).
        if (p->chase.on) {
            if (header(tb::Run, "Chase", "While the game runs it walks towards its target (the player, or another prefab) and stops a little short of it. "
                                         "No code needed.")) {
                next.chase.on = false;
                mark(true, "remove chase");
            }
            ui::fieldLabel("Target");
            gui::setNextItemWidth(fs * 10.0f);
            const std::string shownTarget = next.chase.target.empty() ? "The player" : next.chase.target;
            if (gui::beginCombo("##chaseTarget", shownTarget.c_str())) {
                if (gui::selectable("The player", next.chase.target.empty())) {
                    next.chase.target.clear();
                    mark(true, "chase target");
                }
                for (const std::string& other : lib.names())
                    if (other != p->name && gui::selectable(other.c_str(), other == next.chase.target)) {
                        next.chase.target = other;
                        mark(true, "chase target");
                    }
                gui::endCombo();
            }
            ui::explain("Target", "What it walks towards: the player (a copy with Player control, or the game's character), or the nearest copy of "
                                  "another prefab of this game.");
            ui::fieldLabel("Speed");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##chSpeed", &next.chase.speed, 0.05f, 0.0f, 50.0f, "%.1f m/s"), "chase speed");
            ui::explain("Speed", "How fast it walks, in metres a second. A person walks about 1.5 and runs about 4. Slower than the player and "
                                 "you can get away.");
            ui::fieldLabel("Stop distance");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##chStop", &next.chase.stopDistance, 0.05f, 0.0f, 50.0f, "%.1f m"), "chase stop distance");
            ui::explain("Stop distance", "How close it comes, in metres, before it stands still. 0: it walks into the target.");
            mark(gui::checkbox("Stay on the ground", &next.chase.stayOnGround), "chase on ground");
            ui::explain("Stay on the ground", "On: it walks along the ground and falls under gravity. Off: it also rises and sinks towards the target "
                                              "(a bird or a ghost; give it a kinematic body or none).");
        }
        // A Pickup's points (Kind = Pickup, G64).
        if (p->role == prefab::Role::Pickup) {
            ui::gap();
            ui::icon(tb::Coin, ui::colour(ui::Colour::Cyan));
            gui::sameLine();
            gui::textUnformatted("Pickup");
            ui::explain("Pickup", "While the game runs, a copy with Player control (or the game's character) that touches it collects "
                                  "it: it goes away and the score at the top of the game goes up. F2 puts every pickup back.");
            ui::fieldLabel("Points");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragInt("##pickPoints", &next.pickup.points, 0.1f, -1000, 1000), "pickup points");
            ui::explain("Points", "How much the score goes up when it is collected (a negative number takes points away).");
        }
        // Follow camera (no code).
        if (p->followCamera.on) {
            if (header(tb::Video, "Follow camera", "While the game runs, the camera follows it from behind and above. No code needed.")) {
                next.followCamera.on = false;
                mark(true, "remove follow camera");
            }
            ui::fieldLabel("Distance");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##fcDist", &next.followCamera.distance, 0.05f, 0.5f, 100.0f, "%.1f m"), "camera distance");
            ui::explain("Distance", "How far behind it the camera stays, in metres.");
            ui::fieldLabel("Height");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##fcHeight", &next.followCamera.height, 0.05f, -20.0f, 100.0f, "%.1f m"), "camera height");
            ui::explain("Height", "How far above it the camera stays, in metres. It always looks at the middle of it, a metre up.");
        }
        // Spin (no code).
        if (p->spin.on) {
            if (header(tb::Rotate, "Spin", "While the game runs, it turns round its own up axis. The editor shows it where you put it. No code needed.")) {
                next.spin.on = false;
                mark(true, "remove spin");
            }
            ui::fieldLabel("Speed");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##spinSpeed", &next.spin.speed, 1.0f, -3600.0f, 3600.0f, "%.0f deg/s"), "spin speed");
            ui::explain("Speed", "How fast it turns, in degrees a second: 360 is one whole turn a second, a negative number turns it the other way.");
        }
        // Move between two points (no code, G106).
        if (p->mover.on) {
            if (header(tb::ArrowsVertical, "Move between two points",
                       "A lift or a moving platform: while the game runs it goes from point A to point B and back, waiting at each end. "
                       "A and B are counted from where you put it, so every copy moves from its own place. The editor shows it where you put "
                       "it. Kept in the prefab file as \"mover\". No code needed.")) {
                next.mover.on = false;
                mark(true, "remove move between two points");
            }
            ui::fieldLabel("Point A");
            gui::setNextItemWidth(fs * 14.0f);
            mark(gui::dragFloat3("##moverA", &next.mover.a.x, 0.05f, -1000.0f, 1000.0f, "%.2f m"), "point A");
            ui::explain("Point A", "Where it starts and comes back to: metres from where you put it, along the world's x (right), y (up) "
                                   "and z. 0 0 0 is right where it stands now.");
            ui::fieldLabel("Point B");
            gui::setNextItemWidth(fs * 14.0f);
            mark(gui::dragFloat3("##moverB", &next.mover.b.x, 0.05f, -1000.0f, 1000.0f, "%.2f m"), "point B");
            ui::explain("Point B", "Where it goes to: metres from where you put it. 0 3 0 is 3 metres straight up (a lift); 5 0 0 is 5 metres "
                                   "to the right (a platform across a gap).");
            ui::fieldLabel("Speed");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##moverSpeed", &next.mover.speed, 0.05f, 0.01f, 1000.0f, "%.2f m/s"), "mover speed");
            ui::explain("Speed", "How fast it travels between the points, in metres a second. 2 is a calm lift; 1.4 is a person's walk.");
            ui::fieldLabel("Wait");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##moverWait", &next.mover.wait, 0.05f, 0.0f, 3600.0f, "%.1f s"), "mover wait");
            ui::explain("Wait", "How long it stays still at each end, in seconds, so a player can step on or off. 0: it turns straight back.");
        }
        // Script.
        if (!p->script.empty()) {
            if (header(tb::FileCode, "Script", "A Lua file that says what every copy does: start(copy) once, update(copy, dt) every frame, "
                                               "entered(copy, who) when someone walks into its trigger area.")) {
                next.script.clear();
                mark(true, "remove script");
            }
            gui::textUnformatted(p->script.c_str());
            gui::sameLine();
            if (ui::button(tb::Code, "Open", "Open the script in the Code view.")) openCode((fs::path(scripts->projectFolder()) / p->script).string());
        }
        // Sound (G90): a sound file of the project's own (assets/), or an event of a sound library when the game has one.
        for (size_t pi = 0; pi < p->parts.size(); ++pi) {
            const prefab::Part& part = p->parts[pi];
            if (part.kind != prefab::PartKind::Sound) continue;
            gui::pushId(static_cast<int>(pi));
            if (header(tb::Volume, "Sound", "A sound that plays from it while the game runs, over and over (a fire's crackle, a machine's hum). "
                                            "It is loudest close by. Pick a sound file from the game's assets folder.")) {
                next.parts.erase(next.parts.begin() + static_cast<std::ptrdiff_t>(pi));
                mark(true, "remove sound");
                gui::popId();
                break;
            }
            const std::vector<std::string>& files = projectSounds(scripts->projectFolder(), m_projectFilesSerial, false);
            ui::fieldLabel("File");
            gui::setNextItemWidth(fs * 14.0f);
            const bool isFile = prefab::soundIsFile(part.asset);
            const std::string shown = part.asset.empty() ? std::string("(none)") : isFile ? part.asset : part.asset + " (sound library)";
            if (gui::beginCombo("##soundFile", shown.c_str())) {
                projectSounds(scripts->projectFolder(), m_projectFilesSerial, true); // a file copied in by hand shows too
                if (files.empty()) gui::textDisabled("No sound files in assets/ yet.");
                for (const std::string& f : files)
                    if (gui::selectable(f.c_str(), f == part.asset)) {
                        next.parts[pi].asset = f;
                        mark(true, "sound file");
                    }
                gui::endCombo();
            }
            ui::explain("File", "The sound it plays: a .wav, .ogg, .mp3 or .flac file in the game's assets folder. Assets > Import, "
                                "or a file dropped on the window, puts one there.");
            if (isFile) {
                gui::sameLine();
                if (ui::iconButton(tb::PlayerPlay, "##soundListen", "Listen: plays the file once, here in the editor."))
                    if (auto* audio = m_app->getModule<AudioModule>())
                        if (SoundHandle h = audio->cachedSound((fs::path(scripts->projectFolder()) / part.asset).string())) {
                            VoiceDesc d;
                            d.sound = h;
                            d.spatial = false;
                            d.category = SoundCategory::Ui;
                            audio->play(d);
                        }
            }
            if (files.empty() && !isFile)
                ui::hint("This game has no sound files yet, so the Sound is silent. Assets > Import (or drop a .wav or .ogg on the window) "
                         "puts one in assets/, then pick it under File.");
            ui::fieldLabel("Volume");
            gui::setNextItemWidth(fs * 8.0f);
            mark(gui::dragFloat("##soundVol", &next.parts[pi].volume, 0.01f, 0.0f, 4.0f, "%.2f"), "sound volume");
            ui::explain("Volume", "How loud: 1 is the file as it is, 0 is silent, 2 is twice as loud.");
            gui::popId();
        }
        componentEdit(*p, next, what, changed);
        p = lib.get(next.name);
    }

    // A body with no physics to stand in: say so, with the fix (game.json "modules" lists what a game runs).
    if (p && (p->body.motion != prefab::Motion::None || p->collider.on) && !m_app->getModule<RigidBodyModule>()) {
        ui::gap();
        ui::hint("This game runs without physics (its game.json \"modules\" has no RigidBodies), so its rigid bodies and colliders do nothing yet.");
        if (ui::button(tb::Bolt, "Turn on physics", "Adds RigidBodies to game.json \"modules\". Then close the game and open it again (physics starts with the game).")) {
            const fs::path file = fs::path(scripts->projectFolder()) / "game.json";
            nlohmann::ordered_json j = nlohmann::ordered_json::object();
            if (std::ifstream in(file); in) {
                std::stringstream ss;
                ss << in.rdbuf();
                j = nlohmann::ordered_json::parse(ss.str(), nullptr, false);
            }
            if (j.is_object() && !(j.contains("modules") && j["modules"].is_array())) {
                m_status = "game.json lists no modules, so it runs them all: this program was built without physics.";
            } else if (j.is_object()) {
                bool has = false;
                for (const auto& m : j["modules"]) has |= m.is_string() && m.get<std::string>() == "RigidBodies";
                if (!has) j["modules"].push_back("RigidBodies");
                khy::isolation::ofstream(file, std::ios::trunc) << j.dump(2) << "\n";
                m_status = "Physics is on in game.json: close the game and open it again to start it.";
            } else {
                m_status = "game.json is not a JSON object: fix it in the Code view first.";
            }
            m_statusUntil = float(gui::time()) + 8.0f;
        }
    }

    // + Add component's menu (its button is the first of the section, so it is seen without scrolling).
    if (gui::beginPopup("addComponent")) {
        struct C {
            const char* label;
            ui::Icon icon;
            const char* why;
        };
        static const C kComponents[] = {
            { "Rigid body", tb::Weight, "Physics moves it: dynamic falls and is pushed (with a mass), kinematic is moved by code, static stays." },
            { "Collider", tb::Box, "A shape physics sees, so things stand on it and bump into it: a box, sphere, capsule or the mesh." },
            { "Trigger area", tb::LayersIntersect, "A box that notices who walks into it, without being solid." },
            { "Script", tb::FileCode, "A Lua file for what every copy does (scripts/<prefab>.lua, made and opened for you)." },
            { "Breakable", tb::Hammer, "It breaks after a number of hits (prefab.hit in Lua)." },
            { "Sound", tb::Volume, "A sound that plays from it, looping: a sound file from the game's assets folder." },
            { "Player control", tb::DeviceGamepad, "The player walks it with WASD or the arrows and jumps with Space, while the game runs. No code." },
            { "Chase", tb::Run, "It walks towards the player (or another prefab) and stops a little short of it. No code." },
            { "Follow camera", tb::Video, "The camera follows it from behind and above while the game runs. No code." },
            { "Spin", tb::Rotate, "It turns round its own up axis while the game runs, at a speed you set. No code." },
            { "Move between two points", tb::ArrowsVertical, "A lift or a moving platform: it goes from point A to point B and back while the game runs, "
                                                             "waiting at each end, and carries whoever stands on it. No code." },
            { "Vehicle", tb::Motorbike, "Drive it: a model with its wheels as parts named \"wheel\" (a bike 2, a car 4). Walk up and press E to ride. "
                                        "Makes scripts/<prefab>.lua; its settings (power, weight, steering) show in the Inspector." },
        };
        for (const C& c : kComponents) {
            const std::string label = c.label;
            const bool has = p && hasComponent(*p, label);
            gui::beginDisabled(has);
            const bool chosen = ui::menuItem(c.icon, c.label, nullptr, has, has ? "It has one already." : c.why);
            gui::endDisabled();
            if (!chosen) continue;
            std::string why;
            if (!addComponent(item, label, &why)) {
                m_status = why;
                m_statusUntil = float(gui::time()) + 6.0f;
                break;
            }
            const std::string* now = scripts->prefabOf(item.id);
            p = now ? lib.get(*now) : nullptr;
        }
        gui::endPopup();
    }
}

// One component on the copy's prefab (the + Add component menu, and the assistant's "component" ask): undoable like any prefab change.
bool EditorModule::addComponent(const Item& item, const std::string& label, std::string* why) {
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models || item.kind != Kind::Model) return fail("Pick a thing in the scene first: components go on a model.");
    static const char* const kKnown[] = { "Rigid body", "Collider", "Trigger area", "Script", "Breakable", "Sound", "Player control", "Follow camera", "Chase", "Spin", "Move between two points", "Vehicle" };
    if (std::find_if(std::begin(kKnown), std::end(kKnown), [&](const char* k) { return label == k; }) == std::end(kKnown))
        return fail("There is no component called \"" + label + "\". The + Add component menu lists them.");
    prefab::Library& lib = scripts->prefabs();
    uint32_t inst = item.id; // a plain model made a prefab below is a new copy with a new id
    const std::string* namePtr = scripts->prefabOf(item.id);
    const prefab::Prefab* p = namePtr ? lib.get(*namePtr) : nullptr;
    if (p && hasComponent(*p, label)) return fail("It has a " + label + " already.");
    if (!p) { // a plain model: a prefab first, then the component on it
        if (!scripts->isEditorKey(scripts->placedKey(item.id)))
            return fail("This model is placed by a script, so it can't take components here. Make a prefab of it (Inspector > Prefab > "
                        "Make prefab), place a copy from Assets > Prefabs, and add the component to that copy.");
        std::string msg;
        if (!makePrefabFrom(item.id, &msg, &inst)) return fail(msg); // the model is now a copy of the new prefab, with a new id
        const std::string* made = scripts->prefabOf(inst);
        p = made ? lib.get(*made) : nullptr;
        if (!p) return fail("It could not be made a prefab, so it can't have components.");
    }
    prefab::Prefab next = *p;
    if (label == "Rigid body") {
        next.body.motion = prefab::Motion::Dynamic;
        next.collider.on = true; // a body needs a shape: fitted to the model
    } else if (label == "Collider") {
        next.collider.on = true;
    } else if (label == "Trigger area") {
        next.trigger.on = true;
        glm::vec3 lo(0.0f), hi(0.0f);
        if (const ModelData* d = models->model(models->instanceModel(inst)); d && d->boundsMax != d->boundsMin) {
            lo = d->boundsMin;
            hi = d->boundsMax;
            next.trigger.center = (lo + hi) * 0.5f;
            next.trigger.halfSize = glm::max((hi - lo) * 0.5f + glm::vec3(0.25f), glm::vec3(0.25f)); // a little round it
        }
    } else if (label == "Script") {
        next.script = "scripts/" + next.name + ".lua";
        const fs::path file = fs::path(scripts->projectFolder()) / next.script;
        std::error_code ec;
        if (!fs::exists(file, ec)) {
            khy::isolation::makeFolders(file.parent_path(), ec);
            khy::isolation::ofstream out(file);
            out << "-- " << next.name << ".lua: what every copy of the prefab \"" << next.name << "\" does (its Script component).\n"
                << "-- copy is the copy's model id: models.move, prefab.body, prefab.inside take it.\n"
                << "prefab.behaviour(\"" << next.name << "\", {\n"
                << "    start = function(copy)        -- once, when the copy is made (or this file is saved)\n"
                << "    end,\n"
                << "    update = function(copy, dt)   -- every frame while the game runs; dt is the seconds since the last\n"
                << "    end,\n"
                << "    entered = function(copy, who) -- something came into its trigger area: who.character or who.body\n"
                << "    end,\n"
                << "})\n";
            ++m_projectFilesSerial; // the Files list beside the Code view shows it now, not after Refresh (G98)
        }
        openCode(file.string());
    } else if (label == "Vehicle") {
        if (!next.script.empty()) return fail("It has a script already (" + next.script + "): a vehicle needs the Script slot.");
        const ModelData* d = models->model(models->instanceModel(inst));
        VehicleModelParts parts;
        std::string reason;
        if (!d || !splitVehicleModel(*d, parts, &reason)) return fail("This model can't be a vehicle: " + (reason.empty() ? std::string("it has no mesh") : reason));
        // The model itself is the vehicle: no collider of its own, or it would fight the vehicle's.
        next.collider.on = false;
        next.body.motion = prefab::Motion::None;
        next.script = "scripts/" + next.name + ".lua";
        const fs::path file = fs::path(scripts->projectFolder()) / next.script;
        std::error_code ec;
        if (!fs::exists(file, ec)) {
            khy::isolation::makeFolders(file.parent_path(), ec);
            khy::isolation::ofstream out(file);
            out << vehicleScript(next.name, parts.bike());
            ++m_projectFilesSerial;
        }
        // The rider's seat, hands and feet as Interactions shapes on this prefab, first guesses to drag into place.
        const std::string key = "prefab:" + next.name;
        const interact::Entry* had = scripts->interactions().get(key);
        interact::Entry entry = had ? *had : interact::Entry{};
        for (const interact::Shape& s : vehicleRiderShapes(parts))
            if (entry.find(s.name) < 0) entry.shapes.push_back(s);
        scripts->interactions().put(key, entry);
        m_interactDirty = true; // kept by Save interactions (or Ctrl+S), as any shape the editor changes
    } else if (label == "Breakable") {
        next.breakable.on = true;
    } else if (label == "Player control") {
        // G102: nothing in the scene has a Follow camera (the one it had was deleted with the old player): this
        // player gets it, or the camera would stay where it is and the player would walk out of sight.
        bool cameraAdded = false;
        next = prefab::withPlayerControl(next, scripts->sceneHasFollowCamera(next.name), &cameraAdded);
        if (cameraAdded) {
            m_status = "Added Follow camera too, so the camera follows your player. To remove it: Inspector > Follow camera > its remove button.";
            m_statusUntil = float(gui::time()) + 10.0f;
        }
    } else if (label == "Chase") {
        next.chase.on = true;
        // It is pushed along the ground: a dynamic rigid body with a shape, unless it has its own way of moving.
        if (next.body.motion == prefab::Motion::None) next.body.motion = prefab::Motion::Dynamic;
        next.collider.on = true;
    } else if (label == "Follow camera") {
        next.followCamera.on = true;
    } else if (label == "Spin") {
        next.spin.on = true;
    } else if (label == "Move between two points") {
        next.mover.on = true;
        // Physics carries what stands on it: a kinematic body with a shape, unless it has its own way of moving.
        if (next.body.motion == prefab::Motion::None) next.body.motion = prefab::Motion::Kinematic;
        next.collider.on = true;
    } else if (label == "Sound") {
        prefab::Part sound;
        sound.kind = prefab::PartKind::Sound;
        sound.name = next.uniqueName("sound");
        // G90: the game's own first sound file; a game with none gets the library's torch (silent without a library:
        // the Inspector says so and how to fix it).
        const std::vector<std::string>& files = projectSounds(scripts->projectFolder(), m_projectFilesSerial, true);
        sound.asset = files.empty() ? std::string("fire.torch") : files.front();
        next.parts.push_back(sound);
    }
    changePrefab(*p, next, "add " + label);
    return true;
}

// The collider and trigger area of the picked copy, as wireframes in the scene view.
void EditorModule::componentOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models || !m_hasSelection || m_selected.kind != Kind::Model) return;
    const std::string* name = scripts->prefabOf(m_selected.id);
    const prefab::Prefab* p = name ? scripts->prefabs().get(*name) : nullptr;
    if (!p || (!p->collider.on && p->body.motion == prefab::Motion::None && !p->trigger.on)) return;
    const glm::mat4 at = models->transform(m_selected.id);
    auto line = [&](const glm::vec3& a, const glm::vec3& b, uint32_t colour) {
        glm::vec2 sa, sb;
        if (editor::projectPoint(viewProj, rect, a, sa) && editor::projectPoint(viewProj, rect, b, sb)) dl.addLine(sa, sb, colour, 1.5f);
    };
    auto box = [&](const glm::mat4& m, const glm::vec3& centre, const glm::vec3& half, uint32_t colour) {
        glm::vec3 c[8];
        for (int i = 0; i < 8; ++i)
            c[i] = glm::vec3(m * glm::vec4(centre + half * glm::vec3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1), 1.0f));
        static constexpr int kEdges[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
        for (const auto& e : kEdges) line(c[e[0]], c[e[1]], colour);
    };
    auto ring = [&](const glm::mat4& m, const glm::vec3& centre, float r, int axis, uint32_t colour) {
        constexpr int kSteps = 32;
        glm::vec3 prev(0.0f);
        for (int i = 0; i <= kSteps; ++i) {
            const float a = 6.2831853f * float(i) / float(kSteps);
            glm::vec3 o(0.0f);
            o[(axis + 1) % 3] = std::cos(a) * r;
            o[(axis + 2) % 3] = std::sin(a) * r;
            const glm::vec3 w = glm::vec3(m * glm::vec4(centre + o, 1.0f));
            if (i > 0) line(prev, w, colour);
            prev = w;
        }
    };
    if (p->collider.on || p->body.motion != prefab::Motion::None) {
        const uint32_t cyan = ui::colour(ui::Colour::Cyan);
        prefab::ColliderInfo c = p->collider;
        const ModelData* d = models->model(models->instanceModel(m_selected.id));
        if ((!c.on || c.autoFit) && c.shape != prefab::ColliderShape::Fitted && d && d->boundsMax != d->boundsMin) {
            glm::vec3 lo = d->boundsMin;
            const glm::vec3 hi = d->boundsMax;
            if (hi.y - lo.y < 0.02f) lo.y = hi.y - 0.1f;
            c.center = (lo + hi) * 0.5f;
            c.halfSize = glm::max((hi - lo) * 0.5f, glm::vec3(0.005f));
            c.radius = c.shape == prefab::ColliderShape::Sphere ? std::max({ c.halfSize.x, c.halfSize.y, c.halfSize.z }) : std::max(c.halfSize.x, c.halfSize.z);
            c.halfHeight = std::max(0.0f, c.halfSize.y - c.radius);
        }
        switch (c.shape) {
        case prefab::ColliderShape::Sphere:
            for (int axis = 0; axis < 3; ++axis) ring(at, c.center, c.radius, axis, cyan);
            break;
        case prefab::ColliderShape::Capsule:
            for (float y : { -c.halfHeight, c.halfHeight }) ring(at, c.center + glm::vec3(0, y, 0), c.radius, 1, cyan);
            for (int s = 0; s < 4; ++s) {
                const glm::vec3 o = glm::vec3(s == 0 ? c.radius : s == 1 ? -c.radius : 0.0f, 0.0f, s == 2 ? c.radius : s == 3 ? -c.radius : 0.0f);
                line(glm::vec3(at * glm::vec4(c.center + o + glm::vec3(0, -c.halfHeight, 0), 1)),
                     glm::vec3(at * glm::vec4(c.center + o + glm::vec3(0, c.halfHeight, 0), 1)), cyan);
            }
            ring(at, c.center + glm::vec3(0, c.halfHeight + c.radius * 0.7f, 0), c.radius * 0.7f, 1, cyan);
            ring(at, c.center - glm::vec3(0, c.halfHeight + c.radius * 0.7f, 0), c.radius * 0.7f, 1, cyan);
            break;
        case prefab::ColliderShape::Fitted: // the fitted parts: a few rings from one end of each to the other, joined along its length
            for (const shapefit::Frustum& part : c.parts) {
                const auto rings = shapefit::outline(part, 3);
                for (const auto& r : rings)
                    for (size_t i = 0; i < r.size(); ++i)
                        line(glm::vec3(at * glm::vec4(r[i], 1.0f)), glm::vec3(at * glm::vec4(r[(i + 1) % r.size()], 1.0f)), cyan);
                if (part.points.empty()) // a hull part's outline is already its edges
                    for (size_t i = 0; i < rings.front().size(); i += 2)
                        line(glm::vec3(at * glm::vec4(rings.front()[i], 1.0f)), glm::vec3(at * glm::vec4(rings.back()[i], 1.0f)), cyan);
            }
            if (c.parts.empty()) box(at, c.center, c.halfSize, cyan);
            break;
        case prefab::ColliderShape::Mesh: { // the model's own triangles (a few thousand at most: more is a grey blur)
            size_t tris = 0;
            if (d)
                for (const ModelMesh& mesh : d->meshes) tris += mesh.indices.size() / 3;
            if (!d || tris == 0 || tris > 4000) {
                box(at, c.center, c.halfSize, cyan);
                break;
            }
            for (const ModelMesh& mesh : d->meshes)
                for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                    glm::vec3 w[3];
                    for (int k = 0; k < 3; ++k) w[k] = glm::vec3(at * glm::vec4(mesh.vertices[mesh.indices[i + size_t(k)]].position, 1.0f));
                    line(w[0], w[1], cyan);
                    line(w[1], w[2], cyan);
                    line(w[2], w[0], cyan);
                }
            break;
        }
        default: box(at, c.center, c.halfSize, cyan); break;
        }
    }
    if (p->trigger.on) box(at, p->trigger.center, p->trigger.halfSize, ui::colour(ui::Colour::Warn));
}

// ---------------------------------------------------------------- the game's collision layer names

namespace {
// Changes game.json in place, keeping everything else it says. False when it is not a JSON object (nothing written).
bool editGameJson(const std::string& folder, const std::function<void(nlohmann::ordered_json&)>& change) {
    const fs::path file = fs::path(folder) / "game.json";
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    if (std::ifstream in(file); in) {
        std::stringstream ss;
        ss << in.rdbuf();
        j = nlohmann::ordered_json::parse(ss.str(), nullptr, false);
        if (j.is_discarded() || !j.is_object()) return false;
    }
    change(j);
    khy::isolation::ofstream out(file, std::ios::trunc);
    out << j.dump(2) << "\n";
    return true;
}
} // namespace

namespace {
// The player's HUD layout (docs/HUD_LAYOUT.md): whether players may move, size and hide the parts of the HUD a page marks
// data-hud, and the band an upright phone keeps for the game's view. Used at once and saved in game.json "hud". Gives the
// status line to show ("" for none).
std::string hudSettings(UiModule& ui, const std::string& folder) {
    const auto parts = ui.hudElements();
    char note[48];
    std::snprintf(note, sizeof note, ui.hudEditable() ? "players move it, %zu parts" : "fixed, %zu parts", parts.size());
    if (!ui::section(tb::LayoutDashboard, "HUD", false,
                     "Whether players can move, size and hide the parts of the HUD in Settings > Display > Edit HUD layout. A part "
                     "can change when its page marks it data-hud=\"name\" (data-hud-label=\"Words\" names it). Kept in game.json "
                     "as \"hud\"; used at once. See the manual's Players move the HUD.",
                     note))
        return {};
    bool changed = false;
    bool editable = ui.hudEditable();
    if (gui::checkbox("Players can move the HUD", &editable)) {
        ui.setHudEditable(editable);
        changed = true;
    }
    ui::explain("Players can move the HUD", "On: the game's menu has Edit HUD layout and Reset HUD layout under Settings > Display, and "
                                            "each player's layout is kept in hud_layout.json.");
    glm::vec2 band = ui.hudViewBand();
    gui::alignTextToFramePadding();
    gui::textUnformatted("Upright: the game's view");
    gui::sameLine();
    gui::setNextItemWidth(std::min(gui::fontSize() * 9.0f, gui::contentRegionAvail().x));
    float range[2] = { band.x * 100.0f, band.y * 100.0f };
    if (gui::dragFloat2("##hudBand", range, 0.5f, 0.0f, 100.0f, "%.0f%%")) {
        ui.setHudViewBand(glm::vec2(range[0], range[1]) / 100.0f);
        changed = true;
    }
    ui::explain("Upright: the game's view", "On a phone held upright, the band of the screen's height (from the top, in %) the game's own "
                                            "view takes. The HUD editor shades it and moves parts dropped on it to the edges above and below.");
    if (parts.empty()) {
        gui::textDisabled("No page open now marks a part with data-hud.");
    } else {
        std::string names;
        for (const auto& [id, label] : parts) names += (names.empty() ? "" : ", ") + label;
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Parts: %s", names.c_str());
        gui::popTextWrapPos();
        if (ui::button(tb::Pointer, "Try the HUD editor", "Opens the players' HUD editor over the game; Done closes it and saves the layout."))
            ui.editHud(true);
    }
    ui::endSection();
    if (!changed) return {};
    const glm::vec2 b = ui.hudViewBand();
    const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
        j["hud"] = nlohmann::ordered_json{ { "editable", ui.hudEditable() }, { "portraitView", { b.x, b.y } } };
    });
    return ok ? "HUD settings saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
}
} // namespace

// The load screen's tips (khy/LoadingTips.h): game.json "loading", one tip a line in a box; the next start shows them.
bool EditorModule::setGameJsonPanel(const std::string& folder, const std::string& name, bool on) {
    return editGameJson(folder, [&](nlohmann::ordered_json& j) {
        std::vector<std::string> list;
        if (j.contains("editorPanels") && j["editorPanels"].is_array())
            for (const auto& p : j["editorPanels"])
                if (p.is_string() && p.get<std::string>() != name) list.push_back(p.get<std::string>());
        if (on) list.push_back(name);
        if (list.empty()) j.erase("editorPanels");
        else j["editorPanels"] = list;
    });
}

void EditorModule::loadingScreenSettings(const std::string& folder) {
    if (m_loadingTipsFolder != folder) {
        m_loadingTipsFolder = folder;
        const GameManifest manifest = currentProjectManifest(folder);
        std::string text;
        for (const std::string& tip : manifest.loadingTips) text += tip + "\n";
        std::snprintf(m_loadingTips, sizeof m_loadingTips, "%s", text.c_str());
        m_loadingTipSeconds = manifest.loadingTipSeconds > 0.0f ? manifest.loadingTipSeconds : LoadingTips{}.seconds;
    }
    size_t count = 0;
    for (const char* c = m_loadingTips; *c; ++c) count += *c == '\n' || (c[1] == 0 && *c != '\n');
    char summary[32];
    std::snprintf(summary, sizeof summary, count ? "%zu tips" : "the engine's tips", count);
    if (!ui::section(tb::Hourglass, "Loading screen", false,
                     "What the load screen says while the game starts: the step and how far it is (always), and above it one tip at a "
                     "time. Kept in the game's game.json as \"loading\"; the next start shows them. No tips: the engine's own.",
                     summary))
        return;
    gui::textUnformatted("Tips, one a line");
    gui::setNextItemWidth(-1.0f);
    gui::inputTextMultiline("##loadingTips", m_loadingTips, sizeof m_loadingTips, glm::vec2(-1.0f, gui::fontSize() * 6.0f));
    ui::explain("Tips", "Fun lines or tips the player reads while the game loads, one at a time (\"Tip: steel pays more at the skip\"). "
                        "Start a line with [desktop], [phone] or [console] (or several: [desktop, console]) to show it only on those "
                        "screens: a key's tip has no place on a phone. Lines without a tag show everywhere.");
    gui::textDisabled("[desktop] / [phone] / [console] at a line's start: only on those screens");
    gui::alignTextToFramePadding();
    gui::textUnformatted("Each tip");
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 5.0f);
    gui::dragFloat("##tipSeconds", &m_loadingTipSeconds, 0.1f, 0.5f, 60.0f, "%.1f s");
    ui::explain("Each tip", "How long each tip stays before the next one.");
    if (ui::button(tb::DeviceFloppy, "Save tips", "Writes the tips to the game's game.json (\"loading\").")) {
        std::vector<std::string> tips;
        std::stringstream lines(m_loadingTips);
        for (std::string line; std::getline(lines, line);)
            if (line.find_first_not_of(" \t\r") != std::string::npos) tips.push_back(line);
        const float seconds = std::clamp(m_loadingTipSeconds, 0.5f, 60.0f);
        const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
            if (tips.empty()) {
                j.erase("loading");
                return;
            }
            j["loading"] = nlohmann::ordered_json{ { "tips", tips }, { "tipSeconds", seconds } };
        });
        m_status = ok ? (tips.empty() ? "No tips: the load screen shows the engine's own." : "Loading tips saved in game.json: the next start shows them.")
                      : "game.json is not a JSON object, so the tips were not written: fix it in the Code view first.";
        m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
    }
    ui::endSection();
}

void EditorModule::collisionLayersSettings() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    // A game without a scripts folder (a C++ showcase or tool) still has its project folder and game.json.
    std::string folder = scripts ? scripts->projectFolder() : std::string();
    if (folder.empty()) folder = currentProjectFolder().string();
    if (folder.empty()) return;
    loadingScreenSettings(folder);
    editorPanelsSettings(folder); // G497: the editor's panels for one kind of game, ticked per project
    if (auto* uiModule = m_app->getModule<UiModule>()) {
        const std::string status = hudSettings(*uiModule, folder);
        if (!status.empty()) {
            m_status = status;
            m_statusUntil = float(gui::time()) + 4.0f;
        }
    }
    // Time of day and clouds: game.json "dayNight" (khy::DayNightModule, G247). A game with the module and no block shows
    // a button that adds one; with a block the values are sliders, used at once and saved to game.json.
    if (auto* day = m_app->getModule<DayNightModule>()) {
        DayNightModule::Options o = day->options();
        char dayNote[32];
        std::snprintf(dayNote, sizeof dayNote, day->active() ? "%02d:00, %.0f s a day" : "off", int(day->clock().hour), double(o.dayLength));
        if (ui::section(tb::Sun, "Time of day", false,
                        "Clouds and a day/night cycle for this game, kept in game.json as \"dayNight\". A change is used at once and saved.", dayNote)) {
            bool changed = false;
            if (!day->active()) {
                if (ui::button(tb::Sun, "Add a day/night cycle", "Starts the sun, moon and clouds with the usual values; they are saved to game.json.")) changed = true;
            } else {
                auto slider = [&](const char* label, float* v, float lo, float hi, const char* fmt, const char* why) {
                    gui::alignTextToFramePadding();
                    gui::textUnformatted(label);
                    gui::sameLine();
                    gui::setNextItemWidth(std::min(gui::fontSize() * 9.0f, gui::contentRegionAvail().x));
                    gui::pushId(label);
                    changed = gui::sliderFloat("##v", v, lo, hi, fmt) || changed;
                    gui::popId();
                    ui::explain(label, why);
                };
                slider("Start hour", &o.hour, 0.0f, 24.0f, "%.1f", "The hour the day starts at (7.5 is half past seven). Changing it jumps the clock there.");
                slider("Day length", &o.dayLength, 30.0f, 7200.0f, "%.0f s", "Real seconds for a whole day and night.");
                slider("Sun height", &o.noon, 5.0f, 90.0f, "%.0f deg", "How high the sun climbs at noon; low is a northern winter.");
                slider("Moon light", &o.moonLight, 0.0f, 3.0f, "%.2f", "How much light the moon gives the scene at night (1 = the engine's look).");
                slider("Moon sky", &o.moonSky, 0.0f, 3.0f, "%.2f", "How bright the moonlit sky's blue fill is in the shadows.");
                bool volumetric = o.clouds > 0.0f;
                if (gui::checkbox("Volumetric clouds", &volumetric)) {
                    o.clouds = volumetric ? 1.0f : 0.0f;
                    changed = true;
                }
                ui::explain("Volumetric clouds", "Off: the flat cloud layer. On: lit, shadowed clouds that move (costs a little GPU time).");
                slider("Cloud shadows", &o.cloudShadows, 0.0f, 2.0f, "%.2f", "How dark the ground is under clouds. Keep it under 1 for a view from above: full shadows made it near black in a test.");
                slider("Cloud light", &o.cloudLight, 0.0f, 2.0f, "%.2f", "How strongly the sun lights the clouds.");
                slider("Cloud glow", &o.cloudGlow, 0.0f, 2.0f, "%.2f", "The bright rim on the clouds at dawn and dusk.");
                bool keep = o.keepMood > 0.0f;
                if (gui::checkbox("Keep going when the game changes mood", &keep)) {
                    o.keepMood = keep ? 1.0f : 0.0f;
                    changed = true;
                }
                ui::explain("Keep going when the game changes mood", "Off: a mood the game picks later (a new level's look) stops the cycle. On: the cycle keeps running over it.");
                slider("Cloud speed", &o.cloudMotion, 0.0f, 2.0f, "%.2f", "How fast the clouds drift and change shape.");
            }
            if (changed) {
                day->setOptions(o);
                const std::string block = DayNightModule::optionsJson(o);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) { j["dayNight"] = nlohmann::ordered_json::parse(block); });
                m_status = ok ? "Time of day saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            ui::endSection();
        }
    }
    // Vendor upscalers (task 129): shims a player dropped into the game's upscalers/ folder (FSR 4, DLSS, XeSS builds made
    // against khy/UpscalerPlugin.h). Listed with why a file was skipped; nothing here switches one on yet.
    {
        static std::string scannedFolder;
        static std::vector<UpscalerPluginFound> found;
        const std::string upscalerDir = folder + "/upscalers";
        if (scannedFolder != upscalerDir) {
            found = scanUpscalerPlugins(upscalerDir);
            scannedFolder = upscalerDir;
        }
        char note[32];
        std::snprintf(note, sizeof note, "%zu found", found.size());
        if (ui::section(tb::Rocket, "Vendor upscalers", false,
                        "Drop a vendor's upscaler shim (a .so, .dll or .dylib built against khy/UpscalerPlugin.h) into the game's upscalers/ folder. "
                        "The engine ships none: the vendor's own files are not ours to include. See docs/UPSCALER_PLUGINS.md.", note)) {
            if (found.empty()) gui::textDisabled("Nothing in upscalers/ yet.");
            for (const UpscalerPluginFound& f : found) {
                const std::string file = f.path.substr(f.path.find_last_of("/\\") == std::string::npos ? 0 : f.path.find_last_of("/\\") + 1);
                if (f.usable) gui::text("%s  (%s %s)  usable", f.name.c_str(), f.vendor.c_str(), f.version.c_str());
                else gui::textDisabled("%s: %s", file.c_str(), f.why.c_str());
            }
            if (ui::button(tb::Refresh, "Look again", "Scans the upscalers/ folder again, after dropping a file in.")) scannedFolder.clear();
            ui::endSection();
        }
    }
    // Start: how the engine's logo ends after a quick load (game.json "intro").
    {
        static std::string readFolder; // game.json read once per game, not every frame
        static float savedFade = Application::kIntroFadeOut;
        static int savedCover = Application::kIntroCoverFrames;
        if (readFolder != folder) {
            readFolder = folder;
            const GameManifest manifest = currentProjectManifest(folder);
            savedFade = manifest.introFadeOut >= 0.0f ? manifest.introFadeOut : Application::kIntroFadeOut;
            savedCover = manifest.introCoverFrames >= 0 ? manifest.introCoverFrames : Application::kIntroCoverFrames;
        }
        float fade = savedFade;
        char startSummary[32];
        std::snprintf(startSummary, sizeof startSummary, "logo fade %.2f s", double(fade));
        if (ui::section(tb::Hourglass, "Start", false, "How the game's start looks, kept in the game's game.json as \"intro\". Used from the next start.",
                        startSummary)) {
            gui::alignTextToFramePadding();
            gui::textUnformatted("Logo fade after the load");
            gui::sameLine();
            gui::setNextItemWidth(std::min(gui::fontSize() * 8.0f, gui::contentRegionAvail().x));
            const bool edited = gui::dragFloat("##introFadeOut", &fade, 0.01f, 0.0f, 2.4f, "%.2f s");
            ui::explain("Logo fade after the load",
                        "When the game loads before the engine's logo has finished moving, the logo fades to black over this many seconds "
                        "and the game shows. 0: the game shows at once. The logo's whole moving part is 2.4 s; the engine's own fade is 0.3 s.");
            if (edited) {
                const float seconds = std::clamp(fade, 0.0f, 2.4f);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("intro") || !j["intro"].is_object()) j["intro"] = nlohmann::ordered_json::object();
                    j["intro"]["fadeOut"] = seconds;
                });
                if (ok) savedFade = seconds;
                m_status = ok ? "Logo fade saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            int cover = savedCover;
            gui::alignTextToFramePadding();
            gui::textUnformatted("Frames kept covered");
            gui::sameLine();
            gui::setNextItemWidth(std::min(gui::fontSize() * 8.0f, gui::contentRegionAvail().x));
            const bool coverEdited = gui::dragInt("##introCoverFrames", &cover, 0.1f, 0, 30, "%d frames");
            ui::explain("Frames kept covered",
                        "How many of the game's first frames the load screen's last picture (black after the fade) stays over. What the "
                        "game builds or poses in its first update is drawn a frame later, so without it a slow computer showed a bare sky "
                        "and a T-pose under the menu for a moment. The engine's own is 2.");
            if (coverEdited) {
                const int frames = std::clamp(cover, 0, 30);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("intro") || !j["intro"].is_object()) j["intro"] = nlohmann::ordered_json::object();
                    j["intro"]["coverFrames"] = frames;
                });
                if (ok) savedCover = frames;
                m_status = ok ? "Covered frames saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            ui::endSection();
        }
    }
    // Physics: the world's settings a game may change (game.json "physics").
    if (auto* rb = m_app->getModule<RigidBodyModule>()) {
        const float now = rb->world().overlapAllowed();
        char physicsSummary[32];
        std::snprintf(physicsSummary, sizeof physicsSummary, "overlap %.1f mm", double(now) * 1000.0);
        if (ui::section(tb::Atom, "Physics", false,
                        "Settings of the physics world, kept in the game's game.json as \"physics\". A change is used at once.", physicsSummary)) {
            float mm = now * 1000.0f;
            gui::alignTextToFramePadding();
            gui::textUnformatted("Allowed overlap");
            gui::sameLine();
            gui::setNextItemWidth(std::min(gui::fontSize() * 8.0f, gui::contentRegionAvail().x)); // never past the panel's edge
            const bool edited = gui::dragFloat("##overlapAllowed", &mm, 0.1f, 0.0f, 50.0f, "%.1f mm");
            const char* why = "How deep two things may sit in each other before physics pushes them apart. 1 mm keeps piles and the rubble of "
                              "broken walls within a few millimetres of each other; 20 mm (the engine's own) is a little cheaper and calmer, "
                              "and things may rest up to 2 cm inside each other. Scripts: physics.setOverlapAllowed(0.001).";
            ui::explain("Allowed overlap", why);
            // their own line: beside the field they fell outside the Inspector at its usual width, where nobody could press them
            const bool tight = ui::button(tb::ArrowsMinimize, "1 mm", "Tight: things stay out of each other.");
            gui::sameLine();
            const bool loose = ui::button(tb::ArrowsMaximize, "20 mm", "The engine's own: cheaper, things may rest 2 cm inside each other.");
            if (tight) mm = 1.0f;
            if (loose) mm = 20.0f;
            if (edited || tight || loose) {
                const float metres = std::clamp(mm, 0.0f, 50.0f) / 1000.0f;
                rb->world().setOverlapAllowed(metres);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["overlapAllowed"] = metres;
                });
                m_status = ok ? "Allowed overlap saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            // How fast things that sit in each other are pushed apart (RigidWorld::setPushOutSpeed).
            float pushOut = rb->world().pushOutSpeed();
            gui::alignTextToFramePadding();
            gui::textUnformatted("Push apart at most");
            gui::sameLine();
            gui::setNextItemWidth(std::min(gui::fontSize() * 8.0f, gui::contentRegionAvail().x));
            const bool pushEdited = gui::dragFloat("##pushOutSpeed", &pushOut, 0.05f, 0.0f, 20.0f, pushOut > 0.0f ? "%.1f m/s" : "no cap");
            ui::explain("Push apart at most",
                        "How fast physics moves apart two things that sit in each other: things placed snugly in a room, or spawned "
                        "into a wall. Without a cap a thing jammed into a wall can be moved tens of centimetres in one step, right "
                        "through a thin wall: furniture then seems to explode out of a house. 3 m/s lets them "
                        "slide apart over a few frames. 0 = no cap (the engine's own: rubble settles as it always did). The Problems list names the pairs that start inside each other.");
            if (pushEdited) {
                pushOut = std::clamp(pushOut, 0.0f, 20.0f);
                rb->world().setPushOutSpeed(pushOut);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["pushOutSpeed"] = pushOut;
                });
                m_status = ok ? "Push apart speed saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            // The solver's rounds a step.
            int speedRounds = rb->world().solverSpeedRounds(), pushRounds = rb->world().solverPushRounds();
            gui::alignTextToFramePadding();
            gui::textUnformatted("Solver rounds");
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.0f);
            bool roundsEdited = gui::dragInt("##solverSpeedRounds", &speedRounds, 0.1f, 2, 64, "speed %d");
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.0f);
            roundsEdited = gui::dragInt("##solverPushRounds", &pushRounds, 0.1f, 1, 32, "push %d") || roundsEdited;
            ui::explain("Solver rounds",
                        "How many rounds physics takes each step: speed rounds settle who pushes whom, push rounds move things that sit in each "
                        "other apart. 10 and 2 are the engine's own. 6 push rounds free pieces jammed deep into each other in a heavy wreck or "
                        "pile at next to no cost; more speed rounds make tall stacks stiffer and cost more.");
            gui::sameLine();
            const bool usual = ui::button(tb::ArrowsMinimize, "10, 2", "The engine's own.");
            gui::sameLine();
            const bool wreck = ui::button(tb::ArrowsMaximize, "10, 6", "For wrecks and piles: jammed pieces come apart.");
            if (usual) { speedRounds = 10; pushRounds = 2; }
            if (wreck) { speedRounds = 10; pushRounds = 6; }
            if (roundsEdited || usual || wreck) {
                speedRounds = std::clamp(speedRounds, 2, 64); pushRounds = std::clamp(pushRounds, 1, 32);
                rb->world().setSolverRounds(speedRounds, pushRounds);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["solverSpeedRounds"] = speedRounds;
                    j["physics"]["solverPushRounds"] = pushRounds;
                });
                m_status = ok ? "Solver rounds saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            // Collision steps per frame (research/contact-theory.md section 59: very fast thin things).
            int steps = rb->world().stepsPerFrame();
            gui::alignTextToFramePadding();
            gui::textUnformatted("Steps a frame");
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.0f);
            const bool stepsEdited = gui::dragInt("##stepsPerFrame", &steps, 0.05f, 1, 8, "%d");
            ui::explain("Steps a frame",
                        "How many times physics moves things each 1/60 s. More steps catch fast things before they pass through thin "
                        "ones: thin hollow things (a cup into a cup) thrown faster than 20 m/s went through about 1 throw in 100 with 2 "
                        "steps and never with 4. Each step costs about as much as the first. Scripts: physics.setStepsPerFrame(4).");
            gui::sameLine();
            const bool fast = ui::button(tb::Bolt, "4", "For very fast throws of thin things.");
            if (fast) steps = 4;
            if (stepsEdited || fast) {
                steps = std::clamp(steps, 1, 8);
                rb->world().setStepsPerFrame(steps);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["stepsPerFrame"] = steps;
                });
                m_status = ok ? "Steps a frame saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            // G694: how real time becomes ticks: the catch-up cap and fixed or variable ticks (khy/StepPlan.h, docs/TIMESTEP.md).
            int catchUp = static_cast<int>(m_app->maxFixedStepsPerFrame());
            gui::alignTextToFramePadding();
            gui::textUnformatted("Catch-up ticks");
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.0f);
            const bool catchUpEdited = gui::dragInt("##catchUpSteps", &catchUp, 0.05f, 1, 8, "%d");
            ui::explain("Catch-up ticks",
                        "The most simulation ticks one slow frame runs to keep up with real time. Each 1/60 s tick: 4 (the engine's own) "
                        "keeps real speed down to 15 fps, 2 down to 30 fps (below that the game runs in slow motion: half speed at 15 fps). "
                        "More costs more CPU on a slow frame; a tick slower than the time it simulates always ends the catch-up, so the "
                        "frame rate can't spiral down. A player's settings.json gameplay.catchUpSteps wins.");
            bool variable = m_app->stepMode() == StepMode::Variable;
            const bool variableEdited = gui::checkbox("Variable ticks##stepMode", &variable);
            ui::explain("Variable ticks",
                        "Off (the engine's own): every tick is 1/60 s, so the same inputs give the same result (replays, tests, online "
                        "play). On: each frame's own time in up to catch-up ticks of at most the max tick, so real speed holds down to "
                        "1 / (catch-up x max tick) fps; physics is no longer repeatable and long ticks are less stable (tall stacks, fast "
                        "thin things).");
            float maxStepMs = m_app->maxStep() * 1000.0f;
            bool maxStepEdited = false;
            if (variable) {
                gui::sameLine();
                gui::setNextItemWidth(gui::fontSize() * 6.0f);
                maxStepEdited = gui::dragFloat("##maxStep", &maxStepMs, 0.2f, 5.0f, 100.0f, "max %.1f ms");
            }
            if (catchUpEdited || variableEdited || maxStepEdited) {
                catchUp = std::clamp(catchUp, 1, 8);
                const float maxStep = std::clamp(maxStepMs, 5.0f, 100.0f) / 1000.0f;
                m_app->setMaxFixedStepsPerFrame(static_cast<uint32_t>(catchUp));
                m_app->setStepMode(variable ? StepMode::Variable : StepMode::Fixed, maxStep);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["catchUpSteps"] = catchUp;
                    j["physics"]["stepMode"] = variable ? "variable" : "fixed";
                    j["physics"]["maxStep"] = maxStep;
                });
                m_status = ok ? "Ticks saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            // G470: rubble against rubble.
            bool crumbs = rb->world().crumbsTouchCrumbs();
            if (gui::checkbox("Crumbs touch crumbs", &crumbs)) {
                rb->world().setCrumbsTouchCrumbs(crumbs);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["crumbsTouchCrumbs"] = crumbs;
                });
                m_status = ok ? "Crumbs touch crumbs saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            ui::explain("Crumbs touch crumbs",
                        "On (the engine's own): rubble piles on rubble. Off: crumbs (rubble too small to become solid, and pieces thrown "
                        "fast until they land) pass through each other, so a heap of them costs no pairs among themselves; they still "
                        "land on the floor and on solid pieces (players walk through rubble either way). Pieces big enough to pick up become solid where they land "
                        "and touch everything. Scripts: physics.setCrumbsTouchCrumbs(false).");
            // G1019: how fast a damaged building gives way under its own weight.
            if (auto* scriptsHere = m_app->getModule<ScriptModule>(); scriptsHere && scriptsHere->rigidBreakables()) {
                RigidBreakables& rigid = scriptsHere->rigidBreakables()->rigid();
                float burst = rigid.stressBurst;
                float margin = rigid.stressEarlyMargin;
                gui::alignTextToFramePadding();
                gui::textUnformatted("Weight after a break");
                gui::sameLine();
                gui::setNextItemWidth(gui::fontSize() * 5.0f);
                const bool burstEdited = gui::dragFloat("##weightBurst", &burst, 0.02f, 1.0f, 16.0f, "x%.1f");
                ui::explain("Weight after a break",
                            "How much more work the weight solve gets for a few seconds after a building's joint breaks (x2, the "
                            "engine's own; x1 = none). The weight solve finds which joints carry too much; right after a blast the "
                            "load moves fast, and more work there brings a house without its columns down in seconds instead of "
                            "trickling one joint at a time. Costs CPU only while something is breaking, at most 5 s per building.");
                gui::alignTextToFramePadding();
                gui::textUnformatted("Break before settled");
                gui::sameLine();
                gui::setNextItemWidth(gui::fontSize() * 5.0f);
                const bool marginEdited = gui::dragFloat("##weightEarlyMargin", &margin, 0.02f, 0.0f, 100.0f, margin > 0.0f ? "x%.2f" : "off");
                ui::explain("Break before settled",
                            "A joint carrying this many times its limit breaks before the weight solve has fully settled (x1.5, the "
                            "engine's own; the less settled the solve, the clearer the overload must be). Off: joints break under "
                            "weight only once the solve has settled, which can take seconds while a building is already giving way. "
                            "Higher keeps lightly damaged buildings standing longer. KHY_WEIGHT_FAST=0 turns both rows off for an A/B.");
                if (burstEdited || marginEdited) {
                    rigid.stressBurst = std::clamp(burst, 1.0f, 16.0f);
                    rigid.stressEarlyMargin = std::clamp(margin, 0.0f, 100.0f);
                    const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                        if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                        j["physics"]["weightBurst"] = rigid.stressBurst;
                        j["physics"]["weightEarlyMargin"] = rigid.stressEarlyMargin;
                    });
                    m_status = ok ? "Weight settings saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                    m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
                }
                // G1029: the live-piece caps never take a loose piece this long or longer (a wreck's roof slab).
                float keep = rigid.debrisKeepSize;
                gui::alignTextToFramePadding();
                gui::textUnformatted("Pieces always kept");
                gui::sameLine();
                gui::setNextItemWidth(gui::fontSize() * 5.0f);
                const bool keepEdited = gui::dragFloat("##debrisKeepSize", &keep, 0.02f, 0.0f, 20.0f, keep > 0.0f ? "%.2f m" : "any size goes");
                ui::explain("Pieces always kept",
                            "Past the player's cap on loose broken pieces (Settings > Performance, 250 on a phone) the engine removes "
                            "some: resting before moving, out of view before in view, small before big, old before new. A loose piece "
                            "whose longest side is at least this long (1 m, the engine's own) is never removed, so a wreck's roof slab "
                            "can't vanish and leave what lay on it in the air; the cap is then passed by those pieces only. 0: any size "
                            "may go. KHY_TRIM_BY_SIZE=0 = the oldest resting piece, as before.");
                if (keepEdited) {
                    rigid.debrisKeepSize = std::clamp(keep, 0.0f, 20.0f);
                    const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                        if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                        j["physics"]["debrisKeepSize"] = rigid.debrisKeepSize;
                    });
                    m_status = ok ? "Pieces always kept saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                    m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
                }
            }
            ui::endSection();
        }
    }
#if KHY_ENABLE_FEMFX
    // G245: soft and breakable (FEMFX) physics: how many parts may split in one step.
    if (auto* femfx = m_app->getModule<PhysicsModule>()) {
        int breaks = femfx->breaksPerStep();
        char breakSummary[48];
        if (breaks > 0) std::snprintf(breakSummary, sizeof breakSummary, "%d breaks a step", breaks);
        else std::snprintf(breakSummary, sizeof breakSummary, "no break limit");
        if (ui::section(tb::Atom, "Breaking", false,
                        "Soft and breakable things (FEMFX), kept in the game's game.json as \"physics\". A change is used at once.", breakSummary)) {
            gui::alignTextToFramePadding();
            gui::textUnformatted("Breaks a step");
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.0f);
            const bool edited = gui::dragInt("##breaksPerStep", &breaks, 0.05f, 0, 64, breaks > 0 ? "%d" : "no limit");
            ui::explain("Breaks a step",
                        "How many breakable parts may split in one physics step. A split builds its pieces in that step, 2 to 4 ms a part: "
                        "five glass panes breaking together cost 22 ms in one step, a visible hitch. Past the limit a part splits in the next "
                        "step, the longest-waiting first, so a big break spreads over a few steps (16 ms each) and looks the same. 0: no "
                        "limit. 2 is the engine's own.");
            gui::sameLine();
            const bool usual = ui::button(tb::ArrowsMinimize, "2", "The engine's own: at most two splits a step.");
            gui::sameLine();
            const bool none = ui::button(tb::ArrowsMaximize, "No limit", "Every part splits the step it breaks (hitches on big breaks).");
            if (usual) breaks = 2;
            if (none) breaks = 0;
            gui::textDisabled("Splits that waited a step so far: %llu", static_cast<unsigned long long>(femfx->breaksDeferred()));
            if (edited || usual || none) {
                breaks = std::clamp(breaks, 0, 64);
                femfx->setBreaksPerStep(breaks);
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["breaksPerStep"] = breaks;
                });
                m_status = ok ? "Breaks a step saved in game.json." : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            // G384: which physics breakable.box and breakable.ball make their breakables on when a call doesn't say
            // (femfx = true / false). Read from game.json when it changes.
            static std::string seenFolder;
            static std::filesystem::file_time_type seenStamp{};
            static bool scriptFemfx = false;
            static bool terrainCollision = true; // G389
            {
                std::error_code ec;
                const std::filesystem::path file = std::filesystem::path(folder) / "game.json";
                const auto stamp = std::filesystem::last_write_time(file, ec);
                if (seenFolder != folder || (!ec && stamp != seenStamp)) {
                    seenFolder = folder;
                    seenStamp = ec ? std::filesystem::file_time_type{} : stamp;
                    std::ifstream in(file);
                    const nlohmann::json j = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
                    scriptFemfx = j.is_object() && j.contains("physics") && j["physics"].is_object() &&
                                  j["physics"].value("breakables", std::string()) == "femfx";
                    terrainCollision = !(j.is_object() && j.contains("physics") && j["physics"].is_object() &&
                                         j["physics"].value("terrainCollision", true) == false);
                }
            }
            if (gui::checkbox("Script breakables bend (FEMFX)", &scriptFemfx)) {
                const bool femfxNow = scriptFemfx;
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["breakables"] = femfxNow ? "femfx" : "jolt";
                });
                m_status = ok ? "Script breakables saved in game.json: used for the next ones a script makes."
                              : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            ui::explain("Script breakables bend (FEMFX)",
                        "Off (the engine's own): breakable.box and breakable.ball make rigid pieces on Jolt, which have every breakable "
                        "call (joints, structures, save and load). On: they make FEMFX breakables, which bend and dent before they "
                        "break. A call can say for itself: breakable.box{ ..., femfx = true }. Kept in game.json as \"physics\": "
                        "{\"breakables\": \"femfx\"}.");
            if (gui::checkbox("Ground collides (Jolt)", &terrainCollision)) {
                const bool on = terrainCollision;
                const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
                    if (!j.contains("physics") || !j["physics"].is_object()) j["physics"] = nlohmann::ordered_json::object();
                    j["physics"]["terrainCollision"] = on;
                });
                m_status = ok ? "Ground collision saved in game.json: used from the next start."
                              : "game.json is not a JSON object, so the setting was not written: fix it in the Code view first.";
                m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
            }
            ui::explain("Ground collides (Jolt)",
                        "On (the engine's own): terrain.* ground and voxel.* blocks get Jolt bodies, so players, cars and Jolt pieces "
                        "stand on them. FEMFX pieces fall the same either way (FEMFX keeps its own ground). Off: the ground is only "
                        "drawn for Jolt, as it was before G389. Kept in game.json as \"physics\": {\"terrainCollision\": false}; "
                        "used from the next start.");
            ui::endSection();
        }
    }
#endif
    if (!scripts) return; // the layers are the scripts' (ScriptModule::collisionLayerNames)
    const std::vector<std::string> names = scripts->collisionLayerNames();
    char summary[32];
    std::snprintf(summary, sizeof summary, "%zu %s", names.size(), names.size() == 1 ? "layer" : "layers");
    if (!ui::section(tb::Stack2, "Layers", false,
                     "The game's layers (up to 32), kept in its game.json as \"collisionLayers\". Each thing is on a layer (Inspector > "
                     "Components > Collision layers); the table below says which layers touch. Physics uses them, and so can the rest of "
                     "the game with one check: the camera's see-through can cut only a \"Walls\" layer, a force push only \"Debris\". "
                     "The first one is where everything starts.",
                     summary))
        return;
    std::vector<std::string> edited = names;
    std::vector<std::pair<std::string, std::string>> pairsOff = scripts->layerPairsOff();
    bool changed = false;
    int remove = -1;
    for (size_t i = 0; i < edited.size(); ++i) {
        gui::pushId(int(i));
        gui::alignTextToFramePadding();
        const float numberX = gui::cursorPosX(); // the section indents its rows: the name starts after the number, not at a fixed x
        gui::text("%zu", i + 1);
        gui::sameLine(numberX + gui::fontSize() * 1.6f);
        gui::setNextItemWidth(gui::fontSize() * 12.0f);
        std::string text = edited[i];
        if (gui::inputText("##name", text, gui::InputTextFlags::EnterReturnsTrue) && !text.empty() &&
            std::find(edited.begin(), edited.end(), text) == edited.end()) {
            edited[i] = text;
            changed = true;
        }
        ui::explain("Layer name", "Its name: Player, Enemy, Debris... Enter keeps it. Prefabs name layers, so renaming one here leaves "
                                  "prefabs that use the old name on no layer of that name until you tick it again.");
        if (i > 0) {
            gui::sameLine();
            if (ui::iconButton(tb::Trash, "del", "Take this layer out of the list.")) remove = int(i);
        }
        gui::popId();
    }
    if (remove > 0) {
        edited.erase(edited.begin() + remove);
        changed = true;
    }
    gui::beginDisabled(edited.size() >= 32);
    if (ui::button(tb::Plus, "Add layer", "A new collision layer (up to 32).")) {
        std::string n = "Layer " + std::to_string(edited.size() + 1);
        edited.push_back(n);
        changed = true;
    }
    gui::endDisabled();
    // Who touches whom: one tick box per pair of layers (the table is the same both ways, so only half of it is drawn).
    if (edited.size() > 1) {
        ui::gap();
        gui::textUnformatted("Which layers touch");
        ui::explain("Which layers touch", "Ticked: things on these two layers bump into each other. Unticked: they pass through each other "
                                          "(say Debris and Player, so rubble never trips the player). Kept in game.json as \"layerPairsOff\" "
                                          "(the unticked pairs). A thing whose collider names its own \"collides with\" list uses that instead.");
        const int n = int(std::min<size_t>(edited.size(), 32));
        if (gui::beginTable("##layerTable", n + 1, gui::TableFlags::SizingFixedFit | gui::TableFlags::BordersInnerV)) {
            gui::tableNextRow();
            gui::tableNextColumn();
            for (int c = n - 1; c >= 0; --c) { // columns right to left, so the table is a staircase under the names
                gui::tableNextColumn();
                gui::textUnformatted(edited[size_t(c)].c_str());
            }
            for (int r = 0; r < n; ++r) {
                gui::tableNextRow();
                gui::tableNextColumn();
                gui::textUnformatted(edited[size_t(r)].c_str());
                for (int c = n - 1; c >= 0; --c) {
                    gui::tableNextColumn();
                    if (c < r) continue; // the other half: the same pair
                    gui::pushId(r * 32 + c);
                    const std::string& a = edited[size_t(r)];
                    const std::string& b = edited[size_t(c)];
                    bool touch = !khy::layers::pairedOff(a, b, pairsOff);
                    if (gui::checkbox("##touch", &touch)) {
                        pairsOff.erase(std::remove_if(pairsOff.begin(), pairsOff.end(),
                                                      [&](const auto& pr) { return (pr.first == a && pr.second == b) || (pr.first == b && pr.second == a); }),
                                       pairsOff.end());
                        if (!touch) pairsOff.emplace_back(a, b);
                        changed = true;
                    }
                    ui::explain((a + " and " + b).c_str(), touch ? ("Ticked: " + a + " and " + b + " bump into each other. Untick so they pass through.").c_str()
                                                                 : ("Unticked: " + a + " and " + b + " pass through each other. Tick so they bump.").c_str());
                    gui::popId();
                }
            }
            gui::endTable();
        }
    }
    ui::endSection();
    if (!changed) return;
    const bool ok = editGameJson(folder, [&](nlohmann::ordered_json& j) {
        j["collisionLayers"] = edited;
        // The pairs that never touch, keeping only those whose layers are still in the list.
        nlohmann::ordered_json off = nlohmann::ordered_json::array();
        for (const auto& [a, b] : pairsOff)
            if (std::find(edited.begin(), edited.end(), a) != edited.end() && std::find(edited.begin(), edited.end(), b) != edited.end())
                off.push_back({ a, b });
        if (off.empty()) j.erase("layerPairsOff");
        else j["layerPairsOff"] = off;
    });
    scripts->collisionLayersChanged();
    m_status = ok ? "Layers saved in game.json." : "game.json is not a JSON object, so the layers were not written: fix it in the Code view first.";
    m_statusUntil = float(gui::time()) + (ok ? 4.0f : 6.0f);
}

// ---------------------------------------------------------------- a script's physics body: where it came from, as a prefab

namespace {
// A body's script as a file to open: the script module names it by its path (relative ones are in the scripts folder).
std::string bodyScriptFile(const ScriptModule& scripts, const std::string& source) {
    if (source.empty()) return {};
    fs::path p(source);
    if (p.is_relative()) p = fs::path(scripts.scriptsDir()) / p;
    std::error_code ec;
    return fs::exists(p, ec) ? p.string() : std::string();
}
} // namespace

void EditorModule::bodyInspectorExtras(const Item& item) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    ScriptModule::ScriptBodyInfo info;
    const bool fromScript = scripts->scriptBody(item.id, info);
    gui::spacing();
    if (fromScript) {
        const std::string file = bodyScriptFile(*scripts, info.source);
        const std::string where = fs::path(info.source).filename().string() + (info.line > 0 ? " line " + std::to_string(info.line) : std::string());
        gui::textDisabled("Made by %s", where.c_str());
        ui::tip(("The script line that made it (physics.box or physics.sphere): " + info.source +
                 ". Its shape and density are set there; the game makes it again from that line when the script reloads.").c_str());
        gui::beginDisabled(file.empty());
        if (ui::button(tb::FileCode, "View source", "Opens the script in the Code view at the line that made this body, to change its shape, size, "
                                                     "density or anything else for good."))
            showCodeAt(file, std::max(info.line, 1), 1);
        gui::endDisabled();
        gui::sameLine();
    }
    if (ui::button(tb::Packages, "Save as prefab", "Saves this body as a prefab file (prefabs/<shape>.prefab.json): its shape and size, a collider, "
                                                  "its rigid body (static or dynamic, mass), friction, bounce and layers. Place copies with + Add > Model... "
                                                  "or by dragging the file from the Project panel; edit them in the Inspector without code.")) {
        std::string msg;
        prefabFromBody(item.id, &msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 8.0f;
    }
}

bool EditorModule::prefabFromBody(uint32_t body, std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    auto say = [&](const std::string& m) {
        if (message) *message = m;
        return false;
    };
    if (!scripts || !rb) return say("Physics is not running in this game.");
    std::vector<RigidWorld::BodyBox> boxes;
    rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
    const RigidWorld::BodyBox* box = nullptr;
    for (const RigidWorld::BodyBox& b : boxes)
        if (b.id == body) box = &b;
    if (!box) return say("That body is gone.");
    ScriptModule::ScriptBodyInfo info;
    const bool fromScript = scripts->scriptBody(body, info);
    const bool sphere = fromScript && info.sphere;
    std::string why;
    const std::string made = makeAddPrefab(sphere ? "sphere" : "cube", &why);
    if (made.empty()) return say("Could not save it: " + why);
    const std::string name = made.substr(7);
    prefab::Library& lib = scripts->prefabs();
    const prefab::Prefab* was = lib.get(name);
    if (!was) return say("Could not read back " + lib.fileOf(name).string());
    prefab::Prefab p = *was;
    p.shape.size = box->halfExtents * 2.0f;
    p.collider.on = true;
    p.collider.autoFit = true;
    p.collider.shape = sphere ? prefab::ColliderShape::Sphere : prefab::ColliderShape::Box;
    p.body.motion = box->motion == RigidWorld::Motion::Dynamic ? prefab::Motion::Dynamic
                    : box->motion == RigidWorld::Motion::Kinematic ? prefab::Motion::Kinematic
                                                                   : prefab::Motion::Static;
    if (box->mass > 0.0f) p.body.mass = box->mass;
    const RigidWorld::Surface surf = rb->world().surface(body);
    p.body.friction = surf.friction;
    p.body.bounce = surf.restitution;
    const std::vector<std::string>& names = scripts->collisionLayerNames();
    p.layers.clear();
    p.collidesWith.clear();
    for (size_t i = 0; i < names.size() && i < 32; ++i) {
        if (surf.layers & (1u << i)) p.layers.push_back(names[i]);
        if (surf.collidesWith != ~0u && (surf.collidesWith & (1u << i))) p.collidesWith.push_back(names[i]);
    }
    if (p.layers.size() == 1 && !names.empty() && p.layers[0] == names[0]) p.layers.clear(); // the default: left out of the file
    p.about = "Saved from a physics body" + (fromScript ? " made by " + fs::path(info.source).filename().string() +
                                                              (info.line > 0 ? " line " + std::to_string(info.line) : std::string())
                                                        : std::string()) +
              ". Its mesh is made by the engine from \"shape\"; edit it in the Inspector.";
    std::string err;
    if (!scripts->writeShapeModel(p, &err) || !lib.save(p, &err)) return say("Could not save it: " + err);
    lib.refresh();
    ++m_projectFilesSerial;
    if (message) *message = "Saved " + lib.fileOf(name).filename().string() + ": place copies with + Add > Model... or drag it from the Project panel.";
    return true;
}

// The "Is on" / "Collides with" table (G43): a prefab's collider (Inspector > Components) and a level brush
// (EditorLevelUi.cpp) use it. Names as kept in the files: empty `layers` is the first layer, empty `collidesWith`
// every layer, { "" } none.
bool editor::collisionLayersPicker(const std::vector<std::string>& names, std::vector<std::string>& layers, std::vector<std::string>& collidesWith) {
    if (names.empty()) return false;
    const std::vector<std::string> on = layers.empty() ? std::vector<std::string>{ names.front() } : layers;
    auto has = [](const std::vector<std::string>& v, const std::string& n) { return std::find(v.begin(), v.end(), n) != v.end(); };
    bool changed = false;
    if (gui::beginTable("##layers", int(names.size()) + 1, gui::TableFlags::SizingFixedFit | gui::TableFlags::Borders)) {
        gui::tableSetupColumn("", gui::TableColumnFlags::WidthFixed);
        for (const std::string& n : names) gui::tableSetupColumn(n.c_str(), gui::TableColumnFlags::WidthFixed);
        gui::tableHeadersRow();
        for (int row = 0; row < 2; ++row) {
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::alignTextToFramePadding();
            gui::textUnformatted(row == 0 ? "Is on" : "Collides with");
            ui::explain(row == 0 ? "Is on" : "Collides with", row == 0 ? "The layers this thing is on (at least one)." : "The layers it bumps into; untick one and it passes through things on it.");
            for (size_t i = 0; i < names.size(); ++i) {
                gui::tableNextColumn();
                gui::pushId(row * 64 + int(i));
                bool ticked = row == 0 ? has(on, names[i]) : (collidesWith.empty() || has(collidesWith, names[i]));
                if (gui::checkbox("##l", &ticked)) {
                    std::vector<std::string> v;
                    if (row == 0) {
                        for (const std::string& n : names)
                            if (n == names[i] ? ticked : has(on, n)) v.push_back(n);
                        if (!v.empty()) {
                            layers = v.size() == 1 && v[0] == names.front() ? std::vector<std::string>{} : v;
                            changed = true;
                        }
                    } else {
                        for (const std::string& n : names)
                            if (n == names[i] ? ticked : (collidesWith.empty() || has(collidesWith, n))) v.push_back(n);
                        collidesWith = v.size() == names.size() ? std::vector<std::string>{} : v;
                        if (v.empty()) collidesWith = { "" }; // touches nothing: kept as a list with no layer in it
                        changed = true;
                    }
                }
                ui::explain(names[i].c_str(), row == 0 ? "Tick: it is on this layer." : "Tick: it bumps into things on this layer.");
                gui::popId();
            }
        }
        gui::endTable();
    }
    return changed;
}

} // namespace khy
