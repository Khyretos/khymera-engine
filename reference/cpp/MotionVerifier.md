# khy/MotionVerifier.h

Credit: original (no outside source): the checks are written from Kees's request (2026-11-23, quoted below); the numbers they test are the engine's own limits (khy/AnimEdits.h, khy/MotionLimits.h). Procedural animation verifier (Kees 2026-11-23: "a verification tool of testing the situation it is being programmed for ... whether all the movement is flawless ... what body parts moved beyond their limits that caused this, and how can we tweak that against the numbers"). Hardening by testing.

- `class MotionVerifier`: Checks a body's pose every frame against a person's limits and reports per body part (task 218-34).
- `enum class Kind`: What a violation is about: a joint past its range, an overlap, a grip, a reach, the balance, both feet up, footing, fluidity, a twitch.
- `static const char* kindName(Kind k)`: The kind's name as the report prints it.
- `struct Limits`: How far a pose may go before it counts (every number has a default).
- `struct Target`: One thing the body should do this frame, checked against where it went.
- `struct Socket`: A hand socketed to an equipped item (Kees 2026-11-26: "slotted hands should never move from position if they're on an equipped item"): where the item is this frame and where the hand bone (the wrist) sits in the item's own space, which never changes while it is held. The verifier measures the drawn wrist in the item's space; a hand sliding along the handle, or the item gliding through the hands, fails, whatever its targets said.
- `struct Frame`: This frame's body and what it should do.
- `struct Violation`: One violation of one kind on one body part: how often, the worst, and what to tune.
- `struct Report`: What a run of frames found: the frames checked, the bad ones and the violations, worst first.
- `bool pass() const`: True when nothing was found, twitches included. Floating is reported but not a gate yet (open: a held foot hangs over the lower tread on most stairs flights at a jog; see count(Kind::Floating) and the walk-demo test's ratchet).
- `uint64_t count(Kind k) const`: frames of that kind, all parts
- `std::string text() const`: for a log or a test's output: one line a violation, PASS/FAIL first
- `std::string json() const`: for the CLI and MCP
- `bool valid() const`: False when the rig was missing: such a verifier checks nothing.
- `Limits& limits()`: The limits in use, to tune before the first frame.
- `const Limits& limits() const`: The limits in use.
- `int feed(const Frame& frame)`: Checks one frame; returns how many kinds of violation it had (0: clean).
- `const std::string& lastLine() const`: This frame's violations as one line ("calf_r 12 deg past, both feet up"): empty when clean.
- `Report report() const`: everything fed so far, summed up
- `void clear()`: forgets every frame fed (a new run)
- `float tipSinkWorst() const`: The deepest a toe tip has been under the ground under it, in m (task 46; 0 with no ground query).
- `struct LocomotionScenario`: A headless scenario on the engine's own layers (khy::CharacterIk as the starter player runs it): a clip mix played at a speed profile over a ground profile, with things held, every frame verified. The kerb, the run start and the carry tests are scenarios; the CLI runs them by name.
- `bool runLocomotionScenario(const ModelData& rig, const LocomotionScenario& scenario, MotionVerifier::Report& out, const CharacterIk::Settings* settings = nullptr, const MotionVerifier::Limits* limits = nullptr)`: Runs it with the UAL clips in `rig` (Idle_Loop, Walk_Loop, Jog_Fwd_Loop); `settings` the CharacterIk settings to try (nullptr: the starter player's). False when the rig lacks the clips.
- `struct SuiteScenario`: A scenario of a suite (task 218-36, Kees: "10 scenarios per layer: 5 ok, 3 hard, 2 impossible"). OK: the layer must do it flawlessly. Hard: it should, and today may not (reported, not failed). Impossible: nothing a body could do; handled gracefully means no glitch (no joint past its limit, no both feet up): stop, climb or step over, never a pop. `film` is what the PC films to look at it; `what` says it in plain words.
- `enum class Tier`: (see above)
- `std::vector<SuiteScenario> scenarioSuite(const std::string& layer)`: The suite for a layer: "stairs" (more follow: kerbs, slopes, mantles). Empty for an unknown layer.
- `const char* tierName(SuiteScenario::Tier t)`: The tier's name: "ok", "hard", "impossible".
