# khy/PeopleLibrary.h

People a player can pick as their body in a start menu (docs/OUTFITS.md "Synty people"): the POLYGON City Characters, drawn over a game's own rig. The game keeps animating its mannequin (clips, IK, hands on holds) and each frame PoseRetarget copies that pose onto the person, so every body moves exactly as the mannequin would.

- `class PeopleLibrary`: Without the pack there are no people (any() is false): the menu offers only the mannequin, and a person picked on another machine is drawn as the mannequin here.
- `static const std::vector<std::string>& names()`: "Jock", "Tourist", ...
- `static const char* assetOf(int person)`: "SK_Character_Jock" (person >= 1)
- `void scan(const std::string& logName)`: Finds the pack (KHY_ASSETS_DIR, KHY_SYNTY_DIR, assets/synty).
- `bool any() const`: scan found at least one person
- `bool has(int person) const`: person (from 1) was found
- `struct Body`: One body: its model and how its pose is retargeted.
- `const Body* body(int person, ModelModule& models, const ModelData& rig)`: The person's model (added to `models` the first time) and how to pose it from `rig`'s poses; nullptr when it can't be drawn here.
- `static void follow(ModelModule& models, ModelModule::InstanceId instance, const Body& body, const std::vector<glm::mat4>& rigLocals, const glm::mat4& rigTransform)`: Poses and places `instance` (spawned from body.model) as the rig's instance is: its bone locals this frame and its transform.
