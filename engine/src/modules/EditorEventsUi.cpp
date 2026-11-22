// The events graph (docs/EDITOR.md "The events graph"): who runs each hook
// event and who listens to it, as three columns joined by wires. On the
// left what ran events (the engine's C++, or a script with hook.Run), in the
// middle the events, on the right each listener (hook.Add: its script, its
// name and the line its function starts on). A wire's thickness and number
// say how often; resting on anything lights its wires and says what it is;
// clicking picks it in the scene tree (the inspector shows the rest), and a
// listener's Open goes to its line. Filled from ScriptVM::listing() (hook.Run
// counts who ran it since the start: Listing::firedBy), read twice a second.
#include "kke/modules/EditorModule.h"
#include "kke/Platform.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/ScriptVM.h"
#include "kke/modules/ScriptModule.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;

namespace {
std::string baseName(const std::string& path) { return path.empty() ? std::string("engine (C++)") : std::filesystem::path(path).filename().string(); }

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string count(uint64_t n) {
    char b[32];
    if (n >= 1000000) std::snprintf(b, sizeof b, "%.1fM", double(n) / 1e6);
    else if (n >= 10000) std::snprintf(b, sizeof b, "%.0fk", double(n) / 1e3);
    else std::snprintf(b, sizeof b, "%llu", static_cast<unsigned long long>(n));
    return b;
}

// What the graph shows, rebuilt from the listing.
struct EventsGraph {
    struct Node {
        std::string label, tip, select; // select: the scene tree row to pick on click
        std::string file;               // a listener's file (Open goes there)
        int line = 0;
        ImVec2 at{}, size{};
    };
    struct Wire {
        int from = 0, to = 0; // left -> event, or event -> right
        uint64_t times = 0;   // left wires: how often; right wires: 0
    };
    std::vector<Node> firers, events, listeners;
    std::vector<Wire> fires, listens;
    double builtAt = -1.0;
};

EventsGraph build(const ScriptVM::Listing& l, const std::map<std::string, std::string>& docs, const std::string& filter) {
    EventsGraph g;
    const std::string want = lower(filter);
    std::map<std::string, int> eventAt, firerAt;
    auto event = [&](const std::string& e) {
        if (auto it = eventAt.find(e); it != eventAt.end()) return it->second;
        EventsGraph::Node n;
        n.label = e;
        n.select = e;
        const auto f = l.fired.find(e);
        const uint64_t ran = f == l.fired.end() ? 0 : f->second;
        const auto d = docs.find(e);
        n.tip = (d != docs.end() && !d->second.empty() ? d->second : std::string("A game's own event: a script runs it (hook.Run) for others to hear.")) +
                "\nRan " + std::to_string(ran) + " times since the start. Click to pick it in the scene tree.";
        g.events.push_back(n);
        return eventAt[e] = int(g.events.size() - 1);
    };
    auto matches = [&](const std::string& e, const std::string& extra) {
        return want.empty() || lower(e).find(want) != std::string::npos || lower(extra).find(want) != std::string::npos;
    };
    for (const auto& [e, by] : l.firedBy) {
        for (const auto& [who, times] : by) {
            if (!matches(e, baseName(who))) continue;
            int fi;
            if (auto it = firerAt.find(who); it != firerAt.end()) fi = it->second;
            else {
                EventsGraph::Node n;
                n.label = baseName(who);
                n.select = who.empty() ? std::string() : n.label;
                n.tip = who.empty() ? std::string("The engine's own code: it runs the engine's events (Think every frame, Hit, Spawn...).")
                                    : "A script that runs events with hook.Run: " + who + ". Click to pick it in the scene tree.";
                g.firers.push_back(n);
                fi = firerAt[who] = int(g.firers.size() - 1);
            }
            g.fires.push_back({ fi, event(e), times });
        }
    }
    for (const ScriptVM::HookInfo& h : l.hooks) {
        if (!matches(h.event, baseName(h.source) + " " + h.name)) continue;
        EventsGraph::Node n;
        n.label = baseName(h.source) + "  '" + h.name + "'  :" + std::to_string(h.line);
        n.select = baseName(h.source);
        n.file = h.file.empty() ? h.source : h.file;
        n.line = h.line;
        n.tip = "hook.Add(\"" + h.event + "\", \"" + h.name + "\", ...) in " + h.source + "; its function starts at line " + std::to_string(h.line) +
                ".\nClick to pick the script; double-click opens the file.";
        g.listeners.push_back(n);
        g.listens.push_back({ event(h.event), int(g.listeners.size() - 1), 0 });
    }
    // Events in name order, the engine first among the firers: fewer wires cross.
    std::vector<int> order(g.events.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return g.events[size_t(a)].label < g.events[size_t(b)].label; });
    std::vector<int> where(order.size());
    std::vector<EventsGraph::Node> sorted;
    for (size_t k = 0; k < order.size(); ++k) {
        where[size_t(order[k])] = int(k);
        sorted.push_back(g.events[size_t(order[k])]);
    }
    g.events = std::move(sorted);
    for (auto& w : g.fires) w.to = where[size_t(w.to)];
    for (auto& w : g.listens) w.from = where[size_t(w.from)];
    std::stable_sort(g.listens.begin(), g.listens.end(), [](const EventsGraph::Wire& a, const EventsGraph::Wire& b) { return a.from < b.from; });
    std::vector<EventsGraph::Node> lsorted;
    for (auto& w : g.listens) {
        lsorted.push_back(g.listeners[size_t(w.to)]);
        w.to = int(lsorted.size() - 1);
    }
    g.listeners = std::move(lsorted);
    return g;
}

