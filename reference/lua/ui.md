# ui

Script menus and HUDs - RML documents, text, classes, clicks, drag and drop, animation.

Script UI (RmlUi, khy/modules/UiModule.h). A script opens RML documents (HTML-like markup
styled with RCSS) and changes their elements by id: text, markup, classes, properties, clicks,
drag and drop and animation. Documents belong to the script that opened them and close when it
reloads. Each script can have 16 documents open (ScriptModule::maxDocumentsPerScript). Every
document's body carries the classes khy-phone/khy-desktop/khy-console and
khy-portrait/khy-landscape, so RCSS can lay a menu out per screen.


## ui.animate(doc, id, property, value, seconds, easing?, repeat?)

Glides an element's property to a value over some seconds, with an easing.

Easing is "linear" or "<curve>-in", "<curve>-out", "<curve>-in-out", where curve is
quadratic, cubic, quartic, quintic, sine, circular, exponential, back, elastic or bounce.
`repeat` is how many times (1); 0 repeats for ever, and a negative number goes back and
forth for ever.

- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `property` (string): An RCSS property: "opacity"
- `value` (string): Where it goes: "0.2"
- `seconds` (number): How long
- `easing` (string, optional): Default "cubic-out"
- `repeat` (integer, optional): Default 1; 0 for ever; negative back and forth

```lua
ui.animate(hud, "banner", "opacity", "0", 1.5, "sine-in")
```

## ui.class(doc, id, name, on?)

Adds or removes a class on an element (RCSS styles it).

With `on` false or left out, the class is removed.
- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `name` (string): The class
- `on` (boolean, optional): true adds, false removes

```lua
ui.class(menu, "start", "selected", true)
```

## ui.close(doc)

Closes one of this script's documents and forgets its click handlers.

The id is no use after this.
- `doc` (Handle): From ui.open or ui.load

## ui.crosshair(on?) -> was

Shows or hides the engine's aim mark in the screen's middle; returns if it showed.

The look is the player's, in Settings > Controls > CROSSHAIR: a cross or a dot (or off), how
many pixels wide, and how thick a cross's lines are (EngineSettings::crosshair). Every game
that aims uses this one, so the setting works the same everywhere. ui.crosshair() with no
argument only tells whether it shows.

- `on` (boolean, optional): true shows it, false hides it
- returns `was` (boolean): Whether it showed before the call

```lua
ui.crosshair(true)
```

## ui.draggable(doc, id, on?)

Lets the player pick an element up and drop it somewhere (inventory slots).

A copy follows the pointer and the element stays put until an onDrop handler moves it.
- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `on` (boolean, optional): Default true; false stops it

## ui.editHud(on?)

Opens the HUD layout editor over the game (false closes it and saves the layout).

The same editor as the shell's Edit HUD layout: drag a part to move it, the wheel or Smaller and Bigger to size it,
Hide, Reset and Done. On an upright screen the game's own view is shaded and the parts are kept off it.

- `on` (boolean, optional): false closes it; the default opens it

```lua
ui.editHud()
```

## ui.focus(doc, id)

Puts the keyboard and pad focus on an element, so a text field takes the typing.

A text field with the focus types what the keyboard types (and its keys press no game action). A player whose
last press was on a pad gets the on-screen keyboard with a cursor when the game has VirtualInputModule
(docs/VIRTUAL_INPUT.md). Buttons and other elements take the focus too, for menus.

- `doc` (Handle): A document this script opened
- `id` (string): The element's id

```lua
ui.focus(card, "name")
```

## ui.font(path) -> ok, why

Loads a font file of the game's own, for any document's font-family by its family name.

The path is inside the game folder (or a pack): a .ttf or .otf. From then on RCSS can name its family
(font-family: Caveat). Bold is its own file (Caveat-Bold.ttf), loaded the same way. Loading the same
file again does nothing. The engine's own fonts load by their path too: "assets/fonts/tabler-icons.ttf" gives
the family tabler-icons (line icons; a glyph by its code, &#xEB40; is the wrench).

- `path` (string): Relative to the game folder, e.g. ui/fonts/Caveat-Regular.ttf
- returns `ok` (boolean): Whether the font loaded
- returns `why` (string): Why not, when it didn't

```lua
ui.font("ui/fonts/Caveat-Regular.ttf")
```

## ui.fpsBox() -> bottom

Where the frame-rate readout in the top left corner ends, so a HUD can start under it.

A share of the screen's height (0.12 = 12% down); 0 while the readout is off (Settings > Graphics > Frame rate on screen).
- returns `bottom` (number): 0..1 of the screen's height, 0 when off

```lua
ui.property(hud, "panel", "top", string.format("%.1f%%", ui.fpsBox() * 100 + 1))
```

## ui.fpsCorner(corner?, dp?) -> was

Puts the phone's small frame-rate readout in a screen corner, dp in from its edges.

On a phone the readout is a small "60 FPS" beside the camera cut-out. A HUD that wants it in a corner names the
corner ("tl" top left, "tr", "bl", "br") and the margin from the screen's own edges (status bar and safe area
left out). nil puts it back beside the cut-out. KHY_FPS_CORNER on a check run still wins.

