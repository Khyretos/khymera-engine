// khy/Gui.h on Dear ImGui: every call forwards to the ImGui call of the same name. The only file
// besides the rest of this folder (DebugUi, the theme and fonts, the tooltip audit) that includes ImGui.
// Another tool UI library implements the same header in its own folder (docs/BACKENDS.md).

#include "khy/Gui.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/PanelEdges.h"
#include "khy/UiProbe.h"

#include "ImGuiTypes.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy::gui {

// ---- the flag numbers are ImGui's: a library update that moves one fails here, not in a panel
#include "GuiFlagChecks.inc"
static_assert(int(DockNodeFlags::NoTabBar) == int(ImGuiDockNodeFlags_NoTabBar) && int(DockNodeFlags::HiddenTabBar) == int(ImGuiDockNodeFlags_HiddenTabBar));
static_assert(gizmo::Translate == unsigned(ImGuizmo::TRANSLATE) && gizmo::Rotate == unsigned(ImGuizmo::ROTATE) &&
              gizmo::Scale == unsigned(ImGuizmo::SCALE) && gizmo::RotateY == unsigned(ImGuizmo::ROTATE_Y) &&
              gizmo::Bounds == unsigned(ImGuizmo::BOUNDS) && gizmo::ScaleXU == unsigned(ImGuizmo::SCALE_XU));

namespace {

ImGuiMouseButton button(MouseButton b) {
    switch (b) {
    case MouseButton::Left: return ImGuiMouseButton_Left;
    case MouseButton::Right: return ImGuiMouseButton_Right;
    case MouseButton::Middle: return ImGuiMouseButton_Middle;
    case MouseButton::X1: return 3;
    case MouseButton::X2: return 4;
    }
    return ImGuiMouseButton_Left;
}

int modsChord(int mods) {
    int c = 0;
    if (mods & Mod::Ctrl) c |= ImGuiMod_Ctrl;
    if (mods & Mod::Shift) c |= ImGuiMod_Shift;
    if (mods & Mod::Alt) c |= ImGuiMod_Alt;
    if (mods & Mod::Super) c |= ImGuiMod_Super;
    return c;
}

Style g_style;
Viewport g_viewport;

} // namespace

// ---- reading what the tool UI holds

const Style& style() {
    const ImGuiStyle& s = ImGui::GetStyle();
    Style& o = g_style;
    o.windowPadding = gv(s.WindowPadding);
    o.framePadding = gv(s.FramePadding);
    o.itemSpacing = gv(s.ItemSpacing);
    o.itemInnerSpacing = gv(s.ItemInnerSpacing);
    o.cellPadding = gv(s.CellPadding);
    o.windowTitleAlign = gv(s.WindowTitleAlign);
    o.windowRounding = s.WindowRounding;
    o.windowBorderSize = s.WindowBorderSize;
    o.childRounding = s.ChildRounding;
    o.childBorderSize = s.ChildBorderSize;
    o.popupRounding = s.PopupRounding;
    o.popupBorderSize = s.PopupBorderSize;
    o.frameRounding = s.FrameRounding;
    o.frameBorderSize = s.FrameBorderSize;
    o.indentSpacing = s.IndentSpacing;
    o.scrollbarSize = s.ScrollbarSize;
    o.scrollbarRounding = s.ScrollbarRounding;
    o.grabMinSize = s.GrabMinSize;
    o.grabRounding = s.GrabRounding;
    o.tabRounding = s.TabRounding;
    o.tabBorderSize = s.TabBorderSize;
    o.fontSizeBase = s.FontSizeBase;
    for (int i = 0; i < StyleColor::Count; ++i) o.colors[i] = gv(s.Colors[i]);
    return o;
}

const Viewport* mainViewport() {
    const ImGuiViewport* v = ImGui::GetMainViewport();
    g_viewport.id = v->ID;
    g_viewport.pos = gv(v->Pos);
    g_viewport.size = gv(v->Size);
    g_viewport.workPos = gv(v->WorkPos);
    g_viewport.workSize = gv(v->WorkSize);
    return &g_viewport;
}

bool hasContext() { return ImGui::GetCurrentContext() != nullptr; }
Vec2 mousePos() { return gv(ImGui::GetIO().MousePos); }
Vec2 mouseDelta() { return gv(ImGui::GetIO().MouseDelta); }
float mouseWheel() { return ImGui::GetIO().MouseWheel; }
Vec2 displaySize() { return gv(ImGui::GetIO().DisplaySize); }
Vec2 displayFramebufferScale() { return gv(ImGui::GetIO().DisplayFramebufferScale); }
float deltaTime() { return ImGui::GetIO().DeltaTime; }
float framerate() { return ImGui::GetIO().Framerate; }
bool keyCtrl() { return ImGui::GetIO().KeyCtrl; }
bool keyShift() { return ImGui::GetIO().KeyShift; }
bool keyAlt() { return ImGui::GetIO().KeyAlt; }
bool wantCaptureMouse() { return ImGui::GetIO().WantCaptureMouse; }
bool wantTextInput() { return ImGui::GetIO().WantTextInput; }
void injectKey(Key key, bool down) {
    const ImGuiKey k = imguiKey(key);
    if (k != ImGuiKey_None) ImGui::GetIO().AddKeyEvent(k, down);
}
void injectMods(int mods, bool down) {
    ImGuiIO& io = ImGui::GetIO();
    if (mods & Mod::Ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, down);
    if (mods & Mod::Shift) io.AddKeyEvent(ImGuiMod_Shift, down);
    if (mods & Mod::Alt) io.AddKeyEvent(ImGuiMod_Alt, down);
    if (mods & Mod::Super) io.AddKeyEvent(ImGuiMod_Super, down);
}
double time() { return ImGui::GetTime(); }
int frameCount() { return ImGui::GetFrameCount(); }

// ---- windows

namespace {
// G351 EP-5 (Kees: bottom tabs cut to "Rigi...", "Scri...", "Perf..."): each tab's width with its whole name, and the
// names of the tabs drawn as their icon alone.
std::unordered_map<ImGuiID, float>& fullTabWidths() {
    static std::unordered_map<ImGuiID, float> widths;
    return widths;
}
std::unordered_map<ImGuiID, std::string>& iconOnlyNames() {
    static std::unordered_map<ImGuiID, std::string> names;
    return names;
}
// What a tab with this label takes on its row: the words, the padding, the close cross, the gap to the next tab.
float tabWidthOf(const char* begin, const char* end) {
    const ImGuiStyle& s = ImGui::GetStyle();
    return ImGui::CalcTextSize(begin, end).x + s.FramePadding.x * 2.0f + s.ItemInnerSpacing.x * 2.0f + ImGui::GetFontSize();
}
} // namespace

const std::string* iconOnlyTabName(ImGuiID windowId) {
    const auto it = iconOnlyNames().find(windowId);
    return it == iconOnlyNames().end() ? nullptr : &it->second;
}

namespace {
bool beginTabbedWindow(const char* name, bool* open, int flags);

// The row under a docked panel's tabs joins them (Kees 19 Dec: "the top bar of the main scene screen with the toolbar is
// separated by 1 pixel"): ImGui clips a window's content one pixel below its tab row (InnerClipRect keeps half the
// FrameBorderSize, rounded up), a row a panel's own background covers. A panel without one (the Scene view: the game
// shows through it) left that row see-through, a dark line between the tab and the toolbar: filled in the panel grey,
// the colour of the tab and of the line under the tabs. tools/ci/check_panel_style.py keeps gui::begin calling it.
void joinTabs(int flags) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (!w || !(flags & ImGuiWindowFlags_NoBackground) || !w->DockIsActive || w->SkipItems) return;
    const ImVec2 lo(w->InnerRect.Min.x, w->InnerRect.Min.y), hi(w->InnerRect.Max.x, w->InnerClipRect.Min.y);
    if (hi.y <= lo.y || hi.x <= lo.x) return;
    w->DrawList->PushClipRect(lo, hi, false);
    w->DrawList->AddRectFilled(lo, hi, ImGui::GetColorU32(ImGuiCol_WindowBg));
    w->DrawList->PopClipRect();
}
} // namespace

bool begin(const char* name, bool* open, int flags) {
    const bool shown = beginTabbedWindow(name, open, flags);
    joinTabs(flags);
    return shown;
}

