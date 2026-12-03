# Weapon forms: a fighting style as a file

A weapon form is one way of fighting with one weapon: the ready stance the
fighter takes when the weapon comes up (the guard), and four attacks from
it: a thrust, an overhead, a cut from the left and a cut from the right.
The body is posed by the engine every frame, not by clips, so the same
attack can go where the fighter points.

- Code: `khy/WeaponForm.h`, `engine/src/animation/procedural/WeaponForm.cpp`
- Files: `assets/combat/*.form.json` (or `.form.yml`), or a game's own
  `combat/` folder
- Styles: `assets/combat/longsword_high_guard.form.json` (weapon `longsword`),
  `longsword_plough.form.json` (hilt at the hip, rising cuts) and
  `longsword_ox.form.json` (hilt by the head, cuts across at head height),
  changed in a fight with `combat.formStyle`;
  `assets/combat/spear_middle_guard.form.json` (weapon `spear`: made from
  the file alone, the second hand up the shaft);
  `assets/combat/montante_sweep.form.json` (weapon `montante`: the Iberian
  greatsword, wide level sweeps from the shoulder, hands 30 cm apart);
  `assets/combat/halberd_high_guard.form.json` (weapon `halberd`: the head
  carried high, a chop, slanting cuts, a thrust with the spike);
  `assets/combat/sabre_hanging_guard.form.json` (weapon `sabre`: one hand,
  the free hand on the hip, lunges instead of passing steps)
- See it: `KHY_OPTION_FORM=1` in the dungeon demo
  (`demos/dungeon_demo/scripts/weapon_form_show.lua`): the clips on the
  left, the style on the right, the same orders, checks in the log
- Try it yourself: `KHY_OPTION_FORM_TRY=1` in the dungeon demo
  (`demos/dungeon_demo/scripts/weapon_form_try.lua`): a trainee in front of
  you and a panel; F the next weapon, E the next style, 1-4 the side, left
  click the attack aimed where you look, C it follows you walking in its
  guard
- Tests: `tests/test_weapon_form.cpp`

## The ideal movement and the adaptive part

The file is the ideal movement: a handful of keys. The engine works out the
rest for each attack:

| Adaptive part | How |
|---|---|
| Aim | Every key is turned about the shoulder to the aim (`combat.formAim(id, yaw, pitch)`, degrees right and up). The strike takes all of the turn, the chamber and the end part of it (`"aim": [0.35, 1, 0.6]`), so the blade passes through the aimed line. Capped per style (`aim.yaw`, `aim.pitch`); the body turns for more. |
| Where it starts | An attack starts from wherever the blade is, so a second cut continues from the first one's end guard. |
| The edge | Through the strike the edge is turned into the way the blade travels, on whatever line the aim put the cut. |
| Both hands | The second hand is placed on the weapon below (or above) the first. Where it cannot reach, the whole weapon comes toward that shoulder, so neither hand ever leaves it. |
| Chest and hips | Each key says how far the chest is turned and bowed. The hips take their share a moment earlier (`hipLead`), the head stays on the aim. |
| Feet | The stance puts the feet apart (never crossed, never on one line), knees bent, hips between them. A passing step takes the rear foot past the front one with the cut and carries the body one stance forward (`combat.formAdvance(id)` tells the game how far to move the body, so the planted foot does not slide). A lunge reaches out with the front foot and comes back. |
| Timing | The wind-up, strike and recovery times are the weapon's moves (`*.combo.json`), scaled by the fighter's build as always. |

## The file

Hands are measured from the main hand's shoulder in arm lengths, in the
body's frame: x to the fighter's right, y up, z ahead, for a right-handed
fighter (a left-handed one gets the mirror image). `tip` is the way the
blade points, `edge` the way its leading edge faces, `twist` the chest's
turn in degrees (+ to the right), `lean` its bow forward.

