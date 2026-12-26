# khy/AutoSeeInside.h

Walls off by themselves while the camera follows someone inside (row 31): a game says each frame whether the camera follows someone and whether they are inside a building; this says whether its see-inside (walls, ceilings, roofs off: the crowd demo's "Walls off", the editor's cut-away, ScriptModule::setBreakableCut) should be on. It goes on once they have been inside for enterSeconds and off once they have been out for leaveSeconds (a step through a doorway doesn't flicker the house). What the player chose stays theirs: switched on by hand, the walls stay off after they come out (it was not this that turned them off); walls put back by hand while it has them off stay until the one followed is out again.

- `class AutoSeeInside`: Takes a house's walls off by itself while the camera follows someone inside it, and puts them back after.
- `struct Change`: What update decided: whether the see-inside should change now, and to what.
- `Change update(bool following, bool inside, bool now, float dt)`: `following`: the camera follows someone; `inside`: they are inside a building now; `now`: whether the see-inside is on now (the panel's switch, which the player may have flipped). Call once a frame.
- `bool active() const`: Whether this turned the see-inside on and will turn it back.
- `void reset()`: Forgets everything (the camera went elsewhere and the game put the walls back itself).