namespace {
bool beginTabbedWindow(const char* name, bool* open, int flags) {
    // A title "<icon>  Name###Id" docked in a tab row too narrow for every whole name shows "<icon>###Id": the icons
    // fit and none is cut to "Rigi..."; the name is the tab's tooltip (ui::tabTips). The id stays, so the window, its
    // place and its settings stay too. Measured with every tab's whole name (kept from its own begin), so a row
    // that turns to icons does not turn back the next frame for being short now.
    const char* hashes = std::strstr(name, "###");
    const char* space = hashes && static_cast<unsigned char>(name[0]) >= 0x80 ? std::strchr(name, ' ') : nullptr;
    ImGuiWindow* w = space && space < hashes ? ImGui::FindWindowByName(name) : nullptr;
    if (!w) return ImGui::Begin(name, open, flags);
    fullTabWidths()[w->ID] = tabWidthOf(name, hashes);
    ImGuiDockNode* node = w->DockNode;
    bool iconOnly = false;
    if (node && node->TabBar && node->Windows.Size >= 2 && !node->IsHiddenTabBar()) {
        float need = 0.0f;
        for (ImGuiWindow* o : node->Windows) {
            const auto known = fullTabWidths().find(o->ID);
            need += known != fullTabWidths().end() ? known->second : tabWidthOf(o->Name, ImGui::FindRenderedTextEnd(o->Name));
        }
        iconOnly = need > node->Size.x - ImGui::GetFrameHeight() * 2.0f; // less the row's menu arrow and its margin
    }
    if (!iconOnly) {
        iconOnlyNames().erase(w->ID);
        return ImGui::Begin(name, open, flags);
    }
    const char* words = space;
    while (words < hashes && *words == ' ') ++words;
    iconOnlyNames()[w->ID] = std::string(words, hashes);
    const std::string shortTitle = std::string(static_cast<const char*>(name), space) + hashes;
    return ImGui::Begin(shortTitle.c_str(), open, flags);
}
} // namespace
void end() { ImGui::End(); }
// One look for every panel's scrolled parts (khy/PanelEdges.h, Kees 19 Dec: "the scroll bar should be tied to the corner
// always"): a borderless part that can scroll and reaches the panel's right side (or, filling the rest, its bottom) grows
// over the panel's padding there, so its scroll bar sits on the panel's edge in every panel, without code of their own.
namespace {
struct ChildEdge {
    bool grown = false;
    ImVec2 maxBefore{}; // the panel's CursorMaxPos before the part: growing must not make the panel itself scroll
    ImVec2 asked{};     // where the part would have ended without growing
};
std::vector<ChildEdge> g_childEdges; // one per beginChild not yet ended

ImVec2 childToEdges(ImVec2 size, int childFlags, int windowFlags) {
    ChildEdge e;
    ImGuiContext& g = *GImGui;
    ImGuiWindow* w = g.CurrentWindow;
    constexpr int ownEdge = ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_ResizeX | ImGuiChildFlags_ResizeY |
                            ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY;
    const bool inGroup = w && g.GroupStack.Size > 0 && g.GroupStack.back().WindowID == w->ID;
    if (!w || w->SkipItems || (childFlags & ownEdge) || (windowFlags & ImGuiWindowFlags_NoScrollbar) || g.CurrentTable || w->DC.CurrentColumns || inGroup ||
        (w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip))) {
        g_childEdges.push_back(e);
        return size;
    }
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 s = size;
    if (s.x <= 0.0f) s.x = std::max(4.0f, avail.x + s.x);
    if (s.y <= 0.0f) s.y = std::max(4.0f, avail.y + s.y);
    const ImVec2 at = w->DC.CursorPos;
    edges::Room room;
    room.workRight = w->ContentRegionRect.Max.x;
    room.workBottom = w->ContentRegionRect.Max.y;
    room.innerRight = w->InnerRect.Max.x;
    room.innerBottom = w->InnerRect.Max.y;
    room.padX = w->WindowPadding.x;
    room.padY = w->WindowPadding.y;
    const edges::Grow grow = edges::grow(at.x + s.x, at.y + s.y, room, size.y == 0.0f, w->ScrollMax.y > 0.0f);
    if (grow.right <= 0.0f && grow.bottom <= 0.0f) {
        g_childEdges.push_back(e);
        return size;
    }
    e.grown = true;
    e.maxBefore = w->DC.CursorMaxPos;
    e.asked = ImVec2(at.x + s.x, at.y + s.y);
    g_childEdges.push_back(e);
    // The part is clipped by the panel's clip rectangle, which stops half the padding short of the edge: widened for it.
    const ImRect clip = w->ClipRect;
    ImGui::PushClipRect(clip.Min, ImVec2(grow.right > 0.0f ? w->InnerRect.Max.x : clip.Max.x, grow.bottom > 0.0f ? w->InnerRect.Max.y : clip.Max.y), false);
    return ImVec2(s.x + grow.right, s.y + grow.bottom);
}
} // namespace

bool beginChild(const char* id, Vec2 size, int childFlags, int windowFlags) {
    return ImGui::BeginChild(id, childToEdges(iv(size), childFlags, windowFlags), childFlags, windowFlags);
}
bool beginChild(Id id, Vec2 size, int childFlags, int windowFlags) {
    return ImGui::BeginChild(id, childToEdges(iv(size), childFlags, windowFlags), childFlags, windowFlags);
}
void endChild() {
    ImGui::EndChild();
    if (g_childEdges.empty()) return;
    const ChildEdge e = g_childEdges.back();
    g_childEdges.pop_back();
    if (!e.grown) return;
    ImGui::PopClipRect();
    // The panel's content is as big as the part it asked for, not the part grown over its padding (no scroll bar for that).
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    w->DC.CursorMaxPos = ImMax(e.maxBefore, e.asked);
}
bool isWindowAppearing() { return ImGui::IsWindowAppearing(); }
bool isWindowFocused(int f) { return ImGui::IsWindowFocused(f); }
bool isWindowHovered(int f) { return ImGui::IsWindowHovered(f); }
Vec2 windowPos() { return gv(ImGui::GetWindowPos()); }
float windowWidth() { return ImGui::GetWindowWidth(); }
float windowHeight() { return ImGui::GetWindowHeight(); }
void setNextWindowPos(Vec2 pos, int cond, Vec2 pivot) { ImGui::SetNextWindowPos(iv(pos), cond, iv(pivot)); }
void setNextWindowSize(Vec2 size, int cond) { ImGui::SetNextWindowSize(iv(size), cond); }
void setNextWindowSizeConstraints(Vec2 min, Vec2 max) { ImGui::SetNextWindowSizeConstraints(iv(min), iv(max)); }
void setNextWindowCollapsed(bool c, int cond) { ImGui::SetNextWindowCollapsed(c, cond); }
void setNextWindowFocus() { ImGui::SetNextWindowFocus(); }
void setNextWindowBgAlpha(float a) { ImGui::SetNextWindowBgAlpha(a); }
void setNextWindowDockId(Id dock, int cond) { ImGui::SetNextWindowDockID(dock, cond); }
void setWindowPos(Vec2 pos, int cond) { ImGui::SetWindowPos(iv(pos), cond); }
void setWindowPos(const char* name, Vec2 pos, int cond) { ImGui::SetWindowPos(name, iv(pos), cond); }
void setWindowSize(Vec2 size, int cond) { ImGui::SetWindowSize(iv(size), cond); }
void setWindowSize(const char* name, Vec2 size, int cond) { ImGui::SetWindowSize(name, iv(size), cond); }
void setWindowCollapsed(bool c, int cond) { ImGui::SetWindowCollapsed(c, cond); }
void setWindowCollapsed(const char* name, bool c, int cond) { ImGui::SetWindowCollapsed(name, c, cond); }
void setWindowFocus() { ImGui::SetWindowFocus(); }
void setWindowFocus(const char* name) { ImGui::SetWindowFocus(name); }
float scrollY() { return ImGui::GetScrollY(); }
float scrollMaxY() { return ImGui::GetScrollMaxY(); }
void setScrollY(float y) { ImGui::SetScrollY(y); }
float scrollX() { return ImGui::GetScrollX(); }
float scrollMaxX() { return ImGui::GetScrollMaxX(); }
void setScrollX(float x) { ImGui::SetScrollX(x); }
void setScrollHereY(float r) { ImGui::SetScrollHereY(r); }
bool isItemVisible() { return ImGui::IsItemVisible(); }
bool beginViewportSideBar(const char* name, int dir, float size, int windowFlags) {
    return ImGui::BeginViewportSideBar(name, ImGui::GetMainViewport(), ImGuiDir(dir), size, windowFlags);
}
Id dockSpace(Id id, Vec2 size, int flags) { return ImGui::DockSpace(id, iv(size), flags); }
Id dockSpaceOverViewport(Id id, int flags) { return ImGui::DockSpaceOverViewport(id, ImGui::GetMainViewport(), flags); }

std::string guarded(const std::function<void()>& draw) {
    ImGuiErrorRecoveryState before;
    ImGui::ErrorRecoveryStoreState(&before);
    std::string why = "an error without a text";
    try {
        draw();
        return {};
    } catch (const std::exception& e) {
        if (e.what()[0] != '\0') why = e.what();
    } catch (...) {
        log::get("Editor")->debug("a panel threw something that is no std::exception");
    }
    // The recovery says once per window left open that its End() is missing: here that is known.
    ImGuiIO& io = ImGui::GetIO();
    const bool asserts = std::exchange(io.ConfigErrorRecoveryEnableAssert, false);
    const bool lines = std::exchange(io.ConfigErrorRecoveryEnableDebugLog, false);
    const bool tooltip = std::exchange(io.ConfigErrorRecoveryEnableTooltip, false);
    ImGui::ErrorRecoveryTryToRecoverState(&before);
    io.ConfigErrorRecoveryEnableAssert = asserts;
    io.ConfigErrorRecoveryEnableDebugLog = lines;
    io.ConfigErrorRecoveryEnableTooltip = tooltip;
    return why;
}

