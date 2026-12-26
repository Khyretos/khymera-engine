# khy/FluidSpray.h

Water spray: the drops a splash throws into the air, drawn as soft, see-through streaks instead of balls (task 140: lit spheres read as beads lying on the water). Each drop is one camera-facing quad stretched back along its velocity, as a camera with a 1/40 s shutter sees a flying drop (the motion blur that makes spray read as spray), and faded at its edges and towards its tail. A drop shows the sky it reflects (Fresnel), the sun it scatters forward (bright when the spray is between the camera and the sun) and, where the water is torn up into mist, a white haze lit by the sun and the sky. Premultiplied alpha: a clear drop hides little of what is behind it, mist more.

- `class FluidSprayRenderer`: Cost: one instanced draw, 64 bytes a drop uploaded a frame; a few thousand drops are a fraction of a millisecond on any GPU with blending.
- `struct Drop`: One drop of spray: where it is, how fast it moves and its size.
- `struct Settings`: Every number a game or a player can turn (docs/RENDERING_PRINCIPLES.md: every effect tunable).
- `Settings& settings()`: The settings, to change.
- `const Settings& settings() const`: The settings.
- `void draw(const RenderContext& ctx, const std::vector<Drop>& drops)`: From Module::renderTranslucent(), after the water's surface (once per view in split screen).
- `size_t drawn() const`: What draw() made of the last drops (tests and the panel): drops drawn.
