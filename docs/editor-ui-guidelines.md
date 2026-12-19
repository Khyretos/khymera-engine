# The editor UI rule book

How every panel, tool and window of the live editor is laid out. One rule
book, so the editor feels like one program and not forty panels that each
found their own way. Every rule names the helper in `khy/EditorUi.h` that
does it for you: use the helper and the rule holds without thinking about
it. A panel that needs something the helpers can't do adds a helper here,
it doesn't hand-roll a one-off.

Kees, 2026-11-23: "make the UI a cohesive experience, make it feel
connected, make everything feel reasonable, and also intuitive."

## Sources

Ideas only, no code was copied from any of these. Each rule below says
which source it comes from.

| Key | Source | Licence / kind |
|---|---|---|
| **KR** | Jakub Krehel, *skills* (better-layout, better-ui, better-typography, better-colors, better-accessibility, better-interface), <https://github.com/jakubkrehel/skills>, commit 672ae44a (2026-11-18) | MIT, design guidance |
| **VSC** | Lee Murray, "Modernizing the VS Code UI", Visual Studio Code blog, 2026-10-15, <https://code.visualstudio.com/blogs/2026/10/15/modern-ui>; default theme refresh: <https://github.com/microsoft/vscode/issues/293405> | blog post, product idea |
| **IJ-L** | JetBrains, IntelliJ Platform UI Guidelines, "Layout", <https://plugins.jetbrains.com/docs/intellij/layout.html> | guidelines |
| **IJ-E** | JetBrains, IntelliJ Platform UI Guidelines, "Empty state", <https://plugins.jetbrains.com/docs/intellij/empty-state.html> | guidelines |
| **IJ-N** | JetBrains, IntelliJ IDEA help, "New UI", <https://www.jetbrains.com/help/idea/new-ui.html> | product idea |
| **U-CO** | Unity Editor Design System, "Content organization", <https://unityeditordesignsystem.unity.com/patterns/content-organization> | guidelines |
| **U-FO** | Unity Editor Design System, "Foldout", <https://unityeditordesignsystem.unity.com/components/foldout> | guidelines |
| **GD** | Godot Engine, the Inspector dock (sections of properties, a label column and a value column that fills the rest), <https://docs.godotengine.org/en/stable/tutorials/editor/inspector_dock.html> | product idea |

## 1. Fill the width

**A panel uses all the width it is given.** No fixed-width column with
empty space beside it, no field that stops halfway while the panel goes
on. Narrow panels stack, wide panels split (rule 2). (Kees 2026-11-23;
KR better-layout "Hold structure until it breaks"; GD.)

- Property rows: `ui::beginProps(id)` ... `ui::prop("Name", "tooltip")`
  then the widget ... `ui::endProps()`. A label column (a third of the
  width, between 7 and 14 font sizes) and a value column that takes the
  rest; every widget after `prop()` fills its cell. Labels are left
  aligned and the values share one left edge (IJ-L "Always left-align
  labels", GD).
- A lone widget that should stretch: `ui::fillNext()` before it.
- Never `setNextItemWidth(fs * N)` for a field that sits in a panel's
  main area. Fixed widths are fine only for small things that have a
  natural size: a number box beside a slider, a search box in a toolbar.
- Lists, trees and tables take the whole width (IJ-L).

## 2. Split wide panels in two

**When a panel is wider than about two readable columns, it shows two
columns instead of one long thin one.** The common split is "list on the
left, the picked thing on the right" (master and detail) or "settings on
the left, preview or graph on the right". (Kees 2026-11-23; IJ-L allows
two columns, never more.)

- `ui::beginSplit(id, minColumnFonts)` / `ui::splitNext()` /
  `ui::endSplit()`: two columns when the panel is at least
  `2 * minColumnFonts` font sizes wide, one column (the second under the
  first) when it isn't. The split line can be dragged and the share is
  remembered.
- Never put unrelated controls to the right of a list (IJ-L).

## 3. Sections, not loose text

