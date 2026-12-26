# khy/SwordForm.h

The sword form: a one-handed sword's guard and cuts as hand paths, for a body whose clips swing a sword badly (Kees 2026-11-26, the dungeon spar: the guard held the sword inward, "if somebody kicks the person, he could cut himself"; the cuts made "some weird backhand swing" and "a very strange double movement"; "you hold the sword in front of you, and if you swing, you kind of extend your arm out, and then you swing inwards"; a combo goes on from where the last cut left the arm).

- `struct SwordKey`: One moment of the form: where the hand is (from the shoulder, in arm lengths, the body's frame), which way the blade points (its tip) and which way its edge faces (the way it cuts).
- `SwordKey swordGuard()`: The form's keys: the middle guard, and a cut's chamber, strike and end.
- `void swordCut(SwingFrom from, SwordKey out[3])`: The three keys of the cut that comes `from` that side (Any = the guard's own thrust).
- `SwordKey mixSwordKeys(const SwordKey& a, const SwordKey& b, float t)`: Between two keys: the hand on an arc about the shoulder (its way turned, its reach eased), the tip and the edge turned. `t` 0..1.
- `class SwordForm`: Where the form is: a cut's phases (from the combat's wind-up, strike and recovery times) or the guard.
- `void start(SwingFrom from, float windup, float active, float recovery)`: A cut begins now, from wherever the blade is: wind-up to the chamber over `windup` seconds, to the strike over `active`, to the end over the first third of `recovery`, then back to the guard over the rest.
- `void toGuard(float seconds = 0.25f)`: Back to the guard from where it is (a block, a stagger, a cancelled swing), over `seconds`.
- `void update(float dt)`: moves the form on by dt seconds
- `const SwordKey& now() const`: the key this frame
- `bool cutting() const`: in a cut (not settling to or holding the guard)
- `void applySwordForm(const ModelData& rig, std::vector<glm::mat4>& bones, const TwoBoneChain& chain, const SwordKey& key, const glm::vec3& alongInHand, const glm::vec3& edgeInHand, bool left, float weight)`: Puts the sword arm in `key` on model-space bones (ModelModule's pose modifier): `chain` the arm (upper arm, forearm, hand), `alongInHand` and `edgeInHand` the blade's length and its edge in the hand bone's frame, `left` a left-handed form (x mirrored), `weight` 0..1 how much of the clip's arm it takes over.
