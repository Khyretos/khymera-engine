// Balance rules for the feet (bug 218-34). See Balance.h and README.md here.
//
// Kees's rules (2026-11-23): the centre of mass stays over the support; never both feet
// forward of the hips; no step stretched to the leg's limit without a reason. The body's
// centre of mass is taken as the pelvis: in a standing adult it sits in the pelvis, just in front
// of the sacrum (D. A. Winter, "Biomechanics and Motor Control of Human Movement", Wiley).
//
// Learned from: J. Perry & J. M. Burnfield, "Gait Analysis: Normal and Pathological Function",
// 2nd ed., SLACK 2010 (the standing knee's 15-20 degrees at loading response, 5 at mid-stance);
// D. A. Winter, "Biomechanics and Motor Control of Human Movement", Wiley, 4th ed. 2009 (the
// centre of mass over the base of support). The rules themselves are Kees's (bug 218-34).
#include "Balance.h"

#include <algorithm>

namespace khy::balance {

float ahead(const glm::vec3& point, const glm::vec3& pelvis, const glm::vec3& heading) {
    return glm::dot(glm::vec3(point.x - pelvis.x, 0.0f, point.z - pelvis.z), heading);
}

glm::vec3 capSwing(const glm::vec3& point, const glm::vec3& pelvis, const glm::vec3& heading, float standingAhead, float aheadMax) {
    if (standingAhead <= aheadMax) return point;
    const float a = ahead(point, pelvis, heading);
    if (a <= aheadMax) return point;
    return point - heading * (a - aheadMax);
}

float standStepBack(const glm::vec3& ankle, const glm::vec3& pelvis, const glm::vec3& heading, float otherAhead, float maxBack) {
    if (otherAhead <= 0.0f) return 0.0f;
    return std::clamp(ahead(ankle, pelvis, heading), 0.0f, std::max(0.0f, maxBack));
}

glm::vec3 between(const glm::vec3& point, const glm::vec3& held, const glm::vec3& clip, const glm::vec3& heading) {
    const float p = glm::dot(point, heading), h = glm::dot(held, heading), c = glm::dot(clip, heading);
    // Ahead only: behind both is the hold's gap easing away as the clip's foot runs on (a stair's
    // stalled body), which clamping there turned into jerks.
    const float want = std::min(p, std::max(h, c));
    glm::vec3 out = point + heading * (want - p);
    // And no higher (or lower) than both: the hold's gap added to a clip foot already lifting
    // threw the back foot up to 61 cm on a run start, the clip's own 42.
    out.y = std::clamp(out.y, std::min(held.y, clip.y), std::max(held.y, clip.y));
    return out;
}

} // namespace khy::balance