- `corner` (string|nil, optional): tl, tr, bl or br; nil: beside the cut-out
- `dp` (number, optional): dp from both edges, 0 to 100; default 10
- returns `was` (string|nil): The corner before, nil when none

```lua
ui.fpsCorner("tl", 10)
```

## ui.front(doc)

Lays one of this script's documents over the game's other documents.

For cards the player taps to bring forward. The engine's menus and on-screen keyboard still come over it when they open.
- `doc` (Handle): From ui.open or ui.load

```lua
ui.onClick(card, "card", function() ui.front(card) end)
```

## ui.hudEditable(on?) -> was

Lets players move, size and hide the HUD parts marked data-hud; returns if they could.

Mark a part of a page with data-hud="score" (and data-hud-label="Score" for the name players see). With this on,
the game shell's Settings > Display has Edit HUD layout and Reset HUD layout, and the layout is kept per player in
hud_layout.json, one for upright screens and one for sideways ones. game.json "hud": {"editable": true} turns it on
at start; the editor's The game > HUD sets that. See docs/HUD_LAYOUT.md.

- `on` (boolean, optional): true lets players change the HUD, false stops it
- returns `was` (boolean): Whether they could before the call

```lua
ui.hudEditable(true)
```

## ui.hudParts() -> parts

The parts of the HUD the open pages mark with data-hud, as a list of {id, label}.

Read a moment after the pages open (they are found once a frame has laid them out).
- returns `parts` (table): A list of {id = "score", label = "Score"}

```lua
for _, p in ipairs(ui.hudParts()) do print(p.id, p.label) end
```

## ui.load(file) -> doc, reason

Opens an .rml file next to the scripts and shows it; returns its id, or nil and why.

A mod pack's document of the same name wins over the game's own (docs/MODDING.md).
- `file` (string): Relative path: "hud.rml"
- returns `doc` (Handle|nil): For the other ui functions
- returns `reason` (string|nil): The file can't be opened

```lua
local menu = assert(ui.load("menu.rml"))
```

## ui.menuOpen() -> open

True while the game's own menu (title, pause, settings) is open.

A script's cards and HUD can step aside while it is.
- returns `open` (boolean): The game's menu is open

## ui.onClick(doc, id, fn)

Runs a function when an element (or anything in it) is clicked or tapped.

Setting it again for the same element replaces the function. On a phone a finger on the element is the UI's, not
the touch controls' (the camera drag), like a button's: the element gets the mark data-khy-tap.

- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `fn` (function): fn()

```lua
ui.onClick(menu, "start", function() ui.close(menu) end)
```

## ui.onDrop(doc, id, fn)

Runs a function when something draggable is dropped on an element.

The function gets the dropped element's id and the id of the element it landed on.
- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `fn` (function): fn(draggedId, targetId)

```lua
ui.onDrop(bag, "slot3", function(item, slot) ui.rml(bag, slot, item) end)
```

## ui.open(rml) -> doc

Opens an RML document from text and shows it; returns its id.

Relative paths inside it (images, style sheets) are looked up next to the scripts.
- `rml` (string): A whole <rml> document
- returns `doc` (Handle): For the other ui functions

```lua
local hud = ui.open([[<rml><body><div id="score">0</div></body></rml>]])
```

## ui.profile() -> profile

What screen the menus are for - "phone", "desktop" or "console".

Chosen by the device (khy/UiProfile.h); the body classes khy-phone and so on say the same.
- returns `profile` (string): "phone", "desktop" or "console"

## ui.property(doc, id, name, value)

Sets one RCSS property on an element ("width", "40%").

The same as writing it in the element's style.
- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `name` (string): The property: "width"
- `value` (string): Its value: "40%"

```lua
ui.property(hud, "health", "width", math.floor(hp) .. "%")
```

