// The editor's Crowd panel (phase 3, step 5, docs/EDITOR.md "The Crowd
// panel"): every AI world (kke::ai::AiWorld: animals and people with needs,
// moods and a day) and every navmesh crowd (kke::ai::Crowd) a game shows the
// editor (kke/LiveWatch.h), live. A table of them, the agents of the picked
// one with what each is doing, and for the picked agent its needs and moods
// as graphs over the last minutes (editor::ChannelHistory, as the Lighting
// panel's weather graphs). The scene view draws the agents, the picked one's
// path and goal, and the places the animals use (dens, water, food: where
// they spawn and return to).
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorLook.h"
#include "kke/EditorUi.h"
#include "kke/EditorView.h"
#include "kke/LiveWatch.h"
#include "kke/Log.h"
#include "kke/ai/AiWorld.h"
#include "kke/ai/Crowd.h"

#include <glm/glm.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using namespace editor_windows;

namespace {

struct SourceRow {
    std::string key; // "ai:<name>" or "crowd:<name>"
    std::string name;
    bool isAi = false;
    const ai::AiWorld* ai = nullptr;
    const ai::Crowd* crowd = nullptr;
    size_t agents = 0;
};

std::string lower(std::string s) {
    for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

std::vector<SourceRow> sourceRows() {
    std::vector<SourceRow> rows;
    for (const watch::AiSource& s : watch::aiWorlds()) {
        if (!s.world) continue;
        SourceRow r;
        r.key = "ai:" + s.name;
        r.name = s.name;
        r.isAi = true;
        r.ai = s.world;
        for (const ai::Agent& a : s.world->agents()) r.agents += a.actor ? 0 : 1;
        rows.push_back(std::move(r));
    }
    for (const watch::CrowdSource& s : watch::crowds()) {
        if (!s.crowd) continue;
        SourceRow r;
        r.key = "crowd:" + s.name;
        r.name = s.name;
        r.crowd = s.crowd;
        r.agents = s.crowd->count();
        rows.push_back(std::move(r));
    }
    return rows;
}

// A colour for an action name: the same action, the same colour, in every view of it.
ImU32 actionColour(const std::string& action) {
    size_t h = std::hash<std::string>()(action);
    const float hue = float(h % 360) / 360.0f;
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB(hue, 0.65f, 0.95f, r, g, b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1.0f));
}

std::vector<std::string> channelNames(const ai::Agent& a) {
    std::vector<std::string> names;
    for (const auto& n : a.needs) names.push_back(n.first);
    for (size_t e = 0; e < ai::kEmotions; ++e) names.push_back(ai::emotionName(ai::Emotion(e)));
    names.push_back("hurt");
    return names;
}

std::vector<float> channelValues(const ai::Agent& a) {
    std::vector<float> v;
    for (const auto& n : a.needs) v.push_back(n.second);
    for (size_t e = 0; e < ai::kEmotions; ++e) v.push_back(a.emotions.level[e]);
    v.push_back(a.hurt);
    return v;
}

} // namespace

struct CrowdViewState {
    std::string picked;    // SourceRow::key
    uint32_t agent = 0;    // the picked agent's id (0: none)
    bool visible = false;
    bool showAgents = true, showPaths = true, showPlaces = true;
    editor::ChannelHistory history;
    std::string historyKey; // "<source>#<agent>": what the history is of
    std::string want;       // KKE_EDITOR_CROWD: pick this source (part of its name) once it exists
    int wantFrames = 0;
    // KKE_EDITOR_CROWD_STEP=next,paths,places,agents,hide: one every 90 frames once a source is picked (screenshots).
    std::vector<std::string> steps;
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
    int focusFrames = 0;
    char filter[64] = {};
};

CrowdViewState& EditorModule::crowdView() const {
    if (!m_crowdView) m_crowdView = std::make_shared<CrowdViewState>();
    return *m_crowdView;
}

void EditorModule::showCrowd(const std::string& name) {
    openView(Workspace::Scene);
    m_showCrowd = true;
    crowdView().want = name.empty() ? "*" : name;
    crowdView().focusFrames = 30;
    focusWindow(kCrowd);
}

