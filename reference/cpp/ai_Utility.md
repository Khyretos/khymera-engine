# khy/ai/Utility.h

Utility AI: the decision layer. Every action an agent could take gets a score in [0, 1]; the best one wins. A score is the product of "considerations", each one input (hunger, how close the threat is, ...) read through a response curve. This is the "Infinite Axis Utility System" as Dave Mark and Mike Lewis present it ("Building a Better Centaur", GDC 2015; "Improving AI Decision Modeling Through Utility Theory", GDC 2010), including its compensation factor so an action with many considerations isn't punished for having them.

- `struct Curve`: A response curve maps an input in [0, 1] to a score in [0, 1]. The standard shapes (Mark/Lewis): x is clamped to [0, 1] first.
- `enum class Kind : uint8_t`: 
- `float evaluate(float x) const`: The score for an input x.
- `static Curve linear(float slope = 1.0f, float yShift = 0.0f)`: A straight line with this slope.
- `static Curve inverse()`: The score falls as the input rises.
- `static Curve quadratic(float exponent = 2.0f, bool invert = false)`: A curve of x to a power; `invert` flips it.
- `static Curve logistic(float mid = 0.5f, float steepness = 10.0f, bool invert = false)`: S rising around `mid` with `steepness`.
- `static Curve step(float threshold = 0.5f, bool invert = false)`: A jump at the threshold; `invert` flips it.
- `static Curve constant(float value)`: A fixed score.
- `bool curveKindFromName(const std::string& name, Curve::Kind& out)`: Parses "linear", "inverse", "quadratic", "logistic", "logit", "step", "constant" (case-insensitive). False for anything else.
- `const char* curveKindName(Curve::Kind kind)`: "linear", "quadratic"...: the names back
- `struct Consideration`: One reason for an action: an input and the curve that scores it.
- `struct UtilityAction`: One thing the agent could do: its name, behaviour, weight and reasons.
- `float scoreAction(const UtilityAction& action, const InputFn& inputs)`: Product of the considerations with the compensation factor, times weight. An action with no considerations scores its weight.
- `struct Choice`: What was chosen: the action's index and its score.
- `Choice chooseAction(const std::vector<UtilityAction>& actions, const InputFn& inputs, int current, const std::function<bool(int)>& blocked = {}, const std::vector<float>& bonus = {})`: Picks the best action. `current` (or -1) gets its momentum bonus; `blocked(i)` true skips an action (cooling down). `bonus` (one per action, or empty) is added to the score of actions that already score above 0: what a LearnedPolicy leans towards.
- `std::vector<float> scoreAll(const std::vector<UtilityAction>& actions, const InputFn& inputs)`: Every action's score (for debug overlays and the node editor's "why").
