# khy/Steps.h

A loop over evenly spaced float values, without a float loop counter: `for (float x : khy::steps(0.0f, 1.0f, 0.25f))` gives 0, 0.25, 0.5, 0.75, 1. Each value is start + i * step, so errors do not add up as they do with `x += step`, and the number of rounds is the same on every machine. A negative step counts down.

- `class StepRange`: The values of a stepped loop; made by steps() and stepsBelow().
- `class Iterator`: Walks the values.
- `Iterator begin() const`: The first value.
- `Iterator end() const`: Past the last value.
- `StepRange<T> steps(T start, T end, T step)`: start, start + step, ... up to and including `end` (down to it when the step is negative). A zero step gives nothing.
- `StepRange<T> stepsBelow(T start, T end, T step)`: The same, but `end` itself is not in the range.
