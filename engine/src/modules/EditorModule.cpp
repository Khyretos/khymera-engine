#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/DebugUi.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "EditorWindows.h"
#include "kke/ImGuiPlacement.h"
#include "kke/LightProbes.h"
#include "kke/Log.h"
#include "kke/LightPortals.h"
#include "kke/Mood.h"
#include "kke/ScriptVM.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"

#include <glm/gtc/quaternion.hpp>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <lauxlib.h>
#include <lua.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace kke {

namespace fa = ui::icons::fa;
using namespace editor_windows;

namespace {

std::string fmt(const glm::vec3& v) {
    char b[96];
    std::snprintf(b, sizeof b, "%.2f, %.2f, %.2f", double(v.x), double(v.y), double(v.z));
    return b;
}

std::string fmt(float f) {
    char b[32];
    std::snprintf(b, sizeof b, "%.3f", double(f));
    return b;
}




} // namespace

// After the script module: editor.* is bound into its Lua VM, made in its init.
std::vector<ModuleDependency> EditorModule::dependencies() const {
    return { { std::type_index(typeid(ScriptModule)), false, "editor.* in Lua" } };
}

void EditorModule::init(Application& app) {
    m_app = &app;
    if (const char* e = dev::env("KKE_EDITOR"); e && *e == '1') m_openAtStart = true;
}

void EditorModule::frameStart(const UpdateContext& /*ctx*/) {
    if (!m_openAtStart) return;
    m_openAtStart = false;
    setOpen(true);
}

// editor.* in Lua (developer builds): the editor's edits from a script or the
// console, the same steps the panels make (undo, save and all).
void EditorModule::bindLua() {
    // Modules start in their own order: the scripts may not have their VM
    // yet when this one starts, so the editor binds on its first frame.
    auto* scripts = m_app->getModule<ScriptModule>();
    if (m_luaBound || !scripts || !scripts->hasVm()) return;
    m_luaBound = true;
    ScriptVM& vm = scripts->vm();
    // editor.open([on]) -> open
    vm.registerFunction("editor", "open", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) setOpen(lua_toboolean(L, 1));
        lua_pushboolean(L, m_open);
        return 1;
    });
    // editor.place(instance, {pos=, yaw=, scale=, tint=, visible=}) -> its saved key; what is left out stays
    vm.registerFunction("editor", "place", [this](lua_State* L) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        auto* models = m_app->getModule<ModelModule>();
        if (!models) return luaL_error(L, "editor.place: no models in this game");
        PlacedOverride p = decomposePlacement(models->transform(inst));
        p.tint = models->instanceTint(inst);
        p.visible = models->instanceVisible(inst);
        p.position = ScriptVM::fieldVec3(L, 2, "pos", p.position);
        p.yawDegrees = ScriptVM::fieldNumber(L, 2, "yaw", p.yawDegrees);
        lua_getfield(L, 2, "scale");
        if (lua_isnumber(L, -1)) p.scale = glm::vec3(float(lua_tonumber(L, -1)));
        lua_pop(L, 1);
        p.scale = ScriptVM::fieldVec3(L, 2, "scale", p.scale);
        p.tint = ScriptVM::fieldVec3(L, 2, "tint", p.tint);
        lua_getfield(L, 2, "visible");
        if (lua_isboolean(L, -1)) p.visible = lua_toboolean(L, -1);
        lua_pop(L, 1);
        const std::string key = placeModel(inst, p);
        if (key.empty()) return luaL_error(L, "editor.place: %d is not a model a script placed", int(inst));
        lua_pushstring(L, key.c_str());
        return 1;
    });
    // editor.look{exposure=, sunFrom=, sunHeight=, sun=, fill=, fog=}: the mood's values, as the inspector edits them
    vm.registerFunction("editor", "look", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        if (m_app->mood().name.empty()) return luaL_error(L, "editor.look: no mood is set");
        const Mood before = m_app->mood();
        Mood after = before;
        after.exposure = ScriptVM::fieldNumber(L, 1, "exposure", after.exposure);
        after.sunAzimuthDegrees = ScriptVM::fieldNumber(L, 1, "sunFrom", after.sunAzimuthDegrees);
        lua_getfield(L, 1, "sunHeight");
        if (lua_isnumber(L, -1)) after.sunElevationDegrees = float(lua_tonumber(L, -1));
        lua_pop(L, 1);
        after.sunIntensity = ScriptVM::fieldNumber(L, 1, "sun", after.sunIntensity);
        after.fillIntensity = ScriptVM::fieldNumber(L, 1, "fill", after.fillIntensity);
        after.fog.density = ScriptVM::fieldNumber(L, 1, "fog", after.fog.density);
        m_app->setMoodValues(after);
        m_moodEdited = true;
        Application* app = m_app;
        m_undo.push({ "Mood " + after.name, [app, before] { app->setMoodValues(before); }, [app, after] { app->setMoodValues(after); } });
        return 0;
    });
    // editor.light(slot, {pos=, color=, intensity=, range=}) -> its saved key: a light a script placed (light.point)
    vm.registerFunction("editor", "light", [this, scripts](lua_State* L) {
        const int slot = int(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        const std::string key = scripts->lightKey(slot);
        if (key.empty()) return luaL_error(L, "editor.light: %d is not a light a script placed", slot);
        const Light& li = m_app->lighting().at(slot);
        const LightOverride before{ li.position, li.color, li.intensity, li.range };
        LightOverride after = before;
        after.position = ScriptVM::fieldVec3(L, 2, "pos", after.position);
        after.color = ScriptVM::fieldVec3(L, 2, "color", after.color);
        after.intensity = ScriptVM::fieldNumber(L, 2, "intensity", after.intensity);
        after.range = ScriptVM::fieldNumber(L, 2, "range", after.range);
        applyLight(key, after);
        m_undo.push({ "Edit " + key, [this, key, before] { applyLight(key, before); }, [this, key, after] { applyLight(key, after); } });
        lua_pushstring(L, key.c_str());
        return 1;
    });
    vm.registerFunction("editor", "undo", [this](lua_State* L) { lua_pushboolean(L, undo()); return 1; });
    vm.registerFunction("editor", "redo", [this](lua_State* L) { lua_pushboolean(L, redo()); return 1; });
    vm.registerFunction("editor", "dirty", [this](lua_State* L) { lua_pushboolean(L, m_undo.dirty()); return 1; });
    // editor.save() -> ok, what happened
    vm.registerFunction("editor", "save", [this](lua_State* L) {
        std::string message;
        const bool ok = save(&message);
        lua_pushboolean(L, ok);
        lua_pushstring(L, message.c_str());
        return 2;
    });
}