void dockSplitterGrips(uint32_t colour, uint32_t hovered) {
    // Three dots in the middle of each gap between two docked panels (E6, Kees's b68 review: a visible splitter grip),
    // brighter while the mouse is on the gap; the gap itself is ImGui's docking separator, where the edge is dragged.
    ImGuiContext& g = *GImGui;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float dot = std::max(1.0f, ImGui::GetStyle().DockingSeparatorSize * 0.18f), step = dot * 3.2f;
    for (int i = 0; i < g.DockContext.Nodes.Data.Size; ++i) {
        auto* n = static_cast<ImGuiDockNode*>(g.DockContext.Nodes.Data[i].val_p);
        if (!n || !n->IsSplitNode() || !n->HostWindow) continue;
        ImGuiDockNode* a = n->ChildNodes[0];
        ImGuiDockNode* b = n->ChildNodes[1];
        if (!a || !b || !a->IsVisible || !b->IsVisible) continue;
        ImVec2 lo, hi;
        const bool across = n->SplitAxis == ImGuiAxis_X; // side by side: the gap is upright
        if (across) {
            lo = ImVec2(a->Pos.x + a->Size.x, std::max(a->Pos.y, b->Pos.y));
            hi = ImVec2(b->Pos.x, std::min(a->Pos.y + a->Size.y, b->Pos.y + b->Size.y));
        } else {
            lo = ImVec2(std::max(a->Pos.x, b->Pos.x), a->Pos.y + a->Size.y);
            hi = ImVec2(std::min(a->Pos.x + a->Size.x, b->Pos.x + b->Size.x), b->Pos.y);
        }
        if (hi.x - lo.x < 1.0f || hi.y - lo.y < 1.0f) continue;
        const bool hot = mouse.x >= lo.x && mouse.x <= hi.x && mouse.y >= lo.y && mouse.y <= hi.y;
        const ImVec2 mid((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f);
        ImDrawList* dl = n->HostWindow->DrawList;
        for (int k = -1; k <= 1; ++k) {
            const ImVec2 c = across ? ImVec2(mid.x, mid.y + float(k) * step) : ImVec2(mid.x + float(k) * step, mid.y);
            dl->AddCircleFilled(c, dot, hot ? hovered : colour, 8);
        }
    }
}

// ---- style

void pushStyleColor(int c, uint32_t colour) { ImGui::PushStyleColor(c, colour); }
void pushStyleColor(int c, Vec4 colour) { ImGui::PushStyleColor(c, iv(colour)); }
void popStyleColor(int n) { ImGui::PopStyleColor(n); }
void pushStyleVar(int v, float value) { ImGui::PushStyleVar(v, value); }
void pushStyleVar(int v, Vec2 value) { ImGui::PushStyleVar(v, iv(value)); }
void popStyleVar(int n) { ImGui::PopStyleVar(n); }
void pushFont(Font* f, float size) { ImGui::PushFont(imFont(f), size); }
void popFont() { ImGui::PopFont(); }
Font* font() { return khyFont(ImGui::GetFont()); }
float fontSize() { return ImGui::GetFontSize(); }
uint32_t colorU32(int c, float alpha) { return ImGui::GetColorU32(c, alpha); }
uint32_t colorU32(uint32_t colour, float alpha) { return ImGui::GetColorU32(colour, alpha); }
const Vec4& styleColorVec4(int c) {
    static Vec4 v;
    v = gv(ImGui::GetStyleColorVec4(c));
    return v;
}
const char* styleColorName(int c) { return ImGui::GetStyleColorName(c); }
Vec4 toVec4(uint32_t c) { return gv(ImGui::ColorConvertU32ToFloat4(c)); }
uint32_t toU32(Vec4 c) { return ImGui::ColorConvertFloat4ToU32(iv(c)); }
void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) { ImGui::ColorConvertHSVtoRGB(h, s, v, r, g, b); }

// ---- layout

// A divider runs the panel's width (khy/PanelEdges.h, Kees 19 Dec: "make it ... actually divide, almost get to the end"):
// from the panel's left edge to its right edge, half the padding in, not inside the padding as ImGui draws it. In a
// table, columns, a group or a row of items, and in menus and tooltips, ImGui's own.
bool dividerRoom(float& innerLeft, float& innerRight) {
    ImGuiContext& g = *GImGui;
    ImGuiWindow* w = g.CurrentWindow;
    const bool inGroup = w && g.GroupStack.Size > 0 && g.GroupStack.back().WindowID == w->ID;
    if (!w || w->SkipItems || g.CurrentTable || w->DC.CurrentColumns || inGroup || w->DC.LayoutType == ImGuiLayoutType_Horizontal ||
        (w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip)))
        return false;
    innerLeft = w->InnerClipRect.Min.x;
    innerRight = w->InnerClipRect.Max.x;
    if (w->ScrollbarY) innerRight = std::min(w->OuterRectClipped.Max.x, w->Rect().Max.x - w->WindowBorderSize); // under the scroll bar
    return true;
}

void separator() {
    ImGuiWindow* w = GImGui->CurrentWindow;
    float innerLeft = 0.0f, innerRight = 0.0f;
    if (!dividerRoom(innerLeft, innerRight)) {
        ImGui::Separator();
        return;
    }
    const edges::Span span = edges::divider(innerLeft, innerRight, 0.0f);
    const float workRight = w->WorkRect.Max.x;
    w->DC.CursorPos.x = std::min(w->DC.CursorPos.x, span.left);
    w->WorkRect.Max.x = std::max(workRight, span.right);
    // The line runs on under the scroll bar to the panel's edge: the window's own clip stops at the bar.
    ImGui::PushClipRect(ImVec2(span.left, w->ClipRect.Min.y), ImVec2(span.right, w->ClipRect.Max.y), false);
    ImGui::Separator();
    ImGui::PopClipRect();
    w->WorkRect.Max.x = workRight;
}
void separatorText(const char* label) { ImGui::SeparatorText(label); }
void sameLine(float x, float s) { ImGui::SameLine(x, s); }
void newLine() { ImGui::NewLine(); }
void spacing() { ImGui::Spacing(); }
void dummy(Vec2 size) { ImGui::Dummy(iv(size)); }
void indent(float w) { ImGui::Indent(w); }
void unindent(float w) { ImGui::Unindent(w); }
void beginGroup() { ImGui::BeginGroup(); }
void endGroup() { ImGui::EndGroup(); }
void alignTextToFramePadding() { ImGui::AlignTextToFramePadding(); }
Vec2 cursorScreenPos() { return gv(ImGui::GetCursorScreenPos()); }
void setCursorScreenPos(Vec2 p) { ImGui::SetCursorScreenPos(iv(p)); }
float cursorPosX() { return ImGui::GetCursorPosX(); }
float cursorPosY() { return ImGui::GetCursorPosY(); }
void setCursorPos(Vec2 p) { ImGui::SetCursorPos(iv(p)); }
void setCursorPosX(float x) { ImGui::SetCursorPosX(x); }
void setCursorPosY(float y) { ImGui::SetCursorPosY(y); }
Vec2 contentRegionAvail() { return gv(ImGui::GetContentRegionAvail()); }
float textLineHeight() { return ImGui::GetTextLineHeight(); }
float textLineHeightWithSpacing() { return ImGui::GetTextLineHeightWithSpacing(); }
float frameHeight() { return ImGui::GetFrameHeight(); }
float frameHeightWithSpacing() { return ImGui::GetFrameHeightWithSpacing(); }
void pushTextWrapPos(float x) { ImGui::PushTextWrapPos(x); }
void popTextWrapPos() { ImGui::PopTextWrapPos(); }
void pushClipRect(Vec2 a, Vec2 b, bool i) { ImGui::PushClipRect(iv(a), iv(b), i); }
void popClipRect() { ImGui::PopClipRect(); }
void setNextItemWidth(float w) { ImGui::SetNextItemWidth(w); }

// ---- ids

void pushId(const char* id) { ImGui::PushID(id); }
void pushId(const char* b, const char* e) { ImGui::PushID(b, e); }
void pushId(const void* id) { ImGui::PushID(id); }
void pushId(int id) { ImGui::PushID(id); }
void popId() { ImGui::PopID(); }
Id id(const char* name) { return ImGui::GetID(name); }
Id id(const void* ptr) { return ImGui::GetID(ptr); }
Id id(int n) { return ImGui::GetID(n); }
Id hash(const char* name) { return ImHashStr(name); }

// ---- text

void text(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    ImGui::TextV(fmt, a);
    va_end(a);
}
void textColored(Vec4 colour, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    ImGui::TextColoredV(iv(colour), fmt, a);
    va_end(a);
}
void textDisabled(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    ImGui::TextDisabledV(fmt, a);
    va_end(a);
}
void textWrapped(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    ImGui::TextWrappedV(fmt, a);
    va_end(a);
}
void bulletText(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    ImGui::BulletTextV(fmt, a);
    va_end(a);
}
void textUnformatted(const char* t, const char* e) { ImGui::TextUnformatted(t, e); }
void bullet() { ImGui::Bullet(); }
Vec2 calcTextSize(const char* t, const char* e, bool h, float w) { return gv(ImGui::CalcTextSize(t, e, h, w)); }
Vec2 fontTextSize(Font* f, float size, const char* t, const char* e, float w) { return gv(imFont(f)->CalcTextSizeA(size, FLT_MAX, w, t, e)); }
float fontLoadedSize(Font* f) { return imFont(f)->LegacySize; }
const char* renderedTextEnd(const char* t, const char* e) { return ImGui::FindRenderedTextEnd(t, e); }

// ---- widgets

