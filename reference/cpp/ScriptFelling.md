# khy/ScriptFelling.h

Credit: see khy/FellingWorld.h. felling.* for scripts (khy/FellingWorld.h, task 180): trees cut where an axe hits them, falling on the wood left.

- `void bindFelling(ScriptVM& vm, FellingWorld& felling)`: Registers felling.tree, of, chop and get on `felling`, and its TreeFall(id, t) hook.