void EditorModule::applyPlacement(const std::string& key, const PlacedOverride& p) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return;
    // Whatever instance the key has now: the script may have reloaded since.
    if (const ModelModule::InstanceId inst = scripts->placedInstance(key)) {
        models->setTransform(inst, composePlacement(p));
        models->setTint(inst, p.tint);
        models->setVisible(inst, p.visible);
    }
    scripts->setPlacedOverride(key, p);
}

std::string EditorModule::placeModel(uint32_t instance, const PlacedOverride& after) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return {};
    const std::string key = scripts->placedKey(instance);
    if (key.empty()) return {};
    PlacedOverride before = decomposePlacement(models->transform(instance));
    before.tint = models->instanceTint(instance);
    before.visible = models->instanceVisible(instance);
    applyPlacement(key, after);
    m_undo.push({ "Edit " + key, [this, key, before] { applyPlacement(key, before); }, [this, key, after] { applyPlacement(key, after); } });
    return key;
}

void EditorModule::setOpen(bool open) {
    m_open = open;
    if (open && m_app) m_app->debugUi().setVisible(true); // the panels draw through the developer UI
}

void EditorModule::onEvent(const SDL_Event& e) {
    if (dev::kEnabled && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.key == SDLK_F2) setOpen(!m_open);
}

std::vector<EditorModule::Item> EditorModule::outline() const {
    std::vector<Item> out;
    if (!m_app) return out;
    Application& app = *m_app;
    out.push_back({ Item::Kind::Camera, 0, "Camera" });
    out.push_back({ Item::Kind::Look, 0, "Mood: " + (app.mood().name.empty() ? std::string("(none)") : app.mood().name) });
    const Lighting& l = app.lighting();
    for (int i = 0; i < Lighting::kMaxLights; ++i)
        if (l.lights[size_t(i)].enabled)
            out.push_back({ Item::Kind::Light, uint32_t(i), (i == 0 && l.lights[0].isDirectional ? std::string("Sun") : "Light " + std::to_string(i)) });
    for (size_t i = 0; i < l.manyLights.size(); ++i)
        if (l.manyLights[i].enabled) out.push_back({ Item::Kind::Light, uint32_t(Lighting::kMaxLights + i), "Lamp " + std::to_string(i) });
    if (auto* models = app.getModule<ModelModule>())
        for (ModelModule::InstanceId id : models->instanceIds()) {
            std::string path = models->modelPath(models->instanceModel(id));
            const size_t slash = path.find_last_of("/\\");
            out.push_back({ Item::Kind::Model, id, (path.empty() ? std::string("model") : path.substr(slash == std::string::npos ? 0 : slash + 1)) + " #" + std::to_string(id) });
        }
    if (auto* rb = app.getModule<RigidBodyModule>()) {
        std::vector<RigidWorld::BodyBox> boxes;
        rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes) {
            const char* m = b.motion == RigidWorld::Motion::Static ? "static" : b.motion == RigidWorld::Motion::Kinematic ? "kinematic" : "dynamic";
            out.push_back({ Item::Kind::Body, b.id, "Body " + std::to_string(b.id) + " (" + m + ")" });
        }
    }
    if (!app.lightProbes().empty()) out.push_back({ Item::Kind::Probes, 0, "Light probes" });
    for (size_t i = 0; i < l.portals.portals.size(); ++i) out.push_back({ Item::Kind::Portal, uint32_t(i), "Portal " + std::to_string(i) });
    const auto& mods = app.modules();
    for (size_t i = 0; i < mods.size(); ++i) out.push_back({ Item::Kind::Module, uint32_t(i), mods[i]->name() });
    return out;
}

