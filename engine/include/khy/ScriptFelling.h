#pragma once

// Credit: see khy/FellingWorld.h.
// felling.* for scripts (khy/FellingWorld.h, task 180): trees cut where an axe hits them, falling on the wood left.
//
//   local tree = felling.tree(oak)                               -- a placed model (models.spawn)
//   local r = felling.chop(tree, hit.pos, swing.dir, 60)         -- r.cut, r.depth, r.share, r.falls
//   function TreeFall(id, t) physics.remove(oakBody) end         -- t.top_class "log", t.stump_class ...
namespace khy {

class ScriptVM;
class FellingWorld;

// Registers felling.tree, of, chop and get on `felling`, and its TreeFall(id, t) hook.
void bindFelling(ScriptVM& vm, FellingWorld& felling);

} // namespace khy
