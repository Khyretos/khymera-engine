# felling

Trees cut where an axe hits them, that fall on the wood left, as the same model.

A placed tree model becomes a tree that can be felled (khy/FellingWorld.h, task 180). Each chop cuts a notch where it
lands, as deep as its energy over the wood's toughness takes (only the part of the swing across the grain cuts); the
notch stays at the height of the first chop. From the first chop the tree is drawn as its own model cut in two: a
stump below the notch's floor and a top with the notch's wedges cut out, faces of fresh wood on the cuts. Once the
wood left can't hold the tree's weight (its fibres' strength against the weight's turn), the top tips over on a
hinge at that wood, towards where the weight is, until the hinge tears and it falls free; the TreeFall hook says so.
When its crown hits the ground hard, the branches that stopped hardest snap off as pieces of their own and the rest
stays on the log (the TreeLand hook); chops then buck the log into pieces. Debris fades after a few seconds.
Each piece is named by its volume from assets/materials/wood.pieces.json (the game's materials/ folder first): log,
block, plank, splinter or debris. The tree's own collider, if the game gave it one, is the game's to remove.


## felling.chop(id, pos, dir, energy) -> r

A blade moving along dir hits the tree at pos with energy joules; returns what it cut.

A chop more than the notch's reach above or below it (the larger of 12 cm and the trunk's radius) doesn't cut;
neither does one under 2 cm up or over 60% of the tree's height. A 60 J swing takes about 25 cm^2 of the trunk's
cross-section across the grain; a 30 cm trunk falls after about 25 such chops from one side. Once the tree is down
(TreeLand), a chop on one of its logs cuts across it (the same energy over toughness) and, through, bucks it in two:
bucked is true and felling.get lists the two logs.

- `id` (integer): The tree
- `pos` (Vec): Where the blade hit (world)
- `dir` (Vec): The way the blade was moving
- `energy` (number): J the swing brought
- returns `r` (table): {cut, removed (m^2), depth (m, that side's cut), share (of the cross-section left), falls, bucked}

```lua
local r = felling.chop(tree, hit.pos, swing, 60)
```

## felling.get(id) -> t

A tree's state: standing or falling, its notch, what holds it and its pieces' classes.

hold_moment against weight_moment says how close it is to going (N m); top and stump are the cut pieces' models.
- `id` (integer): The tree
- returns `t` (table|nil): {standing, notched, chops, cut_height, share, weight_moment, hold_moment, height, width, mass, fallen, tipped, hinged, stump_class, top_class, stump_volume, top_volume, top, stump, landed, pieces = {{inst, log, class, volume, from, to}, ...}}

```lua
local t = felling.get(tree)
```

## felling.of(inst) -> id

The tree a model is (the tree, or its stump or top once cut); nil when none.

For a hit on whatever was struck (a ray's model) to find the tree to chop.
- `inst` (InstanceId): A model
- returns `id` (integer|nil): The tree, or nil

```lua
local tree = felling.of(hit.model)
```

## felling.tree(inst) -> id

Makes a placed model a tree that can be felled; its id, or nil when it is no placed model.

Its trunk is fitted to the model (a Synty tree's trunk part, or the whole model), with its crown's weight on it.
- `inst` (InstanceId): A placed model (models.spawn)
- returns `id` (integer|nil): The tree, or nil

```lua
local tree = felling.tree(oak)
```
