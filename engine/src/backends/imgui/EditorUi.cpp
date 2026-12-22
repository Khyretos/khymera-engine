#include "khy/EditorUi.h"
#include "khy/EditorIcons.h"
#include "khy/PanelEdges.h"

#include "khy/Log.h"
#include "khy/TooltipAudit.h"
#include "khy/UiProbe.h"

#include "ImGuiTypes.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <set>
#include <vector>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <system_error>
#include <utility>

namespace khy::ui {

namespace {

std::array<ImFont*, size_t(Font::Count)> g_fonts{};
bool g_linear = false;

// A theme: the colour tokens as sRGB hex, the few shades that are not a
// token, and its shape. The tokens keep their meaning in every theme (Night,
// Plum, Panel: backgrounds from the bars to raised; Violet: fills that carry
// text; Lilac: small highlights; Mist, Muted: text), so a light theme has
// (Orange is each theme's highlight: the engine's ignition orange in Khymera, everywhere else the theme's own second
// colour made darker, Kees 2026-11-29: "the highlighting colour of each theme is their secondary colour but darker"),
// light "Night" and dark "Mist". All text is Mist, so every fill a theme
// names has to read under it (tests/test_editor_ui.cpp measures that).
struct Look {
    const char* name; // as the settings show it
    const char* id;   // as prefs.json and KHY_EDITOR_THEME spell it
    std::array<uint32_t, size_t(Colour::Count)> hex;
    uint32_t frame, frameHovered, frameActive; // fields: text boxes, sliders, check boxes
    uint32_t popup, titleActive;
    uint32_t button, buttonHovered, buttonActive;
    float buttonAlpha;    // the resting button's fill over the panel
    float rowAlt;         // how much Mist every second table row gets
    bool square;          // no rounded corners
    bool line;            // a line around every field and button (a white field on a light panel needs one)
    bool bevel;           // and a light edge beside that line
    uint32_t tabRow = 0;  // the panels' tab rows (their headers); 0: Night, as the gaps and bars
    uint32_t edge = 0;    // every panel's outline (focused or not: one look, the tab's top line marks focus) and ImGui's borders, solid; 0: Violet, a little see-through, orange round the panel you are in
};

// Status and kind colours for the two kinds of background.
#define KHY_ON_DARK 0x7ddc9a, 0xff7a8a, 0xffc53d, 0x6cb6ff, 0x4fd1e8, 0xf472d0, 0x2ec4b6, 0xb8e986, 0x9fb0ff, 0xa8b3c7
#define KHY_ON_LIGHT 0x157a3f, 0xc42138, 0x8a5a00, 0x1a62b8, 0x0b6f85, 0xa82a8c, 0x0c7069, 0x44700f, 0x4052c4, 0x4f5a6e

constexpr std::array<Look, size_t(Theme::Count)> kLooks = { {
    // The engine's own look, the website's (docs/website/assets/css/khymera-tokens.css): Chimera black, carbon and
    // steel greys, white text, the ignition orange for small highlights and icons. Orange fills with text on them are
    // a darker burnt orange, so white text reads on them (4.5:1).
    { "Khymera", "khymera",
      { 0x0a0a0a, 0x17171a, 0x202024, 0xa8480a, 0xff9447, 0xff8a2b, 0xf56e0a, 0xf2f0eb,
        0xa3a3ac, // Muted (the website's)
        KHY_ON_DARK },
      0x0a0a0a, 0x2a2a30, 0x34343b, 0x121214, 0x2a2a30, 0x2a2a30, 0x3a3a42, 0xa8480a, 1.0f, 0.03f, false, false, false },
    // The same on white: white and light greys, black text, purple for the highlights and the fills that carry text
    // (Kees 2026-11-29).
    { "Khymera Light", "khymera-light",
      // Mostly white everywhere (the menu bar, the status bar, the gaps); only the panels' tab rows are a mid grey, so
      // a panel's header reads apart from the background; an intense purple for the focus outline and the marks
      // (Kees 2026-11-29: the panels were lost on the background, then: keep the bars white, only the headers grey).
      // Every panel's outline a deep electric purple, clear on white and on grey; the panel you are in a darker one still.
      { 0xf4f4f6, 0xffffff, 0xeeeef2, 0xb79cf5, 0x4a14d4, 0x6a2cff, 0x3a0ab8, 0x0a0a0a, 0x4c4c55, KHY_ON_LIGHT },
      0xffffff, 0xf2edfd, 0xe4d9fa, 0xffffff, 0xc8c8d0, 0xe2e2e8, 0xe4d9fa, 0xc4aef5, 1.0f, 0.04f, false, true, false, 0xc8c8d0, 0x7b45ee },
    // The brand (kk palette: night, plum, violet, lilac, neon, orange,
    // mist). Text is mist on night and plum; violet is for fills with
    // text on them, lilac for small highlights (checks, grabs, the
    // selected tab's line), the highlight (the Orange slot) a deeper violet, the brand orange stays on the logo.
    { "Kreative Kompas", "kk",
      { 0x0c0917, 0x1c1329, 0x251a36, 0x5c398e, 0xcca9ff, 0xbf4eff, 0x9466d6, 0xf4eefc,
        0xa89fb8, // Muted (dimmed text, 6.8:1 on plum)
        KHY_ON_DARK }, // Warn is amber, kept apart from the brand orange
      0x0c0917, 0x2a1d3e, 0x3a2856, 0x140e20, 0x2a1a45, 0x5c398e, 0x5c398e, 0x6f45ab, 0.55f, 0.03f, false, false, false },
    // The brand on paper: the same violets, lavender-white panels.
    { "Kreative Kompas Light", "kk-light",
      { 0xe6dff3, 0xf6f2fc, 0xece5f8, 0xc3a6ee, 0x6a3fb0, 0x9a2be0, 0x6a1fa8, 0x1c1329, 0x5a5070, KHY_ON_LIGHT },
      0xffffff, 0xf0e8fb, 0xe2d4f7, 0xfbf9fe, 0xd3bff2, 0xc3a6ee, 0xc3a6ee, 0xab86e4, 0.6f, 0.04f, false, true, false },
    // What most programs ship: neutral greys and one blue.
    { "Standard Light", "light",
      { 0xe2e2e2, 0xf3f3f3, 0xe9e9e9, 0x9cc3ee, 0x0f56a8, 0x0a58ca, 0x08449c, 0x1a1a1a, 0x595959, KHY_ON_LIGHT },
      0xffffff, 0xeaf2fb, 0xd6e6f8, 0xfafafa, 0xc9d9ea, 0xd4d4d4, 0xb9d5f3, 0x9cc3ee, 1.0f, 0.04f, false, true, false },
    { "Standard Dark", "dark",
      { 0x18181a, 0x252527, 0x303033, 0x2f5f9e, 0x7ab8ff, 0x3d9bff, 0x3a8ae6, 0xe8e8e8, 0xa0a0a0, KHY_ON_DARK },
      0x18181a, 0x2c2f36, 0x343a45, 0x1e1e20, 0x2a3f5c, 0x3c3c40, 0x4a4a50, 0x2f5f9e, 1.0f, 0.03f, false, false, false },
    // The desktops of the 1990s: one grey, white fields, square corners,
    // a dark line with a light edge around everything, navy for the marks.
    { "Classic", "classic",
      { 0xa9a9a9, 0xc0c0c0, 0xcdcdcd, 0x93a9dc, 0x000080, 0x1010c0, 0x2448b8, 0x000000, 0x383838,
        0x006400, 0xa00000, 0x6a4a00, 0x0000a0, 0x005f6f, 0x800080, 0x00605a, 0x3c5f00, 0x30309a, 0x3a4250 },
      0xffffff, 0xf2f2f2, 0xe2e6f2, 0xd4d0c8, 0x93a9dc, 0xc0c0c0, 0xd0d0d0, 0xa9a9a9, 1.0f, 0.05f, true, true, true },
} };
#undef KHY_ON_DARK
#undef KHY_ON_LIGHT

Theme g_theme = Theme::Khymera;
float g_scale = 0.0f; // 0 until setup(): no ImGui style to write yet
const Look& look() { return kLooks[size_t(g_theme)]; }

float toLinear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }

ImVec4 rgba(uint32_t hex, float a = 1.0f) {
    return ImVec4(float((hex >> 16) & 0xff) / 255.0f, float((hex >> 8) & 0xff) / 255.0f, float(hex & 0xff) / 255.0f, a);
}

// a mixed toward b by t (0..1), opaque.
ImVec4 mixed(uint32_t a, uint32_t b, float t) {
    const ImVec4 x = rgba(a), y = rgba(b);
    return ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, 1.0f);
}

constexpr const char* kDir = "assets/fonts/";

// Noto Sans: Latin with its extensions, Greek, Cyrillic, general
// punctuation, currency, arrows and maths operators.
// Also the signs people type in descriptions and notes: technical signs, shapes, symbols and dingbats (b58 kit sweep:
// a check mark showed as "?"). Inter has them (U+2713 check, U+2717 cross, U+25B6 play, U+2605 star, U+26A0 warning).
constexpr ImWchar kTextRanges[] = { 0x0020, 0x024F, 0x0370, 0x03FF, 0x0400, 0x04FF, 0x2000, 0x206F,
                                    0x20A0, 0x20CF, 0x2190, 0x21FF, 0x2200, 0x22FF, 0x2300, 0x23FF,
                                    0x2460, 0x24FF, 0x2500, 0x25FF, 0x2600, 0x26FF, 0x2700, 0x27BF, 0 };
constexpr ImWchar kPuaRanges[] = { 0xE000, 0xF8FF, 0 };
// Tabler Icons, U+EA02 to U+102F6 (tools/editor/gen_icons.py TABLER_RANGE): past the Private Use Area, so ImGui is
// built with IMGUI_USE_WCHAR32 (CMakeLists.txt).
constexpr ImWchar kTablerRanges[] = { 0xEA00, 0x103FF, 0 };
// The Nerd Fonts blocks khy/EditorIconsNerd.h names (tools/editor/gen_icons.py NERD_BLOCKS).
constexpr ImWchar kNerdRanges[] = { 0xE0A0, 0xE0D7, 0xE300, 0xE3E3, 0xE5FA, 0xE6B7, 0xE700, 0xE8EF,
                                    0xF300, 0xF381, 0xF400, 0xF533, 0 };

TextFace g_face = TextFace::Inter;
float g_barIconPx = 16.0f;
float g_zoom = 1.0f; // the text size setting: scales the fonts and every spacing (Settings > Text size)
std::vector<uint32_t> g_iconTints; // pushIconTint's stack
uint32_t g_forcedIcon = 0;         // forceIconColour: exactly this, in every icon theme
bool g_flatButtons = false;        // pushFlatButtons
ImVec4 g_themeButton;              // the theme's resting button fill (applyTheme)

IconTheme g_iconTheme = IconTheme::Monochrome;
IconOverrides g_iconOverrides;
Density g_density = Density::Normal;

// The icon colour now, faded like text inside BeginDisabled().
uint32_t iconTint() {
    if (g_forcedIcon) return ImGui::GetColorU32(ImGui::ColorConvertU32ToFloat4(g_forcedIcon));
    const uint32_t c = g_iconTints.empty() ? colour(Colour::Orange) : g_iconTints.back();
    return ImGui::GetColorU32(ImGui::ColorConvertU32ToFloat4(iconColour(c)));
}

bool exists(const char* file) {
    std::error_code ec;
    return std::filesystem::is_regular_file(std::string(kDir) + file, ec);
}

// "This font gives these ranges and nothing else", for ImGui 1.92 and later:
// glyphs are loaded when first drawn and come from the first merged font
// that has them, so a font's wanted ranges are said the other way round, as
// the ranges it must not give (ImFontConfig::GlyphExcludeRanges, which
// ImGui copies). Without it a text font's own private-use glyphs would
// replace icons, and an icon font's stray letters could fill text gaps.
// `ranges`: sorted pairs, zero-terminated, like the old glyph ranges.
struct Excluded {
    std::array<ImWchar, 34> v{}; // up to 16 wanted ranges
};
Excluded allBut(const ImWchar* ranges) {
    Excluded out;
    size_t n = 0;
    uint32_t next = 1; // 0 ends the list, so it can't start a range
    for (const ImWchar* r = ranges; r[0] != 0 && n + 4 < out.v.size(); r += 2) {
        if (r[0] > next) {
            out.v[n++] = ImWchar(next);
            out.v[n++] = ImWchar(r[0] - 1);
        }
        next = uint32_t(r[1]) + 1;
    }
    if (next <= IM_UNICODE_CODEPOINT_MAX) {
        out.v[n++] = ImWchar(next);
        out.v[n++] = ImWchar(IM_UNICODE_CODEPOINT_MAX);
    }
    return out;
}

ImFont* addText(const char* file, float px, const ImWchar* ranges) {
    if (!exists(file)) {
        log::get("DebugUi")->warn("'{}{}' not found next to the executable: the developer UI uses ImGui's built-in font", kDir, file);
        return nullptr;
    }
    const Excluded not_ = allBut(ranges);
    ImFontConfig cfg;
    cfg.PixelSnapH = true; // whole-pixel advances; oversampling stays automatic (1 with pixel snap)
    cfg.GlyphExcludeRanges = not_.v.data();
    return ImGui::GetIO().Fonts->AddFontFromFileTTF((std::string(kDir) + file).c_str(), px, &cfg);
}

// Merges a second text font into the one added just before it, for the
// letters the first one lacks.
void mergeText(const char* file, float px) {
    if (!exists(file)) return;
    const Excluded not_ = allBut(kTextRanges);
    ImFontConfig cfg;
    cfg.MergeMode = true;
    cfg.PixelSnapH = true;
    cfg.GlyphExcludeRanges = not_.v.data();
    ImGui::GetIO().Fonts->AddFontFromFileTTF((std::string(kDir) + file).c_str(), px, &cfg);
}

// Merges an icon font into the font added just before it: icons a little
// larger than the text, on a fixed advance so rows of icons line up.
void mergeIcons(const char* file, float px, const ImWchar* ranges, float sizeScale = 1.0f, float offsetY = 0.0f) {
    if (!exists(file)) {
        log::get("DebugUi")->warn("'{}{}' not found next to the executable: its icons draw as '?'", kDir, file);
        return;
    }
    const Excluded not_ = allBut(ranges);
    ImFontConfig cfg;
    cfg.MergeMode = true;
    cfg.OversampleH = 1;
    cfg.PixelSnapH = true;
    cfg.GlyphMinAdvanceX = std::round(px * 1.25f);
    cfg.GlyphOffset = ImVec2(0.0f, std::round(px * offsetY));
    cfg.GlyphExcludeRanges = not_.v.data();
    ImGui::GetIO().Fonts->AddFontFromFileTTF((std::string(kDir) + file).c_str(), std::round(px * sizeScale), &cfg);
}

// An icon font on its own (no text), baked at the one size it is drawn at.
ImFont* addIcons(const char* file, float px, const ImWchar* ranges) {
    if (!exists(file)) return nullptr;
    const Excluded not_ = allBut(ranges);
    ImFontConfig cfg;
    cfg.OversampleH = 1;
    cfg.OversampleV = 1;
    cfg.PixelSnapH = true;
    cfg.GlyphExcludeRanges = not_.v.data();
    return ImGui::GetIO().Fonts->AddFontFromFileTTF((std::string(kDir) + file).c_str(), px, &cfg);
}

std::map<ImGuiID, float> g_minimised, g_restore; // panel groups shrunk to their titles: dock node -> the height before
std::set<ImGuiID> g_floatedByPerson; // windows a person floated with "Float this panel" (G706 r1: the panel sweep leaves them out)

// A panel's name in that menu: a tab squeezed to its icon (a narrow side bar) gets its name after it (tabTip's).
std::string tabMenuName(const char* windowName, const char* shown);

