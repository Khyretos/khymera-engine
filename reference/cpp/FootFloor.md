# khy/FootFloor.h

No foot through the floor (task 46d-e, the body rule "no clipping"). Blending two clips (a speed mixer between a jog and a sprint, a crossfade, an inertialized jump) can bend a leg for a moment so the toes or the heel go under the ground, though neither clip does. A FootFloor knows how low the model's clips put each foot's ankle (the lowest any goes) and ball (where most put it on the ground); lift() raises the hips just enough that the pose shown goes no lower. It only walks the bones from the root down to the feet (about ten matrices a character), so a crowd pays next to nothing.

- `class FootFloor`: The floors of one model's feet, measured once from its clips (ModelModule keeps one per model and shares it).
- `bool usable() const`: True when the rig has hips and both ankles.
- `float lift(const ModelData& model, std::vector<glm::mat4>& locals) const`: Raises the hips in `locals` (each bone's local transform, as poseToLocals makes them) so no ankle or ball is lower than the clips ever put it. Returns the lift (m, model-space up; 0 when nothing was under the floor).
- `const std::array<float, 4>& floors() const`: The floors: ankle left, ankle right, ball left, ball right (model space y, m); a missing ball keeps 0.
- `bool offFloor(int clip) const`: True for such a clip (an index into the model's clips).