bool button(const char* l, Vec2 s) { return ImGui::Button(l, iv(s)); }
bool smallButton(const char* l) { return ImGui::SmallButton(l); }
bool invisibleButton(const char* id, Vec2 s, int f) { return ImGui::InvisibleButton(id, iv(s), f); }
bool checkbox(const char* l, bool* v) { return ImGui::Checkbox(l, v); }
bool radioButton(const char* l, bool a) { return ImGui::RadioButton(l, a); }
bool radioButton(const char* l, int* v, int b) { return ImGui::RadioButton(l, v, b); }
void progressBar(float f, Vec2 s, const char* o) { ImGui::ProgressBar(f, iv(s), o); }
void image(TextureId t, Vec2 s, Vec2 ua, Vec2 ub, uint32_t tint) {
    if (t == 0) {
        ImGui::Dummy(iv(s));
        return;
    }
    ImGui::ImageWithBg(ImTextureRef(ImTextureID(t)), iv(s), iv(ua), iv(ub), ImVec4(0, 0, 0, 0), ImGui::ColorConvertU32ToFloat4(tint));
}
// Drop-down lists tell the UI probe what they show and offer (ImGui reports no item for them): tests click them by name.
bool beginCombo(const char* l, const char* p, int f) {
    if (uiprobe::active()) uiprobe::nextCombo(l, p);
    return ImGui::BeginCombo(l, p, f);
}
void endCombo() { ImGui::EndCombo(); }
bool combo(const char* l, int* c, const char* const items[], int n, int h) {
    if (uiprobe::active()) {
        std::vector<std::string> options;
        options.reserve(size_t(n));
        for (int i = 0; i < n; ++i) options.emplace_back(items[i] ? items[i] : "");
        uiprobe::nextCombo(l, c && *c >= 0 && *c < n && items[*c] ? items[*c] : "", std::move(options));
    }
    return ImGui::Combo(l, c, items, n, h);
}
bool combo(const char* l, int* c, const char* z, int h) {
    if (uiprobe::active() && z) {
        std::vector<std::string> options;
        for (const char* s = z; *s; s += std::strlen(s) + 1) options.emplace_back(s);
        const std::string value = c && *c >= 0 && *c < int(options.size()) ? options[size_t(*c)] : std::string();
        uiprobe::nextCombo(l, value.c_str(), std::move(options));
    }
    return ImGui::Combo(l, c, z, h);
}
bool combo(const char* l, int* c, const char* (*g)(void*, int), void* u, int n, int h) {
    if (uiprobe::active() && g) {
        std::vector<std::string> options;
        for (int i = 0; i < n; ++i) {
            const char* s = g(u, i);
            options.emplace_back(s ? s : "");
        }
        const std::string value = c && *c >= 0 && *c < n ? options[size_t(*c)] : std::string();
        uiprobe::nextCombo(l, value.c_str(), std::move(options));
    }
    return ImGui::Combo(l, c, g, u, n, h);
}
// A number with limits keeps to them when typed too (Ctrl+click or double-click), not only when dragged: ImGui lets a
// typed one through unless asked (b56 sweep: a Size typed as -5 or 1e30 was taken though dragging stopped at 0.01-1000).
static int clampTyped(float a, float b, int fl) { return a < b ? fl | ImGuiSliderFlags_AlwaysClamp : fl; }
// Keyboard steps on a number field (Kees 2026-12-03, the Weapon Styles tab: "press up and down, where it just goes up a
// unit, and left or right for it to be like 10 times"): with the mouse over the field, or the field the last one clicked,
// Up/Down add or take one step and Right/Left ten, repeating while held, as Godot's spin boxes and Blender's fields step.
// The step is ten times the last digit shown (a "%.3f" field steps 0.01, "%.1f" degrees 1), at least 1 for whole numbers.
// Credit: idea only (no code taken): Godot's SpinBox (https://godotengine.org, MIT) and Blender's number fields.
namespace {
int decimalsOf(const char* f) {
    if (!f) return 3;
    const char* dot = std::strstr(f, "%.");
    if (!dot || dot[2] < '0' || dot[2] > '9') return std::strstr(f, "%d") ? 0 : 3;
    return dot[2] - '0';
}
float keyStepOf(const char* f) { return std::pow(10.0f, -float(std::max(decimalsOf(f) - 1, 0))); }
// The step the arrow keys ask for on the field `id` this frame (0: none): not while it is dragged or typed into.
float arrowSteps(ImGuiID id) {
    if (id == 0 || ImGui::GetActiveID() == id) return 0.0f;
    const bool over = ImGui::GetHoveredID() == id || (ImGui::IsItemHovered() && ImGui::GetItemID() == id);
    if (!over && !(ImGui::GetFocusID() == id && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))) return 0.0f;
    float n = 0.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) n += 1.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) n -= 1.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) n += 10.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) n -= 10.0f;
    return n;
}
bool stepFloat(ImGuiID id, float* v, float a, float b, const char* f) {
    const float n = arrowSteps(id);
    if (n == 0.0f || !v) return false;
    const float step = keyStepOf(f), grid = std::pow(10.0f, float(decimalsOf(f)));
    float x = std::round((*v + n * step) * grid) / grid; // on the digits shown (no 0.30000001)
    if (a < b) x = std::clamp(x, a, b);
    if (x == *v) return false;
    *v = x;
    ImGui::MarkItemEdited(id);
    return true;
}
// The fields of a DragFloatN: ImGui gives each component the id of "" under (label, index).
bool stepFloats(const char* l, float* v, int n, float a, float b, const char* f) {
    bool changed = false;
    ImGui::PushID(l);
    for (int i = 0; i < n; ++i) {
        ImGui::PushID(i);
        changed |= stepFloat(ImGui::GetID(""), v + i, a, b, f);
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}
bool stepInt(ImGuiID id, int* v, int a, int b) {
    const float n = arrowSteps(id);
    if (n == 0.0f || !v) return false;
    int x = *v + int(n);
    if (a < b) x = std::clamp(x, a, b);
    if (x == *v) return false;
    *v = x;
    ImGui::MarkItemEdited(id);
    return true;
}
} // namespace
bool dragFloat(const char* l, float* v, float s, float a, float b, const char* f, int fl) {
    bool changed = ImGui::DragFloat(l, v, s, a, b, f, clampTyped(a, b, fl));
    return stepFloat(ImGui::GetItemID(), v, a, b, f) || changed;
}
bool dragFloat2(const char* l, float v[2], float s, float a, float b, const char* f, int fl) {
    bool changed = ImGui::DragFloat2(l, v, s, a, b, f, clampTyped(a, b, fl));
    return stepFloats(l, v, 2, a, b, f) || changed;
}
// Every three-number field in the editor is x, y, z (a place, a turn, a size): each number gets its axis colour, the
// gizmo's red, green and blue, as a bar on its left and the letter faint on its right where it clears the number (Kees 3 Dec, again 9 Dec 21:17:
// "Everything that has those types of numbers should be able to have like the red, green, and blue indicators").
// The same ids as ImGui::DragFloat3 (label, then each component's index), so arrow-key stepping (stepFloats) and every
// test that finds a field still find it.
bool dragFloat3(const char* l, float v[3], float s, float a, float b, const char* f, int fl) {
    static constexpr ImU32 kAxis[3] = { khy::ui::rgba(226, 74, 66, 255), khy::ui::rgba(96, 196, 86, 255), khy::ui::rgba(70, 136, 240, 255) };
    static constexpr const char* kLetter[3] = { "X", "Y", "Z" };
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    ImGuiContext& g = *GImGui;
    bool changed = false;
    ImGui::BeginGroup();
    ImGui::PushID(l);
    ImGui::PushMultiItemsWidths(3, ImGui::CalcItemWidth());
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(i);
        if (i > 0) ImGui::SameLine(0.0f, g.Style.ItemInnerSpacing.x);
        changed |= ImGui::DragScalar("", ImGuiDataType_Float, v + i, s, &a, &b, f, clampTyped(a, b, fl));
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float bar = std::max(3.0f, std::round(g.FontSize * 0.22f));
        dl->AddRectFilled(lo, ImVec2(lo.x + bar, hi.y), kAxis[i], g.Style.FrameRounding, (ImDrawFlags_RoundTopLeft | ImDrawFlags_RoundBottomLeft));
        const ImVec2 ts = ImGui::CalcTextSize(kLetter[i]);
        // Only where it clears the number by 2 px: the number is centred, so the letter (inset 0.6 padding from the
        // right edge) needs that much of the free half on its right (a narrow "-0.295 m" field drew the X over the m: G601).
        char shown[64];
        ImGui::DataTypeFormatString(shown, sizeof(shown), ImGuiDataType_Float, v + i, f);
        const float freeRight = (hi.x - lo.x - ImGui::CalcTextSize(shown).x) * 0.5f;
        if (freeRight >= ts.x + g.Style.FramePadding.x * 0.6f + 2.0f)
            dl->AddText(ImVec2(hi.x - ts.x - g.Style.FramePadding.x * 0.6f, lo.y + (hi.y - lo.y - ts.y) * 0.5f),
                        (kAxis[i] & 0x00FFFFFFu) | 0xA0000000u, kLetter[i]);
        ImGui::PopID();
        ImGui::PopItemWidth();
    }
    ImGui::PopID();
    const char* end = ImGui::FindRenderedTextEnd(l);
    if (l != end) {
        ImGui::SameLine(0.0f, g.Style.ItemInnerSpacing.x);
        ImGui::TextEx(l, end);
    }
    ImGui::EndGroup();
    return stepFloats(l, v, 3, a, b, f) || changed;
}
bool dragFloat4(const char* l, float v[4], float s, float a, float b, const char* f, int fl) {
    bool changed = ImGui::DragFloat4(l, v, s, a, b, f, clampTyped(a, b, fl));
    return stepFloats(l, v, 4, a, b, f) || changed;
}
bool dragInt(const char* l, int* v, float s, int a, int b, const char* f, int fl) {
    bool changed = ImGui::DragInt(l, v, s, a, b, f, clampTyped(float(a), float(b), fl));
    return stepInt(ImGui::GetItemID(), v, a, b) || changed;
}
bool sliderFloat(const char* l, float* v, float a, float b, const char* f, int fl) {
    bool changed = ImGui::SliderFloat(l, v, a, b, f, fl);
    return stepFloat(ImGui::GetItemID(), v, a, b, f) || changed;
}
bool sliderInt(const char* l, int* v, int a, int b, const char* f, int fl) {
    bool changed = ImGui::SliderInt(l, v, a, b, f, fl);
    return stepInt(ImGui::GetItemID(), v, a, b) || changed;
}
bool inputInt(const char* l, int* v, int s, int sf, int f) { return ImGui::InputInt(l, v, s, sf, f); }
bool inputDouble(const char* l, double* v, double s, double sf, const char* fmt, int f) { return ImGui::InputDouble(l, v, s, sf, fmt, f); }
bool colorEdit3(const char* l, float c[3], int f) { return ImGui::ColorEdit3(l, c, f); }
bool colorEdit4(const char* l, float c[4], int f) { return ImGui::ColorEdit4(l, c, f); }
bool colorPicker3(const char* l, float c[3], int f) { return ImGui::ColorPicker3(l, c, f); }
bool colorButton(const char* id, Vec4 c, int f, Vec2 s) { return ImGui::ColorButton(id, iv(c), f, iv(s)); }
void plotLines(const char* l, const float* v, int n, int o, const char* ov, float a, float b, Vec2 s, int stride) {
    ImGui::PlotLines(l, v, n, o, ov, a, b, iv(s), stride);
}