// The arrow at a panel group's corner (ImGui's own menu only hid its tab bar, which looked like nothing happening:
// Kees 2026-11-27): the group's panels to bring forward, then float or close the one in front.
void panelMenu(ImGuiContext* ctx, ImGuiDockNode* node, ImGuiTabBar* tabBar) {
    IM_UNUSED(ctx);
    // ImGui pins this menu under the group's tab bar every frame, unclamped: on a group at the bottom of the window (a
    // minimised bottom panel) it ran off the screen, only its first row showing and Restore out of reach (G132 proof, 8 Dec).
    // Its pin is turned off after the first (hidden, measuring) frame, so ImGui places it as any popup: at the arrow, kept
    // on the screen, above when there is no room below.
    if (ImGuiWindow* menu = ImGui::GetCurrentWindow()) menu->SetWindowPosAllowFlags &= ~ImGuiCond_Always;
    ImGuiTabItem* front = nullptr;
    for (ImGuiTabItem& tab : tabBar->Tabs) {
        if (tab.Window == nullptr) continue;
        if (tab.ID == tabBar->SelectedTabId) front = &tab;
        ImGui::PushID(int(tab.ID));
        if (ImGui::Selectable(tabMenuName(tab.Window->Name, ImGui::TabBarGetTabName(tabBar, &tab)).c_str(), tab.ID == tabBar->SelectedTabId))
            ImGui::TabBarQueueFocus(tabBar, &tab);
        ImGui::PopID();
    }
    if (!front || !front->Window) return;
    ImGui::Separator();
    // Minimise: the group shrinks to its tab titles, its neighbour above or below taking the room; Restore gives it back.
    const bool stacked = node->ParentNode && node->ParentNode->SplitAxis == ImGuiAxis_Y;
    if (const auto at = g_minimised.find(node->ID); at != g_minimised.end()) {
        if (ImGui::MenuItem("Restore")) {
            g_restore[node->ID] = at->second;
            g_minimised.erase(at);
        }
    } else if (ImGui::MenuItem("Minimise", nullptr, false, stacked)) {
        g_minimised[node->ID] = node->Size.y;
    }
    if (ImGui::MenuItem("Float this panel")) {
        g_floatedByPerson.insert(front->Window->ID);
        ImGui::DockContextQueueUndockWindow(ImGui::GetCurrentContext(), front->Window);
    }
    if (ImGui::MenuItem("Close this panel", nullptr, false, front->Window->HasCloseButton)) ImGui::TabBarCloseTab(tabBar, front);
}

// Before the dock space lays itself out each frame: the minimised groups keep the height of their tab bar.
void keepMinimised(ImGuiContext* ctx, ImGuiContextHook*) {
    for (const auto& [id, height] : g_minimised)
        if (ImGuiDockNode* n = ImGui::DockContextFindNodeByID(ctx, id)) {
            n->Size.y = n->SizeRef.y = ImGui::GetFrameHeight() + ImGui::GetStyle().TabBarBorderSize; // the lock takes Size
            n->WantLockSizeOnce = true;
        }
    for (const auto& [id, height] : g_restore)
        if (ImGuiDockNode* n = ImGui::DockContextFindNodeByID(ctx, id)) {
            n->Size.y = n->SizeRef.y = height;
            n->WantLockSizeOnce = true;
        }
    g_restore.clear();
}

// Every border one pixel at every scale (Kees 19 Dec 16:09 NL: "the borders of all of the windows ... 1 pixel wide"):
// ScaleAllSizes truncates 1 x 2.0 to 2, so at twice the size (a 4K screen) every edge was two pixels. A border that is on
// is 1, one that is off stays 0. tools/ci/check_panel_style.py checks the theme calls this after ScaleAllSizes.
void bordersOnePixel(ImGuiStyle& s) {
    for (float* b : { &s.WindowBorderSize, &s.ChildBorderSize, &s.PopupBorderSize, &s.FrameBorderSize, &s.TabBorderSize })
        *b = *b > 0.0f ? 1.0f : 0.0f;
}

// Writes the theme into ImGui's style, from a fresh style each time so a
// change of theme while the editor runs leaves nothing of the last one.
void applyTheme() {
    const Look& l = look();
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    // Normal and Compact (docs/editor-ui-guidelines.md rule 9): Compact takes
    // a third off the paddings and spacing, as VS Code's and IntelliJ's
    // compact modes do; sizes of things (fonts, icons) stay.
    const bool compact = g_density == Density::Compact;
    // Room to breathe (Kees 2026-11-27: bars, panel headers and separators were too tight; the assistant's pills are the measure).
    s.WindowPadding = compact ? ImVec2(8, 6) : ImVec2(12, 10);
    s.FramePadding = compact ? ImVec2(7, 4) : ImVec2(11, 7);
    s.CellPadding = compact ? ImVec2(5, 3) : ImVec2(8, 5);
    s.ItemSpacing = compact ? ImVec2(7, 5) : ImVec2(10, 8);
    s.ItemInnerSpacing = compact ? ImVec2(5, 4) : ImVec2(8, 5);
    s.IndentSpacing = compact ? 14 : 18;
    // The grab fills its bar (no padding): the bar sits flush on the panel's edge and the rows run up to it (G912 on
    // c53eef97d: a 3 px padding left 2 px of panel between the grab and the border and 3 px between the rows and the grab).
    s.ScrollbarSize = 8;
    s.ScrollbarPadding = 0;
    s.GrabMinSize = 10;
    s.WindowBorderSize = 1;
    s.ChildBorderSize = 1;
    s.PopupBorderSize = 1;
    // Every frame (buttons, fields, combos) has a thin edge: what can be pressed or typed in has a shape of its own and
    // never reads as text beside it (R6, Kees 2026-11-25: "clickables look clickable"; rule book 4).
    s.FrameBorderSize = 1;
    s.TabBorderSize = 0;
    // Tabs shrink only while their name stays readable (icon plus about six letters), then the bar grows scroll arrows and the
    // list button, as Godot's and Unity's docks keep names whole (mouse and keyboard pass 2026-11-29: at 28 every bottom tab read "...").
    s.TabMinWidthShrink = 96.0f;
    s.WindowRounding = 6;
    s.ChildRounding = 4;
    s.FrameRounding = 4;
    s.PopupRounding = 6;
    s.ScrollbarRounding = 6;
    s.GrabRounding = 4;
    s.TabRounding = 4;
    s.TabBarOverlineSize = 2; // the open tab's line on top: orange in the panel you are in, lilac in the others
    s.TreeLinesFlags = ImGuiTreeNodeFlags_DrawLinesToNodes;
    s.TreeLinesSize = 1.0f;
    s.TabBarBorderSize = 2; // the line under a panel's tabs: where the panel's own part starts
    // A tab shows its close cross when the mouse is on it, selected or not
    // (ImGui 1.91.9 made a selected tab's cross always show; a docked group
    // already has one cross at its right end for the tab in front).
    s.TabCloseButtonMinWidthSelected = 0.0f;
    // The big areas are islands with a gap of the window background between
    // them (VS Code's modern UI); the gap is the docking separator, so it is
    // also where a panel's edge is dragged.
    s.DockingSeparatorSize = compact ? 5 : 9;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    s.SeparatorTextBorderSize = 2;
    if (l.square) s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = s.ScrollbarRounding = s.GrabRounding = s.TabRounding = 0;
    if (l.line) s.FrameBorderSize = 1;
    if (l.bevel) s.TabBorderSize = 1;
    s.ScaleAllSizes(g_scale * g_zoom);
    bordersOnePixel(s); // after the scaling: an edge stays one pixel
    s.FontScaleMain = g_zoom; // ImGui 1.92+ fonts are drawn at any size: no atlas rebuild

    const uint32_t night = l.hex[0], tabRow = l.tabRow ? l.tabRow : night, plum = l.hex[1], panel = l.hex[2], violet = l.hex[3], lilac = l.hex[4], orange = l.hex[6], mist = l.hex[7], muted = l.hex[8];
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = rgba(mist);
    c[ImGuiCol_TextDisabled] = rgba(muted);
    // Solid, as the menus below: a floating panel (House kit opens as one) at 97% showed the Inspector's text and the
    // game through it, because the UI blends in linear light (G519, HARD TASKS' G484 film).
    c[ImGuiCol_WindowBg] = rgba(plum, 1.0f);
    c[ImGuiCol_ChildBg] = rgba(plum, 0.0f);
    // Solid (b55 sweep: the log showed through the right-click menus). The UI blends in linear light, where 2% of white
    // text under a dark menu comes out as a readable grey, so a menu's fill is never see-through at all.
    c[ImGuiCol_PopupBg] = rgba(l.popup);
    // R6 (Kees 2026-11-25: "screens look bland"): panel edges and lines that read as edges, not as a faint tint.
    c[ImGuiCol_Border] = l.bevel ? rgba(0x808080) : l.edge ? rgba(l.edge) : rgba(violet, 0.9f);
    c[ImGuiCol_BorderShadow] = l.bevel ? rgba(0xffffff) : rgba(night, 0.0f); // drawn one pixel down and right of the border
    c[ImGuiCol_FrameBg] = rgba(l.frame);
    c[ImGuiCol_FrameBgHovered] = rgba(l.frameHovered);
    c[ImGuiCol_FrameBgActive] = rgba(l.frameActive);
    c[ImGuiCol_TitleBg] = rgba(tabRow);
    c[ImGuiCol_TitleBgActive] = rgba(l.titleActive);
    c[ImGuiCol_TitleBgCollapsed] = rgba(tabRow, 0.8f);
    c[ImGuiCol_MenuBarBg] = rgba(night);
    c[ImGuiCol_ScrollbarBg] = rgba(night, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = rgba(violet, 0.6f);
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(violet);
    c[ImGuiCol_ScrollbarGrabActive] = rgba(lilac);
    c[ImGuiCol_CheckMark] = rgba(orange); // on: the active state's colour
    c[ImGuiCol_SliderGrab] = rgba(orange, 0.85f);
    c[ImGuiCol_SliderGrabActive] = rgba(orange);
    c[ImGuiCol_Button] = rgba(l.button, l.buttonAlpha);
    g_themeButton = c[ImGuiCol_Button];
    c[ImGuiCol_ButtonHovered] = rgba(l.buttonHovered);
    c[ImGuiCol_ButtonActive] = rgba(l.buttonActive);
    // State is orange, structure is violet (Kees 2026-11-25: "purple on purple highlighting is not really doing it ... use
    // shades of the logo's orange to indicate and highlight"; docs/editor-ui-guidelines.md "Orange means state"): a row
    // under the mouse gets the faint shade, the picked row the middle one, a row being pressed the strong one. Violet
    // stays for bands, headers and edges, so a picked row never looks like a header. Orange against violet differs in
    // lightness and on the blue-yellow axis, which the common colour-blindnesses keep, so the fill says it by itself
    // (Kees 2026-11-27: no bar down the picked row's edge).
    c[ImGuiCol_Header] = rgba(orange, 0.34f);
    c[ImGuiCol_HeaderHovered] = rgba(orange, 0.16f);
    c[ImGuiCol_HeaderActive] = rgba(orange, 0.50f);
    c[ImGuiCol_Separator] = rgba(violet, 0.85f);
    // Tree views' guide lines (every gui::treeNode, ImGui's own tree lines): white as the text, as the Scene and Project
    // trees draw theirs (Kees 2026-11-29: "everything that's a tree view should have ... the lines").
    c[ImGuiCol_TreeLines] = rgba(mist, 0.55f);
    c[ImGuiCol_SeparatorHovered] = rgba(lilac, 0.7f);
    c[ImGuiCol_SeparatorActive] = rgba(lilac);
    c[ImGuiCol_ResizeGrip] = rgba(violet, 0.35f);
    c[ImGuiCol_ResizeGripHovered] = rgba(lilac, 0.7f);
    c[ImGuiCol_ResizeGripActive] = rgba(lilac);
    c[ImGuiCol_Tab] = rgba(tabRow);
    c[ImGuiCol_TabHovered] = rgba(violet);
    // The tab in front is lit (a violet wash on the panel colour, a bright line on top); the others stay dark, also in a
    // panel that does not have the focus, so which tab is open reads in every panel.
    // Kees 2026-12-06: the tab in front has the panel's own colour, so it reads as part of its panel (the line on top stays).
    c[ImGuiCol_TabSelected] = c[ImGuiCol_WindowBg];
    // The panel you are in has the orange edge (panelEdges), and its open tab keeps the same lit look as in the other
    // panels with a thin orange line on top (Kees 2026-11-29: "keep the aesthetic of which is the active tab ... one
    // line of pixels right above that tab could be orange"; the 3 pixel line of before stuck out above the edge).
    // Kees 2026-11-29 (later): orange on top, the lilac line under it. Where the panel's edge is orange round the panel you
    // are in, the tab's own line stays lilac below it, so the two never read as swapped (an orange tab line under a
    // purple edge when the edge and ImGui disagreed on the focus, the Scene view). A look whose edges are all one colour
    // (Khymera Light) keeps the focus colour on the tab line, the only place it shows.
    c[ImGuiCol_TabSelectedOverline] = l.edge ? rgba(orange) : rgba(lilac);
    c[ImGuiCol_TabDimmed] = rgba(tabRow);
    c[ImGuiCol_TabDimmedSelected] = c[ImGuiCol_WindowBg];
    c[ImGuiCol_TabDimmedSelectedOverline] = rgba(lilac);
    c[ImGuiCol_DockingPreview] = rgba(lilac, 0.45f);
    c[ImGuiCol_DockingEmptyBg] = rgba(night, 0.0f);
    c[ImGuiCol_PlotLines] = rgba(lilac);
    c[ImGuiCol_PlotLinesHovered] = rgba(orange);
    c[ImGuiCol_PlotHistogram] = rgba(lilac, 0.85f);
    c[ImGuiCol_PlotHistogramHovered] = rgba(orange);
    c[ImGuiCol_TableHeaderBg] = mixed(panel, violet, 0.35f); // a table's column names sit on a band of their own
    c[ImGuiCol_TableBorderStrong] = rgba(violet, 0.6f);
    c[ImGuiCol_TableBorderLight] = rgba(violet, 0.3f);
    c[ImGuiCol_TableRowBg] = rgba(night, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = rgba(mist, l.rowAlt);
    c[ImGuiCol_TextLink] = rgba(lilac);
    c[ImGuiCol_TextSelectedBg] = rgba(orange, 0.40f);
    c[ImGuiCol_DragDropTarget] = rgba(orange);
    c[ImGuiCol_NavCursor] = rgba(orange); // the keyboard focus
    c[ImGuiCol_NavWindowingHighlight] = rgba(lilac, 0.7f);
    c[ImGuiCol_NavWindowingDimBg] = rgba(night, 0.5f);
    c[ImGuiCol_ModalWindowDimBg] = rgba(night, 0.6f);
    // ImGui's Vulkan backend writes these unconverted into an sRGB
    // swapchain, which encodes them a second time (see DebugUi.cpp).
    if (g_linear)
        for (ImVec4& v : s.Colors) v = ImVec4(toLinear(v.x), toLinear(v.y), toLinear(v.z), v.w);
}

// Draws an icon and a label over the item just submitted (an empty-labelled
// button, selectable or tree node), starting `x` from its left edge.
void overlay(Icon ic, const char* label, float x, ImU32 textColour) {
    const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
    ImFont* f = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    const char* end = ImGui::FindRenderedTextEnd(label);
    // A label of two lines (the launcher's long folder names) is centred as a whole, its icon beside the first line.
    const float textH = end != label ? std::max(fs, ImGui::CalcTextSize(label, end).y) : fs;
    const float y = std::round((mn.y + mx.y - textH) * 0.5f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float at = mn.x + x;
    if (ic.code) {
        const Utf8 g = utf8(ic);
        dl->AddText(f, fs, ImVec2(at, y), iconTint(), g.s);
        at += f->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x + ImGui::GetStyle().ItemInnerSpacing.x;
    }
    if (end != label) dl->AddText(f, fs, ImVec2(at, y), textColour, label, end);
    uiprobe::noteName(label);
}

ImVec2 contentSize(Icon ic, const char* label) {
    const float fs = ImGui::GetFontSize();
    float w = 0.0f;
    if (ic.code) {
        const Utf8 g = utf8(ic);
        w += ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x;
    }
    const char* end = ImGui::FindRenderedTextEnd(label);
    if (end != label) w += (ic.code ? ImGui::GetStyle().ItemInnerSpacing.x : 0.0f) + ImGui::CalcTextSize(label, end).x;
    return ImVec2(w, fs);
}

} // namespace

void setTextFace(TextFace face) { g_face = face; }
float barIconSize() { return std::round(g_barIconPx * g_zoom); }
TextFace textFace() { return g_face; }

void setTheme(Theme t) {
    g_theme = t < Theme::Count ? t : Theme::Khymera;
    if (!(g_scale > 0.0f && ImGui::GetCurrentContext())) return;
    applyTheme();
    // Picked mid-frame (the Settings page's list): every colour and size pushed so far would be popped back to the old
    // theme's, and the panels drawn before stayed dark with dark text on them (b56 sweep, Standard Light and Classic).
    // What the pops put back is the new theme's.
    ImGuiContext& g = *ImGui::GetCurrentContext();
    ImGuiStyle& style = ImGui::GetStyle();
    for (ImGuiColorMod& m : g.ColorStack) m.BackupValue = style.Colors[m.Col];
    for (ImGuiStyleMod& m : g.StyleVarStack) {
        const ImGuiStyleVarInfo* info = ImGui::GetStyleVarInfo(m.VarIdx);
        const float* now = static_cast<const float*>(info->GetVarPtr(&style));
        if (info->DataType != ImGuiDataType_Float) continue; // ImGui's style sizes are all floats
        m.BackupFloat[0] = now[0];
        if (info->Count > 1) m.BackupFloat[1] = now[1];
    }
}
Theme theme() { return g_theme; }
const char* themeName(Theme t) { return kLooks[size_t(t < Theme::Count ? t : Theme::Khymera)].name; }
const char* themeId(Theme t) { return kLooks[size_t(t < Theme::Count ? t : Theme::Khymera)].id; }
Theme themeFromId(std::string_view id) {
    for (size_t k = 0; k < kLooks.size(); ++k)
        if (id == kLooks[k].id) return Theme(k);
    if (id == "retro") return Theme::Classic; // its name before 2026-11-29
    return Theme::Khymera;
}
uint32_t themeHex(Theme t, Colour c) { return kLooks[size_t(t)].hex[size_t(c)]; }

void setup(float scale, bool linear) {
    g_linear = linear;
    g_scale = scale;
    g_fonts.fill(nullptr);
    ImGui::GetCurrentContext()->DockNodeWindowMenuHandler = &panelMenu;
    ImGuiContextHook hook;
    hook.Type = ImGuiContextHookType_NewFramePost;
    hook.Callback = &keepMinimised;
    ImGui::AddContextHook(ImGui::GetCurrentContext(), &hook);
    const float px = std::round(17.0f * scale);
    // The text face first; Noto Sans merged after fills what it lacks
    // (ImGui keeps the first font's glyph for a code point).
    const char* textFile = g_face == TextFace::Inter ? "Inter-Regular.ttf" : g_face == TextFace::FiraCode ? "FiraCode-Regular.ttf" : "NotoSans-Regular.ttf";
    const char* headFile = g_face == TextFace::Inter ? "Inter-SemiBold.ttf" : g_face == TextFace::FiraCode ? "FiraCode-Regular.ttf" : "NotoSans-Bold.ttf";
    if (!exists(textFile)) textFile = "NotoSans-Regular.ttf";
    if (!exists(headFile)) headFile = "NotoSans-Bold.ttf";
    const float textPx = g_face == TextFace::FiraCode ? std::round(px * 0.95f) : px;
    auto make = [&](Font which, const char* file, float size, const char* iconFile, const ImWchar* iconRanges, float iconScale, float offsetY) {
        ImFont* f = addText(file, size, kTextRanges);
        if (f && std::string(file).rfind("NotoSans", 0) != 0) mergeText("NotoSans-Regular.ttf", size);
        if (f && iconFile) mergeIcons(iconFile, size, iconRanges, iconScale, offsetY);
        g_fonts[size_t(which)] = f;
    };
    // Tabler draws each icon in a 24-unit box on a 1000-unit em whose line (ascent 900, descent 100) ImGui sizes the
    // font by: at the text size the icon fills the text's height, as an icon next to a word should.
    constexpr float kTabler = 1.1f;
    constexpr float kTablerY = 0.06f;
    // The first font added is ImGui's default.
    make(Font::Ui, textFile, textPx, "tabler-icons.ttf", kTablerRanges, kTabler, kTablerY);
    make(Font::Filled, textFile, textPx, "tabler-icons-filled.ttf", kTablerRanges, kTabler, kTablerY);
    make(Font::Material, textFile, textPx, "MaterialIcons-Regular.ttf", kPuaRanges, 1.15f, 0.12f);
    make(Font::Nerd, textFile, textPx, "SymbolsNerdFontMono-Regular.ttf", kNerdRanges, 1.0f, 0.0f);
    make(Font::Heading, headFile, std::round(px * 1.2f), "tabler-icons.ttf", kTablerRanges, kTabler, kTablerY);
    make(Font::Code, "FiraCode-Regular.ttf", std::round(px * 0.95f), "tabler-icons.ttf", kTablerRanges, kTabler, kTablerY);
    // The activity bar's icons, alone at the one size they are drawn at (22 px times the UI scale), so they stay sharp.
    g_barIconPx = std::round(22.0f * scale);
    if (g_fonts[size_t(Font::Ui)]) g_fonts[size_t(Font::Bar)] = addIcons("tabler-icons.ttf", g_barIconPx, kTablerRanges);
    static constexpr ImWchar kAscii[] = { 0x0020, 0x007E, 0 };
    g_fonts[size_t(Font::Big)] = addText("NotoSans-Bold.ttf", std::round(px * 2.6f), kAscii);
    if (!g_fonts[size_t(Font::Ui)]) {
        ImFontConfig fallback;
        fallback.SizePixels = std::round(13.0f * scale);
        ImGui::GetIO().Fonts->AddFontDefault(&fallback);
    }
    applyTheme();
}

gui::Font* font(Font f) {
    ImFont* got = g_fonts[size_t(f)];
    return gui::khyFont(got ? got : ImGui::GetFont());
}

void pushFont(gui::Font* font) {
    ImFont* f = gui::imFont(font);
    ImGui::PushFont(f, f ? f->LegacySize : 0.0f);
}

float contentRight() { return ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x; }

void line(gui::DrawList list, const glm::vec2& a, const glm::vec2& b, uint32_t colour, float thickness) {
    auto* dl = static_cast<ImDrawList*>(list.impl());
    // Exactly equal on purpose: call sites pass the same expression twice for an axis-aligned line.
    if (a.x == b.x) dl->AddLineV(a.x, std::min(a.y, b.y), std::max(a.y, b.y), colour, thickness, ImDrawFlags_StrokeCenterBiased);
    else if (a.y == b.y) dl->AddLineH(std::min(a.x, b.x), std::max(a.x, b.x), a.y, colour, thickness, ImDrawFlags_StrokeCenterBiased);
    else dl->AddLine(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x + 0.5f, b.y + 0.5f), colour, thickness);
}

uint32_t treeLineColour() { return colour(Colour::Mist, 0.55f); }

void treeGuide(gui::DrawList dl, const gui::edges::TreeRow& row, float left, float indent, float top, float bottom, float midY, float endX) {
    if (row.depth <= 0) return; // a top row stems from nothing drawn
    const uint32_t c = treeLineColour();
    const float y0 = std::round(top), y1 = std::round(bottom), mid = std::round(midY);
    for (size_t d = 0; d < row.through.size(); ++d)
        if (row.through[d]) {
            const float x = std::round(left + float(d) * indent);
            line(dl, glm::vec2(x, y0), glm::vec2(x, y1), c);
        }
    const float own = std::round(left + float(row.depth - 1) * indent);
    line(dl, glm::vec2(own, y0), glm::vec2(own, row.last ? mid : y1), c);
    const float end = std::round(endX);
    if (end > own + 1.0f) line(dl, glm::vec2(own, mid), glm::vec2(end, mid), c);
}

gui::Font* fontFor(IconSet set) {
    switch (set) {
    case IconSet::Tabler: return font(Font::Ui);
    case IconSet::TablerFilled: return font(Font::Filled);
    case IconSet::Material: return font(Font::Material);
    case IconSet::Nerd: return font(Font::Nerd);
    }
    return font(Font::Ui);
}

// A theme's own hex (not a token) as colour() gives a token: for the swapchain in use.
static uint32_t hexColour(uint32_t hex, float alpha = 1.0f) {
    ImVec4 v = rgba(hex, alpha);
    if (g_linear) v = ImVec4(toLinear(v.x), toLinear(v.y), toLinear(v.z), v.w);
    return ImGui::ColorConvertFloat4ToU32(v);
}

uint32_t colour(Colour c, float alpha) {
    ImVec4 v = rgba(look().hex[size_t(c)], alpha);
    if (g_linear) v = ImVec4(toLinear(v.x), toLinear(v.y), toLinear(v.z), v.w);
    return ImGui::ColorConvertFloat4ToU32(v);
}

uint32_t srgb(float r, float g, float b, float alpha) {
    ImVec4 v(std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f), std::clamp(b, 0.0f, 1.0f), std::clamp(alpha, 0.0f, 1.0f));
    if (g_linear) v = ImVec4(toLinear(v.x), toLinear(v.y), toLinear(v.z), v.w);
    return ImGui::ColorConvertFloat4ToU32(v);
}

