// Tooltip audit (task 158-11): ImGui's item hooks feed it every control drawn,
// ui::tip and friends mark the ones with a tooltip; kke/TooltipAudit.h.
// Built into the imgui library itself, because imgui.cpp calls the hooks.
#include "kke/TooltipAudit.h"
#include "kke/UiProbe.h"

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
    if (ImGuiContext* g = ImGui::GetCurrentContext()) g->TestEngineHookItems = uiprobe::active();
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

// ---------------------------------------------------------------- UI probe

namespace kke::uiprobe {
namespace {
struct TipRec {
    ImGuiID id;
    ImGuiWindow* window;
    ImRect rect;
    std::string text;
};
struct Probe {
    bool on = false;
    int frame = -1;
    std::vector<Item> cur;
    std::vector<TipRec> tips;
    std::vector<TipRec> names;
    std::vector<ImRect> rects; // parallel to cur: the unclipped rectangle
};
Probe& probe() {
    static Probe p;
    return p;
}
} // namespace

void note(ImGuiContext& g, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    Probe& p = probe();
    if (!p.on || !label) return;
    ImGuiWindow* w = g.CurrentWindow;
    if (!w || id == w->ID) return;
    if (g.FrameCount != p.frame) {
        p.frame = g.FrameCount;
        p.cur.clear();
        p.tips.clear();
        p.names.clear();
        p.rects.clear();
    }
    if (std::strcmp(label, "#COLLAPSE") == 0 || std::strcmp(label, "#CLOSE") == 0 || std::strcmp(label, "##<") == 0 || std::strcmp(label, "##>") == 0 ||
        std::strcmp(label, "##v") == 0)
        return;
    if (w->Flags & ImGuiWindowFlags_Tooltip) return;
    const ImGuiWindow* top = w->RootWindow ? w->RootWindow : w;
    Item it;
    it.id = id;
    it.window = top->Name;
    it.label = label;
    const bool popup = (w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_ChildMenu)) != 0 || (top->Flags & ImGuiWindowFlags_Popup) != 0;
    it.popup = popup;
    const bool menuBar = (w->Flags & ImGuiWindowFlags_MenuBar) != 0 || std::strncmp(w->Name, "##MainMenuBar", 13) == 0 || std::strncmp(top->Name, "##MainMenuBar", 13) == 0;
    if (flags & ImGuiItemStatusFlags_Inputable) it.kind = "field";
    else if (flags & ImGuiItemStatusFlags_Checkable) it.kind = popup || menuBar ? "menu entry" : "checkbox";
    else if (flags & ImGuiItemStatusFlags_Openable) it.kind = popup || menuBar ? "menu" : "tree row";
    else if (ImGui::FindWindowByName(label)) it.kind = "tab";
    else it.kind = popup || menuBar ? "menu entry" : "button";
    it.enabled = !(g.LastItemData.ItemFlags & ImGuiItemFlags_Disabled);
    ImRect r = g.LastItemData.Rect;
    ImRect clip = w->ClipRect;
    if (top->Hidden || w->SkipItems) clip = ImRect(0, 0, 0, 0);
    ImRect vis = r;
    vis.ClipWithFull(clip);
    it.visible = vis.GetWidth() > 1.0f && vis.GetHeight() > 1.0f && (vis.Min.x < vis.Max.x);
    it.x0 = vis.Min.x, it.y0 = vis.Min.y, it.x1 = vis.Max.x, it.y1 = vis.Max.y;
    p.cur.push_back(std::move(it));
    p.rects.push_back(r);
}

void noteName(const char* text) {
    Probe& p = probe();
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!p.on || !g || !text || !g->CurrentWindow) return;
    if (g->FrameCount != p.frame) return;
    const char* end = ImGui::FindRenderedTextEnd(text);
    if (end == text) return;
    p.names.push_back({ g->LastItemData.ID, g->CurrentWindow, g->LastItemData.Rect, std::string(text, end) });
}

void noteTip(const char* text) {
    Probe& p = probe();
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!p.on || !g || !text || !g->CurrentWindow) return;
    if (g->FrameCount != p.frame) return; // nothing noted this frame yet
    p.tips.push_back({ g->LastItemData.ID, g->CurrentWindow, g->LastItemData.Rect, text });
}

void start() {
    Probe& p = probe();
    p.on = true;
    p.cur.clear();
    p.frame = -1;
    if (ImGuiContext* g = ImGui::GetCurrentContext()) g->TestEngineHookItems = true;
}

void stop() {
    probe().on = false;
    if (ImGuiContext* g = ImGui::GetCurrentContext()) g->TestEngineHookItems = kke::tipaudit::active();
}

bool active() { return probe().on; }

namespace {
void assign(std::string Item::*field, std::vector<Item>& out, const std::vector<ImRect>& rects, const std::vector<TipRec>& recs) {
    for (size_t i = 0; i < out.size(); ++i) {
        float best = 1e30f;
        for (const TipRec& t : recs) {
            if (t.id == out[i].id) {
                out[i].*field = t.text;
                break;
            }
            ImRect around = t.rect;
            around.Expand(1.0f);
            if (!around.Contains(rects[i])) continue;
            const float area = t.rect.GetWidth() * t.rect.GetHeight();
            if (area < best && t.window && std::string(t.window->RootWindow ? t.window->RootWindow->Name : t.window->Name) == out[i].window) best = area, out[i].*field = t.text;
        }
    }
}
} // namespace

std::vector<Item> items() {
    Probe& p = probe();
    std::vector<Item> out = p.cur;
    assign(&Item::tip, out, p.rects, p.tips);
    assign(&Item::shown, out, p.rects, p.names);
    return out;
}

Hover hover() {
    Hover h;
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return h;
    ImGuiIO& io = ImGui::GetIO();
    h.wantMouse = io.WantCaptureMouse;
    h.wantKeyboard = io.WantCaptureKeyboard;
    h.textActive = io.WantTextInput;
    h.mouseX = io.MousePos.x, h.mouseY = io.MousePos.y;
    h.displayW = io.DisplaySize.x, h.displayH = io.DisplaySize.y;
    if (g->HoveredWindow) h.window = g->HoveredWindow->RootWindow ? g->HoveredWindow->RootWindow->Name : g->HoveredWindow->Name;
    const ImGuiID id = g->HoveredId ? g->HoveredId : g->HoveredIdPreviousFrame;
    if (id)
        for (const Item& it : probe().cur)
            if (it.id == id) {
                h.itemId = id, h.itemLabel = it.label, h.itemWindow = it.window;
                break;
            }
    return h;
}

std::vector<std::string> openPopups() {
    std::vector<std::string> out;
    if (ImGuiContext* g = ImGui::GetCurrentContext())
        for (const ImGuiPopupData& pd : g->OpenPopupStack)
            if (pd.Window) out.emplace_back(pd.Window->Name);
    return out;
}

} // namespace kke::uiprobe

// ---------------------------------------------------------------- ImGui's hooks

void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) {}
namespace kke::uiprobe { void note(ImGuiContext& g, ImGuiID id, const char* label, ImGuiItemStatusFlags flags); }

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    auto& s = kke::tipaudit::state();
    if (ctx && id) kke::uiprobe::note(*ctx, id, label, flags);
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
