// Balance rules for the feet (bug 218-34). Private to the procedural animation layer:
// CharacterIk calls these from lockFeet. Settings: CharacterIk::Settings::Balance.
#pragma once

#include <glm/glm.hpp>

namespace khy::balance {

// How far `point` is ahead of `pelvis` along `heading` (unit, flat).
float ahead(const glm::vec3& point, const glm::vec3& pelvis, const glm::vec3& heading);

// A swinging foot's point no further than `aheadMax` ahead of the pelvis, when the standing
// foot is already more than `aheadMax` ahead (both feet ahead of the hips: the body would fall
// back). Only the part along `heading` changes. Returns the point, moved or not.
glm::vec3 capSwing(const glm::vec3& point, const glm::vec3& pelvis, const glm::vec3& heading, float standingAhead, float aheadMax);

// A foot letting go, at `point`: no further ahead along `heading` than both where it was held
// (`held`) and where the clip has it (`clip`), and no higher or lower than both.
glm::vec3 between(const glm::vec3& point, const glm::vec3& held, const glm::vec3& clip, const glm::vec3& heading);

// A foot stepping while the body stands, its ankle going to `ankle`, the other foot `otherAhead` ahead of the pelvis: with the
// other ahead, the step lands no further ahead than the pelvis, so the feet straddle the body. Returns how far back along
// `heading` to move the step's spot (0 = as it is), `maxBack` at most.
float standStepBack(const glm::vec3& ankle, const glm::vec3& pelvis, const glm::vec3& heading, float otherAhead, float maxBack);

} // namespace khy::balance
