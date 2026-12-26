# khy/ScriptJoints.h

breakable.joint* for scripts (khy/JointLibrary.h, RigidBreakables::addJoint): one library of ways to tie two parts.

- `void bindJoints(ScriptVM& vm, RigidBreakables& rigid)`: Registers breakable.joint, unjoint, joints, joint_get, joint_types, joint_type, load_joint_types, save_joint_types and the JointLetGo hook on `rigid` (the engine's own, held by ScriptBreakables).