Utf8 utf8(Icon icon) {
    Utf8 out{};
    const uint32_t c = icon.code;
    if (c == 0) return out;
    if (c < 0x80) {
        out.s[0] = char(c);
    } else if (c < 0x800) {
        out.s[0] = char(0xC0 | (c >> 6));
        out.s[1] = char(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out.s[0] = char(0xE0 | (c >> 12));
        out.s[1] = char(0x80 | ((c >> 6) & 0x3F));
        out.s[2] = char(0x80 | (c & 0x3F));
    } else {
        out.s[0] = char(0xF0 | (c >> 18));
        out.s[1] = char(0x80 | ((c >> 12) & 0x3F));
        out.s[2] = char(0x80 | ((c >> 6) & 0x3F));
        out.s[3] = char(0x80 | (c & 0x3F));
    }
    return out;
}

Icon filled(Icon ic) {
    if (ic.set != IconSet::Tabler) return ic;
    const auto* end = std::end(icons::kTablerFilledTwins);
    const auto* at = std::lower_bound(std::begin(icons::kTablerFilledTwins), end, ic.code,
                                      [](const std::pair<uint32_t, uint32_t>& twin, uint32_t code) { return twin.first < code; });
    return at != end && at->first == ic.code ? Icon{ IconSet::TablerFilled, at->second } : ic;
}

std::string title(Icon ic, const char* name) {
    IM_ASSERT(ic.set == IconSet::Tabler && "window titles use the default font: Tabler outline icons only");
    return std::string(utf8(ic).s) + "  " + name + "###" + name;
}

std::string titleIcon(const char* windowName) {
    if (!windowName || static_cast<unsigned char>(windowName[0]) < 0x80) return {};
    // Up to the first space or the id, whichever comes first: an icon-only tab's title has no space before "###"
    // (the row39 recheck on a5bb6ba30 saw "###Rigi..." in the Rigid bodies tab's tooltip).
    const std::string_view name(windowName);
    return std::string(name.substr(0, std::min(name.find(' '), name.find("###"))));
}

void pushIconTint(uint32_t tint) { g_iconTints.push_back(tint); }
void forceIconColour(uint32_t colour) { g_forcedIcon = colour; }
void pushFlatButtons() {
    ImGui::PushStyleColor(ImGuiCol_Button, 0u);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour(Colour::Orange, 0.18f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, colour(Colour::Orange, 0.32f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    g_flatButtons = true;
}
bool pointerOnEmptyBar() { return ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive(); }
void popFlatButtons() {
    g_flatButtons = false;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
}
// SetCursorPosY alone does nothing inside a menu bar: its items take the line's top (IsSameLine), so the line starts anew.
void startLineAt(float y) {
    ImGui::SetCursorPosY(y);
    ImGui::GetCurrentWindow()->DC.IsSameLine = false;
}
void popIconTint() {
    IM_ASSERT(!g_iconTints.empty() && "popIconTint without pushIconTint");
    if (!g_iconTints.empty()) g_iconTints.pop_back();
}

void iconExact(Icon ic, uint32_t colour) {
    pushFont(fontFor(ic.set));
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::TextUnformatted(utf8(ic).s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void iconSized(Icon ic, uint32_t tint, float size, bool exact) {
    ImFont* f = gui::imFont(fontFor(ic.set));
    const Utf8 g = utf8(ic);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(size, size));
    const ImVec2 sz = f->CalcTextSizeA(size, FLT_MAX, 0.0f, g.s);
    const uint32_t c = exact ? tint : tint ? ImGui::GetColorU32(ImGui::ColorConvertU32ToFloat4(iconColour(tint))) : iconTint();
    ImGui::GetWindowDrawList()->AddText(f, size, ImVec2(std::round(at.x + (size - sz.x) * 0.5f), std::round(at.y + (size - sz.y) * 0.5f)), c, g.s);
}

void icon(Icon ic, uint32_t tint) {
    pushFont(fontFor(ic.set));
    ImGui::PushStyleColor(ImGuiCol_Text, tint ? ImGui::GetColorU32(ImGui::ColorConvertU32ToFloat4(iconColour(tint))) : iconTint());
    ImGui::TextUnformatted(utf8(ic).s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

namespace {
int g_quietTips = 0; // > 0: the widget's own tip is left out (an explain() follows it)
const char* g_tipLabel = nullptr; // the visible name of the control tip() is called for (button, menu row...), for ui::point
// scroll: the window drawing it is scrolled to show it (false for a panel or its tab, which no window scrolls to).
void pointHere(const char* label, const char* tipText, ImVec2 min, ImVec2 max, bool scroll = true);
bool revealHere(const char* name, ImVec2 min, ImVec2 max);
} // namespace

namespace {
int g_colourNotation = 0;
constexpr const char* kNotationName[] = { "0-1", "0-255", "hex" };
constexpr const char* kNotationTip[] = {
    "The colour's numbers run from 0 to 1 (what Lua and the shaders take). Click to read them as 0-255.",
    "The colour's numbers run from 0 to 255 (what paint programs show). Click to read them as a hex code.",
    "The colour as a hex code (what web pages use). Click to read the numbers from 0 to 1.",
};
int notationFlags() {
    namespace F = gui::ColorEditFlags;
    switch (g_colourNotation) {
    case 1: return F::Uint8 | F::DisplayRGB;
    case 2: return F::DisplayHex;
    default: return F::Float | F::DisplayRGB;
    }
}

// G601 (PC 1100 px: the Inspector's Tint read "1.0(" in three cut boxes): when the item's width can't show each number
// whole, the colour reads as one hex box; when even that doesn't fit, the swatch alone (click it for the picker; its
// tooltip has the numbers). The chosen notation comes back once the column is wide enough.
int fitColourFlags(int flags, int channels) {
    namespace F = gui::ColorEditFlags;
    if (flags & (F::NoInputs | F::DisplayHex | F::DisplayHSV)) return flags;
    const ImGuiStyle& st = ImGui::GetStyle();
    const float boxes = ImGui::CalcItemWidth() - ImGui::GetFrameHeight() - st.ItemInnerSpacing.x; // the swatch takes the rest
    const float perBox = (boxes - st.ItemInnerSpacing.x * float(channels - 1)) / float(channels);
    const float wantBox = ImGui::CalcTextSize((flags & F::Uint8) ? "255" : "0.00").x + st.FramePadding.x * 2.0f;
    if (perBox >= wantBox) return flags;
    flags &= ~F::DisplayRGB;
    const float wantHex = ImGui::CalcTextSize(channels == 4 ? "#FFFFFFFF" : "#FFFFFF").x + st.FramePadding.x * 2.0f;
    return boxes >= wantHex ? (flags | F::DisplayHex) : (flags | F::NoInputs);
}

} // namespace

void colourChip(bool alpha) {
    gui::sameLine();
    if (gui::smallButton((std::string(kNotationName[g_colourNotation]) + "##notation").c_str())) g_colourNotation = (g_colourNotation + 1) % 3;
    tip((std::string(kNotationTip[g_colourNotation]) + (alpha ? " This colour has an alpha (how see-through it is)." : " This colour has no alpha.")).c_str());
}

int colourNotation() { return g_colourNotation; }
void setColourNotation(int mode) { g_colourNotation = std::clamp(mode, 0, 2); }

namespace {
constexpr const char* kColourFieldTip = "The colour: type it, or click the swatch for the colour picker.";
}

bool colourEdit3(const char* id, float* rgb, int extraFlags) {
    gui::pushId(id);
    const bool changed = gui::colorEdit3("##field", rgb, fitColourFlags(notationFlags() | gui::ColorEditFlags::NoAlpha | gui::ColorEditFlags::NoOptions | extraFlags, 3));
    tip(kColourFieldTip);
    colourChip(false);
    gui::popId();
    return changed;
}

bool colourEdit4(const char* id, float* rgba, int extraFlags) {
    gui::pushId(id);
    const bool changed = gui::colorEdit4("##field", rgba, fitColourFlags(notationFlags() | gui::ColorEditFlags::AlphaBar | gui::ColorEditFlags::AlphaPreviewHalf | gui::ColorEditFlags::NoOptions | extraFlags, 4));
    tip(kColourFieldTip);
    colourChip(true);
    gui::popId();
    return changed;
}

namespace {
ImGuiID g_iconItem = 0; // the last control drawn with an icon, and the icon: its tooltip starts with it
Icon g_itemIcon;

// "Save (Ctrl+S)" -> "Save", "Ctrl+S". Only a key in brackets at the very end counts.
std::string takeShortcut(std::string& text) {
    std::string t = text;
    while (!t.empty() && (t.back() == '.' || t.back() == ' ')) t.pop_back();
    if (t.empty() || t.back() != ')') return {};
    const size_t open = t.rfind(" (");
    if (open == std::string::npos) return {};
    std::string key = t.substr(open + 2, t.size() - open - 3);
    const bool function = key.size() >= 2 && key.size() <= 3 && key[0] == 'F' && std::isdigit(static_cast<unsigned char>(key[1]));
    bool named = false;
    for (const char* k : { "Space", "Enter", "Esc", "Home", "End", "Delete", "Del", "Tab" }) named = named || key == k;
    const bool chord = key.find(' ') == std::string::npos && (key.rfind("Ctrl+", 0) == 0 || key.rfind("Shift+", 0) == 0 || key.rfind("Alt+", 0) == 0);
    if (!function && !named && !chord) return {};
    text = t.substr(0, open);
    return key;
}

// A one-line tooltip's own name, when it starts with one: "Play: the paused game runs again", "Stop this answer.",
// "New conversation. ..." give a name and the rest; a long sentence stays whole.
void splitTip(std::string& name, std::string& text) {
    constexpr size_t kName = 38;
    if (const size_t line = text.find('\n'); line <= kName) { // "Name\nwhat it does"
        name = text.substr(0, line);
        text.erase(0, text.find_first_not_of('\n', line));
        return;
    }
    const size_t colon = text.find(": "), stop = text.find(". ");
    if (colon <= kName && (stop == std::string::npos || colon < stop)) {
        name = text.substr(0, colon);
        text.erase(0, colon + 2);
    } else if (stop <= kName) {
        name = text.substr(0, stop);
        text.erase(0, stop + 2);
    } else if (text.size() <= kName && stop == std::string::npos) {
        name = text;
        text.clear();
        while (!name.empty() && name.back() == '.') name.pop_back();
    }
    if (!name.empty() && !text.empty()) text[0] = char(std::toupper(static_cast<unsigned char>(text[0])));
}

// Every editor tooltip (Kees 2026-11-27: "start with the icon and then the name and then below the explanation, and give
// it breathing room"): the icon in a chip, the name with its key beside it, and what it does under them.
void drawTip(ImFont* iconFont, const char* glyph, std::string_view name, std::string_view text, std::string_view shortcut) {
    const float width = gui::tooltipTextWidth(ImGui::GetFontSize() * 24.0f); // kept over its own panel (G618)
    if (!gui::beginTooltip()) return;
    const float fs = ImGui::GetFontSize();
    const float left = ImGui::GetCursorPosX(), wrap = left + width;
    // Its own spacing: a caller with a tight layout (the activity bar) doesn't squeeze its tooltip.
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(fs * 0.5f), std::round(fs * 0.45f)));
    const bool chip = glyph && *glyph;
    float side = 0.0f;
    if (chip) {
        side = std::round(fs * 2.1f);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(at, ImVec2(at.x + side, at.y + side), colour(Colour::Violet, 0.6f), ImGui::GetStyle().FrameRounding > 0.0f ? fs * 0.5f : 0.0f);
        ImFont* f = iconFont ? iconFont : ImGui::GetFont();
        const float size = std::round(fs * 1.2f);
        const ImVec2 sz = f->CalcTextSizeA(size, FLT_MAX, 0.0f, glyph);
        dl->AddText(f, size, ImVec2(at.x + std::round((side - sz.x) * 0.5f), at.y + std::round((side - sz.y) * 0.5f)), colour(Colour::Orange), glyph);
        ImGui::Dummy(ImVec2(side, side));
        ImGui::SameLine(0.0f, fs * 0.7f);
    }
    const bool group = chip || !name.empty();
    if (group) ImGui::BeginGroup();
    if (!name.empty()) {
        pushFont(font(Font::Heading));
        if (chip) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(0.0f, std::round((side - ImGui::GetFontSize()) * 0.5f)));
        ImGui::PushTextWrapPos(wrap);
        ImGui::TextUnformatted(name.data(), name.data() + name.size());
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        if (!shortcut.empty()) {
            // The key as a key: a small outlined cap after the name.
            ImGui::SameLine(0.0f, fs * 0.8f);
            const ImVec2 sz = ImGui::CalcTextSize(shortcut.data(), shortcut.data() + shortcut.size());
            const ImVec2 pad(fs * 0.4f, fs * 0.12f);
            if (chip) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(0.0f, std::round((side - sz.y) * 0.5f - pad.y)));
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRect(at, ImVec2(at.x + sz.x + pad.x * 2.0f, at.y + sz.y + pad.y * 2.0f), colour(Colour::Lilac, 0.8f), ImGui::GetStyle().FrameRounding);
            dl->AddText(ImVec2(at.x + pad.x, at.y + pad.y), colour(Colour::Lilac), shortcut.data(), shortcut.data() + shortcut.size());
            ImGui::Dummy(ImVec2(sz.x + pad.x * 2.0f, sz.y + pad.y * 2.0f));
        }
    }
    // With no name, the words themselves stand beside the icon.
    const bool beside = name.empty() && chip;
    if (group && !beside) ImGui::EndGroup();
    if (!text.empty()) {
        if (beside) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(fs * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, colour(Colour::Mist, name.empty() ? 1.0f : 0.82f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, fs * 0.3f));
        ImGui::PushTextWrapPos(wrap);
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    if (group && beside) ImGui::EndGroup();
    ImGui::PopStyleVar();
    gui::endTooltip();
}

// The tooltip of the last item: with its icon when it was drawn with one, named by `label` or by its own first words.
void drawItemTip(const char* label, const char* text) {
    const bool icon = g_iconItem != 0 && ImGui::GetItemID() == g_iconItem && g_itemIcon.code != 0;
    std::string name, rest = text;
    if (label && *label) name.assign(label, ImGui::FindRenderedTextEnd(label));
    const std::string key = takeShortcut(rest);
    if (!name.empty()) { // a button that shows its name: the words don't say it twice
        if (rest == name || rest == name + ".") rest.clear();
        else if (rest.rfind(name + ": ", 0) == 0 || rest.rfind(name + ". ", 0) == 0) {
            rest.erase(0, name.size() + 2);
            if (!rest.empty()) rest[0] = char(std::toupper(static_cast<unsigned char>(rest[0])));
        }
    } else if (icon) {
        splitTip(name, rest);
    }
    std::string nameKey = takeShortcut(name);
    Utf8 g{};
    ImFont* f = nullptr;
    if (icon) { g = utf8(g_itemIcon); f = gui::imFont(fontFor(g_itemIcon.set)); }
    drawTip(f, icon ? g.s : nullptr, name, rest, key.empty() ? nameKey : key);
}
} // namespace

void tipIcon(Icon ic) {
    g_iconItem = ImGui::GetItemID();
    g_itemIcon = ic;
}

void tip(const char* text) {
    IM_ASSERT(text && *text && "every editor control says what it does");
    if (text && *text) tipaudit::noteTip(), uiprobe::noteTip(text);
    pointHere(g_tipLabel, text, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (g_tipLabel && *g_tipLabel) revealHere(g_tipLabel, ImGui::GetItemRectMin(), ImGui::GetItemRectMax()); // buttons and menu rows pulse too (ui::pulse)
    const char* label = g_tipLabel;
    g_tipLabel = nullptr;
    if (g_quietTips > 0) return;
    // AllowWhenDisabled: a greyed control still says why it is greyed (U3 G93).
    if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) drawItemTip(label, text); // wraps (rule 7)
}

void itemTip(const char* fmt, ...) {
    tipaudit::noteTip();
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) return;
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    drawItemTip(nullptr, buf);
}

void hasTip() { tipaudit::noteTip(); }

namespace {
// ui::reveal's target: the name, when it was asked for, and when a panel first drew it (0: not yet).
struct Reveal {
    std::string name;
    double asked = 0.0, found = 0.0;
    double seconds = 3.5; // how long it shows once found
    bool pulsing = false; // ui::pulse: it beats instead of a steady outline
} g_reveal;

bool sameName(const char* a, const std::string& b) {
    const char* end = ImGui::FindRenderedTextEnd(a);
    const size_t n = size_t(end - a);
    if (n != b.size()) return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

// Called by the named parts: when `name` is the one asked for, the item (min..max) scrolls into view the first time
// and is outlined while the reveal lasts. True when it matched (a section then opens).
bool revealHere(const char* name, ImVec2 min, ImVec2 max) {
    if (g_reveal.name.empty() || !name) return false;
    const double now = ImGui::GetTime();
    if (g_reveal.found == 0.0 && now - g_reveal.asked > 5.0) {
        g_reveal.name.clear();
        return false;
    }
    if (g_reveal.found != 0.0 && now - g_reveal.found > g_reveal.seconds) {
        g_reveal.name.clear();
        return false;
    }
    if (!sameName(name, g_reveal.name)) return false;
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (g_reveal.found == 0.0) {
        g_reveal.found = now;
        ImGui::ScrollToRect(w, ImRect(min, max), ImGuiScrollFlags_KeepVisibleCenterY);
        ImGui::FocusWindow(w->RootWindow);
    }
    const float pad = ImGui::GetFontSize() * 0.2f;
    // Fades out over the last second, so it is noticed and then gets out of the way.
    float a = float(std::clamp(g_reveal.seconds - (now - g_reveal.found), 0.0, 1.0));
    if (g_reveal.pulsing) { // three beats a second, a soft glow behind the outline
        const float beat = 0.5f + 0.5f * float(std::sin((now - g_reveal.found) * 6.2831853 * 1.5));
        const float grow = pad * (1.0f + 2.0f * beat);
        w->DrawList->AddRectFilled(ImVec2(min.x - grow, min.y - grow), ImVec2(max.x + grow, max.y + grow), colour(Colour::Neon, a * 0.18f * beat), grow * 2.0f);
        a *= 0.45f + 0.55f * beat;
    }
    w->DrawList->AddRect(ImVec2(min.x - pad, min.y - pad), ImVec2(max.x + pad, max.y + pad), colour(Colour::Orange, a), pad * 2.0f,
                         std::max(2.0f, pad));
    return true;
}
} // namespace

void revealItem(const char* name) { revealHere(name, ImGui::GetItemRectMin(), ImGui::GetItemRectMax()); }

void pointable(const char* name, const glm::vec2& min, const glm::vec2& max) {
    if (name && *name) pointHere(name, nullptr, ImVec2(min.x, min.y), ImVec2(max.x, max.y));
}



// ---------------------------------------------------------------- the assistant's pointer (ui::point)
namespace {
struct Pointer {
    std::string want, note;  // lower case; the bubble's words
    double asked = 0.0, shownAt = 0.0;
    PointState state = PointState::None;
    // This frame's best match so far, and the one drawn (last frame's best).
    int bestScore = 0, shownScore = 0;
    ImRect best, shown;
    ImGuiWindow* bestWindow = nullptr;
    std::string bestName, shownName;
    int frame = -1;
    ImGuiID hook = 0;
    std::vector<std::string> names, lastNames; // what was drawn this frame / last frame (ui::controlsOnScreen)
    bool scrolled = false;
} g_point;

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// How well a control fits what the pointer wants: its visible name first, then its tooltip.
int pointScore(std::string_view label, std::string_view tipText) {
    const std::string& t = g_point.want;
    if (!label.empty()) {
        const std::string l = lower(label);
        if (l == t) return 1000;
        if (l.find(t) != std::string::npos) return 800 - int(std::min<size_t>(l.size() - t.size(), 200));
    }
    if (!tipText.empty()) {
        const std::string l = lower(tipText);
        if (l.rfind(t, 0) == 0) return 500 - int(std::min<size_t>(l.size() - t.size(), 200)) / 4;
        if (l.find(t) != std::string::npos) return 300;
    }
    return 0;
}

void drawPointer(ImGuiContext* ctx, ImGuiContextHook*);

// Every named control comes by here with its rect: the best fit of the frame is the one pointed at.
void pointHere(const char* label, const char* tipText, ImVec2 min, ImVec2 max, bool scroll) {
    if (g_point.state == PointState::None && !ImGui::GetCurrentContext()) return;
    const char* labelEnd = label ? ImGui::FindRenderedTextEnd(label) : nullptr;
    const std::string_view l = label ? std::string_view(label, size_t(labelEnd - label)) : std::string_view();
    if (!l.empty() && g_point.names.size() < 600) g_point.names.emplace_back(l);
    else if (l.empty() && tipText && *tipText && g_point.names.size() < 600) {
        const std::string_view t(tipText);
        g_point.names.emplace_back(t.substr(0, std::min(t.find_first_of(".:("), size_t(60))));
    }
    if (g_point.state != PointState::Waiting && g_point.state != PointState::Shown) return;
    if (max.x - min.x < 1.0f || max.y - min.y < 1.0f) return;
    const int score = pointScore(l, tipText ? std::string_view(tipText) : std::string_view());
    if (score <= g_point.bestScore) return;
    g_point.bestScore = score;
    g_point.best = ImRect(min, max);
    g_point.bestWindow = scroll ? ImGui::GetCurrentWindow() : nullptr;
    g_point.bestName = std::string(l.empty() && tipText ? std::string_view(tipText).substr(0, 60) : l);
}

void drawPointer(ImGuiContext* ctx, ImGuiContextHook*) {
    Pointer& p = g_point;
    const double now = ImGui::GetTime();
    // The frame is over: what it drew is what is on screen now.
    p.lastNames.swap(p.names);
    p.names.clear();
    const int best = p.bestScore;
    const ImRect rect = p.best;
    ImGuiWindow* window = p.bestWindow;
    p.bestScore = 0;
    p.bestWindow = nullptr;
    if (p.state != PointState::Waiting && p.state != PointState::Shown) return;
    if (best > 0) {
        if (p.state == PointState::Waiting) {
            p.state = PointState::Shown;
            p.shownAt = now;
        }
        p.shown = rect;
        p.shownScore = best;
        p.shownName = p.bestName;
        if (!p.scrolled && window) { // once: into view, its window on top
            ImGui::ScrollToRect(window, rect, ImGuiScrollFlags_KeepVisibleCenterY);
            p.scrolled = true;
        }
    } else if (p.state == PointState::Waiting) {
        if (now - p.asked > 5.0) p.state = PointState::NotFound; // no panel drew it: the panel is closed
        return;
    } else if (now - p.shownAt > 1.0 && best == 0) {
        // Shown before, gone now (its panel closed, scrolled away): wait for it to come back.
        return;
    }
    // Done when the person clicks it (or the bubble), presses Escape, or after two minutes.
    const ImGuiIO& io = ctx->IO;
    ImVec2 bubbleMin, bubbleMax;
    const float fs = ImGui::GetFontSize();
    const char* text = p.note.empty() ? "Here it is." : p.note.c_str();
    const float wrap = fs * 20.0f;
    const ImVec2 textSize = ImGui::CalcTextSize(text, nullptr, false, wrap);
    const ImVec2 okSize = ImGui::CalcTextSize("Click it, or here to close");
    const float padding = fs * 0.6f;
    const ImVec2 size(std::max(textSize.x, okSize.x) + padding * 2.0f, textSize.y + okSize.y + padding * 2.5f);
    const ImVec2 display = io.DisplaySize;
    const float gapY = fs * 1.6f;
    const bool below = rect.Max.y + gapY + size.y < display.y;
    bubbleMin.x = std::clamp(rect.GetCenter().x - size.x * 0.5f, fs * 0.5f, std::max(fs * 0.5f, display.x - size.x - fs * 0.5f));
    bubbleMin.y = below ? rect.Max.y + gapY : std::max(0.0f, rect.Min.y - gapY - size.y);
    bubbleMax = ImVec2(bubbleMin.x + size.x, bubbleMin.y + size.y);
    const bool clickedIt = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && (rect.Contains(io.MousePos) || ImRect(bubbleMin, bubbleMax).Contains(io.MousePos));
    if (clickedIt || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || now - p.shownAt > 120.0) {
        p.state = PointState::Done;
        return;
    }
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    // A glowing frame that breathes, so the eye finds it.
    const float pulse = 0.5f + 0.5f * float(std::sin((now - p.shownAt) * 5.0));
    const float pad = fs * 0.25f;
    const ImU32 orange = colour(Colour::Orange, 1.0f);
    for (int i = 4; i >= 1; --i) {
        const float grow = pad + float(i) * fs * 0.12f * (0.6f + 0.4f * pulse);
        dl->AddRect(ImVec2(rect.Min.x - grow, rect.Min.y - grow), ImVec2(rect.Max.x + grow, rect.Max.y + grow), colour(Colour::Orange, 0.12f * float(5 - i)),
                    fs * 0.4f, fs * 0.15f);
    }
    dl->AddRect(ImVec2(rect.Min.x - pad, rect.Min.y - pad), ImVec2(rect.Max.x + pad, rect.Max.y + pad), orange, fs * 0.3f, std::max(2.0f, fs * 0.15f));
    // The arrow from the bubble to the control.
    const float bob = fs * 0.25f * pulse;
    const float tipX = std::clamp(rect.GetCenter().x, bubbleMin.x + fs, bubbleMax.x - fs);
    const float half = fs * 0.55f;
    if (below) {
        const float y = rect.Max.y + pad + fs * 0.2f + bob;
        dl->AddTriangleFilled(ImVec2(tipX, y), ImVec2(tipX - half, bubbleMin.y + 1.0f), ImVec2(tipX + half, bubbleMin.y + 1.0f), orange);
    } else {
        const float y = rect.Min.y - pad - fs * 0.2f - bob;
        dl->AddTriangleFilled(ImVec2(tipX, y), ImVec2(tipX + half, bubbleMax.y - 1.0f), ImVec2(tipX - half, bubbleMax.y - 1.0f), orange);
    }
    // The bubble: what to do there, and how to close it.
    dl->AddRectFilled(bubbleMin, bubbleMax, colour(Colour::Night, 0.97f), fs * 0.5f);
    dl->AddRect(bubbleMin, bubbleMax, orange, fs * 0.5f, std::max(1.5f, fs * 0.1f));
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(bubbleMin.x + padding, bubbleMin.y + padding), ImGui::GetColorU32(ImGuiCol_Text), text, nullptr, wrap);
    dl->AddText(ImVec2(bubbleMin.x + padding, bubbleMax.y - padding - okSize.y), colour(Colour::Muted, 1.0f), "Click it, or here to close");
}
} // namespace

void point(const char* name, const char* note) {
    Pointer& p = g_point;
    p.want = lower(name ? std::string_view(name) : std::string_view());
    while (!p.want.empty() && p.want.back() == ' ') p.want.pop_back();
    p.note = note ? note : "";
    p.state = p.want.empty() ? PointState::None : PointState::Waiting;
    p.asked = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    p.bestScore = p.shownScore = 0;
    p.shownName.clear();
    p.scrolled = false;
    watchControls();
}

void watchControls() {
    if (ImGuiContext* ctx = ImGui::GetCurrentContext(); ctx && !g_point.hook) {
        ImGuiContextHook h;
        h.Type = ImGuiContextHookType_EndFramePre;
        h.Callback = drawPointer;
        g_point.hook = ImGui::AddContextHook(ctx, &h);
    }
}

PointState pointState() { return g_point.state; }
const std::string& pointedAt() { return g_point.shownName; }
const std::vector<std::string>& controlsOnScreen() {
    // Whatever is open drew these the frame before (ImGui draws only what is on screen and in open panels).
    return g_point.lastNames;
}

void reveal(const char* name) {
    g_reveal = Reveal{}; // a steady outline for 3.5 s (pulse sets its own)
    if (!name || !*name) return;
    const char* end = ImGui::FindRenderedTextEnd(name);
    g_reveal.name.assign(name, end);
    g_reveal.asked = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
}

void pulse(const char* name, double seconds) {
    reveal(name);
    g_reveal.seconds = std::clamp(seconds, 1.0, 3.0);
    g_reveal.pulsing = true;
}

const char* revealing() { return g_reveal.name.c_str(); }

void explain(const char* what, const char* explanation, const char* shortcut) {
    IM_ASSERT(what && *what && "every editor control says what it does");
    if (what && *what) {
        tipaudit::noteTip();
        if (uiprobe::active()) { // the mouse tests read the whole tooltip, not just its title line
            std::string all = what;
            if (explanation && *explanation) all += std::string(all.back() == '.' ? " " : ". ") + explanation;
            if (shortcut && *shortcut) all += std::string(" (") + shortcut + ")";
            uiprobe::noteTip(all.c_str());
        }
    }
    if (what && *what) revealHere(what, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (what && *what) pointHere(what, explanation, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (!what || !*what || !ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) return;
    const bool icon = g_iconItem != 0 && ImGui::GetItemID() == g_iconItem && g_itemIcon.code != 0;
    Utf8 g{};
    if (icon) g = utf8(g_itemIcon);
    drawTip(icon ? gui::imFont(fontFor(g_itemIcon.set)) : nullptr, icon ? g.s : nullptr, what, explanation ? explanation : "", shortcut ? shortcut : "");
}

namespace {
struct TabTip {
    std::string what, explanation;
};
std::vector<std::pair<std::string, TabTip>>& tabTipList() {
    static std::vector<std::pair<std::string, TabTip>> list;
    return list;
}
const TabTip* tabTipOf(const char* name) {
    const char* hash = std::strstr(name, "###");
    const std::string_view id = hash ? std::string_view(hash) : std::string_view(name);
    for (const auto& [key, tip] : tabTipList())
        if (key == id || key == name) return &tip;
    return nullptr;
}
std::string tabMenuName(const char* windowName, const char* shown) {
    const char* hidden = std::strstr(shown, "##");
    std::string name(shown, hidden ? static_cast<size_t>(hidden - shown) : std::strlen(shown));
    const bool iconOnly = !name.empty() && static_cast<unsigned char>(name[0]) >= 0x80 && name.find(' ') == std::string::npos;
    if (const TabTip* t = iconOnly ? tabTipOf(windowName) : nullptr) name += "  " + t->what.substr(0, t->what.find(':'));
    return name;
}
} // namespace

void tabTip(const char* windowId, const char* what, const char* explanation) {
    if (!windowId || !*windowId || !what || !*what) return;
    for (auto& [key, tip] : tabTipList())
        if (key == windowId) {
            tip = { what, explanation ? explanation : "" };
            return;
        }
    tabTipList().push_back({ windowId, { what, explanation ? explanation : "" } });
}

bool floatedByPerson(unsigned windowId) { return g_floatedByPerson.count(windowId) > 0; }

void tabTips() {
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return;
    // Called before or after the panels of the frame begin, so it goes by what they were last frame: a tab's hover is
    // ImGui's hovered id of the frame before, and it counts from when the mouse came onto that tab.
    static ImGuiID hoveredTab = 0;
    static double hoveredSince = 0.0;
    const ImGuiID nowHovered = g->HoveredIdPreviousFrame;
    if (nowHovered != hoveredTab) { hoveredTab = nowHovered; hoveredSince = ImGui::GetTime(); }
    // A copy: BeginTooltip below can add a window to g->Windows, which would leave this loop reading freed memory.
    const std::vector<ImGuiWindow*> windows(g->Windows.begin(), g->Windows.end());
    for (ImGuiWindow* w : windows) {
        // Every tab on a shown tab bar, picked or not (DockTabIsVisible is only the picked one's).
        ImGuiDockNode* node = w->DockNode;
        if (!node || !node->TabBar || w->TabId == 0) continue;
        const TabTip* t = tabTipOf(w->Name);
        // A tab drawn as its icon alone (narrow row, G351 EP-5) with no tip of its own: its name is the tip.
        TabTip named;
        if (!t)
            if (const std::string* n = gui::iconOnlyTabName(w->ID)) { named.what = *n; t = &named; }
        if (!t) continue;
        std::string all = t->what;
        if (!t->explanation.empty()) all += (all.back() == '.' ? " " : ". ") + t->explanation;
        // The mouse tests and the AI read the tip in every view, also for a tab whose panel this view does not show this
        // frame (b43: Project Health's tab had an empty tip in the Code and Assets views); only the drawn tooltip waits for a shown tab.
        uiprobe::noteTipFor(w->TabId, all.c_str());
        // The Assistant's pointer (ui::point, U2: "point at the part I mean") finds a panel by its name: its tab, and
        // "<name> panel" for all of it while it shows.
        {
            const std::string tabName = t->what.substr(0, t->what.find(": "));
            const ImRect& tab = w->DC.DockTabItemRect;
            if (!node->IsHiddenTabBar() && tab.GetWidth() > 0.0f) pointHere(tabName.c_str(), all.c_str(), tab.Min, tab.Max, false);
            if (w->DockTabIsVisible) pointHere((tabName + " panel").c_str(), all.c_str(), w->Pos, ImVec2(w->Pos.x + w->Size.x, w->Pos.y + w->Size.y), false);
        }
        if (node->IsHiddenTabBar() || !(w->Active || w->WasActive)) continue;
        // Hovered the usual tooltip time, nothing dragged: the tab's own tooltip, like ui::explain draws one.
        if (hoveredTab != w->TabId || ImGui::GetTime() - hoveredSince < double(g->Style.HoverDelayNormal) || ImGui::IsMouseDragging(ImGuiMouseButton_Left)) continue;
        // The tab's own icon starts its title ("<icon>  Name###Name"): the tooltip starts with it too.
        const std::string glyph = titleIcon(w->Name);
        std::string name = t->what, rest = t->explanation;
        if (const size_t colon = name.find(": "); colon != std::string::npos) { // "Problems: what is wrong right now"
            std::string after = name.substr(colon + 2);
            name.erase(colon);
            if (!after.empty()) after[0] = char(std::toupper(static_cast<unsigned char>(after[0])));
            if (!after.empty() && after.back() != '.') after += '.';
            rest = rest.empty() ? after : after + " " + rest;
        }
        drawTip(nullptr, glyph.c_str(), name, rest, {});
    }
}

namespace {
// The window with the keyboard focus is `w` or inside it (a child of it, or a popup it opened).
bool focusIsIn(const ImGuiWindow* w) {
    for (const ImGuiWindow* f = ImGui::GetCurrentContext()->NavWindow; f; f = f->ParentWindow)
        if (f == w) return true;
    return false;
}
} // namespace

// One width for every panel (Kees 2026-11-29: a thick dark edge beside a thin light one read as a mistake).
// Kees 2026-12-06: 1 pixel round every panel, so they don't look thick; the one you are in shows by its deeper colour.
float panelEdgeWidth(bool) { return 1.0f; }

bool panelFocused() {
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return false;
    for (const ImGuiWindow* f = g->NavWindow; f; f = f->ParentWindow)
        if (f->DockIsActive || (!f->ParentWindow && !(f->Flags & (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_DockNodeHost))))
            return true;
    return false;
}

void panelEdges() {
    // R6 (Kees 2026-11-25: "screens look bland, give them borders and lines"): each docked panel, its tabs included, is
    // outlined, and the one you are in has a thicker orange edge (Kees 2026-11-27: the lighter purple didn't stand out).
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return;
    for (ImGuiWindow* w : g->Windows) {
        ImGuiDockNode* node = w->DockNode;
        // One outline a panel, drawn by the tab in front (a docked window that was drawn this frame); a floating panel's
        // own, when you are in it.
        const bool docked = node && w->DockIsActive && w->DockTabIsVisible; // (a docked window is a child of its host)
        const bool floating = !node && !w->ParentWindow && !(w->Flags & (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_DockNodeHost));
        if ((!docked && !floating) || w->Hidden || w->LastFrameActive != g->FrameCount) continue;
        // The Scene view panel takes no input of its own (the game does): it is "the one you are in" while no panel is.
        const bool sceneView = std::strstr(w->Name, "###SceneView") != nullptr;
        const bool focused = sceneView ? !panelFocused() : focusIsIn(w);
        if (floating && !focused) continue;
        // Whole pixels: a dock split can leave a panel at x = 360.4, and a line there smears over two pixels.
        const ImVec2 at = docked ? node->Pos : w->Pos;
        const ImVec2 size = docked ? node->Size : w->Size;
        const ImVec2 lo(std::round(at.x), std::round(at.y));
        const ImVec2 hi(std::round(at.x + size.x), std::round(at.y + size.y));
        const float t = panelEdgeWidth(focused);
        // On the panel's own outer pixel row, drawn over its fill (Kees 2026-12-06: drawn one pixel outside, the menu bar
        // and the dock's tab row covered it and the panel's own dark edge showed inside it: "these borders should be the
        // actual borders"). A docked window's list is drawn after its dock's, so the line sits over the tab row and the
        // window-menu button too.
        ImDrawList* dl = w->DrawList;
        const float h = t * 0.5f;
        dl->PushClipRect(lo, hi, false);
        // A docked panel's own fill (its tab row, the window-menu button) is square, so its corners would poke out past
        // the line's curve (Kees 2026-11-29, the grey tab corner): paint the gap's colour into each corner outside the
        // curve, so every fill ends exactly on the line.
        const float r = g->Style.WindowRounding;
        if (docked && r > 0.0f) {
            const ImU32 gapFill = colour(Colour::Night);
            const ImVec2 corners[4] = { lo, ImVec2(hi.x, lo.y), hi, ImVec2(lo.x, hi.y) };
            const ImVec2 centres[4] = { ImVec2(lo.x + r, lo.y + r), ImVec2(hi.x - r, lo.y + r), ImVec2(hi.x - r, hi.y - r), ImVec2(lo.x + r, hi.y - r) };
            const float pi = 3.14159265f;
            for (int i = 0; i < 4; ++i) {
                const float a0 = pi + float(i) * pi * 0.5f; // top-left starts at 180 degrees, then clockwise on screen
                // A fan from the corner, one thin triangle a step of the curve (Kees 2026-12-06: PathFillConcave cut the
                // corner along its chord, and a dark wedge showed inside the line).
                constexpr int steps = 8;
                for (int k = 0; k < steps; ++k) {
                    const float b0 = a0 + pi * 0.5f * float(k) / steps, b1 = a0 + pi * 0.5f * (float(k + 1)) / steps;
                    const float rr = r - h; // the curve under the line's middle: no light seam
                    dl->AddTriangleFilled(corners[i], ImVec2(centres[i].x + std::cos(b0) * rr, centres[i].y + std::sin(b0) * rr),
                                          ImVec2(centres[i].x + std::cos(b1) * rr, centres[i].y + std::sin(b1) * rr), gapFill);
                }
            }
        }
        // AddRect lays its line half a width inside the rect it is given: given the panel's whole-pixel rect, a 1 px line
        // is exactly the panel's outer pixel row, one sharp pixel (Kees 2026-12-06: on the seam between two pixels,
        // anti-aliasing smeared it over 2 px).
        dl->AddRect(lo, hi,
                    look().edge ? hexColour(look().edge) : focused ? colour(Colour::Orange) : colour(Colour::Violet, 0.8f),
                    r, t);
        dl->PopClipRect();
    }
}

namespace {
// An icon on its own needs no frame (Kees 2026-11-27: "things that are just icons don't need a border"): a fill shows
// only when it is on (its caller's colour), pointed at or pressed. Looks that draw every edge keep theirs.
struct IconOnly {
    int colours = 0, vars = 0;
    explicit IconOnly(bool on) {
        if (!on || g_flatButtons || look().line || look().bevel) return;
        const ImVec4 fill = ImGui::GetStyle().Colors[ImGuiCol_Button];
        const bool resting = fill.w == 0.0f || (fill.x == g_themeButton.x && fill.y == g_themeButton.y && fill.z == g_themeButton.z && fill.w == g_themeButton.w);
        if (resting) {
            ImGui::PushStyleColor(ImGuiCol_Button, 0u);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour(Colour::Orange, 0.18f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, colour(Colour::Orange, 0.32f));
            colours = 3;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        vars = 1;
    }
    ~IconOnly() {
        ImGui::PopStyleVar(vars);
        ImGui::PopStyleColor(colours);
    }
    IconOnly(const IconOnly&) = delete;
    IconOnly& operator=(const IconOnly&) = delete;
};
} // namespace

namespace {
// What a labelled button does, read from its icon or its first word (Kees 9 Dec 21:22: "saving or closing or canceling
// should always be buttons that are colored and basically distinct"): Save / Confirm stand out in the brand orange,
// Delete in red, Cancel / Close as an outline; everything else (Add, Pick, ...) stays the plain button.
enum class ButtonRole { Plain, Save, Danger, Cancel };
bool startsWord(const char* label, const char* word) {
    const size_t n = std::strlen(word);
    if (std::strncmp(label, word, n) != 0) return false;
    const char c = label[n];
    return c == 0 || c == ' ' || c == '#' || c == '.';
}
ButtonRole roleOf(Icon ic, const char* label) {
    const bool tabler = ic.set == IconSet::Tabler, filled = ic.set == IconSet::TablerFilled;
    if ((tabler && (ic.code == 0xEB62 || ic.code == 0xEA5E || ic.code == 0xEA67)) || (filled && ic.code == 0x101E0)) return ButtonRole::Save;
    if (tabler && ic.code == 0xEB41) return ButtonRole::Danger;
    for (const char* w : { "Save", "Confirm", "Apply", "OK" }) if (startsWord(label, w)) return ButtonRole::Save;
    for (const char* w : { "Delete", "Remove all" }) if (startsWord(label, w)) return ButtonRole::Danger;
    for (const char* w : { "Cancel", "Close", "Discard" }) if (startsWord(label, w)) return ButtonRole::Cancel;
    if ((tabler && ic.code == 0xEB55) || (filled && ic.code == 0x101C6)) return ButtonRole::Cancel;
    return ButtonRole::Plain;
}
// The role's colours, pushed for one button and popped by the destructor.
struct RoleStyle {
    int colours = 0, vars = 0;
    explicit RoleStyle(ButtonRole r) {
        if (r == ButtonRole::Plain) return;
        if (r == ButtonRole::Cancel) {
            ImGui::PushStyleColor(ImGuiCol_Button, khy::ui::rgba(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_Border, colour(Colour::Mist, 0.8f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            colours = 2;
            vars = 1;
            return;
        }
        const Colour c = r == ButtonRole::Save ? Colour::Orange : Colour::Bad;
        ImGui::PushStyleColor(ImGuiCol_Button, colour(c, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour(c, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, colour(c, 0.7f));
        colours = 3;
    }
    ~RoleStyle() {
        if (vars) ImGui::PopStyleVar(vars);
        if (colours) ImGui::PopStyleColor(colours);
    }
    RoleStyle(const RoleStyle&) = delete;
    RoleStyle& operator=(const RoleStyle&) = delete;
};
} // namespace

bool button(Icon ic, const char* label, const char* tooltip) {
    pushFont(fontFor(ic.set));
    const ImGuiStyle& st = ImGui::GetStyle();
    const ImVec2 inner = contentSize(ic, label);
    const bool iconOnly = ImGui::FindRenderedTextEnd(label) == label;
    const ButtonRole role = iconOnly ? ButtonRole::Plain : roleOf(ic, label);
    ImGui::PushID(label);
    bool pressed = false;
    {
        const IconOnly plain(iconOnly);
        const RoleStyle look(role);
        pressed = ImGui::Button("##button", ImVec2(inner.x + st.FramePadding.x * 2.0f, inner.y + st.FramePadding.y * 2.0f));
    }
    ImGui::PopID();
    tipIcon(ic);
    const bool filledRole = role == ButtonRole::Save || role == ButtonRole::Danger;
    overlay(ic, label, st.FramePadding.x, filledRole ? colour(role == ButtonRole::Save ? Colour::Night : Colour::Mist) : ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PopFont();
    g_tipLabel = label;
    tip(tooltip);
    return pressed;
}

float buttonWidth(Icon ic, const char* label) {
    pushFont(fontFor(ic.set));
    const float w = contentSize(ic, label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::PopFont();
    return w;
}

float iconButtonSide(Icon ic) {
    pushFont(fontFor(ic.set));
    const float side = ImGui::GetFrameHeight();
    ImGui::PopFont();
    return side;
}

bool iconButton(Icon ic, const char* id, const char* tooltip) {
    pushFont(fontFor(ic.set));
    const float side = ImGui::GetFrameHeight();
    ImGui::PushID(id);
    bool pressed = false;
    {
        const IconOnly plain(true);
        pressed = ImGui::Button("##icon", ImVec2(side, side));
    }
    ImGui::PopID();
    tipIcon(ic);
    const Utf8 g = utf8(ic);
    const float w = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, g.s).x;
    overlay(ic, "", std::round((side - w) * 0.5f), 0);
    ImGui::PopFont();
    tip(tooltip);
    return pressed;
}

bool toggle(Icon ic, const char* label, bool* value, const char* tooltip) {
    const bool on = value && *value;
    const bool iconOnly = ImGui::FindRenderedTextEnd(label) == label;
    const bool framed = look().line || look().bevel; // these looks fill every button
    ImGui::PushStyleColor(ImGuiCol_Button, g_flatButtons || (iconOnly && !on && !framed) ? 0u : colour(on ? Colour::Violet : Colour::Night));
    // On, the icon turns solid too (its filled twin): the state reads without its colour.
    const Icon shown = on ? filled(ic) : ic;
    const bool pressed = iconOnly ? iconButton(shown, label, tooltip) : button(shown, label, tooltip);
    ImGui::PopStyleColor();
    if (pressed && value) *value = !*value;
    return pressed;
}

bool toggle(Icon ic, const char* label, bool* value, const char* what, const char* why, const char* shortcut) {
    ++g_quietTips;
    const bool pressed = toggle(ic, label, value, what);
    --g_quietTips;
    explain(what, why, shortcut);
    return pressed;
}

bool iconButton(Icon ic, const char* id, const char* what, const char* why, const char* shortcut) {
    ++g_quietTips;
    const bool pressed = iconButton(ic, id, what);
    --g_quietTips;
    explain(what, why, shortcut);
    return pressed;
}

bool selectable(Icon ic, const char* label, bool selected, const char* tooltip) {
    pushFont(fontFor(ic.set));
    ImGui::PushID(label);
    const bool pressed = ImGui::Selectable("##row", selected, 0, ImVec2(0.0f, std::max(ImGui::GetFontSize(), ImGui::CalcTextSize(label, nullptr, true).y)));
    ImGui::PopID();
    // A little in from the row's edge: a list without window padding cut the icon's left side off (Kees, the Systems list).
    // A selectable's row reaches half an item spacing past where it was placed, so in a list with no padding its left
    // part is outside what is drawn (Kees 2026-11-25, Docs > Functions): the icon starts in from what shows, not the row.
    const float shown = std::max(ImGui::GetItemRectMin().x, ImGui::GetWindowDrawList()->GetClipRectMin().x);
    overlay(ic, label, shown - ImGui::GetItemRectMin().x + std::round(ImGui::GetFontSize() * 0.2f), ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PopFont();
    tipIcon(ic);
    g_tipLabel = label;
    tip(tooltip);
    return pressed;
}

bool treeNode(Icon ic, const char* label, bool defaultOpen, const char* tooltip) {
    pushFont(fontFor(ic.set));
    const ImGuiStyle& st = ImGui::GetStyle();
    // The node's id is the label's (hidden: the overlay draws icon and label). Not PushID(label) round it: an open
    // node pushes its own id, and the PopID would take that one, so the caller's TreePop failed ImGui 1.93's check.
    const bool open = ImGui::TreeNodeEx((std::string("##") + label).c_str(), (defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0) | ImGuiTreeNodeFlags_SpanAvailWidth);
    // The arrow takes a font size plus the padding either side (ImGui's TreeNodeBehavior).
    overlay(ic, label, ImGui::GetFontSize() + st.FramePadding.x * 2.0f, ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PopFont();
    g_tipLabel = label;
    tip(tooltip);
    return open;
}

namespace {
// A menu row's label with room for its icon, which is drawn over that room
// in its own colour (ImGui draws a label in one colour only).
std::string roomForIcon(Icon ic, const char* label, float* iconWidth) {
    const float fs = ImGui::GetFontSize();
    *iconWidth = ic.code ? ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, utf8(ic).s).x : 0.0f;
    if (!ic.code) return label;
    const float space = ImGui::CalcTextSize(" ").x;
    const int n = int(std::ceil((*iconWidth + ImGui::GetStyle().ItemInnerSpacing.x * 1.5f) / std::max(space, 1.0f)));
    return std::string(size_t(std::max(n, 1)), ' ') + label;
}
void drawMenuIcon(Icon ic, ImVec2 itemMin, float itemHeight, ImDrawList* into = nullptr) {
    if (!ic.code) return;
    const float fs = ImGui::GetFontSize();
    (into ? into : ImGui::GetWindowDrawList())->AddText(ImGui::GetFont(), fs, ImVec2(itemMin.x, std::round(itemMin.y + (itemHeight - fs) * 0.5f)), iconTint(), utf8(ic).s);
}
} // namespace

bool menuItem(Icon ic, const char* label, const char* shortcut, bool selected, const char* tooltip) {
    pushFont(fontFor(ic.set));
    float w = 0.0f;
    const std::string text = roomForIcon(ic, label, &w);
    const bool pressed = ImGui::MenuItem(text.c_str(), shortcut, selected);
    drawMenuIcon(ic, ImGui::GetItemRectMin(), ImGui::GetItemRectSize().y);
    ImGui::PopFont();
    tipIcon(ic);
    g_tipLabel = label;
    tip(tooltip);
    return pressed;
}

bool beginMenu(Icon ic, const char* label, const char* tooltip) {
    pushFont(fontFor(ic.set));
    float w = 0.0f;
    const std::string text = roomForIcon(ic, label, &w);
    // The menu's own window, taken before BeginMenu: an open submenu makes its popup the current window, so the icon
    // went into the submenu's list (drawn at the parent row's place, under the submenu) and the row showed none while
    // open (Kees 2026-11-25: right-click "Put in group" without an icon). ImGui puts the row back as the last item.
    ImDrawList* row = ImGui::GetWindowDrawList();
    gui::pushPopupPadding(); // the submenu's room, whatever the window under it pushed
    const bool open = ImGui::BeginMenu(text.c_str());
    ImGui::PopStyleVar();
    drawMenuIcon(ic, ImGui::GetItemRectMin(), ImGui::GetItemRectSize().y, row);
    ImGui::PopFont();
    if (!open) tipIcon(ic), g_tipLabel = label;
    if (!open) tip(tooltip);
    return open;
}

void heading(Icon ic, const char* text) {
    pushFont(font(Font::Heading));
    // R6 (Kees 2026-11-25: distinct headers): a thin violet rule under the title, the width of the panel, so a heading
    // reads as the start of a part and not as one more line of it.
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    if (ic.code) {
        // The heading font has the Tabler outline icons in it at its own size.
        if (ic.set == IconSet::Tabler) {
            ImGui::PushStyleColor(ImGuiCol_Text, iconTint());
            ImGui::TextUnformatted(utf8(ic).s);
            ImGui::PopStyleColor();
        } else {
            icon(ic);
        }
        ImGui::SameLine();
    }
    ImGui::TextUnformatted(text);
    const float y = ImGui::GetItemRectMax().y + 1.0f;
    // The rule spans the panel as a divider does, under its scroll bar too (G912 on c53eef97d: it stopped at the bar).
    if (float innerLeft = 0.0f, innerRight = 0.0f; gui::dividerRoom(innerLeft, innerRight)) {
        const gui::edges::Span span = gui::edges::divider(innerLeft, innerRight, 0.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImRect clip = ImGui::GetCurrentWindow()->ClipRect;
        dl->PushClipRect(ImVec2(span.left, clip.Min.y), ImVec2(span.right, clip.Max.y), false);
        dl->AddLine(ImVec2(span.left, y), ImVec2(span.right, y), colour(Colour::Violet, 0.55f), 1.0f);
        dl->PopClipRect();
    } else {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(start.x, y), ImVec2(start.x + width, y), colour(Colour::Violet, 0.55f), 1.0f);
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    ImGui::PopFont();
}

void titleBand(Icon ic, const char* text) {
    pushFont(font(Font::Heading));
    const float fs = ImGui::GetFontSize();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float w = std::max(ImGui::GetContentRegionAvail().x, fs);
    const float h = std::round(fs * 1.6f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), colour(Colour::Violet, 0.28f), fs * 0.25f);
    dl->AddRectFilled(pos, ImVec2(pos.x + std::max(3.0f, std::round(fs * 0.15f)), pos.y + h), colour(Colour::Lilac), fs * 0.25f, ImDrawFlags_RoundLeft);
    const float y = std::round(pos.y + (h - fs) * 0.5f);
    float x = pos.x + fs * 0.5f;
    if (ic.code) {
        ImFont* f = ic.set == IconSet::Tabler ? ImGui::GetFont() : gui::imFont(fontFor(ic.set));
        const Utf8 g = utf8(ic);
        dl->AddText(f, fs, ImVec2(x, y), iconTint(), g.s);
        x += f->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x + fs * 0.4f;
    }
    dl->PushClipRect(pos, ImVec2(pos.x + w, pos.y + h), true);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text), text);
    dl->PopClipRect();
    ImGui::Dummy(ImVec2(w, h + fs * 0.15f));
    ImGui::PopFont();
}

namespace {
struct Card {
    ImGuiID id;
    ImVec2 at;
    float width;
};
std::vector<Card> g_cards;
std::unordered_map<ImGuiID, float>& cardHeights() {
    static std::unordered_map<ImGuiID, float> h;
    return h;
}
} // namespace

void beginCard(const char* id) {
    const float fs = ImGui::GetFontSize();
    const ImGuiID key = ImGui::GetID(id);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = std::max(ImGui::GetContentRegionAvail().x, fs);
    // The box first (its height from the last frame), then the content over it.
    const auto it = cardHeights().find(key);
    if (it != cardHeights().end()) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float r = fs * 0.3f;
        dl->AddRectFilled(at, ImVec2(at.x + w, at.y + it->second), colour(Colour::Night, 0.55f), r);
        dl->AddRect(at, ImVec2(at.x + w, at.y + it->second), colour(Colour::Slate, 0.9f), r, 1.0f);
    }
    g_cards.push_back({ key, at, w });
    const float pad = std::round(fs * 0.5f);
    ImGui::Dummy(ImVec2(0.0f, pad * 0.6f));
    ImGui::Indent(pad);
    ImGui::PushTextWrapPos(at.x + w - pad - ImGui::GetWindowPos().x + ImGui::GetScrollX());
}

void endCard() {
    if (g_cards.empty()) return;
    const Card c = g_cards.back();
    g_cards.pop_back();
    const float pad = std::round(ImGui::GetFontSize() * 0.5f);
    ImGui::PopTextWrapPos();
    ImGui::Unindent(pad);
    ImGui::Dummy(ImVec2(0.0f, pad * 0.6f));
    cardHeights()[c.id] = ImGui::GetCursorScreenPos().y - c.at.y - ImGui::GetStyle().ItemSpacing.y;
    ImGui::Dummy(ImVec2(0.0f, pad * 0.4f));
}

namespace {
// One count badge for a tab: an icon and the number on a filled pill (white on red, dark on yellow).
float countBadgeWidth(Icon ic, int n, float size) {
    const std::string t = std::to_string(n);
    return std::round(size * 0.5f + gui::imFont(fontFor(ic.set))->CalcTextSizeA(size, FLT_MAX, 0.0f, utf8(ic).s).x + size * 0.2f +
                      ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, t.c_str()).x + size * 0.5f);
}
void countBadge(ImDrawList* dl, ImVec2 pos, float h, Icon ic, int n, Colour c, ImU32 ink) {
    const float size = h * 0.72f;
    const float w = countBadgeWidth(ic, n, size);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), colour(c), h * 0.5f);
    float x = pos.x + size * 0.5f;
    const float y = std::round(pos.y + (h - size) * 0.5f);
    ImFont* f = gui::imFont(fontFor(ic.set));
    const Utf8 g = utf8(ic);
    dl->AddText(f, size, ImVec2(x, y), ink, g.s);
    x += f->CalcTextSizeA(size, FLT_MAX, 0.0f, g.s).x + size * 0.2f;
    const std::string t = std::to_string(n);
    dl->AddText(ImGui::GetFont(), size, ImVec2(x, y), ink, t.c_str());
}
} // namespace

bool countButton(Icon ic, int count, Colour c, const char* id, const char* tooltip) {
    const float fs = ImGui::GetFontSize();
    const float h = std::round(fs * 1.15f);
    const float size = h * 0.72f;
    const float w = countBadgeWidth(ic, count, size);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 at(pos.x, pos.y + std::round((ImGui::GetFrameHeight() - h) * 0.5f));
    const bool hit = ImGui::InvisibleButton(id, ImVec2(w, ImGui::GetFrameHeight()));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (count > 0) {
        countBadge(dl, at, h, ic, count, c, c == Colour::Warn ? colour(Colour::Night) : khy::ui::rgba(255, 255, 255));
        if (ImGui::IsItemHovered()) dl->AddRect(at, ImVec2(at.x + w, at.y + h), khy::ui::rgba(255, 255, 255), h * 0.5f, 1.5f);
    } else {
        // With none to show it still opens Problems, so under the mouse it lights up like a button (readability crawl b33).
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) dl->AddRectFilled(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(ImGuiCol_ButtonHovered), h * 0.5f);
        dl->AddRect(at, ImVec2(at.x + w, at.y + h), hovered ? ImGui::GetColorU32(ImGuiCol_Text) : colour(Colour::Muted, 0.6f), h * 0.5f, hovered ? 1.5f : 1.0f);
        float x = at.x + size * 0.5f;
        const float y = std::round(at.y + (h - size) * 0.5f);
        ImFont* f = gui::imFont(fontFor(ic.set));
        dl->AddText(f, size, ImVec2(x, y), colour(Colour::Muted), utf8(ic).s);
        x += f->CalcTextSizeA(size, FLT_MAX, 0.0f, utf8(ic).s).x + size * 0.2f;
        dl->AddText(ImGui::GetFont(), size, ImVec2(x, y), colour(Colour::Muted), "0");
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    tipIcon(ic);
    g_tipLabel = id;
    ++g_quietTips; // found by its id (ui::point, the audit); the tooltip's name comes from its words, not the id
    tip(tooltip);
    --g_quietTips;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && tooltip && *tooltip) drawItemTip(nullptr, tooltip);
    return hit;
}

std::string tabTitle(const char* title, const char* id, int errors, int warnings) {
    std::string out = title;
    const float fs = ImGui::GetFontSize();
    float room = 0.0f;
    const float size = fs * 0.72f;
    if (errors > 0) room += countBadgeWidth(icons::tb::CircleX, errors, size) + fs * 0.3f;
    if (warnings > 0) room += countBadgeWidth(icons::tb::AlertTriangle, warnings, size) + fs * 0.3f;
    if (room > 0.0f) {
        const float space = std::max(1.0f, ImGui::CalcTextSize(" ").x);
        out.append(size_t(std::ceil(room / space)) + 1, ' ');
    }
    return out + "###" + id;
}

void tabBadges(int errors, int warnings) {
    if (errors <= 0 && warnings <= 0) return;
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    ImRect r;
    ImDrawList* dl = nullptr;
    if (w->DockIsActive && w->DockNode && w->DockNode->HostWindow) {
        r = w->DC.DockTabItemRect;
        dl = w->DockNode->HostWindow->DrawList;
    } else if (!(w->Flags & ImGuiWindowFlags_NoTitleBar)) {
        r = w->TitleBarRect();
        dl = ImGui::GetForegroundDrawList(w->Viewport);
    }
    if (!dl || r.GetWidth() <= 0.0f) return;
    // A tab scrolled out of its bar (the bar grows arrows when the tabs don't fit) keeps its old place: no badge for
    // it then, and a half-shown tab's badge is cut at the bar's edge (pass of 2026-11-29: a badge floated over the Scene panel).
    ImRect clip = r;
    if (w->DockIsActive && w->DockNode && w->DockNode->TabBar) {
        clip = w->DockNode->TabBar->BarRect;
        if (r.Max.x <= clip.Min.x || r.Min.x >= clip.Max.x) return;
    }
    dl->PushClipRect(clip.Min, clip.Max, true);
    const float fs = ImGui::GetFontSize();
    const float h = std::min(r.GetHeight() - 4.0f, std::round(fs * 1.15f));
    const float size = h * 0.72f;
    float x = r.Max.x - fs * 0.3f;
    // From the right: warnings, then errors to their left (the close button sits on the right only while hovered).
    const float y = std::round(r.Min.y + (r.GetHeight() - h) * 0.5f);
    if (w->DockIsActive) x -= fs * 1.0f; // the tab's close cross
    if (warnings > 0) {
        x -= countBadgeWidth(icons::tb::AlertTriangle, warnings, size);
        countBadge(dl, ImVec2(x, y), h, icons::tb::AlertTriangle, warnings, Colour::Warn, colour(Colour::Night));
        x -= fs * 0.25f;
    }
    if (errors > 0) {
        x -= countBadgeWidth(icons::tb::CircleX, errors, size);
        countBadge(dl, ImVec2(x, y), h, icons::tb::CircleX, errors, Colour::Bad, khy::ui::rgba(255, 255, 255));
    }
    dl->PopClipRect();
}

float badgeWidth(Icon ic, const char* text) {
    const float fs = ImGui::GetFontSize();
    const float iconW = ic.code ? gui::imFont(fontFor(ic.set))->CalcTextSizeA(fs * 0.85f, FLT_MAX, 0.0f, utf8(ic).s).x + fs * 0.25f : 0.0f;
    return std::round(fs * 0.9f + iconW + ImGui::CalcTextSize(text).x * 0.85f);
}

void badge(Icon ic, const char* text, Colour c, const char* tooltip) {
    const float fs = ImGui::GetFontSize();
    const float small = fs * 0.85f;
    const float w = badgeWidth(ic, text), h = std::round(fs * 1.25f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(w, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // A tinted pill with a full-colour edge and the text in the colour: readable on the dark and the light themes.
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), colour(c, 0.22f), h * 0.5f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), colour(c, 0.9f), h * 0.5f, 1.0f);
    float x = pos.x + fs * 0.45f;
    const float y = std::round(pos.y + (h - small) * 0.5f);
    if (ic.code) {
        ImFont* f = gui::imFont(fontFor(ic.set));
        const Utf8 g = utf8(ic);
        dl->AddText(f, small, ImVec2(x, y), colour(c), g.s);
        x += f->CalcTextSizeA(small, FLT_MAX, 0.0f, g.s).x + fs * 0.25f;
    }
    dl->AddText(ImGui::GetFont(), small, ImVec2(x, y), colour(c), text);
    if (tooltip && *tooltip) tip(tooltip);
}

void info(const char* what, const char* how) {
    ImGui::SameLine(0.0f, ImGui::GetFontSize() * 0.3f);
    ImGui::PushStyleColor(ImGuiCol_Text, colour(Colour::Info));
    ImGui::TextUnformatted(utf8(icons::tb::InfoCircle).s);
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        std::string name, rest = what;
        if (how && *how) { name = what; rest = how; }
        const Utf8 g = utf8(icons::tb::InfoCircle);
        drawTip(nullptr, g.s, name, rest, {});
    }
    tipaudit::noteTip();
}

void field(const char* name, const char* value, const char* tooltip) {
    ImGui::TextDisabled("%s", name);
    tip(tooltip);
    ImGui::SameLine();
    pushFont(font(Font::Code));
    ImGui::TextUnformatted(value);
    ImGui::PopFont();
}

// ---------------------------------------------------------------- the rule book's helpers
// docs/editor-ui-guidelines.md. Credit: idea only (layout and polish rules, no code taken): Jakub Krehel's
// skills, https://github.com/jakubkrehel/skills (MIT); "Modernizing the VS Code UI" (Lee Murray, VS Code blog,
// https://code.visualstudio.com/blogs/2026/10/15/modern-ui): islands, sentence-case headers, Normal and
// Compact density; JetBrains IntelliJ Platform UI Guidelines (https://plugins.jetbrains.com/docs/intellij/layout.html,
// empty-state.html): left-aligned labels, two columns at most, empty states; Unity Editor Design System
// (https://unityeditordesignsystem.unity.com/components/foldout): foldouts and group spacing; Godot's
// Inspector dock (https://docs.godotengine.org/en/stable/tutorials/editor/inspector_dock.html): label and
// value columns.

namespace {
constexpr const char* kIconThemeIds[] = { "mono", "colour" };
constexpr const char* kIconThemeNames[] = { "Monochrome", "Colourful" };
constexpr const char* kColourNames[] = { "Night", "Plum",  "Panel", "Violet", "Lilac",   "Neon", "Orange",     "Mist",  "Muted", "Good",
                                         "Bad",   "Warn",  "Info",  "Cyan",   "Magenta", "Teal", "Lime", "Periwinkle", "Slate" };
static_assert(std::size(kColourNames) == size_t(Colour::Count), "a name for every theme colour");
constexpr const char* kDensityIds[] = { "normal", "compact" };
constexpr const char* kDensityNames[] = { "Normal", "Compact" };

// beginSplit's state for each split still open (they can nest a few deep).
struct SplitState {
    bool wide = false;
};
std::array<SplitState, 8> g_splits{};
int g_splitDepth = 0;

// The status icon for message(): a different shape for each state, so it reads without its colour too.
Icon statusIcon(Colour c) {
    switch (c) {
    case Colour::Bad: return icons::tb::CircleX;
    case Colour::Warn: return icons::tb::AlertTriangle;
    case Colour::Good: return icons::tb::CircleCheck;
    default: return icons::tb::InfoCircle;
    }
}
} // namespace

void setIconTheme(IconTheme which) { g_iconTheme = which < IconTheme::Count ? which : IconTheme::Monochrome; }
IconTheme iconTheme() { return g_iconTheme; }
const char* iconThemeName(IconTheme which) { return kIconThemeNames[size_t(which < IconTheme::Count ? which : IconTheme::Monochrome)]; }
const char* iconThemeId(IconTheme which) { return kIconThemeIds[size_t(which < IconTheme::Count ? which : IconTheme::Monochrome)]; }
IconTheme iconThemeFromId(std::string_view id) {
    for (size_t k = 0; k < std::size(kIconThemeIds); ++k)
        if (id == kIconThemeIds[k]) return IconTheme(k);
    return IconTheme::Monochrome;
}
const char* colourName(Colour c) { return c < Colour::Count ? kColourNames[size_t(c)] : ""; }
bool colourFromName(std::string_view name, Colour* out) {
    for (size_t k = 0; k < std::size(kColourNames); ++k)
        if (name == kColourNames[k]) {
            if (out) *out = Colour(k);
            return true;
        }
    return false;
}
void setIconOverrides(IconOverrides overrides) { g_iconOverrides = std::move(overrides); }
const IconOverrides& iconOverrides() { return g_iconOverrides; }
bool parseHexColour(std::string_view text, uint32_t* out) {
    if (text.size() != 7 && text.size() != 9) return false;
    if (text[0] != '#') return false;
    uint32_t v[4] = { 0, 0, 0, 255 };
    for (size_t k = 0; k * 2 + 1 < text.size(); ++k) {
        uint32_t byte = 0;
        for (size_t d = 0; d < 2; ++d) {
            const char ch = text[1 + k * 2 + d];
            const int n = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1;
            if (n < 0) return false;
            byte = byte * 16 + uint32_t(n);
        }
        v[k] = byte;
    }
    if (out) *out = rgba(v[0], v[1], v[2], v[3]);
    return true;
}
uint32_t iconColour(uint32_t tint) {
    const uint32_t alpha = tint ? (tint >> 24) : 255u;
    if (g_iconTheme == IconTheme::Monochrome) {
        // The text colour (or the one data gave), keeping the tint's own opacity (a dimmed icon stays dimmed).
        const uint32_t text = g_iconOverrides.mono ? g_iconOverrides.mono : colour(Colour::Mist);
        return (text & 0x00ffffffu) | (alpha << 24);
    }
    const uint32_t c = tint ? tint : colour(Colour::Orange);
    for (const auto& [which, to] : g_iconOverrides.tints)
        if ((colour(which) & 0x00ffffffu) == (c & 0x00ffffffu)) return (to & 0x00ffffffu) | (alpha << 24);
    return c;
}

void setDensity(Density which) {
    g_density = which < Density::Count ? which : Density::Normal;
    if (g_scale > 0.0f && ImGui::GetCurrentContext()) applyTheme();
}
Density density() { return g_density; }
void setTextZoom(float zoom) {
    g_zoom = clampTextZoom(zoom);
    if (g_scale > 0.0f && ImGui::GetCurrentContext()) applyTheme();
}
float textZoom() { return g_zoom; }
float clampTextZoom(float zoom) { return zoom == zoom ? std::clamp(zoom, 0.8f, 2.0f) : 1.0f; }
const char* densityName(Density which) { return kDensityNames[size_t(which < Density::Count ? which : Density::Normal)]; }
const char* densityId(Density which) { return kDensityIds[size_t(which < Density::Count ? which : Density::Normal)]; }
Density densityFromId(std::string_view id) {
    for (size_t k = 0; k < std::size(kDensityIds); ++k)
        if (id == kDensityIds[k]) return Density(k);
    return Density::Normal;
}
float islandGap() { return ImGui::GetStyle().DockingSeparatorSize; }

void fillNext(float reserve) { ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x - reserve)); }

void gap() { ImGui::Dummy(ImVec2(0.0f, ImGui::GetStyle().ItemSpacing.y)); }

namespace {
// Open sections' bodies: where each began and how far in, for the guide line endSection draws down its left side.
struct OpenSection {
    ImVec2 top;
    float x;
    int frame; // a body left without endSection (an early return) is dropped on a later frame
};
std::vector<OpenSection> g_sections;
} // namespace

bool section(Icon ic, const char* title, bool defaultOpen, const char* tooltip, const char* summary) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (w->SkipItems) return false;
    const ImGuiStyle& st = ImGui::GetStyle();
    // The header in the heading font (larger and heavier than the items under it) on a band with an accent bar at its
    // leading edge (R6, Kees 2026-11-25: "distinct headers: size, bold, band").
    pushFont(font(Font::Heading));
    const float fs = ImGui::GetFontSize();
    const ImGuiID id = w->GetID(title);
    ImGuiStorage* store = ImGui::GetStateStorage();
    bool open = store->GetBool(id, defaultOpen);
    // The whole width of the panel, edge to edge inside its padding.
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, fs);
    const float height = fs + st.FramePadding.y * 2.0f + 2.0f;
    // Closed headers stack tight like a drawer's fronts (Kees 2026-11-29: "I'd expect them to be tightly together like an
    // actual drawer"): a hair of space under a closed one, the usual space under an open one before its body.
    const bool wasOpen = open;
    if (!wasOpen) ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(st.ItemSpacing.x, std::max(1.0f, std::round(fs * 0.1f))));
    ImGui::PushID(title);
    const bool clicked = ImGui::InvisibleButton("##section", ImVec2(width, height));
    ImGui::PopID();
    if (!wasOpen) ImGui::PopStyleVar();
    const bool hovered = ImGui::IsItemHovered();
    if (clicked) {
        open = !open;
        store->SetBool(id, open);
    }
    if (revealHere(title, ImGui::GetItemRectMin(), ImGui::GetItemRectMax()) && !open) { // Search Everything asked for it
        open = true;
        store->SetBool(id, open);
    }
    ImDrawList* dl = w->DrawList;
    const ImVec2 mn = pos, mx(pos.x + width, pos.y + height);
    // A quiet fill a step up from the panel, lighter under the mouse (U-FO: the
    // background changes only to hint that it can be pressed).
    dl->AddRectFilled(mn, mx, hovered ? colour(Colour::Violet, 0.45f) : colour(Colour::Violet, 0.22f), st.FrameRounding);
    dl->AddRectFilled(mn, ImVec2(mn.x + std::max(3.0f, std::round(fs * 0.15f)), mx.y), colour(Colour::Lilac), st.FrameRounding, ImDrawFlags_RoundTopLeft | ImDrawFlags_RoundBottomLeft);
    float x = mn.x + st.FramePadding.x + std::round(fs * 0.15f);
    const float y = std::round(mn.y + (height - fs) * 0.5f);
    ImGui::RenderArrow(dl, ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_TextDisabled), open ? ImGuiDir_Down : ImGuiDir_Right, 0.7f);
    x += fs * 0.9f + st.ItemInnerSpacing.x;
    if (ic.code) {
        ImFont* f = gui::imFont(fontFor(ic.set));
        const Utf8 g = utf8(ic);
        dl->AddText(f, fs, ImVec2(x, y), iconTint(), g.s);
        x += f->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x + st.ItemInnerSpacing.x * 1.5f;
    }
    float right = mx.x - st.FramePadding.x;
    if (summary && *summary) {
        // The name comes first (a header read "Time of ..." beside a long summary at a narrow panel width): the summary
        // gets what is left after the whole name, cut with "..." when it does not fit, and dropped under 3 characters wide.
        const float sw = ImGui::CalcTextSize(summary).x;
        const float nameW = ImGui::CalcTextSize(title, ImGui::FindRenderedTextEnd(title)).x + st.ItemSpacing.x;
        const float room = right - (x + nameW);
        if (room >= sw) {
            dl->AddText(ImVec2(right - sw, y), ImGui::GetColorU32(ImGuiCol_TextDisabled), summary);
            right -= sw + st.ItemSpacing.x;
        } else if (room >= fs * 3.0f) {
            const char* sEnd = summary + std::strlen(summary);
            ImGui::RenderTextEllipsis(dl, ImVec2(right - room, y), ImVec2(right, y + fs), right, summary, sEnd, nullptr);
            right -= room + st.ItemSpacing.x;
        }
    }
    const char* end = ImGui::FindRenderedTextEnd(title);
    ImGui::RenderTextEllipsis(dl, ImVec2(x, y), ImVec2(right, y + fs), right, title, end, nullptr);
    uiprobe::noteName(title);
    // The tooltip of the header row (the last item is the invisible button).
    tipaudit::noteTip();
    if (tooltip && *tooltip) uiprobe::noteTip(tooltip); // the mouse tests read it too (readability crawl b33: "Prefabs has no tooltip")
    ImGui::PopFont();
    if (tooltip && *tooltip && hovered && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) gui::setTooltip("%s", tooltip);
    if (open) {
        std::erase_if(g_sections, [](const OpenSection& o) { return o.frame != ImGui::GetFrameCount(); });
        g_sections.push_back({ ImGui::GetCursorScreenPos(), pos.x + std::round(fs * 0.3f), ImGui::GetFrameCount() });
        ImGui::Indent();
    }
    return open;
}