bool inputText(const char* l, char* buf, size_t n, int f) { return ImGui::InputText(l, buf, n, f); }
bool inputTextWithHint(const char* l, const char* h, char* buf, size_t n, int f) { return ImGui::InputTextWithHint(l, h, buf, n, f); }
bool inputTextMultiline(const char* l, char* buf, size_t n, Vec2 s, int f) { return ImGui::InputTextMultiline(l, buf, n, iv(s), f); }

namespace {
int growString(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* s = static_cast<std::string*>(d->UserData);
        s->resize(size_t(d->BufTextLen));
        d->Buf = s->data();
    }
    return 0;
}

struct HookCall {
    std::string* text;
    TextEditHook hook;
    void* user;
};
int hookTrampoline(ImGuiInputTextCallbackData* d) {
    auto* c = static_cast<HookCall*>(d->UserData);
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        c->text->resize(size_t(d->BufTextLen));
        d->Buf = c->text->data();
        return 0;
    }
    if (!c->hook) return 0;
    TextEdit e;
    e.event = d->EventFlag;
    e.user = c->user;
    e.buf = d->Buf;
    e.bufTextLen = d->BufTextLen;
    e.cursorPos = d->CursorPos;
    e.selectionStart = d->SelectionStart;
    e.selectionEnd = d->SelectionEnd;
    e.impl = d;
    const int r = c->hook(e);
    // deleteChars/insertChars already moved the data's fields; the hook's own changes to the cursor win
    if (e.cursorPos != d->CursorPos || e.selectionStart != d->SelectionStart || e.selectionEnd != d->SelectionEnd) {
        d->CursorPos = e.cursorPos;
        d->SelectionStart = e.selectionStart;
        d->SelectionEnd = e.selectionEnd;
    }
    return r;
}
} // namespace

void TextEdit::deleteChars(int pos, int count) {
    auto* d = static_cast<ImGuiInputTextCallbackData*>(impl);
    d->CursorPos = cursorPos;
    d->SelectionStart = selectionStart;
    d->SelectionEnd = selectionEnd;
    d->DeleteChars(pos, count);
    buf = d->Buf;
    bufTextLen = d->BufTextLen;
    cursorPos = d->CursorPos;
    selectionStart = d->SelectionStart;
    selectionEnd = d->SelectionEnd;
}
void TextEdit::insertChars(int pos, const char* t) {
    auto* d = static_cast<ImGuiInputTextCallbackData*>(impl);
    d->CursorPos = cursorPos;
    d->SelectionStart = selectionStart;
    d->SelectionEnd = selectionEnd;
    d->InsertChars(pos, t);
    buf = d->Buf;
    bufTextLen = d->BufTextLen;
    cursorPos = d->CursorPos;
    selectionStart = d->SelectionStart;
    selectionEnd = d->SelectionEnd;
}

bool inputText(const char* l, std::string& t, int f) {
    return ImGui::InputText(l, t.data(), t.capacity() + 1, f | ImGuiInputTextFlags_CallbackResize, growString, &t);
}
bool inputTextWithHint(const char* l, const char* h, std::string& t, int f) {
    return ImGui::InputTextWithHint(l, h, t.data(), t.capacity() + 1, f | ImGuiInputTextFlags_CallbackResize, growString, &t);
}
bool inputTextMultiline(const char* l, std::string& t, Vec2 s, int f, TextEditHook hook, void* user) {
    HookCall c{ &t, hook, user };
    return ImGui::InputTextMultiline(l, t.data(), t.capacity() + 1, iv(s), f | ImGuiInputTextFlags_CallbackResize, hookTrampoline, &c);
}

namespace {
// The child window a multi-line text box keeps its text in, as ImGui names it.
ImGuiWindow* textBoxWindow(const char* label) {
    ImGuiWindow* parent = ImGui::GetCurrentWindowRead();
    if (!parent) return nullptr;
    char name[512];
    std::snprintf(name, sizeof name, "%s/%s_%08X", parent->Name, label, ImGui::GetID(label));
    return ImGui::FindWindowByName(name);
}
} // namespace

TextBox textBox(const char* label) {
    TextBox out;
    ImGuiWindow* box = textBoxWindow(label);
    if (!box) return out;
    out.found = true;
    out.pos = gv(box->Pos);
    out.size = gv(box->Size);
    const ImGuiInputTextState* st = ImGui::GetInputTextState(ImGui::GetID(label));
    out.scroll = Vec2(st ? st->Scroll.x : 0.0f, box->Scroll.y);
    out.clipMin = gv(box->InnerClipRect.Min);
    out.clipMax = gv(box->InnerClipRect.Max);
    return out;
}
void setTextBoxScrollY(const char* label, float y) {
    if (ImGuiWindow* box = textBoxWindow(label)) ImGui::SetScrollY(box, y);
}
DrawList textBoxDrawList(const char* label) {
    ImGuiWindow* box = textBoxWindow(label);
    return DrawList(box ? box->DrawList : nullptr);
}
void releaseTextBox() {
    if (ImGui::GetInputTextState(ImGui::GetActiveID())) ImGui::ClearActiveID();
}

// ---- trees, lists, menus, popups, tabs, tables

