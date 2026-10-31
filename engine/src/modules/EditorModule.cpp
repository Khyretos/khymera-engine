#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/DebugUi.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/ImGuiPlacement.h"
#include "kke/LightProbes.h"
#include "kke/LightPortals.h"
#include "kke/Mood.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"

#include <glm/gtc/quaternion.hpp>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>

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

const char* kindName(EditorModule::Item::Kind k) {
    switch (k) {
    case EditorModule::Item::Kind::Camera: return "Camera";
    case EditorModule::Item::Kind::Look: return "Look";
    case EditorModule::Item::Kind::Light: return "Lights";
    case EditorModule::Item::Kind::Model: return "Models";
    case EditorModule::Item::Kind::Body: return "Bodies";
    case EditorModule::Item::Kind::Probes: return "Light probes";
    case EditorModule::Item::Kind::Portal: return "Light portals";
    case EditorModule::Item::Kind::Module: return "Modules";
    }
    return "";
}

constexpr const char* kOutliner = "\xef\x83\x8a  Outliner###Outliner"; // fa::ListUl
constexpr const char* kInspector = "\xef\x87\x9e  Inspector###Inspector"; // fa::Sliders

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

void EditorModule::init(Application& app) {
    m_app = &app;
    if (const char* e = dev::env("KKE_EDITOR"); e && *e == '1') setOpen(true);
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

const char* kindTip(EditorModule::Item::Kind k) {
    using K = EditorModule::Item::Kind;
    switch (k) {
    case K::Camera: return "The camera the game is seen through. Click to inspect it.";
    case K::Look: return "The scene's look: mood, sky, exposure and shadows. Click to inspect it.";
    case K::Light: return "A light in the scene: the sun, a light slot or a lamp. Click to inspect it.";
    case K::Model: return "A model drawn in the scene (an instance of a model file). Click to inspect it.";
    case K::Body: return "A physics body (Jolt): static, kinematic or dynamic. Click to inspect it.";
    case K::Probes: return "The baked light probe grid that lights things from around them. Click to inspect it.";
    case K::Portal: return "A light portal: a window or door that lets the sky's light into a room. Click to inspect it.";
    case K::Module: return "A module: one part of the engine or the game running this frame. Click to inspect it.";
    }
    return "";
}

const char* groupTip(EditorModule::Item::Kind k) {
    using K = EditorModule::Item::Kind;
    switch (k) {
    case K::Light: return "Every light that is switched on. Open to list them.";
    case K::Model: return "Every model instance in the scene. Open to list them.";
    case K::Body: return "Every physics body. Open to list them.";
    case K::Portal: return "Every light portal. Open to list them.";
    case K::Module: return "Every module running, in update order. Open to list them.";
    default: return "Open to list them.";
    }
}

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
    // Outliner on the left, inspector on the right, every other developer
    // panel (console, performance, the modules' own) tabbed along the
    // bottom, the game in between.
    ImGui::DockBuilderRemoveNodeChildNodes(dockId);
    ImGuiID middle = dockId;
    const ImGuiID left = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.22f, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.28f, nullptr, &middle);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, 0.3f, nullptr, &middle);
    ImGui::DockBuilderDockWindow(kOutliner, left);
    ImGui::DockBuilderDockWindow(kInspector, right);
    const ImGuiWindowFlags notPanel = ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_Popup | ImGuiWindowFlags_NoDocking;
    for (ImGuiWindow* w : GImGui->Windows) {
        if ((w->Flags & notPanel) || !w->WasActive || w->Name[0] == '#' || std::strcmp(w->Name, "Debug##Default") == 0) continue;
        if (std::strstr(w->Name, "###Outliner") || std::strstr(w->Name, "###Inspector")) continue;
        ImGui::DockBuilderDockWindow(w->Name, bottom);
    }
    ImGui::DockBuilderFinish(dockId);
}

