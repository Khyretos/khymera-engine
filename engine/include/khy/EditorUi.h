#pragma once

#include "khy/Gui.h"
#include "khy/PanelEdges.h"
#include "khy/Printf.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>


namespace khy::ui {

// The look of the developer UI and the live editor (ED4, docs/EDITOR.md):
// the kk theme and four more to choose from (Theme below; night and plum panels, violet fills, lilac highlights,
// colourful icons, white text), Inter for text and Fira Code for code (other
// text faces in setTextFace),
// and the icon fonts (Tabler Icons outline and filled, the editor's own;
// Material Icons; Nerd Fonts symbols for file types and weather) with every
// icon named in khy/EditorIcons.h and khy/EditorIconsNerd.h. The widgets below take an icon and a tooltip
// for every control: an editor where each button says what it does when
// the mouse rests on it.

enum class Colour : uint8_t; // below

// Which icon set an icon comes from.
enum class IconSet : uint8_t { Tabler, TablerFilled, Material, Nerd };
// An icon: its set and code.
struct Icon {
    IconSet set = IconSet::Tabler;
    uint32_t code = 0; // 0: no icon
};

// The activity bar's icon size in pixels (22 at scale 1).
// Draw Font::Bar at exactly this size: any other size scales the baked
// glyphs and blurs them.
float barIconSize();

// The fonts the editor uses.
enum class Font : uint8_t {
    // "Text" is the text face (setTextFace): Inter by default.
    Ui,        // text + Tabler Icons outline (the default font)
    Filled,    // text + Tabler Icons filled
    Material,  // text + Material Icons
    Nerd,      // text + Nerd Fonts symbols
    Heading,   // text larger and heavier (Inter SemiBold, Noto Sans Bold) + Tabler Icons outline
    Code,      // Fira Code + Tabler Icons outline (console, scripts, values)
    Bar,       // Tabler Icons outline alone, baked at the size the activity bar draws them
               // (barIconSize()): one texel per pixel, so they stay sharp
    Big,       // Noto Sans Bold, 2.6 times the text, ASCII only: the frame-rate readout (khy/FpsCounter.h)
    Count
};

// The panels' text font: Inter (the default, an interface face drawn to be
// easy to read at small sizes), Fira Code or Noto Sans. Code, values and the
// console are always Fira Code. Set it before setup(); the editor's settings
// keep the choice (khy/EditorShell.h). Noto Sans fills the letters the
// chosen face lacks.
enum class TextFace : uint8_t { Inter, FiraCode, NotoSans };
// Picks the panels' text face (before setup()).
void setTextFace(TextFace face);
// The panels' text face in use.
TextFace textFace();

// The editor's colours and shape. Khymera is the engine's own look (the
// default), matching its website: black and greys with orange, or white and
// light greys with purple. The others are for people who would rather have
// something else: Kreative Kompas (the studio's violet, dark and light), the
// neutral light and dark greys most programs ship, and Classic, one square
// grey look like a 1990s desktop.
// Every Colour below keeps its meaning in every theme, so code that asks for
// ui::colour(...) follows the theme without knowing about it. setTheme
// applies at once when the editor is running; the editor's settings keep the
// choice (khy/EditorShell.h) and KHY_EDITOR_THEME=<id> overrides it for a run.
enum class Theme : uint8_t { Khymera, KhymeraLight, KreativeKompas, KreativeKompasLight, StandardLight, StandardDark, Classic, Count };
// Switches the editor's theme, at once when it is running.
void setTheme(Theme which);
// The theme in use.
Theme theme();
const char* themeName(Theme which); // "Standard Dark"
const char* themeId(Theme which);   // "khymera", "khymera-light", "kk", "kk-light", "light", "dark", "classic"
Theme themeFromId(std::string_view id); // an unknown id is Khymera; "retro" (its old id) is Classic
// A theme's colour as sRGB hex (0xRRGGBB), whichever theme is in use.
uint32_t themeHex(Theme which, Colour token);

// Called by DebugUi when the ImGui context is made, before the font atlas
// is built. `scale` is the content scale (the 15 px text and every size
// with it). `linear`: the swapchain encodes sRGB, so colours are
// converted to linear (see DebugUi.cpp). A missing font file falls back
// to ImGui's built-in font with a warning, and its icons draw as '?'.
void setup(float scale, bool linear);
// One of the loaded fonts (after setup()).
gui::Font* font(Font f);
// The font that holds that icon set's icons.
gui::Font* fontFor(IconSet set);
// ImGui::PushFont at the size the font was loaded for (pair with ImGui::PopFont).
// Since ImGui 1.92 a font has no size of its own and PushFont asks for one.
void pushFont(gui::Font* f);
// The same by Font.
inline void pushFont(Font f) { pushFont(font(f)); }
// The right edge of the space widgets fill, in the units gui::sameLine(x)
// takes: SameLine(contentRight() - w) puts a w-wide item against that edge.
float contentRight();
// A stroked line the way the editor's drawings mean it: whole-number
// coordinates name a pixel, as they do for rectangles. A level or upright
// line is drawn on whole pixels (sharp at any thickness, the extra
// thickness shared over both sides); a slanted one runs through pixel
// centres. ImGui 1.93 took the hidden half-pixel shift out of
// ImDrawList::AddLine, so custom drawing goes through this instead.
void line(gui::DrawList dl, const glm::vec2& a, const glm::vec2& b, uint32_t colour, float thickness = 1.0f);
// Every tree's guide lines (Kees 19 Dec 16:09 NL: "everything that is a tree view ... should have the indicator lines
// ... and of course the icon centred next to the lines"): white as the text at 55%, never violet on the violet panels.
uint32_t treeLineColour();
// Draws one row's guide lines (khy/PanelEdges.h edges::treeRows says which): column d's line at x = left + d * indent,
// from the row's top to its bottom (to its middle on a parent's last row), and a dash at midY from the row's own column
// to endX, a small gap before its arrow, icon or tick box, so the icon sits centred on the dash's height.
// tools/ci/check_panel_style.py fails a tree drawn by depth that does not call this (or draw its lines in
// treeLineColour, as the Scene and Project trees do).
void treeGuide(gui::DrawList dl, const gui::edges::TreeRow& row, float left, float indent, float top, float bottom, float midY, float endX);

// The brand colours as ImGui colours (uint32_t), already converted when the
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
// the same way: for swatches of what the game shows (khy/EditorLook.h).
uint32_t srgb(float r, float g, float b, float alpha = 1.0f);

// An icon as UTF-8 (for labels in the icon's own font; at most 4 bytes + 0).
struct Utf8 { char s[5]; };
// The icon's character as UTF-8.
Utf8 utf8(Icon icon);
// A Tabler outline icon's filled twin (icons::tbf, the same shape solid), or the icon itself when it has none: how a
// control shows that it is on (toggle() does it by itself).
Icon filled(Icon icon);

// A window title with a Tabler outline icon (ui::icons::tb, merged into the
// default font): "<icon>  Name###Name". The id stays
// "###Name", so code that finds the window (ImGui::SetWindowPos) uses that.
std::string title(Icon icon, const char* name);
// The icon a window's title starts with: "<icon>  Name###Name" (title()) or a tab drawn as its icon alone
// ("<icon>###Name", a narrow tab row); "" when it starts with no icon. Never any of the "###" id after it.
std::string titleIcon(const char* windowName);

// The colour the widgets below draw their icon in until popIconTint()
// (orange when none is pushed): a status or kind colour, ui::colour(...).
void pushIconTint(uint32_t tint);
// Goes back to the icon colour pushed before (orange when none).
void popIconTint();
// Draws icons in exactly `colour`, whatever the icon theme, until forceIconColour(0): for a colour that is the message
// (the assistant's connection: green, yellow, red).
void forceIconColour(uint32_t colour);
// A bar of bare icons: buttons with no box or edge, a faint orange one under the pointer, until popFlatButtons().
void pushFlatButtons();
void popFlatButtons(); // ends pushFlatButtons
// The pointer is on the current window (a bar) but on none of its buttons, fields or menus.
bool pointerOnEmptyBar();
// In a menu bar: the items after this sit on a line whose top is `y` (window coordinates).
void startLineAt(float y);

// The icon alone, inline, in its font and orange (or `tint`).
void icon(Icon icon, uint32_t tint = 0);
void iconExact(Icon icon, uint32_t colour); // in exactly this colour whatever the icon theme: a colour the user picked
// An icon `size` pixels high (a header's big icon), as one item of that size; `exact`: the colour as given, as iconExact.
void iconSized(Icon icon, uint32_t tint, float size, bool exact = false);
// The tooltip of the last item, shown after the mouse rests on it.
// Every widget below calls it; use it after plain ImGui calls too.
void tip(const char* text);

// A colour field: the colour's numbers as 0-1, 0-255 or a hex code (one choice for every colour field, a chip after the
// field switches it and the editor keeps it, colourNotation()), and the swatch opens the picker. colourEdit3 is a colour
// with no alpha (a light's colour: its strength is the intensity); colourEdit4 has a real alpha (A, or the last two hex
// digits). Set the width first (gui::setNextItemWidth) as for any field. True when it changed.
bool colourEdit3(const char* id, float* rgb, int extraFlags = 0);
// The same with alpha.
bool colourEdit4(const char* id, float* rgba, int extraFlags = 0);
void colourChip(bool alpha);     // the chip alone, on the same line after a colour field (colourEdit3/4 draw it themselves)
int colourNotation();            // 0: 0-1, 1: 0-255, 2: hex
// Sets how every colour field shows its numbers (0: 0-1, 1: 0-255, 2: hex); the editor keeps it.
void setColourNotation(int mode);

// A longer tooltip for the last item: what it is (one line, white) and an
// explanation under it (dimmed, wrapped), plus an optional shortcut.
void explain(const char* what, const char* explanation, const char* shortcut = nullptr);
// The tooltip of a docked panel's tab ("###Output" or a whole window name): what the panel is and what it is for.
// ImGui draws the tabs itself, so they are kept here and shown by tabTips(), which the editor calls once a frame.
void tabTip(const char* windowId, const char* what, const char* explanation);
// Shows the tooltip of the panel tab under the mouse (the editor calls it once a frame).
void tabTips();
// A window (its id) that a person floated with its tab menu's "Float this panel" this run: the editor's panel sweep
// leaves it floating (G706 r1).
bool floatedByPerson(unsigned windowId);
// Search Everything (158-40i): point at one named part of a panel. The next ui::section, ui::explain or ui::fieldLabel
// drawn with that name (any case, "##id" ignored) opens (a section), scrolls into view and is outlined for a couple of
// seconds; a name no panel draws within five seconds is dropped. An empty name clears it.
void reveal(const char* name);
// The item just drawn takes part in reveal()/pulse() under `name` (a list row, a tile): scrolled to and outlined when asked for.
void revealItem(const char* name);
// The Assistant's pointer (ui::point, U2) can find this part by `name`: a Scene tree row by its object's name, drawn at
// min..max (screen pixels). Panels need nothing: their tab is found by its name and all of a panel by "<name> panel".
void pointable(const char* name, const glm::vec2& min, const glm::vec2& max);
// The same, pulsing for `seconds` (1 to 3) instead of a steady outline: the AI's "here it is" (task 236, khy/AiTools.h pulse).
void pulse(const char* name, double seconds);
// The name ui::reveal is waiting for, or "" (tests).
const char* revealing();
// The assistant's pointer ("Show me"): a glowing frame, an arrow and a bubble with `note` on the control
// whose visible name (or else tooltip) best fits `name`, any case. It stays until the person clicks the
// control or the bubble, presses Escape, or two minutes pass. Only what is drawn can be pointed at: a
// control in a closed panel or menu is NotFound after five seconds (open its panel first).
enum class PointState { None, Waiting, Shown, NotFound, Done };
// Points at the control that best fits `name`, with `note` in the bubble.
void point(const char* name, const char* note = nullptr);
// Where the last point() is: waiting for the control, shown, not found or done.
PointState pointState();
const std::string& pointedAt(); // the name of the control it found
// The names of the controls drawn last frame (what can be pointed at now); starts listing after the first call.
void watchControls();
// The names of the controls drawn last frame (after watchControls()).
const std::vector<std::string>& controlsOnScreen();
// The last item's tooltip starts with this icon (a control the caller draws itself; the widgets here do it already).
void tipIcon(Icon icon);
// ImGui::SetItemTooltip with a format, counted by the tooltip audit.
#if defined(__GNUC__) || defined(__clang__)
// Shows a tooltip for the last item.
void itemTip(const char* fmt, ...) KHY_PRINTF(1, 2);
#else
// Shows a tooltip for the last item.
void itemTip(const char* fmt, ...);
#endif
// The last item shows a tooltip the caller draws itself (ImGui::BeginTooltip
// when hovered, a canvas that names what is under the mouse): tells the
// tooltip audit (khy/TooltipAudit.h) it has one.
void hasTip();

// Widgets: an icon (in orange), an optional label (white) and a tooltip
// (required: nullptr or "" is an assert in debug builds). The label may
// carry "##id" to keep ids unique.
bool button(Icon icon, const char* label, const char* tooltip);
// How wide button(icon, label) is: to line buttons up on the right.
float buttonWidth(Icon icon, const char* label);
bool iconButton(Icon icon, const char* id, const char* tooltip); // square, icon only
float iconButtonSide(Icon icon); // the width of iconButton(icon, ...): the icon font's frame height, more than the text's at large text sizes
bool toggle(Icon icon, const char* label, bool* value, const char* tooltip); // lit when on
// The same with the longer tooltip of explain() instead of the one-line one.
bool toggle(Icon icon, const char* label, bool* value, const char* what, const char* why, const char* shortcut = nullptr);
// The icon-only button with the longer tooltip of explain().
bool iconButton(Icon icon, const char* id, const char* what, const char* why, const char* shortcut = nullptr);
// A row to pick, lit when `selected`; true when clicked.
bool selectable(Icon icon, const char* label, bool selected, const char* tooltip);
// Whether you are in a panel (docked or floating, or a popup it opened) rather than the middle view, and how thick a
// panel's outline is: the same for every panel (the one you are in differs by colour only).
bool panelFocused();
float panelEdgeWidth(bool focused); // that outline's thickness (focused: the panel you are in)
// An edge round every docked panel (call after the panels of the frame): brighter round the one with the focus.
void panelEdges();
bool treeNode(Icon icon, const char* label, bool defaultOpen, const char* tooltip); // TreePop() when true
// A menu entry with its shortcut text on the right; true when chosen.
bool menuItem(Icon icon, const char* label, const char* shortcut, bool selected, const char* tooltip);
[[nodiscard]] bool beginMenu(Icon icon, const char* label, const char* tooltip); // EndMenu() when true
void heading(Icon icon, const char* text); // a section title in the heading font
// A title over a list or a group (Kees 2026-11-24: "everything that is a title should be distinguishable"): the
// heading font, bold, on a tinted band the width of the column, so it never reads as one of the items under it.
void titleBand(Icon icon, const char* text);
// A card (R6, Kees 2026-11-25: "sections clearly separated"): what is drawn between beginCard and endCard sits in a framed
// box on its own background, a little in from the edges, so one part of a page reads apart from the next. Use it under
// a titleBand. `id` names the card on its window (its height is kept from the frame before, to draw the box first).
void beginCard(const char* id);
// Ends the card beginCard started.
void endCard();
// A "name: value" row of the inspector: the name dimmed with its tooltip.
void field(const char* name, const char* value, const char* tooltip);
// A small coloured label (a pill) on the line: "Game", "Not built", "3 errors". The colour backs up the text, never
// replaces it (colour-blind readers read the word), so always give it a word.
void badge(Icon icon, const char* text, Colour colour, const char* tooltip = nullptr);
// How wide badge() draws it, to line things up before drawing.
float badgeWidth(Icon icon, const char* text);
// Counts on a panel's own tab (Kees 2026-11-24: "not the 1 in brackets: a badge"): a red badge with the errors and
// a yellow one with the warnings, drawn on the tab of the window begun last (docked) or its title bar. Give the window
// a title made with tabTitle() so its tab has room for them. Zero counts draw nothing.
std::string tabTitle(const char* title, const char* id, int errors, int warnings);
// A count as a clickable filled badge on the line (the status bar's errors and warnings): the icon and the number on
// `colour`, muted and outlined when it is 0. True when clicked.
bool countButton(Icon icon, int count, Colour colour, const char* id, const char* tooltip);
// Draws the error and warning badges on the tab of the window begun last (see tabTitle).
void tabBadges(int errors, int warnings);
// An (i) after a readout or setting: hover it for what the value means and how to change it (Kees 2026-11-24:
// "every number gets a plain label and an explanation, no magic numbers").
void info(const char* what, const char* how = nullptr);

// ---------------------------------------------------------------- the rule book's helpers
// docs/editor-ui-guidelines.md: how every panel is laid out. Use these and
// the rules hold without thinking about them.

// The icon theme (rule 11), next to the colour themes: Monochrome (the
// default, Kees 2026-11-23) draws every icon in the text colour (white on the
// dark themes), the look of every proof picture; Colourful tints icons by kind
// and status. Settings keeps the choice (iconTheme in prefs.json);
// KHY_EDITOR_ICONS=colour|mono overrides it for a run, and a picture run
// (KHY_SHOTS) is always Monochrome. prefs.json can recolour icons too, see
// setIconOverrides below.
enum class IconTheme : uint8_t { Monochrome, Colourful, Count };
// Switches the icon theme.
void setIconTheme(IconTheme which);
// The icon theme in use.
IconTheme iconTheme();
const char* iconThemeName(IconTheme which); // "Monochrome"
const char* iconThemeId(IconTheme which);   // "colour", "mono"
IconTheme iconThemeFromId(std::string_view id); // an unknown id is Monochrome
// The colour an icon is drawn in: `tint` (0: the brand's icon colour) in
// Colourful, the text colour in Monochrome. Code that draws an icon itself
// (a draw list, a canvas) takes its colour from here so the theme reaches it.
uint32_t iconColour(uint32_t tint = 0);
// A theme colour's name as data uses it ("Orange", "Cyan"); false for an unknown name.
const char* colourName(Colour c);
// The theme colour of that name into `out`; false for an unknown name.
bool colourFromName(std::string_view name, Colour* out);
// Icon colours from data (prefs.json "iconColours", docs/EDITOR.md): `mono` is
// Monochrome's one colour (0: the text colour); `tints` recolours, in
// Colourful, every icon drawn in that theme colour (Orange: the brand's icon
// colour). Both keep the icon's own opacity. Empty: the theme's own.
struct IconOverrides {
    uint32_t mono = 0;
    std::vector<std::pair<Colour, uint32_t>> tints;
};
// Sets the icon colours from data (the editor applies prefs.json at start); {} goes back to the theme's own.
void setIconOverrides(IconOverrides overrides);
// The icon colours from data in use now.
const IconOverrides& iconOverrides();
// "#RRGGBB" or "#RRGGBBAA" as a packed colour (sRGB as written, like rgba()); false when it isn't one.
[[nodiscard]] bool parseHexColour(std::string_view text, uint32_t* out);

// How much room the layout leaves (rule 9): Normal breathes, Compact puts
// more on screen (smaller paddings, spacing, indent and gaps between the big
// areas; nothing moves). density in prefs.json, KHY_EDITOR_DENSITY=normal|compact.
enum class Density : uint8_t { Normal, Compact, Count };
// Switches the density.
void setDensity(Density which);
// Text size (Settings > Text size): 1 is normal, 0.8 to 2 allowed. Scales every font and spacing at once, live,
// so a panel looks the same, only bigger (Kees 2026-11-23: graphs and text that can be made bigger).
void setTextZoom(float zoom);
// The text size in use (1 is normal).
float textZoom();
float clampTextZoom(float zoom); // 0.8..2, NaN gives 1
// The density in use.
Density density();
const char* densityName(Density which); // "Compact"
const char* densityId(Density which);   // "normal", "compact"
Density densityFromId(std::string_view id); // an unknown id is Normal
// The gap between the big areas (side bar, middle, inspector, bottom panel):
// they are islands, not one surface cut by lines (VS Code's modern UI).
float islandGap();

// The next widget fills the rest of the line, less `reserve` pixels for
// something after it on the same line (rule 1).
void fillNext(float reserve = 0.0f);
// The space between two groups: twice the space inside one (rule 5).
void gap();

// A foldable section (rule 3): a full-width header with a quiet fill, a
// chevron, the icon, the name in sentence case and on the right an optional
// short summary ("4 nodes", "2 errors"). The open state is remembered.
// True when open: draw the content, then endSection() (which indents and
// leaves the gap after it).
bool section(Icon icon, const char* title, bool defaultOpen, const char* tooltip, const char* summary = nullptr);
// Ends an open section: call it only when section() returned true.
void endSection();
// A section that closes itself at the end of the scope, for a panel body with
// early returns: `ui::Section sec(icon, "Prefab", true, tip); if (!sec) return;`.
class Section {
public:
    Section(Icon icon, const char* title, bool defaultOpen, const char* tooltip, const char* summary = nullptr)
        : m_open(section(icon, title, defaultOpen, tooltip, summary)) {}
    ~Section() {
        if (m_open) endSection();
    }
    Section(const Section&) = delete;
    Section& operator=(const Section&) = delete;
    // True while the section is open (draw its content).
    explicit operator bool() const { return m_open; }

private:
    bool m_open;
};

// Property rows (rule 1): a label column (a third of the width, 7 to 14
// font sizes) and a value column that takes the rest. prop() starts a row
// and makes the next widget fill its cell. False from beginProps: don't
// call prop() or endProps().
[[nodiscard]] bool beginProps(const char* id);
// Starts a row: its name with the tooltip in the label column; the next widget fills the value cell.
void prop(const char* name, const char* tooltip);
// Ends the rows beginProps started.
void endProps();

// Two columns when the panel is wide enough for two of `minColumnFonts`
// font sizes each, else one column with the second part under the first
// (rule 2). `firstShare`: the first column's share of the width at the
// start; the line between them can be dragged. Always pair with endSplit().
void beginSplit(const char* id, float minColumnFonts = 24.0f, float firstShare = 0.4f);
void splitNext(); // to the second column (or a gap, when stacked)
// Ends beginSplit's columns.
void endSplit();
bool splitIsWide(); // inside beginSplit: two columns now

// A tile you pick (rule 4): a tool, a view, a mode. A rounded fill at rest,
// lighter under the mouse, lit with an accent bar on its leading edge when
// it is the open one; the name and one muted line under it (cut with "..."
// and whole in the tooltip; the line wraps to two in a narrow panel). True when clicked.
bool tile(Icon icon, const char* name, const char* what, bool selected, const char* tooltip);
// Tiles in a grid that fills the width (rule 1): as many columns as fit tiles of at least minTileFonts font
// sizes, one at a time. tileGridNext() before each tile. Ends with endTileGrid() only when begin returned true.
// A toolbar field's name before it (rule 6: the label leads, it never trails the value as ImGui's default does):
// inlineLabel("Grid"); then the widget with a "##" label. sameLineIfFits(width) keeps the next item on this
// row only when that much room is left, so a long toolbar wraps instead of running off the panel (rule 7).
void inlineLabel(const char* text);
// A field's name in a column of its own on the left (a third of the width, 6 to 12 font sizes, as beginProps), then
// the next widget, given a "##" label, fills the rest of the line (rule 6: names lead, values start on one edge).
void fieldLabel(const char* text);
// The names column of fieldLabel in font sizes, so a panel whose own grid has a draggable column line (the Inspector)
// lines its other fields up with it. 0 (the default) goes back to a third of the width. Set it, draw, set it back to 0.
void setFieldLabelColumn(float fonts);
// Keeps the next item on this line when `nextWidth` pixels are left, else starts a new line.
void sameLineIfFits(float nextWidth);
// Starts a grid of tiles (see tile above); at most `maxColumns` across.
[[nodiscard]] bool beginTileGrid(const char* id, float minTileFonts = 14.0f, int maxColumns = 4);
// Moves to the next cell of the grid, before each tile.
void tileGridNext();
// Ends the grid (only when beginTileGrid returned true).
void endTileGrid();

// A message that wraps (rule 7): an icon for its kind, the text wrapped to
// the panel, a tinted background. `status`: Bad, Warn, Info or Good. True
// when clicked (a problem that goes to what it is about lights under the mouse
// when `clickable`).
bool message(Colour status, const char* text, bool clickable = false);
// A table row's text that wraps inside its cell instead of being cut, as a
// selectable row spanning every column; true when clicked (rule 7).
bool wrappedRow(const char* text);
// A short explanation in muted text, wrapped to the panel.
void hint(const char* text);
// hint() with printf formatting (rule 7: a long line of numbers wraps too).
void hintf(const char* fmt, ...)
#if defined(__GNUC__)
    KHY_PRINTF(1, 2)
#endif
    ;
// One line of text cut with "..." to `width` (0: the rest of the line),
// the whole text in the tooltip when it was cut.
void textEllipsis(const char* text, float width = 0.0f);
// An empty panel (rule 12): what is missing and why, in one sentence each;
// one or two ui::button calls follow.
void emptyState(Icon icon, const char* what, const char* why);
// A thin bar under a graph or a preview that drags `height` between
// `minHeight` and `maxHeight` (rule 8: graphs can be made bigger).
void resizeHandle(const char* id, float* height, float minHeight, float maxHeight);

} // namespace khy::ui