## ui.ring(doc, id, value, look?)

Fills a <ring> element (a smooth ring round a centre) to a value from 0 to 1.

Draws a charge, a cooldown or a wait as one continuous band filled clockwise from the top
(docs/manual/howto/make-a-charge-ring.md). The options change its look and stay until changed again:
mark = {from, to} marks a stretch (a sweet spot), false takes it off; fill, track, markColour and markFill
are colours ("#ffc840", "#00000060"); thickness is the band's width in dp.

- `doc` (Handle): A document this script opened
- `id` (string): The <ring> element's id
- `value` (number): How full, 0 to 1 (clamped)
- `look` (table, optional): {mark = {0.7, 0.85}, fill = "#ffc840", track, markColour, markFill, thickness = 6}

```lua
ui.ring(hud, "charge", held / 1.2, {mark = {0.7, 0.85}, markFill = "#5ce05c"})
```

## ui.rml(doc, id, rml)

Replaces what is inside an element with RML markup.

For text a player typed, use ui.text, which can't be read as markup.
- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `rml` (string): Markup

```lua
ui.rml(hud, "hint", input.promptText("{jump} jump"))
```

## ui.scale(doc, factor?, opts?) -> factor

Makes a whole page bigger or smaller, px and dp sizes alike.

As a browser's zoom: the page is laid out on a screen 1/factor as big and drawn factor as big, so what is anchored to
a corner stays in its corner. For full-screen pages such as a HUD (it sets the body's size and transform). Without a
factor it only returns the one in use. With player = true the page also follows the player's "Menu and HUD size"
(graphics.uiScale), for a page written in px; sizes in dp follow that setting by themselves.

- `doc` (integer): A document this script opened
- `factor` (number, optional): 0.25 to 4; 1 is the page's own size
- `opts` (table, optional): {player = true}: also times the player's Menu and HUD size
- returns `factor` (number): The factor the page has

```lua
local hud = ui.load("hud.rml")
ui.scale(hud, 0.75)
```

## ui.show(doc, visible?)

Shows or hides one of this script's documents.

Hidden documents keep their state and handlers; show them again with ui.show(doc).
- `doc` (Handle): From ui.open or ui.load
- `visible` (boolean, optional): Default true; false hides

## ui.splitLine(px?) -> was

The width of the line between split-screen views.

2 pixels by default, 0 for none, at most 16. Without an argument it only reads.
- `px` (number, optional): The new width in pixels
- returns `was` (number): The width before

## ui.text(doc, id, text)

Sets an element's text exactly as given (no markup, safe for player names).

The value is turned into a string and shown as typed; < and & stay visible.
- `doc` (Handle): A document this script opened
- `id` (string): The element's id
- `text` (any): Shown as text

```lua
ui.text(hud, "score", score)
```

## ui.topEdge(dp?) -> was

Lets the UI reach the screen's top edge (dp under it); nil goes back to the safe area.

Normally every page keeps to the screen's safe area: under the status bar's inset or the camera cut-out and inside
the profile's margin (2.5% on a phone). A HUD whose top row should sit right at the top asks for this: the UI's top
then starts that many dp under the screen's top. The sides, the bottom and the touch controls keep the safe area.
Menus move up with it, so a game that opens menus near the top may turn it off while they show.

- `dp` (number, optional): dp from the screen's top, 0 to 200; nil: the safe area's top
- returns `was` (number|nil): The setting before, nil when it was off

```lua
ui.topEdge(5)
```

## ui.valid(doc) -> valid

Tells whether an id is still one of this script's open documents.

A reload of the script closes its documents. An id kept in something that outlives the reload (a table the game made once) names nothing after it; check it here and open the document again.
- `doc` (Handle): An id from ui.open or ui.load, or nil
- returns `valid` (boolean): true when it is a document this script opened and has not closed

```lua
if not ui.valid(hud) then hud = ui.open(markup) end
```

## ui.value(doc, id, value?) -> value

Reads (and sets) what a form field holds - a typed name, a picked option.

For <input type="text">, <select> and range fields. While a text field has the keyboard, the keyboard types
into it and its keys press no game action (W types a w, the player doesn't walk); pads and the mouse still
work. Show what a player typed with ui.text, never ui.rml.

- `doc` (Handle): A document this script opened
- `id` (string): The field's id
- `value` (any, optional): Put in the field first
- returns `value` (string): What the field holds now ("" for an element that is no field)

```lua
local name = ui.value(card, "name")
```
