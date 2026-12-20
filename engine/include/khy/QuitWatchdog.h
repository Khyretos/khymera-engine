#pragma once
// Credit: original (written here for G239 / row 30; no outside source).
// The quit watchdog's clock (Application.cpp): once the main loop has ended, the teardown gets kGraceSeconds; past that
// the watchdog says which step never finished and ends the process, so a quit never hangs. Finishing a film
// (KHY_VIDEO_RECORD, ./khy record) is not counted against that grace, up to kFilmSeconds: encoding a long film's last
// pictures and writing its file can take longer than the grace, and ending the process then left a 0-byte film
// (BUILD's KD batch on a5bb6ba30: "quitting took longer than 8 s, stuck while finishing the last frame").

namespace khy {

// Counts the teardown's seconds after the main loop has ended, leaving out the time spent finishing a film.
class QuitClock {
public:
    static constexpr double kGraceSeconds = 8.0;  // the teardown, film left out
    static constexpr double kFilmSeconds = 300.0; // the most a film may take to finish before it counts too

    // `dt` seconds have gone by; `filmFinishing` while the film is being finished. True when the process should end now.
    bool tick(double dt, bool filmFinishing) {
        if (dt <= 0.0) return m_teardown >= kGraceSeconds;
        if (filmFinishing && m_film < kFilmSeconds) {
            m_film += dt;
            return false;
        }
        m_teardown += dt;
        return m_teardown >= kGraceSeconds;
    }
    double teardownSeconds() const { return m_teardown; } // counted against the grace
    double filmSeconds() const { return m_film; }         // spent finishing the film (not counted, up to kFilmSeconds)

private:
    double m_teardown = 0.0;
    double m_film = 0.0;
};

} // namespace khy
