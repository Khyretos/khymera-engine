#pragma once
// No foot through the floor (task 46d-e, the body rule "no clipping"). Blending two clips (a speed mixer between a jog
// and a sprint, a crossfade, an inertialized jump) can bend a leg for a moment so the toes or the heel go under the
// ground, though neither clip does. A FootFloor knows how low the model's clips put each foot's ankle (the lowest any
// goes) and ball (where most put it on the ground); lift() raises the hips just enough that the pose shown goes no lower. It only walks the bones from the root down to
// the feet (about ten matrices a character), so a crowd pays next to nothing.
//
// ModelModule does this for every instance an AnimPlayer poses, unless the game turns it off for one
// (ModelModule::setFeetAboveFloor, Lua anim.feetAboveFloor) - a character hanging over a ledge, swimming, or with its
// own foot IK on uneven ground.

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace kke {

struct ModelData;

// The floors of one model's feet, measured once from its clips (ModelModule keeps one per model and shares it).
class FootFloor {
public:
    FootFloor() = default;
    // Finds the hips (pelvis), the ankles (foot_l, foot_r) and the balls (ball_l, ball_r) by their canonical names and
    // measures their lowest model-space height over the rest pose and every clip of `model` that stands on the floor.
    explicit FootFloor(const ModelData& model);
    // True when the rig has hips and both ankles.
    bool usable() const { return m_hips >= 0 && m_bones[0] >= 0 && m_bones[1] >= 0; }
    // Raises the hips in `locals` (each bone's local transform, as poseToLocals makes them) so no ankle or ball is
    // lower than the clips ever put it. Returns the lift (m, model-space up; 0 when nothing was under the floor).
    float lift(const ModelData& model, std::vector<glm::mat4>& locals) const;
    // The floors: ankle left, ankle right, ball left, ball right (model space y, m); a missing ball keeps 0.
    const std::array<float, 4>& floors() const { return m_floor; }
    // A clip of the model that doesn't stand on the floor: its feet go more than kOffFloor under where most clips'
    // lowest is (swimming, hanging from a ledge, falling). It is left out of the floors, and while it plays (any weight
    // over a tenth) the floor isn't kept, so a swimmer isn't pulled up out of the water, nor a jump lifted in the air.
    // The UAL mannequin: the swims (feet a metre down) and Jump_Loop (toes pointed 8 cm down); the walk's toe-off
    // (3 cm) still stands.
    static constexpr float kOffFloor = 0.05f;
    // True for such a clip (an index into the model's clips).
    bool offFloor(int clip) const { return clip >= 0 && size_t(clip) < m_offFloor.size() && m_offFloor[size_t(clip)]; }

private:
    int m_hips = -1;
    std::array<int, 4> m_bones{ -1, -1, -1, -1 }; // ankle l, ankle r, ball l, ball r
    std::array<float, 4> m_floor{ 0.0f, 0.0f, 0.0f, 0.0f };
    std::vector<int> m_chain; // the bones from the roots down to the feet, parents first
    std::vector<char> m_offFloor; // per clip of the model
};

} // namespace kke