std::vector<EditorModule::Field> EditorModule::inspect(const Item& item) const {
    std::vector<Field> out;
    if (!m_app) return out;
    Application& app = *m_app;
    const Lighting& l = app.lighting();
    switch (item.kind) {
    case Item::Kind::Camera: {
        const Camera& c = app.camera();
        out.push_back({ "position", fmt(c.position), "Where it is in the world, in metres (y is up)." });
        out.push_back({ "looks at", fmt(c.target), "The point the camera aims at." });
        out.push_back({ "field of view", fmt(c.fovDegrees) + " deg", "How wide the camera sees, top to bottom." });
        out.push_back({ "near / far", fmt(c.nearPlane) + " / " + fmt(c.farPlane) + " m", "The closest and farthest distance the camera draws." });
        break;
    }
    case Item::Kind::Look:
        out.push_back({ "mood", app.mood().name, "The named look (sky, light, colour grade) the scene uses: kke/Mood.h." });
        out.push_back({ "exposure", fmt(l.exposure), "Overall brightness before tone mapping. 1 is neutral." });
        out.push_back({ "sky", std::string(l.sky.kind == Sky::Kind::None ? "none" : l.sky.kind == Sky::Kind::Gradient ? "gradient" : "image"), "What is drawn behind everything and lights the scene from all around." });
        out.push_back({ "ambient (no sky)", fmt(l.ambientColor), "The light everything gets when there is no sky to light it." });
        out.push_back({ "shadows", std::string(l.shadowsEnabled ? "on" : "off"), "Whether the sun casts shadows (settings.json graphics.shadows)." });
        break;
    case Item::Kind::Light: {
        if (item.id >= uint32_t(Lighting::kMaxLights) && size_t(item.id - Lighting::kMaxLights) >= l.manyLights.size()) break;
        const Light& li = item.id < uint32_t(Lighting::kMaxLights) ? l.lights[item.id] : l.manyLights[item.id - Lighting::kMaxLights];
        out.push_back({ "kind", (li.isDirectional ? "directional" : "point"), "A directional light is like the sun (same direction everywhere); a point light shines from a place." });
        if (li.isDirectional) out.push_back({ "direction", fmt(li.direction), "Which way the light travels." });
        else out.push_back({ "position", fmt(li.position), "Where the light is, in world metres." });
        out.push_back({ "colour", fmt(li.color), "The light's colour, linear RGB." });
        out.push_back({ "intensity", fmt(li.intensity), "How strong the light is." });
        if (!li.isDirectional) out.push_back({ "range", fmt(li.range) + " m", "How far a point light reaches before it fades out." });
        out.push_back({ "casts shadows", (li.isDirectional || li.castsShadows ? "yes" : "no"), "Whether this light makes shadows." });
        break;
    }
    case Item::Kind::Model:
        if (auto* models = app.getModule<ModelModule>()) {
            const glm::mat4 t = models->transform(item.id);
            glm::vec3 scale(glm::length(glm::vec3(t[0])), glm::length(glm::vec3(t[1])), glm::length(glm::vec3(t[2])));
            out.push_back({ "model", models->modelPath(models->instanceModel(item.id)), "The model file this instance draws." });
            out.push_back({ "position", fmt(glm::vec3(t[3])), "Where it is in the world, in metres (y is up)." });
            out.push_back({ "scale", fmt(scale), "How much bigger or smaller than the file it is drawn, per axis." });
            out.push_back({ "visible", (models->instanceVisible(item.id) ? "yes" : "no"), "Whether it is drawn." });
            out.push_back({ "tint", fmt(models->instanceTint(item.id)), "A colour the model's own colours are multiplied by." });
        }
        break;
    case Item::Kind::Body:
        if (auto* rb = app.getModule<RigidBodyModule>()) {
            std::vector<RigidWorld::BodyBox> boxes;
            rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
            for (const RigidWorld::BodyBox& b : boxes)
                if (b.id == item.id) {
                    out.push_back({ "centre", fmt(b.center), "Its middle, in world metres." });
                    out.push_back({ "half size", fmt(b.halfExtents), "Half its width, height and depth." });
                    out.push_back({ "velocity", fmt(b.velocity), "How fast it moves, metres per second." });
                    out.push_back({ "mass", fmt(b.mass) + " kg", "How heavy it is. Static bodies have none." });
                }
        }
        break;
    case Item::Kind::Probes: {
        const LightProbeGrid& g = app.lightProbes();
        out.push_back({ "probes", std::to_string(g.dims().x) + " x " + std::to_string(g.dims().y) + " x " + std::to_string(g.dims().z), "How many light probes the grid has along x, y and z." });
        out.push_back({ "from", fmt(g.min()), "The grid's lowest corner." });
        out.push_back({ "to", fmt(g.max()), "The grid's highest corner." });
        out.push_back({ "spacing", fmt(g.cell()), "The distance between neighbouring probes." });
        const float p = app.lightProbeBakeProgress();
        if (p >= 0.0f) out.push_back({ "baking", std::to_string(int(p * 100.0f)) + "%", "How much of the bake is done." });
        break;
    }
    case Item::Kind::Portal:
        if (item.id < l.portals.portals.size()) {
            const LightPortal& p = l.portals.portals[item.id];
            out.push_back({ "centre", fmt(p.center), "Its middle, in world metres." });
            out.push_back({ "size", fmt(glm::length(p.halfU) * 2.0f) + " x " + fmt(glm::length(p.halfV) * 2.0f) + " m", "The opening's width and height." });
            out.push_back({ "into the room", fmt(p.normal), "The direction light comes in through it." });
            out.push_back({ "room", fmt(p.roomMin) + " .. " + fmt(p.roomMax), "The box of the room it lights." });
        }
        break;
    case Item::Kind::Module:
        if (item.id < app.modules().size()) {
            const Module* m = app.modules()[item.id];
            out.push_back({ "name", m->name(), "The module's name." });
            out.push_back({ "panel shown", (m->uiVisible() ? "yes" : "no"), "Whether its developer panel (F1) is on screen." });
        }
        break;
    }
    return out;
}

