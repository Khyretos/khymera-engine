#pragma once

#include <cstdint>
#include <string>

struct ImFont;

namespace kke::ui {

// The look of the developer UI and the live editor (ED4, docs/EDITOR.md):
// the kk theme (night and plum panels, violet fills, lilac highlights,
// orange icons, white text), Noto Sans for text and Fira Code for code,
// and four icon fonts (Font Awesome Free solid and regular, Material
// Icons, Nerd Fonts symbols) with every icon named in kke/EditorIcons.h
// and kke/EditorIconsNerd.h. The widgets below take an icon and a tooltip
// for every control: an editor where each button says what it does when
// the mouse rests on it.

enum class IconSet : uint8_t { Solid, Regular, Material, Nerd };
struct Icon {
    IconSet set = IconSet::Solid;
    uint32_t code = 0; // 0: no icon
};

enum class Font : uint8_t {
    Ui,        // Noto Sans + Font Awesome solid (the default font)
    Regular,   // Noto Sans + Font Awesome regular
    Material,  // Noto Sans + Material Icons
    Nerd,      // Noto Sans + Nerd Fonts symbols
    Heading,   // Noto Sans Bold, larger, + Font Awesome solid
    Code,      // Fira Code + Font Awesome solid (console, scripts, values)
    Count
};

// Called by DebugUi when the ImGui context is made, before the font atlas
// is built. `scale` is the content scale (the 15 px text and every size
// with it). `linear`: the swapchain encodes sRGB, so colours are
// converted to linear (see DebugUi.cpp). A missing font file falls back
// to ImGui's built-in font with a warning, and its icons draw as '?'.
void setup(float scale, bool linear);
ImFont* font(Font f);
ImFont* fontFor(IconSet set);

// The brand colours as ImGui colours (ImU32), already converted when the
// swapchain needs it: pass them to draw lists and PushStyleColor.
enum class Colour : uint8_t { Night, Plum, Panel, Violet, Lilac, Neon, Orange, Mist, Muted, Good, Bad };
uint32_t colour(Colour c, float alpha = 1.0f);

// An icon as UTF-8 (for labels in the icon's own font; at most 4 bytes + 0).
struct Utf8 { char s[5]; };
Utf8 utf8(Icon icon);

// A window title with a solid icon: "<icon>  Name###Name". The id stays
// "###Name", so code that finds the window (ImGui::SetWindowPos) uses that.
std::string title(Icon icon, const char* name);

// The icon alone, inline, in its font and orange (or `tint`).
void icon(Icon icon, uint32_t tint = 0);
// The tooltip of the last item, shown after the mouse rests on it.
// Every widget below calls it; use it after plain ImGui calls too.
void tip(const char* text);

// Widgets: an icon (in orange), an optional label (white) and a tooltip
// (required: nullptr or "" is an assert in debug builds). The label may
// carry "##id" to keep ids unique.
bool button(Icon icon, const char* label, const char* tooltip);
bool iconButton(Icon icon, const char* id, const char* tooltip); // square, icon only
bool toggle(Icon icon, const char* label, bool* value, const char* tooltip); // lit when on
bool selectable(Icon icon, const char* label, bool selected, const char* tooltip);
bool treeNode(Icon icon, const char* label, bool defaultOpen, const char* tooltip); // TreePop() when true
bool menuItem(Icon icon, const char* label, const char* shortcut, bool selected, const char* tooltip);
bool beginMenu(Icon icon, const char* label, const char* tooltip); // EndMenu() when true
void heading(Icon icon, const char* text); // a section title in the heading font
// A "name: value" row of the inspector: the name dimmed with its tooltip.
void field(const char* name, const char* value, const char* tooltip);

} // namespace kke::ui
