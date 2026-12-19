# Battle Test

A trainee in the starter level (the base world, 60 m wide here) with every weapon that fights from a style file,
for two things: trying the styles yourself, and setting their keys and hand poses in the editor.

## Run it

```sh
python3 tools/project/gather_assets.py games/battle_test    # once, from the repository: the mannequin and weapon models into games/battle_test/assets/
cd build/bin
./khy game battle_test
KHY_MOOD=night ./khy game battle_test                        # another mood without editing
```

The models come from `assets/`, `assets/synty/`, `assets/animations/` or `KHY_ASSETS_DIR` (the gather tool looks in all of them).
`./khy editor battle_test` opens it in the editor, where the hands are set (below).

## Try the styles (play)

The orange trainee stands ahead of you. The card at the top left shows its weapon, style and side.

| Key | Controller | What |
|---|---|---|
| F | d-pad right | the next weapon: longsword, spear, montante, halberd, sabre |
| G | d-pad up | the weapon's next style (the longsword: high guard, plough, ox) |
| 1 2 3 4 | d-pad left (the next one) | the side the attack comes from: left, right, top, thrust |
| Q | right trigger | attack from that side, aimed where you look |
| T | d-pad down | the trainee follows you, walking in its guard, or stands again |
| R | back | body contact on or off (off: the style's pose as it is, only measured) |

## Set the hands (editor)

Open the project in the editor and choose **View > Weapon Styles**. The trainee is held still in its guard (or in
an attack's chamber, strike or end); **Look at the hands** flies the camera close. Change the key's hand, tip and
edge, where the other hand holds, and each finger's turn under **Hand pose**, then **Save the style**: it writes
`combat/<style>.form.json` in this project. docs/WEAPON_FORMS.md "Setting a style in the editor" has every part.

## What is where

| Path | What |
|---|---|
| `scripts/game.lua` | the level: the starter level's, 60 m wide |
| `scripts/trainee.lua` | the trainee, its weapons, the keys and the card |
| `combat/*.form.json` | the styles, this project's own copies (what the editor saves) |
| `combat/*.combo.json` | the weapons: timings, reach, which style and which model |
| `assets/` | the mannequin and the weapon models, copied here by `python3 tools/project/gather_assets.py games/battle_test` (not in git) |

The styles came from `assets/combat/` on 2026-12-03. A style corrected here that every game should have is copied
back there by hand.
