# khy/ScriptSight.h

ScriptSight: sight.* in Lua (G597), the engine's line-of-sight reveal (khy/ai/Sightlines.h). A game says who sees (its player's character: sight.viewer) and what to hide while that character can't see it (sight.watch, each frame, with the model copy to fade); the engine spends a ray budget on the checks and fades each copy out and in (ModelModule::setSightOpacity: its own opacity, under what the game sets). Off until a game turns it on (sight.setup).

- `class ScriptSight`: The sight.* functions and the Sightlines they drive.
- `void setRay(ai::Sightlines::Ray ray)`: The ray the checks cast (the scripts' physics world). None: nothing is ever in the way.
- `void setOpacity(Opacity opacity)`: Where the fades go (ModelModule::setSightOpacity). None: only sight.hidden tells.
- `void bind(ScriptVM& vm)`: Adds sight.* to the scripts.
- `void update(float dt)`: Each frame after the scripts' Think: the checks due, the fades, the copies drawn at their opacity.
- `void release(const std::string& source)`: A script stopped: its watched things are shown again; if it set sight up, sight goes off.
- `ai::Sightlines& lines()`: The reveal itself.
- `const ai::Sightlines& lines() const`: The same, read only.
- `uint64_t raysLastSecond() const`: Rays cast in the last whole second.
- `double msLastSecond() const`: Milliseconds update() took over the last whole second (the checks, the rays and the fades).
