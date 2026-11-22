#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

// Two-finger gestures from raw touches (SDL_EVENT_FINGER_*): drag, pinch
// and twist, accumulated between take() calls. One finger is not a
// gesture here: SDL turns it into the mouse (touch-to-mouse emulation),
// which is how ImGui and click/drag code already see it. Pure logic,
// tested in tests/test_touch_gestures.cpp; OrbitCameraModule uses it
// (two fingers turn the view, pinch zooms) and games can too.
//
// Positions are in pixels (or anything with the same scale on both
// axes, so pinch and twist aren't skewed by the screen's aspect).
class TouchGestures {
public:
    void fingerDown(uint64_t id, const glm::vec2& pos);
    void fingerMove(uint64_t id, const glm::vec2& pos);
    void fingerUp(uint64_t id);
    void clear();                     // e.g. the window lost focus

    // How many fingers are down.
    int fingers() const { return static_cast<int>(m_fingers.size()); }
    // True from the moment a second finger lands until every finger is
    // up: what one finger started (a drag, a placement) should be dropped.
    bool multiTouch() const { return m_multi; }

    // What the fingers did this frame: the pan of their midpoint, the pinch and the twist.
    struct Frame {
        glm::vec2 pan{0.0f};  // movement of the two fingers' midpoint
        float pinch = 1.0f;   // distance between them now / before (> 1: spreading)
        float twist = 0.0f;   // radians, counter-clockwise on screen (y down)
        bool active = false;  // any two-finger movement happened
    };
    // What happened since the last take(); resets it.
    Frame take();

private:
    struct Finger { uint64_t id; glm::vec2 pos; };
    Finger* find(uint64_t id);

    std::vector<Finger> m_fingers; // in the order they landed; the first two make the gesture
    bool m_multi = false;
    Frame m_frame;
};

// Taps, holds and swipes (ENG-F47): what a finger does over time, from the
// same raw touches (positions in pixels, times in seconds), for actions
// bound to a gesture (InputModule::bindGesture, Lua input.gesture). Pure
// logic, tested in tests/test_touch_gestures.cpp.
//   tap         down and up within tapTime, moved less than slop
//   double_tap  a second tap within doubleTapTime, near the first (the
//               first still reports tap: a game binding both acts twice)
//   long_press  held still for longPressTime (once, while still down)
//   swipe_up/down/left/right  up within swipeTime after moving at least
//               swipeDistance, mostly along one axis
//   two_finger_tap  two fingers down and up together, neither moving
// A finger that becomes part of a two-finger gesture (pinch, twist) makes
// none of the one-finger ones.
struct TouchGesture {
    enum class Kind : uint8_t { Tap, DoubleTap, LongPress, SwipeUp, SwipeDown, SwipeLeft, SwipeRight, TwoFingerTap };
    Kind kind = Kind::Tap;
    glm::vec2 pos{0.0f}; // where it started (a swipe) or happened
    static const char* name(Kind kind); // "tap", "swipe_up", ...
    static bool fromName(const std::string& name, Kind& kind);
};

// Turns touches into taps, double taps and holds.
class GestureRecognizer {
// The times and distances that count as a tap, double tap or hold.
public:
    struct Settings {
        float tapTime = 0.25f;        // s
        float doubleTapTime = 0.3f;   // s between the taps
        float longPressTime = 0.5f;   // s
        float swipeTime = 0.45f;      // s
        float slop = 18.0f;           // px a tap or hold may wander
        float swipeDistance = 70.0f;  // px
        float doubleTapRadius = 40.0f; // px between the two taps
    } settings;

    // A finger touched at a place and time.
    void fingerDown(uint64_t id, const glm::vec2& pos, double t);
    // A finger moved.
    void fingerMove(uint64_t id, const glm::vec2& pos, double t);
    // A finger lifted.
    void fingerUp(uint64_t id, double t);
    void update(double t); // long presses fire here
    void clear();
    // What was recognised since the last take(), in order.
    std::vector<TouchGesture> take();

private:
    struct Track {
        uint64_t id;
        glm::vec2 start, pos;
        double down;
        bool moved = false, longFired = false, paired = false;
    };
    Track* find(uint64_t id);
    void emit(TouchGesture::Kind kind, const glm::vec2& pos);

    std::vector<Track> m_tracks;
    std::vector<TouchGesture> m_out;
    double m_lastTap = -1.0;
    glm::vec2 m_lastTapPos{0.0f};
    // Two fingers together: both down within tapTime, both up still.
    bool m_pairStill = false;
    double m_pairDown = 0.0;
    int m_pairUps = 0;
};

} // namespace kke
