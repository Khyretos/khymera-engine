# khy/HitboxView.h

The hitbox view (docs/HITBOXES.md): draws a CombatWorld's hurt boxes coloured by zone, every strike volume (grey at rest, orange while its attack is active), each sweep's path from last step's place to this one, and where hits landed (a red cross and the box it hit, fading over half a second). What you tune hitboxes with, frame by frame:

- `class HitboxView`: khy::HitboxView view;            // a member const auto& hits = combat.step(dt); view.update(dt, hits);           // every step if (view.visible()) view.draw(*debugDraw, combat);  // every frame
- `bool visible() const`: 
- `void setVisible(bool on)`: whether the game draws it (it keeps hits either way)
- `void toggle()`: shown <-> hidden
- `void update(float dt, const std::vector<HitEvent>& hits)`: Keeps this step's hits to show for a while; ages the older ones.
- `void draw(DebugDrawModule& draw, const CombatWorld& combat)`: Also takes the hits update() kept into what is shown.