ui::Icon EditorModule::iconOf(const Item& item) {
    switch (item.kind) {
    case Item::Kind::Camera: return fa::Video;
    case Item::Kind::Look: return fa::Palette;
    case Item::Kind::Light: return item.label == "Sun" ? fa::Sun : fa::Lightbulb;
    case Item::Kind::Model: return fa::Cube;
    case Item::Kind::Body: return fa::BoxesStacked;
    case Item::Kind::Probes: return fa::CircleNodes;
    case Item::Kind::Portal: return fa::DoorOpen;
    case Item::Kind::Module: return fa::PuzzlePiece;
    }
    return fa::Cube;
}

namespace {



std::filesystem::path layoutDir() {
    std::filesystem::path dir;
    if (char* pref = SDL_GetPrefPath("KreativeKompas", "editor-layouts")) {
        dir = pref;
        SDL_free(pref);
    }
    return dir;
}

bool validLayoutName(const std::string& n) {
    if (n.empty() || n.size() > 40) return false;
    for (char c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ' ')) return false;
    return true;
}

} // namespace

std::vector<std::string> EditorModule::layouts() {
    std::vector<std::string> out;
    const std::filesystem::path dir = layoutDir();
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return out;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".ini") out.push_back(e.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}

bool EditorModule::saveLayout(const std::string& name) const {
    const std::filesystem::path dir = layoutDir();
    if (dir.empty() || !validLayoutName(name)) return false;
    size_t size = 0;
    const char* ini = ImGui::SaveIniSettingsToMemory(&size);
    std::ofstream f(dir / (name + ".ini"), std::ios::binary);
    f.write(ini, std::streamsize(size));
    return bool(f);
}

bool EditorModule::loadLayout(const std::string& name) {
    const std::filesystem::path dir = layoutDir();
    if (dir.empty() || !validLayoutName(name) || !m_app) return false;
    std::ifstream f(dir / (name + ".ini"), std::ios::binary);
    if (!f) return false;
    std::string ini((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    m_app->debugUi().loadLayout(std::move(ini));
    return true;
}

void EditorModule::defaultLayout(unsigned dockId) {
    // VS Code's arrangement: the side bar on the left, the inspector on the
    // right (its secondary side bar), Problems, Output and every other
    // developer panel (console, performance, the modules' own) tabbed in the
    // bottom panel, the game in between.
    ImGui::DockBuilderRemoveNodeChildNodes(dockId);
    ImGuiID middle = dockId;
    const ImGuiID left = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.2f, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.26f, nullptr, &middle);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, 0.3f, nullptr, &middle);
    ImGui::DockBuilderDockWindow(kSideBar, left);
    ImGui::DockBuilderDockWindow(kInspector, right);
    ImGui::DockBuilderDockWindow(kProblems, bottom);
    ImGui::DockBuilderDockWindow(kOutput, bottom);
    const ImGuiWindowFlags notPanel = ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_Popup | ImGuiWindowFlags_NoDocking;
    for (ImGuiWindow* w : GImGui->Windows) {
        if ((w->Flags & notPanel) || !w->WasActive || w->Name[0] == '#' || std::strcmp(w->Name, "Debug##Default") == 0) continue;
        if (std::strstr(w->Name, "###SideBar") || std::strstr(w->Name, "###Inspector") || std::strstr(w->Name, "###Problems") ||
            std::strstr(w->Name, "###Output"))
            continue;
        ImGui::DockBuilderDockWindow(w->Name, bottom);
    }
    ImGui::DockBuilderFinish(dockId);
}