bool treeNode(const char* l) { return ImGui::TreeNode(l); }
bool treeNode(const char* id, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    const bool r = ImGui::TreeNodeV(id, fmt, a);
    va_end(a);
    return r;
}
bool treeNode(const void* id, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    const bool r = ImGui::TreeNodeV(id, fmt, a);
    va_end(a);
    return r;
}
bool treeNodeEx(const char* l, int f) { return ImGui::TreeNodeEx(l, f); }
bool treeNodeEx(const char* id, int f, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    const bool r = ImGui::TreeNodeExV(id, f, fmt, a);
    va_end(a);
    return r;
}
bool treeNodeEx(const void* id, int f, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    const bool r = ImGui::TreeNodeExV(id, f, fmt, a);
    va_end(a);
    return r;
}
void treePop() { ImGui::TreePop(); }
void treeLeafLine(const glm::vec2& rowStart) {
    if (ImGui::GetCurrentWindow()->DC.TreeDepth <= 0) return; // not inside an open node: nothing stems from anything
    ImGui::TreeNodeDrawLineToChildNode(ImVec2(rowStart.x, rowStart.y));
}
void treeLeafItem() {
    const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
    treeLeafLine(glm::vec2(lo.x, (lo.y + hi.y) * 0.5f));
}
void setNextItemOpen(bool o, int c) { ImGui::SetNextItemOpen(o, c); }
// Every folding header looks like ui::section (docs/editor-ui-guidelines.md rule 3; R6, Kees 2026-11-25: "distinct
// headers: size, bold, band"): the heading font on a violet band, lighter under the mouse, with a lilac bar at its
// leading edge, instead of the selected-row violet.
namespace {
struct HeaderLook {
    HeaderLook() {
        ImGui::PushStyleColor(ImGuiCol_Header, ui::colour(ui::Colour::Violet, 0.22f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ui::colour(ui::Colour::Violet, 0.45f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ui::colour(ui::Colour::Violet, 0.7f));
        ui::pushFont(ui::Font::Heading);
    }
    ~HeaderLook() {
        gui::popFont();
        ImGui::PopStyleColor(3);
    }
    HeaderLook(const HeaderLook&) = delete;
    HeaderLook& operator=(const HeaderLook&) = delete;
    // The accent bar on the header just drawn (drawn after it, so it sits on the band).
    static void accent() {
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        const float bar = std::max(3.0f, std::round(ImGui::GetFontSize() * 0.15f));
        ImGui::GetWindowDrawList()->AddRectFilled(mn, ImVec2(mn.x + bar, mx.y), ui::colour(ui::Colour::Lilac), ImGui::GetStyle().FrameRounding,
                                                  ImDrawFlags_RoundTopLeft | ImDrawFlags_RoundBottomLeft);
    }
};
} // namespace
bool collapsingHeader(const char* l, int f) {
    const HeaderLook look;
    const bool open = ImGui::CollapsingHeader(l, f);
    HeaderLook::accent();
    return open;
}
bool collapsingHeader(const char* l, bool* v, int f) {
    const HeaderLook look;
    const bool open = ImGui::CollapsingHeader(l, v, f);
    HeaderLook::accent();
    return open;
}
bool selectable(const char* l, bool s, int f, Vec2 sz) { return ImGui::Selectable(l, s, f, iv(sz)); }
bool selectable(const char* l, bool* s, int f, Vec2 sz) { return ImGui::Selectable(l, s, f, iv(sz)); }

ListClipper::ListClipper() : m_impl(new ImGuiListClipper) {}
ListClipper::~ListClipper() { delete static_cast<ImGuiListClipper*>(m_impl); }
void ListClipper::begin(int count, float h) { static_cast<ImGuiListClipper*>(m_impl)->Begin(count, h); }
void ListClipper::includeItem(int index) { static_cast<ImGuiListClipper*>(m_impl)->IncludeItemByIndex(index); }
bool ListClipper::step() {
    auto* c = static_cast<ImGuiListClipper*>(m_impl);
    const bool more = c->Step();
    displayStart = c->DisplayStart;
    displayEnd = c->DisplayEnd;
    return more;
}
void ListClipper::end() { static_cast<ImGuiListClipper*>(m_impl)->End(); }

bool beginMainMenuBar() { return ImGui::BeginMainMenuBar(); }
void endMainMenuBar() { ImGui::EndMainMenuBar(); }
bool beginMenu(const char* l, bool e) {
    pushPopupPadding(); // a submenu's window begins inside BeginMenu
    const bool open = ImGui::BeginMenu(l, e);
    ImGui::PopStyleVar();
    return open;
}
void endMenu() { ImGui::EndMenu(); }
bool menuItem(const char* l, const char* s, bool sel, bool e) { return ImGui::MenuItem(l, s, sel, e); }
bool menuItem(const char* l, const char* s, bool* sel, bool e) { return ImGui::MenuItem(l, s, sel, e); }
void openPopup(const char* id, int f) { ImGui::OpenPopup(id, f); }
void openPopup(Id id, int f) { ImGui::OpenPopup(id, f); }
// Room around every popup and right-click menu (Kees 2026-12-04: "the menu is cut off, it needs more margin so you can
// see all the letters"; again 19 Dec: the Scene view's right-click menu "looks cut off as if you did not place any
// margins"): the window's own padding at the editor's compact size left the last letter of a row and the shortcut
// against the edge, and a popup opened from a window that pushed no padding (the Scene view, for its game picture) had
// none at all, its title cut at the edge. At least the theme's padding and 1 x 0.75 font sizes, whatever was pushed.
void pushPopupPadding() {
    const float fs = ImGui::GetFontSize();
    const ImGuiStyle& st = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::max(st.WindowPadding.x, std::round(fs * 1.0f)), std::max(st.WindowPadding.y, std::round(fs * 0.75f))));
}
// The padding and a least width of 12 font sizes; the window reads them while it begins, so they are popped straight
// after (as TooltipLook does). A closed popup begins no window: ImGui's BeginPopupEx then clears the size constraint,
// so it never lands on the next window.
struct ContextMenuLook {
    ContextMenuLook() {
        pushPopupPadding();
        ImGui::SetNextWindowSizeConstraints(ImVec2(std::round(ImGui::GetFontSize() * 12.0f), 0.0f), ImVec2(FLT_MAX, FLT_MAX));
    }
    ~ContextMenuLook() { ImGui::PopStyleVar(1); }
    ContextMenuLook(const ContextMenuLook&) = delete;
    ContextMenuLook& operator=(const ContextMenuLook&) = delete;
};
bool beginPopupContextItem(const char* id, int f) {
    // A closed menu begins no window: ImGui's BeginPopupEx then clears the size constraint, so it never lands on the
    // next window.
    const ContextMenuLook look;
    // A greyed item is not hovered, so ImGui never opens its menu: a greyed button's settings (the assistant's microphone
    // pick while there is no speech server, G297) could not be reached. Open it here when the pointer is over it anyway.
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_AllowWhenBlockedByPopup) &&
        !ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup)) {
        const int mask = f & ImGuiPopupFlags_MouseButtonMask_;
        const int button = mask == 0 ? ImGuiMouseButton_Right : (mask >> 2) - 1;
        if (ImGui::IsMouseReleased(button)) ImGui::OpenPopup(id ? ImGui::GetID(id) : ImGui::GetItemID(), f);
    }
    return ImGui::BeginPopupContextItem(id, f);
}
bool beginPopupContextWindow(const char* id, int f) {
    const ContextMenuLook look;
    return ImGui::BeginPopupContextWindow(id, f);
}
bool beginPopup(const char* id, int f) {
    const ContextMenuLook look;
    return ImGui::BeginPopup(id, f);
}
bool beginPopupModal(const char* n, bool* o, int f) {
    pushPopupPadding(); // a dialog sizes itself: the padding alone
    const bool open = ImGui::BeginPopupModal(n, o, f);
    ImGui::PopStyleVar();
    return open;
}
void endPopup() { ImGui::EndPopup(); }
void closeCurrentPopup() { ImGui::CloseCurrentPopup(); }
bool isPopupOpen(const char* id, int f) { return ImGui::IsPopupOpen(id, f); }
// Every tooltip wraps its text at a reading width (32 font sizes, VS Code's hover width), so a long one never
// runs off the screen (docs/editor-ui-guidelines.md rule 7).
// G618: and never wider than the panel it belongs to, so a tooltip of a narrow panel at the screen's edge (the Inspector)
// stays over that panel instead of reaching past its left side.
float tooltipTextWidth(float wanted) {
    const float fs = ImGui::GetFontSize();
    const ImGuiWindow* w = ImGui::GetCurrentContext() ? ImGui::GetCurrentWindowRead() : nullptr;
    if (!w || (w->Flags & ImGuiWindowFlags_Tooltip)) return wanted; // already inside a tooltip: as asked
    const ImGuiWindow* panel = w->RootWindow ? w->RootWindow : w;
    // The tooltip's own padding and border (TooltipLook) on both sides.
    const float room = panel->Size.x - 2.0f * (std::round(fs * 0.95f) + std::max(1.0f, std::round(fs * 0.09f)));
    return std::max(fs * 12.0f, std::min(wanted, room));
}
static float tooltipWrap(float width) { return ImGui::GetCursorPosX() + width; }
// Room to breathe and a soft edge for every tooltip (Kees 2026-11-27: "it's very tight, give it breathing room, rounded
// borders"). The window reads these while it begins, so they are popped straight after.
struct TooltipLook {
    TooltipLook() {
        const float fs = ImGui::GetFontSize();
        const ImGuiStyle& st = ImGui::GetStyle();
        const float round = st.FrameRounding > 0.0f ? std::round(fs * 0.7f) : 0.0f; // square looks stay square
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(fs * 0.95f), std::round(fs * 0.8f)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, round);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, round);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f); // every border one pixel (Kees 19 Dec), tooltips too
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.0f);
    }
    ~TooltipLook() { ImGui::PopStyleVar(5); }
    TooltipLook(const TooltipLook&) = delete;
    TooltipLook& operator=(const TooltipLook&) = delete;
};
bool beginTooltip() {
    const float width = tooltipTextWidth(ImGui::GetFontSize() * 32.0f);
    const TooltipLook look;
    if (!ImGui::BeginTooltip()) return false;
    ImGui::PushTextWrapPos(tooltipWrap(width));
    return true;
}
bool beginItemTooltip() {
    const float width = tooltipTextWidth(ImGui::GetFontSize() * 32.0f);
    const TooltipLook look;
    if (!ImGui::BeginItemTooltip()) return false;
    ImGui::PushTextWrapPos(tooltipWrap(width));
    return true;
}
void endTooltip() {
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
static void tooltipText(const char* fmt, va_list args) IM_FMTLIST(1);
static void tooltipText(const char* fmt, va_list args) {
    const float width = tooltipTextWidth(ImGui::GetFontSize() * 32.0f);
    const TooltipLook look;
    if (!ImGui::BeginTooltipEx(ImGuiTooltipFlags_OverridePrevious, ImGuiWindowFlags_None)) return;
    ImGui::PushTextWrapPos(tooltipWrap(width));
    ImGui::TextV(fmt, args);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
void setTooltip(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    tooltipText(fmt, a);
    va_end(a);
}
void setItemTooltip(const char* fmt, ...) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) return;
    va_list a;
    va_start(a, fmt);
    tooltipText(fmt, a);
    va_end(a);
}
bool beginTabBar(const char* id, int f) { return ImGui::BeginTabBar(id, f); }
void endTabBar() { ImGui::EndTabBar(); }
bool beginTabItem(const char* l, bool* o, int f) { return ImGui::BeginTabItem(l, o, f); }
void endTabItem() { ImGui::EndTabItem(); }
bool tabItemButton(const char* l, int f) { return ImGui::TabItemButton(l, f); }
bool beginTable(const char* id, int c, int f, Vec2 o, float w) { return ImGui::BeginTable(id, c, f, iv(o), w); }
void endTable() { ImGui::EndTable(); }
void tableSetupColumn(const char* l, int f, float w, Id u) { ImGui::TableSetupColumn(l, f, w, u); }
void tableSetupScrollFreeze(int c, int r) { ImGui::TableSetupScrollFreeze(c, r); }
void tableHeadersRow() { ImGui::TableHeadersRow(); }
void tableHeader(const char* l) { ImGui::TableHeader(l); }
void tableNextRow(int f, float h) { ImGui::TableNextRow(f, h); }
bool tableNextColumn() { return ImGui::TableNextColumn(); }
bool tableSetColumnIndex(int c) { return ImGui::TableSetColumnIndex(c); }
void tableSetBgColor(int t, uint32_t c, int col) { ImGui::TableSetBgColor(t, c, col); }

