#pragma once

namespace khy {

// The numbers of a body's procedural gestures (the template's starter::Gestures, games/template/animation/
// PlayerGestures.h): reach, pick up, squeeze between walls, balance on a beam, lean into a slope, brush a wall, look.
// They live with the body's other procedural settings (CharacterIk::Settings::gestures, G879), so the editor's
// Procedural animation page shows them as sliders and editor_procedural.json saves them; Lua player.gestures{...}
// sets the same numbers.
struct GestureSettings {
    // a hand goes out to a point (player.reach)
    bool reach = true;
    // the knees bend and the back leans to take a thing off the ground
    bool pickUp = true;
    // between walls closer than the shoulders the upper body turns sideways
    bool squeeze = true;
    // on a beam with a drop both sides the arms go out and sway
    bool balance = true;
    // walking, the upper body leans into a slope
    bool slope = true;
    // walking close by a wall, the near hand brushes it
    bool wallTouch = true;
    // the head turns to what the hand goes for
    bool look = true;
    // s out to the point (the same back)
    float reachSeconds = 0.4f;
    // s down to the thing on the ground
    float pickBendSeconds = 0.7f;
    // s back up with it
    float pickRiseSeconds = 0.6f;
    // degrees the back bends forward at the bottom
    float pickBack = 38.0f;
    // m between the walls where the shoulders start to turn
    float squeezeStart = 1.05f;
    // m where they are turned all the way
    float squeezeFull = 0.7f;
    // degrees the upper body turns, all the way
    float squeezeTurn = 62.0f;
    // 0 none .. 1 arms straight out at the sides
    float balanceArms = 1.0f;
    // how much they sway (0 still)
    float balanceSway = 1.0f;
    // m down beside the feet that counts as a drop
    float balanceDrop = 0.45f;
    // m out from the feet where it looks for one
    float balanceSide = 0.45f;
    // degrees of lean per degree of slope going up
    float slopeLean = 0.5f;
    // degrees, at most
    float slopeMaxLean = 12.0f;
    // share of slopeLean, leaning back, going down (G879: was a fixed half in code)
    float slopeDownShare = 0.5f;
    // m from the shoulder to a wall a hand brushes
    float wallTouchReach = 0.62f;
    // Task 207: a wall right ahead (walking into it, or standing close and facing it): the free hands go flat on it,
    // palms on the stone at shoulder height, both or the one not holding something. Off by default (a game's own
    // swings at walls, KD's hammer, keep their arms); the dungeon turns it on.
    bool wallPush = false;
    // m from the chest to a wall ahead the hands go to
    float wallPushReach = 0.7f;
    // how far the head turns to what it looks at (0..1)
    float lookWeight = 0.85f;
    // How much of a reach holds while a swing clip plays on the arms (PlayerBody::strike): 0 the clip (and its
    // editor fixes, editor_animation.json) wins, 1 the reach wins. A reach with its own weight ignores it.
    float reachOverStrike = 0.35f;
    // G516 (KD's trailer drawbar, BUILD 1bad4bd02: both hands 0.15-0.25 m short of a bar at hip height ahead): a reach
    // lower and further than the arms get from the shoulders bends the back toward it, up to this many degrees, and
    // past what the back gives, the knees a little (up to 0.2 m). 0: the body stays upright and the arms only reach.
    float reachBend = 35.0f;
    // turn the head here (LookAt); off when the body's khy::Gaze does it from focus() (task 122d). Set by the body
    // each frame, not a setting.
    bool headLayer = true;
    // Task 122b: a hand sent somewhere stops at what is in the way (a ray from the shoulder), and its skin stays out
    // of that surface (CharacterIk::handKeepOut). True lets hands through (a ghost).
    bool handsThroughThings = false;
    // m: the hand this close to its grip takes the thing
    float grabReach = 0.025f;
    // s at the bottom at most, waiting for the hand
    float grabWait = 0.6f;
};

} // namespace khy