void EditorModule::inspectorPanel() {
    if (!m_showInspector) return;
    placeNextDebugWindow(ImVec2(340, 60), ImVec2(360, 0));
    static const std::string title = ui::title(ui::icons::nf::CodInspect, "Inspector");
    if (!ImGui::Begin(title.c_str(), &m_showInspector)) {
        if (!m_showInspector) keepPrefs();
        ImGui::End();
        return;
    }
    if (!m_hasSelection) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Pick something in the scene tree on the left: its live values show here, and the ones that can change can be dragged or typed.");
        ImGui::PopTextWrapPos();
    } else {
        ui::heading(iconOf(m_selected), m_selected.label.c_str());
        ImGui::Separator();
        if (editFields(m_selected)) {
            // drawn as editors
        } else if (ImGui::BeginTable("fields", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
            for (const Field& f : inspect(m_selected)) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", f.name.c_str());
                ui::tip(f.tip);
                ImGui::TableNextColumn();
                ImGui::PushFont(ui::font(ui::Font::Code));
                ImGui::TextUnformatted(f.value.c_str());
                ImGui::PopFont();
                ui::tip(f.tip);
            }
            ImGui::EndTable();
        }
        if (m_selected.kind == Item::Kind::Module && m_selected.id < m_app->modules().size()) {
            Module* m = m_app->modules()[m_selected.id];
            bool shown = m->uiVisible();
            if (ui::toggle(shown ? fa::Eye : fa::EyeSlash, shown ? "Panel shown" : "Panel hidden", &shown, "Show or hide this module's developer panel."))
                m->setUiVisible(shown);
        }
    }
    ImGui::End();
}

namespace {

// One drag-to-edit row of the inspector: the name (with its tooltip) and the widget.
void label(const char* name, const char* tip) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", name);
    ui::tip(tip);
    ImGui::SameLine(ImGui::GetFontSize() * 7.0f);
    ImGui::SetNextItemWidth(-1.0f);
}

} // namespace

