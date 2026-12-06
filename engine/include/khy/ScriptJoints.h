#pragma once
// breakable.joint* for scripts (khy/JointLibrary.h, RigidBreakables::addJoint): one library of ways to tie two parts.
//
//   local plank, stud = 3, 1                                   -- indices in breakable.structure's parts
//   breakable.joint(house, { type = "plaster", a = plank, b = stud })
//   local nail = breakable.joint(house, { type = "nail", a = plank, b = stud, pos = hit, count = 2 })
//   breakable.unjoint(nail, "pull")                            -- the claw hammer's motion: true when it let go
//   function JointLetGo(joint, info, reason) end               -- reason: "overload", "undo:pull", "broken"
namespace khy {

class ScriptVM;
class RigidBreakables;

// Registers breakable.joint, unjoint, joints, joint_get, joint_types, joint_type, load_joint_types, save_joint_types and
// the JointLetGo hook on `rigid` (the engine's own, held by ScriptBreakables).
void bindJoints(ScriptVM& vm, RigidBreakables& rigid);

} // namespace khy