void openFile(const std::string& file, spdlog::logger& logger) {
    if (file.empty()) return;
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(file, ec);
    const std::string url = "file://" + (ec ? file : abs.generic_string());
    std::string why;
    if (!platform::openUrl(url, &why)) logger.warn("Could not open {}: {}", url, why);
}
} // namespace

bool EditorModule::showEvents() {
    openView(Workspace::Graph, editor_windows::kEvents);
    m_showEvents = true;
    focusWindow(editor_windows::kEvents);
    return true;
}

void EditorModule::eventsPanel() {
    if (!m_showEvents) return;
    const std::string title = std::string(ui::utf8(nf::CodSymbolEvent).s) + "  Events graph" + editor_windows::kEvents;
    if (!ImGui::Begin(title.c_str(), &m_showEvents)) {
        ImGui::End();
        return;
    }
    static EventsGraph graph;
    static char filter[64] = "";
    static std::string builtFilter;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const double now = ImGui::GetTime();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    ImGui::InputTextWithHint("##filter", "Filter: event, script or hook name", filter, sizeof filter);
    ui::tip("Only the events, scripts and hooks whose name has this in it (Think, Hit, player.lua...). Empty shows them all.");
    if (scripts && scripts->hasVm() && (now - graph.builtAt > 0.5 || builtFilter != filter)) {
        std::map<std::string, std::string> docs;
        for (const ApiEvent& e : scripts->vm().apiEvents()) docs[e.name] = e.label.empty() ? e.doc : e.label + ". " + e.doc;
        graph = build(scripts->vm().listing(), docs, filter);
        graph.builtAt = now;
        builtFilter = filter;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%zu events, %zu running them, %zu listeners", graph.events.size(), graph.firers.size(), graph.listeners.size());
    if (!scripts || !scripts->hasVm()) {
        ImGui::TextDisabled("This program runs no scripts: no hook events to show.");
        ImGui::End();
        return;
    }

    // Three columns in a scrolling canvas.
    ImGui::BeginChild("##eventsCanvas", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float fs = ImGui::GetFontSize();
    const float rowH = fs * 1.6f, gapY = fs * 0.35f;
    const float avail = std::max(ImGui::GetContentRegionAvail().x, fs * 40.0f);
    const float colW[3] = { avail * 0.24f, avail * 0.26f, avail * 0.34f };
    const float colX[3] = { 0.0f, avail * 0.33f, avail * 0.66f };
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const size_t rows = std::max({ graph.firers.size(), graph.events.size(), graph.listeners.size(), size_t(1) });
    ImGui::Dummy(ImVec2(avail, float(rows) * (rowH + gapY) + fs));

    struct Hit {
        int column = -1, index = -1;
    } hot, clicked;
    const char* heads[3] = { "Runs it", "Event", "Listens (hook.Add)" };
    std::vector<EventsGraph::Node>* columns[3] = { &graph.firers, &graph.events, &graph.listeners };
    for (int c = 0; c < 3; ++c) dl->AddText(ImVec2(origin.x + colX[c], origin.y - fs * 0.05f), ui::colour(ui::Colour::Muted), heads[c]);
    const float top = origin.y + fs * 1.2f;
    // The nodes: one button each, so they can be hovered, clicked and counted by the tooltip audit.
    for (int c = 0; c < 3; ++c) {
        auto& col = *columns[c];
        for (size_t i = 0; i < col.size(); ++i) {
            EventsGraph::Node& n = col[i];
            n.at = ImVec2(origin.x + colX[c], top + float(i) * (rowH + gapY));
            n.size = ImVec2(colW[c], rowH);
            ImGui::SetCursorScreenPos(n.at);
            ImGui::PushID(c * 100000 + int(i));
            if (ImGui::InvisibleButton("##node", n.size)) clicked = { c, int(i) };
            if (ImGui::IsItemHovered()) hot = { c, int(i) };
            if (c == 2 && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) openFile(n.file, *log::get(name()));
            ui::tip(n.tip.c_str());
            ImGui::PopID();
        }
    }
    // The wires, under the nodes' boxes: lit when one of their ends is hovered.
    auto lit = [&](int c, int i) { return hot.column == c && hot.index == i; };
    uint64_t most = 1;
    for (const auto& w : graph.fires) most = std::max(most, w.times);
    auto bezier = [&](ImVec2 a, ImVec2 b, uint32_t col, float width) {
        const float dx = (b.x - a.x) * 0.45f;
        dl->AddBezierCubic(a, ImVec2(a.x + dx, a.y), ImVec2(b.x - dx, b.y), b, col, width);
    };
    for (const auto& w : graph.fires) {
        const auto& a = graph.firers[size_t(w.from)];
        const auto& b = graph.events[size_t(w.to)];
        const bool on = lit(0, w.from) || lit(1, w.to);
        const float width = 1.0f + 3.0f * float(std::log1p(double(w.times)) / std::log1p(double(most)));
        const ImVec2 pa(a.at.x + a.size.x, a.at.y + a.size.y * 0.5f), pb(b.at.x, b.at.y + b.size.y * 0.5f);
        bezier(pa, pb, ui::colour(on ? ui::Colour::Neon : ui::Colour::Good, on ? 1.0f : 0.45f), width);
        const std::string label = count(w.times);
        dl->AddText(ImVec2(pb.x - ImGui::CalcTextSize(label.c_str()).x - fs * 0.3f, pb.y - fs * 1.05f), ui::colour(on ? ui::Colour::Mist : ui::Colour::Muted),
                    label.c_str());
    }
    for (const auto& w : graph.listens) {
        const auto& a = graph.events[size_t(w.from)];
        const auto& b = graph.listeners[size_t(w.to)];
        const bool on = lit(1, w.from) || lit(2, w.to);
        bezier(ImVec2(a.at.x + a.size.x, a.at.y + a.size.y * 0.5f), ImVec2(b.at.x, b.at.y + b.size.y * 0.5f),
               ui::colour(on ? ui::Colour::Neon : ui::Colour::Periwinkle, on ? 1.0f : 0.45f), on ? 2.5f : 1.5f);
    }
    // The boxes and their names.
    const ui::Colour hue[3] = { ui::Colour::Good, ui::Colour::Periwinkle, ui::Colour::Cyan };
    for (int c = 0; c < 3; ++c) {
        for (size_t i = 0; i < columns[c]->size(); ++i) {
            const EventsGraph::Node& n = (*columns[c])[i];
            const bool on = lit(c, int(i));
            const ImVec2 hi(n.at.x + n.size.x, n.at.y + n.size.y);
            dl->AddRectFilled(n.at, hi, ui::colour(ui::Colour::Panel, 0.95f), fs * 0.25f);
            dl->AddRect(n.at, hi, ui::colour(on ? ui::Colour::Neon : hue[c], on ? 1.0f : 0.7f), fs * 0.25f, on ? 2.0f : 1.0f);
            dl->PushClipRect(n.at, hi, true);
            dl->AddText(ImVec2(n.at.x + fs * 0.4f, n.at.y + (rowH - fs) * 0.5f), ui::colour(ui::Colour::Mist), n.label.c_str());
            dl->PopClipRect();
        }
    }
    if (graph.events.empty())
        dl->AddText(ImVec2(origin.x, top), ui::colour(ui::Colour::Muted), *filter ? "Nothing matches the filter." : "No events yet: nothing ran or listens.");
    ImGui::EndChild();
    ImGui::End();
    // A click picks the node's row in the scene tree; the inspector shows the rest.
    if (clicked.column >= 0) {
        const EventsGraph::Node& n = (*columns[clicked.column])[size_t(clicked.index)];
        if (!n.select.empty() && !select(n.select)) {
            m_status = "No row named '" + n.select + "' in the scene tree.";
            m_statusUntil = float(ImGui::GetTime()) + 3.0f;
        }
    }
}

} // namespace kke