```json
{
  "name": "longsword_high_guard",
  "hands": 2,
  "offHand": -0.2,
  "stance": { "width": 0.42, "depth": 0.48, "crouch": 0.09, "leadToe": 8, "rearToe": 60, "hipTurn": 20, "lead": "left" },
  "guard": { "hand": [-0.05, -0.10, 0.32], "tip": [0.10, 0.92, -0.30], "edge": [0, 0.3, 0.95], "twist": 20 },
  "attacks": {
    "top": {
      "step": "pass",
      "chamber": { "hand": [-0.25, 0.55, 0.05], "tip": [0, 0.75, -0.65], "edge": [0, 0.65, 0.75] },
      "strike":  { "hand": [-0.28, 0.10, 0.85], "tip": [0, 0.30, 0.95], "edge": [0, -0.95, 0.30], "lean": 8 },
      "end":     { "hand": [-0.28, -0.72, 0.42], "tip": [0, -0.55, 0.83], "edge": [0, -0.83, -0.55], "lean": 14 }
    }
  }
}
```

An attack is three keys: the chamber (the guard it is cocked in), the strike
(arms long, blade through the aimed line) and the end (the guard it stops
in). `step` is `none`, `pass` or `lunge`. Stance lengths are in leg lengths.
`offHand` is where the second hand holds, in metres along the weapon from
the first (negative: toward the pommel), or `[across, edge, along]` to set
it off the weapon's line too (metres in the blade's axes, 0.15 at most across). A one-handed style (`"hands": 1`) may say where
the free hand is kept: `"freeHand": [x, y, z]` in arm lengths from its own
shoulder (the sabre: a fist on the hip behind); without it the clip's arm
stays. A step under way finishes: an attack chained onto a lunge or a pass
does not start the foot over. A weapon uses a style by naming it:
`"form": "longsword_high_guard"` in its `.combo.json`. `"form": "sword"`
stays the one-handed sword form (`khy/SwordForm.h`).

Keep the edge on the same side of the blade through an attack's three
keys (for a level sweep: the edge level in all three, the same face up).
The blade turns the short way between keys, so an edge that flips sides
sends a level cut over the top instead. The edge's exact direction is
worked out during the strike; the keys only have to say which side.

`"handPose"` is the hands' own pose on the weapon: a turn per bone,
`"index_01_r": [pitch, yaw, roll]` in degrees in the bone's own axes, laid
on after the style placed the body and the same in every key (the fingers
closed round the grip, the other hand's wrist). Only bones of the hands
count, and never the main hand itself: the keys' tip and edge turn that
one. It is set in the editor (below); a left-handed fighter keeps the
clip's fingers for now.

`WeaponFormData::check()` says what is wrong with a style (an attack
missing, a strike that does not reach out, an edge along its own blade);
loading a file fails with that sentence.

## Walking in the guard

While a style is up, the feet follow the body over the floor. The game
moves and turns the fighter as it likes (`combat.place`); the engine sees
how far it went since the last step and the style's feet do the rest
(`WeaponForm::walk`): a foot on the floor stays where it is in the world,
and when it is left too far from its place in the stance it steps after
the body, one foot at a time, each on its own side. Going ahead the lead
foot steps first, going back the rear one, to a side the foot on that
side (fencing's advance, retreat and gathering side step come out of the
one rule); turning, each foot steps round; standing still, the feet step
home into the stance. The hips stay between the feet and sink when the
feet are far apart. An attack's own step (pass, lunge) takes the feet over
while it lasts.

It is a walk, not a run: clean up to about 1.2 m/s (tested to 2 m/s ahead).
Thrown the other way in one frame (0.9 m/s right to 0.9 m/s left), a foot
is drawn along the floor for a frame or two, 1.5 cm at most. See it:
`KHY_OPTION_FORM=1 KHY_OPTION_FORM_WALK=1`.

## Lua

```lua
combat.formAim(hero, yawDegrees, pitchDegrees)   -- where the next attacks go
combat.press(hero, "light", "top")               -- thrust, top, left, right as always
heroPos = heroPos + heroFacing * combat.formAdvance(hero)  -- the passing step carries the body
combat.formStyle(hero, "longsword_plough")       -- another style of the same weapon, from where the blade is
combat.formDraw(hero, false)                     -- put the weapon away; true takes it up
local i = combat.formInfo(hero)                  -- gripGap, handMiss, balance, feetCrossed, feetInLine, ...
combat.bodyContact(hero)                         -- its own arms kept out of its own body (docs/KONTACT.md, a prototype)
```

## Where the numbers come from

Principles: the cuts go from one guard through the long point into another;
the weapon moves first and the foot lands with the strike; the edge stays in
the plane of the cut; the step is on the side the cut comes from. These are
the teachings of Joachim Meyer (*Gründtliche Beschreibung der Kunst des
Fechtens*, 1570) and the Liechtenauer tradition's four guards (vom Tag,
Ochs, Pflug, Alber), as shown in the Hammaborg Meyer classes in the study's
videos. Hips before chest before arms is the proximal-to-distal sequence
(Leenen et al. 2022, as `khy/TwoHandTool.h`). No text or code is copied.

