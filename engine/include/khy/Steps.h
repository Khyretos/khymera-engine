#pragma once

// A loop over evenly spaced float values, without a float loop counter: `for (float x : khy::steps(0.0f, 1.0f, 0.25f))`
// gives 0, 0.25, 0.5, 0.75, 1. Each value is start + i * step, so errors do not add up as they do with `x += step`, and
// the number of rounds is the same on every machine. A negative step counts down.

#include <cstddef>
#include <cstdint>

namespace khy {

// The values of a stepped loop; made by steps() and stepsBelow().
template <class T>
class StepRange {
public:
    // Start, the end, the step; `inclusive`: the end itself is in the range when it is reached.
    StepRange(T start, T end, T step, bool inclusive) : m_start(start), m_end(end), m_step(step), m_inclusive(inclusive) {}

    // Walks the values.
    class Iterator {
    public:
        Iterator(const StepRange* range, int64_t index) : m_range(range), m_index(index) {}
        // The value now.
        T operator*() const { return m_range->at(m_index); }
        // To the next value.
        Iterator& operator++() {
            ++m_index;
            return *this;
        }
        // True while there is a value here; the only comparison a range-for makes is against end().
        bool operator!=(const Iterator& /*end*/) const { return m_range->inside(m_index); }

    private:
        const StepRange* m_range;
        int64_t m_index;
    };

    // The first value.
    Iterator begin() const { return Iterator(this, 0); }
    // Past the last value.
    Iterator end() const { return Iterator(this, 0); }

private:
    T at(int64_t i) const { return m_start + static_cast<T>(i) * m_step; } // the i-th value: start + i * step
    bool inside(int64_t i) const { // the i-th value is before the end (or on it when inclusive); never with step 0
        const T v = at(i);
        if (m_step == T(0)) return false;
        if (m_step > T(0)) return m_inclusive ? v <= m_end : v < m_end;
        return m_inclusive ? v >= m_end : v > m_end;
    }
    T m_start, m_end, m_step;
    bool m_inclusive;
};

// start, start + step, ... up to and including `end` (down to it when the step is negative). A zero step gives nothing.
template <class T>
StepRange<T> steps(T start, T end, T step) {
    return StepRange<T>(start, end, step, true);
}

// The same, but `end` itself is not in the range.
template <class T>
StepRange<T> stepsBelow(T start, T end, T step) {
    return StepRange<T>(start, end, step, false);
}

} // namespace khy
