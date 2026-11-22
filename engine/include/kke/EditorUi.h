#pragma once

#include <cstdint>
#include <string>
#include <string_view>

struct ImFont;
struct ImDrawList;
struct ImVec2;

namespace kke::ui {

// The look of the developer UI and the live editor (ED4, docs/EDITOR.md):
// the kk theme and four more to choose from (Theme below; night and plum panels, violet fills, lilac highlights,
// colourful icons, white text), Inter for text and Fira Code for code (other
// text faces in setTextFace),
// and four icon fonts (Font Awesome Free solid and regular, Material
// Icons, Nerd Fonts symbols) with every icon named in kke/EditorIcons.h
// and kke/EditorIconsNerd.h. The widgets below take an icon and a tooltip
// for every control: an editor where each button says what it does when
// the mouse rests on it.

enum class Colour : uint8_t; // below

// Which icon set an icon comes from.
enum class IconSet : uint8_t { Solid, Regular, Material, Nerd };
// An icon: its set and code.
struct Icon {
    IconSet set = IconSet::Solid;
    uint32_t code = 0; // 0: no icon
};

// The activity bar's icon size in pixels (16 at scale 1, codicons' own grid).
// Draw Font::Bar at exactly this size: any other size scales the baked
// glyphs and blurs them.
float barIconSize();

// The fonts the editor uses.
enum class Font : uint8_t {
    // "Text" is the text face (setTextFace): Inter by default.
    Ui,        // text + Font Awesome solid + codicons (the default font)
    Regular,   // text + Font Awesome regular
    Material,  // text + Material Icons
    Nerd,      // text + Nerd Fonts symbols
    Heading,   // text larger and heavier (Inter SemiBold, Noto Sans Bold) + Font Awesome solid + codicons
    Code,      // Fira Code + Font Awesome solid + codicons (console, scripts, values)
    Bar,       // Nerd Fonts symbols alone, baked at the size the activity bar draws them
               // (barIconSize()): one texel per pixel, so they stay sharp
    Big,       // Noto Sans Bold, 2.6 times the text, ASCII only: the frame-rate readout (kke/FpsCounter.h)
    Count
};

// The panels' text font: Inter (the default, an interface face drawn to be
// easy to read at small sizes), Fira Code or Noto Sans. Code, values and the
// console are always Fira Code. Set it before setup(); the editor's settings
// keep the choice (kke/EditorShell.h). Noto Sans fills the letters the
// chosen face lacks.
enum class TextFace : uint8_t { Inter, FiraCode, NotoSans };
void setTextFace(TextFace face);
TextFace textFace();

// The editor's colours and shape. Kreative Kompas is the engine's own look
// (the default); the others are for people who would rather have something
// else: the same look on a light background, the neutral light and dark
// greys most programs ship, and a square grey one like a 1990s desktop.
// Every Colour below keeps its meaning in every theme, so code that asks for
// ui::colour(...) follows the theme without knowing about it. setTheme
// applies at once when the editor is running; the editor's settings keep the
// choice (kke/EditorShell.h) and KKE_EDITOR_THEME=<id> overrides it for a run.
enum class Theme : uint8_t { KreativeKompas, KreativeKompasLight, StandardLight, StandardDark, Retro, Count };
void setTheme(Theme which);
Theme theme();
const char* themeName(Theme which); // "Standard Dark"
const char* themeId(Theme which);   // "kk", "kk-light", "light", "dark", "retro"
Theme themeFromId(std::string_view id); // an unknown id is Kreative Kompas
// A theme's colour as sRGB hex (0xRRGGBB), whichever theme is in use.
uint32_t themeHex(Theme which, Colour token);

// Called by DebugUi when the ImGui context is made, before the font atlas
// is built. `scale` is the content scale (the 15 px text and every size
// with it). `linear`: the swapchain encodes sRGB, so colours are
// converted to linear (see DebugUi.cpp). A missing font file falls back
// to ImGui's built-in font with a warning, and its icons draw as '?'.
void setup(float scale, bool linear);
ImFont* font(Font f);
ImFont* fontFor(IconSet set);
// ImGui::PushFont at the size the font was loaded for (pair with ImGui::PopFont).
// Since ImGui 1.92 a font has no size of its own and PushFont asks for one.
void pushFont(ImFont* f);
inline void pushFont(Font f) { pushFont(font(f)); }
// The right edge of the space widgets fill, in the units ImGui::SameLine(x)
// takes: SameLine(contentRight() - w) puts a w-wide item against that edge.
float contentRight();
// A stroked line the way the editor's drawings mean it: whole-number
// coordinates name a pixel, as they do for rectangles. A level or upright
// line is drawn on whole pixels (sharp at any thickness, the extra
// thickness shared over both sides); a slanted one runs through pixel
// centres. ImGui 1.93 took the hidden half-pixel shift out of
// ImDrawList::AddLine, so custom drawing goes through this instead.
void line(ImDrawList* dl, const ImVec2& a, const ImVec2& b, uint32_t colour, float thickness = 1.0f);

// The brand colours as ImGui colours (ImU32), already converted when the
// swapchain needs it: pass them to draw lists and PushStyleColor.
//
// Colour has one meaning each (docs/EDITOR.md "Colours"), and colour is
// never the only sign: an icon or a word says the same.
//   Night, Plum, Panel        backgrounds: bars, panels, raised (dark in the
//                             dark themes, light in the light ones)
//   Violet, Lilac, Neon       the accent: fills, highlights, focus
//   Orange                    the brand's icon colour (an icon with no kind)
//   Mist, Muted               text, normal and dimmed
//   Good, Bad, Warn, Info     status: success, error, warning, information
//   Cyan, Magenta, Teal, Lime, Periwinkle, Slate
//                             kinds of things (camera, lights, models, files...),
//                             so a tree reads at a glance
enum class Colour : uint8_t {
    Night, Plum, Panel, Violet, Lilac, Neon, Orange, Mist, Muted, Good, Bad,
    Warn, Info, Cyan, Magenta, Teal, Lime, Periwinkle, Slate, Count
};
// A theme colour as a 32-bit value, with opacity.
uint32_t colour(Colour c, float alpha = 1.0f);
// Any colour, packed as ImGui packs IM_COL32 (red in the low byte): the
// macro has C casts in it, which -Wold-style-cast reports in C++. Not
// converted for an sRGB swapchain, like IM_COL32.
constexpr uint32_t rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a = 255) { return (a << 24) | (b << 16) | (g << 8) | r; }
// Any colour given as sRGB 0..1 (as a picker or a screen shows it), converted
// the same way: for swatches of what the game shows (kke/EditorLook.h).
uint32_t srgb(float r, float g, float b, float alpha = 1.0f);