void endSection() {
    ImGui::Unindent();
    // A faint line down the left of the body: what belongs to the section reads as one indented group.
    if (!g_sections.empty()) {
        const OpenSection o = g_sections.back();
        g_sections.pop_back();
        if (o.frame == ImGui::GetFrameCount())
            if (const float bottom = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y * 0.5f; bottom > o.top.y)
                ImGui::GetWindowDrawList()->AddLine(ImVec2(o.x, o.top.y), ImVec2(o.x, bottom), colour(Colour::Violet, 0.55f), 1.0f);
    }
    gap();
}

bool beginProps(const char* id) {
    const float fs = ImGui::GetFontSize();
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings)) return false;
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::clamp(avail * 0.33f, fs * 7.0f, fs * 14.0f));
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

void prop(const char* name, const char* tooltip) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    textEllipsis(name);
    if (tooltip && *tooltip) tip(tooltip); // a plain read-out row may have none
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}

void endProps() {
    ImGui::EndTable();
    gap();
}

void beginSplit(const char* id, float minColumnFonts, float firstShare) {
    IM_ASSERT(g_splitDepth < int(g_splits.size()) && "beginSplit nested too deep");
    SplitState& s = g_splits[size_t(std::min(g_splitDepth, int(g_splits.size()) - 1))];
    ++g_splitDepth;
    const float fs = ImGui::GetFontSize();
    s.wide = ImGui::GetContentRegionAvail().x >= minColumnFonts * fs * 2.0f &&
             ImGui::BeginTable(id, 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV);
    if (s.wide) {
        ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthStretch, std::clamp(firstShare, 0.1f, 0.9f));
        ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthStretch, 1.0f - std::clamp(firstShare, 0.1f, 0.9f));
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
    }
}

