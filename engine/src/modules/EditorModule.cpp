#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/ImGuiPlacement.h"
#include "kke/LightProbes.h"
#include "kke/LightPortals.h"
#include "kke/Mood.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"

#include <glm/gtc/quaternion.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace kke {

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

std::vector<std::string> EditorModule::inspect(const Item& item) const {
    std::vector<std::string> out;
    if (!m_app) return out;
    Application& app = *m_app;
    const Lighting& l = app.lighting();
    switch (item.kind) {
    case Item::Kind::Camera: {
        const Camera& c = app.camera();
        out.push_back("position: " + fmt(c.position));
        out.push_back("looks at: " + fmt(c.target));
        out.push_back("field of view: " + fmt(c.fovDegrees) + " deg");
        out.push_back("near / far: " + fmt(c.nearPlane) + " / " + fmt(c.farPlane) + " m");
        break;
    }
    case Item::Kind::Look:
        out.push_back("mood: " + app.mood().name);
        out.push_back("exposure: " + fmt(l.exposure));
        out.push_back("sky: " + std::string(l.sky.kind == Sky::Kind::None ? "none" : l.sky.kind == Sky::Kind::Gradient ? "gradient" : "image"));
        out.push_back("ambient (no sky): " + fmt(l.ambientColor));
        out.push_back("shadows: " + std::string(l.shadowsEnabled ? "on" : "off"));
        break;
    case Item::Kind::Light: {
        if (item.id >= uint32_t(Lighting::kMaxLights) && size_t(item.id - Lighting::kMaxLights) >= l.manyLights.size()) break;
        const Light& li = item.id < uint32_t(Lighting::kMaxLights) ? l.lights[item.id] : l.manyLights[item.id - Lighting::kMaxLights];
        out.push_back(std::string("kind: ") + (li.isDirectional ? "directional" : "point"));
        out.push_back(li.isDirectional ? "direction: " + fmt(li.direction) : "position: " + fmt(li.position));
        out.push_back("colour: " + fmt(li.color));
        out.push_back("intensity: " + fmt(li.intensity));
        if (!li.isDirectional) out.push_back("range: " + fmt(li.range) + " m");
        out.push_back(std::string("casts shadows: ") + (li.isDirectional || li.castsShadows ? "yes" : "no"));
        break;
    }
    case Item::Kind::Model:
        if (auto* models = app.getModule<ModelModule>()) {
            const glm::mat4 t = models->transform(item.id);
            glm::vec3 scale(glm::length(glm::vec3(t[0])), glm::length(glm::vec3(t[1])), glm::length(glm::vec3(t[2])));
            out.push_back("model: " + models->modelPath(models->instanceModel(item.id)));
            out.push_back("position: " + fmt(glm::vec3(t[3])));
            out.push_back("scale: " + fmt(scale));
            out.push_back(std::string("visible: ") + (models->instanceVisible(item.id) ? "yes" : "no"));
            out.push_back("tint: " + fmt(models->instanceTint(item.id)));
        }
        break;
    case Item::Kind::Body:
        if (auto* rb = app.getModule<RigidBodyModule>()) {
            std::vector<RigidWorld::BodyBox> boxes;
            rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
            for (const RigidWorld::BodyBox& b : boxes)
                if (b.id == item.id) {
                    out.push_back("centre: " + fmt(b.center));
                    out.push_back("half size: " + fmt(b.halfExtents));
                    out.push_back("velocity: " + fmt(b.velocity));
                    out.push_back("mass: " + fmt(b.mass) + " kg");
                }
        }
        break;
    case Item::Kind::Probes: {
        const LightProbeGrid& g = app.lightProbes();
        out.push_back("probes: " + std::to_string(g.dims().x) + " x " + std::to_string(g.dims().y) + " x " + std::to_string(g.dims().z));
        out.push_back("from: " + fmt(g.min()));
        out.push_back("to: " + fmt(g.max()));
        out.push_back("spacing: " + fmt(g.cell()));
        const float p = app.lightProbeBakeProgress();
        if (p >= 0.0f) out.push_back("baking: " + std::to_string(int(p * 100.0f)) + "%");
        break;
    }
    case Item::Kind::Portal:
        if (item.id < l.portals.portals.size()) {
            const LightPortal& p = l.portals.portals[item.id];
            out.push_back("centre: " + fmt(p.center));
            out.push_back("size: " + fmt(glm::length(p.halfU) * 2.0f) + " x " + fmt(glm::length(p.halfV) * 2.0f) + " m");
            out.push_back("into the room: " + fmt(p.normal));
            out.push_back("room: " + fmt(p.roomMin) + " .. " + fmt(p.roomMax));
        }
        break;
    case Item::Kind::Module:
        if (item.id < app.modules().size()) {
            const Module* m = app.modules()[item.id];
            out.push_back(std::string("name: ") + m->name());
            out.push_back(std::string("panel shown: ") + (m->uiVisible() ? "yes" : "no"));
        }
        break;
    }
    return out;
}

void EditorModule::renderUi() {
    if (!m_open || !m_app) return;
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
    // Outliner: grouped by kind, filtered by name.
    placeNextDebugWindow(ImVec2(10, 60), ImVec2(320, 520));
    ImGui::Begin("Outliner (F2)");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "filter by name", m_filter, sizeof m_filter);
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
            openGroup = ImGui::TreeNodeEx(head, kind == Item::Kind::Body || kind == Item::Kind::Module ? 0 : ImGuiTreeNodeFlags_DefaultOpen);
        }
        if (openGroup) {
            for (size_t k = i; k < end; ++k) {
                const Item& it = items[k];
                if (!filter.empty() && lower(it.label).find(filter) == std::string::npos) continue;
                const bool selected = m_hasSelection && m_selected.kind == it.kind && m_selected.id == it.id;
                ImGui::PushID(int(k));
                if (ImGui::Selectable(it.label.c_str(), selected)) {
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
    // Inspector: the picked item, live (read-only until ED3).
    placeNextDebugWindow(ImVec2(340, 60), ImVec2(360, 0));
    ImGui::Begin("Inspector");
    if (!m_hasSelection) {
        ImGui::TextDisabled("Pick something in the outliner.");
    } else {
        ImGui::TextUnformatted(m_selected.label.c_str());
        ImGui::Separator();
        for (const std::string& line : inspect(m_selected)) ImGui::TextUnformatted(line.c_str());
        ImGui::Spacing();
        ImGui::TextDisabled("Live and read-only: editing comes next (ED3).");
    }
    ImGui::End();
}

} // namespace kke
