# khy/AutoRig.h

Credit: original (task 60: no source found in the code, docs or notes, so written here): skin weights from the nearest bone segments, smoothed over the surface. Related, not the source: Baran and Popovic 2007, "Automatic Rigging and Animation of 3D Characters" (Pinocchio), a fuller method.

- `struct AutoRigOptions`: The reference needs UE-style bone names (pelvis, spine_01..03, neck_01, Head, clavicle_l, upperarm_l, lowerarm_l, hand_l, thigh_l, calf_l, foot_l, ball_l and the _r side), which UAL, Mixamo-renamed and Synty rigs have. The body must stand upright on y = 0, arms away from the body (not touching the hips), legs apart.
- `struct AutoRigReport`: How an auto-rig went: whether it worked and why not.
- `AutoRigReport autoRigHumanoid(ModelData& body, const ModelData& reference, const AutoRigOptions& options = {})`: `body`: the mesh (meters, +Y up). On success it becomes a skinned model with the reference's bones (no clips) in the reference's rest pose. `reference`: a skinned humanoid with that skeleton (its mesh is unused).