void splitNext() {
    if (g_splitDepth <= 0) return;
    if (g_splits[size_t(std::min(g_splitDepth, int(g_splits.size())) - 1)].wide) ImGui::TableNextColumn();
    else {
        gap();
        ImGui::Separator();
        gap();
    }
}

void endSplit() {
    if (g_splitDepth <= 0) return;
    --g_splitDepth;
    if (g_splits[size_t(std::min(g_splitDepth, int(g_splits.size()) - 1))].wide) ImGui::EndTable();
}

bool splitIsWide() { return g_splitDepth > 0 && g_splits[size_t(std::min(g_splitDepth, int(g_splits.size())) - 1)].wide; }

bool tile(Icon ic, const char* name, const char* what, bool selected, const char* tooltip) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (w->SkipItems) return false;
    const ImGuiStyle& st = ImGui::GetStyle();
    const float fs = ImGui::GetFontSize();
    const bool two = what && *what;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, fs * 4.0f);
    const float pad = st.FramePadding.y + 2.0f;
    // Where the text starts and ends: after the icon's slot, before the right padding.
    const float textX = st.FramePadding.x + fs * 0.35f + (ic.code ? fs * 1.2f + st.ItemInnerSpacing.x * 1.5f : 0.0f);
    const float textW = std::max(fs, width - textX - st.FramePadding.x);
    // The description wraps to two lines at most (a narrow side bar still reads it); a longer one ends in "...".
    ImFont* font = ImGui::GetFont();
    const char* whatEnd = two ? what + std::strlen(what) : nullptr;
    const char* split = nullptr;
    if (two && ImGui::CalcTextSize(what).x > textW) {
        split = font->CalcWordWrapPosition(fs, what, whatEnd, textW);
        if (split <= what || split >= whatEnd) split = nullptr;
    }
    const int lines = !two ? 0 : split ? 2 : 1;
    const float lineH = fs * 1.15f;
    const float height = std::round(fs + lineH * float(lines) + pad * 2.0f + (lines ? fs * 0.1f : 0.0f));
    ImGui::PushID(name);
    const bool clicked = ImGui::InvisibleButton("##tile", ImVec2(width, height));
    ImGui::PopID();
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImDrawList* dl = w->DrawList;
    const ImVec2 mn = pos, mx(pos.x + width, pos.y + height);
    // The open one in the picked rows' orange.
    const uint32_t fill = selected ? colour(Colour::Orange, held ? 0.5f : 0.34f) : held ? colour(Colour::Violet, 0.7f)
                                   : hovered ? colour(Colour::Violet, 0.4f) : colour(Colour::Panel);
    dl->AddRectFilled(mn, mx, fill, st.FrameRounding);
    const float y = mn.y + pad;
    if (ic.code) {
        ImFont* f = gui::imFont(fontFor(ic.set));
        const Utf8 g = utf8(ic);
        // The icon sits in a slot of its own, centred on the tile's height, so every name starts on one edge.
        const float iw = f->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x;
        const float ix = mn.x + st.FramePadding.x + fs * 0.35f;
        dl->AddText(f, fs, ImVec2(ix + std::round((fs * 1.2f - iw) * 0.5f), std::round(mn.y + (height - fs) * 0.5f)), iconTint(), g.s);
    }
    const float x = mn.x + textX;
    const float right = mx.x - st.FramePadding.x;
    ImGui::RenderTextEllipsis(dl, ImVec2(x, y), ImVec2(right, y + fs), right, name, ImGui::FindRenderedTextEnd(name), nullptr);
    uiprobe::noteName(name);
    bool cut = false;
    if (two) {
        float wy = y + fs * 1.2f;
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
        const char* second = what;
        if (split) {
            dl->AddText(font, fs, ImVec2(x, wy), ImGui::GetColorU32(ImGuiCol_TextDisabled), what, split);
            second = split;
            while (*second == ' ') ++second;
            wy += lineH;
        }
        cut = x + ImGui::CalcTextSize(second).x > right;
        ImGui::RenderTextEllipsis(dl, ImVec2(x, wy), ImVec2(right, wy + fs), right, second, nullptr, nullptr);
        ImGui::PopStyleColor();
    }
    tipaudit::noteTip();
    {
        // The mouse tests and the AI read what the tile says: its name and its whole description (b44: the launcher's kit
        // tiles gave only their names, so a test could not tell them apart by what they do).
        std::string said = name;
        const char* more = tooltip && *tooltip ? tooltip : what;
        if (more && *more && std::string_view(more) != name) said += std::string(said.empty() ? "" : said.back() == '.' ? " " : ". ") + more;
        uiprobe::noteTip(said.c_str());
    }
    if (hovered && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        std::string said = tooltip && *tooltip ? tooltip : "";
        if (cut && what && said != what) said += std::string(said.empty() ? "" : "\n\n") + what;
        if (said == name) said.clear();
        Utf8 g{};
        if (ic.code) g = utf8(ic);
        drawTip(ic.code ? gui::imFont(fontFor(ic.set)) : nullptr, ic.code ? g.s : nullptr, std::string_view(name, size_t(ImGui::FindRenderedTextEnd(name) - name)), said, {});
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f)); // a hair between tiles, less than between groups
    return clicked;
}

