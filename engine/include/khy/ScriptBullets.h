#pragma once
// bullet.* for scripts: a shot that flies through what it hits by what that is made of (khy::Projectiles with the
// shared materials, khy/MaterialLibrary.h: bullet_resistance, bullet_limit, ricochet, shell). Kees 2026-11-28:
// bullets through a container, slower with every wall; a game tunes it with materials.define.
//
//   bullet.made(crate, "cardboard")                       -- what a body is made of (breakable pieces know already)
//   local hits = bullet.fire(muzzle, aim * 360, { mass = 0.008, diameter = 0.009 })
//   for _, h in ipairs(hits) do print(h.material, h.speed, h.out, h.exit) end
#include <cstdint>

namespace khy {

class ScriptVM;
class ScriptBreakables;

// Registers bullet.fire and bullet.made: shots in `breakables`' world, its pieces by their own material.
void bindBullets(ScriptVM& vm, ScriptBreakables& breakables);

} // namespace khy
