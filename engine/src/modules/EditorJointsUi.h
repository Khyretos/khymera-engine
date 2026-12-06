#pragma once
// The editor's Joint types section (Level panel): every type in khy::JointLibrary as editable rows, saved to the game's
// joints.json. The same list breakable.joint_types / breakable.joint_type read and change.
#include "khy/JointLibrary.h"

#include <string>

namespace khy {

// Draws the section's rows. `file` is where Save writes (<game>/joints.json); `note` shows the last result. True when
// something changed (so the caller can tell the running game: RigidBreakables::jointTypesChanged).
bool drawJointTypes(JointLibrary& library, const std::string& file, std::string& note);

} // namespace khy