void inlineLabel(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text, ImGui::FindRenderedTextEnd(text));
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
}

namespace {
float g_fieldColumnFonts = 0.0f; // setFieldLabelColumn: 0 = a third of the width
}

void setFieldLabelColumn(float fonts) { g_fieldColumnFonts = fonts; }

void fieldLabel(const char* text) {
    const float fs = ImGui::GetFontSize();
    const float startX = ImGui::GetCursorPosX();
    const float column = g_fieldColumnFonts > 0.0f ? g_fieldColumnFonts * fs
                                                   : std::clamp(ImGui::GetContentRegionAvail().x * 0.33f, fs * 6.0f, fs * 12.0f);
    ImGui::AlignTextToFramePadding();
    const char* end = ImGui::FindRenderedTextEnd(text);
    ImGui::TextUnformatted(text, end);
    revealHere(text, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    // A name longer than the column pushes its value along rather than under it.
    const float textW = ImGui::CalcTextSize(text, end).x + ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SameLine(startX + std::max(column, textW));
    ImGui::SetNextItemWidth(-FLT_MIN);
}

void sameLineIfFits(float nextWidth) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float right = ImGui::GetCurrentWindow()->WorkRect.Max.x; // the panel's inner right edge (or the table cell's)
    const float lastEnd = ImGui::GetItemRectMax().x;
    if (lastEnd + st.ItemSpacing.x + nextWidth <= right) ImGui::SameLine();
}

