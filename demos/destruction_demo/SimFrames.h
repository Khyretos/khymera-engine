#pragma once
// The destruction demo's env switches (KHY_DESTRUCT_AUTOFIRE, _DETONATE, _HUNT, _SWING ...) are written in "frames". A frame here is a
// 60th of a simulated second, not a drawn frame (task 13): a video run draws 60 frames a second and a benchmark run 190, so "frame 120"
// was 2 s into the scene in one and 0.6 s in the other, and a C4 charge set off then met a wall that had not settled or no charge
// placed yet ("9 of 9 rays through the hole" against "0 of 9"). With KHY_FIXED_DT=60 the count is the frames drawn, as before.
#include <cmath>

namespace khy_destruct {

// Counts simulated 60ths of a second from the frame times it is given.
class SimFrames {
public:
    // Call once a frame with the frame's time in seconds.
    void advance(double dt) {
        m_seconds += dt;
        m_before = m_frame;
        m_frame = int(m_seconds * 60.0 + 1e-4);
    }
    // The count of 60ths so far (the old frame number at 60 fps).
    int frame() const { return m_frame; }
    // A multiple of n was passed since the frame before (frame % n == 0 when one frame is one 60th).
    bool every(int n) const { return n > 0 && m_frame / n > m_before / n; }
    // Frame n was reached by this frame (frame == n when one frame is one 60th).
    bool reached(int n) const { return m_before < n && m_frame >= n; }

private:
    double m_seconds = 0.0;
    int m_frame = 0, m_before = 0;
};

} // namespace khy_destruct