bool EditorModule::editFields(const Item& item) {
    switch (item.kind) {
    case Item::Kind::Model: return editModel(item.id);
    case Item::Kind::Light: return editLight(item.id);
    case Item::Kind::Camera: {
        Camera& c = m_app->camera();
        float fov = c.fovDegrees;
        label("field of view", "How wide the camera sees, top to bottom, in degrees. Live only: the game's camera code may set it again.");
        const bool changed = ImGui::DragFloat("##fov", &fov, 0.2f, 10.0f, 120.0f, "%.1f deg");
        if (ImGui::IsItemActivated()) m_valueBefore.x = c.fovDegrees;
        if (changed) c.fovDegrees = fov;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            Application* app = m_app;
            const float before = m_valueBefore.x, after = c.fovDegrees;
            m_undo.push({ "Camera field of view", [app, before] { app->camera().fovDegrees = before; }, [app, after] { app->camera().fovDegrees = after; } });
        }
        ui::field("position", (std::to_string(c.position.x) + ", " + std::to_string(c.position.y) + ", " + std::to_string(c.position.z)).c_str(),
                  "Where the camera is: moved by the game, not edited here.");
        return true;
    }
    case Item::Kind::Look: {
        if (m_app->mood().name.empty()) {
            ImGui::TextDisabled("No mood set: the look comes from code.");
            return false;
        }
        Mood edit = m_app->mood();
        float elevation = edit.sunElevationDegrees.value_or(35.0f);
        bool changed = false, started = false, ended = false;
        auto track = [&](bool c) {
            changed |= c;
            started |= ImGui::IsItemActivated();
            ended |= ImGui::IsItemDeactivatedAfterEdit();
        };
        ui::field("mood", edit.name.c_str(), edit.file.string().c_str());
        label("exposure", "Overall brightness before tone mapping. 1 is neutral.");
        track(ImGui::DragFloat("##exposure", &edit.exposure, 0.01f, 0.05f, 8.0f, "%.2f"));
        label("sun from", "Where the sun stands around the horizon, in degrees from north (-z) towards east (+x).");
        track(ImGui::DragFloat("##azimuth", &edit.sunAzimuthDegrees, 0.5f, -360.0f, 360.0f, "%.1f deg"));
        label("sun height", "How high the sun stands above the horizon, in degrees.");
        track(ImGui::DragFloat("##elevation", &elevation, 0.25f, -10.0f, 90.0f, "%.1f deg"));
        label("sunlight", "How strong the sun is.");
        track(ImGui::DragFloat("##sun", &edit.sunIntensity, 0.02f, 0.0f, 20.0f, "%.2f"));
        label("fill light", "A soft light from the side away from the sun. 0 is off.");
        track(ImGui::DragFloat("##fill", &edit.fillIntensity, 0.01f, 0.0f, 10.0f, "%.2f"));
        if (edit.fog.enabled) {
            label("fog", "How thick the fog is near the ground, per metre.");
            track(ImGui::DragFloat("##fog", &edit.fog.density, 0.0001f, 0.0f, 0.2f, "%.4f"));
        }
        if (changed && (edit.sunElevationDegrees || std::abs(elevation - 35.0f) > 1e-4f)) edit.sunElevationDegrees = elevation;
        if (started) m_moodBefore = m_app->mood();
        if (changed) {
            m_app->setMoodValues(edit);
            m_moodEdited = true;
        }
        if (ended) {
            Application* app = m_app;
            const Mood before = m_moodBefore, after = m_app->mood();
            m_undo.push({ "Mood " + after.name, [app, before] { app->setMoodValues(before); }, [app, after] { app->setMoodValues(after); } });
        }
        ImGui::Spacing();
        ui::icon(fa::CircleInfo, ui::colour(ui::Colour::Muted));
        ImGui::SameLine();
        ImGui::TextWrapped("Save writes this mood into the game's moods folder; the engine's own mood file is left alone.");
        return true;
    }
    default: return false;
    }
}

bool EditorModule::editModel(uint32_t instance) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models) return false;
    const std::string key = scripts ? scripts->placedKey(instance) : std::string();
    PlacedOverride now = decomposePlacement(models->transform(instance));
    now.tint = models->instanceTint(instance);
    now.visible = models->instanceVisible(instance);
    const std::string path = models->modelPath(models->instanceModel(instance));
    ui::field("model", std::filesystem::path(path).filename().string().c_str(), path.c_str()); // the whole path in its tooltip
    if (key.empty()) {
        ImGui::TextDisabled("Placed by C++, not a script: shown, not editable.");
        return false;
    }
    ui::field("saved as", key.c_str(), "Its stable name for saved edits: the script and which of its models.spawn calls made it.");
    PlacedOverride edit = now;
    bool changed = false, started = false, ended = false;
    auto track = [&](bool c) {
        changed |= c;
        started |= ImGui::IsItemActivated();
        ended |= ImGui::IsItemDeactivatedAfterEdit();
    };
    label("position", "Where it stands, in metres (y is up). Drag, or double-click to type.");
    track(ImGui::DragFloat3("##pos", &edit.position.x, 0.02f, 0.0f, 0.0f, "%.2f"));
    label("turn", "How far it is turned about the up axis, in degrees.");
    track(ImGui::DragFloat("##yaw", &edit.yawDegrees, 0.5f, -360.0f, 360.0f, "%.1f deg"));
    label("scale", "How much bigger or smaller than the file it is drawn, per axis.");
    track(ImGui::DragFloat3("##scale", &edit.scale.x, 0.01f, 0.01f, 100.0f, "%.2f"));
    label("tint", "A colour the model's own colours are multiplied by.");
    track(ImGui::ColorEdit3("##tint", &edit.tint.x, ImGuiColorEditFlags_Float));
    label("visible", "Whether it is drawn.");
    track(ImGui::Checkbox("##visible", &edit.visible));
    if (started) m_placedBefore = now;
    if (changed) applyPlacement(key, edit);
    if (ended) {
        const PlacedOverride before = m_placedBefore, after = edit;
        m_undo.push({ "Edit " + key, [this, key, before] { applyPlacement(key, before); }, [this, key, after] { applyPlacement(key, after); } });
    }
    const bool hasEdit = scripts->placedOverrides().models.count(key) != 0;
    ImGui::Spacing();
    if (hasEdit) {
        ui::icon(fa::FloppyDisk, ui::colour(ui::Colour::Muted));
        ImGui::SameLine();
        ImGui::TextDisabled(m_undo.dirty() ? "Edited: Save (Ctrl+S) keeps it." : "Edited and saved.");
    }
    return true;
}

