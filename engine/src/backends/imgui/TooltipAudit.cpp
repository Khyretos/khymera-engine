// Tooltip audit (task 158-11): ImGui's item hooks feed it every control drawn,
// ui::tip and friends mark the ones with a tooltip; khy/TooltipAudit.h.
// Built into the imgui library itself, because imgui.cpp calls the hooks.
#include "khy/TooltipAudit.h"
#include "khy/UiProbe.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace khy::tipaudit {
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
    f << "# Tooltip audit (KHY_EDITOR_TIP_AUDIT, task 158-11)\n\n" << sum << ".\n\n";
    if (g.empty()) return bool(f);
    f << "| Panel | Without a tooltip |\n|---|---|\n";
    for (const auto& [w, n] : perWindow) f << "| " << w << " | " << n << " |\n";
    f << "\n| Panel | Kind | Label |\n|---|---|---|\n";
    for (const Gap& x : g) f << "| " << x.window << " | " << x.kind << " | `" << x.label << "` |\n";
    return bool(f);
}

} // namespace khy::tipaudit

// ---------------------------------------------------------------- UI probe

namespace khy::uiprobe {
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
    // ImGui lays a tab bar out before the tabs of the frame are known (a tab that just appeared has an empty rectangle,
    // the rest sit where last frame's layout put them), so a tab's rectangle is true one frame late. The tabs of this
    // frame and of the one before: a test waits until none moved (tabsSettled).
    std::vector<std::pair<ImGuiID, ImRect>> tabsNow, tabsBefore;
    bool tabMoved = false;
    std::pair<ImGuiID, size_t> pendingTab{ 0, 0 }; // the tab named last, waiting for ImGui to place it (placed())
    // A drop-down list about to be drawn (nextCombo): ImGui's BeginCombo reports no item of its own, so it is noted
    // when ImGui places it (placed()), with what it shows and its choices (mouse tests: click combos by name).
    struct PendingCombo {
        ImGuiID id = 0;
        std::string label, value;
        std::vector<std::string> options;
    } pendingCombo;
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
        p.tabsBefore = std::move(p.tabsNow);
        p.tabsNow.clear();
        p.tabMoved = false;
        p.pendingTab = { 0, 0 };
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
    it.x0 = vis.Min.x; it.y0 = vis.Min.y; it.x1 = vis.Max.x; it.y1 = vis.Max.y;
    // ImGui names a tab before it places it (TabItemEx reports the label, then calls ItemAdd), so the rectangle known
    // here is the item before it: placed() below gives the tab its own when ItemAdd comes. Without that each tab
    // carried its left neighbour's place, and a click "on Output" landed on Problems (mouse crawl, b33 step 71).
    if (it.kind == std::string("tab")) p.pendingTab = { id, p.cur.size() };
    p.cur.push_back(std::move(it));
    p.rects.push_back(r);
}

void placed(ImGuiContext& g, ImGuiID id, const ImRect& r) {
    Probe& p = probe();
    if (p.on && id != 0 && p.pendingCombo.id == id) {
        Probe::PendingCombo c = std::move(p.pendingCombo);
        p.pendingCombo = {};
        note(g, id, c.label.c_str(), 0);
        if (!p.cur.empty() && p.cur.back().id == id) {
            Item& it = p.cur.back();
            it.kind = "combo";
            it.value = std::move(c.value);
            it.options = std::move(c.options);
            it.shown = it.value;
        }
    }
    if (!p.on || id == 0 || p.pendingTab.first != id || g.FrameCount != p.frame || p.pendingTab.second >= p.cur.size()) return;
    Item& it = p.cur[p.pendingTab.second];
    if (it.id != id) return;
    p.rects[p.pendingTab.second] = r;
    ImGuiWindow* w = g.CurrentWindow;
    const ImGuiWindow* top = w && w->RootWindow ? w->RootWindow : w;
    ImRect clip = w ? w->ClipRect : ImRect(0, 0, 0, 0);
    if (!w || (top && top->Hidden) || w->SkipItems) clip = ImRect(0, 0, 0, 0);
    ImRect vis = r;
    vis.ClipWithFull(clip);
    it.visible = vis.GetWidth() > 1.0f && vis.GetHeight() > 1.0f && (vis.Min.x < vis.Max.x);
    it.x0 = vis.Min.x; it.y0 = vis.Min.y; it.x1 = vis.Max.x; it.y1 = vis.Max.y;
    // A tab hidden this frame is added with an empty rectangle first, then (when shown) with its own: the last one counts.
    auto now = std::find_if(p.tabsNow.begin(), p.tabsNow.end(), [id](const auto& t) { return t.first == id; });
    if (now == p.tabsNow.end()) p.tabsNow.emplace_back(id, r);
    else now->second = r;
    const auto before = std::find_if(p.tabsBefore.begin(), p.tabsBefore.end(), [id](const auto& t) { return t.first == id; });
    const bool empty = r.GetWidth() < 1.0f || r.GetHeight() < 1.0f;
    if (empty || before == p.tabsBefore.end() || std::abs(before->second.Min.x - r.Min.x) > 0.5f || std::abs(before->second.Min.y - r.Min.y) > 0.5f ||
        std::abs(before->second.Max.x - r.Max.x) > 0.5f)
        p.tabMoved = true;
}

