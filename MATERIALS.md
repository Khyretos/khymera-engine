# Materials: what things are made of

Every game names what its things are made of, and the engine knows what that means: how heavy it is, what it
carries, what a hit does to it and how it breaks. Steel bends, brick crumbles, wood splinters, tempered glass bursts
into cubes, adamantium never breaks. The materials live in the engine as data (`khy/MaterialLibrary.h`, task 220),
so a game says `"steel"` and gets steel without defining it, and a game or mod can change one or add its own.

## The built-in materials

| id | Label | kg/m3 | Pressed / pulled / slid (MPa) | Hit strength (N s/m2) | Breaks | Sign text |
|---|---|---|---|---|---|---|
| `stone` | Stone | 2500 | 20 / 1 / 2 | 1500 | crumble | breaks into sharp chunks |
| `concrete` | Concrete | 2400 | 25 / 1.2 / 2.5 | 1200 | crumble | crumbles into chunks and dust; weak when pulled |
| `brick` | Brick | 1900 | 10 / 0.4 / 0.8 | 900 | crumble | crumbles brick by brick; the mortar gives first |
| `wood` | Wood | 600 | 10 / 20 / 1.5 | 400 | splinter | splinters along the grain |
| `steel` | Steel | 7850 | 250 / 250 / 150 | 1e+09 | bend | bends and dents; tears only under a big force |
| `glass` | Glass | 2500 | 50 / 3 / 3 | 120 | shatter | shatters into sharp shards from where it is hit |
| `aluminium` | Aluminium | 2700 | 100 / 110 / 65 | 6000 | tear | dents easily and tears sooner than steel |
| `car_glass` | Car glass (laminated) | 2500 | 50 / 6 / 5 | 400 | crack | cracks into a spider web and stays in one sheet |
| `tempered_glass` | Tempered glass | 2500 | 50 / 12 / 8 | 250 | burst | bursts into small cubes all at once |
| `ice` | Ice | 920 | 5 / 1 / 1 | 200 | shatter | shatters like glass, but softer |
| `cardboard` | Cardboard | 120 | 0.8 / 4 / 1 | 110 | tear | a hollow box of thin board; it creases, crumples and tears, it doesn't shatter |
| `plastic` | Plastic | 950 | 25 / 25 / 18 | 3000 | crack | a hollow moulded shell (a barrel, a crate); it dents and springs, and splits along a crack when hit hard |
| `kevlar` | Kevlar | 1440 | 400 / 3000 / 50 | 20000 | tear | soaks up bullets; frays and tears only after many hits |
| `adamantium` | Adamantium | 9000 | 1e+06 / 1e+06 / 1e+06 | 1e+12 | none | never breaks (made up: the "not destructible" reference) |

The data, with every field, is `MaterialLibrary::builtInYaml()` in `engine/src/MaterialLibrary.cpp`.