// The agent ids of a source, in order.
namespace {
std::vector<uint32_t> agentIds(const SourceRow& r) {
    std::vector<uint32_t> ids;
    if (r.ai) {
        for (const ai::Agent& a : r.ai->agents())
            if (!a.actor) ids.push_back(a.id);
    } else if (r.crowd) {
        ids = r.crowd->agents();
        std::sort(ids.begin(), ids.end());
    }
    return ids;
}
} // namespace

// KKE_EDITOR_CROWD_STEP: the panel's choices one after another (next: the next agent, paths, places, agents, hide), for the PC job's screenshots.
void EditorModule::crowdStep(CrowdViewState& c, const std::vector<uint32_t>& ids) {
    if (!c.stepsRead) {
        c.stepsRead = true;
        if (const char* e = dev::env("KKE_EDITOR_CROWD_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) c.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (c.stepNext >= c.steps.size() || m_openFrames < 3 || ++c.stepWait < 90) return;
    c.stepWait = 0;
    const std::string what = c.steps[c.stepNext++];
    if (what == "next") {
        if (ids.empty()) return;
        auto it = std::upper_bound(ids.begin(), ids.end(), c.agent);
        c.agent = it == ids.end() ? ids.front() : *it;
    } else if (what == "paths") {
        c.showPaths = !c.showPaths;
    } else if (what == "places") {
        c.showPlaces = !c.showPlaces;
    } else if (what == "agents") {
        c.showAgents = !c.showAgents;
    } else if (what == "hide") {
        c.showAgents = c.showPaths = c.showPlaces = false;
    } else if (what == "show") {
        c.showAgents = c.showPaths = c.showPlaces = true;
    } else {
        log::get(name())->warn("KKE_EDITOR_CROWD_STEP: unknown step '{}' (next, paths, places, agents, hide, show)", what);
    }
}

void EditorModule::crowdPanel() {
    CrowdViewState& c = crowdView();
    if (c.focusFrames > 0 && m_showCrowd) {
        --c.focusFrames;
        focusWindow(kCrowd);
    }
    const std::vector<SourceRow> rows = sourceRows();
    if (!c.want.empty() && m_openFrames >= 3) {
        for (const SourceRow& r : rows)
            if (c.want == "*" ? r.agents > 0 : lower(r.name).find(lower(c.want)) != std::string::npos) {
                c.picked = r.key;
                c.agent = 0;
                c.want.clear();
                break;
            }
        if (!c.want.empty() && ++c.wantFrames > 600) {
            log::get(name())->warn("Crowd panel: nothing named like '{}' turned up", c.want);
            c.want.clear();
        }
    }
    const SourceRow* src = nullptr;
    for (const SourceRow& r : rows)
        if (r.key == c.picked) src = &r;
    if (!src && !rows.empty()) {
        src = &rows.front();
        for (const SourceRow& r : rows)
            if (r.agents > 0) {
                src = &r; // the first with anyone in it
                break;
            }
        c.picked = src->key;
        c.agent = 0;
    }
    // Its agents, and the picked one (the first when none yet).
    std::vector<uint32_t> ids;
    if (src) {
        ids = agentIds(*src);
        if (!ids.empty() && std::find(ids.begin(), ids.end(), c.agent) == ids.end()) c.agent = ids.front();
        if (ids.empty()) c.agent = 0;
    }
    if (src && m_showCrowd) crowdStep(c, ids);
    // The picked agent's needs and moods, sampled while the game's clock runs.
    if (src && src->ai && c.agent != 0) {
        if (const ai::Agent* a = src->ai->agent(c.agent)) {
            const std::string key = src->key + "#" + std::to_string(c.agent);
            if (key != c.historyKey) {
                c.history.setChannels(channelNames(*a));
                c.historyKey = key;
            }
            c.history.add(float(src->ai->time()), channelValues(*a));
        }
    }

    if (!m_showCrowd) {
        c.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(nf::CodOrganization).s) + "  Crowd" + kCrowd;
    c.visible = ImGui::Begin(title.c_str(), &m_showCrowd);
    if (!c.visible) {
        ImGui::End();
        return;
    }
    const float fs = ImGui::GetFontSize();
    if (rows.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("No crowd here. A game shows its AI world or navmesh crowd to the editor with kke::watch::add(\"name\", world) "
                            "(a watch::Scope takes it off again). The crowd demo's wild edge does: ./kke demo crowd_demo.");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }

    const float side = std::max(fs * 24.0f, ImGui::GetContentRegionAvail().x * 0.38f);
    const float listW = ImGui::GetContentRegionAvail().x - side - ImGui::GetStyle().ItemSpacing.x;
    // ---- the sources and the picked one's agents
    ImGui::BeginChild("##crowdlist", ImVec2(listW, 0.0f));
    ui::toggle(nf::CodPerson, "Agents##marks", &c.showAgents, "Agents", "Draws every agent of the picked crowd in the scene view, coloured by what it is doing.");
    ImGui::SameLine();
    ui::toggle(nf::CodGraphLine, "Paths##marks", &c.showPaths, "Paths", "Draws the picked agent's path to its goal (and its heading) in the scene view.");
    ImGui::SameLine();
    ui::toggle(nf::CodPin, "Places##marks", &c.showPlaces, "Places", "Draws the places the animals use (dens, water, food: where they live and return to) as rings with their kind.");
    if (ImGui::BeginTable("##sources", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp, ImVec2(0.0f, fs * 4.5f))) {
        ImGui::TableSetupColumn("Crowd", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Agents", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("Moving", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableHeadersRow();
        for (const SourceRow& r : rows) {
            ImGui::TableNextRow();
            ImGui::PushID(r.key.c_str());
            ImGui::TableSetColumnIndex(0);
            if (ui::selectable(r.isAi ? nf::CodOrganization : nf::CodPerson, (r.name + "##src").c_str(), r.key == c.picked,
                               r.isAi ? "An AI world: animals and people with needs, moods and a day." : "A navmesh crowd: agents walking to their targets."))
                if (r.key != c.picked) {
                    c.picked = r.key;
                    c.agent = 0;
                }
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(r.isAi ? "AI world" : "Navmesh crowd");
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%zu", r.agents);
            ImGui::TableSetColumnIndex(3);
            size_t moving = 0;
            if (r.ai)
                for (const ai::Agent& a : r.ai->agents()) moving += !a.actor && glm::dot(a.velocity, a.velocity) > 0.01f ? 1 : 0;
            else
                for (uint32_t id : r.crowd->agents()) moving += glm::dot(r.crowd->velocity(id), r.crowd->velocity(id)) > 0.01f ? 1 : 0;
            ImGui::Text("%zu", moving);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (src && src->ai) {
        // The species: how many of each, and what they are doing most.
        std::vector<std::pair<std::string, int>> census;
        for (const ai::Agent& a : src->ai->agents()) {
            if (a.actor) continue;
            const ai::Species* s = src->ai->speciesOf(a.id);
            const std::string label = s ? s->label : "?";
            auto it = std::find_if(census.begin(), census.end(), [&](const auto& p) { return p.first == label; });
            if (it == census.end()) census.emplace_back(label, 1);
            else ++it->second;
        }
        std::string line;
        for (const auto& [label, n] : census) line += (line.empty() ? "" : ", ") + label + " " + std::to_string(n);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", line.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::SetNextItemWidth(fs * 12.0f);
    ImGui::InputTextWithHint("##crowdfilter", "Filter agents", c.filter, sizeof(c.filter));
    if (ImGui::BeginTable("##agents", src && src->ai ? 5 : 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV |
                                                                    ImGuiTableFlags_SizingStretchProp,
                          ImVec2(0.0f, ImGui::GetContentRegionAvail().y))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Agent", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        if (src && src->ai) ImGui::TableSetupColumn("Doing", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        else ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Speed", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("Where", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        if (src && src->ai) ImGui::TableSetupColumn("Most needed", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableHeadersRow();
        std::vector<uint32_t> shown;
        const std::string filter = c.filter;
        for (uint32_t id : ids) {
            if (!filter.empty()) {
                std::string label = std::to_string(id);
                if (src->ai)
                    if (const ai::Species* s = src->ai->speciesOf(id)) label += " " + s->label + " " + src->ai->actionName(id);
                if (label.find(filter) == std::string::npos) continue;
            }
            shown.push_back(id);
        }
        ImGuiListClipper clip;
        clip.Begin(int(shown.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const uint32_t id = shown[size_t(i)];
                ImGui::TableNextRow();
                ImGui::PushID(int(id));
                ImGui::TableSetColumnIndex(0);
                glm::vec3 pos(0.0f), vel(0.0f);
                std::string label = "#" + std::to_string(id), doing, need;
                if (src->ai) {
                    const ai::Agent* a = src->ai->agent(id);
                    if (!a) {
                        ImGui::PopID();
                        continue;
                    }
                    if (const ai::Species* s = src->ai->speciesOf(id)) label = s->label + " #" + std::to_string(id);
                    pos = a->position;
                    vel = a->velocity;
                    doing = src->ai->actionName(id);
                    float worst = -1.0f;
                    for (const auto& n : a->needs)
                        if (n.second > worst) {
                            worst = n.second;
                            need = n.first + " " + std::to_string(int(std::lround(n.second * 100.0f))) + "%";
                        }
                } else {
                    pos = src->crowd->position(id);
                    vel = src->crowd->velocity(id);
                    doing = src->crowd->arrived(id) ? "arrived" : glm::dot(vel, vel) > 0.01f ? "walking" : "waiting";
                }
                if (ui::selectable(nf::CodPerson, (label + "##row").c_str(), id == c.agent, "Pick it: its path and graphs show.")) c.agent = id;
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(doing.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.1f m/s", double(glm::length(vel)));
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%.0f, %.0f", double(pos.x), double(pos.z));
                if (src->ai) {
                    ImGui::TableSetColumnIndex(4);
                    ImGui::TextUnformatted(need.c_str());
                }
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- the picked agent: what it is and how it feels, over time
    ImGui::BeginChild("##crowdside", ImVec2(0.0f, 0.0f));
    if (!src || c.agent == 0) {
        ImGui::TextDisabled("Pick an agent in the list.");
        ImGui::EndChild();
        ImGui::End();
        return;
    }
    if (src->ai) {
        const ai::Agent* a = src->ai->agent(c.agent);
        const ai::Species* s = src->ai->speciesOf(c.agent);
        if (!a) {
            ImGui::TextDisabled("Gone.");
            ImGui::EndChild();
            ImGui::End();
            return;
        }
        ui::heading(nf::CodPerson, ((s ? s->label : std::string("Agent")) + " #" + std::to_string(c.agent)).c_str());
        ImGui::TextDisabled("%s, %.1f m/s", src->ai->actionName(c.agent).c_str(), double(glm::length(a->velocity)));
        ImGui::TextDisabled("feels %s", a->emotions.label());
        // Needs as bars, 0 (fine) to 1 (urgent).
        ImGui::SeparatorText("Needs");
        for (const auto& n : a->needs) {
            char buf[48];
            std::snprintf(buf, sizeof buf, "%s %d%%", n.first.c_str(), int(std::lround(n.second * 100.0f)));
            ImGui::ProgressBar(std::clamp(n.second, 0.0f, 1.0f), ImVec2(-fs * 0.5f, 0.0f), buf);
        }
        // The graphs: every need, then the moods that are up.
        ImGui::SeparatorText("Over the last minutes");
        const float h = fs * 2.6f;
        auto graph = [&](size_t channel) {
            std::vector<float> v(c.history.size());
            for (size_t i = 0; i < v.size(); ++i) v[i] = c.history.at(channel, i);
            char label[64];
            std::snprintf(label, sizeof label, "%s %.0f%%", c.history.name(channel).c_str(), double(c.history.latest(channel) * 100.0f));
            ImGui::PlotLines(("##g" + std::to_string(channel)).c_str(), v.data(), int(v.size()), 0, label, 0.0f, 1.0f, ImVec2(-fs * 0.5f, h));
        };
        auto peak = [&](size_t channel) {
            float m = 0.0f;
            for (size_t i = 0; i < c.history.size(); ++i) m = std::max(m, c.history.at(channel, i));
            return m;
        };
        if (c.history.size() >= 2 && c.history.channels() == a->needs.size() + ai::kEmotions + 1) {
            for (size_t n = 0; n < a->needs.size(); ++n) graph(n);
            for (size_t e = 0; e < ai::kEmotions; ++e)
                if (peak(a->needs.size() + e) > 0.05f) graph(a->needs.size() + e); // moods that were up in the window
        } else {
            ImGui::TextDisabled("Collecting... the graphs fill while the game runs.");
        }
    } else {
        const glm::vec3 pos = src->crowd->position(c.agent), vel = src->crowd->velocity(c.agent);
        ui::heading(nf::CodPerson, ("Agent #" + std::to_string(c.agent)).c_str());
        ImGui::TextDisabled("%s", src->crowd->arrived(c.agent) ? "arrived" : "walking to its target");
        ImGui::Text("at %.1f, %.1f, %.1f", double(pos.x), double(pos.y), double(pos.z));
        ImGui::Text("%.2f m/s", double(glm::length(vel)));
        ImGui::TextDisabled("%zu of %d places in the crowd are taken.", src->crowd->count(), src->crowd->capacity());
    }
    ImGui::EndChild();
    ImGui::End();
}

// The picked crowd's agents, the picked agent's path and the places in the scene view.
void EditorModule::crowdOverlay(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_crowdView || !m_showCrowd || !m_crowdView->visible) return;
    CrowdViewState& c = *m_crowdView;
    for (const SourceRow& r : sourceRows()) {
        if (r.key != c.picked) continue;
        glm::vec2 a, b;
        if (r.ai) {
            if (c.showPlaces)
                for (const ai::Place& p : r.ai->places()) {
                    if (!editor::projectPoint(viewProj, rect, p.position, a)) continue;
                    // The ring's size from where the ring's edge lands on the screen.
                    float radius = 6.0f;
                    if (editor::projectPoint(viewProj, rect, p.position + glm::vec3(p.radius, 0.0f, 0.0f), b)) radius = std::clamp(std::hypot(b.x - a.x, b.y - a.y), 4.0f, 120.0f);
                    const ImU32 col = actionColour(p.kind);
                    dl->AddCircle(ImVec2(a.x, a.y), radius, col, 0, 1.5f);
                    dl->AddText(ImVec2(a.x + 4.0f, a.y - 14.0f), col, p.kind.c_str());
                }
            if (c.showAgents)
                for (const ai::Agent& ag : r.ai->agents()) {
                    if (ag.actor || !editor::projectPoint(viewProj, rect, ag.position, a)) continue;
                    dl->AddCircleFilled(ImVec2(a.x, a.y), ag.id == c.agent ? 5.0f : 3.0f, actionColour(r.ai->actionName(ag.id)));
                }
            if (const ai::Agent* ag = r.ai->agent(c.agent); ag && editor::projectPoint(viewProj, rect, ag->position, a)) {
                dl->AddCircle(ImVec2(a.x, a.y), 9.0f, ui::colour(ui::Colour::Info), 0, 2.0f);
                if (c.showPaths) {
                    glm::vec3 from = ag->position;
                    for (size_t i = ag->pathIndex; i < ag->path.size(); ++i) {
                        if (editor::projectSegment(viewProj, rect, from, ag->path[i], a, b)) dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), ui::colour(ui::Colour::Teal, 0.9f), 2.0f);
                        from = ag->path[i];
                    }
                    if (editor::projectPoint(viewProj, rect, ag->pathGoal, a)) dl->AddCircle(ImVec2(a.x, a.y), 6.0f, ui::colour(ui::Colour::Orange), 0, 2.0f);
                    if (editor::projectSegment(viewProj, rect, ag->position, ag->position + glm::vec3(ag->velocity.x, 0.0f, ag->velocity.z), a, b))
                        dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), ui::colour(ui::Colour::Warn), 2.0f);
                }
            }
        } else if (r.crowd) {
            for (uint32_t id : r.crowd->agents()) {
                const glm::vec3 p = r.crowd->position(id);
                if (!editor::projectPoint(viewProj, rect, p, a)) continue;
                const bool moving = glm::dot(r.crowd->velocity(id), r.crowd->velocity(id)) > 0.01f;
                if (c.showAgents) dl->AddCircleFilled(ImVec2(a.x, a.y), id == c.agent ? 5.0f : 3.0f, ui::colour(moving ? ui::Colour::Good : ui::Colour::Muted));
                if (id == c.agent) {
                    dl->AddCircle(ImVec2(a.x, a.y), 9.0f, ui::colour(ui::Colour::Info), 0, 2.0f);
                    if (c.showPaths && editor::projectSegment(viewProj, rect, p, p + r.crowd->velocity(id), a, b))
                        dl->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), ui::colour(ui::Colour::Warn), 2.0f);
                }
            }
        }
        return;
    }
}

} // namespace kke