bool tabsSettled() { return !probe().tabMoved; }

void nextCombo(const char* label, const char* value, std::vector<std::string> options) {
    Probe& p = probe();
    if (!p.on || !label || !ImGui::GetCurrentContext()) return;
    p.pendingCombo = { ImGui::GetID(label), label, value ? value : "", std::move(options) };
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

void noteTipFor(unsigned id, const char* text) {
    Probe& p = probe();
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!p.on || !g || !text || id == 0 || g->FrameCount != p.frame) return;
    p.tips.push_back({ ImGuiID(id), nullptr, ImRect(), text });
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
    if (ImGuiContext* g = ImGui::GetCurrentContext()) g->TestEngineHookItems = khy::tipaudit::active();
}

bool active() { return probe().on; }

namespace {
void assign(std::string Item::*field, std::vector<Item>& out, const std::vector<ImRect>& rects, const std::vector<TipRec>& recs) {
    for (size_t i = 0; i < out.size(); ++i) {
        float best = 1e30f;
        bool byId = false;
        // The last note for the item's own id wins: ui::toggle(what, why) notes the title first (ui::tip) and the whole
        // tooltip after it (ui::explain); taking the first one gave the mouse tests titles only (b33 tooltip crawl).
        for (const TipRec& t : recs) {
            if (t.id == out[i].id) {
                out[i].*field = t.text;
                byId = true;
                continue;
            }
            if (byId) continue;
            ImRect around = t.rect;
            around.Expand(1.0f);
            if (!around.Contains(rects[i])) continue;
            const float area = t.rect.GetWidth() * t.rect.GetHeight();
            if (area < best && t.window && std::string(t.window->RootWindow ? t.window->RootWindow->Name : t.window->Name) == out[i].window) { best = area; out[i].*field = t.text; }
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

namespace {
std::vector<TextRun>& runs() {
    static std::vector<TextRun> r;
    return r;
}
} // namespace

std::vector<TextRun> textRuns() { return runs(); }

// Quads of the draw list: a glyph is a quad that samples the font atlas, a filled rectangle is a quad that samples the white
// pixel. Glyphs next to each other on a line, in one colour, are one run.
void harvestText() {
    if (!probe().on) return;
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return;
    std::vector<TextRun>& out = runs();
    out.clear();
    const ImVec2 white = g->DrawListSharedData.TexUvWhitePixel;
    for (ImGuiWindow* w : g->Windows) {
        if (!w || !w->Active || w->Hidden || (w->Flags & ImGuiWindowFlags_Tooltip)) continue;
        const ImGuiWindow* top = w->RootWindow ? w->RootWindow : w;
        const ImDrawList* dl = w->DrawList;
        if (!dl || dl->IdxBuffer.Size < 6) continue;
        struct Fill {
            ImRect r;
            ImU32 col;
        };
        std::vector<Fill> fills;
        TextRun cur;
        bool open = false;
        auto flush = [&]() {
            if (!open) return;
            open = false;
            for (auto it = fills.rbegin(); it != fills.rend(); ++it) {
                const ImVec2 mid((cur.x0 + cur.x1) * 0.5f, (cur.y0 + cur.y1) * 0.5f);
                if (it->r.Contains(mid) && (it->col >> 24) > 8) {
                    cur.background = it->col;
                    break;
                }
            }
            cur.indent = cur.x0 - w->WorkRect.Min.x;
            cur.window = top->Name;
            const ImRect clip = w->ClipRect;
            cur.visible = cur.x1 > clip.Min.x && cur.x0 < clip.Max.x && cur.y1 > clip.Min.y && cur.y0 < clip.Max.y;
            out.push_back(cur);
        };
        for (int i = 0; i + 5 < dl->IdxBuffer.Size; i += 6) {
            const ImDrawVert& a = dl->VtxBuffer[dl->IdxBuffer[i]];
            const ImDrawVert& b = dl->VtxBuffer[dl->IdxBuffer[i + 1]];
            const ImDrawVert& c2 = dl->VtxBuffer[dl->IdxBuffer[i + 2]];
            const ImDrawVert& d = dl->VtxBuffer[dl->IdxBuffer[i + 4]];
            const float x0 = std::min(std::min(a.pos.x, b.pos.x), std::min(c2.pos.x, d.pos.x));
            const float x1 = std::max(std::max(a.pos.x, b.pos.x), std::max(c2.pos.x, d.pos.x));
            const float y0 = std::min(std::min(a.pos.y, b.pos.y), std::min(c2.pos.y, d.pos.y));
            const float y1 = std::max(std::max(a.pos.y, b.pos.y), std::max(c2.pos.y, d.pos.y));
            const bool isWhite = a.uv.x == white.x && a.uv.y == white.y && b.uv.x == white.x && c2.uv.x == white.x;
            if (isWhite) {
                fills.push_back({ ImRect(x0, y0, x1, y1), a.col });
                flush();
                continue;
            }
            if (x1 - x0 < 0.5f || y1 - y0 < 0.5f) continue;
            const float h = y1 - y0;
            const bool joins = open && a.col == cur.colour && x0 - cur.x1 < 0.6f * std::max(h, cur.height) && x0 >= cur.x0 && y0 < cur.y1 && y1 > cur.y0;
            if (!joins) {
                flush();
                cur = TextRun();
                cur.x0 = x0; cur.y0 = y0; cur.x1 = x1; cur.y1 = y1; cur.height = h; cur.colour = a.col;
                open = true;
            } else {
                cur.x1 = std::max(cur.x1, x1); cur.y0 = std::min(cur.y0, y0); cur.y1 = std::max(cur.y1, y1); cur.height = std::max(cur.height, h);
            }
        }
        flush();
    }
}

Hover hover() {
    Hover h;
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return h;
    ImGuiIO& io = ImGui::GetIO();
    h.wantMouse = io.WantCaptureMouse;
    h.wantKeyboard = io.WantCaptureKeyboard;
    h.textActive = io.WantTextInput;
    h.mouseX = io.MousePos.x; h.mouseY = io.MousePos.y;
    h.displayW = io.DisplaySize.x; h.displayH = io.DisplaySize.y;
    if (g->HoveredWindow) h.window = g->HoveredWindow->RootWindow ? g->HoveredWindow->RootWindow->Name : g->HoveredWindow->Name;
    const ImGuiID id = g->HoveredId ? g->HoveredId : g->HoveredIdPreviousFrame;
    if (id)
        for (const Item& it : probe().cur)
            if (it.id == id) {
                h.itemId = id; h.itemLabel = it.label; h.itemWindow = it.window;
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

} // namespace khy::uiprobe

// ---------------------------------------------------------------- ImGui's hooks

namespace khy::uiprobe {
void note(ImGuiContext& g, ImGuiID id, const char* label, ImGuiItemStatusFlags flags);
void placed(ImGuiContext& g, ImGuiID id, const ImRect& r);
} // namespace khy::uiprobe
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData*) {
    if (ctx) khy::uiprobe::placed(*ctx, id, bb);
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    auto& s = khy::tipaudit::state();
    if (ctx && id) khy::uiprobe::note(*ctx, id, label, flags);
    if (!s.on || !ctx || !id) return;
    const char* kind = khy::tipaudit::kindOf(*ctx, id, label, flags);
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