void EditorModule::applyLight(const std::string& key, const LightOverride& o) {
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!scripts) return;
    if (const int slot = scripts->lightSlot(key); slot >= 0) {
        Light& l = m_app->lighting().at(slot);
        l.position = o.position;
        l.color = o.color;
        l.intensity = o.intensity;
        l.range = o.range;
    }
    scripts->setLightOverride(key, o);
}

bool EditorModule::editLight(uint32_t slot) {
    Lighting& l = m_app->lighting();
    if (slot >= uint32_t(Lighting::kMaxLights) && size_t(slot - Lighting::kMaxLights) >= l.manyLights.size()) return false;
    Light& li = slot < uint32_t(Lighting::kMaxLights) ? l.lights[slot] : l.manyLights[slot - uint32_t(Lighting::kMaxLights)];
    // The sun and the fill light are the mood's: edited (and saved) there.
    if (slot < 2 && li.isDirectional && !m_app->mood().name.empty()) {
        ImGui::TextWrapped("This is the mood's %s: change it in the look, where it is saved with the mood.", slot == 0 ? "sun" : "fill light");
        if (ui::button(fa::Palette, "Edit the look", "Pick the look (the mood) in the outliner.")) {
            m_selected = { Item::Kind::Look, 0, "Mood: " + m_app->mood().name };
            m_hasSelection = true;
        }
        return true;
    }
    auto* scripts = m_app->getModule<ScriptModule>();
    const std::string key = scripts ? scripts->lightKey(int(slot)) : std::string();
    if (!key.empty()) {
        // A light a script placed: edited and saved like a placed model.
        ui::field("saved as", key.c_str(), "Its stable name for saved edits: the script and which of its light.point calls made it.");
        LightOverride edit{ li.position, li.color, li.intensity, li.range };
        bool changed = false, started = false, ended = false;
        auto track = [&](bool c) {
            changed |= c;
            started |= ImGui::IsItemActivated();
            ended |= ImGui::IsItemDeactivatedAfterEdit();
        };
        label("position", "Where the light is, in world metres.");
        track(ImGui::DragFloat3("##pos", &edit.position.x, 0.02f, 0.0f, 0.0f, "%.2f"));
        label("colour", "The light's colour, linear RGB (above 1 is brighter).");
        track(ImGui::ColorEdit3("##color", &edit.color.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR));
        label("intensity", "How strong the light is.");
        track(ImGui::DragFloat("##intensity", &edit.intensity, 0.02f, 0.0f, 100.0f, "%.2f"));
        label("range", "How far it reaches before it fades out, in metres.");
        track(ImGui::DragFloat("##range", &edit.range, 0.05f, 0.1f, 500.0f, "%.1f m"));
        if (started) m_lightBefore = LightOverride{ li.position, li.color, li.intensity, li.range };
        if (changed) applyLight(key, edit);
        if (ended) {
            const LightOverride before = m_lightBefore, after = edit;
            m_undo.push({ "Edit " + key, [this, key, before] { applyLight(key, before); }, [this, key, after] { applyLight(key, after); } });
        }
        return true;
    }
    Application* app = m_app;
    auto lightOf = [slot](Lighting& lg) -> Light* {
        if (slot < uint32_t(Lighting::kMaxLights)) return &lg.lights[slot];
        const size_t i = slot - Lighting::kMaxLights;
        return i < lg.manyLights.size() ? &lg.manyLights[i] : nullptr;
    };
    // Each value: drag it live, one undo step when let go.
    auto value = [&](const char* name, const char* tip, int n, float* v, float speed, float lo, float hi, const char* format, int which) {
        label(name, tip);
        ImGui::PushID(which);
        const glm::vec4 before(v[0], n > 1 ? v[1] : 0.0f, n > 2 ? v[2] : 0.0f, 0.0f);
        if (which == 1) ImGui::ColorEdit3("##v", v, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        else if (n == 3) ImGui::DragFloat3("##v", v, speed, lo, hi, format);
        else ImGui::DragFloat("##v", v, speed, lo, hi, format);
        if (ImGui::IsItemActivated()) m_valueBefore = before;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            const glm::vec4 was = m_valueBefore, now(v[0], n > 1 ? v[1] : 0.0f, n > 2 ? v[2] : 0.0f, 0.0f);
            auto set = [app, lightOf, which, n](const glm::vec4& x) {
                Light* t = lightOf(app->lighting());
                if (!t) return;
                float* dst = which == 1 ? &t->color.x : which == 2 ? &t->intensity : which == 3 ? &t->direction.x : which == 4 ? &t->position.x : &t->range;
                for (int i = 0; i < n; ++i) dst[i] = x[i];
            };
            m_undo.push({ std::string("Light ") + name, [set, was] { set(was); }, [set, now] { set(now); } });
        }
        ImGui::PopID();
    };
    value("colour", "The light's colour, linear RGB (above 1 is brighter).", 3, &li.color.x, 0.01f, 0.0f, 0.0f, "%.2f", 1);
    value("intensity", "How strong the light is.", 1, &li.intensity, 0.02f, 0.0f, 100.0f, "%.2f", 2);
    if (li.isDirectional) value("direction", "Which way the light travels (it is normalised by the renderer).", 3, &li.direction.x, 0.01f, -1.0f, 1.0f, "%.2f", 3);
    else {
        value("position", "Where the light is, in world metres.", 3, &li.position.x, 0.02f, 0.0f, 0.0f, "%.2f", 4);
        value("range", "How far a point light reaches before it fades out, in metres.", 1, &li.range, 0.05f, 0.1f, 500.0f, "%.1f m", 5);
    }
    ImGui::Spacing();
    ui::icon(fa::CircleInfo, ui::colour(ui::Colour::Muted));
    ImGui::SameLine();
    ImGui::TextDisabled("Set by C++ code: live only, not saved.");
    return true;
}


