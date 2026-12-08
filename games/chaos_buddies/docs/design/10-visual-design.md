# Chaos Buddies: the visual design page (2026-12-08)

The game at a glance: what it is, how a match plays, the maps, the teams, and what is built and what is not yet.
Pictures are diagrams drawn for this page (img/*.svg) and screenshots from the game itself (img/*.jpg, cloud
builds: no paid Synty art, so props and item pictures are missing there). The detail is in the other design files
(00-09), SPEC.md and DECISIONS.md. The editor's assistant reads this folder too.

## What it is

Fun with friends: destroy each other's bases. A goofy base-destruction party game in the spirit of Team Buddies
(learned from, never copied). Players pick story or endless build / destroy / fight (Kees 2026-12-06).

![The core loop](img/core-loop.svg)

## How it looks now

![Inside the red base: the walls between you and the camera fade, the middle clear](img/wall-fade.jpg)

The camera fades only walls between you and it (the Walls layer, G117/G388): the middle round you fully clear, the
rest of the wall half see-through. Props, crates and items stay solid (Kees 2026-12-07).

![A match event: the legendary crate](img/banner.jpg)

## Maps

![Now and next](img/maps.svg)

| | Now (built) | Next (to build) |
|---|---|---|
| Size | 120 x 120 m (map 1, `_mapgen.lua`) | grows with the number of bases |
| Bases | 2 (arena) or 4 (map 1) on the edges | 4 or 8 on a ring, the same travel to the middle for every base |
| Middle | a platform with ramps, the crate drop | a destructible town (G433 house kit, no joints needed) |
| Base look | brick walls, steel frame, barbed wire on the outer wall tops | a warehouse inside (Synty props, crates standing on the floor) |

## Teams and players

| | Now | Next |
|---|---|---|
| People per machine | 1 or 2 (player 2 joins with A on a controller) | same, plus online |
| CPU | one rival per free base; the lobby's Enemies row adds more CPUs to the enemy base | the enemy team always as big as yours (4v4 = 4 bots against your 4) |
| Helpers | one Ally a team, ordered at the computer (2 crates) | same |
| Win | last base standing (any number of teams) | same |

## The computer (shop)

Crates on your pad are money. Open the computer at your base (E, pad Y, the phone's Interact button). Its screen
covers the view like the title menu (each player's own half in split screen), in the lobby room's look
(Demolition Crew, Cardboard & Marker or Toy Box). On a phone held upright it stops above the stick and buttons.

| Input | Pick | Buy | Close |
|---|---|---|---|
| Mouse | click a card | double-click it | E, or Close |
| Keyboard | arrow keys | Enter, or the item's number | E |
| Controller | D-pad or left stick | Y | B |
| Touch | tap a card | Interact, or double-tap it | Close |

While it is open the stick and buttons only drive the shop: no walking, jumping, vaulting, slapping or picking up.
After a buy the shop stays open, says what you got ("You got the Handgun (weapon)! Break the 2 yellow crates...")
with a UI sound that is not a coin, and greys out what you can no longer pay for.

The ordered item's crates turn yellow: break them (slap, hit or shoot) and the item is inside. The HUD counts the
crates free to spend against the pad's room: 0/12.

## Items (data/items.json)

Sledgehammer, handgun, SMG, shotgun, bazooka, impact grenade, C4, meteor hammer, morning star, crate drone,
motorbike, ally. Each costs 1 to 3 crates. Two slots: one weapon, one tool.

## Built and not yet (8 Dec)

| Part | State |
|---|---|
| Core loop: fetch, stack, order, break, smash, slap, carry | built, PC-proven |
| Wall fade for the camera | built (engine fix for models on the Walls layer, 8 Dec) |
| 4-base map | built (map 1) |
| Shop: double-click, pad (Y buys, B closes), touch (Interact buys), full screen | built 8 Dec |
| Bigger maps, 8 bases, town in the middle | next |
| Equal team sizes (lobby "Team size"), 4v4 bot run | built 8 Dec, PC run next |
| Warehouse look inside the base, no floating crates | next |