Numbers: measured on those videos with body-line tracking (about 6,100
frames of longsword drills; ratios, about 15 percent either way):

| What | Measured | In the style |
|---|---|---|
| Feet apart | 0.6 to 0.7 leg lengths | width 0.42, depth 0.48 (0.64 together) |
| Knee angle | 125 to 150 degrees | crouch 0.09 leg lengths |
| Trunk lean | 6 to 17 degrees, at most 21 | 2 in guard, 8 to 14 through a cut |
| Shoulders against hips | about 30 degrees either way | twist 30 to -25 |
| Hands at the strike | 0.7 to 0.85 arm lengths out | 0.85 to 0.9 |
| A cut, top to bottom | 0.27 to 0.37 s at its fastest | wind-up 0.26, strike 0.12 |

## Adding a weapon

Copy the longsword file, set `hands` and `offHand` (a spear: 2 and a
positive number, the second hand up the shaft), move the guard and the
twelve keys, name it in the weapon's `.combo.json`, and watch it with
`KHY_OPTION_FORM=1 KHY_OPTION_FORM_STYLE=<weapon>`.

## Setting a style in the editor

**View > Weapon Styles** (the command palette: "Weapon Styles") lists every
fighter the game's scripts gave a weapon with a style. Pick one and it is
held still in one key: the **Guard**, or an attack (thrust, from the top,
the left, the right) at its **Chamber**, **Strike** or **End**. Then, on the
fighter itself, in the game's own light:

- **This key**: the hand, tip, edge, twist and lean of that key, as numbers
  you drag (Ctrl+click to type).
- **Hands on the weapon**: where the other hand holds (two hands), or where
  the free hand is kept (one hand).
- **Hand pose**: a row per finger bone of each hand, and the other hand's
  wrist: pitch, yaw and roll. The arrow beside a row takes its turn off.
- **Look at the hands** flies the scene camera close to the hands; **Look
  at the fighter** back out. **Let it move** lets the fighter fight again
  with what you changed; **Hold it still** takes it back to the key.
- **As it stands** says how far each hand is off its place and how deep
  the arms are in the body (body contact), from the fighter's last frame.
- **Save the style** writes the style's file in the game's `combat/`
  folder: the comment lines above its first brace are kept, the rest is
  written anew (comments between the keys are not kept). **Back to the
  saved one** reads the file again. A change here has no Ctrl+Z yet.

The **Battle Test** project (`games/battle_test`) is made for this: the
starter level with a trainee in the middle, every weapon and style on
keys, body contact on. Open it in the editor and the trainee stands in the
longsword's high guard.

## Not yet

Contact (the blade stopping in what it hits, binds, parries by blade
position), a walk carried on through an attack's step (the feet ease to the
step's places as it starts), fingers closing on the grip by themselves (the
hand pose is set by hand in the editor), the hand pose on a left-handed
fighter, and posing the keys with the gizmo in the scene (the editor sets
them as numbers).