// An icon as UTF-8 (for labels in the icon's own font; at most 4 bytes + 0).
struct Utf8 { char s[5]; };
Utf8 utf8(Icon icon);

// A window title with a solid icon or a codicon (ui::icons::nf::Cod*, merged
// into the default font): "<icon>  Name###Name". The id stays
// "###Name", so code that finds the window (ImGui::SetWindowPos) uses that.
std::string title(Icon icon, const char* name);

// The colour the widgets below draw their icon in until popIconTint()
// (orange when none is pushed): a status or kind colour, ui::colour(...).
void pushIconTint(uint32_t tint);
void popIconTint();

// The icon alone, inline, in its font and orange (or `tint`).
void icon(Icon icon, uint32_t tint = 0);
// The tooltip of the last item, shown after the mouse rests on it.
// Every widget below calls it; use it after plain ImGui calls too.
void tip(const char* text);

// A longer tooltip for the last item: what it is (one line, white) and an
// explanation under it (dimmed, wrapped), plus an optional shortcut.
void explain(const char* what, const char* explanation, const char* shortcut = nullptr);
// ImGui::SetItemTooltip with a format, counted by the tooltip audit.
#if defined(__GNUC__) || defined(__clang__)
// Shows a tooltip for the last item.
void itemTip(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#else
// Shows a tooltip for the last item.
void itemTip(const char* fmt, ...);
#endif
// The last item shows a tooltip the caller draws itself (ImGui::BeginTooltip
// when hovered, a canvas that names what is under the mouse): tells the
// tooltip audit (kke/TooltipAudit.h) it has one.
void hasTip();

// Widgets: an icon (in orange), an optional label (white) and a tooltip
// (required: nullptr or "" is an assert in debug builds). The label may
// carry "##id" to keep ids unique.
bool button(Icon icon, const char* label, const char* tooltip);
bool iconButton(Icon icon, const char* id, const char* tooltip); // square, icon only
bool toggle(Icon icon, const char* label, bool* value, const char* tooltip); // lit when on
// The same with the longer tooltip of explain() instead of the one-line one.
bool toggle(Icon icon, const char* label, bool* value, const char* what, const char* why, const char* shortcut = nullptr);
bool iconButton(Icon icon, const char* id, const char* what, const char* why, const char* shortcut = nullptr);
bool selectable(Icon icon, const char* label, bool selected, const char* tooltip);
bool treeNode(Icon icon, const char* label, bool defaultOpen, const char* tooltip); // TreePop() when true
bool menuItem(Icon icon, const char* label, const char* shortcut, bool selected, const char* tooltip);
bool beginMenu(Icon icon, const char* label, const char* tooltip); // EndMenu() when true
void heading(Icon icon, const char* text); // a section title in the heading font
// A "name: value" row of the inspector: the name dimmed with its tooltip.
void field(const char* name, const char* value, const char* tooltip);

} // namespace kke::ui
