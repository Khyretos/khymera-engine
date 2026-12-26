# khy/CameraCutout.h

One call that shows the player through what is in front of the camera (TASKS 1.41: one camera for Chaos Buddies, Kreative Destruction and the starter game). After rig.update, every frame:

- `inline void showThroughWalls(Lighting& lighting, int player, const CameraRig& rig)`: Puts `rig`'s see-through circle in `lighting` for `player` (0 to 3; clamped).