## The fields
| Field | What it is |
|---|---|
| `label`, `about` | What a sign or a panel shows: `sign()` makes "Brick: 1900 kg/m3. Crumbles brick by brick; the mortar gives first." |
| `density` | kg/m3: how heavy a piece of it is |
| `compression`, `tension`, `shear` | MPa it carries pressed together, pulled apart and slid along itself: why a stone balcony snaps when it loses a support |
| `hit_strength` | N s per m2 of bond: the impulse a square metre takes from a hit before it gives |
| `young`, `poisson` | GPa, and the sideways bulge: how stiff it is (how long a hit lasts) |
| `crush_energy` | MJ to break up a cubic metre: how big the crater a hit leaves is |
| `breaks` | how it gives: `shatter`, `burst`, `crack`, `splinter`, `crumble`, `bend`, `tear` or `none`. `burst` really lets go all at once: once one bond between two pieces of it breaks, every bond between its pieces in that body goes (`RigidFracture::Material::burst`) |
| `piece` | m: about how big its pieces are; use it as a structure part's `chunk` (tempered glass 0.1, brick 0.22, steel 0.4) |
| `grain` | wood's grain, 1 to 10 (wood 4): its pieces come out that many times longer along the grain (a structure part's `grainAxis`, up by default; exact cuts) and a bond across the grain (two splinters side by side) takes `grain` times less than one along it (end to end: the square root each way), so it splits along the grain into long pieces. 1 = no grain |
| `dent` | m: the deepest a hit can bend it in (steel 0.06, aluminium 0.12, Kevlar 0.04, 0 = it doesn't dent). `MaterialInfo::dentDepth(energy)` says how deep one blow goes: energy / (young x 600), so stiff steel bends less than aluminium; use it with `khy::Dents` (a plate keeps its dents) |
| `stretch` | how far its surface may stretch in a dent before it tears, as a share of its length (steel 1.0, aluminium 0.7, Kevlar 0.55, 0 = it doesn't tear; `khy::Dents::tearStretch`). A game number tuned on the dent mesh: a pistol never tears a steel plate, a few rifle rounds in one spot do; aluminium tears after a few pistol rounds, Kevlar after more |
| `crease` | J: a blow at least this hard folds a plate of it along a line through the hit, a crease across the plate, besides the dent (steel 1500, aluminium 500, 0 = it doesn't fold). `MaterialInfo::foldDepth(energy)` says how deep: what is left over past `crease`, bent as a dent is, up to 4 x `dent`; use it with `khy::Dents::fold` |
| `fold_give` | m per J past `crease`: how far a blow folds it in, a game number tuned by eye (cardboard 0.03 with a 0.4 J crease: a 0.8 kg ball thrown at a box at 2.4 m/s caves its side in about 5 cm). 0 = from `young`, 1 / (young x 600), as steel and aluminium |
| `shell` | m: the wall thickness of a hollow thing made of it (cardboard 5 mm, plastic 6 mm); a `breakable.box` made from a model of it keeps only its walls, so it is hollow inside and lighter. 0 = solid (stone, concrete, wood) |
| `bullet_resistance` | J/m: what a bullet loses per metre of it (wood 4000, brick 15000, concrete 25000, steel 120000). `khy::Projectiles::fromMaterial(id)` turns a material into how it takes bullets |
| `bullet_limit` | m/s: the Recht-Ipson limit speed of a sheet as thick as the bullet is wide (steel 700, aluminium 450, plastic 40, cardboard 6): slower bullets stop in it, faster ones go through and come out at m/(m + plug) x sqrt(v^2 - limit^2). The wall is `shell` thick (2 mm when 0). 0 = by `bullet_resistance` |
| (arrows) | An arrow (`bullet.fire{kind = "arrow"}`, `khy::Projectiles::arrow()`, task 187) spends a quarter of `bullet_resistance` per metre and never uses `bullet_limit`. It goes through only with the energy it brings across the surface (its speed into the surface squared, so a slanted hit brings less and has more to cut); short of that it glances off a material with a `ricochet` angle (steel: a 30 g arrow below about 55 m/s straight on, any arrow under 30 degrees) and sticks in one without (wood about 4 cm at 55 m/s), its depth in the hit. |
| `ricochet` | degrees off the surface under which a bullet bounces off it (steel 30, concrete 10). 0 = never |
| `crack_strength` | MPa: what a brittle one (shatter, burst, crack, splinter, crumble) holds against the force of a blow, per metre of wall (glass 40, brick 2). `MaterialInfo::impact` / `materials.impact` breaks force / (crack_strength x thickness) metres of it: a chip, a break round the hit, or all of it |
| `crack_run` | how far cracks run on past what the blow broke, times (glass 8: one hit and the pane goes; brick 1) |
| `tear_strain` | how far one dent may stretch the surface before it tears, a share (steel 0.2, aluminium 0.12). A ductile one's dent is sqrt(2 E / (pi x tension x thickness)) deep and as wide as the hitter plus that; past this stretch it tears instead |
| `contact_time` | s: how long a blow lasts, for its force (impulse / contact_time); 0.001 by default, cardboard 0.004 |
| `bend_strength` | N s per m2 of bond, in a structure (a steel frame): a hit this hard bends a beam of it where it lands instead of breaking it (steel 15000, aluminium 4000, 0 = it doesn't bend). The beam kinks there and holds with what a beam of its size carries (`RigidBreakables::Options::bendSection`, 0.15 for an I-beam), sags further under more weight or more hits, and gives once bent `bendGive` degrees (55) in all. Weight that is too much bends it the same way. Only in a structure built with `StructureOptions::bend` (Lua `breakable.structure{ ..., bend = true }`; the destruction demo's frame buildings): give steel parts a `chunk` (m) and they are cut into slices that long across their length, places to bend (a part of it without one stays one piece and never bends). Without `bend`, steel holds as it always did |
| `rubble_friction`, `rubble_bounce`, `rubble_spin_loss`, `rubble_weight` | how its loose pieces move once broken off (G542, "it should break like actual concrete", not plastic): friction on the ground and each other (concrete and stone 0.9, brick 0.85, wood 0.7), bounce (concrete 0.02, wood 0.08), how fast they stop tumbling per second (concrete 0.8, wood 0.4) and gravity times this on top of the breakable's own (1). -1 (friction, bounce) = the breakable's own `RigidBreakables::Options` friction and restitution; -1 spin loss = automatic. Plastic, glass, steel and the rest say -1, as before. `KHY_RUBBLE_FEEL=0` turns it off (every piece as before G542). Editor: Materials, a material, "Rubble" |
| `cell_spread` | per-cell strength, 0 to 0.9: each bond between pieces is up to this share stronger or weaker, so a wall gives at its weak spots first. The same building is the same every time. |
| `color`, `metallic`, `roughness` | what its pieces look like (sRGB) |
| `texture` | a picture on the outer faces of breakables made of it (structures and boxes), a file in the game's folder or an asset pack; empty: plain `color`. Mapped by box in the object's own space, so it runs on across the pieces and stays on them as they fly. Broken faces show `color` |
| `texture_size` | m one repeat of the picture covers (1) |
| `texture_tint` | the picture times this, sRGB (white). A `like` variant with its own `color` is painted that colour |
| `sound` | what a hit sounds like: `stone`, `wood`, `metal`, `glass`, `rubber`, `dirt`, `plastic` |
| `particles` | what flies off a hit: a particle effect name (`dust`, `wood_chips`, `sparks`, ...) |
| `like` | start from another material, then change what you list |

Density, stiffness and strength are textbook values, rounded (for example Ashby and Jones, "Engineering Materials 1",
5th edition, 2019; DuPont's data for Kevlar 49). Hit strength and crush energy are bent for games (task 144).
Adamantium is made up: the reference for "not destructible".

## Use them
In Lua (docs/SCRIPTING.md `materials`):
```lua
local steel = materials.get("steel")        -- steel.density == 7850, steel.breaks == "bend", steel.sign
for _, id in ipairs(materials.names()) do print(materials.get(id).sign) end
breakable.structure{ parts = {
  { pos = Vec(0, 1.5, 0), size = Vec(3, 3, 0.2), material = "brick", chunk = 0.3 },
  { pos = Vec(0, 3.1, 0), size = Vec(3.4, 0.2, 0.2), material = "steel" } } }
-- A match setting: bases of tougher wood.
materials.define{ base_wood = { like = "wood", label = "Base wood", hit_strength = 800 } }
```
In C++:
```cpp
#include "khy/MaterialLibrary.h"
const khy::MaterialInfo* brick = khy::MaterialLibrary::shared().find("brick");
khy::MaterialLibrary::shared().load("my_game/materials.yml");   // adds or replaces, JSON or YAML
khy::RigidFracture::Material m;
khy::structureMaterial("brick", m);                             // the numbers a structure is built from
```
A data file is a map of id to fields, like the built-in YAML:
```yaml
base_wood:
  like: wood
  label: Base wood
  hit_strength: 800
```
**In the editor:** pick a breakable wall (or box) and the Inspector's **Made of** section sets its material's
**Texture** (type a path, drop one from Assets > Textures, or pick from the list), **Texture size** and **Texture tint**.
They are saved to `material_looks.json` in the game's folder, which wins over what scripts define, and the walls change
at once:
```json
{ "brick": { "texture": "textures/brick.png", "texture_size": 1.5 } }
```

A file with anything wrong in it (an unknown field, a number out of range, an unknown `breaks`) is refused whole,
and the error names the material and the field.

## Props
Every model asset has a material too (`khy/PropMaterials.h`): read from its name (`SM_Prop_CardboardBox_01` is
cardboard, `SM_Prop_Pipe_Concrete_01` concrete, `SM_Prop_Cone_01` plastic, a plain barrel wood, an oil barrel steel),
or chosen in the editor: pick the model and set **Material** in the Inspector. Choices are saved to
`prop_materials.json` in the game's folder and hold for every copy of the asset. In Lua: `materials.of(asset)`.

## Where they are used
- Structures (`breakable.structure`, `khy::makeStructure`): every part's `material` is a library id, and the pieces
  take its colour (`khy::structureMaterial`).
- The destruction demo: the panel (F3) says what the middle of the screen is made of ("Aiming at Steel: 7850 kg/m3.
  Bends and dents; tears only under a big force."), and its walls and steel frames take the library's numbers and
  colours.
- The destruction demo's **Material range** scene (the last scene): a sample of every material in the library, side
  by side, each with a sign (`khy/WorldSigns.h`) and broken into pieces of its own `piece` size. Throw the steel ball,
  shoot or blow them up: tempered glass bursts, plain glass breaks where it is hit, brick crumbles, wood splits along
  its grain into long pieces, car glass cracks and hangs in its steel frame, steel, aluminium and Kevlar are plates
  that dent (aluminium deepest) and adamantium holds. A material a game adds shows up in the range too.

## In the editor
Pick anything (F2, then click it, or its row in the scene list: "Body 12 (static, steel)") and the Inspector's
**Made of** section shows its material's sign, density, crush, pull and shear strength, hit strength, per-cell
strength, how it breaks, piece size, grain, deepest dent, the stretch it tears at and the blow it folds at. Change a
number and it changes for **everything** made of that material, at once (`MaterialLibrary::set`): dented plates take
it at their next hit, walls and other breakables when they are built again (the demo's Rebuild the scene). It is live
live; the **Material Editor** (View > Panels > Materials, docs/EDITOR.md "The Material Editor") shows every number
of a material, and its Save keeps them in `materials.json` in the game's folder, which the engine reads when the game
starts (a material there replaces the built-in one with the same id). The same editor changes a model's own
materials (colour, metal, roughness, glow, maps) and keeps those in `model_materials.json` beside it:

```json
{ "models/crate.glb": { "Wood": { "color": [0.8, 0.1, 0.1], "roughness": 0.3, "albedo": "textures/red_wood.png" } } }
```

Each model path and map path is as the game stores it (inside the game or a pack folder); a field left out keeps the
model file's value, and `""` for a map takes it off.

The editor knows what a body is made of because the game says so: `MaterialLibrary::shared().tagBody(body, "steel")`
for one body, or `setBodyLookup(...)` for a game whose pieces differ (the destruction demo asks its walls which piece
it is). `madeOf(body)` reads it back.

## Paint

A copy's own three colours and a decal (G448: a company's trucks in its colours, a team's cars). No new pass and no
shader change: a model's paintable parts are materials with slot names, and painting one copy sets those materials'
colours for that copy alone (one colour per draw, as `models.color`) and the decal material's picture.

| Material name | Slot | Lua field |
|---|---|---|
| `Paint` or `Paint1` | main colour | `main` |
| `Paint2` | secondary colour | `secondary` |
| `Paint3` | tertiary colour | `tertiary` |
| `Decal` | a picture in place of its own (a logo, a number) | `decal` |

Case does not matter, and `.anything` after a name keeps several parts in one slot (`Paint.doors`, `Paint.bonnet`).
A model gets them from its file (name the materials so in the modelling program) or from the game's
`model_cuts.json`, which cuts an atlas's paint swatch into a material of its own as the model loads: name the cut
`Paint` and set `"plain": true` for a flat colour, the swatch's own until painted (khy/ModelFaceCut.h). A slot the paint leaves unset draws the
material's own.

- Lua: `models.paint(inst, {main = Vec(...), secondary = ..., tertiary = ..., decal = "file.png"})`,
  `vehicle.paint(id, {...})` on a vehicle's body; a part left out keeps what it has, `false` takes it off; both
  return the paint with `slots`, the parts the model has.
- Editor: Inspector > Surfaces > **Paint** (docs/EDITOR.md "Surfaces"); Save keeps it in `editor_placed.json`
  (`paints` per copy, `assetPaints` per asset), put back whenever such a model is placed.
- C++: `ModelModule::setPaint(instance, Paint)`, `paint(instance)`, `paintSlots(model)`;
  `setMaterialTexture(instance, material, file)` for one material's picture (khy/Paint.h).
- Cost: a painted copy leaves instancing and GPU culling and is drawn on its own (one push constant per part, as a
  copy with `models.color`), so on a phone paint the few vehicles a player sees, not every prop in a town.

## How each way of breaking works
- `burst` (tempered glass): one broken bond between its pieces in a body breaks them all (`RigidFracture::Material::burst`).
- `crack` (laminated car glass): the pieces break where they are hit, but the plastic film between its two sheets
  holds them: where a bond broke and the pieces went into different bodies, RigidBreakables joins the two bodies there
  with a ball joint (at most two per pair, so a piece swings like a flap). The sheet cracks and sags but hangs on to
  its frame (`RigidFracture::Material::laminated`; the physics backend must have joints, `RigidWorld::Feature::Joints`).
- `splinter` (wood): long pieces along the grain, split apart more easily than broken across (`grain`).
- `bend` in a structure (steel and aluminium beams, task 27): a bond between two of its pieces that is used up (a big
  hit: `bend_strength`; more weight than it carries) becomes a hinge between their bodies that turns only against the
  beam's yield moment, only the way it was pushed, so the beam kinks and stays kinked; bent past `bendGive` it gives.
  A hit bends it at one place, the bond nearest the hit, and the pieces either side of a bend pass through each other
  (`RigidWorld::JointDesc::collide` false), so they never shove each other about. `RigidBreakables::bends(id)`
  says how many places are bent, how many gave and the most bent one. A steel frame whose beams give lets the building
  come down from them.
- `bend` and `tear` (steel, aluminium, Kevlar): dents that stay (`dent`, `khy::Dents`), a crease along a line through
  a big blow (`crease`, `Dents::fold`) and a hole torn open where the surface was stretched most (`stretch`): aluminium
  first, steel only under a big force. As a structure they hold until a very big force.
- Board (`tear` with a `shell`: cardboard): a blow past `crease` folds it, and that is all the blow does; in the
  destruction demo a dent first stretched the board round the hit to its tear limit, a round hole tore and the fold had
  no stretch left (G780). Its body follows the fold row by row (`Dents::solidParts(cell, behind, true)`), so the next
  ball meets the board where it is drawn. Where it tears it throws its own `particles`, a dull puff (`dust`) when it has
  none, not sparks. `KHY_BOARD_FOLDS=0`: the demo as before (dent, then fold).

## Signs
`khy::WorldSigns` hangs a title and a line of text at a point in the scene; it faces the camera, fades out past 70% of
its reach and shows on the players' UI (RmlUi) in every build, under the menus; at most 24 at once (the nearest). In Lua: `sign.add{pos, title, text, reach = 18}` → id,
`sign.text(id, title [, text])`, `sign.move(id, pos)`, `sign.remove(id)`, `sign.count()`:
```lua
local m = materials.get("brick")
sign.add{ pos = Vec(0, 2.6, -5), title = m.label, text = m.sign }
```

Still to come (task 220): each material breaking more its own way (wood splinters along the grain, laminated glass
staying in one sheet, steel bending), the tool wheel, and an editor view of what any object is made of.