**Content is grouped under section headers you can fold.** A header has
a background, a chevron, an icon, a name in sentence case, and on the
right a short summary or count ("4 nodes", "2 errors"). A heading
followed by a paragraph of dim text is not a section. (Kees 2026-11-23
"Why aren't they collapsible? Why do they look like loose text?"; U-FO;
U-CO; VSC "removed all-caps labels".)

- `if (ui::section(icon, "Name", defaultOpen, "tooltip", "summary")) {
  ...; ui::endSection(); }`. The open state is remembered per panel.
- A body with early returns uses the scope form, which closes itself:
  `ui::Section sec(icon, "Name", true, tip); if (!sec) return;`.
- State that changes ("not saved", a count, the prefab's name) goes in
  the summary on the right, never in the title: the title is the key
  the open state is kept under.
- Sentence case, never ALL CAPS (VSC).
- Content under a section is indented one step (rule 6); nested
  sections indent one more step, at most three levels deep (U-FO allows
  six; three is the limit for an editor panel).
- High-traffic controls (Play, Save, the picked node's values) are never
  folded away (U-FO).
- A small group of 2 to 5 fields that must always be visible gets a
  plain header (`ui::heading`) instead of a fold (U-CO).

## 4. Controls look like controls

**Anything you can press has a shape: a fill, a border or a place in a
toolbar.** Text that looks like the text beside it does not read as a
button. A list of tools is a list of tiles, not a list of headings.
(KR better-layout "Keep controls distinct from content"; Kees 2026-11-23
"text without backgrounds, without indicators ... is noise".)

- Tools, views and modes: `ui::tile(icon, "Name", "one-line what",
  selected, "tooltip")`. A rounded tile with a resting fill, a hover
  fill, and when it is the open one a lit fill plus an accent bar on its
  leading edge (the VS Code and IntelliJ selected-row mark). The
  description is one muted line inside the tile, cut with "..." and
  shown in full in the tooltip (rule 7).
- Toggles are lit when on (`ui::toggle`), with the same fill everywhere.
- One primary action per view; more than three secondary actions go in
  a menu (KR better-layout "One primary action per view").
- A badge or label that isn't a button never looks like one (KR).

## 5. Group with space

**Space separates groups first, a background second, a line last.** The
gap between groups is at least twice the gap inside one. (KR
better-layout "Group with space, not lines"; U-CO "Always parse grouped
contents by 8 px"; IJ-L insets.)

- Inside a group: the style's item spacing (6 px Normal, 4 px Compact).
- Between groups and after a section: `ui::gap()` (2x item spacing).
- Separator lines only in dense data: tables, long lists of settings.
  Never a line and a big gap for the same split.

## 6. One set of edges

**Everything in a panel starts on the same left edge, and each level of
nesting moves in by the same step.** (KR better-layout "Align to shared
edges"; U-FO 15 px per level.)

- One indent step: the style's indent (18 px at scale 1, 14 px Compact).
- Icons sit in a fixed slot before their label so labels line up even
  when one row has no icon.
- Numbers are right-aligned in tables; text is left-aligned (KR).
- A field's name comes before it, never after its value (ImGui's
  default puts it after, so "0.00 Floor 0.00 Depth" reads as pairs the
  wrong way round). In a form: `ui::prop`; in a toolbar:
  `ui::inlineLabel("Floor")` then the widget with a `##` label. A
  checkbox keeps its name after the box. `ui::sameLineIfFits(width)`
  wraps a long toolbar to the next row instead of off the panel.

**Scroll bars sit on the panel's edge; dividers run across it** (Kees 19 Dec: "the scroll bar should be tied to the
corner always ... If you have a divider, make it ... almost get to the end"). Nothing to do in a panel: `gui::beginChild`
grows a borderless scrolled part that reaches the panel's right side (or fills the rest) over the padding there, and
`gui::separator` spans the panel's width, half the padding in (khy/PanelEdges.h). A part with its own border (the
Assistant's chat, Output) keeps the padding round the border. Never call `ImGui::BeginChild` or `ImGui::Separator`
directly or set a scroll bar's size or colours in a panel: `tools/ci/check_panel_style.py` refuses it.

**Every border is one pixel** (Kees 19 Dec: "the borders of all of the windows ... 1 pixel wide"). The theme sets each
border back to 1 after scaling (`bordersOnePixel`: at twice the size ImGui made them 2), a panel's outline is 1
(`ui::panelEdgeWidth`), and a pushed border size is 0 or 1, never more (the error note's red edge too).

**The Scene view's toolbar strip is panel grey**, the theme's WindowBg, not the black of the gaps (Kees 19 Dec: "black
on black").

**Every tree shows its guide lines** (Kees 19 Dec: "the lines are very important for me ... and the icon centred next
to the lines"). `gui::treeNode` gets them from the theme (DrawLinesToNodes). A list drawn as a tree by hand (bones,
animation states, files) takes each row's lines from `gui::edges::treeRows(depths)` and draws them with `ui::treeGuide`:
a line under the parent's icon, a dash at the row's middle that stops a small gap before its icon. The check fails a
row stepped in by depth with no lines.

ImGui draws those theme lines only to child *tree nodes*. Plain rows under an open node (the Clip Viewer's clips under
"Used by the game", a model's materials, a folder's textures or files, a JSON group's fields) call
`gui::treeLeafItem()` after the row's item, or `gui::treeLeafLine(rowStart)` for a row drawn by hand, so the node's
line runs down to them and a dash reaches each one (Kees 19 Dec: "a lot of tabbed rows and not the connecting lines").
`tools/ci/check_panel_style.py` (rule 7) fails a tree node whose body has neither; a node that only folds a form or a
table says "a section, not a tree list" on its line, and one whose rows come from a function says "rows draw their
lines in <function>".

## 7. Wrap, don't clip

**No message is ever cut off at the panel's edge.** Warnings, errors,
hints and explanations wrap. Something that has to stay on one line
(a file name in a tight row) ends in "..." and the whole text is in its
tooltip. (Kees 2026-11-23 "warnings that were overflowing"; KR
better-layout "Hint at hidden content", better-typography "Truncate with
a way back".)

- `ui::message(ui::Colour::Warn, "text")`: a wrapped callout with the
  status icon and a tinted background, for errors, warnings, info and
  success. Colour is never the only sign: the icon says the same.
- `ui::hint("text")`: wrapped muted text, for a short explanation.
- `ui::textEllipsis("text", width)`: one line, "..." and a tooltip.
- `gui::textWrapped` / `pushTextWrapPos(0)` for anything else longer
  than a few words.

## 8. A calm canvas

**The scene, the graph or the code in the middle is the work: the chrome
around it stays quiet.** Only the tools you opened are shown; help text
lives in tooltips or folded sections; colour is spent on meaning, not
decoration. (Kees 2026-11-23 "your creative work should not be bothered";
VSC "reduce distractions ... so your work remains the focus"; IJ-N
"reduce visual complexity ... progressively disclose complex
functionality".)

- Long explanations: in the tooltip (`ui::explain`), or in a section
  that starts closed. Not as a paragraph above the controls.
- Panels the view doesn't need stay closed; a tool opens when you pick
  it.
- Graphs and previews can be made bigger: their height follows the
  panel, or they have a drag handle (`ui::resizeHandle`). The graphs'
  look stays as it is.

## 9. Islands and density

**Big areas (side bar, middle, inspector, bottom panel) are separate
islands with a small gap between them, not one surface cut by lines.**
Two densities: Normal (room to breathe) and Compact (more on screen).
(VSC islands and Layout Density; IJ-N compact mode "reduced heights for
toolbars and tool window headers, scaled-down spacings and paddings".)

- Settings > Density: Normal or Compact (`density` in prefs.json,
  `KHY_EDITOR_DENSITY=normal|compact` for one run). Compact reduces
  paddings, spacing, the indent step and the island gap; nothing moves.
- Panels never hard-code paddings: they read the style, so both
  densities work.

## 10. Type

**Three sizes: the heading font for section and panel titles, the text
font for everything else, the code font for code and values.** No other
sizes, no bold to make a group (U-CO). (KR better-typography "Fewer
fonts, sizes and weights", "Use a type scale with semantic names"; IJ-N
uses Inter, as we do.)

- Numbers that change (timers, frame times, counts) are in the code
  font so the digits don't jump (KR "Tabular numbers on changing
  values").
- Sentence case everywhere (VSC).
- **Text size is a setting** (Settings > Text size, 80 to 200%; Ctrl+=,
  Ctrl+- and Ctrl+0 like VS Code's zoom; `textZoom` in prefs.json,
  `KHY_EDITOR_ZOOM=1.5` for one run). It scales every font and spacing
  at once, so sizes in code are font multiples (`gui::fontSize() * 8`),
  never pixels: a pixel width stays small when the text grows. Graphs
  keep their own wheel zoom on top.

## 11. Icons

**One icon set per toolbar, one meaning per colour, and the icon theme is
a setting.** (KR better-ui "One SVG, recolored per state", "Match icon
stroke to text weight"; VSC.)

- Settings > Icons: **Colourful** (icons tinted by kind and status, the
  default) or **Monochrome** (every icon white: the theme's text colour).
  `iconTheme` in prefs.json, `KHY_EDITOR_ICONS=colour|mono` for one run.
- **Proof pictures use Monochrome** (Kees 2026-11-23): every picture run
  (`KHY_SHOTS` set) starts in Monochrome unless `KHY_EDITOR_ICONS` says
  otherwise.
- Code draws icons through the helpers (`ui::icon`, `ui::button`,
  `ui::pushIconTint`...) or takes the colour from `ui::iconColour(c)`, so
  the icon theme reaches it. Status still shows in the text and the icon
  shape, never only in an icon's colour.

## 12. Empty states

**An empty panel says why it is empty and offers one or two actions to
fill it.** (IJ-E: "a reason, actions to fill the area, and a help link";
"No [entity] added."; at most two actions.)

- `ui::emptyState(icon, "No sound open", "what it is, one sentence")`
  then one or two `ui::button`s. It centres itself in the free area: a
  big quiet icon, the title, the reason in a readable column (never one
  line across a wide panel).

## 13. Speed

Helpers draw with no heap allocation per frame where they can, keep
their remembered state in ImGui's storage, and add no work to panels
that are closed. The editor stays at the frame budget with every panel
open (PERFORMANCE IS KEY).

## 14. Orange means state, violet means structure

**Selection, hover, focus and "on" are shades of the logo's orange;
bands, headers, edges and tabs are violet.** (Kees 2026-11-25: "the
purple on purple highlighting is not really doing it ... use shades of
the logo's orange to indicate and highlight stuff".) A picked row then
never looks like a section band, and what you are on stands out from
everything around it.

| State | Shade | Where it comes from |
|---|---|---|
| Under the mouse | orange at 16 % | `ImGuiCol_HeaderHovered` |
| Picked (selected) | orange at 34 % | `ImGuiCol_Header` |
| Being pressed | orange at 50 % | `ImGuiCol_HeaderActive` |
| Keyboard focus | solid orange outline | `ImGuiCol_NavCursor` |
| On (tick box, slider grab) | solid orange | `ImGuiCol_CheckMark`, `ImGuiCol_SliderGrab` |
| Selected text | orange at 40 % | `ImGuiCol_TextSelectedBg` |
| Where a drag will land | solid orange | `ImGuiCol_DragDropTarget` |
| The panel you are in | an orange edge round it, nothing sticking out above its tab | `ui::panelEdges()` |

- Rows use `gui::selectable`, or `ui::selectable`, which fills the
  whole row from edge to edge at its full height, with the text and
  icon centred in it. Never draw a smaller highlight of your own.
- No bar down a picked row's edge (Kees 2026-11-27): the orange fill is
  the whole mark.
- Colour-blind safe: orange and violet differ in lightness and on the
  blue-yellow axis, which is the axis that stays with protanopia and
  deuteranopia.
- Orange text stays rare: the shades are for fills and marks.
  Body text stays the theme's text colour on every shade.
- Folding arrows in trees are as big as the icons (`addArrow` at scale
  1, one font size, centred on the row) and drawn in the text colour.

## Checking a panel

For each panel, in this order (KR better-interface: foundations before
polish):

1. Does it fill the width at 1280, 1920 and 3840 wide? (rules 1, 2)
2. Is loose text grouped into sections or tiles? (3, 4)
3. Do all messages wrap? Does anything clip? (7)
4. One left edge, one indent step? (6)
5. Empty state? (12)
6. Both densities and both icon themes look right? (9, 11)
7. Before and after pictures (Monochrome icons) in the panel's row of
   the audit table below.

## Panel audit

| Panel | Findings | Fixed in |
|---|---|---|
| Tools side bar (Graph, Procedural) | headings with a dim paragraph under each, read as loose text (3, 4, 8) | editor UI overhaul round 1 |
| Sound Graph | fixed widths: node list 15 fonts, fields 11 fonts, the rest of the width empty (1, 2) | round 1 |
| Level | problems list clips long lines (7); toolbar names after their values (6) | round 1; round 2: names lead, toolbar wraps |
| Effects | fixed widths (1) | round 1 |
| Settings | no density, icon theme or text size row (9, 10, 11) | round 1 |
| Graph start page | text in a 42-font column, examples as loose rows (1, 4) | round 2: tiles in a grid, sections with counts |
| City | settings as a strip of label-right sliders above a square map (1, 2) | round 2: map left, Roads / Blocks / Brush / Picked block sections right |
| Behaviour, Cloth, Crowd, Hair, State Machine, Ragdolls, Terrain, Timeline, 2D, Voxels, WFC, World, Zones | "No ... here" as one long paragraph (12) | round 2: `ui::emptyState` |
| Inspector | name / value table with its own fold look; Generated by, Prefab, Interactions, Surfaces, Animation, State machine, Scripts were plain headings while the rest folded (3) | round 4: every section is `ui::section`, state in the summary |
| Timeline, City, Behaviour, World, WFC, 2D | widths in pixels (10) | round 2: font multiples |
| Lighting, Code, Export, Graph, Import, Interactions, Projects, Sound, Surfaces, Clip | warnings as one coloured line that ran off the panel (7) | round 2: `ui::message` (wraps, status bar and icon) |
| Scene tree, Watch, viewport, inspector icons | coloured glyphs drawn past the icon theme (9) | round 4: through `ui::iconColour`, white in Monochrome |
| UI tab | layer names ran under the buttons; side columns fixed (1, 7) | round 4: names clip to their column, columns a share of the width |
| Projects | counts as loose bullets, notes as a paragraph (3, 4) | round 4: sections with name / count rows, empty state |
| Welcome, Systems | stale "Phase 2" line and "Next phases" / "Coming in later phases" lists of editors that exist now; shortcuts glued to names (2, 4) | round 4: lists removed, Start is a table with a shortcut column |
| Look, Interactions popups | names after their fields (6) | round 4: `ui::inlineLabel` first |
| Docs, Zones, Prefabs panel, Wires, Level, Things, Sound Graph, Effects | ui-audit/AUDIT-my-panels.md | the N-Z thread |
| Things | fields named after their value; parts as tree headers with a trash icon (6, 3) | 158-40e: name column first, parts as `ui::section`, Remove inside |
| Start-up | Lighting opened in the bottom panel on every start (calm workspace) | round 5: opens when asked; open panels kept in prefs.json `panels` |
| Sound Graph, Effects curves | canvas fixed at 100%, curves 5 lines high (8) | round 5: wheel zoom 25-250% with its text; curves drag taller |
| 25 panels, every tooltip | long lines and tooltips ran off the panel or the screen (7) | round 5: `ui::hintf` / `textWrapped`; `gui::beginTooltip`, `setTooltip`, `ui::tip` wrap at 32 font sizes |
| Code tab, Problems, Path-trace, Clip Matching, Material look | Code: empty page as a heading and a 44-font paragraph (1, 12), "changed on disk" one line (7); Problems: fixed-width filter and module list, empty text hidden under the table (1, 12); Path-trace: loose sliders and ALL CAPS overlay (3, 10); Matching: bars, list and view stacked with fixed widths (2) | panel migration after round 2: emptyState, ui::message, wrapping toolbar with a filling filter, sections and property rows, split view |
