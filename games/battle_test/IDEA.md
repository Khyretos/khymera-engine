# Battle Test: the idea

A place to look at one fighter and its weapon in good light: the starter level, wider, with a trainee that takes
every weapon style on keys. Styles are tried by playing and corrected in the editor (View > Weapon Styles), on the
trainee itself, with body contact on.

## Make a game like this

A fighter with a weapon style is three calls: `combat.add`, `models.spawn` for the weapon, `combat.wield`
(`scripts/trainee.lua`). The style is a file (`combat/*.form.json`, docs/WEAPON_FORMS.md).