bool EditorModule::save(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    std::string where, error, msg;
    bool ok = false;
    if (!scripts) {
        msg = "Nothing to save: this game runs no scripts.";
    } else if (scripts->savePlacedOverrides(&where, &error)) {
        ok = true;
        const size_t placed = scripts->placedOverrides().models.size() + scripts->placedOverrides().lights.size();
        msg = placed == 0 ? std::string("Saved") : "Saved " + std::to_string(placed) + " placed model(s) and light(s) to " + where;
        if (m_moodEdited && !m_app->mood().name.empty() && !gameMoodFolder().empty()) {
            const std::filesystem::path to = gameMoodFolder() / (m_app->mood().name + ".yaml");
            std::string moodError;
            if (saveMoodChanges(m_app->mood(), to, &moodError)) {
                msg += "; mood to " + to.string();
                m_moodEdited = false;
            } else {
                ok = false;
                msg += "; mood not saved: " + moodError;
            }
        }
        if (ok) m_undo.markSaved();
    } else {
        msg = "Not saved: " + error;
    }
    log::get(name())->info("{}", msg);
    m_status = msg;
    m_statusUntil = float(ImGui::GetTime()) + 4.0f;
    if (message) *message = msg;
    return ok;
}

void EditorModule::renderUi() {
    if (!m_app) return;
    if constexpr (dev::kEnabled) bindLua();
    if (!m_menuHooked) {
        m_prefs = editor::loadPrefs();
        m_showInspector = m_prefs.showInspector;
        registerCommands();
        // The menu bar, the activity bar and the status bar go before the dock space.
        m_app->debugUi().setMenuBar([this] { chrome(); });
        m_menuHooked = true;
    }
    pollProblems();
    if (!m_open) return;
    shortcuts();
    const std::vector<Item> items = outline();
    // Screenshots and tests: KKE_EDITOR_SELECT=Sun picks the first row whose name has that in it.
    if (!m_hasSelection)
        if (const char* want = dev::env("KKE_EDITOR_SELECT"); want && *want) select(want);
    // First open: no layout saved for the dock space yet, so lay the panels out.
    if (const unsigned dock = m_app->debugUi().dockSpaceId(); dock != 0) {
        // The second frame: the other panels have been drawn once by then.
        if (!m_layoutChecked && ++m_openFrames >= 2) {
            ImGuiDockNode* node = ImGui::DockBuilderGetNode(dock);
            m_resetLayout = m_resetLayout || !node || node->IsLeafNode();
            m_layoutChecked = true;
        }
        if (m_resetLayout) {
            defaultLayout(dock);
            m_resetLayout = false;
        }
    }
    // Screenshots and tests: KKE_EDITOR_RUN=view.problems,palette.open runs
    // those commands once the layout is in place (the third frame).
    if (!m_runsDone && m_openFrames >= 3) {
        m_runsDone = true;
        if (const char* run = dev::env("KKE_EDITOR_RUN"); run && *run) {
            std::string list = run;
            size_t at = 0;
            while (at <= list.size()) {
                const size_t comma = std::min(list.find(',', at), list.size());
                const std::string id = list.substr(at, comma - at);
                if (!id.empty() && !runCommand(id)) log::get(name())->warn("KKE_EDITOR_RUN: no command '{}' (or it is disabled now)", id);
                at = comma + 1;
            }
        }
    }
    if (m_openFrames < 3) ++m_openFrames;
    sideBar(items);
    inspectorPanel();
    problemsPanel();
    outputPanel();
    centre();
    palette(items);
    if (!m_focusWindow.empty()) {
        ImGui::SetWindowFocus(m_focusWindow.c_str());
        m_focusWindow.clear();
    }
}

} // namespace kke