bool beginTileGrid(const char* id, float minTileFonts, int maxColumns) {
    const float fs = ImGui::GetFontSize();
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = std::clamp(int(avail / std::max(fs, fs * minTileFonts)), 1, std::max(1, maxColumns));
    return ImGui::BeginTable(id, columns, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_NoPadOuterX);
}
void tileGridNext() { ImGui::TableNextColumn(); }
void endTileGrid() { ImGui::EndTable(); }

bool message(Colour status, const char* text, bool clickable) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (w->SkipItems || !text) return false;
    const ImGuiStyle& st = ImGui::GetStyle();
    const float fs = ImGui::GetFontSize();
    const Icon ic = statusIcon(status);
    ImFont* iconFont = gui::imFont(fontFor(ic.set));
    const Utf8 g = utf8(ic);
    const float iconW = iconFont->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, fs * 6.0f);
    const float bar = std::max(2.0f, std::round(fs * 0.15f));
    const float textX = pos.x + bar + st.FramePadding.x + iconW + st.ItemInnerSpacing.x * 1.5f;
    const float wrap = std::max(fs * 3.0f, pos.x + width - st.FramePadding.x - textX);
    const ImVec2 size = ImGui::CalcTextSize(text, nullptr, false, wrap);
    const float height = std::max(size.y, fs) + st.FramePadding.y * 2.0f;
    ImDrawList* dl = w->DrawList;
    ImGui::PushID(text);
    // Only a message that does something is a button; a plain one is room on the panel, so a mouse test does not take
    // it for a control with no words (readability crawl b33, the Assets side bar).
    bool clicked = false;
    if (clickable) {
        clicked = ImGui::InvisibleButton("##message", ImVec2(width, height));
        uiprobe::noteName(text);
    } else {
        ImGui::Dummy(ImVec2(width, height));
    }
    ImGui::PopID();
    const bool lit = clickable && ImGui::IsItemHovered();
    dl->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height), colour(status, lit ? 0.28f : 0.14f), st.FrameRounding);
    dl->AddRectFilled(pos, ImVec2(pos.x + bar, pos.y + height), colour(status), st.FrameRounding, ImDrawFlags_RoundLeft);
    // The status icon keeps its colour in both icon themes: here the colour is the message's kind.
    dl->AddText(iconFont, fs, ImVec2(pos.x + bar + st.FramePadding.x, pos.y + st.FramePadding.y), colour(status), g.s);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(textX, pos.y + st.FramePadding.y), ImGui::GetColorU32(ImGuiCol_Text), text, nullptr, wrap);
    if (lit) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return clicked;
}

