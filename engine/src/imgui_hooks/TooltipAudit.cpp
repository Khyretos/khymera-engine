// Tooltip audit (task 158-11): ImGui's item hooks feed it every control drawn,
// ui::tip and friends mark the ones with a tooltip; kke/TooltipAudit.h.
// Built into the imgui library itself, because imgui.cpp calls the hooks.
#include "kke/TooltipAudit.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

namespace kke::tipaudit {
namespace {
struct Seen {
    std::string window, label, kind;
};
// A control drawn this frame: a tooltip on a composite widget (InputInt's field and its - +
// buttons, DragFloat3's three numbers, a group) covers every part inside its rectangle.
struct Recent {
    ImGuiID id;
    ImGuiWindow* window;
    ImRect rect;
};
struct State {
    bool on = false;
    std::map<ImGuiID, Seen> controls;
    std::unordered_set<ImGuiID> tipped;
    std::vector<Recent> recent;
    int recentFrame = -1;
};
State& state() {
    static State s;
    return s;
}

// What kind of control an ItemInfo call is, or nullptr for what the audit skips: whole windows,
// the entries of an open combo or popup list (their combo carries the tooltip), table headers,
// ImGui's own title-bar buttons.
const char* kindOf(ImGuiContext& g, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    ImGuiWindow* w = g.CurrentWindow;
    if (!w || id == w->ID || !label) return nullptr;
    if (w->Flags & (ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_ChildMenu)) return nullptr;
    if ((w->Flags & ImGuiWindowFlags_Popup) && std::strncmp(w->Name, "##Combo", 7) == 0) return nullptr;
    if (g.CurrentTable && (g.CurrentTable->RowFlags & ImGuiTableRowFlags_Headers)) return nullptr;
    if (std::strcmp(label, "#COLLAPSE") == 0 || std::strcmp(label, "#CLOSE") == 0) return nullptr;
    if (std::strcmp(label, "##<") == 0 || std::strcmp(label, "##>") == 0 || std::strcmp(label, "##v") == 0) return nullptr; // a tab bar's own scroll and list arrows
    if (ImGui::FindWindowByName(label)) return nullptr; // a docked panel's tab: its name (the View menu says what each is)
    if (flags & ImGuiItemStatusFlags_Inputable) return "field";
    if (flags & ImGuiItemStatusFlags_Checkable) return (w->Flags & ImGuiWindowFlags_MenuBar) || (w->Flags & ImGuiWindowFlags_Popup) ? "menu entry" : "checkbox";
    if (flags & ImGuiItemStatusFlags_Openable) return "tree row";
    return "control";
}
} // namespace

void start() {
    State& s = state();
    s.controls.clear();
    s.tipped.clear();
    s.on = true;
    if (ImGuiContext* g = ImGui::GetCurrentContext()) g->TestEngineHookItems = true;
}

void stop() {
    state().on = false;
    if (ImGuiContext* g = ImGui::GetCurrentContext()) g->TestEngineHookItems = false;
}

bool active() { return state().on; }

void noteTip() {
    State& s = state();
    if (!s.on) return;
    ImGuiContext& g = *GImGui;
    if (const ImGuiID id = ImGui::GetItemID()) s.tipped.insert(id);
    if (s.recentFrame != g.FrameCount) return;
    ImRect around = g.LastItemData.Rect;
    around.Expand(1.0f);
    for (const Recent& r : s.recent)
        if (r.window == g.CurrentWindow && around.Contains(r.rect)) s.tipped.insert(r.id);
}

std::vector<Gap> gaps() {
    const State& s = state();
    std::vector<Gap> out;
    for (const auto& [id, c] : s.controls)
        if (!s.tipped.count(id)) out.push_back({ c.window, c.label, c.kind });
    std::sort(out.begin(), out.end(), [](const Gap& a, const Gap& b) { return a.window != b.window ? a.window < b.window : a.label < b.label; });
    return out;
}

size_t controlsSeen() { return state().controls.size(); }

bool writeReport(const std::string& file, std::string* summary) {
    const std::vector<Gap> g = gaps();
    std::map<std::string, int> perWindow;
    for (const Gap& x : g) ++perWindow[x.window];
    const std::string sum = std::to_string(controlsSeen()) + " controls seen, " + std::to_string(g.size()) + " without a tooltip";
    if (summary) *summary = sum;
    std::ofstream f(file, std::ios::binary);
    if (!f) return false;
    f << "# Tooltip audit (KKE_EDITOR_TIP_AUDIT, task 158-11)\n\n" << sum << ".\n\n";
    if (g.empty()) return bool(f);
    f << "| Panel | Without a tooltip |\n|---|---|\n";
    for (const auto& [w, n] : perWindow) f << "| " << w << " | " << n << " |\n";
    f << "\n| Panel | Kind | Label |\n|---|---|---|\n";
    for (const Gap& x : g) f << "| " << x.window << " | " << x.kind << " | `" << x.label << "` |\n";
    return bool(f);
}

} // namespace kke::tipaudit

// ---------------------------------------------------------------- ImGui's hooks

void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) {}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    auto& s = kke::tipaudit::state();
    if (!s.on || !ctx || !id) return;
    const char* kind = kke::tipaudit::kindOf(*ctx, id, label, flags);
    if (!kind) return;
    ImGuiWindow* w = ctx->CurrentWindow;
    // The panel a child window belongs to names it best ("Inspector", not "Inspector/##body_1A2B").
    const ImGuiWindow* top = w->RootWindow ? w->RootWindow : w;
    auto [it, added] = s.controls.try_emplace(id);
    if (added) it->second = { top->Name, label, kind };
    if (s.recentFrame != ctx->FrameCount) {
        s.recent.clear();
        s.recentFrame = ctx->FrameCount;
    }
    s.recent.push_back({ id, w, ctx->LastItemData.Rect });
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
