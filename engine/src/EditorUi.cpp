#include "kke/EditorUi.h"

#include "kke/Log.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <vector>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <string>
#include <system_error>

namespace kke::ui {

namespace {

std::array<ImFont*, size_t(Font::Count)> g_fonts{};
bool g_linear = false;

// The brand, as sRGB hex (kk palette: night, plum, violet, lilac, neon,
// orange, mist). Text is mist on night and plum; violet is for fills with
// white text on them, lilac for small highlights (checks, grabs, the
// selected tab's line), orange for icons only, never for text.
constexpr std::array<uint32_t, size_t(Colour::Count)> kHex = {
    0x0c0917, // Night
    0x1c1329, // Plum
    0x251a36, // Panel (raised: headers, hovered frames)
    0x5c398e, // Violet
    0xcca9ff, // Lilac
    0xbf4eff, // Neon
    0xf3941f, // Orange
    0xf4eefc, // Mist
    0xa89fb8, // Muted (dimmed text, 6.8:1 on plum)
    0x7ddc9a, // Good
    0xff7a8a, // Bad (errors)
    0xffc53d, // Warn (warnings: amber, kept apart from the brand orange)
    0x6cb6ff, // Info
    0x4fd1e8, // Cyan
    0xf472d0, // Magenta
    0x2ec4b6, // Teal
    0xb8e986, // Lime
    0x9fb0ff, // Periwinkle
    0xa8b3c7, // Slate
};

float toLinear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }

ImVec4 rgba(uint32_t hex, float a = 1.0f) {
    return ImVec4(float((hex >> 16) & 0xff) / 255.0f, float((hex >> 8) & 0xff) / 255.0f, float(hex & 0xff) / 255.0f, a);
}

constexpr const char* kDir = "assets/fonts/";

// Noto Sans: Latin with its extensions, Greek, Cyrillic, general
// punctuation, currency, arrows and maths operators.
constexpr ImWchar kTextRanges[] = { 0x0020, 0x024F, 0x0370, 0x03FF, 0x0400, 0x04FF, 0x2000, 0x206F,
                                    0x20A0, 0x20CF, 0x2190, 0x21FF, 0x2200, 0x22FF, 0 };
constexpr ImWchar kPuaRanges[] = { 0xE000, 0xF8FF, 0 };
// The Nerd Fonts blocks kke/EditorIconsNerd.h names (tools/editor/gen_icons.py NERD_BLOCKS).
constexpr ImWchar kNerdRanges[] = { 0xE0A0, 0xE0D7, 0xE300, 0xE3E3, 0xE5FA, 0xE6B7, 0xE700, 0xE8EF,
                                    0xEA60, 0xEC1E, 0xF300, 0xF381, 0xF400, 0xF533, 0 };

// Nerd Fonts' codicons (VS Code's icon set), U+EA60 to U+EC1E: no Font
// Awesome icon sits there, so they merge into the solid-icon fonts too.
constexpr ImWchar kCodiconRanges[] = { 0xEA60, 0xEC1E, 0 };

TextFace g_face = TextFace::Inter;
float g_barIconPx = 16.0f;
std::vector<uint32_t> g_iconTints; // pushIconTint's stack

// The icon colour now, faded like text inside BeginDisabled().
uint32_t iconTint() {
    const uint32_t c = g_iconTints.empty() ? colour(Colour::Orange) : g_iconTints.back();
    return ImGui::GetColorU32(ImGui::ColorConvertU32ToFloat4(c));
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

void theme(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(10, 8);
    s.FramePadding = ImVec2(8, 4);
    s.CellPadding = ImVec2(6, 3);
    s.ItemSpacing = ImVec2(8, 6);
    s.ItemInnerSpacing = ImVec2(6, 4);
    s.IndentSpacing = 18;
    s.ScrollbarSize = 12;
    s.ScrollbarPadding = 3; // the thin grab ImGui drew before 1.92.3 made this a setting (its default is 2)
    s.GrabMinSize = 10;
    s.WindowBorderSize = 1;
    s.ChildBorderSize = 1;
    s.PopupBorderSize = 1;
    s.FrameBorderSize = 0;
    s.TabBorderSize = 0;
    s.WindowRounding = 6;
    s.ChildRounding = 4;
    s.FrameRounding = 4;
    s.PopupRounding = 6;
    s.ScrollbarRounding = 6;
    s.GrabRounding = 4;
    s.TabRounding = 4;
    s.TabBarOverlineSize = 2;
    // A tab shows its close cross when the mouse is on it, selected or not
    // (ImGui 1.91.9 made a selected tab's cross always show; a docked group
    // already has one cross at its right end for the tab in front).
    s.TabCloseButtonMinWidthSelected = 0.0f;
    s.DockingSeparatorSize = 2;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    s.SeparatorTextBorderSize = 2;
    s.ScaleAllSizes(scale);

    const uint32_t night = kHex[0], plum = kHex[1], panel = kHex[2], violet = kHex[3], lilac = kHex[4], orange = kHex[6], mist = kHex[7], muted = kHex[8];
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = rgba(mist);
    c[ImGuiCol_TextDisabled] = rgba(muted);
    c[ImGuiCol_WindowBg] = rgba(plum, 0.97f);
    c[ImGuiCol_ChildBg] = rgba(plum, 0.0f);
    c[ImGuiCol_PopupBg] = rgba(0x140e20, 0.98f);
    c[ImGuiCol_Border] = rgba(violet, 0.55f);
    c[ImGuiCol_BorderShadow] = rgba(night, 0.0f);
    c[ImGuiCol_FrameBg] = rgba(night);
    c[ImGuiCol_FrameBgHovered] = rgba(0x2a1d3e);
    c[ImGuiCol_FrameBgActive] = rgba(0x3a2856);
    c[ImGuiCol_TitleBg] = rgba(night);
    c[ImGuiCol_TitleBgActive] = rgba(0x2a1a45);
    c[ImGuiCol_TitleBgCollapsed] = rgba(night, 0.8f);
    c[ImGuiCol_MenuBarBg] = rgba(night);
    c[ImGuiCol_ScrollbarBg] = rgba(night, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = rgba(violet, 0.6f);
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(violet);
    c[ImGuiCol_ScrollbarGrabActive] = rgba(lilac);
    c[ImGuiCol_CheckMark] = rgba(lilac);
    c[ImGuiCol_SliderGrab] = rgba(lilac, 0.85f);
    c[ImGuiCol_SliderGrabActive] = rgba(lilac);
    c[ImGuiCol_Button] = rgba(violet, 0.55f);
    c[ImGuiCol_ButtonHovered] = rgba(violet);
    c[ImGuiCol_ButtonActive] = rgba(0x6f45ab);
    c[ImGuiCol_Header] = rgba(violet, 0.75f);
    c[ImGuiCol_HeaderHovered] = rgba(violet, 0.45f);
    c[ImGuiCol_HeaderActive] = rgba(violet);
    c[ImGuiCol_Separator] = rgba(violet, 0.5f);
    c[ImGuiCol_SeparatorHovered] = rgba(lilac, 0.7f);
    c[ImGuiCol_SeparatorActive] = rgba(lilac);
    c[ImGuiCol_ResizeGrip] = rgba(violet, 0.35f);
    c[ImGuiCol_ResizeGripHovered] = rgba(lilac, 0.7f);
    c[ImGuiCol_ResizeGripActive] = rgba(lilac);
    c[ImGuiCol_Tab] = rgba(night);
    c[ImGuiCol_TabHovered] = rgba(violet);
    c[ImGuiCol_TabSelected] = rgba(panel);
    c[ImGuiCol_TabSelectedOverline] = rgba(lilac);
    c[ImGuiCol_TabDimmed] = rgba(night);
    c[ImGuiCol_TabDimmedSelected] = rgba(plum);
    c[ImGuiCol_TabDimmedSelectedOverline] = rgba(violet);
    c[ImGuiCol_DockingPreview] = rgba(lilac, 0.45f);
    c[ImGuiCol_DockingEmptyBg] = rgba(night, 0.0f);
    c[ImGuiCol_PlotLines] = rgba(lilac);
    c[ImGuiCol_PlotLinesHovered] = rgba(orange);
    c[ImGuiCol_PlotHistogram] = rgba(lilac, 0.85f);
    c[ImGuiCol_PlotHistogramHovered] = rgba(orange);
    c[ImGuiCol_TableHeaderBg] = rgba(panel);
    c[ImGuiCol_TableBorderStrong] = rgba(violet, 0.6f);
    c[ImGuiCol_TableBorderLight] = rgba(violet, 0.3f);
    c[ImGuiCol_TableRowBg] = rgba(night, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = rgba(mist, 0.03f);
    c[ImGuiCol_TextLink] = rgba(lilac);
    c[ImGuiCol_TextSelectedBg] = rgba(violet, 0.65f);
    c[ImGuiCol_DragDropTarget] = rgba(orange);
    c[ImGuiCol_NavCursor] = rgba(lilac);
    c[ImGuiCol_NavWindowingHighlight] = rgba(lilac, 0.7f);
    c[ImGuiCol_NavWindowingDimBg] = rgba(night, 0.5f);
    c[ImGuiCol_ModalWindowDimBg] = rgba(night, 0.6f);
}

// Draws an icon and a label over the item just submitted (an empty-labelled
// button, selectable or tree node), starting `x` from its left edge.
void overlay(Icon ic, const char* label, float x, ImU32 textColour) {
    const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
    ImFont* f = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    const float y = std::round((mn.y + mx.y - fs) * 0.5f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float at = mn.x + x;
    if (ic.code) {
        const Utf8 g = utf8(ic);
        dl->AddText(f, fs, ImVec2(at, y), iconTint(), g.s);
        at += f->CalcTextSizeA(fs, FLT_MAX, 0.0f, g.s).x + ImGui::GetStyle().ItemInnerSpacing.x;
    }
    const char* end = ImGui::FindRenderedTextEnd(label);
    if (end != label) dl->AddText(f, fs, ImVec2(at, y), textColour, label, end);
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
float barIconSize() { return g_barIconPx; }
TextFace textFace() { return g_face; }

void setup(float scale, bool linear) {
    g_linear = linear;
    g_fonts.fill(nullptr);
    const float px = std::round(15.0f * scale);
    // The text face first; Noto Sans merged after fills what it lacks
    // (ImGui keeps the first font's glyph for a code point).
    const char* textFile = g_face == TextFace::Inter ? "Inter-Regular.ttf" : g_face == TextFace::FiraCode ? "FiraCode-Regular.ttf" : "NotoSans-Regular.ttf";
    const char* headFile = g_face == TextFace::Inter ? "Inter-SemiBold.ttf" : g_face == TextFace::FiraCode ? "FiraCode-Regular.ttf" : "NotoSans-Bold.ttf";
    if (!exists(textFile)) textFile = "NotoSans-Regular.ttf";
    if (!exists(headFile)) headFile = "NotoSans-Bold.ttf";
    const float textPx = g_face == TextFace::FiraCode ? std::round(px * 0.95f) : px;
    auto make = [&](Font which, const char* file, float size, const char* iconFile, const ImWchar* iconRanges, float iconScale, float offsetY,
                    bool codicons) {
        ImFont* f = addText(file, size, kTextRanges);
        if (f && std::string(file).rfind("NotoSans", 0) != 0) mergeText("NotoSans-Regular.ttf", size);
        if (f && iconFile) mergeIcons(iconFile, size, iconRanges, iconScale, offsetY);
        // VS Code's own icons (Nerd Fonts' codicons) in the main fonts too,
        // so window titles and tabs can use them.
        if (f && codicons) mergeIcons("SymbolsNerdFontMono-Regular.ttf", size, kCodiconRanges, 1.0f, 0.0f);
        g_fonts[size_t(which)] = f;
    };
    // The first font added is ImGui's default.
    make(Font::Ui, textFile, textPx, "fa-solid-900.ttf", kPuaRanges, 0.9f, 0.0f, true);
    make(Font::Regular, textFile, textPx, "fa-regular-400.ttf", kPuaRanges, 0.9f, 0.0f, false);
    make(Font::Material, textFile, textPx, "MaterialIcons-Regular.ttf", kPuaRanges, 1.15f, 0.12f, false);
    make(Font::Nerd, textFile, textPx, "SymbolsNerdFontMono-Regular.ttf", kNerdRanges, 1.0f, 0.0f, false);
    make(Font::Heading, headFile, std::round(px * 1.2f), "fa-solid-900.ttf", kPuaRanges, 0.9f, 0.0f, true);
    make(Font::Code, "FiraCode-Regular.ttf", std::round(px * 0.95f), "fa-solid-900.ttf", kPuaRanges, 0.9f, 0.0f, true);
    // Codicons are drawn on a 16-pixel grid: at 16 px (times the UI scale)
    // their lines land on whole pixels.
    g_barIconPx = std::round(16.0f * scale);
    if (g_fonts[size_t(Font::Ui)]) g_fonts[size_t(Font::Bar)] = addIcons("SymbolsNerdFontMono-Regular.ttf", g_barIconPx, kNerdRanges);
    static constexpr ImWchar kAscii[] = { 0x0020, 0x007E, 0 };
    g_fonts[size_t(Font::Big)] = addText("NotoSans-Bold.ttf", std::round(px * 2.6f), kAscii);
    if (!g_fonts[size_t(Font::Ui)]) {
        ImFontConfig fallback;
        fallback.SizePixels = std::round(13.0f * scale);
        ImGui::GetIO().Fonts->AddFontDefault(&fallback);
    }
    theme(scale);
}

ImFont* font(Font f) {
    ImFont* got = g_fonts[size_t(f)];
    return got ? got : ImGui::GetFont();
}

void pushFont(ImFont* f) { ImGui::PushFont(f, f ? f->LegacySize : 0.0f); }

float contentRight() { return ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x; }

void line(ImDrawList* dl, const ImVec2& a, const ImVec2& b, uint32_t colour, float thickness) {
    // Exactly equal on purpose: call sites pass the same expression twice for an axis-aligned line.
    if (a.x == b.x) dl->AddLineV(a.x, std::min(a.y, b.y), std::max(a.y, b.y), colour, thickness, ImDrawFlags_StrokeCenterBiased);
    else if (a.y == b.y) dl->AddLineH(std::min(a.x, b.x), std::max(a.x, b.x), a.y, colour, thickness, ImDrawFlags_StrokeCenterBiased);
    else dl->AddLine(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x + 0.5f, b.y + 0.5f), colour, thickness);
}

ImFont* fontFor(IconSet set) {
    switch (set) {
    case IconSet::Solid: return font(Font::Ui);
    case IconSet::Regular: return font(Font::Regular);
    case IconSet::Material: return font(Font::Material);
    case IconSet::Nerd: return font(Font::Nerd);
    }
    return font(Font::Ui);
}

uint32_t colour(Colour c, float alpha) {
    ImVec4 v = rgba(kHex[size_t(c)], alpha);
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

std::string title(Icon ic, const char* name) {
    IM_ASSERT((ic.set == IconSet::Solid || (ic.set == IconSet::Nerd && ic.code >= 0xEA60 && ic.code <= 0xEC1E)) &&
              "window titles use the default font: solid icons and codicons only");
    return std::string(utf8(ic).s) + "  " + name + "###" + name;
}

void pushIconTint(uint32_t tint) { g_iconTints.push_back(tint); }
void popIconTint() {
    IM_ASSERT(!g_iconTints.empty() && "popIconTint without pushIconTint");
    if (!g_iconTints.empty()) g_iconTints.pop_back();
}

void icon(Icon ic, uint32_t tint) {
    pushFont(fontFor(ic.set));
    ImGui::PushStyleColor(ImGuiCol_Text, tint ? tint : iconTint());
    ImGui::TextUnformatted(utf8(ic).s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

namespace {
int g_quietTips = 0; // > 0: the widget's own tip is left out (an explain() follows it)
} // namespace

void tip(const char* text) {
    IM_ASSERT(text && *text && "every editor control says what it does");
    if (g_quietTips > 0) return;
    if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", text);
}

void explain(const char* what, const char* explanation, const char* shortcut) {
    IM_ASSERT(what && *what && "every editor control says what it does");
    if (!what || !*what || !ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || !ImGui::BeginTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
    ImGui::TextUnformatted(what);
    if (shortcut && *shortcut) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour(Colour::Lilac)), "%s", shortcut);
    }
    if (explanation && *explanation) {
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, colour(Colour::Muted));
        ImGui::TextUnformatted(explanation);
        ImGui::PopStyleColor();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

bool button(Icon ic, const char* label, const char* tooltip) {
    pushFont(fontFor(ic.set));
    const ImGuiStyle& st = ImGui::GetStyle();
    const ImVec2 inner = contentSize(ic, label);
    ImGui::PushID(label);
    const bool pressed = ImGui::Button("##button", ImVec2(inner.x + st.FramePadding.x * 2.0f, inner.y + st.FramePadding.y * 2.0f));
    ImGui::PopID();
    overlay(ic, label, st.FramePadding.x, ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PopFont();
    tip(tooltip);
    return pressed;
}

bool iconButton(Icon ic, const char* id, const char* tooltip) {
    pushFont(fontFor(ic.set));
    const float side = ImGui::GetFrameHeight();
    ImGui::PushID(id);
    const bool pressed = ImGui::Button("##icon", ImVec2(side, side));
    ImGui::PopID();
    const Utf8 g = utf8(ic);
    const float w = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, g.s).x;
    overlay(ic, "", std::round((side - w) * 0.5f), 0);
    ImGui::PopFont();
    tip(tooltip);
    return pressed;
}

bool toggle(Icon ic, const char* label, bool* value, const char* tooltip) {
    const bool on = value && *value;
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, colour(Colour::Violet));
    else ImGui::PushStyleColor(ImGuiCol_Button, colour(Colour::Night));
    const bool iconOnly = ImGui::FindRenderedTextEnd(label) == label;
    const bool pressed = iconOnly ? iconButton(ic, label, tooltip) : button(ic, label, tooltip);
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
    const bool pressed = ImGui::Selectable("##row", selected, 0, ImVec2(0.0f, ImGui::GetFontSize()));
    ImGui::PopID();
    overlay(ic, label, 0.0f, ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PopFont();
    tip(tooltip);
    return pressed;
}

bool treeNode(Icon ic, const char* label, bool defaultOpen, const char* tooltip) {
    pushFont(fontFor(ic.set));
    const ImGuiStyle& st = ImGui::GetStyle();
    ImGui::PushID(label);
    const bool open = ImGui::TreeNodeEx("##node", (defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0) | ImGuiTreeNodeFlags_SpanAvailWidth);
    ImGui::PopID();
    // The arrow takes a font size plus the padding either side (ImGui's TreeNodeBehavior).
    overlay(ic, label, ImGui::GetFontSize() + st.FramePadding.x * 2.0f, ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PopFont();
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
void drawMenuIcon(Icon ic, ImVec2 itemMin, float itemHeight) {
    if (!ic.code) return;
    const float fs = ImGui::GetFontSize();
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), fs, ImVec2(itemMin.x, std::round(itemMin.y + (itemHeight - fs) * 0.5f)), iconTint(), utf8(ic).s);
}
} // namespace

bool menuItem(Icon ic, const char* label, const char* shortcut, bool selected, const char* tooltip) {
    pushFont(fontFor(ic.set));
    float w = 0.0f;
    const std::string text = roomForIcon(ic, label, &w);
    const bool pressed = ImGui::MenuItem(text.c_str(), shortcut, selected);
    drawMenuIcon(ic, ImGui::GetItemRectMin(), ImGui::GetItemRectSize().y);
    ImGui::PopFont();
    tip(tooltip);
    return pressed;
}

bool beginMenu(Icon ic, const char* label, const char* tooltip) {
    pushFont(fontFor(ic.set));
    float w = 0.0f;
    const std::string text = roomForIcon(ic, label, &w);
    const bool open = ImGui::BeginMenu(text.c_str());
    drawMenuIcon(ic, ImGui::GetItemRectMin(), ImGui::GetItemRectSize().y);
    ImGui::PopFont();
    if (!open) tip(tooltip);
    return open;
}

void heading(Icon ic, const char* text) {
    pushFont(font(Font::Heading));
    if (ic.code) {
        // The heading font has the solid icons in it at its own size.
        if (ic.set == IconSet::Solid) {
            ImGui::PushStyleColor(ImGuiCol_Text, iconTint());
            ImGui::TextUnformatted(utf8(ic).s);
            ImGui::PopStyleColor();
        } else {
            icon(ic);
        }
        ImGui::SameLine();
    }
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

void field(const char* name, const char* value, const char* tooltip) {
    ImGui::TextDisabled("%s", name);
    tip(tooltip);
    ImGui::SameLine();
    pushFont(font(Font::Code));
    ImGui::TextUnformatted(value);
    ImGui::PopFont();
}

} // namespace kke::ui