void EditorModule::menuBar() {
    if (!m_open || !m_app) return;
    Application& app = *m_app;
    if (!ImGui::BeginMainMenuBar()) return;
    ui::icon(fa::Compass);
    ui::tip("Kreative Kompas live editor. F2 shows and hides it; the game keeps running underneath.");
    if (ui::beginMenu(fa::TableColumns, "Panels", "Show or hide the editor's panels.")) {
        if (ui::menuItem(fa::ListUl, "Outliner", nullptr, m_showOutliner, "What the game is made of right now, grouped by kind.")) m_showOutliner = !m_showOutliner;
        if (ui::menuItem(fa::Sliders, "Inspector", nullptr, m_showInspector, "The details of what is picked in the outliner.")) m_showInspector = !m_showInspector;
        ImGui::Separator();
        bool dev = false;
        for (Module* m : app.modules()) dev = dev || (m != this && m->uiVisible());
        if (ui::menuItem(fa::Wrench, "Module panels", nullptr, dev, "Every module's own developer panel (stats and switches).")) {
            for (Module* m : app.modules())
                if (m != this) m->setUiVisible(!dev);
        }
        ImGui::EndMenu();
    }
    if (ui::beginMenu(fa::WindowRestore, "Layout", "Save the panel layout on screen or bring back a saved one.")) {
        if (ui::menuItem(fa::ArrowsRotate, "Default layout", nullptr, false, "Outliner left, inspector right, the game in the middle.")) m_resetLayout = true;
        ImGui::Separator();
        const std::vector<std::string> saved = layouts();
        if (saved.empty()) ImGui::TextDisabled("No saved layouts yet");
        for (const std::string& n : saved) {
            ImGui::PushID(n.c_str());
            if (ui::menuItem(fa::FolderOpen, n.c_str(), nullptr, false, "Bring back this saved layout.")) loadLayout(n);
            ImGui::PopID();
        }
        ImGui::Separator();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
        ImGui::InputTextWithHint("##layoutname", "layout name", m_layoutName, sizeof m_layoutName);
        ui::tip("A name for the layout on screen: letters, digits, spaces, - and _.");
        ImGui::SameLine();
        ImGui::BeginDisabled(!validLayoutName(m_layoutName));
        if (ui::button(fa::FloppyDisk, "Save", "Keep the layout on screen under this name.") && saveLayout(m_layoutName)) {
            m_layoutName[0] = 0;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndMenu();
    }
    // Play controls in the middle of the bar.
    const float side = ImGui::GetFrameHeight();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (ImGui::GetWindowWidth() - side * 3.0f) * 0.5f));
    if (app.isPaused()) {
        if (ui::iconButton(fa::Play, "play", "Play: the game runs again.")) app.setPaused(false);
    } else if (ui::iconButton(fa::Pause, "pause", "Pause: the game stops but stays drawn, so it can be looked at.")) {
        app.setPaused(true);
    }
    ImGui::BeginDisabled(!app.isPaused());
    if (ui::iconButton(fa::ForwardStep, "step", "Step: advance the paused game by one frame.")) app.stepOneFrame();
    ImGui::EndDisabled();
    // Frame rate on the right.
    char rate[48];
    std::snprintf(rate, sizeof rate, "%.0f fps", double(ImGui::GetIO().Framerate));
    const float w = ImGui::CalcTextSize(rate).x + side + ImGui::GetStyle().ItemSpacing.x * 2.0f;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - w));
    ui::icon(fa::Gauge);
    ImGui::TextUnformatted(rate);
    ui::tip("Frames drawn per second, averaged over the last second.");
    ImGui::EndMainMenuBar();
}

void EditorModule::outlinerPanel(const std::vector<Item>& items) {
    if (!m_showOutliner) return;
    placeNextDebugWindow(ImVec2(10, 60), ImVec2(320, 520));
    if (!ImGui::Begin(kOutliner, &m_showOutliner)) {
        ImGui::End();
        return;
    }
    ui::icon(fa::MagnifyingGlass);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "filter by name", m_filter, sizeof m_filter);
    ui::tip("Show only the rows whose name has this in it.");
    const std::string filter = lower(m_filter);
    ImGui::BeginChild("rows");
    size_t i = 0;
    while (i < items.size()) {
        const Item::Kind kind = items[i].kind;
        size_t end = i;
        while (end < items.size() && items[end].kind == kind) ++end;
        const bool single = end - i == 1 && (kind == Item::Kind::Camera || kind == Item::Kind::Look || kind == Item::Kind::Probes);
        bool openGroup = true;
        if (!single) {
            char head[64];
            std::snprintf(head, sizeof head, "%s (%zu)", kindName(kind), end - i);
            openGroup = ui::treeNode(iconOf(items[i]), head, !(kind == Item::Kind::Body || kind == Item::Kind::Module), groupTip(kind));
        }
        if (openGroup) {
            for (size_t k = i; k < end; ++k) {
                const Item& it = items[k];
                if (!filter.empty() && lower(it.label).find(filter) == std::string::npos) continue;
                const bool selected = m_hasSelection && m_selected.kind == it.kind && m_selected.id == it.id;
                ImGui::PushID(int(k));
                if (ui::selectable(iconOf(it), it.label.c_str(), selected, kindTip(it.kind))) {
                    m_selected = it;
                    m_hasSelection = true;
                }
                ImGui::PopID();
            }
            if (!single) ImGui::TreePop();
        }
        i = end;
    }
    ImGui::EndChild();
    ImGui::End();
}

void EditorModule::inspectorPanel() {
    if (!m_showInspector) return;
    placeNextDebugWindow(ImVec2(340, 60), ImVec2(360, 0));
    if (!ImGui::Begin(kInspector, &m_showInspector)) {
        ImGui::End();
        return;
    }
    if (!m_hasSelection) {
        ImGui::TextDisabled("Pick something in the outliner.");
    } else {
        ui::heading(iconOf(m_selected), m_selected.label.c_str());
        ImGui::Separator();
        if (ImGui::BeginTable("fields", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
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
        ImGui::Spacing();
        ui::icon(fa::CircleInfo, ui::colour(ui::Colour::Muted));
        ImGui::SameLine();
        ImGui::TextDisabled("Live. Editing values comes next (ED3).");
    }
    ImGui::End();
}

void EditorModule::renderUi() {
    if (!m_app) return;
    if (!m_menuHooked) {
        m_app->debugUi().setMenuBar([this] { menuBar(); });
        m_menuHooked = true;
    }
    if (!m_open) return;
    const std::vector<Item> items = outline();
    // Screenshots and tests: KKE_EDITOR_SELECT=Sun picks the first row whose name has that in it.
    if (!m_hasSelection)
        if (const char* want = dev::env("KKE_EDITOR_SELECT"); want && *want)
            for (const Item& it : items)
                if (lower(it.label).find(lower(want)) != std::string::npos) {
                    m_selected = it;
                    m_hasSelection = true;
                    break;
                }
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
    outlinerPanel(items);
    inspectorPanel();
}

} // namespace kke
