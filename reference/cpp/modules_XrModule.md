# khy/modules/XrModule.h

Puts a VR headset into the frame (ENG-F20, docs/XR.md). The Application adds it by itself when a headset was asked for (KHY_XR=1 or xr::request()) and found; a game never makes one.

- `class XrModule : public Module`: Each frame: xrWaitFrame paces the loop to the headset; the two eyes are drawn as two views side by side (the game's camera is where the head started, turned to the camera's heading, so a game moves the player by moving camera() as usual); the finished image's halves are copied into the headset's eye images, and the window shows both eyes. The eyes render at the window's size, scaled to the headset's: a bigger window is a sharper headset.
- `XrSession* session()`: Null when the headset could not be set up (the game runs flat).
- `bool active() const`: True while the headset shows this game.
- `xr::Pose handInWorld(int hand, bool aim = false) const`: A hand's palm (or its pointing ray, aim = true) in the world, on this frame's rig: where to draw a controller or cast a pointer from.
- `xr::Pose headInWorld() const`: The head (between the eyes) in the world.
- `bool setPassthrough(bool on)`: Passthrough (mixed reality): the room shows wherever the game drew nothing; the sky is left out. False when the headset can't show the room (it stays opaque). KHY_XR_PASSTHROUGH=1 turns it on at start.
- `xr::Pose handJointInWorld(int hand, xr::HandJoint joint) const`: A tracked bare hand's joint in the world (session()->trackedHand(hand).tracked first).
