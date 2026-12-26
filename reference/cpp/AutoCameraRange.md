# khy/AutoCameraRange.h

The far plane the auto camera borrows (G899 step 7). ScriptModule::autoFrameCamera frames a whole scene for a game that has not placed its camera yet, and draws further when the scene is bigger than the camera's range. Once the game takes the camera, its own range comes back: a game that asked for 900 m (KD look.lua, camera.range) drew 2,646 m for the rest of the run after a town was moved into a scene file, so a mountain past its range stood behind the street. A range the game set itself after the raise is kept.

- `struct AutoCameraRange`: What the auto camera did to the far plane: the game's own range from before, and the one it set (0 = none raised).
- `float raise(float now, float need)`: The far plane to use when the auto camera frames something `need` metres deep, with `now` on the camera. The game's range is remembered the first time, and again whenever it has set a new one since.
- `float handBack(float now)`: The game took the camera: the far plane it should draw with. Its own range when it is still the one the auto camera set, else what the game set since. Nothing is borrowed after this.
