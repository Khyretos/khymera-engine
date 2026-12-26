# khy/ScriptBullets.h

bullet.* for scripts: a shot that flies through what it hits by what that is made of (khy::Projectiles with the shared materials, khy/MaterialLibrary.h: bullet_resistance, bullet_limit, ricochet, shell). Kees 2026-11-28: bullets through a container, slower with every wall; a game tunes it with materials.define.

- `void bindBullets(ScriptVM& vm, ScriptBreakables& breakables)`: Registers bullet.fire and bullet.made: shots in `breakables`' world, its pieces by their own material.
