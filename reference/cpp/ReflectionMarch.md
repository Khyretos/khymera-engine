# khy/ReflectionMarch.h

The screen-space half of reflections (ENG-F02): from a surface point, its reflected ray marched along its line on screen in equal steps, depth interpolated perspective-correctly, then four halvings to the crossing. The CPU copy of engine/shaders/reflect.glsl and the tests' reference.

- `struct ReflectionMarchView`: The screen-space half of reflections (ENG-F02): from a surface point, its reflected ray marched along its line on screen in equal steps, depth interpolated perspective-correctly, then four halvings to the crossing. The CPU copy of engine/shaders/reflect.glsl and the tests' reference.
- `std::function<float(int x, int y)> viewZ`: view-space z of what pixel (x, y) shows (< 0); 0 = sky
- `struct ReflectionMarchResult`: What a reflected ray found: whether it hit and where.
- `ReflectionMarchResult reflectionMarch(const ReflectionMarchView& view, const glm::vec3& origin, const glm::vec3& direction, int steps, float maxDistance, float thickness)`: `origin` and `direction` in view space; `steps` samples over `maxDistance` metres; a surface is `thickness` metres deep.
