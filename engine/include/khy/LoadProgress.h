#pragma once

#include <map>
#include <string>
#include <vector>

namespace khy {

// What the load screen's bar shows while a game starts (task 217: "sometimes
// I think the PC or command froze and I end up cancelling"). The start is a
// list of steps (each module's init(), in order); each step's share of the
// bar is how long it took last time (remembered in a small text file), so
// the bar moves at an even pace on the second start, and a step that says
// how far it is (Application::reportLoading) fills its own share. The bar
// shown never goes back and eases towards the real value, and while
// nothing new comes in it creeps a little towards the end of the step, so
// it always visibly moves.
//
// Pure logic: unit-tested (tests/test_load_progress.cpp).
class LoadProgress {
public:
    // The steps and how long each took last time (ms; missing or 0: a guess).
    void begin(const std::vector<std::string>& steps, const std::map<std::string, double>& lastMs = {});
    // Step `index` starts.
    void step(size_t index);
    // How far the current step is, 0..1, and what it is doing ("Building the town").
    void sub(float fraction, const std::string& what = {});
    // How long step `index` took, measured by the caller (for next time).
    void finished(size_t index, double ms);

    // The real fraction of the whole start, 0..1.
    float fraction() const;
    // The bar: eased and creeping, never going back. Call once a drawn frame.
    float shown(float dt);
    // The line under the bar: the step's words, or the step's name.
    const std::string& label() const { return m_label; }
    // True when the label is a module's own words (sub() with words), not the step's name.
    bool saidWords() const { return m_current < m_names.size() && m_label != m_names[m_current]; }
    size_t current() const { return m_current; } // the step now, from 0
    size_t steps() const { return m_names.size(); } // how many steps there are

    // Each step's time this start, for the file; and that file's text and back.
    const std::map<std::string, double>& measured() const { return m_measured; }
    static std::string save(const std::map<std::string, double>& ms); // "khy-load-times 1", then "<ms> <name>" lines
    static std::map<std::string, double> load(const std::string& text); // empty for other text; bad lines skipped

    static constexpr double kGuessMs = 40.0; // a step never measured
    static constexpr double kMinMs = 2.0;    // a step that took nothing still shows

private:
    std::vector<std::string> m_names;
    std::vector<double> m_start; // each step's start on the bar, 0..1
    std::vector<double> m_share;
    std::map<std::string, double> m_measured;
    size_t m_current = 0;
    float m_sub = 0.0f;
    float m_shown = 0.0f;
    float m_creep = 0.0f; // share of the current step's rest crept into
    std::string m_label;
};

} // namespace khy
