# khy/WindSway.h

ENG-F79: the CPU mirror of engine/shaders/wind_sway.glsl (tests, and anything that must know where a swaying tip is): how far a vertex at `localPos` of an instance with matrix `model` bends with sway `sway` in the wind `wind` = (x, z direction, m/s, seconds).

- `glm::vec3 windSwayOffset(const glm::vec3& localPos, const glm::mat4& model, float sway, const glm::vec4& wind)`: ENG-F79: the CPU mirror of engine/shaders/wind_sway.glsl (tests, and anything that must know where a swaying tip is): how far a vertex at `localPos` of an instance with matrix `model` bends with sway `sway` in the wind `wind` = (x, z direction, m/s, seconds).
