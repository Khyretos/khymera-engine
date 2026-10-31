# The live editor

KKE's editor runs inside the game. You open a project by playing it, and
the editor opens on top of the running game. The plan is in
[plans/backends-and-editor.md](plans/backends-and-editor.md) "The editor".
This page covers what works today.

## Opening it

Press **F2** in any developer build, or start the game with
`KKE_EDITOR=1`. Shipping builds leave the editor out, along with the
other developer panels.

What opens:

- **Menu bar**
  - **Panels** shows or hides the outliner, the inspector and every
    module's own developer panel.
  - **Layout** brings back the default layout, saves the layout on
    screen under a name, or loads a saved one.
  - **Play, pause and step** sit in the middle of the bar. The frame
    rate is on the right.
- **Outliner** lists what the game is made of right now, grouped by kind,
  with a name filter:
  - the camera and the look (mood, sky, exposure, shadows);
  - lights;
  - model instances;
  - physics bodies;
  - light probes and portals;
  - modules.
- **Inspector** shows the live values of whatever you picked in the
  outliner. Rest the mouse on a name to see what it means. The values
  are read-only for now; editing them and saving them back to files is
  the next step (ED3).

## Panels and layouts

Every panel docks:

- Drag a panel's tab onto another panel to tab them together.
- Drag it onto a screen edge to split the screen.
- The middle of the screen stays the game, and clicks there reach the
  game.

The first time the editor opens, it sets up a default layout:

- the outliner on the left;
- the inspector on the right;
- the other developer panels tabbed along the bottom.

The layout on screen is kept in `imgui.ini` next to the game. Layouts you
name go in your settings folder under `KreativeKompas/editor-layouts/`,
so every game can use them.

`KKE_EDITOR_SELECT=Sun` picks the first outliner row whose name contains
the text. Screenshots and tests use it.

## Look, icons and tooltips (kke/EditorUi.h)

The developer UI uses the kk theme:

- night and plum panels;
- violet fills with white text;
- lilac for small highlights (check marks, sliders, the selected tab's
  line);
- orange for icons only, never for text.

Text is Noto Sans, and code and values are Fira Code. There are four icon
sets, and every icon is named in `kke/EditorIcons.h` and
`kke/EditorIconsNerd.h`:

| Namespace | Set | Look up names at |
|---|---|---|
| `ui::icons::fa` | Font Awesome Free solid | fontawesome.com, Free, Solid |
| `ui::icons::far` | Font Awesome Free regular (outlines) | fontawesome.com, Free, Regular |
| `ui::icons::md` | Material Icons | fonts.google.com/icons |
| `ui::icons::nf` | Nerd Fonts symbols: file types, devicons, codicons, octicons, OS logos, powerline, weather | nerdfonts.com/cheat-sheet |

A name like `arrow-up` or `wb_sunny` becomes `ArrowUp` or `WbSunny`. For
example, `ui::icons::fa::Camera` or `ui::icons::nf::CodAdd`.

Every editor control takes an icon and a tooltip. In debug builds, a
control with no tooltip asserts.

```cpp
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"

namespace ui = kke::ui;
using namespace kke::ui::icons;

if (ui::button(fa::FloppyDisk, "Save", "Write the scene to its file.")) save();
ui::toggle(fa::Eye, "##shown", &shown, "Show or hide it.");
if (ui::treeNode(fa::Lightbulb, "Lights", true, "Every light in the scene.")) { /* rows */ ImGui::TreePop(); }
ImGui::Checkbox("Paused", &paused);
ui::tip("Stop the simulation; the game keeps drawing."); // after any plain ImGui control
```

The fonts are copied next to every game at build time. After updating a
font, run `tools/editor/gen_icons.py assets/fonts engine/include/kke`. The
licences are in `docs/DEPENDENCIES.md`: SIL OFL 1.1 for the fonts and
Apache 2.0 for Material Icons. Font Awesome's brand icons are left out
because they are trademarks.
