#include "kke/TouchGestures.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kke {

TouchGestures::Finger* TouchGestures::find(uint64_t id) {
    for (Finger& f : m_fingers)
        if (f.id == id) return &f;
    return nullptr;
}

void TouchGestures::fingerDown(uint64_t id, const glm::vec2& pos) {
    if (Finger* f = find(id)) {
        f->pos = pos; // a repeated down (lost up event): just move it
        return;
    }
    m_fingers.push_back({ id, pos });
    if (m_fingers.size() >= 2) m_multi = true;
}

void TouchGestures::fingerMove(uint64_t id, const glm::vec2& pos) {
    Finger* f = find(id);
    if (!f) return;
    const bool inGesture = m_fingers.size() >= 2 && (f == &m_fingers[0] || f == &m_fingers[1]);
    if (!inGesture) {
        f->pos = pos;
        return;
    }
    // One finger of the pair moved: compare the pair before and after.
    const glm::vec2 a0 = m_fingers[0].pos, b0 = m_fingers[1].pos;
    f->pos = pos;
    const glm::vec2 a1 = m_fingers[0].pos, b1 = m_fingers[1].pos;
    const glm::vec2 d0 = b0 - a0, d1 = b1 - a1;
    const float len0 = glm::length(d0), len1 = glm::length(d1);
    m_frame.pan += (a1 + b1) * 0.5f - (a0 + b0) * 0.5f;
    if (len0 > 1e-3f && len1 > 1e-3f) {
        m_frame.pinch *= len1 / len0;
        // Screen y points down, so negate to make counter-clockwise positive.
        float twist = -(std::atan2(d1.y, d1.x) - std::atan2(d0.y, d0.x));
        if (twist > 3.14159265f) twist -= 6.28318531f;
        if (twist < -3.14159265f) twist += 6.28318531f;
        m_frame.twist += twist;
    }
    m_frame.active = true;
}

void TouchGestures::fingerUp(uint64_t id) {
    m_fingers.erase(std::remove_if(m_fingers.begin(), m_fingers.end(), [&](const Finger& f) { return f.id == id; }), m_fingers.end());
    if (m_fingers.empty()) m_multi = false;
}

void TouchGestures::clear() {
    m_fingers.clear();
    m_multi = false;
    m_frame = Frame{};
}

TouchGestures::Frame TouchGestures::take() {
    Frame f = m_frame;
    m_frame = Frame{};
    return f;
}

const char* TouchGesture::name(Kind kind) {
    switch (kind) {
    case Kind::Tap: return "tap";
    case Kind::DoubleTap: return "double_tap";
    case Kind::LongPress: return "long_press";
    case Kind::SwipeUp: return "swipe_up";
    case Kind::SwipeDown: return "swipe_down";
    case Kind::SwipeLeft: return "swipe_left";
    case Kind::SwipeRight: return "swipe_right";
    case Kind::TwoFingerTap: return "two_finger_tap";
    }
    return "tap";
}

bool TouchGesture::fromName(const std::string& name, Kind& kind) {
    for (int k = 0; k <= static_cast<int>(Kind::TwoFingerTap); ++k)
        if (name == TouchGesture::name(static_cast<Kind>(k))) {
            kind = static_cast<Kind>(k);
            return true;
        }
    if (name == "hold") {
        kind = Kind::LongPress; // the prompt pictures' name for it
        return true;
    }
    return false;
}

GestureRecognizer::Track* GestureRecognizer::find(uint64_t id) {
    for (Track& t : m_tracks)
        if (t.id == id) return &t;
    return nullptr;
}

void GestureRecognizer::emit(TouchGesture::Kind kind, const glm::vec2& pos) { m_out.push_back({ kind, pos }); }

void GestureRecognizer::fingerDown(uint64_t id, const glm::vec2& pos, double t) {
    if (find(id)) return;
    m_tracks.push_back({ id, pos, pos, t });
    if (m_tracks.size() == 2) {
        // A second finger: neither makes one-finger gestures now; maybe a two-finger tap.
        for (Track& tr : m_tracks) tr.paired = true;
        m_pairStill = t - m_tracks[0].down <= static_cast<double>(settings.tapTime) && !m_tracks[0].moved;
        m_pairDown = t;
        m_pairUps = 0;
    } else if (m_tracks.size() > 2) {
        m_pairStill = false;
        for (Track& tr : m_tracks) tr.paired = true;
    }
}

void GestureRecognizer::fingerMove(uint64_t id, const glm::vec2& pos, double) {
    Track* tr = find(id);
    if (!tr) return;
    tr->pos = pos;
    if (glm::length(pos - tr->start) > settings.slop) {
        tr->moved = true;
        if (tr->paired) m_pairStill = false;
    }
}

void GestureRecognizer::fingerUp(uint64_t id, double t) {
    Track* tr = find(id);
    if (!tr) return;
    const Track done = *tr;
    m_tracks.erase(m_tracks.begin() + (tr - m_tracks.data()));
    if (done.paired) {
        if (m_pairStill && !done.moved && ++m_pairUps == 2 && t - m_pairDown <= static_cast<double>(settings.tapTime) * 1.6) emit(TouchGesture::Kind::TwoFingerTap, done.start);
        if (m_tracks.empty()) m_pairStill = false;
        return;
    }
    const double held = t - done.down;
    const glm::vec2 d = done.pos - done.start;
    if (!done.moved && !done.longFired && held <= static_cast<double>(settings.tapTime)) {
        emit(TouchGesture::Kind::Tap, done.start);
        if (m_lastTap >= 0.0 && t - m_lastTap <= static_cast<double>(settings.doubleTapTime) && glm::length(done.start - m_lastTapPos) <= settings.doubleTapRadius) {
            emit(TouchGesture::Kind::DoubleTap, done.start);
            m_lastTap = -1.0; // a third tap starts a new pair
        } else {
            m_lastTap = t;
            m_lastTapPos = done.start;
        }
        return;
    }
    if (held <= static_cast<double>(settings.swipeTime) && glm::length(d) >= settings.swipeDistance) {
        const float ax = std::abs(d.x), ay = std::abs(d.y);
        if (ax >= 2.0f * ay) emit(d.x > 0.0f ? TouchGesture::Kind::SwipeRight : TouchGesture::Kind::SwipeLeft, done.start);
        else if (ay >= 2.0f * ax) emit(d.y > 0.0f ? TouchGesture::Kind::SwipeDown : TouchGesture::Kind::SwipeUp, done.start); // screen y points down
    }
}

void GestureRecognizer::update(double t) {
    for (Track& tr : m_tracks)
        if (!tr.paired && !tr.moved && !tr.longFired && t - tr.down >= static_cast<double>(settings.longPressTime)) {
            tr.longFired = true;
            emit(TouchGesture::Kind::LongPress, tr.start);
        }
}

void GestureRecognizer::clear() {
    m_tracks.clear();
    m_out.clear();
    m_lastTap = -1.0;
    m_pairStill = false;
}

std::vector<TouchGesture> GestureRecognizer::take() { return std::exchange(m_out, {}); }

} // namespace kke
