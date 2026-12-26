# khy/ToneMap.h

Learned from, written anew (nothing copied): Narkowicz 2016, "ACES Filmic Tone Mapping Curve" (https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/, published as a formula, no licence stated). Reinhard, Stark, Shirley, Ferwerda 2002, "Photographic Tone Reproduction for Digital Images" (SIGGRAPH 2002). AgX: see engine/shaders/tonemap.glsl (Sobotka; Wrensch's minimal AgX, MIT).

- `enum class ToneMapper : uint8_t`: How scene light (unbounded) becomes displayable colour. Since ENG-G17 the scene draws into an HDR image and one pass at the start of the UI pass applies this to every pixel once (engine/shaders/tonemap_post.frag). The values are what that shader reads, so keep the order. AgX is the default: highlights desaturate towards white instead of shifting hue. ACES gives more contrast (the "movie" look); Reinhard is the engine's original curve. None passes finished display colours through (the logo intro). See docs/RENDERING_PRINCIPLES.md §7.
- `struct PostParams`: The tone-map pass's push constants (engine/shaders/tonemap_post.frag), 64 bytes.
- `PostParams makePostParams(ToneMapper op, float exposure, const ColorGrade& grade)`: Packs a curve, an exposure and a look the way tonemap_post.frag reads them.
- `glm::vec3 toneMapCpu(const glm::vec3& sceneLight, const PostParams& p)`: CPU mirror of engine/shaders/tonemap.glsl's toneMapLook(): scene light -> display-linear 0..1 (before the sRGB encode). Used for clear colours and thumbnails, and as the tests' reference for the shader.
- `glm::vec3 inverseToneMapCpu(const glm::vec3& displayLinear, const PostParams& p)`: The scene light toneMapCpu() turns into displayLinear, or the nearest the curve reaches (AgX never quite gets to 1.0).
- `glm::vec3 sceneClearColor(const glm::vec3& srgb, const PostParams& p)`: The value to clear the HDR scene image with so the background shows as the sRGB colour a game asked for (Renderer::setClearColor).
