# khy/ShotTrails.h

Bullets you can see: a short glowing streak along the stretch each bullet flew this step, fading out over a few frames, the way a tracer round looks on film. A rifle bullet crosses 14 m between two frames and is a few millimetres wide, so drawn where it is it is never seen; the streak over the whole stretch is (khy_demo's guns, the destruction demo).

- `class ShotTrails`: Draws a short glowing streak for each bullet.
- `struct Settings`: How the trails look: life, width and colour.
- `void flown(const Projectiles& shots)`: Each live shot's stretch this step (Projectiles::Shot::previous to position).
- `void hit(const Projectiles::Hit& h)`: The stretch that ended in a hit (Projectiles::Hit::from to point).
- `void add(const glm::vec3& from, const glm::vec3& to)`: a stretch ending at `to`, cut to maxLength (the oldest drops out past maxStretches)
- `void update(float dt)`: 
- `void clear()`: drops them all
- `size_t count() const`: stretches still showing
- `void build(const glm::vec3& eye, std::vector<Vertex>& v, std::vector<uint32_t>& idx) const`: Ribbons turned toward `eye`, widest and brightest at the head, fading with age (alpha in the colour's brightness: they are drawn lit by themselves, glow in uv.x). Appends to v and idx.
