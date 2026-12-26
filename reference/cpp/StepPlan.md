# khy/StepPlan.h

How one rendered frame turns real time into simulation steps (Application's loop; docs/TIMESTEP.md, G694).

- `enum class StepMode : uint8_t`: Variable: the frame's own time, in up to catchUp equal ticks of at most maxStep each. Real speed down to 1 / (catchUp * maxStep) fps; ticks change length with the frame rate, so physics is not repeatable and a long tick (a low frame rate) is less stable (stacks, fast thin things). For tools and games that care more about wall time than about the same result twice.
- `struct StepPlan`: One frame's ticks (planSteps).
- `inline StepPlan planSteps(StepMode mode, float accumulator, float frameDt, float fixedDt, uint32_t catchUp, float maxStep)`: The ticks for one frame of `frameDt` s: fixed (accumulator carried, at most catchUp ticks of fixedDt) or variable (up to catchUp ticks of at most maxStep). Pure, for Application::run and tests/test_step_plan.cpp.