bool wrappedRow(const char* text) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (w->SkipItems || !text) return false;
    const float wrap = std::max(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 3.0f);
    const ImVec2 size = ImGui::CalcTextSize(text, nullptr, false, wrap);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushID(text);
    const bool clicked = ImGui::Selectable("##wrappedRow", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
                                           ImVec2(0.0f, size.y));
    ImGui::PopID();
    w->DrawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(), pos, ImGui::GetColorU32(ImGuiCol_Text), text, nullptr, wrap);
    return clicked;
}

void hint(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void hintf(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    hint(buf);
}

void textEllipsis(const char* text, float width) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (w->SkipItems || !text) return;
    const float avail = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
    const ImVec2 full = ImGui::CalcTextSize(text);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    // In a row aligned with AlignTextToFramePadding, the text sits that much lower.
    const ImVec2 at(pos.x, pos.y + w->DC.CurrLineTextBaseOffset);
    ImGui::Dummy(ImVec2(std::min(full.x, avail), full.y));
    ImGui::RenderTextEllipsis(w->DrawList, at, ImVec2(at.x + avail, at.y + full.y), at.x + avail, text, nullptr, &full);
    if (full.x > avail && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) gui::setTooltip("%s", text);
}

void emptyState(Icon ic, const char* what, const char* why) {
    // IntelliJ's empty state: centred in the free area, a big quiet icon, what is missing, then why and what to do,
    // in a readable column (not one long line across a wide panel).
    const float fs = ImGui::GetFontSize();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float width = std::clamp(avail.x - fs * 2.0f, fs * 8.0f, fs * 34.0f);
    ImFont* font = ImGui::GetFont();
    std::vector<std::pair<const char*, const char*>> lines; // the why, word-wrapped to the column
    for (const char* t = why ? why : ""; *t;) {
        const char* end = t + std::strlen(t);
        const char* nl = std::strchr(t, '\n');
        const char* stop = nl ? nl : end;
        const char* cut = font->CalcWordWrapPosition(fs, t, stop, width);
        if (cut <= t) cut = stop;
        lines.emplace_back(t, cut);
        t = cut;
        while (*t == ' ' || *t == '\n') ++t;
    }
    const float iconH = ic.code ? fs * 2.6f : 0.0f;
    const float lineH = ImGui::GetTextLineHeightWithSpacing();
    const float blockH = iconH + lineH * (1.4f + float(lines.size()));
    const float top = avail.y > blockH * 2.0f ? std::round((avail.y - blockH) * 0.35f) : fs * 0.6f;
    ImGui::Dummy(ImVec2(0.0f, top));
    const float left = ImGui::GetCursorPosX();
    auto centred = [&](float w) { ImGui::SetCursorPosX(left + std::max(0.0f, std::round((avail.x - w) * 0.5f))); };
    if (ic.code) {
        ImFont* f = gui::imFont(fontFor(ic.set));
        const Utf8 g = utf8(ic);
        const float big = fs * 2.0f;
        const float iw = f->CalcTextSizeA(big, FLT_MAX, 0.0f, g.s).x;
        centred(iw);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddText(f, big, at, colour(Colour::Muted), g.s);
        ImGui::Dummy(ImVec2(iw, iconH));
    }
    centred(ImGui::CalcTextSize(what).x);
    ImGui::TextUnformatted(what);
    ImGui::Dummy(ImVec2(0.0f, fs * 0.2f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
    for (const auto& [from, to] : lines) {
        centred(font->CalcTextSizeA(fs, FLT_MAX, 0.0f, from, to).x);
        ImGui::TextUnformatted(from, to);
    }
    ImGui::PopStyleColor();
    gap();
}

void resizeHandle(const char* id, float* height, float minHeight, float maxHeight) {
    const float fs = ImGui::GetFontSize();
    const float w = std::max(ImGui::GetContentRegionAvail().x, fs);
    const float h = std::max(4.0f, std::round(fs * 0.35f));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(w, h));
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
    if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsItemActive() && height) *height = std::clamp(*height + ImGui::GetIO().MouseDelta.y, minHeight, maxHeight);
    const float cy = std::round(pos.y + h * 0.5f);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x + w * 0.45f, cy), ImVec2(pos.x + w * 0.55f, cy),
                                        hot ? colour(Colour::Lilac) : ImGui::GetColorU32(ImGuiCol_Separator), 2.0f);
    tip("Drag to make it taller or shorter.");
}

} // namespace khy::ui
