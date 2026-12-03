# Battle Test: animation/

The player's body is the shared one: `khy_player`, built from `games/template/animation/` (PlayerBody, PlayerCrawl,
PlayerFingers, PlayerGestures). Every game and demo links it, so a fix to how the player moves reaches all of them at
once. Make changes there, not in a copy here.

The trainee's weapon styles are not clips: they are data in `combat/*.form.json` (docs/WEAPON_FORMS.md), posed by the
engine (`khy/WeaponForm.h`) and set in the editor's Weapon Styles view.