// ---- the last item drawn, and focus

bool isItemHovered(int f) { return ImGui::IsItemHovered(f); }
bool isItemActive() { return ImGui::IsItemActive(); }
bool isItemActivated() { return ImGui::IsItemActivated(); }
bool isItemDeactivated() { return ImGui::IsItemDeactivated(); }
bool isItemDeactivatedAfterEdit() { return ImGui::IsItemDeactivatedAfterEdit(); }
bool isItemEdited() { return ImGui::IsItemEdited(); }
bool isItemClicked(MouseButton b) { return ImGui::IsItemClicked(button(b)); }
bool isItemToggledOpen() { return ImGui::IsItemToggledOpen(); }
bool isAnyItemActive() { return ImGui::IsAnyItemActive(); }
Vec2 itemRectMin() { return gv(ImGui::GetItemRectMin()); }
Vec2 itemRectMax() { return gv(ImGui::GetItemRectMax()); }
Vec2 itemRectSize() { return gv(ImGui::GetItemRectSize()); }
Id itemId() { return ImGui::GetItemID(); }
void setItemDefaultFocus() { ImGui::SetItemDefaultFocus(); }
void setKeyboardFocusHere(int o) { ImGui::SetKeyboardFocusHere(o); }
void beginDisabled(bool d) { ImGui::BeginDisabled(d); }
void endDisabled() { ImGui::EndDisabled(); }

// ---- mouse and keys

bool isMouseDown(MouseButton b) { return ImGui::IsMouseDown(button(b)); }
bool isMouseClicked(MouseButton b, bool r) { return ImGui::IsMouseClicked(button(b), r); }
bool isMouseDoubleClicked(MouseButton b) { return ImGui::IsMouseDoubleClicked(button(b)); }
bool isMouseReleased(MouseButton b) { return ImGui::IsMouseReleased(button(b)); }
bool isMouseDragging(MouseButton b, float t) { return ImGui::IsMouseDragging(button(b), t); }
bool isMouseHoveringRect(Vec2 a, Vec2 b, bool c) { return ImGui::IsMouseHoveringRect(iv(a), iv(b), c); }
void setMouseCursor(int c) { ImGui::SetMouseCursor(c); }
bool isKeyPressed(Key key, bool repeat) {
    const ImGuiKey k = imguiKey(key);
    return k != ImGuiKey_None && ImGui::IsKeyPressed(k, repeat);
}
bool shortcut(Key key, int mods, bool global) {
    const ImGuiKey k = imguiKey(key);
    return k != ImGuiKey_None && ImGui::Shortcut(ImGuiKeyChord(k) | modsChord(mods), global ? ImGuiInputFlags_RouteGlobal : 0);
}
void setClipboardText(const char* t) { ImGui::SetClipboardText(t); }

// ---- drag and drop

bool beginDragDropSource(int f) { return ImGui::BeginDragDropSource(f); }
bool setDragDropPayload(const char* t, const void* d, size_t n, int c) { return ImGui::SetDragDropPayload(t, d, n, c); }
void endDragDropSource() { ImGui::EndDragDropSource(); }
bool beginDragDropTarget() { return ImGui::BeginDragDropTarget(); }
void endDragDropTarget() { ImGui::EndDragDropTarget(); }
bool acceptDragDropPayload(const char* type, Payload& out, int f) {
    const ImGuiPayload* p = ImGui::AcceptDragDropPayload(type, f);
    if (!p) return false;
    out.data = p->Data;
    out.size = p->DataSize;
    return true;
}
bool dragDropPayload(const char* type, Payload* out) {
    const ImGuiPayload* p = ImGui::GetDragDropPayload();
    if (!p || !p->IsDataType(type)) return false;
    if (out) {
        out->data = p->Data;
        out->size = p->DataSize;
    }
    return true;
}

// ---- drawing

namespace {
ImDrawList* dlOf(const DrawList& d) { return static_cast<ImDrawList*>(d.impl()); }
} // namespace

void DrawList::addLine(Vec2 a, Vec2 b, uint32_t c, float t) const { dlOf(*this)->AddLine(iv(a), iv(b), c, t); }
void DrawList::addRect(Vec2 a, Vec2 b, uint32_t c, float r, float t, int f) const { dlOf(*this)->AddRect(iv(a), iv(b), c, r, t, f); }
void DrawList::addRectFilled(Vec2 a, Vec2 b, uint32_t c, float r, int f) const { dlOf(*this)->AddRectFilled(iv(a), iv(b), c, r, f); }
void DrawList::addQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t col, float t) const { dlOf(*this)->AddQuad(iv(a), iv(b), iv(c), iv(d), col, t); }
void DrawList::addQuadFilled(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t col) const { dlOf(*this)->AddQuadFilled(iv(a), iv(b), iv(c), iv(d), col); }
void DrawList::addTriangle(Vec2 a, Vec2 b, Vec2 c, uint32_t col, float t) const { dlOf(*this)->AddTriangle(iv(a), iv(b), iv(c), col, t); }
void DrawList::addTriangleFilled(Vec2 a, Vec2 b, Vec2 c, uint32_t col) const { dlOf(*this)->AddTriangleFilled(iv(a), iv(b), iv(c), col); }
void DrawList::addCircle(Vec2 p, float r, uint32_t c, int s, float t) const { dlOf(*this)->AddCircle(iv(p), r, c, s, t); }
void DrawList::addCircleFilled(Vec2 p, float r, uint32_t c, int s) const { dlOf(*this)->AddCircleFilled(iv(p), r, c, s); }
void DrawList::addEllipse(Vec2 p, Vec2 r, uint32_t c, float rot, int s, float t) const { dlOf(*this)->AddEllipse(iv(p), iv(r), c, rot, s, t); }
void DrawList::addEllipseFilled(Vec2 p, Vec2 r, uint32_t c, float rot, int s) const { dlOf(*this)->AddEllipseFilled(iv(p), iv(r), c, rot, s); }
void DrawList::addText(Vec2 p, uint32_t c, const char* t, const char* e) const { dlOf(*this)->AddText(iv(p), c, t, e); }
void DrawList::addText(Font* f, float s, Vec2 p, uint32_t c, const char* t, const char* e, float w) const {
    dlOf(*this)->AddText(imFont(f), s, iv(p), c, t, e, w);
}
void DrawList::addPolyline(const Vec2* pts, int n, uint32_t c, float t, int f) const {
    static_assert(sizeof(Vec2) == sizeof(ImVec2));
    dlOf(*this)->AddPolyline(reinterpret_cast<const ImVec2*>(pts), n, c, t, f);
}
void DrawList::addConvexPolyFilled(const Vec2* pts, int n, uint32_t c) const {
    dlOf(*this)->AddConvexPolyFilled(reinterpret_cast<const ImVec2*>(pts), n, c);
}
void DrawList::addConcavePolyFilled(const Vec2* pts, int n, uint32_t c) const {
    dlOf(*this)->AddConcavePolyFilled(reinterpret_cast<const ImVec2*>(pts), n, c);
}
void DrawList::addBezierCubic(Vec2 a, Vec2 b, Vec2 c, Vec2 d, uint32_t col, float t, int s) const {
    dlOf(*this)->AddBezierCubic(iv(a), iv(b), iv(c), iv(d), col, t, s);
}
void DrawList::addBezierQuadratic(Vec2 a, Vec2 b, Vec2 c, uint32_t col, float t, int s) const {
    dlOf(*this)->AddBezierQuadratic(iv(a), iv(b), iv(c), col, t, s);
}
namespace {
std::function<TextureId(const std::string&)> g_imageProvider;
} // namespace

TextureId imageFile(const std::string& path) { return g_imageProvider ? g_imageProvider(path) : TextureId(0); }
void setImageProvider(std::function<TextureId(const std::string&)> provider) { g_imageProvider = std::move(provider); }
namespace {
std::function<TextureId(const std::string&, const uint8_t*, int, int)> g_pixelsProvider;
} // namespace
TextureId imagePixels(const std::string& key, const uint8_t* rgba, int width, int height) {
    return g_pixelsProvider ? g_pixelsProvider(key, rgba, width, height) : TextureId(0);
}
void setPixelsProvider(std::function<TextureId(const std::string&, const uint8_t*, int, int)> provider) { g_pixelsProvider = std::move(provider); }

