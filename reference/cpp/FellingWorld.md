# khy/FellingWorld.h

Credit: original (written here for task 180; no outside source). The physics: khy/Felling.h. Trees that can be felled in a game (task 180 step 1): khy/Felling.h's notch and hinge, with the tree's own model cut into a stump and a top drawn in its place, and the top falling in the physics world on a hinge that tears.

- `class FellingWorld`: The trees a game can fell: each one's notch, its cut model drawn in its place and its top falling on a hinge.
- `struct Tree`: A tree on the way down, or down.
- `struct Piece`: Step 2: once it is down, its top as pieces: logs (bucked by chops) and the branches that snapped off on landing.
- `std::function<void(TreeId, const Tree&)> onFall`: Called once a tree has started to fall (from the next update()), with its stump's and top's classes ("log"...).
- `std::function<void(TreeId, const Tree&)> onLand`: Called once its top is down (from update()): its pieces, the branches that snapped off with it.
- `TreeId add(uint32_t instance, const std::string& owner)`: Makes a placed model a tree that can be felled; 0 when it is not a model.
- `ChopResult chop(TreeId tree, const glm::vec3& point, const glm::vec3& blade, float energy)`: A chop at `point` by a blade moving along `blade` with `energy` J (world space). Cuts its notch (the cut model is drawn in its place from the first chop on) and starts its fall when the hinge left can't hold it. On a tree that is down, a chop on one of its logs cuts across it, and through, bucks it into two (step 2).
- `const Tree* tree(TreeId id) const`: The tree (null for an unknown id).
- `TreeId treeOf(uint32_t instance) const`: The tree an instance is (its own copy, or one of its pieces); 0 when none.
- `void update(float dt)`: Every fixed step: the falling tops drawn where their bodies are; a hinge tipped past its tear angle lets go; a top whose crown stops hard lands: the branches that stopped hardest snap off; debris fades.
- `void release(const std::string& owner)`: Takes away `owner`'s trees (their pieces, bodies and hinges); their own copies are shown again.
- `void clear()`: every tree
- `size_t size() const`: trees it holds
