# khy/BodyMeasure.h

Tape-measure numbers of a Human's body (docs/CHARACTER_CREATOR_PLAN.md, section 4): what a body type is checked against, so "curvy" can never again mean hips far wider than the shoulders. Everything is read off the shaped skin vertices, so the same sliders give the same numbers on every machine. Pure CPU, unit-tested in tests/test_body_measure.cpp.

- `struct BodyMeasure`: Tape-measure numbers of a Human's body (docs/CHARACTER_CREATOR_PLAN.md, section 4): what a body type is checked against, so "curvy" can never again mean hips far wider than the shoulders. Everything is read off the shaped skin vertices, so the same sliders give the same numbers on every machine. Pure CPU, unit-tested in tests/test_body_measure.cpp.
- `std::string describe(const BodyMeasure& m)`: One line for logs and the measure tool.
- `struct BodyLandmarks`: The landmarks the pure measuring needs, in metres, +Y up.
- `BodyMeasure measurePoints(const std::vector<glm::vec3>& skin, const std::vector<uint8_t>& isArm, const BodyLandmarks& landmarks)`: The pure part, no Human needed: skin points, a flag per point for "arm or hand" (left out of the torso levels), the landmarks.
- `class BodyMeasurer`: Measures bodies of one pack: finds the skin and the arms once.
- `BodyMeasure measure(const Human& human) const`: The tape-measure numbers of this human's baked body.
- `BodyMeasure measureBody(const Human& human)`: Measures once (builds a BodyMeasurer): fine for a tool or a test; use a BodyMeasurer when measuring many times.
- `struct BodyTargets`: What a body type aims for. A ratio left at its default is not checked.
- `struct BodyFit`: What fitProportions did: the numbers before and after, and how often it measured.
- `BodyFit fitProportions(Human& human, const BodyTargets& targets)`: Moves the hip, buttock and waist circumference sliders (and nothing else) the least that puts the body inside the targets: hips narrower until hipToShoulder is under its limit, then the waist in or out until waistToHip is inside its band. Bisection over the sliders, so it costs about 20 measurements: for choosing a body type, not for a drag. A slider already inside the targets is left alone.