void DrawList::addImage(TextureId tex, Vec2 a, Vec2 b, Vec2 ua, Vec2 ub, uint32_t c) const {
    dlOf(*this)->AddImage(ImTextureRef(ImTextureID(tex)), iv(a), iv(b), iv(ua), iv(ub), c);
}
void DrawList::addLineH(float x0, float x1, float y, uint32_t c, float t, int f) const { dlOf(*this)->AddLineH(x0, x1, y, c, t, f); }
void DrawList::addLineV(float x, float y0, float y1, uint32_t c, float t, int f) const { dlOf(*this)->AddLineV(x, y0, y1, c, t, f); }
void DrawList::addArrow(Vec2 p, uint32_t c, int dir, float s) const { ImGui::RenderArrow(dlOf(*this), iv(p), c, ImGuiDir(dir), s); }
void DrawList::pathLineTo(Vec2 p) const { dlOf(*this)->PathLineTo(iv(p)); }
void DrawList::pathFillConvex(uint32_t c) const { dlOf(*this)->PathFillConvex(c); }
void DrawList::pushClipRect(Vec2 a, Vec2 b, bool i) const { dlOf(*this)->PushClipRect(iv(a), iv(b), i); }
void DrawList::pushClipRectFullScreen() const { dlOf(*this)->PushClipRectFullScreen(); }
void DrawList::popClipRect() const { dlOf(*this)->PopClipRect(); }
void DrawList::pushDrawFlag(int f, bool on) const { dlOf(*this)->PushDrawFlag(f, on); }
void DrawList::popDrawFlag() const { dlOf(*this)->PopDrawFlag(); }
void DrawList::channelsSplit(int n) const { dlOf(*this)->ChannelsSplit(n); }
void DrawList::channelsSetCurrent(int n) const { dlOf(*this)->ChannelsSetCurrent(n); }
void DrawList::channelsMerge() const { dlOf(*this)->ChannelsMerge(); }
DrawList windowDrawList() { return DrawList(ImGui::GetWindowDrawList()); }
DrawList foregroundDrawList() { return DrawList(ImGui::GetForegroundDrawList()); }
DrawList backgroundDrawList() { return DrawList(ImGui::GetBackgroundDrawList()); }

// ---- docking

namespace dock {
namespace {
void fill(const ImGuiDockNode* n, Node& out) {
    out.id = n->ID;
    out.pos = gv(n->Pos);
    out.size = gv(n->Size);
    out.visible = n->IsVisible;
    out.central = n->IsCentralNode();
    out.leaf = n->IsLeafNode();
    out.windowCount = n->Windows.Size;
    out.firstWindow = n->Windows.Size > 0 ? n->Windows[0]->Name : nullptr;
    out.parent = n->ParentNode ? n->ParentNode->ID : 0;
    out.splitAxis = n->ParentNode ? int(n->ParentNode->SplitAxis) : -1;
    out.childIndex = !n->ParentNode ? -1 : n->ParentNode->ChildNodes[0] == n ? 0 : n->ParentNode->ChildNodes[1] == n ? 1 : -1;
}
void fill(const ImGuiWindow* w, Window& out) {
    out.name = w->Name;
    out.id = w->ID;
    out.flags = w->Flags;
    out.dockId = w->DockId;
    out.dockNode = w->DockNode ? w->DockNode->ID : 0;
    out.dockActive = w->DockIsActive;
    out.active = w->Active;
    out.wasActive = w->WasActive;
    out.hidden = w->Hidden;
    out.dockHost = w->DockNodeAsHost != nullptr;
    out.dockTabVisible = w->DockTabIsVisible;
    out.pos = gv(w->Pos);
    out.size = gv(w->Size);
}
} // namespace

void clear(Id d) { ImGui::DockBuilderRemoveNodeChildNodes(d); }
Id split(Id node, int dir, float ratio, Id* rest) { return ImGui::DockBuilderSplitNode(node, ImGuiDir(dir), ratio, nullptr, rest); }
void put(const char* window, Id node) { ImGui::DockBuilderDockWindow(window, node); }
void finish(Id d) { ImGui::DockBuilderFinish(d); }
void setSize(Id node, Vec2 size) { ImGui::DockBuilderSetNodeSize(node, iv(size)); }
bool node(Id id, Node& out) {
    const ImGuiDockNode* n = id ? ImGui::DockBuilderGetNode(id) : nullptr;
    if (!n) return false;
    fill(n, out);
    return true;
}
bool centralNode(Id d, Node& out) {
    const ImGuiDockNode* n = d ? ImGui::DockBuilderGetCentralNode(d) : nullptr;
    if (!n) return false;
    fill(n, out);
    return true;
}
void passMouseThrough(Id d, Vec2 min, Vec2 max) {
    const ImGuiDockNode* n = d ? ImGui::DockBuilderGetNode(d) : nullptr;
    if (!n || !n->HostWindow || max.x <= min.x || max.y <= min.y) return;
    // A hit-test hole, as the dock space makes itself over an empty middle node (ImGuiDockNodeFlags_PassthruCentralNode),
    // in its own window and the one round it (DockSpaceOverViewport's); the docked window there passes the mouse on by
    // its own NoMouseInputs. One hole a window: an empty middle already has its own.
    const ImVec2 at(min.x, min.y), size(max.x - min.x, max.y - min.y);
    for (ImGuiWindow* w : { n->HostWindow, n->HostWindow->ParentWindow })
        if (w && w->HitTestHoleSize.x == 0) ImGui::SetWindowHitTestHole(w, at, size);
}
bool tabs(Id id, std::vector<Id>& order, Id& shown) {
    const ImGuiDockNode* n = id ? ImGui::DockBuilderGetNode(id) : nullptr;
    order.clear();
    shown = 0;
    if (!n || !n->TabBar) return false;
    for (const ImGuiTabItem& t : n->TabBar->Tabs)
        if (t.Window) {
            order.push_back(t.Window->ID);
            if (t.ID == n->TabBar->SelectedTabId) shown = t.Window->ID;
        }
    return !order.empty();
}
void setTabs(Id id, const std::vector<Id>& order, Id shown) {
    ImGuiDockNode* n = id ? ImGui::DockBuilderGetNode(id) : nullptr;
    if (!n || !n->TabBar) return;
    ImVector<ImGuiTabItem>& list = n->TabBar->Tabs;
    const auto rank = [&order](const ImGuiTabItem& t) {
        const auto at = t.Window ? std::find(order.begin(), order.end(), Id(t.Window->ID)) : order.end();
        return at == order.end() ? order.size() : size_t(at - order.begin());
    };
    std::stable_sort(list.begin(), list.end(), [&](const ImGuiTabItem& a, const ImGuiTabItem& b) { return rank(a) < rank(b); });
    for (const ImGuiTabItem& t : list)
        if (shown && t.Window && t.Window->ID == shown) {
            n->SelectedTabId = n->TabBar->SelectedTabId = n->TabBar->NextSelectedTabId = t.ID;
            // The focused window picks its node's tab every frame: when focus is in this node, it goes to the shown tab.
            ImGuiContext& g = *GImGui;
            if (g.NavWindow && g.NavWindow->RootWindow && g.NavWindow->RootWindow->DockNode == n && g.NavWindow->RootWindow != t.Window)
                ImGui::FocusWindow(t.Window);
        }
}
bool window(Id id, Window& out) {
    const ImGuiWindow* w = ImGui::FindWindowByID(id);
    if (!w) return false;
    fill(w, out);
    return true;
}
bool window(const char* name, Window& out) {
    const ImGuiWindow* w = ImGui::FindWindowByName(name);
    if (!w) return false;
    fill(w, out);
    return true;
}
int windowCount() { return GImGui ? GImGui->Windows.Size : 0; }
bool windowAt(int i, Window& out) {
    if (!GImGui || i < 0 || i >= GImGui->Windows.Size) return false;
    fill(GImGui->Windows[i], out);
    return true;
}
bool hasSettings(Id w) { return ImGui::FindWindowSettingsByID(w) != nullptr; }
bool nodeHolds(Id nodeId, Id insideId) {
    const ImGuiDockNode* node = ImGui::DockBuilderGetNode(nodeId);
    for (const ImGuiDockNode* n = insideId ? ImGui::DockBuilderGetNode(insideId) : nullptr; n; n = n->ParentNode)
        if (n == node) return true;
    return false;
}
} // namespace dock

const char* saveIniSettings(size_t* size) { return ImGui::SaveIniSettingsToMemory(size); }
void loadIniSettings(const char* t, size_t n) { ImGui::LoadIniSettingsFromMemory(t, n); }

// ---- gizmo

namespace gizmo {
void beginFrame() { ImGuizmo::BeginFrame(); }
void setDrawList(DrawList dl) { ImGuizmo::SetDrawlist(dlOf(dl)); }
void setRect(float x, float y, float w, float h) { ImGuizmo::SetRect(x, y, w, h); }
void setOrthographic(bool o) { ImGuizmo::SetOrthographic(o); }
void setSize(float s) { ImGuizmo::SetGizmoSizeClipSpace(s); }
void pushId(int id) { ImGuizmo::PushID(id); }
void popId() { ImGuizmo::PopID(); }
bool manipulate(const float* view, const float* proj, unsigned op, Space space, float* m, float* delta, const float* snap) {
    return ImGuizmo::Manipulate(view, proj, ImGuizmo::OPERATION(op), space == Space::Local ? ImGuizmo::LOCAL : ImGuizmo::WORLD, m, delta, snap);
}
bool isUsing() { return ImGuizmo::IsUsing(); }
bool isOver() { return ImGuizmo::IsOver(); }
} // namespace gizmo

void showDemoWindow(bool* open) { ImGui::ShowDemoWindow(open); }

} // namespace khy::gui
